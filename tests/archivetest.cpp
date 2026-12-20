// SPDX-FileCopyrightText: 2026 Ferenc Boldog
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
// Lists and reads archives of several formats through the libarchive:/ KIO worker.

#include "amigadisk.h"
#include "amigadiskwriter.h"
#include "amigasettings.h"
#include "amigalha.h"

#include <KIO/CopyJob>
#include <KIO/DeleteJob>
#include <KIO/ListJob>
#include <KIO/MkdirJob>
#include <KIO/StatJob>
#include <KIO/StoredTransferJob>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRandomGenerator>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <archive.h>
#include <archive_entry.h>

using namespace Qt::StringLiterals;

class ArchiveTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void browse_data();
    void browse();
    void lha();
    void latin1Names();
    void amigaDisk_data();
    void amigaDisk();
    void amigaDiskNames();
    void xdftoolPath();
    void amigaDiskWriting();
    void amigaDiskLongNames();
    void amigaHardfile();
    void missingEntry();

private:
    QString writeArchive(const QString &name, const char *format, const char *filter);
    void checkArchive(const QString &archivePath);
    QUrl url(const QString &archivePath, const QString &inner = {}) const;
    QUrl adfUrl(const QString &diskPath, const QString &inner = {}) const;
    QStringList listNames(const QUrl &dir);

    QTemporaryDir m_dir;
    QHash<QString, QByteArray> m_files; // inner path -> content
};

void ArchiveTest::initTestCase()
{
    // The worker plugin is built into bin/kf6/kio, next to this test.
    QCoreApplication::addLibraryPath(QCoreApplication::applicationDirPath());
    QStandardPaths::setTestModeEnabled(true);
    // KIO puts its worker sockets here. In test mode on macOS it points to ~/.qttest/...,
    // which Qt does not create.
    QVERIFY(QDir().mkpath(QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation)));
    // The worker runs in its own process and reads the real korinafmrc; the environment
    // (which it inherits) overrides that for the write test.
    qputenv("KORINAFM_ADF_WRITE", "1");
    QVERIFY(m_dir.isValid());

    QByteArray blob(150000, Qt::Uninitialized);
    QRandomGenerator(42).fillRange(reinterpret_cast<quint32 *>(blob.data()), blob.size() / 4);
    m_files.insert(u"ReadMe.txt"_s, "hello from readme\n");
    m_files.insert(u"Docs/notes.txt"_s, "line1\nline2\n");
    m_files.insert(u"Docs/deep/blob.bin"_s, blob);
}

QUrl ArchiveTest::url(const QString &archivePath, const QString &inner) const
{
    QUrl u = QUrl::fromLocalFile(archivePath + (inner.isEmpty() ? u"/"_s : u'/' + inner));
    u.setScheme(u"libarchive"_s);
    return u;
}

QString ArchiveTest::writeArchive(const QString &name, const char *format, const char *filter)
{
    const QString path = m_dir.filePath(name);
    archive *a = archive_write_new();
    archive_write_set_format_by_name(a, format);
    if (filter) {
        archive_write_add_filter_by_name(a, filter);
    }
    if (archive_write_open_filename(a, QFile::encodeName(path).constData()) != ARCHIVE_OK) {
        qWarning() << archive_error_string(a);
        archive_write_free(a);
        return {};
    }
    // Only files: "Docs" and "Docs/deep" must be implied from the paths.
    for (auto it = m_files.cbegin(); it != m_files.cend(); ++it) {
        archive_entry *entry = archive_entry_new();
        archive_entry_set_pathname(entry, it.key().toUtf8().constData());
        archive_entry_set_size(entry, it.value().size());
        archive_entry_set_filetype(entry, AE_IFREG);
        archive_entry_set_perm(entry, 0644);
        archive_entry_set_mtime(entry, 1700000000, 0);
        archive_write_header(a, entry);
        archive_write_data(a, it.value().constData(), it.value().size());
        archive_entry_free(entry);
    }
    archive_write_close(a);
    archive_write_free(a);
    return path;
}

void ArchiveTest::checkArchive(const QString &archivePath)
{
    // Root listing: one file and one implied folder.
    {
        KIO::ListJob *job = KIO::listDir(url(archivePath), KIO::HideProgressInfo);
        QStringList names;
        connect(job, &KIO::ListJob::entries, this, [&names](KIO::Job *, const KIO::UDSEntryList &entries) {
            for (const KIO::UDSEntry &entry : entries) {
                names << entry.stringValue(KIO::UDSEntry::UDS_NAME);
            }
        });
        QVERIFY2(job->exec(), qPrintable(job->errorString()));
        names.removeAll(u"."_s);
        names.sort();
        QCOMPARE(names, (QStringList{u"Docs"_s, u"ReadMe.txt"_s}));
    }
    // Recursive listing reaches the deepest file.
    {
        KIO::ListJob *job = KIO::listRecursive(url(archivePath), KIO::HideProgressInfo);
        QStringList names;
        connect(job, &KIO::ListJob::entries, this, [&names](KIO::Job *, const KIO::UDSEntryList &entries) {
            for (const KIO::UDSEntry &entry : entries) {
                names << entry.stringValue(KIO::UDSEntry::UDS_NAME);
            }
        });
        QVERIFY2(job->exec(), qPrintable(job->errorString()));
        QVERIFY2(names.contains(u"Docs/deep/blob.bin"_s), qPrintable(names.join(u", "_s)));
    }
    // Stat: a folder and a file with its size.
    {
        KIO::StatJob *job = KIO::stat(url(archivePath, u"Docs/deep"_s), KIO::HideProgressInfo);
        QVERIFY2(job->exec(), qPrintable(job->errorString()));
        QVERIFY(job->statResult().isDir());

        job = KIO::stat(url(archivePath, u"Docs/deep/blob.bin"_s), KIO::HideProgressInfo);
        QVERIFY2(job->exec(), qPrintable(job->errorString()));
        QCOMPARE(job->statResult().numberValue(KIO::UDSEntry::UDS_SIZE), m_files.value(u"Docs/deep/blob.bin"_s).size());
    }
    // Content round-trips.
    for (auto it = m_files.cbegin(); it != m_files.cend(); ++it) {
        KIO::StoredTransferJob *job = KIO::storedGet(url(archivePath, it.key()), KIO::NoReload, KIO::HideProgressInfo);
        QVERIFY2(job->exec(), qPrintable(job->errorString()));
        QCOMPARE(job->data(), it.value());
    }
}

void ArchiveTest::browse_data()
{
    QTest::addColumn<QString>("name");
    QTest::addColumn<QByteArray>("format");
    QTest::addColumn<QByteArray>("filter");

    QTest::newRow("zip") << u"a.zip"_s << QByteArray("zip") << QByteArray();
    QTest::newRow("7z") << u"a.7z"_s << QByteArray("7zip") << QByteArray();
    QTest::newRow("tar.bz2") << u"a.tar.bz2"_s << QByteArray("pax") << QByteArray("bzip2");
    QTest::newRow("tar.xz") << u"a.tar.xz"_s << QByteArray("gnutar") << QByteArray("xz");
    QTest::newRow("iso") << u"a.iso"_s << QByteArray("iso9660") << QByteArray();
    QTest::newRow("cpio") << u"a.cpio"_s << QByteArray("cpio") << QByteArray();
}

void ArchiveTest::browse()
{
    QFETCH(QString, name);
    QFETCH(QByteArray, format);
    QFETCH(QByteArray, filter);
    const QString path = writeArchive(name, format.constData(), filter.isEmpty() ? nullptr : filter.constData());
    QVERIFY(!path.isEmpty());
    checkArchive(path);
}

void ArchiveTest::lha()
{
    // libarchive can't write LHA; use the lha tool when it is installed.
    const QString lhaTool = QStandardPaths::findExecutable(u"lha"_s);
    if (lhaTool.isEmpty()) {
        QSKIP("lha not installed");
    }
    const QString src = m_dir.filePath(u"lha-src"_s);
    for (auto it = m_files.cbegin(); it != m_files.cend(); ++it) {
        const QString file = src + u'/' + it.key();
        QDir().mkpath(QFileInfo(file).absolutePath());
        QFile out(file);
        QVERIFY(out.open(QIODevice::WriteOnly));
        out.write(it.value());
    }
    const QString archive = m_dir.filePath(u"a.lha"_s);
    QProcess lha;
    lha.setWorkingDirectory(src);
    lha.start(lhaTool, {u"-aq"_s, archive, u"ReadMe.txt"_s, u"Docs"_s});
    QVERIFY(lha.waitForFinished());
    QCOMPARE(lha.exitCode(), 0);
    checkArchive(archive);
}

void ArchiveTest::latin1Names()
{
    // Amiga archives store names in Latin-1; libarchive's default for LHA is Shift-JIS,
    // which garbles "français" and gives up on "español".
    const QString archive = m_dir.filePath(u"amiga.lha"_s);
    QFile out(archive);
    QVERIFY(out.open(QIODevice::WriteOnly));
    out.write(amigaLha({{"espa\xf1ol/a.txt", "hola\n"}, {"fran\xe7" "ais/b.txt", "salut\n"}}));
    out.close();

    KIO::ListJob *job = KIO::listDir(url(archive), KIO::HideProgressInfo);
    QStringList names;
    connect(job, &KIO::ListJob::entries, this, [&names](KIO::Job *, const KIO::UDSEntryList &entries) {
        for (const KIO::UDSEntry &entry : entries) {
            names << entry.stringValue(KIO::UDSEntry::UDS_NAME);
        }
    });
    QVERIFY2(job->exec(), qPrintable(job->errorString()));
    names.removeAll(u"."_s);
    names.sort();
    QCOMPARE(names, (QStringList{u"español"_s, u"français"_s}));

    KIO::StoredTransferJob *get = KIO::storedGet(url(archive, u"español/a.txt"_s), KIO::NoReload, KIO::HideProgressInfo);
    QVERIFY2(get->exec(), qPrintable(get->errorString()));
    QCOMPARE(get->data(), QByteArray("hola\n"));
}

void ArchiveTest::amigaDisk_data()
{
    QTest::addColumn<QString>("name");
    QTest::addColumn<bool>("ffs");
    QTest::addColumn<bool>("compressed");
    QTest::newRow("OFS .adf") << u"ofs.adf"_s << false << false;
    QTest::newRow("FFS .adf") << u"ffs.adf"_s << true << false;
    QTest::newRow("gzip .adz") << u"disk.adz"_s << true << true;
}

void ArchiveTest::amigaDisk()
{
    QFETCH(QString, name);
    QFETCH(bool, ffs);
    QFETCH(bool, compressed);
    QList<std::pair<QByteArray, QByteArray>> files;
    for (auto it = m_files.cbegin(); it != m_files.cend(); ++it) {
        files.append({it.key().toLatin1(), it.value()});
    }
    // blob.bin needs more than one block list (72 data blocks), on OFS and FFS alike.
    QByteArray image = AmigaDiskWriter().write(files, ffs);
    if (compressed) {
        image = gzipped(image);
    }
    const QString path = m_dir.filePath(name);
    QFile out(path);
    QVERIFY(out.open(QIODevice::WriteOnly));
    out.write(image);
    out.close();
    checkArchive(path);
}

void ArchiveTest::amigaDiskNames()
{
    const QString path = m_dir.filePath(u"names.adf"_s);
    QFile out(path);
    QVERIFY(out.open(QIODevice::WriteOnly));
    out.write(AmigaDiskWriter().write({{"espa\xf1ol.txt", "hola\n"}, {"S/Startup-sequence", "echo hi\n"}}, false));
    out.close();

    // Amiga names are Latin-1.
    KIO::ListJob *job = KIO::listDir(url(path), KIO::HideProgressInfo);
    QStringList names;
    connect(job, &KIO::ListJob::entries, this, [&names](KIO::Job *, const KIO::UDSEntryList &entries) {
        for (const KIO::UDSEntry &entry : entries) {
            names << entry.stringValue(KIO::UDSEntry::UDS_NAME);
        }
    });
    QVERIFY2(job->exec(), qPrintable(job->errorString()));
    names.removeAll(u"."_s);
    names.sort();
    QCOMPARE(names, (QStringList{u"S"_s, u"español.txt"_s}));

    // And case-insensitive, as on the Amiga.
    KIO::StoredTransferJob *get = KIO::storedGet(url(path, u"s/startup-SEQUENCE"_s), KIO::NoReload, KIO::HideProgressInfo);
    QVERIFY2(get->exec(), qPrintable(get->errorString()));
    QCOMPARE(get->data(), QByteArray("echo hi\n"));
}

QUrl ArchiveTest::adfUrl(const QString &diskPath, const QString &inner) const
{
    QUrl u = url(diskPath, inner);
    u.setScheme(u"adf"_s);
    return u;
}

QStringList ArchiveTest::listNames(const QUrl &dir)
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
    names.sort();
    return names;
}

void ArchiveTest::xdftoolPath()
{
    // The setting may name the program, or a venv (or other) folder it is installed in.
    QDir(m_dir.path()).mkpath(u"venv/bin"_s);
    const QString program = m_dir.filePath(u"venv/bin/xdftool"_s);
    QFile file(program);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("#!/bin/sh\n");
    file.close();
    QVERIFY(file.setPermissions(file.permissions() | QFileDevice::ExeOwner));

    QCOMPARE(AmigaSettings::resolveXdftool(program), program);
    QCOMPARE(AmigaSettings::resolveXdftool(m_dir.filePath(u"venv"_s)), program);
    QCOMPARE(AmigaSettings::resolveXdftool(m_dir.filePath(u"venv/bin"_s)), program);
    QCOMPARE(AmigaSettings::resolveXdftool(m_dir.filePath(u"nothing-here"_s)), QString());
    QCOMPARE(AmigaSettings::resolveXdftool(QString()), QStandardPaths::findExecutable(u"xdftool"_s));
}

void ArchiveTest::amigaDiskWriting()
{
    // Writing goes through xdftool: CI installs amitools in a venv, elsewhere it may be missing.
    if (AmigaSettings::xdftool().isEmpty()) {
        QSKIP("xdftool (amitools) not found; set KORINAFM_XDFTOOL to run this test");
    }
    const QString disk = m_dir.filePath(u"write.adf"_s);
    QFile out(disk);
    QVERIFY(out.open(QIODevice::WriteOnly));
    out.write(AmigaDiskWriter().write({{"Old.txt", "old\n"}}, true));
    out.close();

    // New folder, new file, replace a file.
    KIO::SimpleJob *mkdir = KIO::mkdir(adfUrl(disk, u"Docs"_s));
    QVERIFY2(mkdir->exec(), qPrintable(mkdir->errorString()));
    KIO::StoredTransferJob *put = KIO::storedPut(QByteArray("hello amiga\n"), adfUrl(disk, u"Docs/New file.txt"_s), -1, KIO::HideProgressInfo);
    QVERIFY2(put->exec(), qPrintable(put->errorString()));
    put = KIO::storedPut(QByteArray("again\n"), adfUrl(disk, u"Docs/New file.txt"_s), -1, KIO::HideProgressInfo);
    QVERIFY(!put->exec());
    QCOMPARE(put->error(), int(KIO::ERR_FILE_ALREADY_EXIST));
    put = KIO::storedPut(QByteArray("replaced\n"), adfUrl(disk, u"Old.txt"_s), -1, KIO::Overwrite | KIO::HideProgressInfo);
    QVERIFY2(put->exec(), qPrintable(put->errorString()));

    // Rename, then delete.
    KIO::SimpleJob *rename = KIO::rename(adfUrl(disk, u"Docs/New file.txt"_s), adfUrl(disk, u"Docs/Renamed.txt"_s), KIO::HideProgressInfo);
    QVERIFY2(rename->exec(), qPrintable(rename->errorString()));
    QCOMPARE(listNames(adfUrl(disk)), (QStringList{u"Docs"_s, u"Old.txt"_s}));
    QCOMPARE(listNames(adfUrl(disk, u"Docs"_s)), (QStringList{u"Renamed.txt"_s}));

    KIO::StoredTransferJob *get = KIO::storedGet(adfUrl(disk, u"Docs/Renamed.txt"_s), KIO::NoReload, KIO::HideProgressInfo);
    QVERIFY2(get->exec(), qPrintable(get->errorString()));
    QCOMPARE(get->data(), QByteArray("hello amiga\n"));
    get = KIO::storedGet(adfUrl(disk, u"Old.txt"_s), KIO::NoReload, KIO::HideProgressInfo);
    QVERIFY2(get->exec(), qPrintable(get->errorString()));
    QCOMPARE(get->data(), QByteArray("replaced\n"));

    KIO::DeleteJob *del = KIO::del(adfUrl(disk, u"Docs"_s), KIO::HideProgressInfo);
    QVERIFY2(del->exec(), qPrintable(del->errorString()));
    QCOMPARE(listNames(adfUrl(disk)), (QStringList{u"Old.txt"_s}));

    // Names the file system can't hold are refused with a clear message.
    put = KIO::storedPut(QByteArray("x"), adfUrl(disk, u"A name that is much too long for FFS.txt"_s), -1, KIO::HideProgressInfo);
    QVERIFY(!put->exec());
    QVERIFY2(put->errorString().contains(u"at most 30"_s), qPrintable(put->errorString()));

    // And the image stays readable by the native reader.
    AmigaDisk check;
    QString error;
    QVERIFY2(check.load(disk, &error), qPrintable(error));
    QCOMPARE(check.entries().size(), 1);
}

void ArchiveTest::amigaDiskLongNames()
{
    // AmigaOS 3.2 long file names (DOS\7): made by xdftool, read natively.
    const QString xdftool = AmigaSettings::xdftool();
    if (xdftool.isEmpty()) {
        QSKIP("xdftool (amitools) not found; set KORINAFM_XDFTOOL to run this test");
    }
    const QString disk = m_dir.filePath(u"long.adf"_s);
    const QString source = m_dir.filePath(u"long-source.txt"_s);
    QFile file(source);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("long names\n");
    file.close();
    const QString folder = u"A folder with a name longer than thirty characters"_s;
    const QString name = u"And a file name that is even longer than that one.txt"_s;
    QProcess process;
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start(xdftool, {u"-s"_s, u"+sep+"_s, disk, u"format"_s, u"LongDisk"_s, u"ffs+longname"_s, u"+sep+"_s,
                            u"makedir"_s, folder, u"+sep+"_s, u"write"_s, source, folder + u'/' + name, u"+sep+"_s,
                            u"comment"_s, folder + u'/' + name, u"a comment"_s});
    QVERIFY(process.waitForFinished(60000));
    QVERIFY2(process.exitCode() == 0, process.readAll().constData());

    QCOMPARE(listNames(adfUrl(disk)), QStringList{folder});
    QCOMPARE(listNames(adfUrl(disk, folder)), QStringList{name});
    KIO::StoredTransferJob *get = KIO::storedGet(adfUrl(disk, folder + u'/' + name), KIO::NoReload, KIO::HideProgressInfo);
    QVERIFY2(get->exec(), qPrintable(get->errorString()));
    QCOMPARE(get->data(), QByteArray("long names\n"));

    AmigaDisk check;
    QString error;
    QVERIFY2(check.load(disk, &error), qPrintable(error));
    QVERIFY(check.hasLongNames());
    QCOMPARE(check.entries().last().comment, u"a comment"_s);
}

void ArchiveTest::amigaHardfile()
{
    // A hard disk partition saved on its own (Amiberry/UAE "partition hardfile", no RDB):
    // any size, the root block in the middle. Made by xdftool, read natively.
    const QString xdftool = AmigaSettings::xdftool();
    if (xdftool.isEmpty()) {
        QSKIP("xdftool (amitools) not found; set KORINAFM_XDFTOOL to run this test");
    }
    const QString disk = m_dir.filePath(u"work.hdf"_s);
    const QString source = m_dir.filePath(u"hardfile-source.txt"_s);
    QFile file(source);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("on a hard file\n");
    file.close();
    QProcess process;
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start(xdftool, {u"-s"_s, u"+sep+"_s, disk, u"create"_s, u"size=4Mi"_s, u"+sep+"_s, u"format"_s, u"Work"_s, u"ffs"_s,
                            u"+sep+"_s, u"makedir"_s, u"Tools"_s, u"+sep+"_s, u"write"_s, source, u"Tools/note.txt"_s});
    QVERIFY(process.waitForFinished(60000));
    QVERIFY2(process.exitCode() == 0, process.readAll().constData());
    QCOMPARE(QFileInfo(disk).size(), qint64(4 * 1024 * 1024));

    QVERIFY(AmigaDisk::isDiskImage(disk));
    QCOMPARE(listNames(adfUrl(disk)), QStringList{u"Tools"_s});
    KIO::StoredTransferJob *get = KIO::storedGet(adfUrl(disk, u"Tools/note.txt"_s), KIO::NoReload, KIO::HideProgressInfo);
    QVERIFY2(get->exec(), qPrintable(get->errorString()));
    QCOMPARE(get->data(), QByteArray("on a hard file\n"));

    AmigaDisk check;
    QString error;
    QVERIFY2(check.load(disk, &error), qPrintable(error));
    QCOMPARE(check.volumeName(), u"Work"_s);
    QVERIFY(check.isFastFileSystem());
    QCOMPARE(check.entries().size(), 2);
}

void ArchiveTest::missingEntry()
{
    const QString path = writeArchive(u"missing.zip"_s, "zip", nullptr);
    KIO::StatJob *job = KIO::stat(url(path, u"nope.txt"_s), KIO::HideProgressInfo);
    QVERIFY(!job->exec());
    QCOMPARE(job->error(), int(KIO::ERR_DOES_NOT_EXIST));
}

QTEST_GUILESS_MAIN(ArchiveTest)

#include "archivetest.moc"
