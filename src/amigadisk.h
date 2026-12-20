// SPDX-FileCopyrightText: 2026 Ferenc Boldog
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
#pragma once

#include <QByteArray>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

#include <functional>
#include <memory>

class QFile;

/*
 * Read-only access to Amiga floppy disk images (.adf, and compressed ones such as .adz)
 * with an AmigaDOS file system: OFS and FFS, including the international, directory
 * cache and long file name (AmigaOS 3.2) variants, DOS\0 to DOS\7.
 *
 * Writing goes through amitools' xdftool instead (see amigasettings.h).
 *
 * The whole image is kept in memory; a high-density floppy is 1.7 MB.
 */
class AmigaDisk
{
public:
    enum class Type {
        File,
        Directory,
        SoftLink,
    };

    struct Entry {
        QStringList path; // components from the root of the disk
        Type type = Type::File;
        qint64 size = 0;
        qint64 mtime = 0; // seconds since the Unix epoch (the disk stores local time)
        int permissions = 0644; // Unix-style, from the Amiga protection bits
        QString comment;
        QString linkTarget; // soft links: the Amiga path they point to
        quint32 headerBlock = 0; // pass to readFile()
    };

    // True when path is a disk image with an AmigaDOS file system: a floppy, or a hard
    // disk partition saved on its own (a partition hardfile, no RDB). Raw images are
    // checked by reading two blocks; compressed floppies are unpacked (they are small).
    static bool isDiskImage(const QString &path);

    bool load(const QString &path, QString *error);
    bool open(const QByteArray &image, QString *error);

    QString volumeName() const;
    qint64 volumeTime() const;
    bool isFastFileSystem() const;
    bool hasLongNames() const;

    // Every file, folder and link on the disk, parents before their children.
    QList<Entry> entries() const;

    // Streams the contents of the file whose header is at headerBlock to sink, which
    // returns false to stop early.
    bool readFile(quint32 headerBlock, const std::function<bool(QByteArrayView)> &sink, QString *error) const;

private:
    quint32 longAt(quint32 block, int offset) const;
    bool isValidBlock(quint32 block) const;
    bool isHeader(quint32 block) const;
    QString nameOf(quint32 block) const;
    QString commentOf(quint32 block) const;
    qint64 timeOf(quint32 block) const;
    QString pathOf(quint32 block) const;
    void walk(quint32 dirBlock, const QStringList &prefix, QList<Entry> &out, QSet<quint32> &seen, int depth) const;

    QByteArray m_image; // the whole image, or a view of m_file's mapping
    std::shared_ptr<QFile> m_file; // a mapped raw image
    quint32 m_blocks = 0;
    quint32 m_root = 0;
    quint8 m_flags = 0; // the last byte of the DOS type: bit 0 FFS, bit 1 international, bit 2 dir cache;
                        // 6 and 7 are the long file name modes
};
