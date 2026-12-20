// SPDX-FileCopyrightText: 2026 Ferenc Boldog
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
#pragma once

#include <QByteArray>
#include <QList>
#include <QMap>
#include <QtEndian>

#include <archive.h>
#include <archive_entry.h>

#include <utility>

/*
 * Writes an 880 KB AmigaDOS floppy image (OFS or FFS) holding the given files, for tests.
 * Paths use '/', folders are created as needed, and names are raw Latin-1 bytes. The
 * result has valid checksums and a bitmap, so unadf and xdftool read it too.
 */
class AmigaDiskWriter
{
public:
    QByteArray write(const QList<std::pair<QByteArray, QByteArray>> &files, bool ffs, const QByteArray &volumeName = "Test")
    {
        m_image = QByteArray(1760 * 512, '\0');
        m_ffs = ffs;
        m_next = 882;
        m_checksummed.clear();
        m_dirs.clear();

        m_image.replace(0, 4, QByteArray("DOS\0", 4));
        m_image[3] = char(ffs ? 1 : 0);
        setLong(0, 8, Root);

        setLong(Root, 0x000, 2); // T_HEADER
        setLong(Root, 0x00c, 72); // hash table size
        setLong(Root, 0x138, quint32(-1)); // bitmap valid
        setLong(Root, 0x13c, Bitmap);
        setDate(Root, 0x1a4);
        setDate(Root, 0x1d8);
        setDate(Root, 0x1e4);
        setName(Root, volumeName);
        setLong(Root, 0x1fc, 1); // ST_ROOT
        m_checksummed << Root;
        m_dirs.insert(QByteArray(), Root);

        for (const auto &[path, data] : files) {
            const qsizetype slash = path.lastIndexOf('/');
            const quint32 parent = directory(slash < 0 ? QByteArray() : path.left(slash));
            addFile(parent, path.mid(slash + 1), data);
        }

        // Bitmap: one bit per block from block 2, set when free.
        for (quint32 block = 2; block < 1760; ++block) {
            if (block != Root && block != Bitmap && block >= m_next) {
                const quint32 bit = block - 2;
                const int offset = 4 + int(bit / 32) * 4;
                setLong(Bitmap, offset, longAt(Bitmap, offset) | (1u << (bit % 32)));
            }
        }
        setLong(Bitmap, 0, checksum(Bitmap, 0));
        for (const quint32 block : std::as_const(m_checksummed)) {
            setLong(block, 0x014, checksum(block, 0x014));
        }
        return m_image;
    }

    static int hash(const QByteArray &name)
    {
        quint32 h = quint32(name.size());
        for (const char c : name) {
            const char upper = (c >= 'a' && c <= 'z') ? char(c - 'a' + 'A') : c;
            h = (h * 13 + quint8(upper)) & 0x7ff;
        }
        return int(h % 72);
    }

private:
    static constexpr quint32 Root = 880;
    static constexpr quint32 Bitmap = 881;

    quint32 allocate()
    {
        if (m_next == Root || m_next == Bitmap) {
            m_next = 882;
        }
        return m_next++;
    }

    quint32 longAt(quint32 block, int offset) const
    {
        return qFromBigEndian<quint32>(m_image.constData() + block * 512 + offset);
    }

    void setLong(quint32 block, int offset, quint32 value)
    {
        qToBigEndian(value, m_image.data() + block * 512 + offset);
    }

    void setName(quint32 block, const QByteArray &name)
    {
        m_image[block * 512 + 0x1b0] = char(name.size());
        m_image.replace(block * 512 + 0x1b1, name.size(), name);
    }

    void setDate(quint32 block, int offset)
    {
        setLong(block, offset, 8000); // 1999-11-27
        setLong(block, offset + 4, 12 * 60 + 34);
        setLong(block, offset + 8, 0);
    }

    quint32 checksum(quint32 block, int field)
    {
        setLong(block, field, 0);
        quint32 sum = 0;
        for (int offset = 0; offset < 512; offset += 4) {
            sum += longAt(block, offset);
        }
        return quint32(0) - sum;
    }

    // Links a new header into its parent's hash table.
    void link(quint32 parent, quint32 block, const QByteArray &name)
    {
        const int slot = 0x018 + 4 * hash(name);
        setLong(block, 0x1f0, longAt(parent, slot)); // chain to the previous entry
        setLong(parent, slot, block);
        setLong(block, 0x1f4, parent);
        setLong(block, 0x004, block);
        setLong(block, 0x000, 2); // T_HEADER
        setName(block, name);
        setDate(block, 0x1a4);
        m_checksummed << block;
    }

    quint32 directory(const QByteArray &path)
    {
        if (const auto it = m_dirs.constFind(path); it != m_dirs.cend()) {
            return *it;
        }
        const qsizetype slash = path.lastIndexOf('/');
        const quint32 parent = directory(slash < 0 ? QByteArray() : path.left(slash));
        const quint32 block = allocate();
        link(parent, block, path.mid(slash + 1));
        setLong(block, 0x1fc, 2); // ST_USERDIR
        m_dirs.insert(path, block);
        return block;
    }

    void addFile(quint32 parent, const QByteArray &name, const QByteArray &data)
    {
        const quint32 header = allocate();
        link(parent, header, name);
        setLong(header, 0x144, quint32(data.size()));
        setLong(header, 0x1fc, quint32(-3)); // ST_FILE

        const int payload = m_ffs ? 512 : 488;
        const int blocks = int((data.size() + payload - 1) / payload);
        quint32 list = header;
        quint32 previousData = 0;
        for (int i = 0; i < blocks; ++i) {
            const int inList = i % 72;
            if (i > 0 && inList == 0) {
                // The header is full: continue in an extension block.
                const quint32 extension = allocate();
                setLong(list, 0x1f8, extension);
                setLong(extension, 0x000, 16); // T_LIST
                setLong(extension, 0x004, extension);
                setLong(extension, 0x1f4, header);
                setLong(extension, 0x1fc, quint32(-3));
                m_checksummed << extension;
                list = extension;
            }
            const quint32 dataBlock = allocate();
            setLong(list, 0x008, quint32(inList + 1)); // high_seq
            setLong(list, 0x018 + 4 * (71 - inList), dataBlock);
            if (i == 0) {
                setLong(header, 0x010, dataBlock); // first_data
            }
            const QByteArray chunk = data.mid(qsizetype(i) * payload, payload);
            if (m_ffs) {
                m_image.replace(dataBlock * 512, chunk.size(), chunk);
            } else {
                setLong(dataBlock, 0x000, 8); // T_DATA
                setLong(dataBlock, 0x004, header);
                setLong(dataBlock, 0x008, quint32(i + 1));
                setLong(dataBlock, 0x00c, quint32(chunk.size()));
                if (previousData) {
                    setLong(previousData, 0x010, dataBlock); // next_data
                }
                m_image.replace(dataBlock * 512 + 24, chunk.size(), chunk);
                m_checksummed << dataBlock;
                previousData = dataBlock;
            }
        }
    }

    QByteArray m_image;
    bool m_ffs = false;
    quint32 m_next = 882;
    QList<quint32> m_checksummed;
    QMap<QByteArray, quint32> m_dirs;
};

// data compressed with gzip, the way .adz files are.
inline QByteArray gzipped(const QByteArray &data)
{
    QByteArray out(data.size() + 4096, Qt::Uninitialized);
    size_t used = 0;
    archive *a = archive_write_new();
    archive_write_add_filter_gzip(a);
    archive_write_set_format_raw(a);
    archive_write_open_memory(a, out.data(), size_t(out.size()), &used);
    archive_entry *entry = archive_entry_new();
    archive_entry_set_pathname(entry, "disk");
    archive_entry_set_filetype(entry, AE_IFREG);
    archive_entry_set_size(entry, data.size());
    archive_write_header(a, entry);
    archive_write_data(a, data.constData(), size_t(data.size()));
    archive_entry_free(entry);
    archive_write_close(a);
    archive_write_free(a);
    out.truncate(qsizetype(used));
    return out;
}
