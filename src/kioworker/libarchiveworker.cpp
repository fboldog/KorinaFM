// SPDX-License-Identifier: GPL-3.0-or-later
//
// libarchive:/ — a read-only KIO worker for every archive format libarchive can read.
//
// URL layout: libarchive:/home/me/Games/Turrican.lha/data/intro.iff
//             └── path to the archive file ──┘└─ path inside it ─┘
//
// The archive's table of contents is scanned once and cached for as long as the file's
// size and modification time stay the same; KIO keeps idle workers around, so browsing
// within one archive does not rescan it.

#include <KIO/WorkerBase>

#include <QCoreApplication>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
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
    LibArchiveWorker(const QByteArray &pool, const QByteArray &app)
        : KIO::WorkerBase("libarchive", pool, app)
    {
    }

    KIO::WorkerResult listDir(const QUrl &url) override;
    KIO::WorkerResult stat(const QUrl &url) override;
    KIO::WorkerResult get(const QUrl &url) override;

private:
    struct Location {
        QString archivePath;
        QString innerPath;
    };

    KIO::WorkerResult locate(const QUrl &url, Location &location, int &node);
    KIO::WorkerResult load(const QString &archivePath);
    KIO::WorkerResult readTree(const QString &archivePath, const QByteArray &options);
    int find(const QString &innerPath) const;
    int addPath(const QStringList &parts);
    KIO::UDSEntry udsEntry(const Node &node, const QString &name) const;

    QString m_path;
    QDateTime m_mtime;
    qint64 m_size = -1;
    QByteArray m_options; // charset options the cached tree was read with
    std::vector<Node> m_nodes; // m_nodes[0] is the archive root
};

KIO::WorkerResult LibArchiveWorker::load(const QString &archivePath)
{
    const QFileInfo info(archivePath);
    if (archivePath == m_path && info.lastModified() == m_mtime && info.size() == m_size) {
        return KIO::WorkerResult::pass();
    }
    m_path.clear();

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
        const auto it = m_nodes[current].children.find(part);
        if (it == m_nodes[current].children.end()) {
            return -1;
        }
        current = it->second;
    }
    return current;
}

KIO::WorkerResult LibArchiveWorker::locate(const QUrl &url, Location &location, int &node)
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
        if (info.isFile()) {
            break;
        }
    }
    if (i == parts.size()) {
        return KIO::WorkerResult::fail(KIO::ERR_DOES_NOT_EXIST, url.toDisplayString());
    }
    location.archivePath = prefix;
    location.innerPath = parts.mid(i + 1).join(u'/');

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
    return entry;
}

KIO::WorkerResult LibArchiveWorker::stat(const QUrl &url)
{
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

extern "C" Q_DECL_EXPORT int kdemain(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    app.setApplicationName(u"kio_libarchive"_s);
    if (argc != 4) {
        fprintf(stderr, "Usage: kio_libarchive protocol domain-socket1 domain-socket2\n");
        return -1;
    }
    LibArchiveWorker worker(argv[2], argv[3]);
    worker.dispatchLoop();
    return 0;
}

#include "libarchiveworker.moc"
