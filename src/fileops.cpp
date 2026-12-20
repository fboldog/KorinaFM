// SPDX-FileCopyrightText: 2026 Ferenc Boldog
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
#include "fileops.h"
#include "amigamounts.h"

#include <KIO/CopyJob>
#include <KIO/DeleteOrTrashJob>
#include <KIO/FileUndoManager>
#include <KIO/JobUiDelegate>
#include <KIO/JobUiDelegateFactory>
#include <KIO/MkpathJob>
#include <KIO/OpenUrlJob>
#include <KIO/RenameFileDialog>
#include <KJobWidgets>
#include <KLocalizedString>
#include <KMessageBox>
#include <KPropertiesDialog>
#include <KStandardGuiItem>
#include <KTerminalLauncherJob>
#include <kio/askuseractioninterface.h>
#include <kio/widgetsaskuseractionhandler.h>

#include <QApplication>
#include <QDateTime>
#include <QDialog>
#include <QFile>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMimeDatabase>
#include <QPushButton>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <optional>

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

// Enter clicks the button it is installed on. A tool button only reacts to Space, and in a
// dialog Enter goes to the default button instead (Cancel in KIO's conflict dialog).
class EnterClicks : public QObject
{
public:
    explicit EnterClicks(QToolButton *button)
        : QObject(button)
        , m_button(button)
    {
        button->installEventFilter(this);
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched == m_button && event->type() == QEvent::KeyPress) {
            const int key = static_cast<QKeyEvent *>(event)->key();
            if (key == Qt::Key_Return || key == Qt::Key_Enter) {
                m_button->click();
                return true;
            }
        }
        return QObject::eventFilter(watched, event);
    }

private:
    QToolButton *m_button;
};

// KIO's conflict dialog puts the focus in the new-name field. Move it to Overwrite (Write
// Into for folders), so Enter overwrites. Typing a new name still works after a click or
// Tab into the field. The button has no object name, so it is found by its label, taken
// from the same translations KIO uses, which works in any language. If KIO changes the
// dialog and no button matches, the dialog is left as it is.
void focusOverwrite(QWidget *dialog)
{
    const QString overwrite = KStandardGuiItem::overwrite().text();
    const QString writeInto = i18ndc("kio6", "Write files into an existing folder", "&Write Into");
    for (QToolButton *button : dialog->findChildren<QToolButton *>()) {
        if (button->isEnabled() && (button->text() == overwrite || button->text() == writeInto)) {
            button->setFocus();
            new EnterClicks(button);
            return;
        }
    }
}

// KDE's own conflict dialogs, with the focus on Overwrite, except that overwriting a file on a disk mounted with AmiFUSE
// deletes the old file first. KIO overwrites by writing name.part and renaming it over the
// old file while it is still open; AmiFUSE refuses that rename (an open Amiga file is
// locked), so the copy fails and leaves the .part file behind. A new file is written in
// place, as when nothing is overwritten.
class AmigaOverwrites : public KIO::AskUserActionInterface
{
public:
    explicit AmigaOverwrites(QObject *parent)
        : KIO::AskUserActionInterface(parent)
        , m_dialogs(new KIO::WidgetsAskUserActionHandler(this))
    {
        connect(m_dialogs, &AskUserActionInterface::askUserRenameResult, this, [this](KIO::RenameDialog_Result result, const QUrl &newUrl, KJob *job) {
            answer(result, newUrl, job);
        });
        connect(m_dialogs, &AskUserActionInterface::askUserSkipResult, this, &AskUserActionInterface::askUserSkipResult);
        connect(m_dialogs, &AskUserActionInterface::askUserDeleteResult, this, &AskUserActionInterface::askUserDeleteResult);
        connect(m_dialogs, &AskUserActionInterface::messageBoxResult, this, &AskUserActionInterface::messageBoxResult);
        connect(m_dialogs, &AskUserActionInterface::askIgnoreSslErrorsResult, this, &AskUserActionInterface::askIgnoreSslErrorsResult);
    }

    void askUserRename(KJob *job,
                       const QString &title,
                       const QUrl &src,
                       const QUrl &dest,
                       KIO::RenameDialog_Options options,
                       KIO::filesize_t sizeSrc,
                       KIO::filesize_t sizeDest,
                       const QDateTime &ctimeSrc,
                       const QDateTime &ctimeDest,
                       const QDateTime &mtimeSrc,
                       const QDateTime &mtimeDest) override
    {
        m_dest = dest;
        m_destIsNewer = mtimeSrc.isValid() && mtimeDest.isValid() && mtimeDest >= mtimeSrc;
        m_amigaFile = !(options & KIO::RenameDialog_DestIsDirectory) && dest.isLocalFile() && AmigaMounts::mountOf(dest.toLocalFile());
        if (m_amigaFile && m_forAll) {
            // "Overwrite All" was answered as Overwrite, so the job asks for each file.
            const KIO::RenameDialog_Result result = *m_forAll;
            QTimer::singleShot(0, this, [this, result, job] {
                answer(result, {}, job);
            });
            return;
        }
        // KIO creates and shows the dialog before askUserRename() returns.
        const QList<QWidget *> before = QApplication::topLevelWidgets();
        m_dialogs->askUserRename(job, title, src, dest, options, sizeSrc, sizeDest, ctimeSrc, ctimeDest, mtimeSrc, mtimeDest);
        for (QWidget *window : QApplication::topLevelWidgets()) {
            if (window->inherits("KIO::RenameDialog") && !before.contains(window)) {
                focusOverwrite(window);
            }
        }
    }

    void askUserSkip(KJob *job, KIO::SkipDialog_Options options, const QString &errorText) override
    {
        m_dialogs->askUserSkip(job, options, errorText);
    }

    void askUserDelete(const QList<QUrl> &urls, DeletionType deletionType, ConfirmationType confirmationType, QWidget *parent) override
    {
        m_dialogs->askUserDelete(urls, deletionType, confirmationType, parent);
    }

    void requestUserMessageBox(MessageDialogType type,
                               const QString &text,
                               const QString &title,
                               const QString &primaryActionText,
                               const QString &secondaryActionText,
                               const QString &primaryActionIconName,
                               const QString &secondaryActionIconName,
                               const QString &dontAskAgainName,
                               const QString &details,
                               QWidget *parent) override
    {
        m_dialogs->requestUserMessageBox(type,
                                         text,
                                         title,
                                         primaryActionText,
                                         secondaryActionText,
                                         primaryActionIconName,
                                         secondaryActionIconName,
                                         dontAskAgainName,
                                         details,
                                         parent);
    }

    void askIgnoreSslErrors(const QVariantMap &sslErrorData, QWidget *parent) override
    {
        m_dialogs->askIgnoreSslErrors(sslErrorData, parent);
    }

private:
    void answer(KIO::RenameDialog_Result result, const QUrl &newUrl, KJob *job)
    {
        if (m_amigaFile) {
            if (result == KIO::Result_OverwriteAll || result == KIO::Result_OverwriteWhenOlder) {
                m_forAll = result;
            }
            if (result == KIO::Result_OverwriteWhenOlder && m_destIsNewer) {
                result = KIO::Result_Skip;
            } else if (result == KIO::Result_Overwrite || result == KIO::Result_OverwriteAll || result == KIO::Result_OverwriteWhenOlder) {
                QFile::remove(m_dest.toLocalFile());
                result = KIO::Result_Overwrite;
            }
        }
        Q_EMIT askUserRenameResult(result, newUrl, job);
    }

    KIO::WidgetsAskUserActionHandler *m_dialogs;
    QUrl m_dest;
    bool m_destIsNewer = false;
    bool m_amigaFile = false;
    std::optional<KIO::RenameDialog_Result> m_forAll;
};

// KIO's dialogs with other interfaces (its constructor taking them is protected).
class JobUiDelegate : public KIO::JobUiDelegate
{
public:
    JobUiDelegate(QWidget *window, const QList<QObject *> &interfaces)
        : KIO::JobUiDelegate(KJobUiDelegate::AutoHandlingEnabled, window, interfaces)
    {
    }
};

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
    resolveConflicts(job, window);
    KIO::FileUndoManager::self()->recordCopyJob(job);
}

void FileOps::resolveConflicts(KIO::CopyJob *job, QWidget *window)
{
    job->setUiDelegate(new JobUiDelegate(window, {new AmigaOverwrites(job)}));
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
