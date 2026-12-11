/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "IsExportCore.h"

#include <QBuffer>
#include <QColorSpace>
#include <QHash>
#include <QImageWriter>
#include <QLocale>
#include <QPainter>
#include <QRegularExpression>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include <klocalizedstring.h>

namespace IsExport
{

QString formatName(int format)
{
    switch (format) {
    case JPG: return QStringLiteral("JPG");
    case GIF: return QStringLiteral("GIF");
    case SVG: return QStringLiteral("SVG");
    default: return QStringLiteral("PNG");
    }
}

QString extension(int format)
{
    return formatName(format).toLower();
}

int formatFromName(const QString &name)
{
    const QString n = name.trimmed().toLower();
    if (n == QLatin1String("jpg") || n == QLatin1String("jpeg")) return JPG;
    if (n == QLatin1String("gif")) return GIF;
    if (n == QLatin1String("svg")) return SVG;
    return PNG;
}

QStringList resampleNames()
{
    return {
        i18n("Bicubic Automatic"),
        i18n("Preserve Details"),
        i18n("Bicubic Smoother"),
        i18n("Bicubic Sharper"),
        i18n("Bicubic"),
        i18n("Bilinear"),
        i18n("Nearest Neighbor"),
    };
}

bool Settings::operator==(const Settings &o) const
{
    return format == o.format && transparency == o.transparency && smallerFile == o.smallerFile
        && quality == o.quality && imageSize == o.imageSize && resample == o.resample
        && canvasSize == o.canvasSize && copyrightMetadata == o.copyrightMetadata
        && convertToSrgb == o.convertToSrgb && embedProfile == o.embedProfile;
}

QVector<double> scaleFactors()
{
    return {0.25, 0.33, 0.5, 0.75, 1.0, 1.5, 2.0, 3.0, 4.0, 5.0};
}

QString scaleLabel(double factor)
{
    return QLocale().toString(factor, 'g', 3) + QStringLiteral("x");
}

static bool keepsAlpha(const Settings &s)
{
    return s.transparency && (s.format == PNG || s.format == GIF || s.format == SVG);
}

QImage placeOnCanvas(const QImage &image, const Settings &s)
{
    const QSize canvas = s.canvasSize.isValid() && !s.canvasSize.isEmpty() ? s.canvasSize : image.size();
    QImage out(canvas, QImage::Format_ARGB32);
    out.setColorSpace(image.colorSpace());
    out.setDotsPerMeterX(image.dotsPerMeterX());
    out.setDotsPerMeterY(image.dotsPerMeterY());
    out.fill(keepsAlpha(s) ? Qt::transparent : Qt::white);
    QPainter p(&out);
    p.drawImage(QPoint((canvas.width() - image.width()) / 2, (canvas.height() - image.height()) / 2), image);
    p.end();
    return out;
}

static void addText(QImage &img, const Settings &s, const QMap<QString, QString> &text)
{
    if (!s.copyrightMetadata) return;
    for (auto it = text.constBegin(); it != text.constEnd(); ++it) {
        if (!it.value().isEmpty()) img.setText(it.key(), it.value());
    }
}

QByteArray encode(const QImage &source, const Settings &s, const QMap<QString, QString> &text, QString *error)
{
    QImage image = source.convertToFormat(QImage::Format_ARGB32);
    if (!s.embedProfile || s.format == GIF) {
        image.setColorSpace(QColorSpace());
    } else if (s.convertToSrgb || !image.colorSpace().isValid()) {
        image.setColorSpace(QColorSpace(QColorSpace::SRgb));
    }

    QByteArray bytes;
    if (s.format == GIF) {
        QImage flat = image;
        if (!s.transparency) {
            flat = QImage(image.size(), QImage::Format_ARGB32);
            flat.fill(Qt::white);
            QPainter p(&flat);
            p.drawImage(0, 0, image);
        }
        return writeGif(quantize(flat, 256, true), s.transparency);
    }

    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    QImageWriter writer(&buffer, s.format == JPG ? "jpg" : "png");
    if (s.format == JPG) {
        QImage flat(image.size(), QImage::Format_RGB32);
        flat.setColorSpace(image.colorSpace());
        flat.setDotsPerMeterX(image.dotsPerMeterX());
        flat.setDotsPerMeterY(image.dotsPerMeterY());
        flat.fill(Qt::white);
        QPainter p(&flat);
        p.drawImage(0, 0, image);
        p.end();
        addText(flat, s, text);
        writer.setQuality(qBound(1, s.quality, 100));
        writer.setOptimizedWrite(true);
        if (!writer.write(flat) && error) *error = writer.errorString();
    } else {
        QImage out = image;
        if (!s.transparency) {
            out = QImage(image.size(), QImage::Format_RGB32);
            out.setColorSpace(image.colorSpace());
            out.setDotsPerMeterX(image.dotsPerMeterX());
            out.setDotsPerMeterY(image.dotsPerMeterY());
            out.fill(Qt::white);
            QPainter p(&out);
            p.drawImage(0, 0, image);
        }
        if (s.smallerFile) {
            const QColorSpace cs = out.colorSpace();
            out = quantize(out, 256, true);
            out.setColorSpace(cs);
        }
        addText(out, s, text);
        writer.setQuality(0);   // Qt: PNG quality 0 = strongest zlib compression (lossless)
        if (!writer.write(out) && error) *error = writer.errorString();
    }
    return bytes;
}

// ------------------------------------------------------------- quantizing

namespace {
struct Entry {
    quint8 c[4];   // r g b a
    quint32 count;
};

struct Box {
    int begin;
    int end;       // exclusive
    quint64 weight;
    int widestChannel;
    int range;
};

void measure(const std::vector<Entry> &entries, Box &box)
{
    int lo[4] = {255, 255, 255, 255};
    int hi[4] = {0, 0, 0, 0};
    quint64 w = 0;
    for (int i = box.begin; i < box.end; ++i) {
        for (int ch = 0; ch < 4; ++ch) {
            lo[ch] = std::min<int>(lo[ch], entries[i].c[ch]);
            hi[ch] = std::max<int>(hi[ch], entries[i].c[ch]);
        }
        w += entries[i].count;
    }
    box.weight = w;
    box.range = -1;
    for (int ch = 0; ch < 4; ++ch) {
        if (hi[ch] - lo[ch] > box.range) {
            box.range = hi[ch] - lo[ch];
            box.widestChannel = ch;
        }
    }
}

inline int clamp255(int v) { return v < 0 ? 0 : (v > 255 ? 255 : v); }
}

QImage quantize(const QImage &source, int maxColors, bool dither)
{
    const QImage img = source.convertToFormat(QImage::Format_ARGB32);
    const int w = img.width();
    const int h = img.height();
    maxColors = qBound(2, maxColors, 256);

    // histogram on 5 bits per channel; fully transparent pixels count as one colour
    std::vector<quint32> hist(1u << 20, 0);
    auto keyOf = [](int r, int g, int b, int a) -> quint32 {
        if (a == 0) return 0;
        return (quint32(r >> 3) << 15) | (quint32(g >> 3) << 10) | (quint32(b >> 3) << 5) | quint32(a >> 3);
    };
    for (int y = 0; y < h; ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(img.constScanLine(y));
        for (int x = 0; x < w; ++x) {
            const QRgb p = line[x];
            hist[keyOf(qRed(p), qGreen(p), qBlue(p), qAlpha(p))]++;
        }
    }
    // few enough exact colours (flat art, logos): use them as they are, no dithering
    {
        QHash<QRgb, int> exact;
        bool fits = true;
        for (int y = 0; y < h && fits; ++y) {
            const QRgb *line = reinterpret_cast<const QRgb *>(img.constScanLine(y));
            for (int x = 0; x < w; ++x) {
                const QRgb p = qAlpha(line[x]) == 0 ? qRgba(0, 0, 0, 0) : line[x];
                if (!exact.contains(p)) {
                    if (exact.size() >= maxColors) { fits = false; break; }
                    exact.insert(p, exact.size());
                }
            }
        }
        if (fits) {
            QVector<QRgb> table(exact.size());
            for (auto it = exact.constBegin(); it != exact.constEnd(); ++it) table[it.value()] = it.key();
            QImage out(w, h, QImage::Format_Indexed8);
            out.setColorTable(table);
            out.setDotsPerMeterX(img.dotsPerMeterX());
            out.setDotsPerMeterY(img.dotsPerMeterY());
            for (int y = 0; y < h; ++y) {
                const QRgb *line = reinterpret_cast<const QRgb *>(img.constScanLine(y));
                uchar *dst = out.scanLine(y);
                for (int x = 0; x < w; ++x) {
                    dst[x] = uchar(exact.value(qAlpha(line[x]) == 0 ? qRgba(0, 0, 0, 0) : line[x]));
                }
            }
            return out;
        }
    }

    // bucket averages of the real colours (not bucket centres), so flat areas stay exact
    std::vector<qint32> slot(hist.size(), -1);
    std::vector<Entry> entries;
    std::vector<std::array<double, 4>> sums;
    for (quint32 k = 0; k < hist.size(); ++k) {
        if (!hist[k]) continue;
        slot[k] = qint32(entries.size());
        Entry e{{0, 0, 0, 0}, hist[k]};
        entries.push_back(e);
        sums.push_back({0, 0, 0, 0});
    }
    for (int y = 0; y < h; ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(img.constScanLine(y));
        for (int x = 0; x < w; ++x) {
            const QRgb p = line[x];
            if (qAlpha(p) == 0) continue;
            auto &sm = sums[slot[keyOf(qRed(p), qGreen(p), qBlue(p), qAlpha(p))]];
            sm[0] += qRed(p); sm[1] += qGreen(p); sm[2] += qBlue(p); sm[3] += qAlpha(p);
        }
    }
    for (size_t i = 0; i < entries.size(); ++i) {
        for (int ch = 0; ch < 4; ++ch) {
            entries[i].c[ch] = quint8(qBound(0.0, std::round(sums[i][ch] / entries[i].count), 255.0));
        }
    }
    if (entries.empty()) {
        Entry e{{0, 0, 0, 0}, 1};
        entries.push_back(e);
    }

    std::vector<Box> boxes;
    Box first{0, int(entries.size()), 0, 0, 0};
    measure(entries, first);
    boxes.push_back(first);
    while (int(boxes.size()) < maxColors) {
        // split the heaviest box that still has a spread
        int pick = -1;
        quint64 best = 0;
        for (int i = 0; i < int(boxes.size()); ++i) {
            if (boxes[i].end - boxes[i].begin < 2 || boxes[i].range <= 0) continue;
            const quint64 score = boxes[i].weight * quint64(boxes[i].range);
            if (score > best) { best = score; pick = i; }
        }
        if (pick < 0) break;
        Box box = boxes[pick];
        const int ch = box.widestChannel;
        std::sort(entries.begin() + box.begin, entries.begin() + box.end,
                  [ch](const Entry &a, const Entry &b) { return a.c[ch] < b.c[ch]; });
        quint64 half = box.weight / 2, acc = 0;
        int split = box.begin + 1;
        for (int i = box.begin; i < box.end - 1; ++i) {
            acc += entries[i].count;
            if (acc >= half) { split = i + 1; break; }
        }
        Box a{box.begin, split, 0, 0, 0};
        Box b{split, box.end, 0, 0, 0};
        measure(entries, a);
        measure(entries, b);
        boxes[pick] = a;
        boxes.push_back(b);
    }

    QVector<QRgb> palette;
    for (const Box &box : boxes) {
        double sum[4] = {0, 0, 0, 0};
        double weight = 0;
        for (int i = box.begin; i < box.end; ++i) {
            for (int ch = 0; ch < 4; ++ch) sum[ch] += double(entries[i].c[ch]) * entries[i].count;
            weight += entries[i].count;
        }
        if (weight <= 0) continue;
        const int a = int(std::lround(sum[3] / weight));
        palette.append(a < 8 ? qRgba(0, 0, 0, 0)
                             : qRgba(int(std::lround(sum[0] / weight)), int(std::lround(sum[1] / weight)),
                                     int(std::lround(sum[2] / weight)), a > 247 ? 255 : a));
    }

    // nearest palette entry, cached on the 5-bit key
    std::vector<qint16> cache(1u << 20, -1);
    auto nearest = [&](int r, int g, int b, int a) -> int {
        const quint32 k = keyOf(r, g, b, a);
        if (cache[k] >= 0) return cache[k];
        int best = 0;
        qint64 bestDist = -1;
        for (int i = 0; i < palette.size(); ++i) {
            const QRgb p = palette[i];
            const int dr = qRed(p) - r, dg = qGreen(p) - g, db = qBlue(p) - b, da = qAlpha(p) - a;
            const qint64 d = qint64(dr * dr) * 2 + qint64(dg * dg) * 4 + qint64(db * db) + qint64(da * da) * 4;
            if (bestDist < 0 || d < bestDist) { bestDist = d; best = i; }
        }
        cache[k] = qint16(best);
        return best;
    };

    QImage out(w, h, QImage::Format_Indexed8);
    out.setColorTable(palette);
    out.setDotsPerMeterX(img.dotsPerMeterX());
    out.setDotsPerMeterY(img.dotsPerMeterY());

    std::vector<int> err((w + 2) * 4 * 2, 0);   // two rows of r g b a error, *16
    for (int y = 0; y < h; ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(img.constScanLine(y));
        uchar *dst = out.scanLine(y);
        int *cur = err.data() + ((y & 1) ? (w + 2) * 4 : 0);
        int *next = err.data() + ((y & 1) ? 0 : (w + 2) * 4);
        std::fill(next, next + (w + 2) * 4, 0);
        for (int x = 0; x < w; ++x) {
            const QRgb p = line[x];
            int c[4] = {qRed(p), qGreen(p), qBlue(p), qAlpha(p)};
            if (dither && c[3] > 0) {
                for (int ch = 0; ch < 4; ++ch) c[ch] = clamp255(c[ch] + cur[(x + 1) * 4 + ch] / 16);
            }
            const int idx = nearest(c[0], c[1], c[2], c[3]);
            dst[x] = uchar(idx);
            if (dither && c[3] > 0) {
                const QRgb q = palette[idx];
                const int e[4] = {c[0] - qRed(q), c[1] - qGreen(q), c[2] - qBlue(q), c[3] - qAlpha(q)};
                for (int ch = 0; ch < 4; ++ch) {
                    cur[(x + 2) * 4 + ch] += e[ch] * 7;
                    next[(x) * 4 + ch] += e[ch] * 3;
                    next[(x + 1) * 4 + ch] += e[ch] * 5;
                    next[(x + 2) * 4 + ch] += e[ch];
                }
            }
        }
    }
    return out;
}

// -------------------------------------------------------------------- GIF

namespace {
class BitWriter
{
public:
    explicit BitWriter(QByteArray *out) : m_out(out) {}
    void write(int code, int bits)
    {
        m_acc |= quint32(code) << m_count;
        m_count += bits;
        while (m_count >= 8) {
            pushByte(quint8(m_acc & 0xff));
            m_acc >>= 8;
            m_count -= 8;
        }
    }
    void flush()
    {
        if (m_count > 0) pushByte(quint8(m_acc & 0xff));
        m_acc = 0;
        m_count = 0;
        if (!m_block.isEmpty()) emitBlock();
    }

private:
    void pushByte(quint8 b)
    {
        m_block.append(char(b));
        if (m_block.size() == 255) emitBlock();
    }
    void emitBlock()
    {
        m_out->append(char(m_block.size()));
        m_out->append(m_block);
        m_block.clear();
    }
    QByteArray *m_out;
    QByteArray m_block;
    quint32 m_acc {0};
    int m_count {0};
};

void put16(QByteArray &b, int v)
{
    b.append(char(v & 0xff));
    b.append(char((v >> 8) & 0xff));
}
}

QByteArray writeGif(const QImage &indexedIn, bool transparency)
{
    QImage indexed = indexedIn.format() == QImage::Format_Indexed8
        ? indexedIn : quantize(indexedIn, 256, true);
    QVector<QRgb> table = indexed.colorTable();
    if (table.isEmpty()) table.append(qRgb(0, 0, 0));

    // one transparent entry; every see-through colour maps onto it
    int transparentIndex = -1;
    QVector<int> remap(table.size());
    for (int i = 0; i < table.size(); ++i) {
        remap[i] = i;
        if (transparency && qAlpha(table[i]) < 128) {
            if (transparentIndex < 0) transparentIndex = i;
            remap[i] = transparentIndex;
        }
    }

    int bits = 1;
    while ((1 << bits) < table.size()) ++bits;
    const int tableSize = 1 << bits;
    const int minCodeSize = std::max(2, bits);

    QByteArray out;
    out.append("GIF89a", 6);
    put16(out, indexed.width());
    put16(out, indexed.height());
    out.append(char(0x80 | 0x70 | (bits - 1)));   // global table, 8-bit source, size
    out.append(char(0));                           // background index
    out.append(char(0));                           // aspect
    for (int i = 0; i < tableSize; ++i) {
        const QRgb c = i < table.size() ? table[i] : qRgb(0, 0, 0);
        out.append(char(qRed(c)));
        out.append(char(qGreen(c)));
        out.append(char(qBlue(c)));
    }
    if (transparentIndex >= 0) {
        out.append(char(0x21));
        out.append(char(0xF9));
        out.append(char(4));
        out.append(char(0x01));
        put16(out, 0);
        out.append(char(transparentIndex));
        out.append(char(0));
    }
    out.append(char(0x2C));
    put16(out, 0);
    put16(out, 0);
    put16(out, indexed.width());
    put16(out, indexed.height());
    out.append(char(0));
    out.append(char(minCodeSize));

    // LZW, following giflib's code-size rules
    const int clearCode = 1 << minCodeSize;
    const int eofCode = clearCode + 1;
    int running = eofCode + 1;
    int runningBits = minCodeSize + 1;
    int maxCode1 = 1 << runningBits;
    QHash<quint32, int> dict;
    BitWriter bw(&out);
    auto output = [&](int code) {
        bw.write(code, runningBits);
        if (running >= maxCode1 && code <= 4095 && runningBits < 12) {
            maxCode1 = 1 << ++runningBits;
        }
    };

    output(clearCode);
    int prefix = -1;
    for (int y = 0; y < indexed.height(); ++y) {
        const uchar *line = indexed.constScanLine(y);
        for (int x = 0; x < indexed.width(); ++x) {
            const int px = remap.value(line[x], 0);
            if (prefix < 0) { prefix = px; continue; }
            const quint32 key = (quint32(prefix) << 8) | quint32(px);
            auto it = dict.constFind(key);
            if (it != dict.constEnd()) {
                prefix = it.value();
                continue;
            }
            output(prefix);
            if (running >= 4095) {
                output(clearCode);
                running = eofCode + 1;
                runningBits = minCodeSize + 1;
                maxCode1 = 1 << runningBits;
                dict.clear();
            } else {
                dict.insert(key, running++);
            }
            prefix = px;
        }
    }
    if (prefix >= 0) output(prefix);
    output(eofCode);
    bw.flush();
    out.append(char(0));      // block terminator
    out.append(char(0x3B));   // trailer
    return out;
}

QByteArray rasterSvg(const QImage &image)
{
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    const QByteArray w = QByteArray::number(image.width());
    const QByteArray h = QByteArray::number(image.height());
    QByteArray svg;
    svg += "<svg xmlns=\"http://www.w3.org/2000/svg\" xmlns:xlink=\"http://www.w3.org/1999/xlink\" width=\""
        + w + "\" height=\"" + h + "\" viewBox=\"0 0 " + w + " " + h + "\">\n";
    svg += "  <image width=\"" + w + "\" height=\"" + h + "\" xlink:href=\"data:image/png;base64,"
        + png.toBase64() + "\"/>\n";
    svg += "</svg>\n";
    return svg;
}

QString safeFileName(const QString &name)
{
    QString s = name;
    s.replace(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|\\x00-\\x1f]")), QStringLiteral("-"));
    s = s.trimmed();
    while (s.endsWith(QLatin1Char('.'))) s.chop(1);
    if (s.isEmpty()) s = QStringLiteral("Untitled");
    return s;
}

QString formatFileSize(qint64 bytes)
{
    if (bytes < 1024) return i18n("%1 bytes", bytes);
    if (bytes < 1024 * 1024) return i18n("%1 KB", QLocale().toString(bytes / 1024.0, 'f', 1));
    return i18n("%1 MB", QLocale().toString(bytes / (1024.0 * 1024.0), 'f', 1));
}

}
