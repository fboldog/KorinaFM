// SPDX-FileCopyrightText: 2026 Ferenc Boldog
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
#pragma once

#include <QString>
#include <QUrl>

/*
 * Deciding which files can be entered like folders, and with which KIO protocol.
 *
 * zip, tar, 7z and ar go to KDE's own archive worker (it can also write). Anything else is
 * recognised by letting libarchive read the first bytes of the file, so an LHA archive
 * is found whatever its name or registered type; those are listed by our libarchive:/ worker.
 * Amiga floppy images (.adf, .adz) that hold an AmigaDOS file system are browsed through the
 * same worker as adf:/ URLs, which can also be changed (see amigasettings.h).
 */
namespace Archives
{
inline const QString LibArchiveProtocol = QStringLiteral("libarchive");
inline const QString AmigaDiskProtocol = QStringLiteral("adf");

// libarchive, adf or amifuse: the protocols of our own worker, whose URLs are local file paths.
bool isOwnProtocol(const QString &scheme);

// The protocol Enter browses the local file at path with: plain archives only. An empty
// string means Enter opens it in an application (not an archive, a document that is a
// zip inside, an Amiga disk image).
QString protocolFor(const QString &localPath, const QString &mimeType);

// The protocol to browse the file with when asked to step into it (Ctrl+Down, a typed
// path): anything that can be listed, documents and disk images included.
QString browseProtocolFor(const QString &localPath, const QString &mimeType);

// True when libarchive can read the file as an archive (reads only the first bytes).
bool libarchiveRecognizes(const QString &localPath);

// True when url is the top of an archive, e.g. libarchive:/home/me/a.lha
bool isArchiveRoot(const QUrl &url);

// A libarchive:/ or adf:/ URL that doesn't lead into an archive file (e.g. after clicking a
// parent folder in the path bar) becomes the plain file:/ URL.
QUrl normalized(const QUrl &url);
}
