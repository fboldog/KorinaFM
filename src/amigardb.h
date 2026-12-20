// SPDX-FileCopyrightText: 2026 Ferenc Boldog
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
#pragma once

#include <QList>
#include <QString>

/*
 * Amiga hard disk images, read far enough to list their partitions: an RDB (Rigid Disk
 * Block, "RDSK") in the first 16 blocks, and Emu68-style disks whose MBR holds RDBs in
 * partitions of type 0x76. Also floppy images with a file system that only a native
 * handler can read (PFS, SFS), which AmiFUSE mounts as a whole.
 *
 * Partitions are named as AmiFUSE (and AmigaOS) mounts them, so `amifuse mount
 * --partition <name>` finds the same one: those to be mounted first, in disk order, then
 * those marked not to mount; a repeated name gets ".1", ".2"... Partitions without a
 * readable name are left out: AmiFUSE can't select them by name.
 */
class AmigaRdb
{
public:
    struct Partition {
        QString name; // as mounted, e.g. DH0 or DH0.1; empty for a whole floppy
        QString dosType; // e.g. DOS3, PFS3, SFS0
        quint64 size = 0; // bytes
        bool bootable = false;
        bool automount = true;
    };

    // A disk attached to this machine that holds an Amiga RDB, such as a CF or SD card.
    struct Disk {
        QString device; // e.g. /dev/sda
        QString name; // vendor and model, as the kernel reports them
        quint64 size = 0; // bytes
        bool removable = false;
        QList<Partition> partitions;
    };

    // A hard disk image (RDB or Emu68 MBR) or a floppy image with a foreign file system.
    // path may also be a block device.
    static bool isMountableImage(const QString &path);

    static bool isBlockDevice(const QString &path);

    // The whole disks with Amiga partitions that this user can read (on Linux; elsewhere
    // none). Each is opened to look for an RDB.
    static QList<Disk> disks();

    // Partitions of the image at path; a foreign floppy gives one, with an empty name.
    // Empty when path holds neither.
    static QList<Partition> partitions(const QString &path);

    // "DOS\3" as DOS3, "PFS\3" as PFS3; printable characters as they are.
    static QString dosTypeName(quint32 dosType);
};
