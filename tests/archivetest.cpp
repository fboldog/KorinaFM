// SPDX-License-Identifier: GPL-3.0-or-later
// Lists and reads archives of several formats through the libarchive:/ KIO worker.

#include "amigalha.h"

#include <KIO/ListJob>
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
    void missingEntry();

private:
    QString writeArchive(const QString &name, const char *format, const char *filter);
    void checkArchive(const QString &archivePath);
    QUrl url(const QString &archivePath, const QString &inner = {}) const;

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

void ArchiveTest::missingEntry()
{
    const QString path = writeArchive(u"missing.zip"_s, "zip", nullptr);
    KIO::StatJob *job = KIO::stat(url(path, u"nope.txt"_s), KIO::HideProgressInfo);
    QVERIFY(!job->exec());
    QCOMPARE(job->error(), int(KIO::ERR_DOES_NOT_EXIST));
}

QTEST_GUILESS_MAIN(ArchiveTest)

#include "archivetest.moc"
