// SPDX-FileCopyrightText: 2026 Ferenc Boldog
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
#pragma once

#include <KFileItem>
#include <QUrl>

#include <functional>

class KJob;
namespace KIO
{
class CopyJob;
}
class QWidget;

/*
 * File operations, all done with KIO jobs: progress shows in Plasma's notifications,
 * conflicts are resolved with KIO's own dialogs, and the operations can be undone.
 */
namespace FileOps
{
// Asks for the destination (prefilled with defaultDestination), then copies or moves.
void copyOrMove(const KFileItemList &items, const QUrl &defaultDestination, bool move, QWidget *window);

// Conflicts in a copy or move are asked about with KDE's dialogs; overwriting a file on an
// AmiFUSE disk deletes the old one first (KIO's replace-by-rename fails there).
void resolveConflicts(KIO::CopyJob *job, QWidget *window);

// Asks for a name and creates the folder (nested paths like "a/b" are allowed).
// created is called with the URL of the new top-level folder.
void createFolder(const QUrl &parentUrl, QWidget *window, const std::function<void(const QUrl &)> &created);

// Moves to the trash, or deletes when permanently is set or the trash isn't available.
void trashOrDelete(const KFileItemList &items, bool permanently, QWidget *window);

// Renames one item, or several at once with a numbered pattern.
void rename(const KFileItemList &items, QWidget *window, const std::function<void(const QList<QUrl> &)> &renamed);

void showProperties(const KFileItemList &items, QWidget *window);

void openTerminal(const QUrl &url, QWidget *window);

// Opens the item in the user's default text editor.
void edit(const KFileItem &item, QWidget *window);

// File operations still running (copies, moves, deletes, drops). Mounted Amiga disks are
// only unmounted while none is; whenIdle is called each time the last one ends.
void track(KJob *job);
bool busy();
void setWhenIdle(const std::function<void()> &whenIdle);
}
