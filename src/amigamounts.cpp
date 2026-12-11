// SPDX-License-Identifier: GPL-3.0-or-later
#include "amigamounts.h"
#include "amigasettings.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLockFile>
#include <QProcess>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QThread>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace
{
constexpr int MountTimeoutMs = 120 * 1000; // starting a handler under emulation can take a while
constexpr int UnmountTimeoutMs = 60 * 1000; // waits for the handler to flush

QString sourceFile(const QString &mountPoint)
{
    const QFileInfo info(mountPoint);
    return info.absolutePath() + u"/."_s + info.fileName() + u".source"_s;
}

std::optional<AmigaMounts::Mount> readSource(const QString &mountPoint)
{
    QFile file(sourceFile(mountPoint));
    if (!file.open(QIODevice::ReadOnly)) {
        return std::nullopt;
    }
    const QStringList lines = QString::fromUtf8(file.readAll()).split(u'\n');
    if (lines.size() < 2 || lines.at(0).isEmpty()) {
        return std::nullopt;
    }
    return AmigaMounts::Mount{mountPoint, lines.at(0), lines.at(1)};
}

bool writeSource(const AmigaMounts::Mount &mount)
{
    QFile file(sourceFile(mount.mountPoint));
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write((mount.image + u'\n' + mount.partition + u'\n').toUtf8()) > 0;
}

bool isMountPoint(const QString &path)
{
    const QString clean = QDir::cleanPath(path);
    const QList<QStorageInfo> volumes = QStorageInfo::mountedVolumes();
    return std::any_of(volumes.begin(), volumes.end(), [&clean](const QStorageInfo &volume) {
        return QDir::cleanPath(volume.rootPath()) == clean;
    });
}

// Every mount point named in base, mounted or not.
QList<AmigaMounts::Mount> knownMounts()
{
    QList<AmigaMounts::Mount> known;
    const QDir base(AmigaMounts::baseDir());
    for (const QString &name : base.entryList({u".*.source"_s}, QDir::Files | QDir::Hidden)) {
        const QString mountPoint = base.filePath(name.mid(1, name.size() - 1 - int(qstrlen(".source"))));
        if (const auto mount = readSource(mountPoint)) {
            known.append(*mount);
        }
    }
    return known;
}

QString runTool(const QString &program, const QStringList &arguments, int timeoutMs, bool &ok)
{
    QProcess process;
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start(program, arguments);
    ok = process.waitForStarted() && process.waitForFinished(timeoutMs) && process.exitStatus() == QProcess::NormalExit
        && process.exitCode() == 0;
    if (process.state() != QProcess::NotRunning) {
        process.kill();
        process.waitForFinished();
    }
    const QString output = QString::fromUtf8(process.readAll()).trimmed();
    if (process.error() == QProcess::FailedToStart) {
        return process.errorString();
    }
    return output;
}

// The line of amifuse's output that says what went wrong.
QString errorLine(const QString &output)
{
    const QStringList lines = output.split(u'\n', Qt::SkipEmptyParts);
    for (const QString &line : lines) {
        if (line.startsWith(u"Error:"_s)) {
            return line.mid(6).trimmed();
        }
    }
    // Otherwise its last words, e.g. "No embedded filesystem driver found for this
    // partition." and what to do about it.
    return lines.mid(std::max(0, int(lines.size()) - 2)).join(u' ').trimmed();
}

QString safeName(QString name)
{
    name.replace(u'/', u'_');
    return name.startsWith(u'.') ? u'_' + name.mid(1) : name;
}
}

QString AmigaMounts::baseDir()
{
    if (qEnvironmentVariableIsSet("KORINAFM_MOUNT_DIR")) {
        return qEnvironmentVariable("KORINAFM_MOUNT_DIR");
    }
    QString runtime = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (runtime.isEmpty()) {
        runtime = QDir::tempPath();
    }
    return runtime + u"/korinafm/amifuse"_s;
}

std::optional<AmigaMounts::Mount> AmigaMounts::mountOf(const QString &localPath)
{
    const QString base = QDir::cleanPath(baseDir()) + u'/';
    const QString path = QDir::cleanPath(localPath);
    if (!path.startsWith(base)) {
        return std::nullopt;
    }
    const QString mountPoint = base + path.mid(base.size()).section(u'/', 0, 0);
    return readSource(mountPoint);
}

QList<AmigaMounts::Mount> AmigaMounts::mounts()
{
    QList<Mount> mounted;
    for (const Mount &mount : knownMounts()) {
        if (isMountPoint(mount.mountPoint)) {
            mounted.append(mount);
        }
    }
    return mounted;
}

QString AmigaMounts::mount(const QString &image, const QString &partition, QString &error)
{
    const QString tool = AmigaSettings::amifuse();
    if (tool.isEmpty()) {
        error = QStringLiteral("AmiFUSE is needed to open this disk. Set it up in Settings → Configure KorinaFM.");
        return {};
    }
    const QString base = baseDir();
    if (!QDir().mkpath(base)) {
        error = QStringLiteral("Can't create the folder %1.").arg(base);
        return {};
    }
    // One mount at a time: both panes, or the app and the worker, may ask at once.
    QLockFile lock(base + u"/.lock"_s);
    lock.setStaleLockTime(0);
    if (!lock.tryLock(MountTimeoutMs)) {
        error = QStringLiteral("Another disk is still being mounted.");
        return {};
    }

    const QString imagePath = QFileInfo(image).canonicalFilePath();
    QString mountPoint;
    for (const Mount &known : knownMounts()) {
        if (known.image == imagePath && known.partition == partition) {
            if (isMountPoint(known.mountPoint)) {
                return known.mountPoint;
            }
            mountPoint = known.mountPoint; // mounted before: same place again
        }
    }
    if (mountPoint.isEmpty()) {
        const QString name = safeName(QFileInfo(imagePath).fileName() + (partition.isEmpty() ? QString() : u'-' + partition));
        mountPoint = base + u'/' + name;
        for (int i = 2; QFileInfo::exists(mountPoint) || QFileInfo::exists(sourceFile(mountPoint)); ++i) {
            mountPoint = base + u'/' + name + u'-' + QString::number(i);
        }
    }
    if (!QDir().mkpath(mountPoint)) {
        error = QStringLiteral("Can't create the folder %1.").arg(mountPoint);
        return {};
    }

    QStringList arguments{u"mount"_s, imagePath};
    if (!partition.isEmpty()) {
        arguments << u"--partition"_s << partition;
    }
    arguments << u"--mountpoint"_s << mountPoint;
    if (AmigaSettings::writingAllowed()) {
        arguments << u"--write"_s;
    }
    bool ok = false;
    const QString output = runTool(tool, arguments, MountTimeoutMs, ok);
    // amifuse returns once the file system answers; give the kernel a moment to list it.
    QElapsedTimer waited;
    waited.start();
    while (ok && !isMountPoint(mountPoint) && waited.elapsed() < 5000) {
        QThread::msleep(50);
    }
    if (!ok || !isMountPoint(mountPoint)) {
        QDir().rmdir(mountPoint);
        QFile::remove(sourceFile(mountPoint));
        const QString reason = errorLine(output);
        error = reason.isEmpty() ? QStringLiteral("AmiFUSE could not mount the disk.") : QStringLiteral("AmiFUSE could not mount the disk: %1").arg(reason);
        return {};
    }
    writeSource({mountPoint, imagePath, partition});
    return mountPoint;
}

bool AmigaMounts::unmount(const QString &mountPoint, QString &error)
{
    if (isMountPoint(mountPoint)) {
        bool ok = false;
        QString output;
        if (const QString tool = AmigaSettings::amifuse(); !tool.isEmpty()) {
            output = runTool(tool, {u"unmount"_s, mountPoint}, UnmountTimeoutMs, ok);
        }
        // Without AmiFUSE (its setting changed since), FUSE's own tool still unmounts.
        for (const QString &fusermount : {u"fusermount3"_s, u"fusermount"_s}) {
            if (ok || !isMountPoint(mountPoint)) {
                break;
            }
            if (const QString program = QStandardPaths::findExecutable(fusermount); !program.isEmpty()) {
                const QString fuseOutput = runTool(program, {u"-u"_s, mountPoint}, UnmountTimeoutMs, ok);
                if (output.isEmpty()) {
                    output = fuseOutput;
                }
            }
        }
        if (isMountPoint(mountPoint)) {
            const QString reason = errorLine(output);
            error = reason.isEmpty() ? QStringLiteral("The disk is still in use.") : reason;
            return false;
        }
    }
    QDir().rmdir(mountPoint);
    QFile::remove(sourceFile(mountPoint));
    return true;
}

QUrl AmigaMounts::sourceUrl(const Mount &mount, const QString &localPath)
{
    QString rest = QDir::cleanPath(localPath).mid(QDir::cleanPath(mount.mountPoint).size());
    QUrl url;
    url.setScheme(Protocol);
    url.setPath(mount.image + (mount.partition.isEmpty() ? QString() : u'/' + mount.partition) + rest);
    return url;
}
