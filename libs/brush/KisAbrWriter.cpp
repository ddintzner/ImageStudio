/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "KisAbrWriter.h"

#include <QBuffer>
#include <QDataStream>
#include <QUuid>

namespace KisAbrWriter
{
namespace
{

void pad4(QByteArray &data)
{
    while (data.size() % 4) data.append('\0');
}

class Out
{
public:
    QByteArray data;

    void u8(quint8 v) { data.append(char(v)); }
    void u16(quint16 v) { u8(v >> 8); u8(v & 0xff); }
    void u32(quint32 v) { u16(v >> 16); u16(v & 0xffff); }
    void raw(const QByteArray &b) { data.append(b); }
    void d64(double v)
    {
        QByteArray b;
        QDataStream s(&b, QIODevice::WriteOnly);
        s.setByteOrder(QDataStream::BigEndian);
        s.setFloatingPointPrecision(QDataStream::DoublePrecision);
        s << v;
        raw(b);
    }
    /// a key or class id: four-character codes are written with length 0
    void key(const QByteArray &k)
    {
        if (k.size() == 4) {
            u32(0);
        } else {
            u32(k.size());
        }
        raw(k);
    }
    void unicode(const QString &text)
    {
        u32(text.size() + 1);
        for (const QChar c : text) u16(c.unicode());
        u16(0);
    }
};

/// a descriptor's items, written as they are added
class Descriptor
{
public:
    explicit Descriptor(const QByteArray &classId) : m_classId(classId) {}

    Descriptor &text(const QByteArray &k, const QString &v) { begin(k, "TEXT"); m_items.unicode(v); return *this; }
    Descriptor &boolean(const QByteArray &k, bool v) { begin(k, "bool"); m_items.u8(v ? 1 : 0); return *this; }
    Descriptor &integer(const QByteArray &k, qint32 v) { begin(k, "long"); m_items.u32(quint32(v)); return *this; }
    Descriptor &unitFloat(const QByteArray &k, const QByteArray &unit, double v)
    {
        begin(k, "UntF");
        m_items.raw(unit);
        m_items.d64(v);
        return *this;
    }
    Descriptor &object(const QByteArray &k, const Descriptor &o)
    {
        begin(k, "Objc");
        m_items.raw(o.bytes());
        return *this;
    }
    Descriptor &objectList(const QByteArray &k, const QVector<Descriptor> &list)
    {
        begin(k, "VlLs");
        m_items.u32(list.size());
        for (const Descriptor &o : list) {
            m_items.raw("Objc");
            m_items.raw(o.bytes());
        }
        return *this;
    }

    /// name (empty), class id, item count, items
    QByteArray bytes() const
    {
        Out out;
        out.unicode(QString());
        out.key(m_classId);
        out.u32(m_count);
        out.raw(m_items.data);
        return out.data;
    }

private:
    void begin(const QByteArray &k, const QByteArray &type)
    {
        m_items.key(k);
        m_items.raw(type);
        m_count++;
    }

    QByteArray m_classId;
    Out m_items;
    quint32 m_count {0};
};

/// pen pressure as a classic "brush variation" control
Descriptor pressureControl()
{
    Descriptor v("brVr");
    v.integer("bVTy", 2);      // 2 = pen pressure
    v.integer("fStp", 25);
    v.unitFloat("jitter", "#Prc", 0.0);
    v.unitFloat("Mnm ", "#Prc", 0.0);
    return v;
}

/// the tip as 8-bit ink coverage, one byte per pixel (255 = full ink)
QByteArray inkPlane(const QImage &tip)
{
    const QImage image = tip.convertToFormat(QImage::Format_ARGB32);
    bool hasAlpha = false;
    for (int y = 0; y < image.height() && !hasAlpha; y++) {
        const QRgb *line = reinterpret_cast<const QRgb*>(image.constScanLine(y));
        for (int x = 0; x < image.width(); x++) {
            if (qAlpha(line[x]) < 255) { hasAlpha = true; break; }
        }
    }
    QByteArray plane(image.width() * image.height(), '\0');
    for (int y = 0; y < image.height(); y++) {
        const QRgb *line = reinterpret_cast<const QRgb*>(image.constScanLine(y));
        for (int x = 0; x < image.width(); x++) {
            const QRgb c = line[x];
            // a transparent tip carries its ink in alpha, an opaque one in darkness
            const int ink = hasAlpha ? qAlpha(c) : 255 - qGray(c);
            plane[y * image.width() + x] = char(ink);
        }
    }
    return plane;
}

}

QByteArray write(const QVector<Brush> &brushes)
{
    Out file;
    file.u16(6);   // version 6, subversion 2: what the classic editor writes
    file.u16(2);

    // samp: the sampled tips
    QVector<QString> sampleIds(brushes.size());
    Out samples;
    for (int i = 0; i < brushes.size(); i++) {
        const Brush &b = brushes[i];
        if (b.tip.isNull()) continue;
        const QString id = QLatin1Char('$') + QUuid::createUuid().toString(QUuid::WithoutBraces);
        sampleIds[i] = id;

        Out entry;
        const QByteArray idBytes = id.toLatin1();
        entry.u8(idBytes.size());
        entry.raw(idBytes);
        entry.raw(QByteArray(264, '\0'));   // subversion 2 header bytes
        entry.u32(0);                        // top, left, bottom, right
        entry.u32(0);
        entry.u32(b.tip.height());
        entry.u32(b.tip.width());
        entry.u16(8);                        // depth
        entry.u8(0);                         // raw, no compression
        entry.raw(inkPlane(b.tip));
        pad4(entry.data);

        samples.u32(entry.data.size());
        samples.raw(entry.data);
    }
    if (!samples.data.isEmpty()) {
        file.raw("8BIMsamp");
        file.u32(samples.data.size());
        file.raw(samples.data);
        pad4(file.data);
    }

    // desc: the presets
    QVector<Descriptor> presets;
    for (int i = 0; i < brushes.size(); i++) {
        const Brush &b = brushes[i];
        const bool sampled = !sampleIds[i].isEmpty();

        Descriptor tip(sampled ? "sampledBrush" : "computedBrush");
        tip.unitFloat("Dmtr", "#Pxl", b.diameter);
        if (!sampled) tip.unitFloat("Hrdn", "#Prc", qBound(0.0, b.hardness, 1.0) * 100.0);
        tip.unitFloat("Angl", "#Ang", b.angle);
        tip.unitFloat("Rndn", "#Prc", qBound(0.0, b.roundness, 1.0) * 100.0);
        tip.unitFloat("Spcn", "#Prc", qMax(0.01, b.spacing) * 100.0);
        tip.boolean("Intr", true);
        tip.boolean("flipX", b.flipX);
        tip.boolean("flipY", b.flipY);
        if (sampled) tip.text("sampledData", sampleIds[i]);

        Descriptor preset("brushPreset");
        preset.text("Nm  ", b.name);
        preset.object("Brsh", tip);
        preset.boolean("useTipDynamics", b.pressureSize);
        if (b.pressureSize) preset.object("szVr", pressureControl());
        preset.boolean("usePaintDynamics", b.pressureOpacity);
        if (b.pressureOpacity) preset.object("opVr", pressureControl());
        preset.boolean("useScatter", false);
        preset.boolean("useTexture", false);
        preset.boolean("useDualBrush", false);
        preset.boolean("useColorDynamics", false);
        presets << preset;
    }

    Descriptor root("null");
    root.objectList("Brsh", presets);

    Out desc;
    desc.u32(16);   // descriptor version
    desc.raw(root.bytes());

    file.raw("8BIMdesc");
    file.u32(desc.data.size());
    file.raw(desc.data);
    pad4(file.data);

    return file.data;
}

}
