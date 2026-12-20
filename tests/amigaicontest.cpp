// SPDX-FileCopyrightText: 2026 Ferenc Boldog
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
#include "amigaicon.h"

#include <QBuffer>
#include <QTest>
#include <QtEndian>

using namespace Qt::StringLiterals;

namespace
{
void put8(QByteArray &out, quint8 v)
{
    out.append(char(v));
}
void put16(QByteArray &out, quint16 v)
{
    put8(out, v >> 8);
    put8(out, v & 0xff);
}
void put32(QByteArray &out, quint32 v)
{
    put16(out, v >> 16);
    put16(out, v & 0xffff);
}
void putString(QByteArray &out, const QByteArray &s)
{
    put32(out, quint32(s.size() + 1));
    out.append(s);
    out.append('\0');
}

// A struct Image and its bitplanes, from one pen a pixel.
QByteArray planarImage(int width, int height, int depth, const QList<int> &pens)
{
    QByteArray out;
    put16(out, 0);
    put16(out, 0);
    put16(out, width);
    put16(out, height);
    put16(out, depth);
    put32(out, 1); // ImageData
    put8(out, (1 << depth) - 1); // PlanePick
    put8(out, 0);
    put32(out, 0);
    const int rowBytes = (width + 15) / 16 * 2;
    for (int plane = 0; plane < depth; ++plane) {
        for (int y = 0; y < height; ++y) {
            QByteArray row(rowBytes, '\0');
            for (int x = 0; x < width; ++x) {
                if (pens[y * width + x] & (1 << plane)) {
                    row[x / 8] = char(quint8(row[x / 8]) | (0x80 >> (x % 8)));
                }
            }
            out.append(row);
        }
    }
    return out;
}

struct Classic {
    quint8 type = 4; // project
    quint16 flags = 0; // GADGHCOMP
    quint32 revision = 1;
    bool drawer = false;
    QByteArray normal;
    QByteArray selected;
    QByteArray defaultTool;
    QList<QByteArray> toolTypes;
    qint32 stack = 0;
};

QByteArray diskObject(const Classic &icon)
{
    QByteArray out;
    put16(out, 0xE310);
    put16(out, 1);
    put32(out, 0); // NextGadget
    put16(out, 0);
    put16(out, 0);
    put16(out, 0);
    put16(out, 0);
    put16(out, icon.flags);
    put16(out, 3); // Activation
    put16(out, 1); // GadgetType
    put32(out, icon.normal.isEmpty() ? 0 : 1);
    put32(out, icon.selected.isEmpty() ? 0 : 1);
    put32(out, 0);
    put32(out, 0);
    put32(out, 0);
    put16(out, 0);
    put32(out, icon.revision);
    put8(out, icon.type);
    put8(out, 0);
    put32(out, icon.defaultTool.isEmpty() ? 0 : 1);
    put32(out, icon.toolTypes.isEmpty() ? 0 : 1);
    put32(out, 0x80000000); // NO_ICON_POSITION
    put32(out, 0x80000000);
    put32(out, icon.drawer ? 1 : 0);
    put32(out, 0); // ToolWindow
    put32(out, quint32(icon.stack));
    Q_ASSERT(out.size() == 78);
    if (icon.drawer) {
        out.append(QByteArray(56, '\x01'));
    }
    out.append(icon.normal);
    out.append(icon.selected);
    if (!icon.defaultTool.isEmpty()) {
        putString(out, icon.defaultTool);
    }
    if (!icon.toolTypes.isEmpty()) {
        put32(out, quint32((icon.toolTypes.size() + 1) * 4));
        for (const QByteArray &t : icon.toolTypes) {
            putString(out, t);
        }
    }
    if (icon.drawer && icon.revision) {
        out.append(QByteArray(6, '\0'));
    }
    return out;
}

class Bits
{
public:
    void put(quint32 value, int bits)
    {
        for (int i = bits - 1; i >= 0; --i) {
            if (m_bit % 8 == 0) {
                m_data.append('\0');
            }
            if (value & (1u << i)) {
                m_data.back() = char(quint8(m_data.back()) | (0x80 >> (m_bit % 8)));
            }
            ++m_bit;
        }
    }
    QByteArray data() const
    {
        return m_data;
    }

private:
    QByteArray m_data;
    int m_bit = 0;
};

void chunk(QByteArray &out, const char *id, const QByteArray &data)
{
    out.append(id, 4);
    put32(out, quint32(data.size()));
    out.append(data);
    if (data.size() & 1) {
        out.append('\0');
    }
}

QByteArray imag(quint8 transparent, int colours, quint8 flags, bool rle, int depth, const QByteArray &pixels, const QByteArray &palette)
{
    QByteArray out;
    put8(out, transparent);
    put8(out, colours - 1);
    put8(out, flags);
    put8(out, rle ? 1 : 0);
    put8(out, 0); // the palette is not compressed
    put8(out, depth);
    put16(out, quint16(pixels.size() - 1));
    put16(out, quint16(qMax<qsizetype>(palette.size(), 1) - 1));
    out.append(pixels);
    out.append(palette);
    return out;
}

QByteArray glowForm(int width, int height, const QList<QByteArray> &imags)
{
    QByteArray body = "ICON";
    QByteArray face;
    put8(face, width - 1);
    put8(face, height - 1);
    put8(face, 0);
    put8(face, 0x11);
    put16(face, 0);
    chunk(body, "FACE", face);
    for (const QByteArray &i : imags) {
        chunk(body, "IMAG", i);
    }
    QByteArray out = "FORM";
    put32(out, quint32(body.size()));
    out.append(body);
    return out;
}

constexpr QRgb Clear = 0;
constexpr QRgb Grey = 0xffaaaaaa;
constexpr QRgb Black = 0xff000000;
constexpr QRgb White = 0xffffffff;
constexpr QRgb Blue = 0xff6688bb;

QList<QRgb> pixels(const QImage &image)
{
    QList<QRgb> out;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const QRgb p = image.pixel(x, y);
            out.append(qAlpha(p) == 0 ? Clear : p);
        }
    }
    return out;
}
}

class AmigaIconTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void classicProject()
    {
        Classic c;
        c.normal = planarImage(3, 2, 2, {0, 1, 2, 3, 0, 1});
        c.defaultTool = "SYS:Utilities/MultiView";
        c.toolTypes = {"FILETYPE=TEXT", "DONOTWAIT"};
        c.stack = 4096;
        AmigaIcon icon;
        QString error;
        QVERIFY2(icon.read(diskObject(c), &error), qPrintable(error));
        QCOMPARE(icon.type(), AmigaIcon::Type::Project);
        QCOMPARE(icon.defaultTool(), u"SYS:Utilities/MultiView"_s);
        QCOMPARE(icon.toolTypes(), QStringList({u"FILETYPE=TEXT"_s, u"DONOTWAIT"_s}));
        QCOMPARE(icon.stackSize(), 4096);
        QVERIFY(!icon.isOldStyle());
        QCOMPARE(icon.backdrop(), QColor::fromRgb(Grey));
        QVERIFY(icon.glowImages().isEmpty());
        QCOMPARE(icon.classicImages().size(), 2);
        QCOMPARE(pixels(icon.classicImages()[0]), QList<QRgb>({Clear, Black, White, Blue, Clear, Black}));
        // No selected image and complement highlighting: the pens are inverted.
        QCOMPARE(pixels(icon.classicImages()[1]), QList<QRgb>({Blue, White, Black, Clear, Blue, White}));
    }

    void drawerWithSelectedImage()
    {
        Classic c;
        c.type = 2;
        c.flags = 2; // GADGHIMAGE
        c.drawer = true;
        c.normal = planarImage(17, 1, 1, QList<int>(17, 1));
        c.selected = planarImage(17, 1, 2, QList<int>(17, 2));
        c.toolTypes = {"A"};
        AmigaIcon icon;
        QString error;
        QVERIFY2(icon.read(diskObject(c), &error), qPrintable(error));
        QCOMPARE(icon.type(), AmigaIcon::Type::Drawer);
        QCOMPARE(icon.toolTypes(), QStringList({u"A"_s}));
        QCOMPARE(icon.classicImages().size(), 2);
        QCOMPARE(icon.classicImages()[0].size(), QSize(17, 1));
        QCOMPARE(pixels(icon.classicImages()[0]), QList<QRgb>(17, Black));
        QCOMPARE(pixels(icon.classicImages()[1]), QList<QRgb>(17, White));
    }

    void oldStyle()
    {
        Classic c;
        c.revision = 0;
        c.flags = 3; // GADGHNONE: no selected image
        c.normal = planarImage(1, 1, 2, {3});
        AmigaIcon icon;
        QString error;
        QVERIFY2(icon.read(diskObject(c), &error), qPrintable(error));
        QVERIFY(icon.isOldStyle());
        QCOMPARE(icon.backdrop(), QColor::fromRgb(0xff0055aa));
        QCOMPARE(icon.classicImages().size(), 1);
        QCOMPARE(pixels(icon.classicImages()[0]), QList<QRgb>({0xffff8800}));
    }

    void glowIcon()
    {
        Classic c;
        c.revision = 0; // some icon editors leave it at 0
        c.normal = planarImage(2, 2, 1, {1, 1, 1, 1});
        c.toolTypes = {"X=1"};
        // 0, 1, 1, 2 run-length coded in 2-bit values: one literal, a run of two, a literal.
        Bits rle;
        rle.put(0, 8);
        rle.put(0, 2);
        rle.put(255, 8);
        rle.put(1, 2);
        rle.put(0, 8);
        rle.put(2, 2);
        const QByteArray palette("\x10\x20\x30\x40\x50\x60\x70\x80\x90", 9);
        const QByteArray first = imag(0, 3, 3, true, 2, rle.data(), palette);
        // The selected image: no palette (the first one's is used), a byte a pixel.
        const QByteArray second = imag(0, 3, 0, false, 8, QByteArray("\x02\x00\x01\x02", 4), {});
        const QByteArray data = diskObject(c) + glowForm(2, 2, {first, second});

        AmigaIcon icon;
        QString error;
        QVERIFY2(icon.read(data, &error), qPrintable(error));
        QCOMPARE(icon.toolTypes(), QStringList({u"X=1"_s}));
        QVERIFY(!icon.isOldStyle()); // GlowIcons are from OS 3.5, whatever the revision says
        QCOMPARE(icon.classicImages().size(), 2);
        QCOMPARE(pixels(icon.classicImages()[0]), QList<QRgb>(4, Black));
        QCOMPARE(icon.glowImages().size(), 2);
        QCOMPARE(pixels(icon.glowImages()[0]), QList<QRgb>({Clear, 0xff405060, 0xff405060, 0xff708090}));
        // The transparency flag is not set on the second image, so pen 0 is drawn.
        QCOMPARE(pixels(icon.glowImages()[1]), QList<QRgb>({0xff708090, 0xff102030, 0xff405060, 0xff708090}));
    }

    void pngIcon()
    {
        QImage normal(4, 3, QImage::Format_ARGB32);
        normal.fill(Qt::red);
        QImage selected(4, 3, QImage::Format_ARGB32);
        selected.fill(Qt::green);
        QByteArray data;
        for (const QImage &image : {normal, selected}) {
            QBuffer buffer;
            buffer.open(QIODevice::WriteOnly);
            QVERIFY(image.save(&buffer, "PNG"));
            data += buffer.data();
        }
        QVERIFY(AmigaIcon::looksLikeIcon(data));
        AmigaIcon icon;
        QString error;
        QVERIFY2(icon.read(data, &error), qPrintable(error));
        QCOMPARE(icon.pngImages().size(), 2);
        QCOMPARE(icon.pngImages()[0].pixel(0, 0), QColor(Qt::red).rgba());
        QCOMPARE(icon.pngImages()[1].pixel(3, 2), QColor(Qt::green).rgba());
    }

    void rejectsOtherFiles()
    {
        AmigaIcon icon;
        QString error;
        QVERIFY(!AmigaIcon::looksLikeIcon("This is foo.info, produced by makeinfo"));
        QVERIFY(!icon.read("This is foo.info, produced by makeinfo", &error));
        QVERIFY(!icon.read({}, &error));
    }

    void survivesTruncation()
    {
        Classic c;
        c.normal = planarImage(16, 16, 3, QList<int>(256, 5));
        c.defaultTool = "C:More";
        c.toolTypes = {"A", "B"};
        const QByteArray data = diskObject(c) + glowForm(16, 16, {imag(0, 2, 3, false, 8, QByteArray(256, '\1'), QByteArray(6, '\x7f'))});
        AmigaIcon icon;
        QString error;
        QVERIFY(icon.read(data, &error));
        for (qsizetype size = 0; size < data.size(); ++size) {
            icon.read(data.left(size), &error); // must not crash or read past the end
        }
    }
};

QTEST_GUILESS_MAIN(AmigaIconTest)

#include "amigaicontest.moc"
