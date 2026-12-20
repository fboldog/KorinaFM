// SPDX-FileCopyrightText: 2026 Ferenc Boldog
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
#include "mainwindow.h"
#include "viewerloader.h"

#include <KAboutData>
#include <KIconTheme>
#include <KLocalizedString>
#include <KProtocolInfo>

#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QIcon>
#include <QAction>
#include <QKeyEvent>
#include <QPainter>
#include <QPixmap>
#include <QStandardPaths>
#include <QTimer>

using namespace Qt::StringLiterals;

int main(int argc, char **argv)
{
    KIconTheme::initTheme();
    QApplication app(argc, argv);
    // Run from the build tree: let KIO find the libarchive:/ worker built next to us
    // (it is installed into the regular plugin path otherwise).
    // Same for the F3 viewer plugin, built into bin/plugins/korinafm.
    if (const QString appDir = QCoreApplication::applicationDirPath(); QFileInfo::exists(appDir + u"/kf6/kio"_s)) {
        QCoreApplication::addLibraryPath(appDir);
        QCoreApplication::addLibraryPath(appDir + u"/plugins"_s);
    }
#ifdef KORINAFM_PLUGIN_RELDIR
    // Installed: the plugin folder of our own prefix, which Qt doesn't search when that
    // isn't Qt's prefix (e.g. ~/.local).
    else if (const QString pluginDir = QDir(appDir).absoluteFilePath(QStringLiteral(KORINAFM_PLUGIN_RELDIR)); QFileInfo::exists(pluginDir + u"/kf6/kio"_s)) {
        QCoreApplication::addLibraryPath(QDir::cleanPath(pluginDir));
    }
#endif
    KLocalizedString::setApplicationDomain("korinafm");

    KAboutData about(u"korinafm"_s,
                     i18n("KorinaFM"),
                     u"0.1.0"_s,
                     i18n("Keyboard-driven dual-pane file manager"),
                     KAboutLicense::GPL_V2);
    about.addLicense(KAboutLicense::GPL_V3); // GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
    // The desktop file name doubles as the app ID that Qt registers with the desktop portal,
    // which fails noisily when the app runs uninstalled from the build folder.
    if (!QStandardPaths::locate(QStandardPaths::ApplicationsLocation, u"org.kde.korinafm.desktop"_s).isEmpty()) {
        about.setDesktopFileName(u"org.kde.korinafm"_s);
    }
    KAboutData::setApplicationData(about);
    QApplication::setWindowIcon(QIcon::fromTheme(u"system-file-manager"_s));

    QCommandLineParser parser;
    about.setupCommandLine(&parser);
    parser.addPositionalArgument(u"folders"_s, i18n("Folders to show in the left and right pane"), u"[left] [right]"_s);
    parser.process(app);
    about.processCommandLine(&parser);

    QList<QUrl> urls;
    for (const QString &arg : parser.positionalArguments()) {
        // A URL whose scheme KIO knows (sftp:, amifuse:...) stays a URL; anything else is a
        // path. One letter is no scheme: C:\ is a Windows path.
        const QUrl url(arg);
        if (url.scheme().size() > 1 && KProtocolInfo::isKnownProtocol(url.scheme())) {
            urls << url;
        } else {
            urls << QUrl::fromUserInput(arg, QDir::currentPath(), QUrl::AssumeLocalFile);
        }
    }

    auto *window = new MainWindow(urls);
    window->show();
    // Load the F3 viewer (KTextEditor) once the window is up and the folders are listed.
    QTimer::singleShot(500, window, [] {
        ViewerLoader::instance()->preload();
    });
    // Development aids, used for screenshots and smoke tests:
    //   KORINAFM_KEYS="Down,Space,Ctrl+Shift+P"  key presses sent to the focused widget, 150 ms apart
    //                                            ("Wait" pauses a second)
    //   KORINAFM_GRAB=/path.png                   saves a picture of the window (with popups and dialogs) and quits
    const QStringList keys = qEnvironmentVariable("KORINAFM_KEYS").split(u',', Qt::SkipEmptyParts);
    int delay = 1200;
    for (const QString &key : keys) {
        if (key == u"Wait"_s) { // a second for something slow, such as mounting a disk
            delay += 1000;
            continue;
        }
        QTimer::singleShot(delay, window, [key, window] {
            const QKeySequence sequence = QKeySequence::fromString(key == u"Comma"_s ? u","_s : key);
            if (sequence.isEmpty()) {
                return;
            }
            const QKeyCombination combination = sequence[0];
            QWidget *target = QApplication::focusWidget() ? QApplication::focusWidget() : window->focusWidget();
            if (!target) {
                return;
            }
            QString text;
            if (!(combination.keyboardModifiers() & ~Qt::ShiftModifier) && combination.key() < Qt::Key_Escape) {
                text = QString(QChar(int(combination.key()))).toLower();
            }
            QKeyEvent press(QEvent::KeyPress, combination.key(), combination.keyboardModifiers(), text);
            QKeyEvent release(QEvent::KeyRelease, combination.key(), combination.keyboardModifiers(), text);
            // Shortcuts are only matched for spontaneous events; go through the shortcut map first.
            QKeyEvent override(QEvent::ShortcutOverride, combination.key(), combination.keyboardModifiers(), text);
            QApplication::sendEvent(target, &override);
            if (!override.isAccepted()) {
                for (QAction *action : window->actions()) {
                    if (action->isEnabled() && action->shortcuts().contains(sequence)) {
                        action->trigger();
                        return;
                    }
                }
            }
            QApplication::sendEvent(target, &press);
            QApplication::sendEvent(target, &release);
        });
        delay += 150;
    }
    if (const QString grabPath = qEnvironmentVariable("KORINAFM_GRAB"); !grabPath.isEmpty()) {
        const int settle = qEnvironmentVariableIsSet("KORINAFM_GRAB_DELAY") ? qEnvironmentVariableIntValue("KORINAFM_GRAB_DELAY") : 800;
        QTimer::singleShot(delay + settle, window, [window, grabPath] {
            QPixmap picture = window->grab();
            QPainter painter(&picture);
            for (QWidget *top : QApplication::topLevelWidgets()) {
                if (top != window && top->isVisible() && (top->windowType() == Qt::Popup || top->windowType() == Qt::Dialog)) {
                    painter.drawPixmap(window->mapFromGlobal(top->pos()), top->grab());
                }
            }
            painter.end();
            picture.save(grabPath);
            QApplication::quit();
        });
    }
    return app.exec();
}
