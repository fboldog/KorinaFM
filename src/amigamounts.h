// SPDX-FileCopyrightText: 2026 Ferenc Boldog
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
#pragma once

#include <QList>
#include <QString>
#include <QUrl>

#include <optional>

/*
 * Amiga hard disk partitions (and floppies with other file systems) mounted with AmiFUSE.
 *
 * amifuse:/home/me/Work.hdf lists the partitions of an image (AmigaRdb); entering one,
 * amifuse:/home/me/Work.hdf/DH0, mounts it under baseDir() and redirects there, so files on
 * it are plain local files for every KIO job and program. A file beside each mount point,
 * .<name>.source, says which image and partition it holds, so the app and the worker (a
 * separate process) agree on what is mounted, and a later start reuses the mount.
 *
 * The app unmounts a partition once no pane shows it and no file operation is running,
 * and on quit (MainWindow).
 */
namespace AmigaMounts
{
inline const QString Protocol = QStringLiteral("amifuse");

struct Mount {
    QString mountPoint;
    QString image;
    QString partition; // empty for a whole floppy
};

// Where partitions are mounted: $XDG_RUNTIME_DIR/korinafm/amifuse, cleared at logout.
// KORINAFM_MOUNT_DIR overrides it (for tests).
QString baseDir();

// The mounted partition that localPath is on, if any.
std::optional<Mount> mountOf(const QString &localPath);

// Every partition mounted here, as far as the system still has it mounted.
QList<Mount> mounts();

// Mounts a partition of image (reusing a mount that exists) and returns its mount point;
// empty with error set when it fails. partition is empty for a floppy.
QString mount(const QString &image, const QString &partition, QString &error);

// Unmounts and removes the mount point. Fails (busy) while a program uses files on it.
// A card (block device) is flushed afterwards, so it can be pulled out.
bool unmount(const QString &mountPoint, QString &error);

// Where to go when leaving a mounted partition: the image's (or card's) partitions, or for
// a floppy the folder holding it. select is set to the partition's (or floppy's) entry there.
QUrl leaveUrl(const Mount &mount, QUrl &select);

// The amifuse:/ URL of a place on a mounted partition, for showing it again after a restart:
// amifuse:/home/me/Work.hdf/DH0/rest
QUrl sourceUrl(const Mount &mount, const QString &localPath);
}
