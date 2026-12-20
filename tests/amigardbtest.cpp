// SPDX-FileCopyrightText: 2026 Ferenc Boldog
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
// Reading the partitions of Amiga hard disk images (src/amigardb.cpp), named as AmiFUSE
// mounts them.

#include "amigardb.h"
#include "amigardbwriter.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class AmigaRdbTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void partitions();
    void repeatedNames();
    void notMountedNamedLast();
    void insideMbr();
    void badChecksum();
    void foreignFloppy();
    void notADisk();
    void blockDevices();

private:
    QString writeFile(const QString &name, const QByteArray &data);
    static QStringList names(const QList<AmigaRdb::Partition> &partitions);

    QTemporaryDir m_dir;
};

QString AmigaRdbTest::writeFile(const QString &name, const QByteArray &data)
{
    const QString path = m_dir.filePath(name);
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size()) {
        return {};
    }
    return path;
}

QStringList AmigaRdbTest::names(const QList<AmigaRdb::Partition> &partitions)
{
    QStringList result;
    for (const AmigaRdb::Partition &p : partitions) {
        result << p.name;
    }
    return result;
}

void AmigaRdbTest::partitions()
{
    const QString path = writeFile(u"two.hdf"_s,
                                   AmigaRdbWriter::write({{"DH0", 0x444f5303, 1, 20, true, false},
                                                          {"Work", 0x50465303, 21, 63, false, false}}));
    QVERIFY(AmigaRdb::isMountableImage(path));
    const auto parts = AmigaRdb::partitions(path);
    QCOMPARE(names(parts), (QStringList{u"DH0"_s, u"Work"_s}));
    QCOMPARE(parts[0].dosType, u"DOS3"_s);
    QCOMPARE(parts[1].dosType, u"PFS3"_s);
    QCOMPARE(parts[0].size, quint64(20) * 32 * 512);
    QCOMPARE(parts[1].size, quint64(43) * 32 * 512);
    QVERIFY(parts[0].bootable);
    QVERIFY(!parts[1].bootable);
}

void AmigaRdbTest::repeatedNames()
{
    // AmigaOS mounts a second DH0 as DH0.1; names compare without case.
    const QString path = writeFile(u"repeated.hdf"_s, AmigaRdbWriter::write({{"DH0"}, {"dh0"}, {"DH0.1"}}));
    QCOMPARE(names(AmigaRdb::partitions(path)), (QStringList{u"DH0"_s, u"dh0.1"_s, u"DH0.1.1"_s}));
}

void AmigaRdbTest::notMountedNamedLast()
{
    // Partitions to be mounted take their names first; the one marked not to mount is
    // listed in disk order but named after them.
    AmigaRdbWriter::Part hidden{"DH0"};
    hidden.noMount = true;
    const QString path = writeFile(u"nomount.hdf"_s, AmigaRdbWriter::write({hidden, {"DH0"}}));
    const auto parts = AmigaRdb::partitions(path);
    QCOMPARE(names(parts), (QStringList{u"DH0.1"_s, u"DH0"_s}));
    QVERIFY(!parts[0].automount);
    QVERIFY(parts[1].automount);
}

void AmigaRdbTest::insideMbr()
{
    // Emu68: an MBR whose 0x76 entry holds the RDB.
    const QString path = writeFile(u"emu68.img"_s, AmigaRdbWriter::write({{"SDH0"}}, 64, 2048));
    QVERIFY(AmigaRdb::isMountableImage(path));
    QCOMPARE(names(AmigaRdb::partitions(path)), QStringList{u"SDH0"_s});
}

void AmigaRdbTest::badChecksum()
{
    QByteArray image = AmigaRdbWriter::write({{"DH0"}});
    AmigaRdbWriter::corrupt(image, 0);
    const QString path = writeFile(u"broken.hdf"_s, image);
    QVERIFY(!AmigaRdb::isMountableImage(path));
    QVERIFY(AmigaRdb::partitions(path).isEmpty());
}

void AmigaRdbTest::foreignFloppy()
{
    // A PFS floppy: AmiFUSE mounts it whole, so its one partition has no name.
    QByteArray floppy(901120, '\0');
    floppy.replace(0, 4, QByteArray("PFS\1", 4));
    const QString path = writeFile(u"pfs.adf"_s, floppy);
    QVERIFY(AmigaRdb::isMountableImage(path));
    const auto parts = AmigaRdb::partitions(path);
    QCOMPARE(parts.size(), 1);
    QVERIFY(parts[0].name.isEmpty());
    QCOMPARE(parts[0].dosType, u"PFS1"_s);

    // An AmigaDOS floppy is read natively (adf:/), not mounted.
    floppy.replace(0, 4, QByteArray("DOS\0", 4));
    QVERIFY(!AmigaRdb::isMountableImage(writeFile(u"dos.adf"_s, floppy)));
}

void AmigaRdbTest::notADisk()
{
    QVERIFY(!AmigaRdb::isMountableImage(writeFile(u"zeros.hdf"_s, QByteArray(64 * 1024, '\0'))));
    QVERIFY(!AmigaRdb::isMountableImage(writeFile(u"text.txt"_s, "RDSK is not enough\n")));
    QVERIFY(!AmigaRdb::isMountableImage(m_dir.filePath(u"missing.hdf"_s)));
}

void AmigaRdbTest::blockDevices()
{
    // Only block devices count as disks: not image files, folders or character devices.
    const QString image = m_dir.filePath(u"plain.hdf"_s);
    QFile file(image);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(QByteArray(4096, '\0'));
    file.close();
    QVERIFY(!AmigaRdb::isBlockDevice(image));
    QVERIFY(!AmigaRdb::isBlockDevice(m_dir.path()));
    QVERIFY(!AmigaRdb::isBlockDevice(u"/dev/null"_s));
    QVERIFY(!AmigaRdb::isBlockDevice(m_dir.filePath(u"missing"_s)));

    // Whatever is attached here: every disk listed is a readable block device with
    // named partitions.
    for (const AmigaRdb::Disk &disk : AmigaRdb::disks()) {
        QVERIFY2(AmigaRdb::isBlockDevice(disk.device), qPrintable(disk.device));
        QVERIFY(!disk.partitions.isEmpty());
        QVERIFY(disk.size > 0);
        QVERIFY(AmigaRdb::isMountableImage(disk.device));
    }
}

QTEST_GUILESS_MAIN(AmigaRdbTest)
#include "amigardbtest.moc"
