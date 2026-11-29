/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "KisAbrFile.h"

#include "KisAbrDescriptorReader.h"

#include <QtEndian>

namespace KisAbrFile
{

namespace
{

// Photoshop limits brush tips to 5000 px; leave some headroom.
const int MaxSampleSide = 10000;

quint32 be32(const char *p)
{
    return qFromBigEndian<quint32>(reinterpret_cast<const uchar*>(p));
}

quint16 be16(const char *p)
{
    return qFromBigEndian<quint16>(reinterpret_cast<const uchar*>(p));
}

qint64 alignTo4(qint64 v)
{
    return (v + 3) & ~qint64(3);
}

/**
 * Read one entry of the `samp` section. @p p points just past the
 * entry length, @p end is the end of the entry.
 */
bool readSample(const char *p, const char *end, int subversion, Sample *sample, QString *error)
{
    if (end - p < 1) { *error = "truncated sample id"; return false; }

    // Pascal string: one length byte, no padding
    const int idLength = static_cast<quint8>(*p);
    p += 1;
    if (end - p < idLength) { *error = "truncated sample id"; return false; }
    sample->id = QString::fromLatin1(p, idLength);
    p += idLength;

    // subversion 1: int16 bounds + unknown int16, subversion 2: unknown bytes
    const int skip = subversion == 1 ? 10 : 264;
    if (end - p < skip + 16 + 2 + 1) { *error = "truncated sample header"; return false; }
    p += skip;

    const qint32 top = static_cast<qint32>(be32(p));
    const qint32 left = static_cast<qint32>(be32(p + 4));
    const qint32 bottom = static_cast<qint32>(be32(p + 8));
    const qint32 right = static_cast<qint32>(be32(p + 12));
    p += 16;

    const int depth = be16(p);
    p += 2;
    const int compression = static_cast<quint8>(*p);
    p += 1;

    const qint64 width = qint64(right) - left;
    const qint64 height = qint64(bottom) - top;

    if (width <= 0 || height <= 0 || width > MaxSampleSide || height > MaxSampleSide) {
        *error = QString("invalid sample size %1x%2").arg(width).arg(height);
        return false;
    }
    if (depth != 8 && depth != 16) {
        *error = QString("unsupported sample depth %1").arg(depth);
        return false;
    }

    const int bytesPerPixel = depth / 8;
    const int rowBytes = int(width) * bytesPerPixel;
    QByteArray plane;

    if (compression == 0) {
        const qint64 size = qint64(rowBytes) * height;
        if (end - p < size) { *error = "truncated sample data"; return false; }
        plane = QByteArray(p, int(size));
    } else if (compression == 1) {
        plane = unpackBitsPlane(p, end - p, int(height), rowBytes);
        if (plane.isEmpty()) { *error = "broken RLE sample data"; return false; }
    } else {
        *error = QString("unsupported sample compression %1").arg(compression);
        return false;
    }

    QImage image(int(width), int(height), QImage::Format_RGB32);
    const uchar *src = reinterpret_cast<const uchar*>(plane.constData());

    if (depth == 8) {
        for (int y = 0; y < height; y++) {
            QRgb *dst = reinterpret_cast<QRgb*>(image.scanLine(y));
            for (int x = 0; x < width; x++) {
                const int value = 255 - src[y * rowBytes + x];
                dst[x] = qRgb(value, value, value);
            }
        }
    } else {
        // Photoshop keeps 16-bit values in 0..32768 internally; use the
        // full 0..65535 range only if the data actually goes above that.
        quint16 maxValue = 0;
        for (qint64 i = 0; i < width * height; i++) {
            maxValue = qMax(maxValue, quint16((src[2 * i] << 8) | src[2 * i + 1]));
        }
        const double scale = maxValue > 32768 ? 255.0 / 65535.0 : 255.0 / 32768.0;

        for (int y = 0; y < height; y++) {
            QRgb *dst = reinterpret_cast<QRgb*>(image.scanLine(y));
            for (int x = 0; x < width; x++) {
                const int offset = y * rowBytes + 2 * x;
                const quint16 v = quint16((src[offset] << 8) | src[offset + 1]);
                const int value = 255 - qBound(0, qRound(v * scale), 255);
                dst[x] = qRgb(value, value, value);
            }
        }
    }

    sample->image = image;
    sample->depth = depth;
    return true;
}

} // namespace

bool isSectionedVersion(int version)
{
    return version == 6 || version == 7 || version == 9 || version == 10;
}

QByteArray unpackBitsPlane(const char *data, qint64 size, int rows, int rowBytes, qint64 *consumed)
{
    if (rows <= 0 || rowBytes <= 0 || size < qint64(rows) * 2) {
        return QByteArray();
    }

    QVector<int> rowLengths(rows);
    const char *p = data;
    for (int i = 0; i < rows; i++) {
        rowLengths[i] = be16(p);
        p += 2;
    }

    const char *end = data + size;
    QByteArray result(qint64(rows) * rowBytes, '\0');
    char *out = result.data();

    for (int row = 0; row < rows; row++) {
        const char *rowStart = p;
        const char *rowEnd = p + rowLengths[row];
        if (rowEnd > end) return QByteArray();

        char *dst = out + qint64(row) * rowBytes;
        char *dstEnd = dst + rowBytes;

        while (p < rowEnd && dst < dstEnd) {
            int n = static_cast<qint8>(*p++);
            if (n == -128) {
                continue;
            } else if (n < 0) {
                if (p >= rowEnd) return QByteArray();
                const char c = *p++;
                const int count = qMin<int>(-n + 1, int(dstEnd - dst));
                memset(dst, c, count);
                dst += count;
            } else {
                const int count = n + 1;
                if (rowEnd - p < count) return QByteArray();
                const int copied = qMin<int>(count, int(dstEnd - dst));
                memcpy(dst, p, copied);
                dst += copied;
                p += count;
            }
        }
        p = rowStart + rowLengths[row];
    }

    if (consumed) {
        *consumed = p - data;
    }
    return result;
}

bool read(const QByteArray &data, Contents *contents)
{
    if (data.size() < 4) return false;

    const char *base = data.constData();
    const qint64 size = data.size();

    contents->version = qint16(be16(base));
    contents->subversion = qint16(be16(base + 2));

    if (!isSectionedVersion(contents->version)) {
        return false;
    }
    if (contents->subversion != 1 && contents->subversion != 2) {
        contents->warnings << QString("unsupported subversion %1").arg(contents->subversion);
        return false;
    }

    qint64 pos = 4;
    while (pos + 12 <= size) {
        if (memcmp(base + pos, "8BIM", 4) != 0) {
            contents->warnings << QString("section signature missing at %1").arg(pos);
            break;
        }
        const QByteArray tag(base + pos + 4, 4);
        const qint64 sectionSize = be32(base + pos + 8);
        const qint64 start = pos + 12;
        const qint64 end = qMin(start + sectionSize, size);

        if (tag == "samp") {
            qint64 p = start;
            while (p + 4 <= end) {
                const qint64 length = alignTo4(be32(base + p));
                p += 4;
                const qint64 sampleEnd = qMin(p + length, end);

                Sample sample;
                QString error;
                if (readSample(base + p, base + sampleEnd, contents->subversion, &sample, &error)) {
                    contents->samples.append(sample);
                } else {
                    contents->warnings << QString("brush tip %1 skipped: %2").arg(contents->samples.size() + 1).arg(error);
                    // keep the index stable, Krita names tips by position
                    contents->samples.append(sample);
                }
                p = sampleEnd;
            }
        } else if (tag == "desc") {
            contents->desc = data.mid(start, end - start);
        } else if (tag == "patt") {
            contents->patt = data.mid(start, end - start);
        } else if (tag == "phry") {
            contents->phry = data.mid(start, end - start);
        }

        pos = alignTo4(end);
    }

    return true;
}

QStringList presetGroups(const QByteArray &phry, int presetCount)
{
    QStringList result;
    for (int i = 0; i < presetCount; i++) result << QString();
    if (phry.isEmpty()) return result;

    bool ok = false;
    const QVariantMap root = KisAbrDescriptor::readVersionedDescriptor(phry, &ok);
    if (!ok) return result;

    QStringList stack;
    int index = 0;
    Q_FOREACH (const QVariant &item, KisAbrDescriptor::list(root, "hierarchy")) {
        const QVariantMap entry = item.toMap();
        const QString cls = entry.value("_class").toString();
        if (cls == "Grup") {
            stack << KisAbrDescriptor::string(entry, "Nm  ");
        } else if (cls == "groupEnd") {
            if (!stack.isEmpty()) stack.removeLast();
        } else if (cls == "preset") {
            if (index < presetCount) {
                result[index] = stack.join('/');
            }
            index++;
        }
    }
    return result;
}

} // namespace KisAbrFile
