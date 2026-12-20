// SPDX-FileCopyrightText: 2026 Ferenc Boldog
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
//
// libarchive:/ — a read-only KIO worker for every archive format libarchive can read.
//
// URL layout: libarchive:/home/me/Games/Turrican.lha/data/intro.iff
//             └── path to the archive file ──┘└─ path inside it ─┘
//
// adf:/ — the same worker for Amiga floppy images (.adf, .adz) with an AmigaDOS file system.
// They are read natively by AmigaDisk; changes (put, mkdir, del, rename) go through amitools'
// xdftool when the user has set it up and allowed writing (see amigasettings.h).
//
// amifuse:/ — Amiga hard disk images (.hdf) and floppies with other file systems (PFS, SFS).
// amifuse:/home/me/Work.hdf lists its partitions; anything below one mounts that partition
// with AmiFUSE and redirects there (see amigamounts.h), so its files are local files.
//
// The archive's table of contents is scanned once and cached for as long as the file's
// size and modification time stay the same; KIO keeps idle workers around, so browsing
// within one archive does not rescan it.

#include "amigadisk.h"
#include "amigamounts.h"
#include "amigardb.h"
#include "amigasettings.h"

#include <KIO/Global>
#include <KIO/WorkerBase>

#include <QCoreApplication>
#include <QDateTime>
#include <QFile>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QLockFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QMimeDatabase>
#include <QStringDecoder>
#include <QUrl>

#include <archive.h>
#include <archive_entry.h>

#include <algorithm>
#include <map>
#include <memory>
#include <sys/stat.h>
#include <vector>

using namespace Qt::StringLiterals;

class KIOPluginForMetaData : public QObject
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.kde.kio.worker.libarchive" FILE "libarchive.json")
};

namespace
{
struct ArchiveDeleter {
    void operator()(archive *a) const
    {
        archive_read_free(a);
    }
};
using ArchivePtr = std::unique_ptr<archive, ArchiveDeleter>;

struct Node {
    QString name;
    mode_t type = S_IFDIR;
    mode_t permissions = 0;
    qint64 size = 0;
    qint64 mtime = 0;
    QString symlinkTarget;
    QString comment;
    QString hardlinkTarget; // inner path of the entry holding the data (tar hard links)
    int headerIndex = -1; // position in the archive; -1 for folders implied by paths
    std::map<QString, int> children;
};

// Entry names are UTF-8 in modern archives, but old ones (Amiga LHA, DOS zip) carry
// 8-bit names; fall back to Latin-1 so they still show up instead of failing.
// Names are normalized to NFC: libarchive on macOS converts to decomposed UTF-8-MAC,
// which would not match the precomposed paths in URLs.
QString decodeName(const char *utf8, const char *raw)
{
    if (utf8) {
        return QString::fromUtf8(utf8).normalized(QString::NormalizationForm_C);
    }
    if (!raw) {
        return {};
    }
    QStringDecoder decoder(QStringDecoder::Utf8);
    QString text = decoder(QByteArrayView(raw));
    if (decoder.hasError()) {
        text = QString::fromLatin1(raw);
    }
    return text.normalized(QString::NormalizationForm_C);
}

// Splits an inner path into clean components; drops "", "." and "..".
QStringList components(const QString &path)
{
    QStringList parts;
    const QStringList raw = path.split(u'/', Qt::SkipEmptyParts);
    for (const QString &part : raw) {
        if (part != u"."_s && part != u".."_s) {
            parts << part;
        }
    }
    return parts;
}

// Charset options for entry names, in the order they are tried. libarchive decodes names
// in "generic" LHA headers as Shift-JIS (CP932), which is right for Japanese .lzh files but
// garbles Amiga archives (Latin-1): "français" turns into "fran軋is", and a name like
// "español" isn't valid Shift-JIS at all, so libarchive gives up reading the archive.
QList<QByteArray> charsetOptions(const QString &path)
{
    const QByteArray latin1 = "lha:hdrcharset=ISO-8859-1";
    if (path.endsWith(u".lzh"_s, Qt::CaseInsensitive)) {
        return {QByteArray(), latin1, "hdrcharset=ISO-8859-1"};
    }
    return {latin1, QByteArray(), "lha:hdrcharset=ISO-8859-1,hdrcharset=ISO-8859-1"};
}

// Returns nullptr and sets error when the file can't be opened as an archive.
ArchivePtr openArchive(const QString &path, QString &error, const QByteArray &options = {})
{
    ArchivePtr a(archive_read_new());
    archive_read_support_filter_all(a.get());
    archive_read_support_format_all(a.get());
    if (!options.isEmpty()) {
        archive_read_set_options(a.get(), options.constData());
    }
    if (archive_read_open_filename(a.get(), QFile::encodeName(path).constData(), 64 * 1024) != ARCHIVE_OK) {
        error = path + u": "_s + QString::fromUtf8(archive_error_string(a.get()));
        return nullptr;
    }
    return a;
}
}

class LibArchiveWorker : public KIO::WorkerBase
{
public:
    LibArchiveWorker(const QByteArray &protocol, const QByteArray &pool, const QByteArray &app)
        : KIO::WorkerBase(protocol, pool, app)
        , m_writable(protocol == "adf")
        , m_amifuse(protocol == AmigaMounts::Protocol.toLatin1())
    {
    }

    KIO::WorkerResult listDir(const QUrl &url) override;
    KIO::WorkerResult stat(const QUrl &url) override;
    KIO::WorkerResult get(const QUrl &url) override;

    // adf:/ only.
    KIO::WorkerResult put(const QUrl &url, int permissions, KIO::JobFlags flags) override;
    KIO::WorkerResult mkdir(const QUrl &url, int permissions) override;
    KIO::WorkerResult del(const QUrl &url, bool isFile) override;
    KIO::WorkerResult rename(const QUrl &src, const QUrl &dest, KIO::JobFlags flags) override;

private:
    struct Location {
        QString archivePath;
        QString innerPath;
    };

    KIO::WorkerResult splitUrl(const QUrl &url, Location &location) const;
    KIO::WorkerResult amigaDisks(bool listing);
    // amifuse:/ — lists the partitions, or mounts one and redirects into it.
    KIO::WorkerResult amifuseRequest(const QUrl &url, bool listing);
    KIO::WorkerResult locate(const QUrl &url, Location &location, int &node);
    // For changes: loads the disk; node is the existing entry or -1, parent must be a folder.
    KIO::WorkerResult locateForChange(const QUrl &url, Location &location, int &node);
    KIO::WorkerResult checkName(const QString &innerPath) const;
    KIO::WorkerResult runXdftool(const QString &disk, const QList<QStringList> &commands);
    KIO::WorkerResult load(const QString &archivePath);
    KIO::WorkerResult readTree(const QString &archivePath, const QByteArray &options);
    KIO::WorkerResult readDiskTree(const QString &diskPath);
    KIO::WorkerResult getFromDisk(const Node &node);
    int find(const QString &innerPath) const;
    int addPath(const QStringList &parts);
    KIO::UDSEntry udsEntry(const Node &node, const QString &name) const;

    QString m_path;
    QDateTime m_mtime;
    qint64 m_size = -1;
    QByteArray m_options; // charset options the cached tree was read with
    std::vector<Node> m_nodes; // m_nodes[0] is the archive root
    std::unique_ptr<AmigaDisk> m_disk; // set when the cached tree is an Amiga disk
    bool m_writable = false; // serving adf:/
    bool m_amifuse = false; // serving amifuse:/
};

KIO::WorkerResult LibArchiveWorker::load(const QString &archivePath)
{
    const QFileInfo info(archivePath);
    if (archivePath == m_path && info.lastModified() == m_mtime && info.size() == m_size) {
        return KIO::WorkerResult::pass();
    }
    m_path.clear();
    m_disk.reset();

    if (AmigaDisk::isDiskImage(archivePath)) {
        const KIO::WorkerResult result = readDiskTree(archivePath);
        if (result.success()) {
            m_path = archivePath;
            m_mtime = info.lastModified();
            m_size = info.size();
        }
        return result;
    }

    KIO::WorkerResult result = KIO::WorkerResult::pass();
    for (const QByteArray &options : charsetOptions(archivePath)) {
        result = readTree(archivePath, options);
        if (result.success()) {
            m_path = archivePath;
            m_mtime = info.lastModified();
            m_size = info.size();
            m_options = options;
            break;
        }
    }
    return result;
}

KIO::WorkerResult LibArchiveWorker::readTree(const QString &archivePath, const QByteArray &options)
{
    const QFileInfo info(archivePath);
    m_nodes.clear();

    QString error;
    ArchivePtr a = openArchive(archivePath, error, options);
    if (!a) {
        return KIO::WorkerResult::fail(KIO::ERR_CANNOT_OPEN_FOR_READING, error);
    }

    Node root;
    root.mtime = info.lastModified().toSecsSinceEpoch();
    root.permissions = 0755;
    m_nodes.push_back(root);

    archive_entry *entry = nullptr;
    int index = 0;
    int result = ARCHIVE_OK;
    while ((result = archive_read_next_header(a.get(), &entry)) == ARCHIVE_OK || result == ARCHIVE_WARN) {
        const QStringList parts = components(decodeName(archive_entry_pathname_utf8(entry), archive_entry_pathname(entry)));
        if (!parts.isEmpty()) {
            Node &node = m_nodes[addPath(parts)];
            const mode_t type = archive_entry_filetype(entry);
            node.type = type ? type : mode_t(S_IFREG);
            node.permissions = archive_entry_perm(entry);
            node.size = archive_entry_size_is_set(entry) ? archive_entry_size(entry) : 0;
            node.mtime = archive_entry_mtime_is_set(entry) ? archive_entry_mtime(entry) : root.mtime;
            node.headerIndex = index;
            if (const char *link = archive_entry_hardlink(entry)) {
                node.hardlinkTarget = components(decodeName(archive_entry_hardlink_utf8(entry), link)).join(u'/');
            }
            if (node.type == S_IFLNK) {
                node.symlinkTarget = decodeName(archive_entry_symlink_utf8(entry), archive_entry_symlink(entry));
            }
        }
        ++index;
    }
    if (result == ARCHIVE_FATAL) {
        const char *message = archive_error_string(a.get());
        const QString error = message ? QString::fromUtf8(message) : u"damaged archive, or entry names in an unknown character set"_s;
        m_nodes.clear();
        return KIO::WorkerResult::fail(KIO::ERR_CANNOT_READ, archivePath + u": "_s + error);
    }

    // Hard links report size 0; show the size of the data they point to.
    for (Node &node : m_nodes) {
        if (!node.hardlinkTarget.isEmpty()) {
            const int target = find(node.hardlinkTarget);
            if (target > 0) {
                node.size = m_nodes[target].size;
            }
        }
    }

    // Folders that only exist through the paths of their files get the newest date inside.
    for (int i = int(m_nodes.size()) - 1; i > 0; --i) {
        Node &node = m_nodes[i];
        if (node.type == S_IFDIR && node.headerIndex < 0 && !node.children.empty()) {
            qint64 newest = 0;
            for (const auto &[name, child] : node.children) {
                newest = std::max(newest, m_nodes[child].mtime);
            }
            node.mtime = newest;
        }
    }

    return KIO::WorkerResult::pass();
}

KIO::WorkerResult LibArchiveWorker::readDiskTree(const QString &diskPath)
{
    m_nodes.clear();
    auto disk = std::make_unique<AmigaDisk>();
    QString error;
    if (!disk->load(diskPath, &error)) {
        return KIO::WorkerResult::fail(KIO::ERR_CANNOT_READ, diskPath + u": "_s + error);
    }

    Node root;
    root.mtime = disk->volumeTime();
    root.permissions = 0755;
    m_nodes.push_back(root);

    for (const AmigaDisk::Entry &entry : disk->entries()) {
        Node &node = m_nodes[addPath(entry.path)];
        switch (entry.type) {
        case AmigaDisk::Type::Directory:
            node.type = S_IFDIR;
            break;
        case AmigaDisk::Type::SoftLink:
            node.type = S_IFLNK;
            node.symlinkTarget = entry.linkTarget;
            break;
        case AmigaDisk::Type::File:
            node.type = S_IFREG;
            node.size = entry.size;
            break;
        }
        node.permissions = entry.permissions;
        node.mtime = entry.mtime;
        node.comment = entry.comment;
        node.headerIndex = int(entry.headerBlock);
    }
    m_disk = std::move(disk);
    return KIO::WorkerResult::pass();
}

KIO::WorkerResult LibArchiveWorker::getFromDisk(const Node &node)
{
    totalSize(node.size);
    KIO::filesize_t processed = 0;
    bool killed = false;
    QString error;
    const bool ok = m_disk->readFile(quint32(node.headerIndex), [&](QByteArrayView chunk) {
        data(chunk.toByteArray());
        processed += chunk.size();
        processedSize(processed);
        killed = wasKilled();
        return !killed;
    }, &error);
    if (!ok) {
        return KIO::WorkerResult::fail(KIO::ERR_CANNOT_READ, error);
    }
    if (!killed) {
        data(QByteArray());
    }
    return KIO::WorkerResult::pass();
}

int LibArchiveWorker::addPath(const QStringList &parts)
{
    int current = 0;
    for (const QString &part : parts) {
        auto it = m_nodes[current].children.find(part);
        if (it != m_nodes[current].children.end()) {
            current = it->second;
            continue;
        }
        Node node;
        node.name = part;
        node.permissions = 0755;
        node.mtime = m_nodes[0].mtime;
        m_nodes.push_back(node);
        const int added = int(m_nodes.size()) - 1;
        m_nodes[current].children.emplace(part, added);
        current = added;
    }
    return current;
}

int LibArchiveWorker::find(const QString &innerPath) const
{
    int current = 0;
    for (const QString &part : components(innerPath)) {
        const auto &children = m_nodes[current].children;
        auto it = children.find(part);
        if (it == children.end() && m_disk) {
            // AmigaDOS names are case-insensitive: S/Startup-Sequence is s/startup-sequence.
            it = std::find_if(children.begin(), children.end(), [&part](const auto &child) {
                return child.first.compare(part, Qt::CaseInsensitive) == 0;
            });
        }
        if (it == children.end()) {
            return -1;
        }
        current = it->second;
    }
    return current;
}

KIO::WorkerResult LibArchiveWorker::splitUrl(const QUrl &url, Location &location) const
{
    // Walk the path from the root until it reaches a file: that's the archive.
    const QString path = url.path(QUrl::FullyDecoded);
    const QStringList parts = path.split(u'/', Qt::SkipEmptyParts);
    QString prefix;
    int i = 0;
    for (; i < parts.size(); ++i) {
        prefix += u'/' + parts.at(i);
        const QFileInfo info(prefix);
        if (!info.exists()) {
            return KIO::WorkerResult::fail(KIO::ERR_DOES_NOT_EXIST, url.toDisplayString());
        }
        if (info.isFile() || (m_amifuse && AmigaRdb::isBlockDevice(prefix))) {
            break; // amifuse: also opens a disk, such as a CF card in a reader
        }
    }
    if (i == parts.size()) {
        return KIO::WorkerResult::fail(KIO::ERR_DOES_NOT_EXIST, url.toDisplayString());
    }
    location.archivePath = prefix;
    location.innerPath = parts.mid(i + 1).join(u'/');
    return KIO::WorkerResult::pass();
}

KIO::WorkerResult LibArchiveWorker::locate(const QUrl &url, Location &location, int &node)
{
    if (const KIO::WorkerResult split = splitUrl(url, location); !split.success()) {
        return split;
    }
    const KIO::WorkerResult loaded = load(location.archivePath);
    if (!loaded.success()) {
        return loaded;
    }
    node = find(location.innerPath);
    if (node < 0) {
        return KIO::WorkerResult::fail(KIO::ERR_DOES_NOT_EXIST, url.toDisplayString());
    }
    return KIO::WorkerResult::pass();
}

KIO::UDSEntry LibArchiveWorker::udsEntry(const Node &node, const QString &name) const
{
    const bool dir = node.type == S_IFDIR;
    KIO::UDSEntry entry;
    entry.fastInsert(KIO::UDSEntry::UDS_NAME, name);
    entry.fastInsert(KIO::UDSEntry::UDS_FILE_TYPE, node.type);
    entry.fastInsert(KIO::UDSEntry::UDS_SIZE, dir ? 0 : node.size);
    entry.fastInsert(KIO::UDSEntry::UDS_MODIFICATION_TIME, node.mtime);
    entry.fastInsert(KIO::UDSEntry::UDS_ACCESS, node.permissions ? node.permissions : (dir ? 0755 : 0644));
    if (!node.symlinkTarget.isEmpty()) {
        entry.fastInsert(KIO::UDSEntry::UDS_LINK_DEST, node.symlinkTarget);
    }
    if (!node.comment.isEmpty()) {
        entry.fastInsert(KIO::UDSEntry::UDS_COMMENT, node.comment);
    }
    return entry;
}

KIO::WorkerResult LibArchiveWorker::amigaDisks(bool listing)
{
    auto folder = [](const QString &name) {
        KIO::UDSEntry entry;
        entry.fastInsert(KIO::UDSEntry::UDS_NAME, name);
        entry.fastInsert(KIO::UDSEntry::UDS_FILE_TYPE, S_IFDIR);
        entry.fastInsert(KIO::UDSEntry::UDS_ACCESS, 0755);
        return entry;
    };
    if (!listing) {
        KIO::UDSEntry entry = folder(u"dev"_s);
        entry.fastInsert(KIO::UDSEntry::UDS_DISPLAY_NAME, u"Amiga Disks"_s);
        statEntry(entry);
        return KIO::WorkerResult::pass();
    }
    KIO::UDSEntryList entries{folder(u"."_s)};
    for (const AmigaRdb::Disk &disk : AmigaRdb::disks()) {
        const QString name = QFileInfo(disk.device).fileName();
        KIO::UDSEntry entry = folder(name);
        entry.fastInsert(KIO::UDSEntry::UDS_SIZE, qint64(disk.size));
        entry.fastInsert(KIO::UDSEntry::UDS_MODIFICATION_TIME, QFileInfo(disk.device).lastModified().toSecsSinceEpoch());
        QString label = name;
        if (!disk.name.isEmpty()) {
            label += u"  ·  "_s + disk.name;
        }
        entry.fastInsert(KIO::UDSEntry::UDS_DISPLAY_NAME, label + u"  ·  "_s + KIO::convertSize(disk.size));
        entry.fastInsert(KIO::UDSEntry::UDS_ICON_NAME, disk.removable ? u"media-flash"_s : u"drive-harddisk"_s);
        QStringList partitions;
        for (const AmigaRdb::Partition &p : disk.partitions) {
            partitions << p.name;
        }
        entry.fastInsert(KIO::UDSEntry::UDS_COMMENT, partitions.join(u", "_s));
        entries.append(entry);
    }
    listEntries(entries);
    return KIO::WorkerResult::pass();
}

KIO::WorkerResult LibArchiveWorker::amifuseRequest(const QUrl &url, bool listing)
{
    // amifuse:/dev lists the disks with Amiga partitions; amifuse:/ leads there.
    const QString path = QDir::cleanPath(url.path(QUrl::FullyDecoded));
    if (path.isEmpty() || path == u"/"_s) {
        QUrl disks = url;
        disks.setPath(u"/dev"_s);
        redirection(disks);
        return KIO::WorkerResult::pass();
    }
    if (path == u"/dev"_s) {
        return amigaDisks(listing);
    }

    Location location;
    if (const KIO::WorkerResult split = splitUrl(url, location); !split.success()) {
        return split;
    }
    const QList<AmigaRdb::Partition> partitions = AmigaRdb::partitions(location.archivePath);
    if (partitions.isEmpty()) {
        return KIO::WorkerResult::fail(KIO::ERR_WORKER_DEFINED, u"%1 has no Amiga partitions."_s.arg(location.archivePath));
    }
    const bool floppy = partitions.size() == 1 && partitions.first().name.isEmpty();
    QString partition;
    QString rest = location.innerPath;
    if (!floppy) {
        if (rest.isEmpty()) {
            // The image itself: a folder of partitions.
            const QFileInfo image(location.archivePath);
            auto entryFor = [&image](const QString &name, quint64 size) {
                KIO::UDSEntry entry;
                entry.fastInsert(KIO::UDSEntry::UDS_NAME, name);
                entry.fastInsert(KIO::UDSEntry::UDS_FILE_TYPE, S_IFDIR);
                entry.fastInsert(KIO::UDSEntry::UDS_ACCESS, 0755);
                entry.fastInsert(KIO::UDSEntry::UDS_SIZE, qint64(size));
                entry.fastInsert(KIO::UDSEntry::UDS_MODIFICATION_TIME, image.lastModified().toSecsSinceEpoch());
                return entry;
            };
            if (!listing) {
                statEntry(entryFor(image.fileName(), 0));
                return KIO::WorkerResult::pass();
            }
            KIO::UDSEntryList entries{entryFor(u"."_s, 0)};
            for (const AmigaRdb::Partition &p : partitions) {
                KIO::UDSEntry entry = entryFor(p.name, p.size);
                // The size column is empty for folders, so the label carries it.
                entry.fastInsert(KIO::UDSEntry::UDS_DISPLAY_NAME, p.name + u"  ·  "_s + p.dosType + u"  ·  "_s + KIO::convertSize(p.size));
                entry.fastInsert(KIO::UDSEntry::UDS_ICON_NAME, u"drive-harddisk"_s);
                entry.fastInsert(KIO::UDSEntry::UDS_COMMENT, p.bootable ? p.dosType + u", bootable"_s : p.dosType);
                entries.append(entry);
            }
            listEntries(entries);
            return KIO::WorkerResult::pass();
        }
        const QString wanted = rest.section(u'/', 0, 0);
        for (const AmigaRdb::Partition &p : partitions) {
            if (p.name.compare(wanted, Qt::CaseInsensitive) == 0) {
                partition = p.name;
            }
        }
        if (partition.isEmpty()) {
            return KIO::WorkerResult::fail(KIO::ERR_DOES_NOT_EXIST, url.toDisplayString());
        }
        rest = rest.section(u'/', 1);
    }

    QString error;
    const QString mountPoint = AmigaMounts::mount(location.archivePath, partition, error);
    if (mountPoint.isEmpty()) {
        return KIO::WorkerResult::fail(KIO::ERR_WORKER_DEFINED, error);
    }
    redirection(QUrl::fromLocalFile(rest.isEmpty() ? mountPoint : mountPoint + u'/' + rest));
    return KIO::WorkerResult::pass();
}

KIO::WorkerResult LibArchiveWorker::stat(const QUrl &url)
{
    if (m_amifuse) {
        return amifuseRequest(url, false);
    }
    Location location;
    int node = -1;
    const KIO::WorkerResult result = locate(url, location, node);
    if (!result.success()) {
        return result;
    }
    QString name = m_nodes[node].name;
    if (node == 0) {
        name = QFileInfo(location.archivePath).fileName();
    }
    statEntry(udsEntry(m_nodes[node], name));
    return KIO::WorkerResult::pass();
}

KIO::WorkerResult LibArchiveWorker::listDir(const QUrl &url)
{
    if (m_amifuse) {
        return amifuseRequest(url, true);
    }
    Location location;
    int node = -1;
    const KIO::WorkerResult result = locate(url, location, node);
    if (!result.success()) {
        return result;
    }
    const Node &dir = m_nodes[node];
    if (dir.type != S_IFDIR) {
        return KIO::WorkerResult::fail(KIO::ERR_IS_FILE, url.toDisplayString());
    }

    KIO::UDSEntryList entries;
    entries.reserve(int(dir.children.size()) + 1);
    entries.append(udsEntry(dir, u"."_s));
    for (const auto &[name, child] : dir.children) {
        entries.append(udsEntry(m_nodes[child], name));
    }
    listEntries(entries);
    return KIO::WorkerResult::pass();
}

KIO::WorkerResult LibArchiveWorker::get(const QUrl &url)
{
    if (m_amifuse) {
        return amifuseRequest(url, false);
    }
    Location location;
    int nodeIndex = -1;
    const KIO::WorkerResult result = locate(url, location, nodeIndex);
    if (!result.success()) {
        return result;
    }
    const Node *node = &m_nodes[nodeIndex];
    if (node->type == S_IFDIR) {
        return KIO::WorkerResult::fail(KIO::ERR_IS_DIRECTORY, url.toDisplayString());
    }
    if (!node->hardlinkTarget.isEmpty()) {
        const int target = find(node->hardlinkTarget);
        if (target > 0) {
            node = &m_nodes[target];
        }
    }
    if (m_disk) {
        const QMimeType mime = QMimeDatabase().mimeTypeForFile(url.fileName(), QMimeDatabase::MatchExtension);
        mimeType(mime.name());
        return getFromDisk(*node);
    }
    const int wanted = node->headerIndex;
    const qint64 size = node->size;

    QString error;
    ArchivePtr a = openArchive(location.archivePath, error, m_options);
    if (!a) {
        return KIO::WorkerResult::fail(KIO::ERR_CANNOT_OPEN_FOR_READING, error);
    }

    archive_entry *entry = nullptr;
    int index = 0;
    int status = ARCHIVE_OK;
    while ((status = archive_read_next_header(a.get(), &entry)) == ARCHIVE_OK || status == ARCHIVE_WARN) {
        if (index == wanted) {
            break;
        }
        ++index;
    }
    if (index != wanted || status == ARCHIVE_FATAL || status == ARCHIVE_EOF) {
        return KIO::WorkerResult::fail(KIO::ERR_CANNOT_READ, url.toDisplayString());
    }

    const QMimeType mime = QMimeDatabase().mimeTypeForFile(url.fileName(), QMimeDatabase::MatchExtension);
    mimeType(mime.name());
    totalSize(size);

    QByteArray buffer(64 * 1024, Qt::Uninitialized);
    KIO::filesize_t processed = 0;
    la_ssize_t read = 0;
    while ((read = archive_read_data(a.get(), buffer.data(), buffer.size())) > 0) {
        data(QByteArray(buffer.constData(), read));
        processed += read;
        processedSize(processed);
        if (wasKilled()) {
            return KIO::WorkerResult::pass();
        }
    }
    if (read < 0) {
        // Typically an encrypted entry or an unsupported compression method.
        return KIO::WorkerResult::fail(KIO::ERR_CANNOT_READ,
                                       url.toDisplayString() + u": "_s + QString::fromUtf8(archive_error_string(a.get())));
    }
    data(QByteArray());
    return KIO::WorkerResult::pass();
}

KIO::WorkerResult LibArchiveWorker::locateForChange(const QUrl &url, Location &location, int &node)
{
    if (!m_writable) {
        return KIO::WorkerResult::fail(KIO::ERR_UNSUPPORTED_ACTION, url.toDisplayString());
    }
    if (const KIO::WorkerResult split = splitUrl(url, location); !split.success()) {
        return split;
    }
    if (location.innerPath.isEmpty()) {
        return KIO::WorkerResult::fail(KIO::ERR_ACCESS_DENIED, url.toDisplayString());
    }
    if (const KIO::WorkerResult loaded = load(location.archivePath); !loaded.success()) {
        return loaded;
    }
    if (!m_disk) {
        return KIO::WorkerResult::fail(KIO::ERR_UNSUPPORTED_ACTION, url.toDisplayString());
    }
    const int slash = location.innerPath.lastIndexOf(u'/');
    const int parent = find(slash < 0 ? QString() : location.innerPath.left(slash));
    if (parent < 0) {
        return KIO::WorkerResult::fail(KIO::ERR_DOES_NOT_EXIST, url.adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash).toDisplayString());
    }
    if (m_nodes[parent].type != S_IFDIR) {
        return KIO::WorkerResult::fail(KIO::ERR_IS_FILE, url.adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash).toDisplayString());
    }
    node = find(location.innerPath);
    return KIO::WorkerResult::pass();
}

KIO::WorkerResult LibArchiveWorker::checkName(const QString &innerPath) const
{
    const QString name = innerPath.section(u'/', -1);
    const int maxLength = m_disk && m_disk->hasLongNames() ? 107 : 30;
    if (name.contains(u':')) {
        return KIO::WorkerResult::fail(KIO::ERR_WORKER_DEFINED, u"Amiga file names can't contain “:”: %1"_s.arg(name));
    }
    if (name.size() > maxLength) {
        return KIO::WorkerResult::fail(KIO::ERR_WORKER_DEFINED,
                                       u"Names on this disk can be at most %1 characters long: %2"_s.arg(maxLength).arg(name));
    }
    for (const QChar c : name) {
        if (c.unicode() > 0xff || c.unicode() < 0x20) {
            return KIO::WorkerResult::fail(KIO::ERR_WORKER_DEFINED,
                                           u"Amiga file names can only use Latin-1 characters: %1"_s.arg(name));
        }
    }
    return KIO::WorkerResult::pass();
}

KIO::WorkerResult LibArchiveWorker::runXdftool(const QString &disk, const QList<QStringList> &commands)
{
    if (!AmigaSettings::writingAllowed()) {
        return KIO::WorkerResult::fail(KIO::ERR_WORKER_DEFINED,
                                       u"Changing Amiga disk images is turned off. You can turn it on in Settings → Configure KorinaFM."_s);
    }
    const QString tool = AmigaSettings::xdftool();
    if (tool.isEmpty()) {
        return KIO::WorkerResult::fail(KIO::ERR_WORKER_DEFINED,
                                       u"Changing Amiga disk images needs xdftool from amitools. Install it (for example "
                                       "“pip install amitools” in a Python venv) and set its path in Settings → Configure KorinaFM."_s);
    }

    // Workers run in parallel: never let two xdftool runs write the same image at once.
    const QByteArray key = QCryptographicHash::hash(QFile::encodeName(disk), QCryptographicHash::Sha1).toHex();
    QLockFile lock(QDir::tempPath() + u"/korinafm-adf-"_s + QString::fromLatin1(key) + u".lock"_s);
    if (!lock.tryLock(60 * 1000)) {
        return KIO::WorkerResult::fail(KIO::ERR_WORKER_DEFINED, u"%1 is busy with another change."_s.arg(disk));
    }

    // Commands are joined by a separator no file name will equal.
    const QString separator = u"+korinafm+"_s;
    QStringList arguments{u"-s"_s, separator, disk};
    for (const QStringList &command : commands) {
        if (arguments.size() > 3) {
            arguments << separator;
        }
        arguments << command;
    }
    QProcess process;
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start(tool, arguments);
    const bool finished = process.waitForFinished(5 * 60 * 1000);
    m_path.clear(); // the image changed (or might have): read it again next time
    if (!finished || process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        QString output = QString::fromUtf8(process.readAll()).trimmed();
        if (output.isEmpty()) {
            output = process.errorString();
        }
        // The last lines carry the reason, e.g. "FSError: Disk full".
        const QStringList lines = output.split(u'\n', Qt::SkipEmptyParts);
        const QString reason = lines.mid(qMax(0, lines.size() - 2)).join(u'\n');
        const bool full = reason.contains(u"No Free Blocks"_s, Qt::CaseInsensitive) || reason.contains(u"full"_s, Qt::CaseInsensitive);
        return KIO::WorkerResult::fail(full ? KIO::ERR_DISK_FULL : KIO::ERR_WORKER_DEFINED,
                                       full ? disk : u"xdftool could not change %1:\n%2"_s.arg(disk, reason));
    }
    return KIO::WorkerResult::pass();
}

KIO::WorkerResult LibArchiveWorker::put(const QUrl &url, int, KIO::JobFlags flags)
{
    Location location;
    int node = -1;
    if (const KIO::WorkerResult result = locateForChange(url, location, node); !result.success()) {
        return result;
    }
    if (const KIO::WorkerResult result = checkName(location.innerPath); !result.success()) {
        return result;
    }
    if (node >= 0 && m_nodes[node].type == S_IFDIR) {
        return KIO::WorkerResult::fail(KIO::ERR_DIR_ALREADY_EXIST, url.toDisplayString());
    }
    if (node >= 0 && !(flags & KIO::Overwrite)) {
        return KIO::WorkerResult::fail(KIO::ERR_FILE_ALREADY_EXIST, url.toDisplayString());
    }

    // Collect the data in a temporary file named like the target, then write it in.
    QTemporaryDir temp;
    QFile file(temp.filePath(location.innerPath.section(u'/', -1)));
    if (!temp.isValid() || !file.open(QIODevice::WriteOnly)) {
        return KIO::WorkerResult::fail(KIO::ERR_CANNOT_WRITE, file.fileName());
    }
    int read = 0;
    do {
        dataReq();
        QByteArray buffer;
        read = readData(buffer);
        if (read > 0 && file.write(buffer) != buffer.size()) {
            return KIO::WorkerResult::fail(KIO::ERR_CANNOT_WRITE, file.fileName());
        }
    } while (read > 0);
    file.close();
    if (read < 0) {
        return KIO::WorkerResult::fail(KIO::ERR_CANNOT_READ, url.toDisplayString());
    }

    QList<QStringList> commands;
    if (node >= 0) {
        commands.append({u"delete"_s, location.innerPath});
    }
    commands.append({u"write"_s, file.fileName(), location.innerPath});
    return runXdftool(location.archivePath, commands);
}

KIO::WorkerResult LibArchiveWorker::mkdir(const QUrl &url, int)
{
    Location location;
    int node = -1;
    if (const KIO::WorkerResult result = locateForChange(url, location, node); !result.success()) {
        return result;
    }
    if (node >= 0) {
        return KIO::WorkerResult::fail(m_nodes[node].type == S_IFDIR ? KIO::ERR_DIR_ALREADY_EXIST : KIO::ERR_FILE_ALREADY_EXIST,
                                       url.toDisplayString());
    }
    if (const KIO::WorkerResult result = checkName(location.innerPath); !result.success()) {
        return result;
    }
    return runXdftool(location.archivePath, {{u"makedir"_s, location.innerPath}});
}

KIO::WorkerResult LibArchiveWorker::del(const QUrl &url, bool)
{
    Location location;
    int node = -1;
    if (const KIO::WorkerResult result = locateForChange(url, location, node); !result.success()) {
        return result;
    }
    if (node < 0) {
        return KIO::WorkerResult::fail(KIO::ERR_DOES_NOT_EXIST, url.toDisplayString());
    }
    return runXdftool(location.archivePath, {{u"delete"_s, location.innerPath}});
}

KIO::WorkerResult LibArchiveWorker::rename(const QUrl &src, const QUrl &dest, KIO::JobFlags flags)
{
    Location from;
    Location to;
    int fromNode = -1;
    int toNode = -1;
    if (const KIO::WorkerResult result = locateForChange(dest, to, toNode); !result.success()) {
        return result;
    }
    if (const KIO::WorkerResult result = locateForChange(src, from, fromNode); !result.success()) {
        return result;
    }
    if (from.archivePath != to.archivePath) {
        // Between disks: KIO falls back to copy and delete.
        return KIO::WorkerResult::fail(KIO::ERR_UNSUPPORTED_ACTION, src.toDisplayString());
    }
    if (fromNode < 0) {
        return KIO::WorkerResult::fail(KIO::ERR_DOES_NOT_EXIST, src.toDisplayString());
    }
    if (const KIO::WorkerResult result = checkName(to.innerPath); !result.success()) {
        return result;
    }
    QList<QStringList> commands;
    // toNode == fromNode: a change of case only, which AmigaDOS sees as the same name.
    if (toNode >= 0 && toNode != fromNode) {
        if (!(flags & KIO::Overwrite)) {
            return KIO::WorkerResult::fail(m_nodes[toNode].type == S_IFDIR ? KIO::ERR_DIR_ALREADY_EXIST : KIO::ERR_FILE_ALREADY_EXIST,
                                           dest.toDisplayString());
        }
        commands.append({u"delete"_s, to.innerPath});
    }
    commands.append({u"rename"_s, from.innerPath, to.innerPath});
    return runXdftool(from.archivePath, commands);
}

extern "C" Q_DECL_EXPORT int kdemain(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    app.setApplicationName(u"kio_libarchive"_s);
    if (argc != 4) {
        fprintf(stderr, "Usage: kio_libarchive protocol domain-socket1 domain-socket2\n");
        return -1;
    }
    LibArchiveWorker worker(argv[1], argv[2], argv[3]);
    worker.dispatchLoop();
    return 0;
}

#include "libarchiveworker.moc"
