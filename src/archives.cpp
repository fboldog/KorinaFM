// SPDX-FileCopyrightText: 2026 Ferenc Boldog
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
#include "archives.h"
#include "amigadisk.h"
#include "amigamounts.h"
#include "amigardb.h"

#include <KProtocolInfo>
#include <KProtocolManager>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMimeDatabase>

#include <archive.h>
#include <archive_entry.h>

using namespace Qt::StringLiterals;

namespace
{
// Container formats that documents are built on. A type that inherits one of these
// without being one (odt, docx, epub, jar, cbz...) is a document: Enter opens it.
const QStringList &containerTypes()
{
    static const QStringList types{
        u"application/zip"_s,
        u"application/x-7z-compressed"_s,
        u"application/vnd.rar"_s,
        u"application/x-tar"_s,
    };
    return types;
}

bool isDocument(const QMimeType &mime)
{
    const QStringList names = QStringList{mime.name()} + mime.aliases();
    for (const QString &container : containerTypes()) {
        if (names.contains(container)) {
            return false; // the container itself
        }
    }
    for (const QString &container : containerTypes()) {
        if (mime.inherits(container)) {
            return true;
        }
    }
    return false;
}

// Media and text can't be archives; skip reading them.
bool cannotBeArchive(const QMimeType &mime)
{
    const QString name = mime.name();
    return name.startsWith(u"image/"_s) || name.startsWith(u"audio/"_s) || name.startsWith(u"video/"_s) || name.startsWith(u"font/"_s)
        || mime.inherits(u"text/plain"_s);
}

QString kdeProtocolFor(const QMimeType &mime)
{
    const QStringList names = QStringList{mime.name()} + mime.aliases();
    for (const QString &name : names) {
        const QString protocol = KProtocolManager::protocolForArchiveMimetype(name);
        if (!protocol.isEmpty() && protocol != Archives::LibArchiveProtocol) {
            return protocol;
        }
    }
    return {};
}

// The local archive file a libarchive:/ path leads into, or an empty string.
QString archiveFileIn(const QString &path)
{
    QString prefix;
    const QStringList parts = path.split(u'/', Qt::SkipEmptyParts);
    for (const QString &part : parts) {
        prefix += u'/' + part;
        const QFileInfo info(prefix);
        if (!info.exists()) {
            return {};
        }
        if (info.isFile()) {
            return prefix;
        }
    }
    return {};
}
}

bool Archives::libarchiveRecognizes(const QString &localPath)
{
    const QFileInfo info(localPath);
    if (!info.isFile() || info.size() == 0) {
        return false; // never block on FIFOs or devices
    }
    archive *a = archive_read_new();
    archive_read_support_filter_all(a);
    archive_read_support_format_all(a);
    // Amiga LHA names are Latin-1; the default (Shift-JIS) can fail on the first name.
    archive_read_set_options(a, "lha:hdrcharset=ISO-8859-1");
    bool recognized = false;
    if (archive_read_open_filename(a, QFile::encodeName(localPath).constData(), 16 * 1024) == ARCHIVE_OK) {
        archive_entry *entry = nullptr;
        const int result = archive_read_next_header(a, &entry);
        if (result == ARCHIVE_OK || result == ARCHIVE_WARN) {
            // mtree is a text manifest format; it matches plain files that happen to look like one.
            const int format = archive_format(a) & ARCHIVE_FORMAT_BASE_MASK;
            recognized = format != ARCHIVE_FORMAT_MTREE && format != ARCHIVE_FORMAT_RAW && format != ARCHIVE_FORMAT_EMPTY;
        }
    }
    archive_read_free(a);
    return recognized;
}

QString Archives::protocolFor(const QString &localPath, const QString &mimeType)
{
    // Amiga floppies and hard disks are checked by content, as their registered types vary
    // (emulators claim .adf and .hdf). Like documents, they open in their program on Enter.
    if (AmigaDisk::isDiskImage(localPath) || AmigaRdb::isMountableImage(localPath)) {
        return {};
    }
    const QMimeDatabase db;
    const QMimeType mime = db.mimeTypeForName(mimeType);
    if (mime.isValid() && isDocument(mime)) {
        return {};
    }
    return browseProtocolFor(localPath, mimeType);
}

QString Archives::browseProtocolFor(const QString &localPath, const QString &mimeType)
{
    // Disks without an AmigaDOS file system (trackloaders) can't be listed.
    if (AmigaDisk::isDiskImage(localPath)) {
        return AmigaDiskProtocol;
    }
    // Hard disk partitions and other file systems: mounted with AmiFUSE.
    if (AmigaRdb::isMountableImage(localPath)) {
        return AmigaMounts::Protocol;
    }
    const QMimeDatabase db;
    const QMimeType mime = db.mimeTypeForName(mimeType);
    if (mime.isValid() && isDocument(mime)) {
        // Browse a document through the container it is built on (zip for docx, odt...).
        for (const QString &ancestor : mime.allAncestors()) {
            if (const QString protocol = kdeProtocolFor(db.mimeTypeForName(ancestor)); !protocol.isEmpty()) {
                return protocol;
            }
        }
        return libarchiveRecognizes(localPath) ? LibArchiveProtocol : QString();
    }
    if (mime.isValid()) {
        if (const QString protocol = kdeProtocolFor(mime); !protocol.isEmpty()) {
            return protocol;
        }
        if (cannotBeArchive(mime)) {
            return {};
        }
    }
    return libarchiveRecognizes(localPath) ? LibArchiveProtocol : QString();
}

bool Archives::isOwnProtocol(const QString &scheme)
{
    return scheme == LibArchiveProtocol || scheme == AmigaDiskProtocol || scheme == AmigaMounts::Protocol;
}

bool Archives::isArchiveRoot(const QUrl &url)
{
    if (url.isLocalFile()) {
        return false;
    }
    if (!isOwnProtocol(url.scheme()) && KProtocolInfo::archiveMimetypes(url.scheme()).isEmpty()) {
        return false;
    }
    return QFileInfo(url.adjusted(QUrl::StripTrailingSlash).path()).isFile();
}

QUrl Archives::normalized(const QUrl &url)
{
    if (!isOwnProtocol(url.scheme()) || !archiveFileIn(url.path()).isEmpty()) {
        return url;
    }
    if (url.scheme() == AmigaMounts::Protocol) {
        // The list of Amiga disks, and the disks in it: block devices, not files.
        const QString path = QDir::cleanPath(url.path());
        if (path == u"/"_s || path == u"/dev"_s) {
            return url;
        }
        QString prefix;
        for (const QString &part : path.split(u'/', Qt::SkipEmptyParts)) {
            prefix += u'/' + part;
            if (AmigaRdb::isBlockDevice(prefix)) {
                return url;
            }
        }
    }
    QUrl local = url;
    local.setScheme(u"file"_s);
    return local;
}
