// SPDX-FileCopyrightText: 2026 Ferenc Boldog
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
#pragma once

#include <QByteArray>
#include <QList>
#include <QtEndian>

#include <utility>

// Builds an LHA archive the way old Amiga archivers did: level-0 headers ("generic" OS),
// stored (-lh0-) data, and entry names as raw 8-bit Latin-1 bytes. libarchive's default
// Shift-JIS decoding fails on a name like "espa\xf1ol", and the lha tool can't write such
// names on a UTF-8 system, so the test writes the bytes itself.
inline QByteArray amigaLha(const QList<std::pair<QByteArray, QByteArray>> &entries) // raw name, data
{
    const auto crc16 = [](const QByteArray &data) {
        quint16 crc = 0;
        for (const char c : data) {
            crc ^= quint8(c);
            for (int bit = 0; bit < 8; ++bit) {
                crc = (crc & 1) ? (crc >> 1) ^ 0xA001 : crc >> 1;
            }
        }
        return crc;
    };
    const auto le16 = [](quint16 v) {
        QByteArray b(2, Qt::Uninitialized);
        qToLittleEndian(v, b.data());
        return b;
    };
    const auto le32 = [](quint32 v) {
        QByteArray b(4, Qt::Uninitialized);
        qToLittleEndian(v, b.data());
        return b;
    };

    QByteArray archive;
    for (const auto &[name, data] : entries) {
        QByteArray body = "-lh0-";
        body += le32(data.size()); // packed size
        body += le32(data.size()); // original size
        body += le16(0); // DOS time
        body += le16(0x2d21); // DOS date: 2002-09-01
        body += char(0x20); // attribute: archive
        body += char(0); // header level
        body += char(name.size());
        body += name;
        body += le16(crc16(data));
        quint8 sum = 0;
        for (const char c : std::as_const(body)) {
            sum += quint8(c);
        }
        archive += char(body.size());
        archive += char(sum);
        archive += body;
        archive += data;
    }
    archive += char(0); // end of archive
    return archive;
}
