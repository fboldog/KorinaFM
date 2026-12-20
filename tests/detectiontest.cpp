// SPDX-FileCopyrightText: 2026 Ferenc Boldog
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
// Which files Enter browses as archives, and through which protocol.

#include "amigadiskwriter.h"
#include "amigamounts.h"
#include "amigardbwriter.h"
#include "amigalha.h"
#include "archives.h"

#include <KProtocolInfo>

#include <QFile>
#include <QMimeDatabase>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <archive.h>
#include <archive_entry.h>

using namespace Qt::StringLiterals;

class DetectionTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void detect_data();
    void detect();
    void lhaWithAnyName_data();
    void lhaWithAnyName();
    void lhaWithLatin1Names();
    void normalized();

private:
    QString writeArchive(const QString &name, const char *format, const char *filter, const QList<std::pair<QByteArray, QByteArray>> &files);
    QString writeFile(const QString &name, const QByteArray &content);
    QString protocolOf(const QString &path) const;
    QString browseProtocolOf(const QString &path) const;

    QTemporaryDir m_dir;
    QString m_lha; // an LHA archive made by the lha tool, if installed
};

void DetectionTest::initTestCase()
{
    QVERIFY(m_dir.isValid());
    const QString tool = QStandardPaths::findExecutable(u"lha"_s);
    if (!tool.isEmpty()) {
        writeFile(u"lha-src/ReadMe"_s, "hello\n");
        QProcess lha;
        lha.setWorkingDirectory(m_dir.filePath(u"lha-src"_s));
        lha.start(tool, {u"-aq"_s, m_dir.filePath(u"made.lha"_s), u"ReadMe"_s});
        QVERIFY(lha.waitForFinished());
        QCOMPARE(lha.exitCode(), 0);
        m_lha = m_dir.filePath(u"made.lha"_s);
    }
}

QString DetectionTest::writeFile(const QString &name, const QByteArray &content)
{
    const QString path = m_dir.filePath(name);
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return {};
    }
    file.write(content);
    return path;
}

QString DetectionTest::writeArchive(const QString &name, const char *format, const char *filter, const QList<std::pair<QByteArray, QByteArray>> &files)
{
    const QString path = m_dir.filePath(name);
    archive *a = archive_write_new();
    archive_write_set_format_by_name(a, format);
    if (filter) {
        archive_write_add_filter_by_name(a, filter);
    }
    if (archive_write_open_filename(a, QFile::encodeName(path).constData()) != ARCHIVE_OK) {
        archive_write_free(a);
        return {};
    }
    for (const auto &[entryName, content] : files) {
        archive_entry *entry = archive_entry_new();
        archive_entry_set_pathname(entry, entryName.constData());
        archive_entry_set_size(entry, content.size());
        archive_entry_set_filetype(entry, AE_IFREG);
        archive_entry_set_perm(entry, 0644);
        archive_write_header(a, entry);
        archive_write_data(a, content.constData(), content.size());
        archive_entry_free(entry);
    }
    archive_write_close(a);
    archive_write_free(a);
    return path;
}

QString DetectionTest::protocolOf(const QString &path) const
{
    // The same type KFileItem reports: by name and content.
    return Archives::protocolFor(path, QMimeDatabase().mimeTypeForFile(path).name());
}

QString DetectionTest::browseProtocolOf(const QString &path) const
{
    return Archives::browseProtocolFor(path, QMimeDatabase().mimeTypeForFile(path).name());
}

void DetectionTest::detect_data()
{
    QTest::addColumn<QString>("path");
    QTest::addColumn<QString>("protocol"); // Enter
    QTest::addColumn<QString>("stepInto"); // Ctrl+Down

    const QList<std::pair<QByteArray, QByteArray>> files{{"a.txt", "aaa\n"}, {"dir/b.txt", "bbb\n"}};
    QTest::newRow("zip -> KDE zip") << writeArchive(u"a.zip"_s, "zip", nullptr, files) << u"zip"_s << u"zip"_s;
    QTest::newRow("tar.gz -> KDE tar") << writeArchive(u"a.tar.gz"_s, "pax", "gzip", files) << u"tar"_s << u"tar"_s;
    QTest::newRow("iso -> libarchive") << writeArchive(u"a.iso"_s, "iso9660", nullptr, files) << Archives::LibArchiveProtocol << Archives::LibArchiveProtocol;
    QTest::newRow("cpio -> libarchive") << writeArchive(u"a.cpio"_s, "cpio", nullptr, files) << Archives::LibArchiveProtocol << Archives::LibArchiveProtocol;
    // Qt recognises zip content by its magic bytes, so KDE's zip worker takes it.
    QTest::newRow("zip without extension -> KDE zip") << writeArchive(u"zipnoext"_s, "zip", nullptr, files) << u"zip"_s << u"zip"_s;
    QTest::newRow("cpio without extension -> libarchive") << writeArchive(u"cpionoext"_s, "cpio", nullptr, files) << Archives::LibArchiveProtocol << Archives::LibArchiveProtocol;

    // An OpenDocument file is a zip inside: Enter opens it in its application, Ctrl+Down
    // browses the zip.
    QTest::newRow("odt is a document") << writeArchive(u"letter.odt"_s,
                                                       "zip",
                                                       nullptr,
                                                       {{"mimetype", "application/vnd.oasis.opendocument.text"}, {"content.xml", "<x/>"}})
                                        << QString() << u"zip"_s;

    // Amiga floppies, by content: Enter opens them in the emulator; AmigaDOS disks can be
    // stepped into.
    const QByteArray disk = AmigaDiskWriter().write({{"ReadMe", "hi\n"}}, true);
    QTest::newRow("adf") << writeFile(u"disk.adf"_s, disk) << QString() << Archives::AmigaDiskProtocol;
    QTest::newRow("adf with another name") << writeFile(u"Workbench_Disk"_s, disk) << QString() << Archives::AmigaDiskProtocol;
    QTest::newRow("adz") << writeFile(u"disk.adz"_s, gzipped(disk)) << QString() << Archives::AmigaDiskProtocol;
    QByteArray noRoot = disk;
    noRoot.replace(880 * 512, 512, QByteArray(512, '\0'));
    QTest::newRow("adf with a boot loader only") << writeFile(u"game.adf"_s, noRoot) << QString() << QString();
    QTest::newRow("adf without file system") << writeFile(u"blank.adf"_s, QByteArray(880 * 1024, '\0')) << QString() << QString();
    QByteArray longNames = disk;
    longNames[3] = 7;
    QTest::newRow("adf with long names (DOS7)") << writeFile(u"dos7.adf"_s, longNames) << QString() << Archives::AmigaDiskProtocol;
    QByteArray unknownType = disk;
    unknownType[3] = 8;
    QTest::newRow("adf with an unknown DOS type") << writeFile(u"dos8.adf"_s, unknownType) << QString() << QString();
    // A partition hardfile (no RDB) of any size, with its root block in the middle: read
    // natively like a floppy. Here the floppy's root block moved to block 4096 of 8192.
    QByteArray hardfile(8192 * 512, '\0');
    hardfile.replace(0, 512, disk.left(512));
    hardfile.replace(4096 * 512, 512, disk.mid(880 * 512, 512));
    QTest::newRow("partition hardfile") << writeFile(u"work.hdf"_s, hardfile) << QString() << Archives::AmigaDiskProtocol;
    QByteArray dosOnly(8192 * 512, '\0');
    dosOnly.replace(0, 4, QByteArray("DOS\1", 4));
    QTest::newRow("DOS boot block, no root") << writeFile(u"empty.hdf"_s, dosOnly) << QString() << QString();

    // Hard disks (RDB) and floppies with other file systems: Enter opens them in their
    // program, Ctrl+Down lists the partitions, which AmiFUSE mounts.
    QTest::newRow("hdf") << writeFile(u"disk.hdf"_s, AmigaRdbWriter::write({{"DH0"}, {"DH1"}})) << QString() << AmigaMounts::Protocol;
    QTest::newRow("hdf with another name") << writeFile(u"SystemDisk"_s, AmigaRdbWriter::write({{"DH0"}})) << QString() << AmigaMounts::Protocol;
    QTest::newRow("Emu68 card image") << writeFile(u"card.img"_s, AmigaRdbWriter::write({{"SDH0"}}, 64, 2048)) << QString() << AmigaMounts::Protocol;
    QByteArray pfsFloppy(901120, '\0');
    pfsFloppy.replace(0, 4, QByteArray("PFS\1", 4));
    QTest::newRow("PFS floppy") << writeFile(u"pfs.adf"_s, pfsFloppy) << QString() << AmigaMounts::Protocol;
    QTest::newRow("text file") << writeFile(u"notes.txt"_s, "just text\n") << QString() << QString();
    QTest::newRow("random binary") << writeFile(u"blob.bin"_s, QByteArray(4096, '\x5a')) << QString() << QString();
    QTest::newRow("empty file") << writeFile(u"empty"_s, QByteArray()) << QString() << QString();
    // A lone gzip'ed file is not an archive of files.
    QTest::newRow("plain gzip") << writeArchive(u"single.gz"_s, "raw", "gzip", {{"data", "hello"}}) << QString() << QString();
}

void DetectionTest::detect()
{
    QFETCH(QString, path);
    QFETCH(QString, protocol);
    QFETCH(QString, stepInto);
    QVERIFY(!path.isEmpty());
    // KDE's zip/tar workers come from kio-extras; without it libarchive takes over.
    for (QString *expected : {&protocol, &stepInto}) {
        if (!expected->isEmpty() && !Archives::isOwnProtocol(*expected) && !KProtocolInfo::isKnownProtocol(*expected)) {
            *expected = Archives::LibArchiveProtocol;
        }
    }
    const QString mime = QMimeDatabase().mimeTypeForFile(path).name();
    QVERIFY2(protocolOf(path) == protocol,
             qPrintable(u"Enter on %1 (type %2): got \"%3\", expected \"%4\""_s.arg(path, mime, protocolOf(path), protocol)));
    QVERIFY2(browseProtocolOf(path) == stepInto,
             qPrintable(u"Ctrl+Down on %1 (type %2): got \"%3\", expected \"%4\""_s.arg(path, mime, browseProtocolOf(path), stepInto)));
}

void DetectionTest::lhaWithAnyName_data()
{
    QTest::addColumn<QString>("name");
    QTest::newRow(".lha") << u"game.lha"_s;
    QTest::newRow(".lzh") << u"game.lzh"_s;
    QTest::newRow("no extension") << u"game"_s;
    QTest::newRow("wrong extension") << u"game.dat"_s;
    QTest::newRow("Amiga style name") << u"Game_v1.2_AGA"_s;
}

void DetectionTest::lhaWithAnyName()
{
    if (m_lha.isEmpty()) {
        QSKIP("lha not installed");
    }
    QFETCH(QString, name);
    const QString path = m_dir.filePath(name);
    QFile::remove(path);
    QVERIFY(QFile::copy(m_lha, path));
    QCOMPARE(protocolOf(path), Archives::LibArchiveProtocol);
}

void DetectionTest::lhaWithLatin1Names()
{
    // The first name isn't valid Shift-JIS, libarchive's default for LHA names.
    const QString path = writeFile(u"amiga"_s, amigaLha({{"espa\xf1ol/a.txt", "hola\n"}}));
    QCOMPARE(protocolOf(path), Archives::LibArchiveProtocol);
}

void DetectionTest::normalized()
{
    const QString zip = writeArchive(u"n.zip"_s, "zip", nullptr, {{"a", "a"}});
    QUrl inside = QUrl::fromLocalFile(zip + u"/a"_s);
    inside.setScheme(Archives::LibArchiveProtocol);
    QCOMPARE(Archives::normalized(inside), inside);

    QUrl outside = QUrl::fromLocalFile(m_dir.path());
    outside.setScheme(Archives::LibArchiveProtocol);
    QCOMPARE(Archives::normalized(outside), QUrl::fromLocalFile(m_dir.path()));

    QUrl root = QUrl::fromLocalFile(zip);
    root.setScheme(Archives::LibArchiveProtocol);
    QVERIFY(Archives::isArchiveRoot(root));
    QVERIFY(!Archives::isArchiveRoot(inside));

    // amifuse:/dev lists the disks with Amiga partitions, and amifuse:/ leads there; a
    // folder holding no disk image is a local folder.
    for (const QString &path : {u"/"_s, u"/dev"_s, u"/dev/"_s}) {
        QUrl disks;
        disks.setScheme(AmigaMounts::Protocol);
        disks.setPath(path);
        QCOMPARE(Archives::normalized(disks), disks);
    }
    QUrl folder = QUrl::fromLocalFile(m_dir.path());
    folder.setScheme(AmigaMounts::Protocol);
    QCOMPARE(Archives::normalized(folder), QUrl::fromLocalFile(m_dir.path()));
}

QTEST_GUILESS_MAIN(DetectionTest)

#include "detectiontest.moc"
