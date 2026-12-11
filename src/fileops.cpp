// SPDX-License-Identifier: GPL-3.0-or-later
#include "fileops.h"
#include "amigamounts.h"

#include <KIO/CopyJob>
#include <KIO/DeleteOrTrashJob>
#include <KIO/FileUndoManager>
#include <KIO/JobUiDelegateFactory>
#include <KIO/MkpathJob>
#include <KIO/OpenUrlJob>
#include <KIO/RenameFileDialog>
#include <KJobWidgets>
#include <KLocalizedString>
#include <KMessageBox>
#include <KPropertiesDialog>
#include <KTerminalLauncherJob>

#include <QDialog>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMimeDatabase>
#include <QPushButton>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace
{
int runningJobs = 0;
std::function<void()> idleCallback;

void prepareJob(KJob *job, QWidget *window)
{
    FileOps::track(job);
    KJobWidgets::setWindow(job, window);
    if (job->uiDelegate()) {
        job->uiDelegate()->setAutoErrorHandlingEnabled(true);
    }
}

QString describe(const KFileItemList &items)
{
    if (items.count() == 1) {
        return u"“"_s + items.first().text() + u"”"_s;
    }
    return i18np("1 item", "%1 items", items.count());
}

QUrl childUrl(const QUrl &parent, const QString &name)
{
    QUrl url = parent;
    QString path = url.path();
    if (!path.endsWith(u'/')) {
        path += u'/';
    }
    url.setPath(path + name);
    return url;
}
}

void FileOps::copyOrMove(const KFileItemList &items, const QUrl &defaultDestination, bool move, QWidget *window)
{
    if (items.isEmpty()) {
        return;
    }

    QDialog dialog(window);
    dialog.setWindowTitle(move ? i18nc("@title:window", "Move") : i18nc("@title:window", "Copy"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *label = new QLabel(move ? i18n("Move %1 to:", describe(items)) : i18n("Copy %1 to:", describe(items)), &dialog);
    auto *edit = new QLineEdit(defaultDestination.toDisplayString(QUrl::PreferLocalFile), &dialog);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Ok)->setText(move ? i18nc("@action:button", "Move") : i18nc("@action:button", "Copy"));
    layout->addWidget(label);
    layout->addWidget(edit);
    layout->addWidget(buttons);
    edit->setMinimumWidth(480);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    if (dialog.exec() != QDialog::Accepted || edit->text().trimmed().isEmpty()) {
        return;
    }

    const QUrl destination = QUrl::fromUserInput(edit->text().trimmed(), QString(), QUrl::AssumeLocalFile);
    const QList<QUrl> sources = items.urlList();

    KIO::CopyJob *job = nullptr;
    // A single item copied to a path that isn't an existing folder: copy under that name.
    const bool asNewName = sources.count() == 1 && destination.isLocalFile() && !QFileInfo(destination.toLocalFile()).isDir();
    if (asNewName) {
        job = move ? KIO::moveAs(sources.first(), destination) : KIO::copyAs(sources.first(), destination);
    } else {
        job = move ? KIO::move(sources, destination) : KIO::copy(sources, destination);
    }
    prepareJob(job, window);
    KIO::FileUndoManager::self()->recordCopyJob(job);
}

void FileOps::createFolder(const QUrl &parentUrl, QWidget *window, const std::function<void(const QUrl &)> &created)
{
    bool ok = false;
    const QString name = QInputDialog::getText(window,
                                               i18nc("@title:window", "New Folder"),
                                               i18n("Create a folder in %1:", parentUrl.toDisplayString(QUrl::PreferLocalFile)),
                                               QLineEdit::Normal,
                                               i18nc("default folder name", "New Folder"),
                                               &ok)
                             .trimmed();
    if (!ok || name.isEmpty()) {
        return;
    }

    const QUrl url = childUrl(parentUrl, name);
    const QUrl topLevel = childUrl(parentUrl, name.section(u'/', 0, 0, QString::SectionSkipEmpty));
    KIO::MkpathJob *job = KIO::mkpath(url, parentUrl);
    prepareJob(job, window);
    KIO::FileUndoManager::self()->recordJob(KIO::FileUndoManager::Mkpath, {}, url, job);
    QObject::connect(job, &KJob::result, window, [created, topLevel](KJob *job) {
        if (!job->error() && created) {
            created(topLevel);
        }
    });
}

void FileOps::trashOrDelete(const KFileItemList &items, bool permanently, QWidget *window)
{
    if (items.isEmpty()) {
        return;
    }
    const QList<QUrl> urls = items.urlList();
    bool canTrash = !permanently;
    for (const QUrl &url : urls) {
        // Remote locations and trash:/ itself have no trash. On a mounted Amiga disk KDE
        // would put a .Trash folder on the disk itself.
        if (!url.isLocalFile() || AmigaMounts::mountOf(url.toLocalFile())) {
            canTrash = false;
        }
    }
    // Always ask, trash included: KDE's own default only asks before deleting for good.
    using Iface = KIO::AskUserActionInterface;
    auto *job = new KIO::DeleteOrTrashJob(urls, canTrash ? Iface::Trash : Iface::Delete, Iface::ForceConfirmation, window);
    track(job);
    KJobWidgets::setWindow(job, window);
    job->start();
}

void FileOps::track(KJob *job)
{
    ++runningJobs;
    QObject::connect(job, &KJob::finished, [] {
        if (--runningJobs == 0 && idleCallback) {
            idleCallback();
        }
    });
}

bool FileOps::busy()
{
    return runningJobs > 0;
}

void FileOps::setWhenIdle(const std::function<void()> &whenIdle)
{
    idleCallback = whenIdle;
}

void FileOps::rename(const KFileItemList &items, QWidget *window, const std::function<void(const QList<QUrl> &)> &renamed)
{
    if (items.isEmpty()) {
        return;
    }
    auto *dialog = new KIO::RenameFileDialog(items, window);
    QObject::connect(dialog, &KIO::RenameFileDialog::renamingFinished, window, [renamed](const QList<QUrl> &urls) {
        if (renamed) {
            renamed(urls);
        }
    });
    dialog->open();
}

void FileOps::showProperties(const KFileItemList &items, QWidget *window)
{
    if (!items.isEmpty()) {
        KPropertiesDialog::showDialog(items, window, false);
    }
}

void FileOps::openTerminal(const QUrl &url, QWidget *window)
{
    if (!url.isLocalFile()) {
        KMessageBox::information(window, i18n("A terminal can only be opened in a local folder."));
        return;
    }
    auto *job = new KTerminalLauncherJob(QString());
    job->setWorkingDirectory(url.toLocalFile());
    prepareJob(job, window);
    job->start();
}

void FileOps::edit(const KFileItem &item, QWidget *window)
{
    if (item.isNull() || item.isDir()) {
        return;
    }
    // Text files open in the default text editor; anything else in its default app.
    const QMimeType mime = QMimeDatabase().mimeTypeForName(item.mimetype());
    const QString mimeType = mime.inherits(u"text/plain"_s) ? u"text/plain"_s : item.mimetype();
    auto *job = new KIO::OpenUrlJob(item.targetUrl(), mimeType);
    job->setUiDelegate(KIO::createDefaultJobUiDelegate(KJobUiDelegate::AutoHandlingEnabled, window));
    job->start();
}
