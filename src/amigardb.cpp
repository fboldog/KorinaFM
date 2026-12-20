// SPDX-FileCopyrightText: 2026 Ferenc Boldog
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
#include "amigardb.h"

#include <QDir>
#include <QFile>
#include <QSet>

#include <algorithm>
#include <numeric>
#include <optional>
#include <sys/stat.h>

#ifdef Q_OS_LINUX
#include <linux/fs.h>
#include <sys/ioctl.h>
#endif

using namespace Qt::StringLiterals;

namespace
{
constexpr qint64 ScanBlock = 512; // RDSK is searched in 512-byte steps
constexpr int RdbSearchBlocks = 16;
constexpr quint32 EndOfList = 0xffffffff;
constexpr quint32 PartBootable = 1;
constexpr quint32 PartNoMount = 2;
constexpr int MaxPartitions = 128; // guards against a looping list

quint32 be32(const QByteArray &data, int offset)
{
    const auto *p = reinterpret_cast<const uchar *>(data.constData() + offset);
    return quint32(p[0]) << 24 | quint32(p[1]) << 16 | quint32(p[2]) << 8 | p[3];
}

quint32 le32(const QByteArray &data, int offset)
{
    const auto *p = reinterpret_cast<const uchar *>(data.constData() + offset);
    return quint32(p[3]) << 24 | quint32(p[2]) << 16 | quint32(p[1]) << 8 | p[0];
}

// RDB blocks sum to zero over their first SummedLongs longs.
bool checksumOk(const QByteArray &block)
{
    const quint32 longs = be32(block, 4);
    if (longs < 2 || longs * 4 > quint32(block.size())) {
        return false;
    }
    quint32 sum = 0;
    for (quint32 i = 0; i < longs; ++i) {
        sum += be32(block, int(i * 4));
    }
    return sum == 0;
}

// The size of an image, or of a block device, which reports a size of 0 to stat().
qint64 sizeOf(QFile &file)
{
    if (file.size() > 0) {
        return file.size();
    }
#ifdef Q_OS_LINUX
    quint64 bytes = 0;
    if (file.handle() >= 0 && ioctl(file.handle(), BLKGETSIZE64, &bytes) == 0) {
        return qint64(bytes);
    }
#endif
    return 0;
}

QByteArray readAt(QFile &file, qint64 offset, qint64 size)
{
    if (offset < 0 || !file.seek(offset)) {
        return {};
    }
    const QByteArray data = file.read(size);
    return data.size() == size ? data : QByteArray();
}

struct RawPartition {
    QString driveName; // empty when damaged
    quint32 flags = 0;
    quint32 dosType = 0;
    quint64 size = 0;
};

// The RDB whose blocks start at base, or nothing.
std::optional<QList<RawPartition>> readRdb(QFile &file, qint64 base)
{
    for (int i = 0; i < RdbSearchBlocks; ++i) {
        const QByteArray rdsk = readAt(file, base + i * ScanBlock, ScanBlock);
        if (rdsk.isEmpty() || !rdsk.startsWith("RDSK") || !checksumOk(rdsk)) {
            continue;
        }
        const quint32 blockBytes = be32(rdsk, 0x10);
        if (blockBytes < 512 || blockBytes > 32768 || (blockBytes & (blockBytes - 1))) {
            continue;
        }
        QList<RawPartition> parts;
        QSet<quint32> seen;
        for (quint32 next = be32(rdsk, 0x1c); next != EndOfList && parts.size() < MaxPartitions && !seen.contains(next);) {
            seen.insert(next);
            const QByteArray part = readAt(file, base + qint64(next) * blockBytes, 256);
            if (part.size() < 256 || !part.startsWith("PART")) {
                break;
            }
            RawPartition raw;
            raw.flags = be32(part, 0x14);
            const int nameLength = uchar(part.at(0x24));
            if (nameLength > 0 && nameLength < 32) {
                raw.driveName = QString::fromLatin1(part.mid(0x25, nameLength));
            }
            // DosEnvVec at 0x80: block size in longs, surfaces, blocks per track, cylinders.
            const quint64 sizeBlock = be32(part, 0x80 + 1 * 4) * 4ull;
            const quint64 surfaces = be32(part, 0x80 + 3 * 4);
            const quint64 blocksPerTrack = be32(part, 0x80 + 5 * 4);
            const quint32 lowCyl = be32(part, 0x80 + 9 * 4);
            const quint32 highCyl = be32(part, 0x80 + 10 * 4);
            if (highCyl >= lowCyl) {
                raw.size = (highCyl - lowCyl + 1ull) * surfaces * blocksPerTrack * sizeBlock;
            }
            if (be32(part, 0x80) >= 16) {
                raw.dosType = be32(part, 0x80 + 16 * 4);
            }
            parts.append(raw);
            next = be32(part, 0x10);
        }
        return parts;
    }
    return std::nullopt;
}

// Every RDB of the disk, in the order AmiFUSE opens them: the disk's own (also one beside
// an MBR), then the RDB in each 0x76 MBR entry.
QList<QList<RawPartition>> readRdbs(QFile &file)
{
    QList<QList<RawPartition>> rdbs;
    if (auto own = readRdb(file, 0)) {
        rdbs.append(*own);
    }
    const QByteArray mbr = readAt(file, 0, 512);
    if (mbr.size() == 512 && uchar(mbr.at(510)) == 0x55 && uchar(mbr.at(511)) == 0xaa) {
        for (int entry = 0; entry < 4; ++entry) {
            const int at = 0x1be + entry * 16;
            if (uchar(mbr.at(at + 4)) != 0x76) {
                continue;
            }
            const qint64 start = qint64(le32(mbr, at + 8)) * 512;
            if (start == 0) {
                continue; // the disk's own RDB, read above
            }
            if (auto inEntry = readRdb(file, start)) {
                rdbs.append(*inEntry);
            }
        }
    }
    return rdbs;
}

QString uniqueName(const QString &name, const QSet<QString> &taken)
{
    if (!taken.contains(name.toLower())) {
        return name;
    }
    for (int i = 1;; ++i) {
        const QString candidate = name + u'.' + QString::number(i);
        if (!taken.contains(candidate.toLower())) {
            return candidate;
        }
    }
}

// A floppy-sized image whose boot block names a file system other than AmigaDOS.
bool isForeignFloppy(QFile &file)
{
    if (file.size() != 901120 && file.size() != 1802240) {
        return false;
    }
    const QByteArray boot = readAt(file, 0, 4);
    if (boot.size() < 4 || boot.startsWith("DOS")) {
        return false;
    }
    static const QList<QByteArray> fileSystems{"PFS", "PDS", "SFS", "muF", "muP"};
    for (const QByteArray &fs : fileSystems) {
        if (boot.startsWith(fs)) {
            return true;
        }
    }
    return false;
}
}

QString AmigaRdb::dosTypeName(quint32 dosType)
{
    QString name;
    for (int shift = 24; shift >= 0; shift -= 8) {
        const uchar c = uchar(dosType >> shift);
        if (c >= 0x20 && c < 0x7f) {
            name += QLatin1Char(char(c));
        } else if (shift == 0) {
            name += QString::number(c);
        } else {
            name += u"\\x"_s + QString::number(c, 16).rightJustified(2, u'0');
        }
    }
    return name;
}

bool AmigaRdb::isMountableImage(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || sizeOf(file) < ScanBlock) {
        return false;
    }
    if (isForeignFloppy(file)) {
        return true;
    }
    for (const auto &rdb : readRdbs(file)) {
        if (!rdb.isEmpty()) {
            return true;
        }
    }
    return false;
}

bool AmigaRdb::isBlockDevice(const QString &path)
{
    struct stat info {};
    return ::stat(QFile::encodeName(path).constData(), &info) == 0 && S_ISBLK(info.st_mode);
}

QList<AmigaRdb::Disk> AmigaRdb::disks()
{
    QList<Disk> result;
#ifdef Q_OS_LINUX
    // Not disks, or not ones to open just to look: loop devices, RAM disks, optical drives,
    // floppy drives (slow to answer), RAID and device mapper volumes, network block devices.
    static const QStringList skipped{u"loop"_s, u"ram"_s, u"zram"_s, u"sr"_s, u"fd"_s, u"md"_s, u"dm-"_s, u"nbd"_s};
    auto sysValue = [](const QString &disk, const QString &name) {
        QFile file(u"/sys/block/"_s + disk + u'/' + name);
        return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()).simplified() : QString();
    };
    const QStringList names = QDir(u"/sys/block"_s).entryList(QDir::AllEntries | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString &name : names) {
        if (std::any_of(skipped.begin(), skipped.end(), [&name](const QString &prefix) {
                return name.startsWith(prefix);
            })) {
            continue;
        }
        const QString device = u"/dev/"_s + name;
        {
            QFile file(device);
            if (!file.open(QIODevice::ReadOnly)) {
                continue; // not readable by this user, or a card reader without a card
            }
            const QList<QList<RawPartition>> rdbs = readRdbs(file);
            if (std::none_of(rdbs.begin(), rdbs.end(), [](const QList<RawPartition> &rdb) {
                    return !rdb.isEmpty();
                })) {
                continue;
            }
        }
        Disk disk;
        disk.device = device;
        disk.name = QString(sysValue(name, u"device/vendor"_s) + u' ' + sysValue(name, u"device/model"_s)).simplified();
        disk.size = sysValue(name, u"size"_s).toULongLong() * 512; // always in 512-byte sectors
        disk.removable = sysValue(name, u"removable"_s) == u"1"_s;
        disk.partitions = partitions(device);
        result.append(disk);
    }
#endif
    return result;
}

QList<AmigaRdb::Partition> AmigaRdb::partitions(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    if (isForeignFloppy(file)) {
        Partition whole;
        whole.dosType = dosTypeName(be32(readAt(file, 0, 4), 0));
        whole.size = quint64(file.size());
        return {whole};
    }

    const QList<QList<RawPartition>> rdbs = readRdbs(file);
    QList<Partition> result;
    QSet<QString> taken;
    // Named as AmigaOS mounts them: those to mount first, then the others.
    QList<std::pair<int, int>> order; // (rdb, index)
    for (const bool automount : {true, false}) {
        for (int r = 0; r < rdbs.size(); ++r) {
            for (int i = 0; i < rdbs[r].size(); ++i) {
                const RawPartition &raw = rdbs[r][i];
                if (bool(raw.flags & PartNoMount) == automount || raw.driveName.isEmpty()) {
                    continue;
                }
                Partition partition;
                partition.name = uniqueName(raw.driveName, taken);
                taken.insert(partition.name.toLower());
                partition.dosType = dosTypeName(raw.dosType);
                partition.size = raw.size;
                partition.bootable = raw.flags & PartBootable;
                partition.automount = automount;
                result.append(partition);
                order.append({r, i});
            }
        }
    }
    // Listed in disk order, whatever order they were named in.
    QList<int> byDisk(result.size());
    std::iota(byDisk.begin(), byDisk.end(), 0);
    std::sort(byDisk.begin(), byDisk.end(), [&order](int a, int b) {
        return order[a] < order[b];
    });
    QList<Partition> sorted;
    for (int index : byDisk) {
        sorted.append(result[index]);
    }
    return sorted;
}
