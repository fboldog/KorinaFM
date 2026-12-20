// SPDX-FileCopyrightText: 2026 Ferenc Boldog
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
// Hard disk images through AmiFUSE: amifuse:/ lists partitions, entering one mounts it and
// redirects to the mount, AmigaMounts unmounts it. Needs AmiFUSE (KORINAFM_AMIFUSE: its
// program, venv or source folder, with amitools' rdbtool beside it) and a usable FUSE;
// skipped otherwise.

#include "amigamounts.h"
#include "amigardb.h"
#include "amigasettings.h"

#include <KIO/ListJob>
#include <KIO/StatJob>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QTemporaryDir>
#include <QStorageInfo>
#include <QTest>

using namespace Qt::StringLiterals;

class AmifuseTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void cleanupTestCase();
    void partitionsMatchRdbtool();
    void listPartitions();
    void mountWriteUnmount();
    void writeModeChanges();
    void busyDiskStaysMounted();
    void unknownFileSystem();

private:
    bool run(const QString &program, const QStringList &arguments);
    QUrl url(const QString &rest = {}) const;
    QStringList listNames(const QUrl &dir);
    static bool isMounted(const QString &path);

    QTemporaryDir m_dir;
    QString m_image;
    QString m_amifuse;
};

bool AmifuseTest::run(const QString &program, const QStringList &arguments)
{
    QProcess process;
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start(program, arguments);
    const bool ok = process.waitForFinished(120000) && process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
    if (!ok) {
        qWarning().noquote() << program << arguments.join(u' ') << "failed:" << process.readAll();
    }
    return ok;
}

QUrl AmifuseTest::url(const QString &rest) const
{
    QUrl result;
    result.setScheme(AmigaMounts::Protocol);
    result.setPath(m_image + (rest.isEmpty() ? QString() : u'/' + rest));
    return result;
}

QStringList AmifuseTest::listNames(const QUrl &dir)
{
    KIO::ListJob *job = KIO::listDir(dir, KIO::HideProgressInfo);
    QStringList names;
    connect(job, &KIO::ListJob::entries, this, [&names](KIO::Job *, const KIO::UDSEntryList &entries) {
        for (const KIO::UDSEntry &entry : entries) {
            names << entry.stringValue(KIO::UDSEntry::UDS_NAME);
        }
    });
    if (!job->exec()) {
        return {u"error: "_s + job->errorString()};
    }
    names.removeAll(u"."_s);
    names.removeAll(u".."_s);
    names.sort();
    return names;
}

bool AmifuseTest::isMounted(const QString &path)
{
    const QList<QStorageInfo> volumes = QStorageInfo::mountedVolumes();
    return std::any_of(volumes.begin(), volumes.end(), [&path](const QStorageInfo &volume) {
        return QDir::cleanPath(volume.rootPath()) == QDir::cleanPath(path);
    });
}

void AmifuseTest::initTestCase()
{
    QCoreApplication::addLibraryPath(QCoreApplication::applicationDirPath());
    QStandardPaths::setTestModeEnabled(true);
    QVERIFY(QDir().mkpath(QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation)));
    QVERIFY(m_dir.isValid());

    m_amifuse = AmigaSettings::amifuse();
    if (!qEnvironmentVariableIsSet("KORINAFM_AMIFUSE") || m_amifuse.isEmpty()) {
        QSKIP("Set KORINAFM_AMIFUSE to an AmiFUSE program, venv or source folder to run this test");
    }
    const QString rdbtool = QFileInfo(m_amifuse).absolutePath() + u"/rdbtool"_s;
    if (!QFileInfo(rdbtool).isExecutable()) {
        QSKIP("rdbtool (amitools) is not installed beside amifuse");
    }
    if (!QFileInfo(u"/dev/fuse"_s).isWritable() || QStandardPaths::findExecutable(u"fusermount3"_s).isEmpty()) {
        QSKIP("FUSE is not usable here");
    }

    // Everything the worker (a separate process) does follows these.
    qputenv("KORINAFM_MOUNT_DIR", QFile::encodeName(m_dir.filePath(u"mounts"_s)));
    qputenv("KORINAFM_AMIFUSE_WRITE", "1"); // mount with --write

    // A 4 MiB disk: DH0 formatted as FFS ("Work"); DH1 bootable, of a file system no
    // driver is known for.
    m_image = m_dir.filePath(u"disk.hdf"_s);
    QVERIFY(run(rdbtool,
                {m_image, u"create"_s, u"size=4Mi"_s, u"+"_s, u"init"_s, u"+"_s, u"add"_s, u"size=50%"_s, u"name=DH0"_s, u"dostype=ffs"_s,
                 u"+"_s, u"add"_s, u"size=50%"_s, u"name=DH1"_s, u"dostype=0x58595a01"_s, u"bootable"_s}));
    QVERIFY(run(m_amifuse, {u"format"_s, m_image, u"DH0"_s, u"Work"_s}));
}

void AmifuseTest::cleanupTestCase()
{
    for (const AmigaMounts::Mount &mount : AmigaMounts::mounts()) {
        QString error;
        AmigaMounts::unmount(mount.mountPoint, error);
    }
}

void AmifuseTest::partitionsMatchRdbtool()
{
    // rdbtool laid out cylinders 1-127 and 128-254 of 32 blocks each.
    const auto parts = AmigaRdb::partitions(m_image);
    QCOMPARE(parts.size(), 2);
    QCOMPARE(parts[0].name, u"DH0"_s);
    QCOMPARE(parts[1].name, u"DH1"_s);
    QCOMPARE(parts[0].dosType, u"DOS1"_s);
    QCOMPARE(parts[1].dosType, u"XYZ1"_s);
    QCOMPARE(parts[0].size, quint64(127) * 32 * 512);
    QVERIFY(!parts[0].bootable);
    QVERIFY(parts[1].bootable);
}

void AmifuseTest::listPartitions()
{
    QCOMPARE(listNames(url()), (QStringList{u"DH0"_s, u"DH1"_s}));
    QVERIFY(AmigaMounts::mounts().isEmpty()); // listing partitions mounts nothing
}

void AmifuseTest::mountWriteUnmount()
{
    // Entering a partition mounts it and redirects to the mount point.
    KIO::StatJob *stat = KIO::stat(url(u"DH0"_s), KIO::HideProgressInfo);
    QUrl redirected;
    connect(stat, &KIO::StatJob::redirection, this, [&redirected](KIO::Job *, const QUrl &to) {
        redirected = to;
    });
    QVERIFY2(stat->exec(), qPrintable(stat->errorString()));
    QVERIFY(redirected.isLocalFile());
    const QString mountPoint = redirected.toLocalFile();
    QVERIFY(isMounted(mountPoint));
    const auto mount = AmigaMounts::mountOf(mountPoint + u"/anything"_s);
    QVERIFY(mount.has_value());
    QCOMPARE(mount->partition, u"DH0"_s);
    QCOMPARE(mount->image, QFileInfo(m_image).canonicalFilePath());
    QCOMPARE(AmigaMounts::sourceUrl(*mount, mountPoint + u"/S"_s), url(u"DH0/S"_s));

    // The same partition again reuses the mount.
    QString error;
    QCOMPARE(AmigaMounts::mount(m_image, u"dh0"_s.toUpper(), error), mountPoint);

    // Written through the mount, the file survives unmounting and mounting again.
    QFile file(mountPoint + u"/hello.txt"_s);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write("hello from linux\n"), qint64(17));
    file.close();
    QCOMPARE(listNames(url(u"DH0"_s)), QStringList{u"hello.txt"_s});

    QVERIFY2(AmigaMounts::unmount(mountPoint, error), qPrintable(error));
    QVERIFY(!isMounted(mountPoint));
    QVERIFY(!QFileInfo::exists(mountPoint));
    QVERIFY(AmigaMounts::mounts().isEmpty());

    const QString again = AmigaMounts::mount(m_image, u"DH0"_s, error);
    QVERIFY2(!again.isEmpty(), qPrintable(error));
    QFile reread(again + u"/hello.txt"_s);
    QVERIFY(reread.open(QIODevice::ReadOnly));
    QCOMPARE(reread.readAll(), QByteArray("hello from linux\n"));
    reread.close();
    QVERIFY2(AmigaMounts::unmount(again, error), qPrintable(error));
}

void AmifuseTest::writeModeChanges()
{
    // With writing off a partition mounts read-only; turned on, the same partition is
    // mounted again, writable, at the same place.
    qputenv("KORINAFM_AMIFUSE_WRITE", "0");
    QString error;
    const QString readOnly = AmigaMounts::mount(m_image, u"DH0"_s, error);
    QVERIFY2(!readOnly.isEmpty(), qPrintable(error));
    QVERIFY(QStorageInfo(readOnly).isReadOnly());
    QVERIFY(!QFile(readOnly + u"/denied.txt"_s).open(QIODevice::WriteOnly));

    qputenv("KORINAFM_AMIFUSE_WRITE", "1");
    const QString writable = AmigaMounts::mount(m_image, u"DH0"_s, error);
    QCOMPARE(writable, readOnly);
    QVERIFY(isMounted(writable));
    QVERIFY(!QStorageInfo(writable).isReadOnly());
    QVERIFY2(AmigaMounts::unmount(writable, error), qPrintable(error));
}

void AmifuseTest::busyDiskStaysMounted()
{
    QString error;
    const QString mountPoint = AmigaMounts::mount(m_image, u"DH0"_s, error);
    QVERIFY2(!mountPoint.isEmpty(), qPrintable(error));
    const auto mount = AmigaMounts::mountOf(mountPoint);
    QVERIFY(mount.has_value());
    QUrl select;
    QCOMPARE(AmigaMounts::leaveUrl(*mount, select), url());
    QCOMPARE(select, url(u"DH0"_s));

    // A file open here: the disk is not pulled away from under it.
    QFile file(mountPoint + u"/busy.txt"_s);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QVERIFY(!AmigaMounts::unmount(mountPoint, error));
    QVERIFY2(error.contains(u"in use by amifusetest"_s), qPrintable(error));
    QVERIFY(isMounted(mountPoint));

    // Closed, it unmounts, and what was written is on the image once AmiFUSE has quit.
    QCOMPARE(file.write("still here\n"), qint64(11));
    file.close();
    QVERIFY2(AmigaMounts::unmount(mountPoint, error), qPrintable(error));
    QVERIFY(!isMounted(mountPoint));
    const QString again = AmigaMounts::mount(m_image, u"DH0"_s, error);
    QVERIFY2(!again.isEmpty(), qPrintable(error));
    QFile reread(again + u"/busy.txt"_s);
    QVERIFY(reread.open(QIODevice::ReadOnly));
    QCOMPARE(reread.readAll(), QByteArray("still here\n"));
    reread.close();
    QVERIFY2(AmigaMounts::unmount(again, error), qPrintable(error));
}

void AmifuseTest::unknownFileSystem()
{
    // AmiFUSE's own reason reaches the user.
    KIO::StatJob *stat = KIO::stat(url(u"DH1"_s), KIO::HideProgressInfo);
    QVERIFY(!stat->exec());
    QVERIFY2(stat->errorString().contains(u"AmiFUSE could not mount the disk: No embedded filesystem driver"_s), qPrintable(stat->errorString()));
    QVERIFY(AmigaMounts::mounts().isEmpty());
    // Nothing is left behind for a failed mount.
    QCOMPARE(QDir(qEnvironmentVariable("KORINAFM_MOUNT_DIR")).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden), QStringList());
}

QTEST_GUILESS_MAIN(AmifuseTest)
#include "amifusetest.moc"
