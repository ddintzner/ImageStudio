/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "KisAbrDescriptorReader.h"

#include <QtEndian>
#include <cstring>

namespace KisAbrDescriptor
{

namespace
{

// Photoshop never nests descriptors very deep; this only guards
// against stack exhaustion on crafted files.
const int MaxNestingDepth = 64;
// Hard limits for counts, so that a broken file cannot make us
// allocate huge containers before the bounds check catches it.
const quint32 MaxItemCount = 1000000;

class Reader
{
public:
    explicit Reader(const QByteArray &data)
        : m_data(data)
    {
    }

    bool ok() const { return m_ok; }
    int pos() const { return m_pos; }

    bool require(qint64 bytes)
    {
        if (!m_ok || bytes < 0 || m_pos + bytes > m_data.size()) {
            m_ok = false;
            return false;
        }
        return true;
    }

    quint32 u32()
    {
        if (!require(4)) return 0;
        const quint32 v = qFromBigEndian<quint32>(reinterpret_cast<const uchar*>(m_data.constData() + m_pos));
        m_pos += 4;
        return v;
    }

    qint32 i32() { return static_cast<qint32>(u32()); }

    qint64 i64()
    {
        if (!require(8)) return 0;
        const qint64 v = qFromBigEndian<qint64>(reinterpret_cast<const uchar*>(m_data.constData() + m_pos));
        m_pos += 8;
        return v;
    }

    double f64()
    {
        if (!require(8)) return 0.0;
        const quint64 bits = qFromBigEndian<quint64>(reinterpret_cast<const uchar*>(m_data.constData() + m_pos));
        m_pos += 8;
        double v;
        std::memcpy(&v, &bits, sizeof(v));
        return v;
    }

    quint8 u8()
    {
        if (!require(1)) return 0;
        return static_cast<quint8>(m_data[m_pos++]);
    }

    QByteArray raw(qint64 bytes)
    {
        if (!require(bytes)) return QByteArray();
        QByteArray v = m_data.mid(m_pos, bytes);
        m_pos += bytes;
        return v;
    }

    /// a "key" or "class id": length-prefixed, length 0 means 4 bytes
    QString key()
    {
        quint32 len = u32();
        if (len == 0) len = 4;
        if (len > 65536) { m_ok = false; return QString(); }
        return QString::fromLatin1(raw(len));
    }

    QString fourCC()
    {
        return QString::fromLatin1(raw(4));
    }

    /// UTF-16 string with a 32-bit character count (may be 0-terminated)
    QString unicode()
    {
        const quint32 chars = u32();
        if (chars > MaxItemCount || !require(qint64(chars) * 2)) {
            m_ok = false;
            return QString();
        }
        QString result;
        result.reserve(chars);
        for (quint32 i = 0; i < chars; i++) {
            const ushort c = qFromBigEndian<quint16>(reinterpret_cast<const uchar*>(m_data.constData() + m_pos));
            m_pos += 2;
            if (c == 0 && i == chars - 1) break;
            result.append(QChar(c));
        }
        return result;
    }

private:
    const QByteArray &m_data;
    int m_pos {0};
    bool m_ok {true};
};

QVariant readItem(Reader &r, const QString &type, int depth);

QVariantMap readDescriptor(Reader &r, int depth)
{
    QVariantMap result;
    if (depth > MaxNestingDepth) {
        r.require(-1);
        return result;
    }

    const QString name = r.unicode();
    const QString classId = r.key();
    result.insert("_class", classId);
    if (!name.isEmpty()) {
        result.insert("_name", name);
    }

    const quint32 count = r.u32();
    if (count > MaxItemCount) {
        r.require(-1);
        return result;
    }

    for (quint32 i = 0; i < count && r.ok(); i++) {
        const QString key = r.key();
        const QString type = r.fourCC();
        const QVariant value = readItem(r, type, depth + 1);
        if (!r.ok()) break;
        result.insert(key, value);
    }
    return result;
}

QVariantList readReference(Reader &r)
{
    QVariantList items;
    const quint32 count = r.u32();
    if (count > MaxItemCount) {
        r.require(-1);
        return items;
    }
    for (quint32 i = 0; i < count && r.ok(); i++) {
        const QString type = r.fourCC();
        if (type == "prop") {
            r.unicode(); r.key();
            items << r.key();
        } else if (type == "Clss") {
            r.unicode();
            items << r.key();
        } else if (type == "Enmr") {
            r.unicode(); r.key(); r.key();
            items << r.key();
        } else if (type == "rele") {
            r.unicode(); r.key();
            items << QString::number(r.i32());
        } else if (type == "Idnt" || type == "indx") {
            items << QString::number(r.i32());
        } else if (type == "name") {
            r.unicode(); r.key();
            items << r.unicode();
        } else {
            r.require(-1);
        }
    }
    return items;
}

QVariant readItem(Reader &r, const QString &type, int depth)
{
    if (type == "Objc" || type == "GlbO") {
        return readDescriptor(r, depth);
    } else if (type == "VlLs") {
        QVariantList items;
        const quint32 count = r.u32();
        if (count > MaxItemCount) {
            r.require(-1);
            return items;
        }
        for (quint32 i = 0; i < count && r.ok(); i++) {
            const QString itemType = r.fourCC();
            items << readItem(r, itemType, depth + 1);
        }
        return items;
    } else if (type == "doub") {
        return r.f64();
    } else if (type == "UntF") {
        QVariantMap v;
        v.insert("_unit", r.fourCC());
        v.insert("_value", r.f64());
        return v;
    } else if (type == "UnFl") {
        QVariantMap v;
        v.insert("_unit", r.fourCC());
        const quint32 count = r.u32();
        QVariantList values;
        if (count > MaxItemCount || !r.require(qint64(count) * 8)) {
            r.require(-1);
            return v;
        }
        for (quint32 i = 0; i < count; i++) {
            values << r.f64();
        }
        v.insert("_values", values);
        return v;
    } else if (type == "long") {
        return r.i32();
    } else if (type == "comp") {
        return qlonglong(r.i64());
    } else if (type == "bool") {
        return bool(r.u8());
    } else if (type == "TEXT") {
        return r.unicode();
    } else if (type == "enum") {
        r.key();          // enum type, e.g. "BlnM"
        return r.key();   // enum value, e.g. "Mltp"
    } else if (type == "type" || type == "GlbC") {
        r.unicode();
        return r.key();
    } else if (type == "tdta" || type == "alis") {
        const quint32 len = r.u32();
        return r.raw(len);
    } else if (type == "obj ") {
        return readReference(r);
    }

    // unknown type: we cannot know its length, so stop parsing
    r.require(-1);
    return QVariant();
}

} // namespace

QVariantMap readVersionedDescriptor(const QByteArray &data, bool *ok)
{
    Reader r(data);
    const quint32 version = r.u32();
    QVariantMap result;

    if (r.ok() && version == 16) {
        result = readDescriptor(r, 0);
    } else {
        r.require(-1);
    }

    if (ok) {
        *ok = r.ok();
    }
    return result;
}

double number(const QVariantMap &map, const QString &key, double defaultValue)
{
    const QVariant v = map.value(key);
    if (!v.isValid()) return defaultValue;

    if (v.userType() == QMetaType::QVariantMap) {
        const QVariantMap m = v.toMap();
        return m.contains("_value") ? m.value("_value").toDouble() : defaultValue;
    }

    bool ok = false;
    const double result = v.toDouble(&ok);
    return ok ? result : defaultValue;
}

double fraction(const QVariantMap &map, const QString &key, double defaultValue)
{
    if (!map.contains(key)) return defaultValue;
    return number(map, key, defaultValue * 100.0) / 100.0;
}

bool boolean(const QVariantMap &map, const QString &key, bool defaultValue)
{
    const QVariant v = map.value(key);
    return v.isValid() ? v.toBool() : defaultValue;
}

QString string(const QVariantMap &map, const QString &key, const QString &defaultValue)
{
    const QVariant v = map.value(key);
    return v.isValid() ? v.toString() : defaultValue;
}

QVariantMap object(const QVariantMap &map, const QString &key)
{
    return map.value(key).toMap();
}

QVariantList list(const QVariantMap &map, const QString &key)
{
    return map.value(key).toList();
}

} // namespace KisAbrDescriptor
