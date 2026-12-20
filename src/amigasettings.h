// SPDX-FileCopyrightText: 2026 Ferenc Boldog
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
#pragma once

#include <QString>

/*
 * Settings for Amiga disk images, shared by the app and the libarchive/adf KIO worker.
 *
 * Disks are always read natively (amigadisk.cpp). Changing them, and creating new ones,
 * goes through xdftool from amitools (https://github.com/cnvogelg/amitools), which the user
 * installs themselves, system-wide or in a Python venv.
 *
 * Hard disk images (.hdf) and floppies with other file systems (PFS, SFS) are mounted with
 * AmiFUSE (https://github.com/reinauer/AmiFUSE), which runs the real Amiga file system
 * handlers; see amigamounts.h.
 *
 * The worker runs in its own process, so it reads korinafmrc on every call; changes in the
 * settings dialog apply at once. KORINAFM_XDFTOOL, KORINAFM_AMIFUSE, KORINAFM_ADF_WRITE and
 * KORINAFM_AMIFUSE_WRITE override the file (for tests).
 */
namespace AmigaSettings
{
// What the user entered: an xdftool executable, or a venv (or other) folder containing
// bin/xdftool. Empty means "look in PATH".
QString xdftoolSetting();
void setXdftoolSetting(const QString &pathOrFolder);

// The xdftool to run for a setting: the file itself, <folder>/bin/xdftool or
// <folder>/xdftool, or the one in PATH when setting is empty. Empty when none is found.
QString resolveXdftool(const QString &setting);

// resolveXdftool() for the current setting (and the environment override).
QString xdftool();

// The same for amifuse; a folder may also be an AmiFUSE checkout with its .venv inside.
QString amifuseSetting();
void setAmifuseSetting(const QString &pathOrFolder);
QString resolveAmifuse(const QString &setting);
QString amifuse();

// Whether files on floppy images may be changed through xdftool (copy to, delete, rename,
// new folder). Off by default: it writes into the user's disk images in place.
bool writingAllowed();
void setWritingAllowed(bool allowed);

// Whether AmiFUSE mounts disks writable (amifuse mount --write): hard disk images, foreign
// floppies and attached cards. Off by default; until set, it follows writingAllowed(),
// which used to cover both.
bool amifuseWritingAllowed();
void setAmifuseWritingAllowed(bool allowed);
}
