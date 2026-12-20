// SPDX-FileCopyrightText: 2026 Ferenc Boldog
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
#include "amigadisk.h"

#include <QDateTime>
#include <QFile>
#include <QTimeZone>
#include <QtEndian>

#include <algorithm>
#include <memory>

#include <archive.h>
#include <archive_entry.h>

using namespace Qt::StringLiterals;

namespace
{
constexpr int BlockSize = 512;
constexpr qint64 DoubleDensity = 1760 * BlockSize; // 880 KB
constexpr qint64 HighDensity = 3520 * BlockSize; // 1760 KB
constexpr qint64 MaxCompressedSize = 4 * 1024 * 1024;
constexpr int HashTableSize = BlockSize / 4 - 56; // 72 entries

// Block types and secondary types.
constexpr quint32 T_HEADER = 2;
constexpr quint32 T_LIST = 16;
constexpr qint32 ST_ROOT = 1;
constexpr qint32 ST_USERDIR = 2;
constexpr qint32 ST_SOFTLINK = 3;
constexpr qint32 ST_LINKDIR = 4;
constexpr qint32 ST_FILE = -3;
constexpr qint32 ST_LINKFILE = -4;

// Offsets inside a header block.
constexpr int O_TYPE = 0x000;
constexpr int O_HIGH_SEQ = 0x008;
constexpr int O_TABLE = 0x018; // hash table (folders) or data block pointers (files)
constexpr int O_PROTECT = 0x140;
constexpr int O_BYTE_SIZE = 0x144;
constexpr int O_COMMENT = 0x148;
constexpr int O_DAYS = 0x1a4; // then minutes and ticks
constexpr int O_NAME = 0x1b0;
constexpr int O_REAL_ENTRY = 0x1d4;
// Long file name mode (DOS\6, DOS\7): name and comment are consecutive BCPL strings in one
// 112-byte field; a comment that doesn't fit is in a comment block. The date moves too.
constexpr int O_LONG_NAME_AND_COMMENT = 0x148;
constexpr int LongNameFieldSize = 112;
constexpr int O_LONG_COMMENT_BLOCK = 0x1b8;
constexpr int O_LONG_DAYS = 0x1c4;
constexpr quint32 T_COMMENT = 64;
constexpr int O_COMMENT_TEXT = 0x018;
constexpr int O_HASH_CHAIN = 0x1f0;
constexpr int O_PARENT = 0x1f4;
constexpr int O_EXTENSION = 0x1f8;
constexpr int O_SEC_TYPE = 0x1fc;

// OFS data blocks start with a 24-byte header; the payload size is in it.
constexpr int O_OFS_DATA_SIZE = 0x00c;
constexpr int OfsHeaderSize = 24;

bool isFloppySize(qint64 size)
{
    return size == DoubleDensity || size == HighDensity;
}

// A floppy, or a hard disk partition saved on its own (a UAE/Amiberry "partition
// hardfile" without an RDB): whole blocks, more than the two boot blocks and a root.
bool isRawSize(qint64 size)
{
    return size % BlockSize == 0 && size >= 4 * BlockSize;
}

// The root block sits in the middle of the partition: (last block + 2 reserved) / 2.
quint32 rootBlockOf(quint32 blocks)
{
    return (blocks + 1) / 2;
}

// DOS\0 to DOS\7: OFS/FFS, plain, international, directory cache or long file names.
bool hasDosType(const QByteArray &bootBlock)
{
    return bootBlock.size() >= 4 && bootBlock.startsWith("DOS") && quint8(bootBlock.at(3)) <= 7;
}

bool hasRootBlock(const QByteArray &rootBlock)
{
    if (rootBlock.size() < BlockSize) {
        return false;
    }
    const auto *data = reinterpret_cast<const uchar *>(rootBlock.constData());
    return qFromBigEndian<quint32>(data + O_TYPE) == T_HEADER && qFromBigEndian<qint32>(data + O_SEC_TYPE) == ST_ROOT;
}

// The image inside a compressed file (.adz is gzip), or an empty array when the file
// isn't compressed or doesn't unpack to a floppy-sized image.
QByteArray uncompressedImage(const QString &path)
{
    archive *a = archive_read_new();
    archive_read_support_filter_all(a);
    archive_read_support_format_raw(a);
    QByteArray image;
    archive_entry *entry = nullptr;
    if (archive_read_open_filename(a, QFile::encodeName(path).constData(), 64 * 1024) == ARCHIVE_OK
        && archive_read_next_header(a, &entry) == ARCHIVE_OK
        && archive_filter_count(a) > 1) { // the "none" filter is always there
        image.resize(HighDensity + 1);
        qint64 total = 0;
        la_ssize_t read = 0;
        while (total < image.size() && (read = archive_read_data(a, image.data() + total, image.size() - total)) > 0) {
            total += read;
        }
        image.truncate(read < 0 || !isFloppySize(total) ? 0 : total);
    }
    archive_read_free(a);
    return image;
}

QByteArray readImage(const QString &path, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        *error = file.errorString();
        return {};
    }
    if (file.size() > MaxCompressedSize) {
        *error = u"not an Amiga disk image"_s;
        return {};
    }
    file.close();
    QByteArray image = uncompressedImage(path);
    if (image.isEmpty()) {
        *error = u"not an Amiga disk image"_s;
    }
    return image;
}

// BCPL string: a length byte followed by Latin-1 characters.
QString bcplString(const uchar *data, int maxLength)
{
    const int length = qMin(int(data[0]), maxLength);
    return QString::fromLatin1(reinterpret_cast<const char *>(data + 1), length);
}
}

bool AmigaDisk::isDiskImage(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    if (isRawSize(file.size()) && file.peek(4).startsWith("DOS")) {
        const QByteArray boot = file.read(4);
        const qint64 root = qint64(rootBlockOf(quint32(file.size() / BlockSize))) * BlockSize;
        if (!hasDosType(boot) || !file.seek(root)) {
            return false;
        }
        return hasRootBlock(file.read(BlockSize));
    }
    // Compressed images: only small files are worth unpacking to look, and only when
    // they start like gzip (.adz), xz, bzip2 or zstd.
    if (file.size() > MaxCompressedSize || file.size() < 18) {
        return false;
    }
    const QByteArray magic = file.read(6);
    const bool compressed = magic.startsWith("\x1f\x8b") || magic.startsWith("\xfd" "7zXZ") || magic.startsWith("BZh")
        || magic.startsWith("\x28\xb5\x2f\xfd");
    if (!compressed) {
        return false;
    }
    file.close();
    const QByteArray image = uncompressedImage(path);
    return hasDosType(image) && hasRootBlock(image.mid(image.size() / 2, BlockSize));
}

bool AmigaDisk::load(const QString &path, QString *error)
{
    // A raw image is mapped rather than read: a hard disk partition can be hundreds of
    // megabytes, of which a listing touches a few blocks.
    auto file = std::make_unique<QFile>(path);
    if (!file->open(QIODevice::ReadOnly)) {
        *error = file->errorString();
        return false;
    }
    if (isRawSize(file->size()) && file->peek(4).startsWith("DOS")) {
        if (uchar *mapped = file->map(0, file->size())) {
            const QByteArray image = QByteArray::fromRawData(reinterpret_cast<const char *>(mapped), file->size());
            if (!open(image, error)) {
                return false;
            }
            m_file = std::move(file); // keeps the mapping alive
            return true;
        }
        return open(file->readAll(), error);
    }
    file.reset();
    const QByteArray image = readImage(path, error);
    return !image.isEmpty() && open(image, error);
}

bool AmigaDisk::open(const QByteArray &image, QString *error)
{
    if (!isRawSize(image.size())) {
        *error = u"not an Amiga disk image"_s;
        return false;
    }
    if (!hasDosType(image)) {
        *error = u"not an AmigaDOS disk"_s;
        return false;
    }
    m_image = image;
    m_blocks = quint32(image.size() / BlockSize);
    m_root = rootBlockOf(m_blocks);
    m_flags = quint8(image.at(3));
    if (!isHeader(m_root) || qint32(longAt(m_root, O_SEC_TYPE)) != ST_ROOT) {
        m_image.clear();
        *error = u"not an AmigaDOS disk, or its root block is damaged"_s;
        return false;
    }
    return true;
}

QString AmigaDisk::volumeName() const
{
    return nameOf(m_root);
}

qint64 AmigaDisk::volumeTime() const
{
    return timeOf(m_root);
}

bool AmigaDisk::isFastFileSystem() const
{
    return m_flags & 1;
}

bool AmigaDisk::hasLongNames() const
{
    return m_flags >= 6;
}

quint32 AmigaDisk::longAt(quint32 block, int offset) const
{
    return qFromBigEndian<quint32>(m_image.constData() + qsizetype(block) * BlockSize + offset);
}

bool AmigaDisk::isValidBlock(quint32 block) const
{
    return block >= 2 && block < m_blocks; // blocks 0 and 1 are the boot block
}

bool AmigaDisk::isHeader(quint32 block) const
{
    return isValidBlock(block) && longAt(block, O_TYPE) == T_HEADER;
}

QString AmigaDisk::nameOf(quint32 block) const
{
    const auto *data = reinterpret_cast<const uchar *>(m_image.constData()) + qsizetype(block) * BlockSize;
    if (hasLongNames() && block != m_root) { // the volume name keeps the classic place
        return bcplString(data + O_LONG_NAME_AND_COMMENT, LongNameFieldSize - 2);
    }
    return bcplString(data + O_NAME, 30);
}

QString AmigaDisk::commentOf(quint32 block) const
{
    const auto *data = reinterpret_cast<const uchar *>(m_image.constData()) + qsizetype(block) * BlockSize;
    if (!hasLongNames()) {
        return bcplString(data + O_COMMENT, 79);
    }
    const int nameLength = qMin(int(data[O_LONG_NAME_AND_COMMENT]), LongNameFieldSize - 2);
    const int commentAt = O_LONG_NAME_AND_COMMENT + 1 + nameLength;
    if (data[commentAt] > 0) {
        return bcplString(data + commentAt, LongNameFieldSize - 2 - nameLength);
    }
    const quint32 commentBlock = longAt(block, O_LONG_COMMENT_BLOCK);
    if (isValidBlock(commentBlock) && longAt(commentBlock, O_TYPE) == T_COMMENT) {
        return bcplString(reinterpret_cast<const uchar *>(m_image.constData()) + qsizetype(commentBlock) * BlockSize + O_COMMENT_TEXT, 79);
    }
    return {};
}

qint64 AmigaDisk::timeOf(quint32 block) const
{
    const int at = hasLongNames() && block != m_root ? O_LONG_DAYS : O_DAYS;
    const qint64 days = qint32(longAt(block, at));
    const qint64 mins = qint32(longAt(block, at + 4));
    const qint64 ticks = qint32(longAt(block, at + 8));
    // The Amiga keeps local time, with no time zone.
    const QDateTime local(QDate(1978, 1, 1).addDays(days), QTime(0, 0).addSecs(int(std::clamp<qint64>(mins * 60 + ticks / 50, 0, 86399))),
                          QTimeZone::LocalTime);
    return local.toSecsSinceEpoch();
}

QString AmigaDisk::pathOf(quint32 block) const
{
    QStringList parts;
    QSet<quint32> seen;
    while (isHeader(block) && block != m_root && !seen.contains(block)) {
        seen.insert(block);
        parts.prepend(nameOf(block));
        block = longAt(block, O_PARENT);
    }
    return volumeName() + u':' + parts.join(u'/');
}

QList<AmigaDisk::Entry> AmigaDisk::entries() const
{
    QList<Entry> out;
    if (m_image.isEmpty()) {
        return out;
    }
    QSet<quint32> seen{m_root};
    walk(m_root, {}, out, seen, 0);
    return out;
}

void AmigaDisk::walk(quint32 dirBlock, const QStringList &prefix, QList<Entry> &out, QSet<quint32> &seen, int depth) const
{
    if (depth > 64) {
        return;
    }
    for (int slot = 0; slot < HashTableSize; ++slot) {
        // Entries whose names hash to the same slot are chained.
        for (quint32 block = longAt(dirBlock, O_TABLE + 4 * slot); isHeader(block) && !seen.contains(block); block = longAt(block, O_HASH_CHAIN)) {
            seen.insert(block);
            const auto *data = reinterpret_cast<const uchar *>(m_image.constData()) + qsizetype(block) * BlockSize;

            Entry entry;
            entry.path = prefix;
            entry.path << nameOf(block);
            entry.mtime = timeOf(block);
            entry.headerBlock = block;
            entry.comment = commentOf(block);
            // Protection bits 0-3 (delete, execute, write, read) deny when set.
            const quint32 protect = longAt(block, O_PROTECT);
            entry.permissions = ((protect & 8) ? 0 : 0444) | ((protect & 4) ? 0 : 0200);

            quint32 target = block;
            qint32 type = qint32(longAt(block, O_SEC_TYPE));
            if (type == ST_LINKFILE) {
                // A hard link to a file: show it as a copy of the file it links to.
                target = longAt(block, O_REAL_ENTRY);
                if (!isHeader(target) || qint32(longAt(target, O_SEC_TYPE)) != ST_FILE) {
                    continue;
                }
                type = ST_FILE;
                entry.headerBlock = target;
            }

            switch (type) {
            case ST_FILE:
                entry.type = Type::File;
                entry.size = longAt(target, O_BYTE_SIZE);
                out.append(entry);
                break;
            case ST_USERDIR:
                entry.type = Type::Directory;
                entry.permissions |= 0111;
                out.append(entry);
                walk(block, entry.path, out, seen, depth + 1);
                break;
            case ST_SOFTLINK: {
                // The target path is a C string where the hash table would be.
                const auto *text = reinterpret_cast<const char *>(data + O_TABLE);
                entry.type = Type::SoftLink;
                entry.linkTarget = QString::fromLatin1(text, qstrnlen(text, BlockSize - O_TABLE - 200));
                out.append(entry);
                break;
            }
            case ST_LINKDIR:
                // A hard link to a folder: a link, so the tree can't loop.
                entry.type = Type::SoftLink;
                entry.linkTarget = pathOf(longAt(block, O_REAL_ENTRY));
                out.append(entry);
                break;
            default:
                break;
            }
        }
    }
}

bool AmigaDisk::readFile(quint32 headerBlock, const std::function<bool(QByteArrayView)> &sink, QString *error) const
{
    if (!isHeader(headerBlock) || qint32(longAt(headerBlock, O_SEC_TYPE)) != ST_FILE) {
        *error = u"not a file"_s;
        return false;
    }
    const bool ofs = !isFastFileSystem();
    qint64 remaining = longAt(headerBlock, O_BYTE_SIZE);
    QSet<quint32> seen;
    // The header lists the first 72 data blocks, last slot first; extension blocks list the rest.
    for (quint32 list = headerBlock; remaining > 0; list = longAt(list, O_EXTENSION)) {
        const bool listValid = list == headerBlock ? true : (isValidBlock(list) && longAt(list, O_TYPE) == T_LIST);
        if (!listValid || seen.contains(list)) {
            break;
        }
        seen.insert(list);
        const int count = qMin<quint32>(longAt(list, O_HIGH_SEQ), HashTableSize);
        for (int i = 0; i < count && remaining > 0; ++i) {
            const quint32 dataBlock = longAt(list, O_TABLE + 4 * (HashTableSize - 1 - i));
            if (!isValidBlock(dataBlock)) {
                *error = u"the file's data is damaged"_s;
                return false;
            }
            const char *data = m_image.constData() + qsizetype(dataBlock) * BlockSize;
            qint64 length = BlockSize;
            if (ofs) {
                length = qMin<quint32>(longAt(dataBlock, O_OFS_DATA_SIZE), BlockSize - OfsHeaderSize);
                data += OfsHeaderSize;
            }
            length = qMin(length, remaining);
            remaining -= length;
            if (!sink(QByteArrayView(data, length))) {
                return true;
            }
        }
    }
    if (remaining > 0) {
        *error = u"the file's data is damaged"_s;
        return false;
    }
    return true;
}
