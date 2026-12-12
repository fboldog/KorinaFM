// SPDX-License-Identifier: GPL-3.0-or-later
#include "pane.h"
#include "amigamounts.h"
#include "archives.h"
#include "dirview.h"
#include "fileops.h"

#include <KConfigGroup>
#include <KDirLister>
#include <KDirModel>
#include <KDirSortFilterProxyModel>
#include <KFilePlacesModel>
#include <KIO/CopyJob>
#include <KIO/DropJob>
#include <KIO/JobUiDelegateFactory>
#include <KIO/OpenUrlJob>
#include <KIO/Global>
#include <KIO/StatJob>
#include <KJobWidgets>
#include <KLocalizedString>
#include <KUrlComboBox>
#include <KUrlNavigator>

#include <QDir>
#include <QFileInfo>
#include <QFontDatabase>
#include <QHeaderView>
#include <QIcon>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QStandardPaths>
#include <QTimer>
#include <QVBoxLayout>

#include <functional>
#include <utility>

using namespace Qt::StringLiterals;

namespace
{
// A drop asks what to do, then starts the copy or move as a job of its own.
void trackDrop(KIO::DropJob *job)
{
    FileOps::track(job);
    QObject::connect(job, &KIO::DropJob::copyJobStarted, [](KIO::CopyJob *copy) {
        FileOps::track(copy);
    });
}

// KDE reads a .desktop file's icon only if it trusts the file (executable, owned by root,
// or installed as an application); otherwise it refuses and logs a warning, which it does
// on every repaint of the row, e.g. on hover. The same check, without the warning.
bool isUntrustedDesktopFile(const KFileItem &item)
{
    if (!item.isLocalFile() || item.mimetype() != u"application/x-desktop"_s) {
        return false;
    }
    const QString path = item.localPath();
    const QFileInfo info(path);
    if (info.isExecutable() || info.ownerId() == 0) {
        return false;
    }
    QStringList trusted = QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation);
    for (const QString &dir : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation)) {
        trusted << dir + u"/kservices6"_s << dir + u"/kservicetypes6"_s;
    }
    for (const QString &dir : std::as_const(trusted)) {
        if (path.startsWith(dir + u'/')) {
            return false;
        }
    }
    return true;
}

class ProxyModel : public KDirSortFilterProxyModel
{
public:
    using KDirSortFilterProxyModel::KDirSortFilterProxyModel;

    QVariant data(const QModelIndex &index, int role) const override
    {
        if (role == Qt::DisplayRole && index.column() == KDirModel::Size) {
            const KDirModel *model = static_cast<const KDirModel *>(sourceModel());
            if (model->itemForIndex(mapToSource(index)).isDir()) {
                return QString();
            }
        }
        if (role == Qt::DecorationRole && index.column() == KDirModel::Name) {
            const KDirModel *model = static_cast<const KDirModel *>(sourceModel());
            if (const KFileItem item = model->itemForIndex(mapToSource(index)); isUntrustedDesktopFile(item)) {
                return QIcon::fromTheme(u"application-x-desktop"_s);
            }
        }
        return KDirSortFilterProxyModel::data(index, role);
    }
};

class EditorKeyFilter : public QObject
{
public:
    // openFile is given a typed path that is an existing local file, so the navigator
    // doesn't open it in another program.
    EditorKeyFilter(KUrlNavigator *navigator, DirView *view, std::function<void(const QString &)> openFile)
        : QObject(navigator)
        , m_navigator(navigator)
        , m_view(view)
        , m_openFile(std::move(openFile))
    {
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::KeyPress) {
            auto *keyEvent = static_cast<QKeyEvent *>(event);
            if (keyEvent->key() == Qt::Key_Escape) {
                m_navigator->setUrlEditable(false);
                m_view->setFocus();
                return true;
            }
            if (keyEvent->key() == Qt::Key_Return || keyEvent->key() == Qt::Key_Enter) {
                // KUrlNavigator opens a typed file path in its default program (an emulator
                // for a disk image) and takes a bare file name for a web address.
                const QString path = typedLocalPath();
                if (!path.isEmpty() && QFileInfo(path).isFile()) {
                    m_openFile(path);
                    m_navigator->editor()->lineEdit()->setText(m_navigator->locationUrl().toDisplayString(QUrl::PreferLocalFile));
                    m_navigator->setUrlEditable(false);
                    m_view->setFocus();
                    return true;
                }
                // Let the navigator take the new URL first, then return to the list.
                QTimer::singleShot(0, m_navigator, [this] {
                    m_navigator->setUrlEditable(false);
                    m_view->setFocus();
                });
            }
        }
        return QObject::eventFilter(watched, event);
    }

private:
    // The editor's text as a local path: absolute, ~/..., file:/ or relative to the folder shown.
    QString typedLocalPath() const
    {
        QString text = m_navigator->editor()->lineEdit()->text().trimmed();
        if (text.isEmpty()) {
            return {};
        }
        if (text == u"~"_s || text.startsWith(u"~/"_s)) {
            text = QDir::homePath() + text.mid(1);
        }
        if (QDir::isAbsolutePath(text)) {
            return QDir::cleanPath(text);
        }
        const QUrl typed(text);
        if (typed.isLocalFile()) {
            return typed.toLocalFile();
        }
        const QUrl current = m_navigator->locationUrl();
        if (!typed.scheme().isEmpty() || !current.isLocalFile()) {
            return {};
        }
        return QDir::cleanPath(QDir(current.toLocalFile()).filePath(text));
    }

    KUrlNavigator *m_navigator;
    DirView *m_view;
    std::function<void(const QString &)> m_openFile;
};
}

Pane::Pane(KFilePlacesModel *places, QWidget *parent)
    : QWidget(parent)
    , m_navigator(new KUrlNavigator(places, QUrl::fromLocalFile(QDir::homePath()), this))
    , m_view(new DirView(this))
    , m_model(new KDirModel(this))
    , m_proxy(new ProxyModel(this))
    , m_filterLabel(new QLabel(this))
    , m_statusLabel(new QLabel(this))
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(2);
    layout->addWidget(m_navigator);
    layout->addWidget(m_view, 1);
    layout->addWidget(m_filterLabel);
    layout->addWidget(m_statusLabel);

    m_navigator->setPlacesSelectorVisible(true);
    m_navigator->setUrlEditable(false);
    m_navigator->editor()->setFocusPolicy(Qt::ClickFocus);
    // The combo box keeps the focus and hands keys straight to its line edit, past any
    // filter on the line edit; watch both.
    // A typed archive or disk image opens like a folder; any other file is shown in its
    // folder with the cursor on it, for Enter to open.
    auto *editorKeys = new EditorKeyFilter(m_navigator, m_view, [this](const QString &path) {
        const QUrl url = QUrl::fromLocalFile(path);
        const KFileItem item(url);
        if (const QString protocol = Archives::browseProtocolFor(path, item.mimetype()); !protocol.isEmpty()) {
            browseArchive(url, protocol);
        } else {
            setUrl(url.adjusted(QUrl::RemoveFilename), url);
        }
    });
    m_navigator->editor()->installEventFilter(editorKeys);
    m_navigator->editor()->lineEdit()->installEventFilter(editorKeys);

    m_model->dirLister()->setAutoErrorHandlingEnabled(true);
    m_model->setDropsAllowed(KDirModel::DropOnDirectory);
    m_proxy->setSourceModel(m_model);
    m_proxy->setSortFoldersFirst(true);
    m_proxy->setFilterCaseSensitivity(Qt::CaseInsensitive);
    m_proxy->setFilterKeyColumn(KDirModel::Name);
    m_view->setModel(m_proxy);
    m_view->sortByColumn(KDirModel::Name, Qt::AscendingOrder);

    QHeaderView *header = m_view->header();
    for (int column : {KDirModel::Permissions, KDirModel::Owner, KDirModel::Group, KDirModel::Type}) {
        header->setSectionHidden(column, true);
    }
    header->setSectionResizeMode(KDirModel::Name, QHeaderView::Stretch);
    header->setSectionResizeMode(KDirModel::Size, QHeaderView::Interactive);
    header->setSectionResizeMode(KDirModel::ModifiedTime, QHeaderView::Interactive);
    const QFontMetrics fm(font());
    header->resizeSection(KDirModel::Size, fm.horizontalAdvance(u"0000.0 MiB"_s) + 24);
    header->resizeSection(KDirModel::ModifiedTime, fm.horizontalAdvance(u"00/00/0000 00:00 AM"_s) + 24);

    m_filterLabel->setVisible(false);
    m_filterLabel->setContentsMargins(6, 0, 6, 0);
    m_statusLabel->setContentsMargins(6, 0, 6, 2);
    m_statusLabel->setTextFormat(Qt::PlainText);
    m_statusLabel->setFont(QFontDatabase::systemFont(QFontDatabase::SmallestReadableFont));

    connect(m_navigator, &KUrlNavigator::urlChanged, this, [this](const QUrl &url) {
        if (const QUrl local = Archives::normalized(url); local != url) {
            m_navigator->setLocationUrl(local); // left the archive through the path bar
            return;
        }
        openUrlInModel(url);
        Q_EMIT urlChanged(url);
    });
    connect(m_navigator, &KUrlNavigator::activated, this, [this] {
        // The navigator also reports activation when its location is set from code, e.g.
        // when the other pane opens a folder here; only the user's own click counts.
        if (!m_settingUrl) {
            Q_EMIT activated(this);
        }
    });
    connect(m_navigator, &KUrlNavigator::urlsDropped, this, [](const QUrl &destination, QDropEvent *event) {
        trackDrop(KIO::drop(event, destination));
    });

    KDirLister *lister = m_model->dirLister();
    connect(lister, &KCoreDirLister::completed, this, [this] {
        applyPendingSelection();
        ensureCursor();
        updateStatus();
    });
    connect(m_proxy, &QAbstractItemModel::rowsInserted, this, [this] {
        if (m_pendingSelect.isValid()) {
            applyPendingSelection();
        }
        ensureCursor();
        updateStatus();
    });
    connect(m_proxy, &QAbstractItemModel::rowsRemoved, this, [this] {
        ensureCursor();
        updateStatus();
    });
    connect(m_proxy, &QAbstractItemModel::modelReset, this, [this] {
        ensureCursor();
        updateStatus();
    });
    connect(m_view->selectionModel(), &QItemSelectionModel::selectionChanged, this, &Pane::updateStatus);

    connect(m_view, &DirView::focusReceived, this, [this] {
        Q_EMIT activated(this);
    });
    connect(m_view, &DirView::openRequested, this, &Pane::openIndex);
    connect(m_view, &QAbstractItemView::activated, this, [this](const QModelIndex &index) {
        openIndex(index, false);
    });
    connect(m_view, &DirView::enterRequested, this, [this](const QModelIndex &index) {
        const KFileItem item = itemAt(index);
        if (!item.isNull() && item.isDir()) {
            openItem(item, false);
        }
    });
    connect(m_view, &DirView::goUpRequested, this, &Pane::goUp);
    connect(m_view, &DirView::backspacePressed, this, [this] {
        if (!m_filter.isEmpty()) {
            setFilter(m_filter.chopped(1));
        } else {
            goUp();
        }
    });
    connect(m_view, &DirView::escapePressed, this, [this] {
        if (!m_filter.isEmpty()) {
            setFilter(QString());
        } else {
            clearSelection();
        }
    });
    connect(m_view, &DirView::filterTyped, this, [this](const QString &text) {
        setFilter(m_filter + text);
    });
    connect(m_view, &DirView::contextMenuRequested, this, &Pane::contextMenuRequested);
    connect(m_view, &DirView::dropped, this, &Pane::handleDrop);

    openUrlInModel(m_navigator->locationUrl());
}

QUrl Pane::url() const
{
    return m_navigator->locationUrl();
}

void Pane::setUrl(const QUrl &url, const QUrl &selectUrl)
{
    if (!url.isValid()) {
        return;
    }
    if (m_resolving) {
        m_resolving->kill(); // went elsewhere before the disk was mounted
    }
    if (url.scheme() == AmigaMounts::Protocol) {
        resolveAmifuse(url, selectUrl);
        return;
    }
    showUrl(url, selectUrl);
}

void Pane::resolveAmifuse(const QUrl &url, const QUrl &selectUrl)
{
    auto *job = KIO::stat(url, KIO::StatJob::SourceSide, KIO::StatBasic, KIO::HideProgressInfo);
    job->setUiDelegate(KIO::createDefaultJobUiDelegate(KJobUiDelegate::AutoHandlingEnabled, window()));
    m_resolving = job;
    m_statusLabel->setText(i18n("Opening %1…", url.fileName()));
    auto redirected = std::make_shared<QUrl>();
    connect(job, &KIO::StatJob::redirection, this, [redirected](KIO::Job *, const QUrl &to) {
        *redirected = to;
    });
    connect(job, &KJob::result, this, [this, job, url, selectUrl, redirected] {
        updateStatus();
        if (job->error()) {
            return; // reported by the job
        }
        // A partition or floppy is now mounted; an image root lists its partitions.
        showUrl(redirected->isValid() ? *redirected : url, selectUrl);
    });
}

bool Pane::showsMount(const QString &mountPoint) const
{
    if (m_resolving) {
        return true; // opening a disk, maybe that one
    }
    const QUrl shown = url();
    if (!shown.isLocalFile()) {
        return false;
    }
    const QString path = QDir::cleanPath(shown.toLocalFile());
    return path == mountPoint || path.startsWith(mountPoint + u'/');
}

void Pane::showUrl(const QUrl &url, const QUrl &selectUrl)
{
    m_pendingSelect = selectUrl;
    if (url.matches(m_navigator->locationUrl(), QUrl::StripTrailingSlash)) {
        applyPendingSelection();
        return;
    }
    const bool wasSetting = std::exchange(m_settingUrl, true);
    m_navigator->setLocationUrl(url);
    m_navigator->setActive(m_active); // it marks itself active, too
    m_settingUrl = wasSetting;
}

void Pane::selectUrlWhenListed(const QUrl &url)
{
    m_pendingSelect = url;
    applyPendingSelection();
}

void Pane::openUrlInModel(const QUrl &url)
{
    m_filter.clear();
    m_proxy->setFilterFixedString(QString());
    m_filterLabel->setVisible(false);
    m_model->openUrl(url);
}

void Pane::goUp()
{
    const QUrl current = url();
    QUrl parent;
    QUrl select = current;
    const auto mount = current.isLocalFile() ? AmigaMounts::mountOf(current.toLocalFile()) : std::nullopt;
    if (mount && QDir::cleanPath(current.toLocalFile()) == QDir::cleanPath(mount->mountPoint)) {
        // Out of a mounted partition: back to the image's partitions, or for a floppy to
        // the folder holding it.
        const QFileInfo image(mount->image);
        if (mount->partition.isEmpty()) {
            parent = QUrl::fromLocalFile(image.absolutePath());
            select = QUrl::fromLocalFile(image.absoluteFilePath());
        } else {
            parent.setScheme(AmigaMounts::Protocol);
            parent.setPath(image.absoluteFilePath());
            select = parent;
            select.setPath(parent.path() + u'/' + mount->partition);
        }
    } else if (Archives::isArchiveRoot(current)) {
        const QFileInfo archive(current.adjusted(QUrl::StripTrailingSlash).path());
        parent = QUrl::fromLocalFile(archive.absolutePath());
        select = QUrl::fromLocalFile(archive.absoluteFilePath());
    } else if (current.scheme() == AmigaMounts::Protocol && QDir::cleanPath(current.path()) == u"/dev"_s) {
        return; // the list of Amiga disks is the top: amifuse:/ leads back to it
    } else {
        parent = KIO::upUrl(current);
    }
    if (parent.matches(current, QUrl::StripTrailingSlash)) {
        return;
    }
    setUrl(parent, select);
}

void Pane::goBack()
{
    const QUrl from = url();
    if (m_navigator->goBack()) {
        // Coming back out of a subfolder: put the cursor on it.
        if (KIO::upUrl(from).matches(url(), QUrl::StripTrailingSlash)) {
            m_pendingSelect = from;
        }
    }
}

void Pane::goForward()
{
    m_navigator->goForward();
}

void Pane::goHome()
{
    setUrl(QUrl::fromLocalFile(QDir::homePath()));
}

void Pane::reload()
{
    const KFileItem item = currentItem();
    m_pendingSelect = item.isNull() ? QUrl() : item.url();
    m_model->openUrl(url(), KDirModel::Reload);
}

void Pane::editLocation()
{
    m_navigator->setUrlEditable(true);
    m_navigator->setFocus();
    m_navigator->editor()->lineEdit()->selectAll();
}

void Pane::setActive(bool active)
{
    m_active = active;
    m_navigator->setActive(active);
    m_view->setActivePane(active);
}

bool Pane::isActive() const
{
    return m_active;
}

void Pane::focusView()
{
    m_view->setFocus();
}

KFileItem Pane::itemAt(const QModelIndex &proxyIndex) const
{
    if (!proxyIndex.isValid()) {
        return {};
    }
    return m_model->itemForIndex(m_proxy->mapToSource(proxyIndex));
}

KFileItem Pane::currentItem() const
{
    return itemAt(m_view->currentIndex());
}

KFileItemList Pane::targetItems() const
{
    QModelIndexList rows = m_view->selectionModel()->selectedRows(KDirModel::Name);
    std::sort(rows.begin(), rows.end(), [](const QModelIndex &a, const QModelIndex &b) {
        return a.row() < b.row();
    });
    KFileItemList items;
    for (const QModelIndex &index : std::as_const(rows)) {
        const KFileItem item = itemAt(index);
        if (!item.isNull()) {
            items << item;
        }
    }
    if (items.isEmpty()) {
        const KFileItem item = currentItem();
        if (!item.isNull()) {
            items << item;
        }
    }
    return items;
}

void Pane::selectAll()
{
    m_view->selectAll();
}

void Pane::clearSelection()
{
    m_view->clearSelection();
}

void Pane::invertSelection()
{
    m_view->invertSelection();
}

void Pane::setShowHiddenFiles(bool show)
{
    KDirLister *lister = m_model->dirLister();
    if (lister->showHiddenFiles() == show) {
        return;
    }
    const KFileItem item = currentItem();
    m_pendingSelect = item.isNull() ? QUrl() : item.url();
    lister->setShowHiddenFiles(show);
    lister->emitChanges();
    applyPendingSelection();
    ensureCursor();
}

void Pane::openIndex(const QModelIndex &index, bool external)
{
    const KFileItem item = itemAt(index);
    if (!item.isNull()) {
        openItem(item, external);
    }
}

void Pane::openItem(const KFileItem &item, bool external)
{
    if (!external && item.isDir()) {
        setUrl(item.targetUrl());
        return;
    }

    // Archives are browsed like folders through KIO's archive protocols (zip:/, tar:/, ...).
    if (!external && item.targetUrl().isLocalFile()) {
        const QString protocol = Archives::protocolFor(item.targetUrl().toLocalFile(), item.mimetype());
        if (!protocol.isEmpty()) {
            browseArchive(item.targetUrl(), protocol);
            return;
        }
    }

    auto *job = new KIO::OpenUrlJob(item.targetUrl(), item.mimetype());
    job->setUiDelegate(KIO::createDefaultJobUiDelegate(KJobUiDelegate::AutoHandlingEnabled, window()));
    job->setShowOpenOrExecuteDialog(true);
    job->start();
}

void Pane::stepIntoCurrent()
{
    const KFileItem item = currentItem();
    if (!item.isNull()) {
        stepInto(item);
    }
}

void Pane::stepInto(const KFileItem &item)
{
    if (item.isDir()) {
        setUrl(item.targetUrl());
        return;
    }
    const QUrl target = item.targetUrl();
    if (target.isLocalFile()) {
        if (const QString protocol = Archives::browseProtocolFor(target.toLocalFile(), item.mimetype()); !protocol.isEmpty()) {
            browseArchive(target, protocol);
            return;
        }
    }
    setUrl(target.adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash), target);
}

void Pane::browseArchive(const QUrl &localUrl, const QString &protocol)
{
    QUrl archiveUrl = localUrl;
    archiveUrl.setScheme(protocol);
    setUrl(archiveUrl);
    // KUrlNavigator re-checks zip:/tar:/... URLs against the file's registered type
    // and turns them back into file:/ when another package claims the extension
    // (a .docx is a zip). libarchive:/ URLs are left alone, so use that instead.
    if (url().isLocalFile() && !Archives::isOwnProtocol(protocol)) {
        archiveUrl.setScheme(Archives::LibArchiveProtocol);
        setUrl(archiveUrl);
    }
}

void Pane::setFilter(const QString &filter)
{
    m_filter = filter;
    m_proxy->setFilterFixedString(filter);
    m_filterLabel->setVisible(!filter.isEmpty());
    m_filterLabel->setText(i18n("Filter: %1", filter));
    if (!filter.isEmpty() && m_proxy->rowCount() > 0) {
        m_view->setCursorIndex(m_proxy->index(0, 0)); // best match first
    } else {
        ensureCursor();
    }
    updateStatus();
}

void Pane::applyPendingSelection()
{
    if (!m_pendingSelect.isValid()) {
        return;
    }
    const QModelIndex source = m_model->indexForUrl(m_pendingSelect.adjusted(QUrl::StripTrailingSlash));
    if (!source.isValid()) {
        return;
    }
    const QModelIndex index = m_proxy->mapFromSource(source);
    if (index.isValid()) {
        m_view->setCursorIndex(index);
        m_pendingSelect.clear();
    }
}

void Pane::ensureCursor()
{
    if (m_view->currentIndex().isValid() || m_proxy->rowCount() == 0) {
        return;
    }
    m_view->setCursorIndex(m_proxy->index(0, 0));
}

void Pane::updateStatus()
{
    int folders = 0;
    int files = 0;
    const int rows = m_proxy->rowCount();
    for (int row = 0; row < rows; ++row) {
        const KFileItem item = itemAt(m_proxy->index(row, 0));
        if (item.isDir()) {
            ++folders;
        } else {
            ++files;
        }
    }

    QString text = i18n("%1, %2", i18np("1 folder", "%1 folders", folders), i18np("1 file", "%1 files", files));

    const QModelIndexList selected = m_view->selectionModel()->selectedRows(KDirModel::Name);
    if (!selected.isEmpty()) {
        KIO::filesize_t size = 0;
        for (const QModelIndex &index : selected) {
            const KFileItem item = itemAt(index);
            if (!item.isDir()) {
                size += item.size();
            }
        }
        text += u" — "_s + i18np("1 selected (%2)", "%1 selected (%2)", selected.count(), KIO::convertSize(size));
    }
    m_statusLabel->setText(text);
}

void Pane::handleDrop(QDropEvent *event, const QModelIndex &target)
{
    QUrl destination = url();
    const KFileItem item = itemAt(target);
    if (!item.isNull() && item.isDir()) {
        destination = item.targetUrl();
    }
    KIO::DropJob *job = KIO::drop(event, destination);
    KJobWidgets::setWindow(job, window());
    trackDrop(job);
}

void Pane::saveState(KConfigGroup &group) const
{
    // A mounted Amiga partition is saved as the amifuse:/ place it came from, so it is
    // mounted again on the next start.
    QUrl saved = url();
    if (saved.isLocalFile()) {
        if (const auto mount = AmigaMounts::mountOf(saved.toLocalFile())) {
            saved = AmigaMounts::sourceUrl(*mount, saved.toLocalFile());
        }
    }
    group.writeEntry("Url", saved.toString());
    group.writeEntry("Header", m_view->header()->saveState());
}

void Pane::restoreState(const KConfigGroup &group)
{
    const QByteArray header = group.readEntry("Header", QByteArray());
    if (!header.isEmpty()) {
        m_view->header()->restoreState(header);
    }
    const QUrl saved(group.readEntry("Url", QString()));
    if (saved.isValid() && !saved.isEmpty()) {
        setUrl(saved);
    }
}
