/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "IsSaveForWebCore.h"

#include <QBuffer>
#include <QColorSpace>
#include <QHash>
#include <QImageReader>
#include <QImageWriter>
#include <QStringList>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace IsSfw
{

// ------------------------------------------------------------------ names

QStringList formatNames()
{
    return {QStringLiteral("GIF"), QStringLiteral("JPEG"), QStringLiteral("PNG-8"),
            QStringLiteral("PNG-24"), QStringLiteral("WBMP")};
}

QString extension(int format)
{
    switch (format) {
    case JPEG: return QStringLiteral("jpg");
    case PNG8:
    case PNG24: return QStringLiteral("png");
    case WBMP: return QStringLiteral("wbmp");
    default: return QStringLiteral("gif");
    }
}

QStringList reductionNames()
{
    return {QStringLiteral("Perceptual"), QStringLiteral("Selective"), QStringLiteral("Adaptive"),
            QStringLiteral("Restrictive"), QStringLiteral("Custom"), QStringLiteral("Black - White"),
            QStringLiteral("Grayscale"), QStringLiteral("Mac OS"), QStringLiteral("Windows")};
}

QStringList ditherNames()
{
    return {QStringLiteral("No Dither"), QStringLiteral("Diffusion"), QStringLiteral("Pattern"),
            QStringLiteral("Noise")};
}

QStringList transparencyDitherNames()
{
    return {QStringLiteral("No Transparency Dither"), QStringLiteral("Diffusion Transparency Dither"),
            QStringLiteral("Pattern Transparency Dither"), QStringLiteral("Noise Transparency Dither")};
}

QStringList jpegLevelNames()
{
    return {QStringLiteral("Low"), QStringLiteral("Medium"), QStringLiteral("High"),
            QStringLiteral("Very High"), QStringLiteral("Maximum")};
}

int jpegLevelQuality(int level)
{
    static const int q[JpegLevelCount] = {10, 30, 60, 80, 100};
    return q[qBound(0, level, int(JpegLevelCount) - 1)];
}

int jpegLevelFor(int quality)
{
    if (quality < 30) return Low;
    if (quality < 60) return Medium;
    if (quality < 80) return High;
    if (quality < 100) return VeryHigh;
    return Maximum;
}

QStringList previewNames()
{
    return {QStringLiteral("Monitor Color"),
            QStringLiteral("Legacy Macintosh (No Color Management)"),
            QStringLiteral("Internet Standard RGB (No Color Management)"),
            QStringLiteral("Use Document Profile")};
}

QStringList metadataNames()
{
    return {QStringLiteral("None"), QStringLiteral("Copyright"), QStringLiteral("Copyright and Contact Info"),
            QStringLiteral("All Except Camera Info"), QStringLiteral("All")};
}

QStringList resampleNames()
{
    return {QStringLiteral("Nearest Neighbor"), QStringLiteral("Bilinear"), QStringLiteral("Bicubic"),
            QStringLiteral("Bicubic Smoother"), QStringLiteral("Bicubic Sharper")};
}

QStringList loopingNames()
{
    return {QStringLiteral("Once"), QStringLiteral("Forever"), QStringLiteral("Other...")};
}

// --------------------------------------------------------------- settings

bool Settings::operator==(const Settings &o) const
{
    return format == o.format && reduction == o.reduction && colors == o.colors && dither == o.dither
        && ditherAmount == o.ditherAmount && transparency == o.transparency && matte == o.matte
        && transparencyDither == o.transparencyDither
        && transparencyDitherAmount == o.transparencyDitherAmount && interlaced == o.interlaced
        && webSnap == o.webSnap && lossy == o.lossy && customTable == o.customTable
        && lockedColors == o.lockedColors && transparentColors == o.transparentColors && jpegQuality == o.jpegQuality
        && progressive == o.progressive && optimized == o.optimized && embedProfile == o.embedProfile
        && qFuzzyCompare(blur + 1.0, o.blur + 1.0) && convertToSrgb == o.convertToSrgb
        && preview == o.preview && metadata == o.metadata;
}

static QString tableToString(const QVector<QRgb> &t)
{
    QStringList l;
    for (QRgb c : t) l << QString::number(c, 16);
    return l.join(QLatin1Char(','));
}

static QVector<QRgb> tableFromString(const QString &s)
{
    QVector<QRgb> t;
    const QStringList parts = s.split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (const QString &p : parts) {
        bool ok = false;
        const QRgb c = p.toUInt(&ok, 16);
        if (ok) t.append(c);
    }
    return t;
}

QString Settings::toString() const
{
    QStringList l;
    auto add = [&l](const char *k, const QString &v) { l << QString::fromLatin1(k) + QLatin1Char('=') + v; };
    add("format", QString::number(format));
    add("reduction", QString::number(reduction));
    add("colors", QString::number(colors));
    add("dither", QString::number(dither));
    add("ditherAmount", QString::number(ditherAmount));
    add("transparency", QString::number(int(transparency)));
    add("matte", matte.isValid() ? matte.name() : QStringLiteral("none"));
    add("transparencyDither", QString::number(transparencyDither));
    add("transparencyDitherAmount", QString::number(transparencyDitherAmount));
    add("interlaced", QString::number(int(interlaced)));
    add("webSnap", QString::number(webSnap));
    add("lossy", QString::number(lossy));
    add("customTable", tableToString(customTable));
    add("lockedColors", tableToString(lockedColors));
    add("transparentColors", tableToString(transparentColors));
    add("jpegQuality", QString::number(jpegQuality));
    add("progressive", QString::number(int(progressive)));
    add("optimized", QString::number(int(optimized)));
    add("embedProfile", QString::number(int(embedProfile)));
    add("blur", QString::number(blur));
    add("convertToSrgb", QString::number(int(convertToSrgb)));
    add("preview", QString::number(preview));
    add("metadata", QString::number(metadata));
    return l.join(QLatin1Char(';'));
}

Settings Settings::fromString(const QString &text)
{
    return fromString(text, Settings());
}

Settings Settings::fromString(const QString &text, const Settings &base)
{
    Settings s = base;
    const QStringList pairs = text.split(QLatin1Char(';'), Qt::SkipEmptyParts);
    for (const QString &pair : pairs) {
        const int eq = pair.indexOf(QLatin1Char('='));
        if (eq <= 0) continue;
        const QString k = pair.left(eq);
        const QString v = pair.mid(eq + 1);
        const int i = v.toInt();
        if (k == QLatin1String("format")) s.format = qBound(0, i, int(FormatCount) - 1);
        else if (k == QLatin1String("reduction")) s.reduction = qBound(0, i, int(ReductionCount) - 1);
        else if (k == QLatin1String("colors")) s.colors = qBound(2, i, 256);
        else if (k == QLatin1String("dither")) s.dither = qBound(0, i, int(DitherCount) - 1);
        else if (k == QLatin1String("ditherAmount")) s.ditherAmount = qBound(0, i, 100);
        else if (k == QLatin1String("transparency")) s.transparency = i != 0;
        else if (k == QLatin1String("matte")) s.matte = v == QLatin1String("none") ? QColor() : QColor(v);
        else if (k == QLatin1String("transparencyDither")) s.transparencyDither = qBound(0, i, int(DitherCount) - 1);
        else if (k == QLatin1String("transparencyDitherAmount")) s.transparencyDitherAmount = qBound(0, i, 100);
        else if (k == QLatin1String("interlaced")) s.interlaced = i != 0;
        else if (k == QLatin1String("webSnap")) s.webSnap = qBound(0, i, 100);
        else if (k == QLatin1String("lossy")) s.lossy = qBound(0, i, 100);
        else if (k == QLatin1String("customTable")) s.customTable = tableFromString(v);
        else if (k == QLatin1String("lockedColors")) s.lockedColors = tableFromString(v);
        else if (k == QLatin1String("transparentColors")) s.transparentColors = tableFromString(v);
        else if (k == QLatin1String("jpegQuality")) s.jpegQuality = qBound(0, i, 100);
        else if (k == QLatin1String("progressive")) s.progressive = i != 0;
        else if (k == QLatin1String("optimized")) s.optimized = i != 0;
        else if (k == QLatin1String("embedProfile")) s.embedProfile = i != 0;
        else if (k == QLatin1String("blur")) s.blur = qBound(0.0, v.toDouble(), 2.0);
        else if (k == QLatin1String("convertToSrgb")) s.convertToSrgb = i != 0;
        else if (k == QLatin1String("preview")) s.preview = qBound(0, i, int(PreviewCount) - 1);
        else if (k == QLatin1String("metadata")) s.metadata = qBound(0, i, int(MetadataCount) - 1);
    }
    return s;
}

QStringList Settings::presetNames()
{
    return {QStringLiteral("GIF 128 Dithered"), QStringLiteral("GIF 128 No Dither"),
            QStringLiteral("GIF 32 Dithered"), QStringLiteral("GIF 32 No Dither"),
            QStringLiteral("GIF 64 Dithered"), QStringLiteral("GIF 64 No Dither"),
            QStringLiteral("GIF Restrictive"), QStringLiteral("JPEG High"), QStringLiteral("JPEG Low"),
            QStringLiteral("JPEG Medium"), QStringLiteral("PNG-24"), QStringLiteral("PNG-8 128 Dithered")};
}

Settings Settings::preset(int index)
{
    Settings s;
    auto gif = [&s](int colors, bool dithered) {
        s.format = GIF;
        s.reduction = Selective;
        s.colors = colors;
        s.dither = dithered ? Diffusion : NoDither;
        s.ditherAmount = 88;
    };
    switch (index) {
    case 0: gif(128, true); break;
    case 1: gif(128, false); break;
    case 2: gif(32, true); break;
    case 3: gif(32, false); break;
    case 4: gif(64, true); break;
    case 5: gif(64, false); break;
    case 6: gif(256, true); s.reduction = Restrictive; s.ditherAmount = 100; break;
    case 7: s.format = JPEG; s.jpegQuality = 60; break;
    case 8: s.format = JPEG; s.jpegQuality = 10; break;
    case 9: s.format = JPEG; s.jpegQuality = 30; break;
    case 10: s.format = PNG24; break;
    case 11: gif(128, true); s.format = PNG8; break;
    default: break;
    }
    return s;
}

// --------------------------------------------------------------- palettes

QVector<QRgb> webPalette()
{
    QVector<QRgb> p;
    p.reserve(216);
    for (int r = 0; r < 6; ++r)
        for (int g = 0; g < 6; ++g)
            for (int b = 0; b < 6; ++b) p.append(qRgb(r * 51, g * 51, b * 51));
    return p;
}

QRgb webShift(QRgb c)
{
    auto q = [](int v) { return int(std::lround(v / 51.0)) * 51; };
    return qRgba(q(qRed(c)), q(qGreen(c)), q(qBlue(c)), qAlpha(c));
}

bool isWebSafe(QRgb c)
{
    return qRed(c) % 51 == 0 && qGreen(c) % 51 == 0 && qBlue(c) % 51 == 0;
}

/// classic system palette layout: the web cube plus red, green, blue and grey ramps
static QVector<QRgb> macPalette()
{
    QVector<QRgb> p = webPalette();
    static const int ramp[10] = {238, 221, 187, 170, 136, 119, 85, 68, 34, 17};
    for (int i = 0; i < 10; ++i) p.append(qRgb(ramp[i], 0, 0));
    for (int i = 0; i < 10; ++i) p.append(qRgb(0, ramp[i], 0));
    for (int i = 0; i < 10; ++i) p.append(qRgb(0, 0, ramp[i]));
    for (int i = 0; i < 10; ++i) p.append(qRgb(ramp[i], ramp[i], ramp[i]));
    return p;
}

/// classic 20 static system colours, the web cube, then a grey ramp up to 256
static QVector<QRgb> windowsPalette()
{
    QVector<QRgb> p = {
        qRgb(0, 0, 0), qRgb(128, 0, 0), qRgb(0, 128, 0), qRgb(128, 128, 0), qRgb(0, 0, 128),
        qRgb(128, 0, 128), qRgb(0, 128, 128), qRgb(192, 192, 192), qRgb(192, 220, 192), qRgb(166, 202, 240),
        qRgb(255, 251, 240), qRgb(160, 160, 164), qRgb(128, 128, 128), qRgb(255, 0, 0), qRgb(0, 255, 0),
        qRgb(255, 255, 0), qRgb(0, 0, 255), qRgb(255, 0, 255), qRgb(0, 255, 255), qRgb(255, 255, 255)};
    for (QRgb c : webPalette()) {
        if (!p.contains(c)) p.append(c);
    }
    for (int v = 8; p.size() < 256 && v < 256; v += 12) {
        const QRgb g = qRgb(v, v, v);
        if (!p.contains(g)) p.append(g);
    }
    return p;
}

namespace {
inline int clamp255(int v) { return v < 0 ? 0 : (v > 255 ? 255 : v); }
inline quint32 key15(int r, int g, int b) { return (quint32(r >> 3) << 10) | (quint32(g >> 3) << 5) | quint32(b >> 3); }

/// weighted squared distance used for every nearest-colour search
inline qint64 dist(int r, int g, int b, QRgb p)
{
    const int dr = qRed(p) - r, dg = qGreen(p) - g, db = qBlue(p) - b;
    return qint64(dr * dr) * 3 + qint64(dg * dg) * 4 + qint64(db * db) * 2;
}

struct Bin {
    quint32 count {0};
    double sum[3] {0, 0, 0};
};

struct Entry {
    int c[3];
    quint32 count;
};

struct Box {
    int begin, end;
    quint64 weight;
    int channel;
    double range;
};

/// histogram of the opaque pixels (sampled on very large images)
std::vector<Bin> histogram(const QVector<QImage> &images, bool *hasTransparent)
{
    std::vector<Bin> bins(1u << 15);
    *hasTransparent = false;
    qint64 total = 0;
    for (const QImage &img : images) total += qint64(img.width()) * img.height();
    const int step = total > 8000000 ? int(std::ceil(std::sqrt(double(total) / 8000000.0))) : 1;
    for (const QImage &img : images) {
        for (int y = 0; y < img.height(); y += step) {
            const QRgb *line = reinterpret_cast<const QRgb *>(img.constScanLine(y));
            for (int x = 0; x < img.width(); x += step) {
                const QRgb p = line[x];
                if (qAlpha(p) == 0) { *hasTransparent = true; continue; }
                Bin &b = bins[key15(qRed(p), qGreen(p), qBlue(p))];
                b.count++;
                b.sum[0] += qRed(p);
                b.sum[1] += qGreen(p);
                b.sum[2] += qBlue(p);
            }
        }
        if (step > 1 && !*hasTransparent) {
            // sampling can miss thin transparent areas: look at every pixel for alpha only
            for (int y = 0; y < img.height() && !*hasTransparent; ++y) {
                const QRgb *line = reinterpret_cast<const QRgb *>(img.constScanLine(y));
                for (int x = 0; x < img.width(); ++x) {
                    if (qAlpha(line[x]) == 0) { *hasTransparent = true; break; }
                }
            }
        }
    }
    return bins;
}

void measure(const std::vector<Entry> &e, Box &box, const double w[3])
{
    int lo[3] = {255, 255, 255}, hi[3] = {0, 0, 0};
    quint64 weight = 0;
    for (int i = box.begin; i < box.end; ++i) {
        for (int ch = 0; ch < 3; ++ch) {
            lo[ch] = std::min(lo[ch], e[i].c[ch]);
            hi[ch] = std::max(hi[ch], e[i].c[ch]);
        }
        weight += e[i].count;
    }
    box.weight = weight;
    box.range = -1;
    for (int ch = 0; ch < 3; ++ch) {
        const double r = (hi[ch] - lo[ch]) * w[ch];
        if (r > box.range) { box.range = r; box.channel = ch; }
    }
}

/// median cut over the histogram; @p mode picks the channel weights and the split rule
QVector<QRgb> medianCut(const std::vector<Bin> &bins, int slotCount, int mode)
{
    std::vector<Entry> e;
    for (const Bin &b : bins) {
        if (!b.count) continue;
        e.push_back({{int(std::lround(b.sum[0] / b.count)), int(std::lround(b.sum[1] / b.count)),
                      int(std::lround(b.sum[2] / b.count))}, b.count});
    }
    if (e.empty()) return {qRgb(255, 255, 255)};
    if (int(e.size()) <= slotCount) {
        QVector<QRgb> exact;
        for (const Entry &x : e) exact.append(qRgb(x.c[0], x.c[1], x.c[2]));
        return exact;
    }
    // Perceptual / Selective weigh channels the way the eye does; Adaptive treats them alike
    static const double eye[3] = {1.2, 1.6, 0.8};
    static const double flat[3] = {1.0, 1.0, 1.0};
    const double *w = mode == Adaptive ? flat : eye;

    std::vector<Box> boxes;
    Box first{0, int(e.size()), 0, 0, 0};
    measure(e, first, w);
    boxes.push_back(first);
    while (int(boxes.size()) < slotCount) {
        int pick = -1;
        double best = 0;
        for (int i = 0; i < int(boxes.size()); ++i) {
            const Box &b = boxes[i];
            if (b.end - b.begin < 2 || b.range <= 0) continue;
            double score;
            if (mode == Perceptual) score = std::pow(double(b.weight), 0.7) * b.range;  // more spread
            else if (mode == Adaptive) score = double(b.weight) * b.range;           // most-used colours
            else score = std::sqrt(double(b.weight)) * b.range * b.range;             // broad areas
            if (score > best) { best = score; pick = i; }
        }
        if (pick < 0) break;
        Box box = boxes[pick];
        const int ch = box.channel;
        std::sort(e.begin() + box.begin, e.begin() + box.end,
                  [ch](const Entry &a, const Entry &b) { return a.c[ch] < b.c[ch]; });
        const quint64 half = box.weight / 2;
        quint64 acc = 0;
        int split = box.begin + 1;
        for (int i = box.begin; i < box.end - 1; ++i) {
            acc += e[i].count;
            if (acc >= half) { split = i + 1; break; }
        }
        Box a{box.begin, split, 0, 0, 0}, b{split, box.end, 0, 0, 0};
        measure(e, a, w);
        measure(e, b, w);
        boxes[pick] = a;
        boxes.push_back(b);
    }
    QVector<QRgb> p;
    for (const Box &b : boxes) {
        double s[3] = {0, 0, 0}, wt = 0;
        for (int i = b.begin; i < b.end; ++i) {
            for (int ch = 0; ch < 3; ++ch) s[ch] += double(e[i].c[ch]) * e[i].count;
            wt += e[i].count;
        }
        if (wt > 0) p.append(qRgb(int(std::lround(s[0] / wt)), int(std::lround(s[1] / wt)), int(std::lround(s[2] / wt))));
    }
    return p;
}

/// the @p slotCount entries of a fixed palette that the image uses most
QVector<QRgb> usedFrom(const QVector<QRgb> &fixed, const std::vector<Bin> &bins, int slotCount)
{
    std::vector<quint64> use(fixed.size(), 0);
    for (quint32 k = 0; k < bins.size(); ++k) {
        if (!bins[k].count) continue;
        const int r = int(bins[k].sum[0] / bins[k].count), g = int(bins[k].sum[1] / bins[k].count),
                  b = int(bins[k].sum[2] / bins[k].count);
        int best = 0;
        qint64 bd = -1;
        for (int i = 0; i < fixed.size(); ++i) {
            const qint64 d = dist(r, g, b, fixed[i]);
            if (bd < 0 || d < bd) { bd = d; best = i; }
        }
        use[best] += bins[k].count;
    }
    std::vector<int> order;
    for (int i = 0; i < fixed.size(); ++i) {
        if (use[i]) order.push_back(i);
    }
    std::stable_sort(order.begin(), order.end(), [&use](int a, int b) { return use[a] > use[b]; });
    if (int(order.size()) > slotCount) order.resize(slotCount);
    std::sort(order.begin(), order.end());
    QVector<QRgb> p;
    for (int i : order) p.append(fixed[i]);
    if (p.isEmpty()) p.append(fixed.first());
    return p;
}
}

QVector<QRgb> buildPalette(const QVector<QImage> &images, const Settings &s)
{
    bool hasTransparent = false;
    const std::vector<Bin> bins = histogram(images, &hasTransparent);
    const bool reserveTransparent = s.transparency && hasTransparent && s.format != WBMP;
    const int slotCount = std::max(1, qBound(2, s.colors, 256) - (reserveTransparent ? 1 : 0));

    QVector<QRgb> p;
    switch (s.reduction) {
    case BlackWhite: p = {qRgb(0, 0, 0), qRgb(255, 255, 255)}; break;
    case Grayscale: {
        const int n = std::max(2, slotCount);
        for (int i = 0; i < n; ++i) {
            const int v = int(std::lround(i * 255.0 / (n - 1)));
            p.append(qRgb(v, v, v));
        }
        break;
    }
    case Restrictive: p = usedFrom(webPalette(), bins, slotCount); break;
    case MacOS: p = usedFrom(macPalette(), bins, slotCount); break;
    case Windows: p = usedFrom(windowsPalette(), bins, slotCount); break;
    case Custom:
        if (!s.customTable.isEmpty()) {
            for (QRgb c : s.customTable) {
                if (qAlpha(c) == 0) continue;   // the transparent entry is added again below
                p.append(qRgb(qRed(c), qGreen(c), qBlue(c)));
            }
            break;
        }
        p = medianCut(bins, slotCount, Selective);
        break;
    default: p = medianCut(bins, slotCount, s.reduction); break;
    }

    // Web Snap: entries close enough to a web colour move onto it
    // (Selective always keeps near-web colours exact, as the classic Selective table does)
    const double tolerance = std::max(s.webSnap / 100.0 * 25.5, s.reduction == Selective ? 3.0 : 0.0);
    if (tolerance > 0 && s.reduction != Custom) {
        for (QRgb &c : p) {
            const QRgb w = webShift(c);
            const int d = std::max({std::abs(qRed(w) - qRed(c)), std::abs(qGreen(w) - qGreen(c)),
                                    std::abs(qBlue(w) - qBlue(c))});
            if (d <= tolerance) c = w;
        }
    }

    // locked colours always stay: replace the closest unlocked entry, or add
    for (QRgb lc : s.lockedColors) {
        const QRgb l = qRgb(qRed(lc), qGreen(lc), qBlue(lc));
        if (p.contains(l)) continue;
        if (p.size() < slotCount) { p.append(l); continue; }
        int best = -1;
        qint64 bd = -1;
        for (int i = 0; i < p.size(); ++i) {
            bool isLocked = false;
            for (QRgb o : s.lockedColors) {
                if (qRgb(qRed(o), qGreen(o), qBlue(o)) == p[i]) { isLocked = true; break; }
            }
            if (isLocked) continue;
            const qint64 d = dist(qRed(l), qGreen(l), qBlue(l), p[i]);
            if (bd < 0 || d < bd) { bd = d; best = i; }
        }
        if (best >= 0) p[best] = l;
    }

    // drop duplicates that snapping made
    QVector<QRgb> unique;
    for (QRgb c : p) {
        if (!unique.contains(c)) unique.append(c);
    }
    if (unique.size() > slotCount) unique.resize(slotCount);
    if (reserveTransparent) unique.append(qRgba(0, 0, 0, 0));
    return unique;
}

// ---------------------------------------------------------- alpha / matte

namespace {
const int bayer8[8][8] = {
    {0, 32, 8, 40, 2, 34, 10, 42}, {48, 16, 56, 24, 50, 18, 58, 26},
    {12, 44, 4, 36, 14, 46, 6, 38}, {60, 28, 52, 20, 62, 30, 54, 22},
    {3, 35, 11, 43, 1, 33, 9, 41}, {51, 19, 59, 27, 49, 17, 57, 25},
    {15, 47, 7, 39, 13, 45, 5, 37}, {63, 31, 55, 23, 61, 29, 53, 21}};

/// -0.5..0.5, the same for the same pixel every time (so previews don't shimmer)
inline double noiseAt(int x, int y, int salt)
{
    quint32 h = quint32(x) * 73856093u ^ quint32(y) * 19349663u ^ quint32(salt) * 83492791u;
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    return (h & 0xffff) / 65535.0 - 0.5;
}

inline double patternAt(int x, int y) { return (bayer8[y & 7][x & 7] + 0.5) / 64.0 - 0.5; }

QRgb overMatte(QRgb p, const QColor &matte)
{
    const int a = qAlpha(p);
    if (a == 255) return p;
    const int mr = matte.red(), mg = matte.green(), mb = matte.blue();
    return qRgb((qRed(p) * a + mr * (255 - a)) / 255, (qGreen(p) * a + mg * (255 - a)) / 255,
                (qBlue(p) * a + mb * (255 - a)) / 255);
}

/// everything on the matte (JPEG, WBMP, Transparency off), fully opaque
QImage flatten(const QImage &src, const QColor &matte)
{
    const QColor m = matte.isValid() ? matte : QColor(Qt::white);
    QImage out(src.size(), QImage::Format_ARGB32);
    for (int y = 0; y < src.height(); ++y) {
        const QRgb *s = reinterpret_cast<const QRgb *>(src.constScanLine(y));
        QRgb *d = reinterpret_cast<QRgb *>(out.scanLine(y));
        for (int x = 0; x < src.width(); ++x) d[x] = overMatte(s[x], m);
    }
    return out;
}

/**
 * GIF / PNG-8 with Transparency: every pixel ends fully opaque or fully clear.
 * Partly clear pixels go either way by the transparency dither; the opaque
 * ones are blended onto the matte (kept as they are with matte None).
 */
QImage hardAlpha(const QImage &src, const Settings &s)
{
    QImage out(src.size(), QImage::Format_ARGB32);
    const int w = src.width();
    const double amount = s.transparencyDitherAmount / 100.0;
    std::vector<double> err((w + 2) * 2, 0.0);
    for (int y = 0; y < src.height(); ++y) {
        const QRgb *sl = reinterpret_cast<const QRgb *>(src.constScanLine(y));
        QRgb *d = reinterpret_cast<QRgb *>(out.scanLine(y));
        double *cur = err.data() + ((y & 1) ? (w + 2) : 0);
        double *next = err.data() + ((y & 1) ? 0 : (w + 2));
        std::fill(next, next + w + 2, 0.0);
        for (int x = 0; x < w; ++x) {
            const QRgb p = sl[x];
            const int a = qAlpha(p);
            bool opaque;
            if (a == 0) opaque = false;
            else if (a == 255) opaque = true;
            else {
                double v = a / 255.0;
                switch (s.transparencyDither) {
                case Diffusion: v += cur[x + 1] * amount; break;
                case Pattern: v += patternAt(x, y) * amount; break;
                case Noise: v += noiseAt(x, y, 7) * amount; break;
                default: break;
                }
                opaque = v >= 0.5;
                if (s.transparencyDither == Diffusion) {
                    const double e = (a / 255.0 + cur[x + 1] * amount) - (opaque ? 1.0 : 0.0);
                    cur[x + 2] += e * 7 / 16;
                    next[x] += e * 3 / 16;
                    next[x + 1] += e * 5 / 16;
                    next[x + 2] += e / 16;
                }
            }
            if (!opaque) d[x] = qRgba(0, 0, 0, 0);
            else if (s.matte.isValid()) d[x] = overMatte(p, s.matte);
            else d[x] = qRgb(qRed(p), qGreen(p), qBlue(p));
        }
    }
    return out;
}

/// the pixels the encoder sees, alpha decided
QImage prepare(const QImage &in, const Settings &s)
{
    const QImage src = in.convertToFormat(QImage::Format_ARGB32);
    if (s.format == JPEG || s.format == WBMP || !s.transparency) return flatten(src, s.matte);
    if (s.format == PNG24) return src;
    return hardAlpha(src, s);
}

/// palette lookup with dithering; Indexed8 out
QImage mapToPalette(const QImage &img, const QVector<QRgb> &palette, const Settings &s)
{
    const int w = img.width(), h = img.height();
    int transparentIndex = -1;
    QVector<int> solid;
    for (int i = 0; i < palette.size(); ++i) {
        if (qAlpha(palette[i]) == 0) transparentIndex = i;
        else solid.append(i);
    }
    if (solid.isEmpty()) solid.append(0);

    // nearest entry, cached per 6-bit colour
    std::vector<qint16> cache(1u << 18, -1);
    auto nearest = [&](int r, int g, int b) -> int {
        const quint32 k = (quint32(r >> 2) << 12) | (quint32(g >> 2) << 6) | quint32(b >> 2);
        qint16 &c = cache[k];
        if (c >= 0) return c;
        int best = solid.first();
        qint64 bd = -1;
        for (int i : solid) {
            const qint64 d = dist(r, g, b, palette[i]);
            if (bd < 0 || d < bd) { bd = d; best = i; }
        }
        c = qint16(best);
        return best;
    };

    const bool fixed = s.dither != NoDither && s.ditherAmount > 0;
    const double amount = s.ditherAmount / 100.0;
    // pattern / noise strength follows how far apart the table's colours are
    const double spread = 255.0 / std::max(2.0, std::cbrt(double(solid.size()))) ;
    const int lossyTolerance = s.format == GIF ? int(std::lround(s.lossy * 0.4)) : 0;

    QImage out(w, h, QImage::Format_Indexed8);
    out.setColorTable(palette);
    std::vector<int> err((w + 2) * 3 * 2, 0);
    for (int y = 0; y < h; ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(img.constScanLine(y));
        uchar *dst = out.scanLine(y);
        const uchar *above = y > 0 ? out.constScanLine(y - 1) : nullptr;
        int *cur = err.data() + ((y & 1) ? (w + 2) * 3 : 0);
        int *next = err.data() + ((y & 1) ? 0 : (w + 2) * 3);
        std::fill(next, next + (w + 2) * 3, 0);
        for (int x = 0; x < w; ++x) {
            const QRgb p = line[x];
            if (qAlpha(p) == 0 && transparentIndex >= 0) { dst[x] = uchar(transparentIndex); continue; }
            int c[3] = {qRed(p), qGreen(p), qBlue(p)};
            if (fixed) {
                if (s.dither == Diffusion) {
                    for (int ch = 0; ch < 3; ++ch) c[ch] = clamp255(c[ch] + int(cur[(x + 1) * 3 + ch] * amount) / 16);
                } else {
                    const double t = (s.dither == Pattern ? patternAt(x, y) : noiseAt(x, y, 1)) * spread * amount;
                    for (int ch = 0; ch < 3; ++ch) c[ch] = clamp255(int(c[ch] + t));
                }
            }
            int idx = nearest(c[0], c[1], c[2]);
            if (lossyTolerance > 0) {
                // Lossy: reuse the left or upper neighbour's entry when close enough (longer LZW runs)
                auto close = [&](int j) {
                    const QRgb q = palette[j];
                    return qAlpha(q) != 0 && std::abs(qRed(q) - c[0]) <= lossyTolerance
                        && std::abs(qGreen(q) - c[1]) <= lossyTolerance && std::abs(qBlue(q) - c[2]) <= lossyTolerance;
                };
                if (x > 0 && dst[x - 1] != idx && close(dst[x - 1])) idx = dst[x - 1];
                else if (above && above[x] != idx && close(above[x])) idx = above[x];
            }
            dst[x] = uchar(idx);
            if (fixed && s.dither == Diffusion) {
                const QRgb q = palette[idx];
                const int e[3] = {c[0] - qRed(q), c[1] - qGreen(q), c[2] - qBlue(q)};
                for (int ch = 0; ch < 3; ++ch) {
                    cur[(x + 2) * 3 + ch] += e[ch] * 7;
                    next[x * 3 + ch] += e[ch] * 3;
                    next[(x + 1) * 3 + ch] += e[ch] * 5;
                    next[(x + 2) * 3 + ch] += e[ch];
                }
            }
        }
    }
    return out;
}

QImage indexedToArgb(const QImage &indexed, const QVector<QRgb> &table)
{
    QImage out(indexed.size(), QImage::Format_ARGB32);
    for (int y = 0; y < indexed.height(); ++y) {
        const uchar *s = indexed.constScanLine(y);
        QRgb *d = reinterpret_cast<QRgb *>(out.scanLine(y));
        for (int x = 0; x < indexed.width(); ++x) d[x] = s[x] < table.size() ? table[s[x]] : 0;
    }
    return out;
}

/// separable Gaussian-like blur (three box passes) for the JPEG Blur setting
QImage softBlur(const QImage &src, double radius)
{
    if (radius <= 0.01) return src;
    QImage img = src.convertToFormat(QImage::Format_RGB32);
    const int w = img.width(), h = img.height();
    const int r = std::max(1, int(std::lround(radius)));
    std::vector<int> tmp(std::max(w, h) * 3);
    for (int pass = 0; pass < 3; ++pass) {
        for (int y = 0; y < h; ++y) {
            QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
            for (int x = 0; x < w; ++x) {
                int s[3] = {0, 0, 0}, n = 0;
                for (int k = -r; k <= r; ++k) {
                    const QRgb p = line[qBound(0, x + k, w - 1)];
                    s[0] += qRed(p); s[1] += qGreen(p); s[2] += qBlue(p); ++n;
                }
                tmp[x * 3] = s[0] / n; tmp[x * 3 + 1] = s[1] / n; tmp[x * 3 + 2] = s[2] / n;
            }
            for (int x = 0; x < w; ++x) line[x] = qRgb(tmp[x * 3], tmp[x * 3 + 1], tmp[x * 3 + 2]);
        }
        for (int x = 0; x < w; ++x) {
            for (int y = 0; y < h; ++y) {
                int s[3] = {0, 0, 0}, n = 0;
                for (int k = -r; k <= r; ++k) {
                    const QRgb p = reinterpret_cast<const QRgb *>(img.constScanLine(qBound(0, y + k, h - 1)))[x];
                    s[0] += qRed(p); s[1] += qGreen(p); s[2] += qBlue(p); ++n;
                }
                tmp[y * 3] = s[0] / n; tmp[y * 3 + 1] = s[1] / n; tmp[y * 3 + 2] = s[2] / n;
            }
            for (int y = 0; y < h; ++y) reinterpret_cast<QRgb *>(img.scanLine(y))[x] = qRgb(tmp[y * 3], tmp[y * 3 + 1], tmp[y * 3 + 2]);
        }
        if (radius < 1.0) break;   // under 1 px: one light pass
    }
    return img.convertToFormat(QImage::Format_ARGB32);
}

QMap<QString, QString> pickMetadata(const QMap<QString, QString> &text, int level)
{
    if (level == MetaNone) return {};
    QMap<QString, QString> out;
    for (auto it = text.constBegin(); it != text.constEnd(); ++it) {
        const QString k = it.key();
        const bool copyright = k == QLatin1String("Copyright");
        const bool contact = k == QLatin1String("Author") || k.startsWith(QLatin1String("Contact"))
            || k == QLatin1String("URL") || k == QLatin1String("Email");
        const bool camera = k.startsWith(QLatin1String("Camera")) || k.startsWith(QLatin1String("Exif"));
        bool take = false;
        switch (level) {
        case MetaCopyright: take = copyright; break;
        case MetaCopyrightContact: take = copyright || contact; break;
        case MetaAllExceptCamera: take = !camera; break;
        default: take = true; break;
        }
        if (take && !it.value().isEmpty()) out.insert(k, it.value());
    }
    return out;
}
}

// ---------------------------------------------------------------- optimize

Result optimize(const QVector<Frame> &frames, const Settings &s, const QMap<QString, QString> &text, int loops)
{
    Result r;
    if (frames.isEmpty() || frames.first().image.isNull()) {
        r.error = QStringLiteral("Nothing to export.");
        return r;
    }
    const QMap<QString, QString> meta = pickMetadata(text, s.metadata);

    if (s.format == GIF || s.format == PNG8) {
        QVector<QImage> prepared;
        const int count = s.format == GIF ? frames.size() : 1;   // PNG-8 is a still
        for (int i = 0; i < count; ++i) prepared.append(prepare(frames[i].image, s));
        QVector<QRgb> table = buildPalette(prepared, s);
        int transparentIndex = -1;
        for (int i = 0; i < table.size(); ++i) {
            if (qAlpha(table[i]) == 0) transparentIndex = i;
        }
        QVector<QImage> indexed;
        QVector<int> delays;
        for (int i = 0; i < prepared.size(); ++i) {
            indexed.append(mapToPalette(prepared[i], table, s));
            delays.append(frames[i].delayMs);
        }
        // colours the Color Table maps to transparent
        if (!s.transparentColors.isEmpty() && s.format != WBMP) {
            QVector<QRgb> t = table;
            QVector<int> remap(t.size());
            bool any = false;
            for (int i = 0; i < t.size(); ++i) {
                remap[i] = i;
                const QRgb solid = qRgb(qRed(t[i]), qGreen(t[i]), qBlue(t[i]));
                if (qAlpha(t[i]) != 0 && s.transparentColors.contains(solid)) any = true;
            }
            if (any) {
                if (transparentIndex < 0 && t.size() < 256) {
                    t.append(qRgba(0, 0, 0, 0));
                    transparentIndex = t.size() - 1;
                }
                if (transparentIndex >= 0) {
                    for (int i = 0; i < t.size(); ++i) {
                        const QRgb solid = qRgb(qRed(t[i]), qGreen(t[i]), qBlue(t[i]));
                        if (qAlpha(t[i]) != 0 && s.transparentColors.contains(solid)) remap[i] = transparentIndex;
                    }
                    for (QImage &ix : indexed) {
                        ix.setColorTable(t);
                        for (int y = 0; y < ix.height(); ++y) {
                            uchar *l = ix.scanLine(y);
                            for (int x = 0; x < ix.width(); ++x) l[x] = uchar(remap.value(l[x], l[x]));
                        }
                    }
                    // the table keeps the colour (shown as mapped); the file keeps its index unused
                    table = t;
                }
            }
        }
        r.colorTable = table;
        r.indexed = indexed.first();
        for (const QImage &ix : indexed) r.preview.append(indexedToArgb(ix, table));
        if (s.format == GIF) {
            r.data = writeGif(indexed, table, transparentIndex, delays, loops, s.interlaced);
        } else {
            r.data = writePng(indexed.first(), transparentIndex >= 0, s.interlaced, s.convertToSrgb, meta);
        }
        return r;
    }

    if (s.format == PNG24) {
        const QImage img = prepare(frames.first().image, s);
        bool alpha = false;
        if (s.transparency) {
            for (int y = 0; y < img.height() && !alpha; ++y) {
                const QRgb *l = reinterpret_cast<const QRgb *>(img.constScanLine(y));
                for (int x = 0; x < img.width(); ++x) {
                    if (qAlpha(l[x]) != 255) { alpha = true; break; }
                }
            }
        }
        r.data = writePng(img, alpha, s.interlaced, s.convertToSrgb, meta);
        r.preview.append(img);
        return r;
    }

    if (s.format == WBMP) {
        const QImage img = prepare(frames.first().image, s);
        r.data = writeWbmp(img, s.dither, s.ditherAmount);
        r.preview.append(readWbmp(r.data));
        r.colorTable = {qRgb(0, 0, 0), qRgb(255, 255, 255)};
        return r;
    }

    // JPEG
    QImage img = softBlur(prepare(frames.first().image, s), s.blur).convertToFormat(QImage::Format_RGB32);
    if (s.embedProfile && s.convertToSrgb) img.setColorSpace(QColorSpace(QColorSpace::SRgb));
    QBuffer buf(&r.data);
    buf.open(QIODevice::WriteOnly);
    QImageWriter writer(&buf, "jpeg");
    writer.setQuality(std::max(1, s.jpegQuality));
    writer.setOptimizedWrite(s.optimized);
    writer.setProgressiveScanWrite(s.progressive);
    for (auto it = meta.constBegin(); it != meta.constEnd(); ++it) writer.setText(it.key(), it.value());
    if (!writer.write(img)) {
        r.error = writer.errorString();
        return r;
    }
    buf.close();
    QImage back = QImage::fromData(r.data, "JPEG");
    r.preview.append(back.isNull() ? img : back.convertToFormat(QImage::Format_ARGB32));
    return r;
}

// --------------------------------------------------------------------- GIF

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
            push(quint8(m_acc & 0xff));
            m_acc >>= 8;
            m_count -= 8;
        }
    }
    void flush()
    {
        if (m_count > 0) push(quint8(m_acc & 0xff));
        m_acc = 0;
        m_count = 0;
        if (m_used) emit_();
    }

private:
    void push(quint8 b)
    {
        m_block[m_used++] = char(b);
        if (m_used == 255) emit_();
    }
    void emit_()
    {
        m_out->append(char(m_used));
        m_out->append(m_block, m_used);
        m_used = 0;
    }
    QByteArray *m_out;
    char m_block[255];
    int m_used {0};
    quint32 m_acc {0};
    int m_count {0};
};

void put16(QByteArray &b, int v)
{
    b.append(char(v & 0xff));
    b.append(char((v >> 8) & 0xff));
}

/// row order of an interlaced GIF
QVector<int> gifRows(int h, bool interlaced)
{
    QVector<int> rows;
    rows.reserve(h);
    if (!interlaced) {
        for (int y = 0; y < h; ++y) rows.append(y);
        return rows;
    }
    static const int start[4] = {0, 4, 2, 1}, step[4] = {8, 8, 4, 2};
    for (int p = 0; p < 4; ++p)
        for (int y = start[p]; y < h; y += step[p]) rows.append(y);
    return rows;
}

/// LZW image data (giflib's code-size rules), dictionary in a flat table
void lzw(QByteArray &out, const QImage &indexed, int minCodeSize, bool interlaced)
{
    out.append(char(minCodeSize));
    const int clearCode = 1 << minCodeSize;
    const int eofCode = clearCode + 1;
    int running = eofCode + 1;
    int runningBits = minCodeSize + 1;
    int maxCode1 = 1 << runningBits;
    // entry = (generation << 12) | code; valid only for the current generation
    std::vector<quint32> dict(4096u * 256u, 0);
    quint32 generation = 1;
    BitWriter bw(&out);
    auto output = [&](int code) {
        bw.write(code, runningBits);
        if (running >= maxCode1 && code <= 4095 && runningBits < 12) maxCode1 = 1 << ++runningBits;
    };
    output(clearCode);
    int prefix = -1;
    const QVector<int> rows = gifRows(indexed.height(), interlaced);
    const int w = indexed.width();
    for (int y : rows) {
        const uchar *line = indexed.constScanLine(y);
        for (int x = 0; x < w; ++x) {
            const int px = line[x];
            if (prefix < 0) { prefix = px; continue; }
            const quint32 slot = (quint32(prefix) << 8) | quint32(px);
            const quint32 v = dict[slot];
            if ((v >> 12) == generation) { prefix = int(v & 0xfff); continue; }
            output(prefix);
            if (running >= 4095) {
                output(clearCode);
                running = eofCode + 1;
                runningBits = minCodeSize + 1;
                maxCode1 = 1 << runningBits;
                ++generation;
            } else {
                dict[slot] = (generation << 12) | quint32(running++);
            }
            prefix = px;
        }
    }
    if (prefix >= 0) output(prefix);
    output(eofCode);
    bw.flush();
    out.append(char(0));
}
}

QByteArray writeGif(const QVector<QImage> &indexedFrames, const QVector<QRgb> &tableIn, int transparentIndex,
                    const QVector<int> &delaysMs, int loops, bool interlaced)
{
    QByteArray out;
    if (indexedFrames.isEmpty()) return out;
    QVector<QRgb> table = tableIn;
    if (table.isEmpty()) table.append(qRgb(0, 0, 0));
    int bits = 1;
    while ((1 << bits) < table.size()) ++bits;
    const int tableSize = 1 << bits;
    const int minCodeSize = std::max(2, bits);
    const int w = indexedFrames.first().width(), h = indexedFrames.first().height();

    out.append("GIF89a", 6);
    put16(out, w);
    put16(out, h);
    out.append(char(0x80 | 0x70 | (bits - 1)));
    out.append(char(transparentIndex >= 0 ? transparentIndex : 0));
    out.append(char(0));
    for (int i = 0; i < tableSize; ++i) {
        const QRgb c = i < table.size() ? table[i] : qRgb(0, 0, 0);
        out.append(char(qRed(c)));
        out.append(char(qGreen(c)));
        out.append(char(qBlue(c)));
    }
    const bool animated = indexedFrames.size() > 1;
    // Looping: 0 = forever; a play count n repeats n - 1 times; Once writes no loop block
    if (animated && loops != 1) {
        out.append(char(0x21));
        out.append(char(0xFF));
        out.append(char(11));
        out.append("NETSCAPE2.0", 11);
        out.append(char(3));
        out.append(char(1));
        put16(out, loops <= 0 ? 0 : std::min(65535, loops - 1));
        out.append(char(0));
    }
    for (int f = 0; f < indexedFrames.size(); ++f) {
        const QImage &img = indexedFrames[f];
        if (transparentIndex >= 0 || animated) {
            const int disposal = transparentIndex >= 0 ? 2 : 1;
            const int delay = int(std::lround(delaysMs.value(f, 0) / 10.0));
            out.append(char(0x21));
            out.append(char(0xF9));
            out.append(char(4));
            out.append(char((disposal << 2) | (transparentIndex >= 0 ? 1 : 0)));
            put16(out, delay);
            out.append(char(transparentIndex >= 0 ? transparentIndex : 0));
            out.append(char(0));
        }
        out.append(char(0x2C));
        put16(out, 0);
        put16(out, 0);
        put16(out, img.width());
        put16(out, img.height());
        out.append(char(interlaced ? 0x40 : 0));
        lzw(out, img, minCodeSize, interlaced);
    }
    out.append(char(0x3B));
    return out;
}

// --------------------------------------------------------------------- PNG

namespace {
quint32 crcTable[256];
bool crcReady = false;

quint32 crc32(const char *data, int len, quint32 c = 0xffffffffu)
{
    if (!crcReady) {
        for (quint32 n = 0; n < 256; ++n) {
            quint32 v = n;
            for (int k = 0; k < 8; ++k) v = (v & 1) ? 0xedb88320u ^ (v >> 1) : v >> 1;
            crcTable[n] = v;
        }
        crcReady = true;
    }
    for (int i = 0; i < len; ++i) c = crcTable[(c ^ quint8(data[i])) & 0xff] ^ (c >> 8);
    return c;
}

void put32be(QByteArray &b, quint32 v)
{
    b.append(char((v >> 24) & 0xff));
    b.append(char((v >> 16) & 0xff));
    b.append(char((v >> 8) & 0xff));
    b.append(char(v & 0xff));
}

void chunk(QByteArray &out, const char *type, const QByteArray &data)
{
    put32be(out, quint32(data.size()));
    QByteArray body(type, 4);
    body.append(data);
    out.append(body);
    put32be(out, crc32(body.constData(), body.size()) ^ 0xffffffffu);
}

int paeth(int a, int b, int c)
{
    const int p = a + b - c, pa = std::abs(p - a), pb = std::abs(p - b), pc = std::abs(p - c);
    if (pa <= pb && pa <= pc) return a;
    return pb <= pc ? b : c;
}
}

QByteArray writePng(const QImage &image, bool alpha, bool interlaced, bool srgbChunk, const QMap<QString, QString> &text)
{
    const bool indexed = image.format() == QImage::Format_Indexed8;
    const int w = image.width(), h = image.height();
    QVector<QRgb> table = indexed ? image.colorTable() : QVector<QRgb>();
    int depth = 8;
    if (indexed) {
        if (table.size() <= 2) depth = 1;
        else if (table.size() <= 4) depth = 2;
        else if (table.size() <= 16) depth = 4;
    }
    const int channels = indexed ? 1 : (alpha ? 4 : 3);
    const int bpp = std::max(1, channels * depth / 8);   // filter step in bytes

    QByteArray out("\x89PNG\r\n\x1a\n", 8);
    QByteArray ihdr;
    put32be(ihdr, quint32(w));
    put32be(ihdr, quint32(h));
    ihdr.append(char(depth));
    ihdr.append(char(indexed ? 3 : (alpha ? 6 : 2)));
    ihdr.append(char(0));
    ihdr.append(char(0));
    ihdr.append(char(interlaced ? 1 : 0));
    chunk(out, "IHDR", ihdr);
    if (srgbChunk) chunk(out, "sRGB", QByteArray(1, char(0)));
    for (auto it = text.constBegin(); it != text.constEnd(); ++it) {
        QByteArray t = it.key().left(79).toLatin1();
        t.append(char(0));
        t.append(it.value().toLatin1());
        chunk(out, "tEXt", t);
    }
    if (indexed) {
        QByteArray plte, trns;
        int lastAlpha = -1;
        for (int i = 0; i < table.size(); ++i) {
            plte.append(char(qRed(table[i])));
            plte.append(char(qGreen(table[i])));
            plte.append(char(qBlue(table[i])));
            if (qAlpha(table[i]) != 255) lastAlpha = i;
        }
        chunk(out, "PLTE", plte);
        if (alpha && lastAlpha >= 0) {
            for (int i = 0; i <= lastAlpha; ++i) trns.append(char(qAlpha(table[i])));
            chunk(out, "tRNS", trns);
        }
    }

    // raw scanlines, per Adam7 pass when interlaced
    struct Pass { int x0, y0, dx, dy; };
    const Pass adam7[7] = {{0, 0, 8, 8}, {4, 0, 8, 8}, {0, 4, 4, 8}, {2, 0, 4, 4}, {0, 2, 2, 4}, {1, 0, 2, 2}, {0, 1, 1, 2}};
    const Pass whole[1] = {{0, 0, 1, 1}};
    const Pass *passes = interlaced ? adam7 : whole;
    const int passCount = interlaced ? 7 : 1;
    QByteArray raw;
    raw.reserve(int(qint64(w) * h * channels + h * 2));
    const QImage argb = indexed ? image : image.convertToFormat(QImage::Format_ARGB32);
    for (int p = 0; p < passCount; ++p) {
        const Pass &ps = passes[p];
        const int pw = w > ps.x0 ? (w - ps.x0 + ps.dx - 1) / ps.dx : 0;
        const int ph = h > ps.y0 ? (h - ps.y0 + ps.dy - 1) / ps.dy : 0;
        if (pw == 0 || ph == 0) continue;
        const int rowBytes = (pw * channels * depth + 7) / 8;
        QByteArray prev(rowBytes, 0), row(rowBytes, 0);
        std::array<QByteArray, 1> cand;
        for (int py = 0; py < ph; ++py) {
            const int y = ps.y0 + py * ps.dy;
            row.fill(0);
            uchar *r = reinterpret_cast<uchar *>(row.data());
            if (indexed) {
                const uchar *src = argb.constScanLine(y);
                for (int px = 0; px < pw; ++px) {
                    const int v = src[ps.x0 + px * ps.dx];
                    const int bit = px * depth;
                    r[bit >> 3] |= uchar(v << (8 - depth - (bit & 7)));
                }
            } else {
                const QRgb *src = reinterpret_cast<const QRgb *>(argb.constScanLine(y));
                for (int px = 0; px < pw; ++px) {
                    const QRgb c = src[ps.x0 + px * ps.dx];
                    uchar *d = r + px * channels;
                    d[0] = uchar(qRed(c));
                    d[1] = uchar(qGreen(c));
                    d[2] = uchar(qBlue(c));
                    if (alpha) d[3] = uchar(qAlpha(c));
                }
            }
            const uchar *up = reinterpret_cast<const uchar *>(prev.constData());
            if (indexed) {
                // palette images compress best unfiltered
                raw.append(char(0));
                raw.append(row);
            } else {
                // adaptive: the filter with the smallest sum of absolute values
                qint64 sums[5] = {0, 0, 0, 0, 0};
                auto predict = [&](int f, int i) -> int {
                    const int a = i >= bpp ? r[i - bpp] : 0, b = up[i], cc = i >= bpp ? up[i - bpp] : 0;
                    switch (f) {
                    case 1: return a;
                    case 2: return b;
                    case 3: return (a + b) >> 1;
                    case 4: return paeth(a, b, cc);
                    default: return 0;
                    }
                };
                for (int i = 0; i < rowBytes; ++i) {
                    for (int f = 0; f < 5; ++f) sums[f] += std::abs(int(qint8(uchar((r[i] - predict(f, i)) & 0xff))));
                }
                const int bestF = int(std::min_element(sums, sums + 5) - sums);
                QByteArray &c = cand[0];
                c.resize(rowBytes);
                uchar *o = reinterpret_cast<uchar *>(c.data());
                for (int i = 0; i < rowBytes; ++i) o[i] = uchar((r[i] - predict(bestF, i)) & 0xff);
                raw.append(char(bestF));
                raw.append(c);
            }
            prev = row;
        }
    }
    // qCompress = 4-byte length + zlib stream; PNG wants the zlib stream
    const int level = (indexed && qint64(w) * h <= 4000000) ? 9 : 6;
    QByteArray z = qCompress(raw, level);
    z.remove(0, 4);
    chunk(out, "IDAT", z);
    chunk(out, "IEND", QByteArray());
    return out;
}

// -------------------------------------------------------------------- WBMP

QByteArray writeWbmp(const QImage &src, int dither, int amount)
{
    const QImage img = src.convertToFormat(QImage::Format_ARGB32);
    const int w = img.width(), h = img.height();
    auto multi = [](QByteArray &b, quint32 v) {
        char tmp[5];
        int n = 0;
        do { tmp[n++] = char(v & 0x7f); v >>= 7; } while (v);
        for (int i = n - 1; i >= 0; --i) b.append(char(tmp[i] | (i ? 0x80 : 0)));
    };
    QByteArray out;
    out.append(char(0));
    out.append(char(0));
    multi(out, quint32(w));
    multi(out, quint32(h));
    const double a = amount / 100.0;
    const int rowBytes = (w + 7) / 8;
    std::vector<double> err((w + 2) * 2, 0.0);
    for (int y = 0; y < h; ++y) {
        const QRgb *l = reinterpret_cast<const QRgb *>(img.constScanLine(y));
        QByteArray row(rowBytes, 0);
        double *cur = err.data() + ((y & 1) ? (w + 2) : 0);
        double *next = err.data() + ((y & 1) ? 0 : (w + 2));
        std::fill(next, next + w + 2, 0.0);
        for (int x = 0; x < w; ++x) {
            double v = qGray(l[x]) / 255.0;
            switch (dither) {
            case Diffusion: v += cur[x + 1] * a; break;
            case Pattern: v += patternAt(x, y) * a; break;
            case Noise: v += noiseAt(x, y, 3) * a; break;
            default: break;
            }
            const bool white = v >= 0.5;
            if (dither == Diffusion) {
                const double e = v - (white ? 1.0 : 0.0);
                cur[x + 2] += e * 7 / 16;
                next[x] += e * 3 / 16;
                next[x + 1] += e * 5 / 16;
                next[x + 2] += e / 16;
            }
            if (white) row[x >> 3] = char(row[x >> 3] | (0x80 >> (x & 7)));
        }
        out.append(row);
    }
    return out;
}

QImage readWbmp(const QByteArray &d)
{
    int pos = 2;
    auto multi = [&]() -> quint32 {
        quint32 v = 0;
        while (pos < d.size()) {
            const quint8 b = quint8(d[pos++]);
            v = (v << 7) | (b & 0x7f);
            if (!(b & 0x80)) break;
        }
        return v;
    };
    const int w = int(multi()), h = int(multi());
    if (w <= 0 || h <= 0) return QImage();
    QImage out(w, h, QImage::Format_ARGB32);
    const int rowBytes = (w + 7) / 8;
    for (int y = 0; y < h; ++y) {
        QRgb *o = reinterpret_cast<QRgb *>(out.scanLine(y));
        for (int x = 0; x < w; ++x) {
            const int i = pos + y * rowBytes + (x >> 3);
            const bool white = i < d.size() && (quint8(d[i]) & (0x80 >> (x & 7)));
            o[x] = white ? qRgb(255, 255, 255) : qRgb(0, 0, 0);
        }
    }
    return out;
}

// ------------------------------------------------------------------- misc

double downloadSeconds(qint64 bytes, double kbps)
{
    // the classic estimate allows about a quarter for protocol overhead
    if (kbps <= 0) return 0;
    return std::ceil(double(bytes) * 8.0 * 1.257 / (kbps * 1000.0));
}

QVector<double> connectionSpeeds()
{
    return {14.4, 28.8, 56.6, 128, 256, 384, 512, 768, 1024, 1536, 2048};
}

QString speedLabel(double kbps)
{
    if (kbps >= 1024) return QString::number(kbps / 1024.0, 'g', 3) + QStringLiteral(" Mbps");
    return QString::number(kbps, 'g', 4) + QStringLiteral(" Kbps");
}

QString shortSize(qint64 bytes)
{
    if (bytes >= 1024 * 1024) return QString::number(bytes / (1024.0 * 1024.0), 'f', 3) + QLatin1Char('M');
    if (bytes >= 1024) return QString::number(bytes / 1024.0, 'f', 1) + QLatin1Char('K');
    return QString::number(bytes) + QStringLiteral(" bytes");
}

QImage previewTransform(const QImage &image, int preview)
{
    if (preview != LegacyMac) return image;
    // a gamma 1.8 display shows the same values lighter than a 2.2 one
    uchar lut[256];
    for (int i = 0; i < 256; ++i) lut[i] = uchar(std::lround(255.0 * std::pow(i / 255.0, 1.8 / 2.2)));
    QImage out = image.convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < out.height(); ++y) {
        QRgb *l = reinterpret_cast<QRgb *>(out.scanLine(y));
        for (int x = 0; x < out.width(); ++x) l[x] = qRgba(lut[qRed(l[x])], lut[qGreen(l[x])], lut[qBlue(l[x])], qAlpha(l[x]));
    }
    return out;
}

}
