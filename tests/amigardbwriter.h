// SPDX-FileCopyrightText: 2026 Ferenc Boldog
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
#pragma once

#include <QByteArray>
#include <QList>

/*
 * Builds small Amiga hard disk images for the tests: an RDB (RDSK block and a chain of PART
 * blocks with valid checksums), optionally behind an Emu68-style MBR whose 0x76 entry holds
 * it. Geometry: 1 head, 32 blocks per track, so a cylinder is 16 KiB. Partitions are not
 * formatted.
 */
class AmigaRdbWriter
{
public:
    struct Part {
        QByteArray name;
        quint32 dosType = 0x444f5303; // DOS\3
        quint32 lowCyl = 2;
        quint32 highCyl = 9;
        bool bootable = false;
        bool noMount = false;
    };

    static constexpr int Block = 512;
    static constexpr int BlocksPerCylinder = 32;

    // cylinders: size of the disk; mbrStartBlock > 0 puts the RDB in an MBR 0x76 entry there.
    static QByteArray write(const QList<Part> &parts, int cylinders = 64, int mbrStartBlock = 0)
    {
        const qint64 rdbBase = qint64(mbrStartBlock) * Block;
        QByteArray image(rdbBase + qint64(cylinders) * BlocksPerCylinder * Block, '\0');

        QByteArray rdsk(Block, '\0');
        rdsk.replace(0, 4, "RDSK");
        put(rdsk, 0x04, 64);
        put(rdsk, 0x0c, 7); // host ID
        put(rdsk, 0x10, Block);
        put(rdsk, 0x18, 0xffffffff); // no bad blocks
        put(rdsk, 0x1c, parts.isEmpty() ? 0xffffffff : 1);
        put(rdsk, 0x20, 0xffffffff); // no file systems
        put(rdsk, 0x24, 0xffffffff);
        put(rdsk, 0x40, quint32(cylinders));
        put(rdsk, 0x44, BlocksPerCylinder); // sectors
        put(rdsk, 0x48, 1); // heads
        put(rdsk, 0x80, 0); // RDB blocks lo
        put(rdsk, 0x84, BlocksPerCylinder - 1); // RDB blocks hi
        put(rdsk, 0x88, 1); // first cylinder for partitions
        put(rdsk, 0x8c, quint32(cylinders - 1));
        put(rdsk, 0x90, BlocksPerCylinder);
        put(rdsk, 0x98, quint32(parts.size())); // highest RDB block used
        checksum(rdsk);
        image.replace(rdbBase, Block, rdsk);

        for (int i = 0; i < parts.size(); ++i) {
            const Part &p = parts.at(i);
            QByteArray part(Block, '\0');
            part.replace(0, 4, "PART");
            put(part, 0x04, 64);
            put(part, 0x0c, 7);
            put(part, 0x10, i + 1 < parts.size() ? quint32(i + 2) : 0xffffffff);
            put(part, 0x14, (p.bootable ? 1u : 0u) | (p.noMount ? 2u : 0u));
            part[0x24] = char(p.name.size());
            part.replace(0x25, p.name.size(), p.name);
            const quint32 env[17] = {16, 128, 0, 1, 1, BlocksPerCylinder, 2, 0, 0, p.lowCyl, p.highCyl, 30, 0, 0x7fffffff, 0xfffffffe, 0, p.dosType};
            for (int e = 0; e < 17; ++e) {
                put(part, 0x80 + e * 4, env[e]);
            }
            checksum(part);
            image.replace(rdbBase + qint64(i + 1) * Block, Block, part);
        }

        if (mbrStartBlock > 0) {
            QByteArray mbr(Block, '\0');
            const int entry = 0x1be;
            mbr[entry + 4] = char(0x76);
            putLe(mbr, entry + 8, quint32(mbrStartBlock));
            putLe(mbr, entry + 12, quint32(cylinders * BlocksPerCylinder));
            mbr[510] = char(0x55);
            mbr[511] = char(0xaa);
            image.replace(0, Block, mbr);
        }
        return image;
    }

    // Breaks a block's checksum, e.g. the RDSK block at the start of the RDB.
    static void corrupt(QByteArray &image, qint64 offset)
    {
        image[offset + 8] = char(image.at(offset + 8) ^ 0x5a);
    }

private:
    static void put(QByteArray &block, int offset, quint32 value)
    {
        for (int i = 0; i < 4; ++i) {
            block[offset + i] = char(value >> (24 - 8 * i));
        }
    }

    static void putLe(QByteArray &block, int offset, quint32 value)
    {
        for (int i = 0; i < 4; ++i) {
            block[offset + i] = char(value >> (8 * i));
        }
    }

    static quint32 get(const QByteArray &block, int offset)
    {
        quint32 value = 0;
        for (int i = 0; i < 4; ++i) {
            value = value << 8 | uchar(block.at(offset + i));
        }
        return value;
    }

    // Sets the checksum (long 2) so the first 64 longs sum to zero.
    static void checksum(QByteArray &block)
    {
        put(block, 0x08, 0);
        quint32 sum = 0;
        for (int i = 0; i < 64; ++i) {
            sum += get(block, i * 4);
        }
        put(block, 0x08, quint32(0) - sum);
    }
};
