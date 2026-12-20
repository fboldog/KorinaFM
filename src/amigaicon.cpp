// SPDX-FileCopyrightText: 2026 Ferenc Boldog
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
#include "amigaicon.h"

#include <QtEndian>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace
{
constexpr quint16 DiskObjectMagic = 0xE310;
constexpr qsizetype DiskObjectSize = 78;
constexpr qsizetype DrawerDataSize = 56; // a NewWindow and the drawer's scroll position
constexpr qsizetype DrawerData2Size = 6; // OS 2 adds the flags and view modes, at the end
constexpr qsizetype ImageSize = 20; // struct Image
constexpr int MaxSide = 1024; // larger is not an icon but a damaged file

const QByteArray PngSignature("\x89PNG\r\n\x1a\n", 8);

// A big-endian reader that stops at the end of the data instead of running past it.
class Reader
{
public:
    explicit Reader(const QByteArray &data, qsizetype pos = 0)
        : m_data(data)
        , m_pos(pos)
    {
    }

    bool ok() const
    {
        return m_ok;
    }
    qsizetype pos() const
    {
        return m_pos;
    }

    QByteArrayView take(qsizetype n)
    {
        if (!m_ok || n < 0 || n > m_data.size() - m_pos) {
            m_ok = false;
            return {};
        }
        const QByteArrayView view(m_data.constData() + m_pos, n);
        m_pos += n;
        return view;
    }
    void skip(qsizetype n)
    {
        take(n);
    }
    quint8 u8()
    {
        const QByteArrayView b = take(1);
        return b.isEmpty() ? 0 : quint8(b[0]);
    }
    quint16 u16()
    {
        const QByteArrayView b = take(2);
        return b.isEmpty() ? 0 : qFromBigEndian<quint16>(b.data());
    }
    quint32 u32()
    {
        const QByteArrayView b = take(4);
        return b.isEmpty() ? 0 : qFromBigEndian<quint32>(b.data());
    }

    // A length-prefixed string as icon.library writes it: the length counts the NUL.
    QString string()
    {
        QByteArrayView text = take(u32());
        while (!text.isEmpty() && text.back() == '\0') {
            text.chop(1);
        }
        return QString::fromLatin1(text);
    }

private:
    const QByteArray &m_data;
    qsizetype m_pos;
    bool m_ok = true;
};

// Reads values of up to 8 bits, most significant bit first.
class BitReader
{
public:
    explicit BitReader(QByteArrayView data)
        : m_data(data)
    {
    }

    bool read(int bits, quint8 *out)
    {
        if (m_bit + bits > m_data.size() * 8) {
            return false;
        }
        quint32 value = 0;
        for (int i = 0; i < bits; ++i, ++m_bit) {
            const quint8 byte = quint8(m_data[m_bit / 8]);
            value = (value << 1) | ((byte >> (7 - m_bit % 8)) & 1);
        }
        *out = quint8(value);
        return true;
    }

private:
    QByteArrayView m_data;
    qsizetype m_bit = 0;
};

// The GlowIcon run-length coding: an 8-bit control n, then n + 1 literal values (n < 128)
// or one value repeated 257 - n times (n > 128). The values are `bits` wide.
QByteArray unpackRle(QByteArrayView data, int bits, qsizetype count)
{
    QByteArray out;
    out.reserve(count);
    BitReader in(data);
    quint8 control = 0;
    quint8 value = 0;
    while (out.size() < count && in.read(8, &control)) {
        if (control < 128) {
            for (int i = 0; i <= control && in.read(bits, &value); ++i) {
                out.append(char(value));
            }
        } else if (control > 128) {
            if (!in.read(bits, &value)) {
                break;
            }
            out.append(257 - control, char(value));
        }
    }
    out.resize(count, '\0');
    return out;
}

QByteArray unpackPlain(QByteArrayView data, int bits, qsizetype count)
{
    if (data.size() >= count) { // a byte a pixel
        return data.first(count).toByteArray();
    }
    QByteArray out;
    out.reserve(count);
    BitReader in(data);
    quint8 value = 0;
    while (out.size() < count && in.read(bits, &value)) {
        out.append(char(value));
    }
    out.resize(count, '\0');
    return out;
}

// The default Workbench palettes: OS 1.x, and OS 2/3 with the MagicWB colours for pens 4-7.
QList<QRgb> classicPalette(bool oldStyle, int depth)
{
    QList<QRgb> palette = oldStyle ? QList<QRgb>{0xff0055aa, 0xffffffff, 0xff000022, 0xffff8800}
                                   : QList<QRgb>{0xffaaaaaa,
                                                 0xff000000,
                                                 0xffffffff,
                                                 0xff6688bb,
                                                 0xff7b7b7b,
                                                 0xffafafaf,
                                                 0xffaa907c,
                                                 0xffffa997};
    // Deeper icons were drawn for a custom screen palette we can't know: a grey ramp.
    const int pens = 1 << depth;
    for (int pen = int(palette.size()); pen < pens; ++pen) {
        const int grey = 255 * pen / (pens - 1);
        palette.append(qRgb(grey, grey, grey));
    }
    return palette;
}

struct Planar {
    int width = 0;
    int height = 0;
    int depth = 0;
    QByteArray pens; // one byte a pixel
};

// A struct Image and the bitplanes after it.
bool readPlanar(Reader &in, Planar *image)
{
    in.skip(4); // LeftEdge, TopEdge
    image->width = qint16(in.u16());
    image->height = qint16(in.u16());
    image->depth = qint16(in.u16());
    in.skip(ImageSize - 10); // ImageData, PlanePick, PlaneOnOff, NextImage
    if (!in.ok() || image->width <= 0 || image->height <= 0 || image->width > MaxSide || image->height > MaxSide
        || image->depth <= 0 || image->depth > 8) {
        return false;
    }
    const qsizetype rowBytes = (image->width + 15) / 16 * 2;
    const qsizetype planeBytes = rowBytes * image->height;
    const QByteArrayView planes = in.take(planeBytes * image->depth);
    if (!in.ok()) {
        return false;
    }
    image->pens = QByteArray(qsizetype(image->width) * image->height, '\0');
    for (int plane = 0; plane < image->depth; ++plane) {
        for (int y = 0; y < image->height; ++y) {
            const char *row = planes.data() + plane * planeBytes + y * rowBytes;
            for (int x = 0; x < image->width; ++x) {
                if (quint8(row[x / 8]) & (0x80 >> (x % 8))) {
                    image->pens[y * image->width + x] |= char(1 << plane);
                }
            }
        }
    }
    return true;
}

// Pen 0 is the Workbench background, so it is left clear.
QImage toImage(const Planar &image, const QList<QRgb> &palette)
{
    QImage out(image.width, image.height, QImage::Format_ARGB32);
    for (int y = 0; y < image.height; ++y) {
        auto *line = reinterpret_cast<QRgb *>(out.scanLine(y));
        for (int x = 0; x < image.width; ++x) {
            const quint8 pen = quint8(image.pens[y * image.width + x]);
            line[x] = pen == 0 ? qRgba(0, 0, 0, 0) : palette.value(pen, 0xff000000);
        }
    }
    return out;
}
}

bool AmigaIcon::looksLikeIcon(const QByteArray &head)
{
    return head.startsWith(PngSignature) || (head.size() >= 2 && qFromBigEndian<quint16>(head.constData()) == DiskObjectMagic);
}

QColor AmigaIcon::backdrop() const
{
    return QColor::fromRgb(classicPalette(m_oldStyle, 2).first());
}

bool AmigaIcon::read(const QByteArray &data, QString *error)
{
    *this = AmigaIcon();
    if (data.startsWith(PngSignature)) {
        readPng(data);
        if (m_png.isEmpty()) {
            *error = u"The PNG icon is damaged."_s;
            return false;
        }
        return true;
    }
    return readDiskObject(data, error);
}

bool AmigaIcon::readDiskObject(const QByteArray &data, QString *error)
{
    Reader in(data);
    if (in.u16() != DiskObjectMagic || data.size() < DiskObjectSize) {
        *error = u"This is not an Amiga icon."_s;
        return false;
    }
    in.skip(2); // do_Version
    // The embedded struct Gadget.
    in.skip(12); // NextGadget, LeftEdge, TopEdge, Width, Height
    const quint16 flags = in.u16();
    in.skip(4); // Activation, GadgetType
    const quint32 gadgetRender = in.u32();
    const quint32 selectRender = in.u32();
    in.skip(14); // GadgetText, MutualExclude, SpecialInfo, GadgetID
    const quint32 userData = in.u32();
    const quint8 type = in.u8();
    in.skip(1);
    const quint32 defaultTool = in.u32();
    const quint32 toolTypes = in.u32();
    in.skip(8); // CurrentX, CurrentY
    const quint32 drawerData = in.u32();
    const quint32 toolWindow = in.u32();
    m_stackSize = qint32(in.u32());

    m_type = type >= 1 && type <= 8 ? Type(type) : Type::Unknown;
    const bool revisionZero = (userData & 0xff) == 0; // WB_DISKREVISION 1 is OS 2 and later

    if (drawerData) {
        in.skip(DrawerDataSize);
    }
    Planar normal;
    Planar selected;
    const bool hasNormal = gadgetRender && readPlanar(in, &normal);
    const bool hasSelected = hasNormal && selectRender && readPlanar(in, &selected);
    if (gadgetRender && !hasNormal) {
        *error = u"The icon's image is damaged."_s;
        return false;
    }

    if (defaultTool) {
        m_defaultTool = in.string();
    }
    if (toolTypes) {
        const quint32 count = in.u32() / 4;
        for (quint32 i = 1; i < count && in.ok(); ++i) {
            const QString toolType = in.string();
            if (in.ok()) {
                m_toolTypes.append(toolType);
            }
        }
    }
    if (toolWindow) {
        in.string();
    }
    if (drawerData && !m_oldStyle) {
        in.skip(DrawerData2Size);
    }

    readGlowIcon(data, in.ok() ? in.pos() : DiskObjectSize);

    // Workbench draws every icon in its own screen palette. Only a revision 0 icon
    // without GlowIcons was made for OS 1.x; some newer tools leave the revision at 0.
    m_oldStyle = revisionZero && m_glow.isEmpty();
    if (hasNormal) {
        const int depth = std::max(normal.depth, hasSelected ? selected.depth : 0);
        const QList<QRgb> palette = classicPalette(m_oldStyle, depth);
        m_classic.append(toImage(normal, palette));
        if (hasSelected) {
            m_classic.append(toImage(selected, palette));
        } else if ((flags & 3) == 0) { // GFLG_GADGHCOMP: Workbench inverts the pens
            Planar inverted = normal;
            const char mask = char((1 << normal.depth) - 1);
            for (char &pen : inverted.pens) {
                pen ^= mask;
            }
            m_classic.append(toImage(inverted, palette));
        }
    }
    if (m_classic.isEmpty() && m_glow.isEmpty()) {
        *error = u"The icon has no image."_s;
        return false;
    }
    return true;
}

void AmigaIcon::readGlowIcon(const QByteArray &data, qsizetype from)
{
    // The FORM ICON chunk normally starts where the classic data ends; look further on
    // in case a tool wrote something between them.
    qsizetype form = from;
    while ((form = data.indexOf("FORM", form)) >= 0 && data.mid(form + 8, 4) != "ICON") {
        ++form;
    }
    if (form < 0) {
        return;
    }
    Reader in(data, form + 4);
    const qsizetype end = std::min<qsizetype>(data.size(), form + 8 + in.u32());
    in.skip(4); // ICON

    int width = 0;
    int height = 0;
    QList<QRgb> firstPalette;
    while (in.ok() && in.pos() + 8 <= end) {
        const QByteArrayView id = in.take(4);
        const quint32 size = in.u32();
        const QByteArrayView chunk = in.take(size);
        in.skip(size & 1);
        if (!in.ok()) {
            break;
        }
        if (id == "FACE" && chunk.size() >= 2) {
            width = quint8(chunk[0]) + 1;
            height = quint8(chunk[1]) + 1;
        } else if (id == "IMAG" && chunk.size() >= 10 && width > 0 && m_glow.size() < 2) {
            const QByteArray copy = chunk.toByteArray();
            Reader imag(copy);
            const quint8 transparent = imag.u8();
            const int colours = imag.u8() + 1;
            const quint8 imagFlags = imag.u8();
            const bool rleImage = imag.u8() == 1;
            const bool rlePalette = imag.u8() == 1;
            const int depth = std::clamp<int>(imag.u8(), 1, 8);
            const qsizetype imageBytes = imag.u16() + 1;
            const qsizetype paletteBytes = imag.u16() + 1;
            const QByteArrayView pixelData = imag.take(std::min(imageBytes, copy.size() - imag.pos()));

            QList<QRgb> palette = firstPalette;
            if (imagFlags & 2) { // has a palette
                const QByteArrayView paletteData = imag.take(std::min(paletteBytes, copy.size() - imag.pos()));
                const QByteArray rgb = rlePalette ? unpackRle(paletteData, 8, colours * 3) : unpackPlain(paletteData, 8, colours * 3);
                palette.clear();
                for (int i = 0; i < colours; ++i) {
                    palette.append(qRgb(quint8(rgb[i * 3]), quint8(rgb[i * 3 + 1]), quint8(rgb[i * 3 + 2])));
                }
            }
            if (palette.isEmpty()) {
                continue;
            }
            if (m_glow.isEmpty()) {
                firstPalette = palette;
            }
            const qsizetype pixels = qsizetype(width) * height;
            const QByteArray pens = rleImage ? unpackRle(pixelData, depth, pixels) : unpackPlain(pixelData, depth, pixels);
            QImage image(width, height, QImage::Format_ARGB32);
            for (int y = 0; y < height; ++y) {
                auto *line = reinterpret_cast<QRgb *>(image.scanLine(y));
                for (int x = 0; x < width; ++x) {
                    const quint8 pen = quint8(pens[y * width + x]);
                    line[x] = (imagFlags & 1) && pen == transparent ? qRgba(0, 0, 0, 0) : palette.value(pen, 0xff000000);
                }
            }
            m_glow.append(image);
        }
    }
}

void AmigaIcon::readPng(const QByteArray &data)
{
    // OS 4 icons are a PNG, then optionally the selected image as a second PNG.
    const qsizetype second = data.indexOf(PngSignature, PngSignature.size());
    for (const QByteArray &part : {data.left(second < 0 ? data.size() : second), second < 0 ? QByteArray() : data.mid(second)}) {
        QImage image;
        if (!part.isEmpty() && image.loadFromData(part, "PNG")) {
            m_png.append(image.convertToFormat(QImage::Format_ARGB32));
        }
    }
}
