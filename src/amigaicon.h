// SPDX-FileCopyrightText: 2026 Ferenc Boldog
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
#pragma once

#include <QByteArray>
#include <QColor>
#include <QImage>
#include <QList>
#include <QString>
#include <QStringList>

/*
 * An AmigaOS Workbench icon (a .info file): the classic planar images, the OS 3.5
 * GlowIcons stored in the FORM ICON chunk after them, and OS 4 PNG icons. Images
 * come out as ARGB with the transparent parts clear; a classic image's pen 0 is
 * the Workbench background, which backdrop() gives.
 */
class AmigaIcon
{
public:
    enum class Type {
        Unknown,
        Disk,
        Drawer,
        Tool,
        Project,
        Garbage,
        Device,
        Kick,
        AppIcon,
    };

    // Reads an icon; false (with a reason in error) if data isn't one.
    bool read(const QByteArray &data, QString *error);

    // Quick check of the first bytes: a DiskObject or a PNG.
    static bool looksLikeIcon(const QByteArray &head);

    Type type() const
    {
        return m_type;
    }
    QString defaultTool() const
    {
        return m_defaultTool;
    }
    QStringList toolTypes() const
    {
        return m_toolTypes;
    }
    qint32 stackSize() const
    {
        return m_stackSize;
    }
    // True for an OS 1.x icon, drawn in the four colours of that Workbench.
    bool isOldStyle() const
    {
        return m_oldStyle;
    }
    QColor backdrop() const;

    // Normal and, when the icon has one, selected image. Each list is empty when the
    // icon has no images of that kind.
    QList<QImage> classicImages() const
    {
        return m_classic;
    }
    QList<QImage> glowImages() const
    {
        return m_glow;
    }
    QList<QImage> pngImages() const
    {
        return m_png;
    }

private:
    bool readDiskObject(const QByteArray &data, QString *error);
    void readGlowIcon(const QByteArray &data, qsizetype from);
    void readPng(const QByteArray &data);

    Type m_type = Type::Unknown;
    QString m_defaultTool;
    QStringList m_toolTypes;
    qint32 m_stackSize = 0;
    bool m_oldStyle = false;
    QList<QImage> m_classic;
    QList<QImage> m_glow;
    QList<QImage> m_png;
};
