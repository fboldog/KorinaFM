// SPDX-FileCopyrightText: 2026 Ferenc Boldog
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
#include "mainwindow.h"
#include "amigamounts.h"
#include "amigardb.h"
#include "commandpalette.h"
#include "dirview.h"
#include "fileops.h"
#include "pane.h"
#include "newdiskdialog.h"
#include "settingsdialog.h"
#include "viewerloader.h"
#include "viewerplugin.h"

#include <KActionCollection>
#include <KConfigGroup>
#include <KFileItemActions>
#include <KFileItemListProperties>
#include <KFilePlacesModel>
#include <KIO/FileUndoManager>
#include <KIO/OpenUrlJob>
#include <KIO/JobUiDelegateFactory>
#include <KLocalizedString>
#include <KSharedConfig>
#include <KMessageBox>
#include <KStandardAction>
#include <KToggleAction>
#include <KXMLGUIFactory>

#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QMenu>
#include <QMimeData>
#include <QSplitter>
#include <QStatusBar>
#include <QTimer>

#include <algorithm>

using namespace Qt::StringLiterals;

MainWindow::MainWindow(const QList<QUrl> &urls, QWidget *parent)
    : KXmlGuiWindow(parent)
    , m_places(new KFilePlacesModel(this))
    , m_splitter(new QSplitter(Qt::Horizontal, this))
    , m_left(new Pane(m_places, m_splitter))
    , m_right(new Pane(m_places, m_splitter))
    , m_active(m_left)
    , m_unmountTimer(new QTimer(this))
{
    m_splitter->addWidget(m_left);
    m_splitter->addWidget(m_right);
    m_splitter->setChildrenCollapsible(false);
    m_splitter->setHandleWidth(6);
    setCentralWidget(m_splitter);

    for (Pane *pane : {m_left, m_right}) {
        connect(pane, &Pane::activated, this, &MainWindow::setActivePane);
        connect(pane, &Pane::urlChanged, this, &MainWindow::updateWindowTitle);
        connect(pane, &Pane::contextMenuRequested, this, [this, pane](const QPoint &pos, bool onItem) {
            showContextMenu(pane, pos, onItem);
        });
    }

    // Mounted Amiga partitions are let go shortly after the panes leave them.
    m_unmountTimer->setSingleShot(true);
    m_unmountTimer->setInterval(2000);
    connect(m_unmountTimer, &QTimer::timeout, this, [this] {
        unmountDisks(false);
    });
    for (Pane *pane : {m_left, m_right}) {
        connect(pane, &Pane::urlChanged, m_unmountTimer, qOverload<>(&QTimer::start));
    }
    FileOps::setWhenIdle([this] {
        m_unmountTimer->start();
    });

    KIO::FileUndoManager::self()->uiInterface()->setParentWidget(this);

    addAmigaDisksPlace();
    setupActions();
    setupGUI(QSize(1200, 760), Keys | StatusBar | Save | Create);
    if (auto *fileMenu = qobject_cast<QMenu *>(guiFactory()->container(u"file"_s, this))) {
        connect(fileMenu, &QMenu::aboutToShow, this, &MainWindow::updateUnmountAction);
    }
    updateUnmountAction();
    statusBar()->hide(); // only shown for transient messages

    readSettings(urls);
    setActivePane(m_active);
    m_active->focusView();
}

QAction *MainWindow::createAction(const QString &name,
                                  const QString &text,
                                  const QString &icon,
                                  const QList<QKeySequence> &shortcuts,
                                  void (MainWindow::*slot)())
{
    QAction *action = actionCollection()->addAction(name);
    action->setText(text);
    if (!icon.isEmpty()) {
        action->setIcon(QIcon::fromTheme(icon));
    }
    actionCollection()->setDefaultShortcuts(action, shortcuts);
    connect(action, &QAction::triggered, this, slot);
    return action;
}

void MainWindow::setupActions()
{
    // File
    createAction(u"file_view"_s, i18n("View"), u"document-preview"_s, {Qt::Key_F3}, &MainWindow::viewFile);
    createAction(u"file_edit"_s, i18n("Edit"), u"document-edit"_s, {Qt::Key_F4}, &MainWindow::editFile);
    createAction(u"file_copy"_s, i18n("Copy to Other Pane…"), u"edit-copy"_s, {Qt::Key_F5}, &MainWindow::copyFiles);
    createAction(u"file_move"_s, i18n("Move to Other Pane…"), u"edit-move"_s, {Qt::Key_F6}, &MainWindow::moveFiles);
    createAction(u"file_rename"_s, i18n("Rename…"), u"edit-rename"_s, {Qt::Key_F2}, &MainWindow::renameFiles);
    createAction(u"file_mkdir"_s, i18n("New Folder…"), u"folder-new"_s, {Qt::Key_F7}, &MainWindow::createFolder);
    createAction(u"file_trash"_s, i18n("Move to Trash"), u"user-trash"_s, {Qt::Key_F8, Qt::Key_Delete}, &MainWindow::trashFiles);
    createAction(u"file_delete"_s,
                 i18n("Delete Permanently"),
                 u"edit-delete"_s,
                 {QKeySequence(Qt::SHIFT | Qt::Key_Delete), QKeySequence(Qt::SHIFT | Qt::Key_F8)},
                 &MainWindow::deleteFiles);
    createAction(u"file_properties"_s, i18n("Properties"), u"document-properties"_s, {QKeySequence(Qt::ALT | Qt::Key_Return)}, &MainWindow::showProperties);
    createAction(u"file_new_disk"_s, i18n("New Amiga Disk Image…"), u"media-floppy"_s, {}, &MainWindow::createDiskImage);
    createAction(u"amiga_unmount"_s, i18n("Unmount Amiga Disk"), u"media-eject"_s, {}, &MainWindow::unmountAmigaDisk);
    KStandardAction::preferences(this, &MainWindow::showSettings, actionCollection());
    createAction(u"open_terminal"_s, i18n("Open Terminal Here"), u"utilities-terminal"_s, {QKeySequence(Qt::SHIFT | Qt::Key_F4)}, &MainWindow::openTerminal);
    KStandardAction::quit(this, &MainWindow::close, actionCollection());

    // Edit
    QAction *undo = KStandardAction::undo(KIO::FileUndoManager::self(), &KIO::FileUndoManager::undo, actionCollection());
    undo->setEnabled(KIO::FileUndoManager::self()->isUndoAvailable());
    connect(KIO::FileUndoManager::self(), &KIO::FileUndoManager::undoAvailable, undo, &QAction::setEnabled);
    connect(KIO::FileUndoManager::self(), &KIO::FileUndoManager::undoTextChanged, undo, &QAction::setText);
    createAction(u"select_all"_s, i18n("Select All"), u"edit-select-all"_s, {QKeySequence(Qt::CTRL | Qt::Key_A)}, &MainWindow::selectAll);
    createAction(u"select_none"_s, i18n("Select None"), u"edit-select-none"_s, {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_A)}, &MainWindow::selectNone);
    createAction(u"invert_selection"_s, i18n("Invert Selection"), u"edit-select-invert"_s, {QKeySequence(Qt::CTRL | Qt::Key_I)}, &MainWindow::invertSelection);
    createAction(u"copy_location"_s, i18n("Copy Location"), u"edit-copy-path"_s, {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_C)}, &MainWindow::copyLocation);

    // View
    m_showHidden = new KToggleAction(QIcon::fromTheme(u"view-hidden"_s), i18n("Show Hidden Files"), this);
    actionCollection()->addAction(u"show_hidden"_s, m_showHidden);
    actionCollection()->setDefaultShortcut(m_showHidden, QKeySequence(Qt::CTRL | Qt::Key_H));
    connect(m_showHidden, &KToggleAction::toggled, this, &MainWindow::toggleHiddenFiles);
    createAction(u"reload"_s, i18n("Reload"), u"view-refresh"_s, {QKeySequence(Qt::CTRL | Qt::Key_R)}, &MainWindow::reload);
    createAction(u"switch_pane"_s, i18n("Switch Pane"), u"exchange-positions"_s, {Qt::Key_Tab}, &MainWindow::switchPane);
    createAction(u"swap_panes"_s, i18n("Swap Panes"), u"exchange-positions-clockwise"_s, {QKeySequence(Qt::CTRL | Qt::Key_U)}, &MainWindow::swapPanes);
    createAction(u"sync_panes"_s,
                 i18n("Show This Folder in Other Pane"),
                 u"view-split-left-right"_s,
                 {QKeySequence(Qt::CTRL | Qt::Key_Equal)},
                 &MainWindow::syncPanes);
    createAction(u"command_palette"_s, i18n("Command Palette…"), u"search"_s, {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_P)}, &MainWindow::showCommandPalette);

    // Go
    createAction(u"go_up"_s, i18n("Up"), u"go-up"_s, {QKeySequence(Qt::ALT | Qt::Key_Up)}, &MainWindow::goUp);
    createAction(u"go_back"_s, i18n("Back"), u"go-previous"_s, {QKeySequence(Qt::ALT | Qt::Key_Left), QKeySequence(Qt::Key_Back)}, &MainWindow::goBack);
    createAction(u"go_forward"_s, i18n("Forward"), u"go-next"_s, {QKeySequence(Qt::ALT | Qt::Key_Right), QKeySequence(Qt::Key_Forward)}, &MainWindow::goForward);
    createAction(u"go_home"_s, i18n("Home"), u"go-home"_s, {QKeySequence(Qt::ALT | Qt::Key_Home)}, &MainWindow::goHome);
    createAction(u"go_into"_s, i18n("Step Into"), u"go-down"_s, {QKeySequence(Qt::CTRL | Qt::Key_Down)}, &MainWindow::stepInto);
    createAction(u"open_in_left"_s, i18n("Open in Left Pane"), u"view-left-new"_s, {QKeySequence(Qt::CTRL | Qt::Key_Left)}, &MainWindow::openInLeftPane);
    createAction(u"open_in_right"_s, i18n("Open in Right Pane"), u"view-right-new"_s, {QKeySequence(Qt::CTRL | Qt::Key_Right)}, &MainWindow::openInRightPane);
    createAction(u"edit_location"_s, i18n("Edit Location"), u"edit-entry"_s, {QKeySequence(Qt::CTRL | Qt::Key_L)}, &MainWindow::editLocation);
    createAction(u"places_list"_s, i18n("Go to Place…"), u"bookmarks"_s, {QKeySequence(Qt::CTRL | Qt::Key_B)}, &MainWindow::showPlaces);
    createAction(u"add_place"_s, i18n("Add Folder to Places"), u"bookmark-new"_s, {QKeySequence(Qt::CTRL | Qt::Key_D)}, &MainWindow::addPlace);
}

void MainWindow::readSettings(const QList<QUrl> &urls)
{
    const KConfigGroup state = KSharedConfig::openStateConfig()->group(u"State"_s);
    m_splitter->restoreState(state.readEntry("Splitter", QByteArray()));
    m_left->restoreState(state.group(u"LeftPane"_s));
    m_right->restoreState(state.group(u"RightPane"_s));
    m_active = state.readEntry("ActivePane", 0) == 1 ? m_right : m_left;

    const KConfigGroup general = KSharedConfig::openConfig()->group(u"General"_s);
    m_showHidden->setChecked(general.readEntry("ShowHiddenFiles", false));
    toggleHiddenFiles(m_showHidden->isChecked());

    // Folders given on the command line win over the saved ones.
    if (!urls.isEmpty()) {
        m_left->setUrl(urls.at(0));
        m_active = m_left;
    }
    if (urls.size() > 1) {
        m_right->setUrl(urls.at(1));
    }
}

void MainWindow::saveSettings()
{
    KConfigGroup state = KSharedConfig::openStateConfig()->group(u"State"_s);
    state.writeEntry("Splitter", m_splitter->saveState());
    KConfigGroup left = state.group(u"LeftPane"_s);
    KConfigGroup right = state.group(u"RightPane"_s);
    m_left->saveState(left);
    m_right->saveState(right);
    state.writeEntry("ActivePane", m_active == m_right ? 1 : 0);

    KConfigGroup general = KSharedConfig::openConfig()->group(u"General"_s);
    general.writeEntry("ShowHiddenFiles", m_showHidden->isChecked());
    state.sync();
    general.sync();
}

bool MainWindow::queryClose()
{
    saveSettings();
    unmountDisks(true);
    return true;
}

void MainWindow::unmountDisks(bool all)
{
    for (const AmigaMounts::Mount &mount : AmigaMounts::mounts()) {
        if (!all && (FileOps::busy() || m_left->showsMount(mount.mountPoint) || m_right->showsMount(mount.mountPoint))) {
            continue;
        }
        // A disk still in use (a file open in another program) stays mounted; it is tried
        // again the next time, and reused if it is opened again.
        QString error;
        AmigaMounts::unmount(mount.mountPoint, error);
    }
}

QList<AmigaMounts::Mount> MainWindow::amigaMountsAt(Pane *pane) const
{
    // Paths the pane leads to: an image or device path matches its own mounts.
    QStringList paths;
    auto add = [&paths](const QUrl &url) {
        if (url.isLocalFile()) {
            const QString path = QDir::cleanPath(url.toLocalFile());
            const auto mount = AmigaMounts::mountOf(path);
            paths << (mount ? mount->image : path);
        } else if (url.scheme() == AmigaMounts::Protocol) {
            paths << QDir::cleanPath(url.path());
        }
    };
    add(pane->url());
    for (const KFileItem &item : pane->targetItems()) {
        add(item.url());
    }

    QList<AmigaMounts::Mount> result;
    for (const AmigaMounts::Mount &mount : AmigaMounts::mounts()) {
        const QString image = QDir::cleanPath(mount.image);
        if (std::any_of(paths.cbegin(), paths.cend(), [&image](const QString &path) {
                return path == image || path.startsWith(image + u'/');
            })) {
            result << mount;
        }
    }
    return result;
}

QList<AmigaMounts::Mount> MainWindow::unmountTargets() const
{
    QList<AmigaMounts::Mount> targets = amigaMountsAt(activePane());
    return targets.isEmpty() ? AmigaMounts::mounts() : targets;
}

void MainWindow::updateUnmountAction()
{
    QAction *action = actionCollection()->action(u"amiga_unmount"_s);
    // Disks in the order first mounted, each with its partitions.
    QStringList images;
    QHash<QString, QStringList> partitions;
    for (const AmigaMounts::Mount &mount : unmountTargets()) {
        if (!images.contains(mount.image)) {
            images << mount.image;
        }
        if (!mount.partition.isEmpty()) {
            partitions[mount.image] << mount.partition;
        }
    }
    auto name = [](const QString &image) {
        return QFileInfo(image).fileName().replace(u'&', u"&&"_s);
    };
    action->setEnabled(!images.isEmpty());
    if (images.isEmpty()) {
        action->setText(i18n("Unmount Amiga Disk"));
    } else if (images.size() == 1) {
        const QStringList parts = partitions.value(images.first());
        action->setText(parts.isEmpty() ? i18nc("@action unmount a disk", "Unmount %1", name(images.first()))
                                        : i18nc("@action disk (partitions)", "Unmount %1 (%2)", name(images.first()), parts.join(u", "_s)));
    } else {
        QStringList names;
        for (const QString &image : std::as_const(images)) {
            names << name(image);
        }
        action->setText(i18n("Unmount All Amiga Disks (%1)", names.join(u", "_s)));
    }
}

void MainWindow::unmountAmigaDisk()
{
    auto status = [this](const QString &message) {
        statusBar()->show();
        statusBar()->showMessage(message, 4000);
        QTimer::singleShot(4100, statusBar(), &QWidget::hide);
    };
    const QList<AmigaMounts::Mount> targets = unmountTargets();
    if (targets.isEmpty()) {
        status(i18n("No Amiga disk is mounted"));
        return;
    }
    if (FileOps::busy()) {
        KMessageBox::information(this, i18n("Files are still being copied or moved. Unmount the disk once that is done."));
        return;
    }

    // The panes leave the partitions, to the list they were opened from.
    for (Pane *pane : {m_left, m_right}) {
        for (const AmigaMounts::Mount &mount : std::as_const(targets)) {
            if (pane->showsMount(mount.mountPoint)) {
                QUrl select;
                const QUrl url = AmigaMounts::leaveUrl(mount, select);
                pane->setUrl(url, select);
                break;
            }
        }
    }

    QStringList unmounted;
    QStringList failed;
    bool card = false;
    for (const AmigaMounts::Mount &mount : std::as_const(targets)) {
        const QString image = QFileInfo(mount.image).fileName();
        const QString name = mount.partition.isEmpty() ? image : i18nc("partition (disk)", "%1 (%2)", mount.partition, image);
        QString error;
        if (AmigaMounts::unmount(mount.mountPoint, error)) {
            unmounted << name;
            card = card || AmigaRdb::isBlockDevice(mount.image);
        } else {
            failed << i18nc("disk: reason", "%1: %2", name, error);
        }
    }
    if (!failed.isEmpty()) {
        KMessageBox::error(this,
                           i18n("Could not unmount:\n%1\n\nClose the files from the disk in other programs, then try again.", failed.join(u'\n')));
    }
    if (!unmounted.isEmpty()) {
        const QString names = unmounted.join(u", "_s);
        status(card && failed.isEmpty() ? i18n("Unmounted %1. The card can be removed.", names) : i18n("Unmounted %1", names));
    }
}

Pane *MainWindow::activePane() const
{
    return m_active;
}

Pane *MainWindow::otherPane() const
{
    return m_active == m_left ? m_right : m_left;
}

void MainWindow::setActivePane(Pane *pane)
{
    m_active = pane;
    pane->setActive(true);
    otherPane()->setActive(false);
    updateWindowTitle();
}

void MainWindow::updateWindowTitle()
{
    const QUrl url = m_active->url();
    QString name = url.adjusted(QUrl::StripTrailingSlash).fileName();
    if (name.isEmpty()) {
        name = url.toDisplayString(QUrl::PreferLocalFile);
    }
    setCaption(name);
}

void MainWindow::switchPane()
{
    Pane *next = otherPane();
    setActivePane(next);
    next->focusView();
}

void MainWindow::swapPanes()
{
    const QUrl left = m_left->url();
    const QUrl right = m_right->url();
    m_left->setUrl(right);
    m_right->setUrl(left);
}

void MainWindow::syncPanes()
{
    otherPane()->setUrl(activePane()->url());
}

void MainWindow::viewFile()
{
    const KFileItem item = activePane()->currentItem();
    if (item.isNull()) {
        return;
    }
    if (item.isDir()) {
        activePane()->setUrl(item.targetUrl());
        return;
    }
    ViewerPlugin *viewer = ViewerLoader::instance()->viewer();
    if (!viewer || !viewer->view(item, this)) {
        auto *job = new KIO::OpenUrlJob(item.targetUrl(), item.mimetype());
        job->setUiDelegate(KIO::createDefaultJobUiDelegate(KJobUiDelegate::AutoHandlingEnabled, this));
        job->start();
    }
}

void MainWindow::editFile()
{
    FileOps::edit(activePane()->currentItem(), this);
}

void MainWindow::copyFiles()
{
    FileOps::copyOrMove(activePane()->targetItems(), otherPane()->url(), false, this);
    activePane()->clearSelection();
}

void MainWindow::moveFiles()
{
    FileOps::copyOrMove(activePane()->targetItems(), otherPane()->url(), true, this);
    activePane()->clearSelection();
}

void MainWindow::renameFiles()
{
    Pane *pane = activePane();
    FileOps::rename(pane->targetItems(), this, [pane](const QList<QUrl> &urls) {
        if (!urls.isEmpty()) {
            pane->selectUrlWhenListed(urls.first());
        }
    });
}

void MainWindow::createDiskImage()
{
    Pane *pane = activePane();
    if (!pane->url().isLocalFile()) {
        KMessageBox::information(this, i18n("New disk images can only be created in a local folder."));
        return;
    }
    auto *dialog = new NewDiskDialog(pane->url().toLocalFile(), this);
    connect(dialog, &NewDiskDialog::created, pane, &Pane::selectUrlWhenListed);
    connect(dialog, &QDialog::finished, this, &MainWindow::restoreFocusAfterPopup);
    dialog->open();
}

void MainWindow::showSettings()
{
    auto *dialog = new SettingsDialog(this);
    connect(dialog, &QDialog::finished, this, &MainWindow::restoreFocusAfterPopup);
    dialog->open();
}

void MainWindow::createFolder()
{
    Pane *pane = activePane();
    FileOps::createFolder(pane->url(), this, [pane](const QUrl &url) {
        pane->selectUrlWhenListed(url);
    });
}

void MainWindow::trashFiles()
{
    FileOps::trashOrDelete(activePane()->targetItems(), false, this);
}

void MainWindow::deleteFiles()
{
    FileOps::trashOrDelete(activePane()->targetItems(), true, this);
}

void MainWindow::showProperties()
{
    KFileItemList items = activePane()->targetItems();
    if (items.isEmpty()) {
        items << KFileItem(activePane()->url());
    }
    FileOps::showProperties(items, this);
}

void MainWindow::openTerminal()
{
    FileOps::openTerminal(activePane()->url(), this);
}

void MainWindow::copyLocation()
{
    QStringList paths;
    for (const KFileItem &item : activePane()->targetItems()) {
        paths << item.url().toDisplayString(QUrl::PreferLocalFile);
    }
    if (paths.isEmpty()) {
        paths << activePane()->url().toDisplayString(QUrl::PreferLocalFile);
    }
    QApplication::clipboard()->setText(paths.join(u'\n'));
    statusBar()->show();
    statusBar()->showMessage(i18np("Copied 1 location", "Copied %1 locations", paths.count()), 2500);
    QTimer::singleShot(2600, statusBar(), &QWidget::hide);
}

void MainWindow::selectAll()
{
    activePane()->selectAll();
}

void MainWindow::selectNone()
{
    activePane()->clearSelection();
}

void MainWindow::invertSelection()
{
    activePane()->invertSelection();
}

void MainWindow::reload()
{
    activePane()->reload();
}

void MainWindow::goUp()
{
    activePane()->goUp();
}

void MainWindow::goBack()
{
    activePane()->goBack();
}

void MainWindow::goForward()
{
    activePane()->goForward();
}

void MainWindow::goHome()
{
    activePane()->goHome();
}

void MainWindow::stepInto()
{
    activePane()->stepIntoCurrent();
}

void MainWindow::openInPane(Pane *target)
{
    // As in Total Commander: the folder, archive or disk under the cursor opens in the
    // left or right pane; the cursor stays where it is. With no item, the folder shown.
    const KFileItem item = activePane()->currentItem();
    if (item.isNull()) {
        target->setUrl(activePane()->url());
    } else {
        target->stepInto(item);
    }
}

void MainWindow::openInLeftPane()
{
    openInPane(m_left);
}

void MainWindow::openInRightPane()
{
    openInPane(m_right);
}

void MainWindow::editLocation()
{
    activePane()->editLocation();
}

void MainWindow::toggleHiddenFiles(bool show)
{
    m_left->setShowHiddenFiles(show);
    m_right->setShowHiddenFiles(show);
}

void MainWindow::showCommandPalette()
{
    updateUnmountAction();
    QList<PaletteEntry> entries;
    const QList<QAction *> actions = actionCollection()->actions();
    for (QAction *action : actions) {
        if (action->objectName() == u"command_palette"_s || !action->isEnabled() || action->text().isEmpty() || action->isSeparator()) {
            continue;
        }
        QString text = KLocalizedString::removeAcceleratorMarker(action->text());
        if (action->isCheckable()) {
            text += action->isChecked() ? i18n(" (on)") : i18n(" (off)");
        }
        entries.append({action->icon(), text, action->shortcut().toString(QKeySequence::NativeText), [action] {
                            action->trigger();
                        }});
    }
    auto *palette = new CommandPalette(i18n("Type a command…"), entries, this);
    connect(palette, &QDialog::finished, this, &MainWindow::restoreFocusAfterPopup);
    palette->popup();
}

void MainWindow::restoreFocusAfterPopup()
{
    // An entry may open a dialog (rename, new folder…); only refocus when nothing else took over.
    QTimer::singleShot(0, this, [this] {
        if (QApplication::activeModalWidget() == nullptr && QApplication::activePopupWidget() == nullptr) {
            activePane()->focusView();
        }
    });
}

void MainWindow::showPlaces()
{
    QList<PaletteEntry> entries;
    for (int row = 0; row < m_places->rowCount(); ++row) {
        const QModelIndex index = m_places->index(row, 0);
        const QUrl url = m_places->url(index);
        if (m_places->isHidden(index) || url.isEmpty() || m_places->setupNeeded(index)) {
            continue;
        }
        entries.append({m_places->icon(index), m_places->text(index), url.toDisplayString(QUrl::PreferLocalFile), [this, url] {
                            activePane()->setUrl(url);
                            activePane()->focusView();
                        }});
    }
    auto *palette = new CommandPalette(i18n("Go to place…"), entries, this);
    connect(palette, &QDialog::finished, this, &MainWindow::restoreFocusAfterPopup);
    palette->popup();
}

void MainWindow::addAmigaDisksPlace()
{
#ifdef Q_OS_LINUX
    // Disks with Amiga partitions (CF and SD cards) have no volume KDE could list under
    // Devices, so Places gets an entry leading to them. It is added once, and only this
    // app shows it: other KDE apps can't open amifuse:/. Removed from Places, it stays
    // removed.
    const QString icon = u"korinafm-amiga-check"_s;
    QUrl url;
    url.setScheme(AmigaMounts::Protocol);
    url.setPath(u"/dev"_s);
    const QModelIndex closest = m_places->closestItem(url);
    const bool exists = closest.isValid() && m_places->url(closest).matches(url, QUrl::StripTrailingSlash);

    // The entry once had a generic card icon, then an Amiga "A": one still showing either
    // gets the current one.
    const QString oldIcon = exists ? m_places->bookmarkForIndex(closest).icon() : QString();
    if (oldIcon == u"media-flash"_s || oldIcon == u"korinafm-amiga"_s) {
        m_places->editPlace(closest, m_places->text(closest), url, icon, QCoreApplication::applicationName());
    }

    KConfigGroup state = KSharedConfig::openStateConfig()->group(u"AmigaDisks"_s);
    if (state.readEntry("PlaceAdded", false)) {
        return;
    }
    if (!exists) {
        m_places->addPlace(i18n("Amiga Disks"), url, icon, QCoreApplication::applicationName());
    }
    state.writeEntry("PlaceAdded", true);
    state.sync();
#endif
}

void MainWindow::addPlace()
{
    const QUrl url = activePane()->url();
    const QModelIndex closest = m_places->closestItem(url);
    statusBar()->show();
    if (closest.isValid() && m_places->url(closest).matches(url, QUrl::StripTrailingSlash)) {
        statusBar()->showMessage(i18n("“%1” is already in Places", m_places->text(closest)), 2500);
    } else {
        QString name = url.adjusted(QUrl::StripTrailingSlash).fileName();
        if (name.isEmpty()) {
            name = url.toDisplayString(QUrl::PreferLocalFile);
        }
        m_places->addPlace(name, url);
        statusBar()->showMessage(i18n("Added “%1” to Places", name), 2500);
    }
    QTimer::singleShot(2600, statusBar(), &QWidget::hide);
}

void MainWindow::showContextMenu(Pane *pane, const QPoint &globalPos, bool onItem)
{
    auto *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    auto action = [this](const char *name) {
        return actionCollection()->action(QString::fromLatin1(name));
    };

    if (onItem) {
        const KFileItemList items = pane->targetItems();
        const KFileItemListProperties properties(items);

        auto *fileActions = new KFileItemActions(menu);
        fileActions->setParentWidget(this);
        fileActions->setItemListProperties(properties);

        menu->addAction(action("file_view"));
        menu->addAction(action("file_edit"));
        fileActions->insertOpenWithActionsTo(nullptr, menu, {});
        menu->addSeparator();
        menu->addAction(action("file_copy"));
        menu->addAction(action("file_move"));
        menu->addAction(action("file_rename"));
        menu->addAction(action("copy_location"));
        menu->addSeparator();
        menu->addAction(action("file_trash"));
        menu->addAction(action("file_delete"));
        menu->addSeparator();
        fileActions->addActionsTo(menu);
        menu->addSeparator();
        if (!amigaMountsAt(pane).isEmpty()) {
            updateUnmountAction();
            menu->addAction(action("amiga_unmount"));
        }
        menu->addAction(action("file_properties"));
    } else {
        menu->addAction(action("file_mkdir"));
        menu->addAction(action("open_terminal"));
        menu->addAction(action("copy_location"));
        menu->addSeparator();
        menu->addAction(action("show_hidden"));
        menu->addAction(action("reload"));
        menu->addSeparator();
        if (!amigaMountsAt(pane).isEmpty()) {
            updateUnmountAction();
            menu->addAction(action("amiga_unmount"));
        }
        menu->addAction(action("file_properties"));
    }
    menu->popup(globalPos);
}
