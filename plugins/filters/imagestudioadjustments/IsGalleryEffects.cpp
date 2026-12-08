/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "IsGalleryEffects.h"

#include <QCoreApplication>
#include <QtGlobal>

#include <algorithm>
#include <cmath>

#include <klocalizedstring.h>

namespace IsArt {
namespace {

constexpr double kPi = 3.14159265358979323846;

// ================================================================== primitives

struct Plane {
    int w = 0, h = 0;
    std::vector<float> v;
    Plane() = default;
    Plane(int W, int H, float fill = 0.f) : w(W), h(H), v(size_t(W) * H, fill) {}
    float &at(int x, int y) { return v[size_t(y) * w + x]; }
    float at(int x, int y) const { return v[size_t(y) * w + x]; }
    float get(int x, int y) const { return v[size_t(qBound(0, y, h - 1)) * w + qBound(0, x, w - 1)]; }
    float bilinear(double x, double y) const
    {
        x = qBound(0.0, x, double(w - 1));
        y = qBound(0.0, y, double(h - 1));
        const int x0 = int(x), y0 = int(y);
        const int x1 = std::min(x0 + 1, w - 1), y1 = std::min(y0 + 1, h - 1);
        const float tx = float(x - x0), ty = float(y - y0);
        return (1 - ty) * ((1 - tx) * at(x0, y0) + tx * at(x1, y0)) + ty * ((1 - tx) * at(x0, y1) + tx * at(x1, y1));
    }
};

inline float clamp01(double v) { return float(v < 0 ? 0 : v > 1 ? 1 : v); }
inline float smooth(double a, double b, double x)
{
    const double t = qBound(0.0, (x - a) / ((b - a) == 0 ? 1e-9 : (b - a)), 1.0);
    return float(t * t * (3 - 2 * t));
}
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }

inline unsigned mix32(unsigned h)
{
    h ^= h >> 16; h *= 0x7FEB352Du; h ^= h >> 15; h *= 0x846CA68Bu; h ^= h >> 16;
    return h;
}
inline float hash01(int x, int y, unsigned seed)
{
    return float(mix32(unsigned(x) * 0x9E3779B1u ^ mix32(unsigned(y) * 0x85EBCA77u + seed)) & 0xFFFFFF) / 16777216.f;
}
/// smooth value noise, 0..1, feature size \p s px
inline float vnoise(double x, double y, double s, unsigned seed)
{
    x /= s; y /= s;
    const int ix = int(std::floor(x)), iy = int(std::floor(y));
    const double fx = x - ix, fy = y - iy;
    const double ux = fx * fx * (3 - 2 * fx), uy = fy * fy * (3 - 2 * fy);
    const float a = hash01(ix, iy, seed), b = hash01(ix + 1, iy, seed);
    const float c = hash01(ix, iy + 1, seed), d = hash01(ix + 1, iy + 1, seed);
    return float((1 - uy) * ((1 - ux) * a + ux * b) + uy * ((1 - ux) * c + ux * d));
}
inline float fbm(double x, double y, double s, unsigned seed, int oct = 4)
{
    float sum = 0, amp = 0.5f, norm = 0;
    for (int o = 0; o < oct; ++o) {
        sum += amp * vnoise(x, y, s, seed + unsigned(o) * 101u);
        norm += amp;
        amp *= 0.5f;
        s *= 0.5;
        if (s < 0.75) break;
    }
    return sum / norm;
}

Plane channel(const Img &im, int c)
{
    Plane p(im.w, im.h);
    p.v = im.c[c];
    return p;
}
Plane lumOf(const Img &im)
{
    Plane p(im.w, im.h);
    for (size_t i = 0; i < p.v.size(); ++i) p.v[i] = 0.299f * im.c[0][i] + 0.587f * im.c[1][i] + 0.114f * im.c[2][i];
    return p;
}

/// box blur of radius r (sliding sums, edges repeat)
void boxBlur(Plane &p, int r)
{
    if (r <= 0 || p.w == 0 || p.h == 0) return;
    std::vector<float> line(size_t(std::max(p.w, p.h)));
    const float k = 1.f / float(2 * r + 1);
    for (int y = 0; y < p.h; ++y) {
        float *row = &p.v[size_t(y) * p.w];
        double s = 0;
        for (int i = -r; i <= r; ++i) s += row[qBound(0, i, p.w - 1)];
        for (int x = 0; x < p.w; ++x) {
            line[x] = float(s) * k;
            s += row[std::min(x + r + 1, p.w - 1)] - row[std::max(x - r, 0)];
        }
        std::copy_n(line.data(), p.w, row);
    }
    for (int x = 0; x < p.w; ++x) {
        double s = 0;
        for (int i = -r; i <= r; ++i) s += p.v[size_t(qBound(0, i, p.h - 1)) * p.w + x];
        for (int y = 0; y < p.h; ++y) {
            line[y] = float(s) * k;
            s += p.v[size_t(std::min(y + r + 1, p.h - 1)) * p.w + x] - p.v[size_t(std::max(y - r, 0)) * p.w + x];
        }
        for (int y = 0; y < p.h; ++y) p.v[size_t(y) * p.w + x] = line[y];
    }
}

/// Gaussian-like blur (three box passes)
void gauss(Plane &p, double sigma)
{
    if (sigma < 0.4) return;
    const double wIdeal = std::sqrt(12.0 * sigma * sigma / 3.0 + 1.0);
    const int r = std::max(1, int(std::lround((wIdeal - 1) / 2)));
    for (int i = 0; i < 3; ++i) boxBlur(p, r);
}
int gaussReach(double sigma) { return sigma < 0.4 ? 0 : 3 * std::max(1, int(std::lround((std::sqrt(4.0 * sigma * sigma + 1.0) - 1) / 2))) + 1; }

void gaussImg(Img &im, double sigma)
{
    for (int c = 0; c < 3; ++c) {
        Plane p = channel(im, c);
        gauss(p, sigma);
        im.c[c] = std::move(p.v);
    }
}

/// gradient magnitude (Sobel / 4)
Plane gradMag(const Plane &p, Plane *gxOut = nullptr, Plane *gyOut = nullptr)
{
    Plane m(p.w, p.h);
    if (gxOut) *gxOut = Plane(p.w, p.h);
    if (gyOut) *gyOut = Plane(p.w, p.h);
    for (int y = 0; y < p.h; ++y) {
        for (int x = 0; x < p.w; ++x) {
            const float gx = (p.get(x + 1, y - 1) + 2 * p.get(x + 1, y) + p.get(x + 1, y + 1)
                            - p.get(x - 1, y - 1) - 2 * p.get(x - 1, y) - p.get(x - 1, y + 1)) * 0.25f;
            const float gy = (p.get(x - 1, y + 1) + 2 * p.get(x, y + 1) + p.get(x + 1, y + 1)
                            - p.get(x - 1, y - 1) - 2 * p.get(x, y - 1) - p.get(x + 1, y - 1)) * 0.25f;
            m.at(x, y) = std::sqrt(gx * gx + gy * gy);
            if (gxOut) gxOut->at(x, y) = gx;
            if (gyOut) gyOut->at(x, y) = gy;
        }
    }
    return m;
}

/// average along a line of \p len px at \p angle degrees (0 = horizontal, 45 = up-right)
Plane dirBlur(const Plane &p, double angle, int len)
{
    if (len <= 1) return p;
    Plane o(p.w, p.h);
    const double dx = std::cos(angle * kPi / 180.0), dy = -std::sin(angle * kPi / 180.0);
    const int half = len / 2;
    std::vector<std::pair<int, int>> taps;
    for (int i = -half; i <= half; ++i) taps.emplace_back(int(std::lround(i * dx)), int(std::lround(i * dy)));
    const float k = 1.f / taps.size();
    for (int y = 0; y < p.h; ++y) {
        for (int x = 0; x < p.w; ++x) {
            float s = 0;
            for (const auto &t : taps) s += p.get(x + t.first, y + t.second);
            o.at(x, y) = s * k;
        }
    }
    return o;
}
int dirReach(int len) { return len / 2 + 1; }

/// Kuwahara: mean of the flattest of four quadrants (painterly, keeps edges)
void kuwahara(const Img &in, Img &out, int r)
{
    out = in;
    if (r <= 0) return;
    const int W = in.w + 1;
    std::vector<double> I[4];   // integral images of R, G, B, L^2 (L sums from RGB)
    for (auto &v : I) v.assign(size_t(W) * (in.h + 1), 0.0);
    for (int y = 0; y < in.h; ++y) {
        double row[4] = {0, 0, 0, 0};
        for (int x = 0; x < in.w; ++x) {
            const size_t i = size_t(y) * in.w + x;
            const double L = 0.299 * in.c[0][i] + 0.587 * in.c[1][i] + 0.114 * in.c[2][i];
            row[0] += in.c[0][i]; row[1] += in.c[1][i]; row[2] += in.c[2][i]; row[3] += L * L;
            for (int k = 0; k < 4; ++k) I[k][size_t(y + 1) * W + x + 1] = I[k][size_t(y) * W + x + 1] + row[k];
        }
    }
    auto box = [&](int k, int x0, int y0, int x1, int y1) {   // inclusive, clamped
        x0 = qBound(0, x0, in.w - 1); x1 = qBound(0, x1, in.w - 1);
        y0 = qBound(0, y0, in.h - 1); y1 = qBound(0, y1, in.h - 1);
        return I[k][size_t(y1 + 1) * W + x1 + 1] - I[k][size_t(y0) * W + x1 + 1] - I[k][size_t(y1 + 1) * W + x0] + I[k][size_t(y0) * W + x0];
    };
    auto area = [&](int x0, int y0, int x1, int y1) {
        x0 = qBound(0, x0, in.w - 1); x1 = qBound(0, x1, in.w - 1);
        y0 = qBound(0, y0, in.h - 1); y1 = qBound(0, y1, in.h - 1);
        return double((x1 - x0 + 1) * (y1 - y0 + 1));
    };
    for (int y = 0; y < in.h; ++y) {
        for (int x = 0; x < in.w; ++x) {
            const int q[4][4] = {{x - r, y - r, x, y}, {x, y - r, x + r, y}, {x - r, y, x, y + r}, {x, y, x + r, y + r}};
            double best = 1e30;
            double col[3] = {0, 0, 0};
            for (const auto &b : q) {
                const double n = area(b[0], b[1], b[2], b[3]);
                const double m[3] = {box(0, b[0], b[1], b[2], b[3]) / n, box(1, b[0], b[1], b[2], b[3]) / n, box(2, b[0], b[1], b[2], b[3]) / n};
                const double L = 0.299 * m[0] + 0.587 * m[1] + 0.114 * m[2];
                const double var = box(3, b[0], b[1], b[2], b[3]) / n - L * L;
                if (var < best) { best = var; col[0] = m[0]; col[1] = m[1]; col[2] = m[2]; }
            }
            const size_t i = size_t(y) * in.w + x;
            for (int c = 0; c < 3; ++c) out.c[c][i] = float(col[c]);
        }
    }
}

inline float posterize(float v, int levels)
{
    levels = std::max(2, levels);
    return std::round(v * (levels - 1)) / float(levels - 1);
}

/// light direction from the PS Light menu (Bottom, Bottom Left, Left, Top Left, Top, Top Right, Right, Bottom Right)
inline void lightDir(int menu, double &lx, double &ly)
{
    static const double d[8][2] = {{0, 1}, {-1, 1}, {-1, 0}, {-1, -1}, {0, -1}, {1, -1}, {1, 0}, {1, 1}};
    const int m = qBound(0, menu, 7);
    const double n = std::hypot(d[m][0], d[m][1]);
    lx = d[m][0] / n; ly = d[m][1] / n;
}

/// light factor (about 1 on flat ground) of a height plane lit from \p light; \p relief scales the slopes
Plane shadeOf(const Plane &h, int light, double relief)
{
    double lx, ly;
    lightDir(light, lx, ly);
    Plane s(h.w, h.h);
    const double lz = 1.0;
    const double ln = std::sqrt(lx * lx + ly * ly + lz * lz);
    for (int y = 0; y < h.h; ++y) {
        for (int x = 0; x < h.w; ++x) {
            const double gx = (h.get(x + 1, y) - h.get(x - 1, y)) * 0.5 * relief;
            const double gy = (h.get(x, y + 1) - h.get(x, y - 1)) * 0.5 * relief;
            const double nl = std::sqrt(gx * gx + gy * gy + 1.0);
            const double d = (-gx * lx - gy * ly + lz) / (nl * ln);
            s.at(x, y) = float(d * ln);   // 1 when flat
        }
    }
    return s;
}

/// PS texture menu (Brick, Burlap, Canvas, Sandstone) as a 0..1 height at image position (X, Y)
inline float textureHeight(int type, double X, double Y, double scale)
{
    const double s = std::max(0.25, scale);
    X /= s; Y /= s;
    switch (type) {
    case 0: {   // Brick: 48 x 20 bricks, half-offset rows, mortar grooves
        const double bh = 20, bw = 48;
        const int row = int(std::floor(Y / bh));
        const double xo = X + ((row & 1) ? bw / 2 : 0);
        const double fx = xo - std::floor(xo / bw) * bw, fy = Y - std::floor(Y / bh) * bh;
        const double edge = std::min({fx, bw - fx, fy, bh - fy});
        return float(smooth(0.5, 3.0, edge) * (0.85 + 0.15 * vnoise(X, Y, 3, 7)));
    }
    case 1: {   // Burlap: coarse loose weave
        const double p = 6.0;
        const double wx = 0.5 + 0.5 * std::sin(X * 2 * kPi / p), wy = 0.5 + 0.5 * std::sin(Y * 2 * kPi / p);
        const bool over = (int(std::floor(X / p)) + int(std::floor(Y / p))) & 1;
        const double v = over ? wx * 0.9 + wy * 0.1 : wy * 0.9 + wx * 0.1;
        return float(0.75 * v + 0.25 * vnoise(X, Y, 2.5, 11));
    }
    case 2: {   // Canvas: fine regular weave
        const double p = 3.0;
        const double wx = 0.5 + 0.5 * std::cos(X * 2 * kPi / p), wy = 0.5 + 0.5 * std::cos(Y * 2 * kPi / p);
        const bool over = (int(std::floor(X / p)) + int(std::floor(Y / p))) & 1;
        return float(0.85 * (over ? wx : wy) + 0.15 * hash01(int(X), int(Y), 3));
    }
    default:    // Sandstone: grainy noise
        return float(0.6 * fbm(X, Y, 6, 19, 4) + 0.4 * hash01(int(std::floor(X)), int(std::floor(Y)), 23));
    }
}

Plane texturePlane(const Img &im, int type, double scale, bool invert)
{
    Plane t(im.w, im.h);
    for (int y = 0; y < im.h; ++y)
        for (int x = 0; x < im.w; ++x) {
            const float v = textureHeight(type, im.ox + x, im.oy + y, scale);
            t.at(x, y) = invert ? 1.f - v : v;
        }
    return t;
}

/// multiply colours by the texture's light (Texturizer and the textured effects)
void applyTexture(Img &im, int type, double scalePct, double relief, int light, bool invert)
{
    if (relief <= 0) return;
    const Plane t = texturePlane(im, type, scalePct / 100.0, invert);
    const Plane s = shadeOf(t, light, relief * 0.35);
    for (size_t i = 0; i < s.v.size(); ++i)
        for (int c = 0; c < 3; ++c) im.c[c][i] = clamp01(im.c[c][i] * s.v[i]);
}

inline Rgb unpack(double packed)
{
    const unsigned v = unsigned(packed);
    return {((v >> 16) & 255) / 255.f, ((v >> 8) & 255) / 255.f, (v & 255) / 255.f};
}
inline void put(Img &o, size_t i, Rgb c) { o.c[0][i] = clamp01(c.r); o.c[1][i] = clamp01(c.g); o.c[2][i] = clamp01(c.b); }
inline Rgb mixc(Rgb a, Rgb b, float t) { return {lerpf(a.r, b.r, t), lerpf(a.g, b.g, t), lerpf(a.b, b.b, t)}; }
inline Rgb px(const Img &im, size_t i) { return {im.c[0][i], im.c[1][i], im.c[2][i]}; }

/// image warped by (dx, dy) offsets in px, bilinear, edges repeat
void displace(const Img &in, Img &out, const Plane &dx, const Plane &dy)
{
    for (int c = 0; c < 3; ++c) {
        const Plane src = channel(in, c);
        for (int y = 0; y < in.h; ++y)
            for (int x = 0; x < in.w; ++x)
                out.c[c][size_t(y) * in.w + x] = src.bilinear(x + dx.at(x, y), y + dy.at(x, y));
    }
}

void unsharp(Img &im, double sigma, double amount)
{
    if (amount <= 0) return;
    for (int c = 0; c < 3; ++c) {
        Plane p = channel(im, c);
        Plane b = p;
        gauss(b, sigma);
        for (size_t i = 0; i < p.v.size(); ++i) im.c[c][i] = clamp01(p.v[i] + (p.v[i] - b.v[i]) * amount);
    }
}

/// jittered-grid cell (Voronoi): nearest and second-nearest seed distances and the nearest seed position
struct CellHit { double d1, d2; double sx, sy; };
inline CellHit cellAt(double X, double Y, double cell, unsigned seed, double jitter = 0.8)
{
    const int ci = int(std::floor(X / cell)), cj = int(std::floor(Y / cell));
    CellHit h{1e30, 1e30, 0, 0};
    for (int j = cj - 1; j <= cj + 1; ++j) {
        for (int i = ci - 1; i <= ci + 1; ++i) {
            const double sx = (i + 0.5 + jitter * (hash01(i, j, seed) - 0.5)) * cell;
            const double sy = (j + 0.5 + jitter * (hash01(i, j, seed + 1) - 0.5)) * cell;
            const double d = std::hypot(X - sx, Y - sy);
            if (d < h.d1) { h.d2 = h.d1; h.d1 = d; h.sx = sx; h.sy = sy; }
            else if (d < h.d2) h.d2 = d;
        }
    }
    return h;
}

// ================================================================== the effects

using V = Values;
enum Fx {
    ColoredPencil, Cutout, DryBrush, FilmGrain, Fresco, NeonGlow, PaintDaubs, PaletteKnife, PlasticWrap,
    PosterEdges, RoughPastels, SmudgeStick, Sponge, Underpainting, Watercolor,
    AccentedEdges, AngledStrokes, Crosshatch, DarkStrokes, InkOutlines, Spatter, SprayedStrokes, SumiE,
    DiffuseGlow, Glass, OceanRipple,
    BasRelief, ChalkCharcoal, Charcoal, Chrome, ConteCrayon, GraphicPen, HalftonePattern, NotePaper,
    Photocopy, Plaster, Reticulation, Stamp, TornEdges, WaterPaper,
    GlowingEdges,
    Craquelure, Grain, MosaicTiles, Patchwork, StainedGlass, Texturizer,
    FxCount
};

QStringList lightItems()
{
    return {i18n("Bottom"), i18n("Bottom Left"), i18n("Left"), i18n("Top Left"), i18n("Top"), i18n("Top Right"), i18n("Right"), i18n("Bottom Right")};
}
QStringList textureItems() { return {i18n("Brick"), i18n("Burlap"), i18n("Canvas"), i18n("Sandstone")}; }
QStringList directionItems() { return {i18n("Right Diagonal"), i18n("Horizontal"), i18n("Left Diagonal"), i18n("Vertical")}; }
double directionAngle(int i) { static const double a[4] = {45, 0, -45, 90}; return a[qBound(0, i, 3)]; }

Param S(const QString &key, const QString &label, double min, double max, double def) { return {key, label, Param::Slider, min, max, def, {}, {}}; }
Param M(const QString &key, const QString &label, const QStringList &items, int def) { return {key, label, Param::Menu, 0, double(items.size() - 1), double(def), items, {}}; }
Param C(const QString &key, const QString &label, bool def) { return {key, label, Param::Check, 0, 1, def ? 1.0 : 0.0, {}, {}}; }
Param K(const QString &key, const QString &label, const QString &def) { return {key, label, Param::Color, 0, 0, 0, {}, def}; }

QVector<Param> textureParams(double relief)
{
    return {M("texture", i18n("Texture:"), textureItems(), 2), S("scaling", i18n("Scaling"), 50, 200, 100),
            S("relief", i18n("Relief"), 0, 50, relief), M("light", i18n("Light:"), lightItems(), 4), C("invert", i18n("Invert"), false)};
}

QVector<Effect> makeEffects()
{
    QVector<Effect> e(FxCount);
    auto set = [&](Fx f, const char *id, const QString &name, int group, const QVector<Param> &p) { e[f] = {QString::fromLatin1(id), name, group, p}; };
    // Artistic
    set(ColoredPencil, "colored_pencil", i18n("Colored Pencil"), 0, {S("width", i18n("Pencil Width"), 1, 24, 4), S("pressure", i18n("Stroke Pressure"), 0, 15, 8), S("paper", i18n("Paper Brightness"), 0, 50, 25)});
    set(Cutout, "cutout", i18n("Cutout"), 0, {S("levels", i18n("Number of Levels"), 2, 8, 4), S("simplicity", i18n("Edge Simplicity"), 0, 10, 4), S("fidelity", i18n("Edge Fidelity"), 1, 3, 2)});
    set(DryBrush, "dry_brush", i18n("Dry Brush"), 0, {S("size", i18n("Brush Size"), 0, 10, 2), S("detail", i18n("Brush Detail"), 0, 10, 8), S("texture", i18n("Texture"), 1, 3, 1)});
    set(FilmGrain, "film_grain", i18n("Film Grain"), 0, {S("grain", i18n("Grain"), 0, 20, 4), S("highlight", i18n("Highlight Area"), 0, 20, 0), S("intensity", i18n("Intensity"), 0, 10, 10)});
    set(Fresco, "fresco", i18n("Fresco"), 0, {S("size", i18n("Brush Size"), 0, 10, 2), S("detail", i18n("Brush Detail"), 0, 10, 8), S("texture", i18n("Texture"), 1, 3, 1)});
    set(NeonGlow, "neon_glow", i18n("Neon Glow"), 0, {S("size", i18n("Glow Size"), -24, 24, 5), S("brightness", i18n("Glow Brightness"), 0, 50, 15), K("color", i18n("Glow Color"), QStringLiteral("#0080ff"))});
    set(PaintDaubs, "paint_daubs", i18n("Paint Daubs"), 0, {S("size", i18n("Brush Size"), 1, 50, 8), S("sharpness", i18n("Sharpness"), 0, 40, 7),
        M("type", i18n("Brush Type:"), {i18n("Simple"), i18n("Light Rough"), i18n("Dark Rough"), i18n("Wide Sharp"), i18n("Wide Blurry"), i18n("Sparkle")}, 0)});
    set(PaletteKnife, "palette_knife", i18n("Palette Knife"), 0, {S("size", i18n("Stroke Size"), 1, 50, 25), S("detail", i18n("Stroke Detail"), 1, 3, 3), S("softness", i18n("Softness"), 0, 10, 0)});
    set(PlasticWrap, "plastic_wrap", i18n("Plastic Wrap"), 0, {S("strength", i18n("Highlight Strength"), 0, 20, 15), S("detail", i18n("Detail"), 1, 15, 9), S("smoothness", i18n("Smoothness"), 1, 15, 7)});
    set(PosterEdges, "poster_edges", i18n("Poster Edges"), 0, {S("thickness", i18n("Edge Thickness"), 0, 10, 2), S("intensity", i18n("Edge Intensity"), 0, 10, 1), S("posterization", i18n("Posterization"), 0, 6, 2)});
    {
        QVector<Param> p = {S("length", i18n("Stroke Length"), 0, 40, 6), S("detail", i18n("Stroke Detail"), 1, 20, 4)};
        p += textureParams(20);
        set(RoughPastels, "rough_pastels", i18n("Rough Pastels"), 0, p);
    }
    set(SmudgeStick, "smudge_stick", i18n("Smudge Stick"), 0, {S("length", i18n("Stroke Length"), 0, 10, 2), S("highlight", i18n("Highlight Area"), 0, 20, 0), S("intensity", i18n("Intensity"), 0, 10, 10)});
    set(Sponge, "sponge", i18n("Sponge"), 0, {S("size", i18n("Brush Size"), 0, 10, 2), S("definition", i18n("Definition"), 0, 25, 12), S("smoothness", i18n("Smoothness"), 1, 15, 5)});
    {
        QVector<Param> p = {S("size", i18n("Brush Size"), 0, 40, 6), S("coverage", i18n("Texture Coverage"), 0, 40, 16)};
        p += textureParams(4);
        set(Underpainting, "underpainting", i18n("Underpainting"), 0, p);
    }
    set(Watercolor, "watercolor", i18n("Watercolor"), 0, {S("detail", i18n("Brush Detail"), 1, 14, 9), S("shadow", i18n("Shadow Intensity"), 0, 10, 1), S("texture", i18n("Texture"), 1, 3, 1)});
    // Brush Strokes
    set(AccentedEdges, "accented_edges", i18n("Accented Edges"), 1, {S("width", i18n("Edge Width"), 1, 14, 2), S("brightness", i18n("Edge Brightness"), 0, 50, 38), S("smoothness", i18n("Smoothness"), 1, 15, 5)});
    set(AngledStrokes, "angled_strokes", i18n("Angled Strokes"), 1, {S("balance", i18n("Direction Balance"), 0, 100, 50), S("length", i18n("Stroke Length"), 3, 50, 15), S("sharpness", i18n("Sharpness"), 0, 10, 3)});
    set(Crosshatch, "crosshatch", i18n("Crosshatch"), 1, {S("length", i18n("Stroke Length"), 3, 50, 9), S("sharpness", i18n("Sharpness"), 0, 20, 6), S("strength", i18n("Strength"), 1, 3, 1)});
    set(DarkStrokes, "dark_strokes", i18n("Dark Strokes"), 1, {S("balance", i18n("Balance"), 0, 10, 5), S("black", i18n("Black Intensity"), 0, 10, 6), S("white", i18n("White Intensity"), 0, 10, 2)});
    set(InkOutlines, "ink_outlines", i18n("Ink Outlines"), 1, {S("length", i18n("Stroke Length"), 1, 50, 4), S("dark", i18n("Dark Intensity"), 0, 50, 20), S("light", i18n("Light Intensity"), 0, 50, 10)});
    set(Spatter, "spatter", i18n("Spatter"), 1, {S("radius", i18n("Spray Radius"), 0, 25, 10), S("smoothness", i18n("Smoothness"), 1, 15, 5)});
    set(SprayedStrokes, "sprayed_strokes", i18n("Sprayed Strokes"), 1, {S("length", i18n("Stroke Length"), 0, 20, 12), S("radius", i18n("Spray Radius"), 0, 25, 7), M("direction", i18n("Stroke Dir:"), directionItems(), 0)});
    set(SumiE, "sumi_e", i18n("Sumi-e"), 1, {S("width", i18n("Stroke Width"), 3, 15, 10), S("pressure", i18n("Stroke Pressure"), 0, 15, 2), S("contrast", i18n("Contrast"), 0, 40, 16)});
    // Distort
    set(DiffuseGlow, "diffuse_glow", i18n("Diffuse Glow"), 2, {S("grain", i18n("Graininess"), 0, 10, 6), S("glow", i18n("Glow Amount"), 0, 20, 10), S("clear", i18n("Clear Amount"), 0, 20, 15)});
    set(Glass, "glass", i18n("Glass"), 2, {S("distortion", i18n("Distortion"), 0, 20, 5), S("smoothness", i18n("Smoothness"), 1, 15, 3),
        M("texture", i18n("Texture:"), {i18n("Blocks"), i18n("Canvas"), i18n("Frosted"), i18n("Tiny Lens")}, 2), S("scaling", i18n("Scaling"), 50, 200, 100), C("invert", i18n("Invert"), false)});
    set(OceanRipple, "ocean_ripple", i18n("Ocean Ripple"), 2, {S("size", i18n("Ripple Size"), 1, 15, 9), S("magnitude", i18n("Ripple Magnitude"), 0, 20, 9)});
    // Sketch
    set(BasRelief, "bas_relief", i18n("Bas Relief"), 3, {S("detail", i18n("Detail"), 1, 15, 13), S("smoothness", i18n("Smoothness"), 1, 15, 3), M("light", i18n("Light:"), lightItems(), 4)});
    set(ChalkCharcoal, "chalk_charcoal", i18n("Chalk & Charcoal"), 3, {S("charcoal", i18n("Charcoal Area"), 0, 20, 6), S("chalk", i18n("Chalk Area"), 0, 20, 6), S("pressure", i18n("Stroke Pressure"), 0, 5, 1)});
    set(Charcoal, "charcoal", i18n("Charcoal"), 3, {S("thickness", i18n("Charcoal Thickness"), 1, 7, 1), S("detail", i18n("Detail"), 0, 5, 5), S("balance", i18n("Light/Dark Balance"), 0, 100, 50)});
    set(Chrome, "chrome", i18n("Chrome"), 3, {S("detail", i18n("Detail"), 0, 10, 4), S("smoothness", i18n("Smoothness"), 0, 10, 7)});
    {
        QVector<Param> p = {S("fg_level", i18n("Foreground Level"), 1, 15, 11), S("bg_level", i18n("Background Level"), 1, 15, 7)};
        p += textureParams(4);
        set(ConteCrayon, "conte_crayon", i18n("Conté Crayon"), 3, p);
    }
    set(GraphicPen, "graphic_pen", i18n("Graphic Pen"), 3, {S("length", i18n("Stroke Length"), 1, 15, 15), S("balance", i18n("Light/Dark Balance"), 0, 100, 50), M("direction", i18n("Stroke Direction:"), directionItems(), 0)});
    set(HalftonePattern, "halftone_pattern", i18n("Halftone Pattern"), 3, {S("size", i18n("Size"), 1, 12, 1), S("contrast", i18n("Contrast"), 0, 50, 5),
        M("pattern", i18n("Pattern Type:"), {i18n("Circle"), i18n("Dot"), i18n("Line")}, 1)});
    set(NotePaper, "note_paper", i18n("Note Paper"), 3, {S("balance", i18n("Image Balance"), 0, 50, 25), S("grain", i18n("Graininess"), 0, 20, 10), S("relief", i18n("Relief"), 0, 25, 11)});
    set(Photocopy, "photocopy", i18n("Photocopy"), 3, {S("detail", i18n("Detail"), 1, 24, 7), S("darkness", i18n("Darkness"), 1, 50, 8)});
    set(Plaster, "plaster", i18n("Plaster"), 3, {S("balance", i18n("Image Balance"), 0, 50, 20), S("smoothness", i18n("Smoothness"), 1, 15, 2), M("light", i18n("Light:"), lightItems(), 4)});
    set(Reticulation, "reticulation", i18n("Reticulation"), 3, {S("density", i18n("Density"), 0, 50, 12), S("fg_level", i18n("Foreground Level"), 0, 50, 40), S("bg_level", i18n("Background Level"), 0, 50, 5)});
    set(Stamp, "stamp", i18n("Stamp"), 3, {S("balance", i18n("Light/Dark Balance"), 0, 50, 25), S("smoothness", i18n("Smoothness"), 1, 50, 5)});
    set(TornEdges, "torn_edges", i18n("Torn Edges"), 3, {S("balance", i18n("Image Balance"), 0, 50, 25), S("smoothness", i18n("Smoothness"), 1, 15, 11), S("contrast", i18n("Contrast"), 1, 25, 17)});
    set(WaterPaper, "water_paper", i18n("Water Paper"), 3, {S("fiber", i18n("Fiber Length"), 3, 50, 15), S("brightness", i18n("Brightness"), 0, 100, 60), S("contrast", i18n("Contrast"), 0, 100, 80)});
    // Stylize
    set(GlowingEdges, "glowing_edges", i18n("Glowing Edges"), 4, {S("width", i18n("Edge Width"), 1, 14, 2), S("brightness", i18n("Edge Brightness"), 0, 20, 6), S("smoothness", i18n("Smoothness"), 1, 15, 5)});
    // Texture
    set(Craquelure, "craquelure", i18n("Craquelure"), 5, {S("spacing", i18n("Crack Spacing"), 2, 100, 15), S("depth", i18n("Crack Depth"), 0, 10, 6), S("brightness", i18n("Crack Brightness"), 0, 10, 9)});
    set(Grain, "grain", i18n("Grain"), 5, {S("intensity", i18n("Intensity"), 0, 100, 40), S("contrast", i18n("Contrast"), 0, 100, 50),
        M("type", i18n("Grain Type:"), {i18n("Regular"), i18n("Soft"), i18n("Sprinkles"), i18n("Clumped"), i18n("Contrasty"), i18n("Enlarged"), i18n("Stippled"), i18n("Horizontal"), i18n("Vertical"), i18n("Speckle")}, 0)});
    set(MosaicTiles, "mosaic_tiles", i18n("Mosaic Tiles"), 5, {S("size", i18n("Tile Size"), 2, 100, 12), S("grout", i18n("Grout Width"), 1, 15, 3), S("lighten", i18n("Lighten Grout"), 0, 10, 9)});
    set(Patchwork, "patchwork", i18n("Patchwork"), 5, {S("size", i18n("Square Size"), 0, 10, 4), S("relief", i18n("Relief"), 0, 25, 8)});
    set(StainedGlass, "stained_glass", i18n("Stained Glass"), 5, {S("cell", i18n("Cell Size"), 2, 50, 10), S("border", i18n("Border Thickness"), 1, 20, 4), S("light", i18n("Light Intensity"), 0, 10, 3)});
    set(Texturizer, "texturizer", i18n("Texturizer"), 5, textureParams(4));
    return e;
}

// ------------------------------------------------------------------ helpers used by several effects

/// colours shown as ink (fg) on paper (bg) by \p ink 0..1
void inkOnPaper(Img &o, const Plane &ink, const Ctx &c)
{
    for (size_t i = 0; i < ink.v.size(); ++i) put(o, i, mixc(c.bg, c.fg, clamp01(ink.v[i])));
}

/// stroke texture: noise smeared along \p angle
Plane strokes(const Img &in, double angle, int len, unsigned seed)
{
    Plane n(in.w, in.h);
    for (int y = 0; y < in.h; ++y)
        for (int x = 0; x < in.w; ++x) n.at(x, y) = hash01(in.ox + x, in.oy + y, seed);
    Plane s = dirBlur(n, angle, std::max(2, len));
    // stretch back to 0..1 (averaging pulls towards 0.5)
    const float k = float(std::sqrt(double(std::max(2, len))) * 0.9);
    for (float &v : s.v) v = clamp01(0.5 + (v - 0.5) * k);
    return s;
}

Img dirBlurImg(const Img &in, double angle, int len)
{
    Img o = in;
    for (int c = 0; c < 3; ++c) o.c[c] = dirBlur(channel(in, c), angle, len).v;
    return o;
}

} // namespace

// ================================================================== API

QStringList groupNames()
{
    return {i18n("Artistic"), i18n("Brush Strokes"), i18n("Distort"), i18n("Sketch"), i18n("Stylize"), i18n("Texture")};
}

const QVector<Effect> &effects()
{
    static const QVector<Effect> list = makeEffects();
    return list;
}

int indexOf(const QString &id)
{
    const QVector<Effect> &e = effects();
    for (int i = 0; i < e.size(); ++i) if (e[i].id == id) return i;
    return -1;
}

Values defaults(const Effect &e)
{
    Values v;
    for (const Param &p : e.params) {
        if (p.type == Param::Color) {
            const QString s = p.defColor.mid(1);
            v.push_back(double(s.toUInt(nullptr, 16)));
        } else {
            v.push_back(p.def);
        }
    }
    return v;
}

int border(int f, const Values &v)
{
    auto p = [&](size_t i) { return i < v.size() ? v[i] : 0.0; };
    switch (f) {
    case ColoredPencil: return dirReach(int(p(0)) * 2 + 4) + 2;
    case Cutout: return gaussReach(p(1) * 0.8 + (3 - p(2)) * 0.5) + 6;
    case DryBrush: case Fresco: return int(1 + p(0) / 2) + 3;
    case FilmGrain: return 1;
    case NeonGlow: return gaussReach(std::abs(p(0)) * 0.7) + 2;
    case PaintDaubs: return int(p(0) / 3 + 1) + gaussReach(1.0) + 2;
    case PaletteKnife: return int(p(0) / 5 + 1) + gaussReach(p(2) * 0.4) + 2;
    case PlasticWrap: return gaussReach(p(2) * 0.5) + 2;
    case PosterEdges: return gaussReach(0.5 + p(0) * 0.3) + 2;
    case RoughPastels: return dirReach(int(p(0)) + 1) + int(p(1)) / 4 + 3;
    case SmudgeStick: return dirReach(int(p(0)) * 2 + 1) + 1;
    case Sponge: return gaussReach(p(0) * 0.5) + gaussReach(p(2) * 0.2) + 2;
    case Underpainting: return gaussReach(p(0) * 0.4) + int(p(0) / 6 + 1) + 3;
    case Watercolor: return int(1 + (14 - p(0)) / 4) + 3;
    case AccentedEdges: return gaussReach(p(2) * 0.3) + int(p(0) / 2) + 2;
    case AngledStrokes: return dirReach(int(p(1))) + gaussReach(1.0) + 1;
    case Crosshatch: return dirReach(int(p(0))) + gaussReach(1.0) + 1;
    case DarkStrokes: return dirReach(14) + 1;
    case InkOutlines: return dirReach(int(p(0)) + 1) + 2;
    case Spatter: return int(p(0)) + gaussReach(p(1) * 0.3) + 1;
    case SprayedStrokes: return int(p(1)) + dirReach(int(p(0)) + 1) + 1;
    case SumiE: return int(p(0) / 4 + 1) + gaussReach(p(0) * 0.5) + 2;
    case DiffuseGlow: return 1;
    case Glass: return int(p(0) * 1.5) + gaussReach(p(1) * 0.5) + 2;
    case OceanRipple: return int(p(1) * 1.5) + 2;
    case BasRelief: case Plaster: return gaussReach(p(1) * 0.5) + 2;
    case ChalkCharcoal: return dirReach(10) + 1;
    case Charcoal: return dirReach(int(p(0)) * 3 + 3) + 2;
    case Chrome: return gaussReach(p(1) * 0.6 + 0.5) + 2;
    case ConteCrayon: return 3;
    case GraphicPen: return dirReach(int(p(0)) * 2) + 1;
    case HalftonePattern: return 1;
    case NotePaper: return gaussReach(1.0) + 2;
    case Photocopy: return gaussReach(p(0) * 0.5) + 1;
    case Reticulation: return gaussReach(1.0) + 1;
    case Stamp: return gaussReach(p(1) * 0.3) + 1;
    case TornEdges: return gaussReach(p(1) * 0.2) + 4;
    case WaterPaper: return dirReach(int(p(0))) + 2;
    case GlowingEdges: return gaussReach(p(2) * 0.3) + int(p(0) / 2) + 2;
    case Craquelure: return 3;
    case Grain: return 2;
    case MosaicTiles: return 3;
    case Patchwork: return int((p(0) + 1) * 4) + 3;
    case StainedGlass: return int((p(0) * 2 + 2) * 1.6) + gaussReach(1.5) + 2;
    case Texturizer: return 2;
    }
    return 4;
}

void apply(int f, const Values &v, const Ctx &c, const Img &in, Img &o)
{
    o = in;
    auto p = [&](size_t i) { return i < v.size() ? v[i] : 0.0; };
    const size_t N = size_t(in.w) * in.h;
    const Plane L = lumOf(in);
    auto X = [&](size_t i) { return in.ox + int(i % size_t(in.w)); };
    auto Y = [&](size_t i) { return in.oy + int(i / size_t(in.w)); };
    switch (f) {
    // ---------------------------------------------------------------- Artistic
    case ColoredPencil: {
        const int width = int(p(0));
        const double pressure = p(1) / 15.0;
        const Rgb paper = mixc(c.bg, {1, 1, 1}, float(p(2) / 50.0));
        const Plane hatch = strokes(in, 45, width * 2 + 4, c.seed);
        const Plane edge = gradMag(L);
        for (size_t i = 0; i < N; ++i) {
            const double dark = 1.0 - L.v[i];
            const double cover = clamp01(dark * (0.6 + pressure) + (hatch.v[i] - 0.5) * 0.9 + edge.v[i] * 2.5 - 0.15);
            const Rgb col = px(in, i);
            put(o, i, mixc(paper, {col.r * 0.85f, col.g * 0.85f, col.b * 0.85f}, float(cover)));
        }
        break;
    }
    case Cutout: {
        const int levels = int(p(0));
        Img k;
        kuwahara(in, k, int(1 + p(1) / 3));
        gaussImg(k, p(1) * 0.8 + (3 - p(2)) * 0.5);
        for (size_t i = 0; i < N; ++i) for (int ch = 0; ch < 3; ++ch) o.c[ch][i] = posterize(k.c[ch][i], levels);
        break;
    }
    case DryBrush: case Fresco: {
        Img k;
        kuwahara(in, k, int(1 + p(0) / 2));
        const int levels = 4 + int(p(1));
        const double tex = p(2) * 0.05;
        const Plane e = f == Fresco ? gradMag(lumOf(k)) : Plane(in.w, in.h);
        for (size_t i = 0; i < N; ++i) {
            const double n = (hash01(X(i), Y(i), c.seed) - 0.5) * tex;
            for (int ch = 0; ch < 3; ++ch) {
                double val = posterize(k.c[ch][i], levels) + n;
                if (f == Fresco) val = (val - 0.5) * 1.35 + 0.5 - e.v[i] * 2.0;
                o.c[ch][i] = clamp01(val);
            }
        }
        break;
    }
    case FilmGrain: {
        const double grain = p(0) / 20.0 * 0.35, hl = p(1) / 20.0, inten = p(2) / 10.0;
        for (size_t i = 0; i < N; ++i) {
            const double l = L.v[i];
            const double n = (hash01(X(i), Y(i), c.seed) - 0.5) * grain * (1.2 - l);
            const double glow = hl > 0 ? smooth(1.0 - hl * 0.6, 1.0, l) * inten * 0.6 : 0.0;
            for (int ch = 0; ch < 3; ++ch) {
                const double v0 = in.c[ch][i] + n;
                o.c[ch][i] = clamp01(v0 + glow * (1 - v0));
            }
        }
        break;
    }
    case NeonGlow: {
        const double size = p(0), bright = p(1) / 50.0;
        const Rgb glowC = unpack(p(2));
        Plane m = L;
        if (size < 0) for (float &x : m.v) x = 1 - x;
        gauss(m, std::abs(size) * 0.7);
        for (size_t i = 0; i < N; ++i) {
            const Rgb base = mixc(c.fg, c.bg, L.v[i]);
            const float g = clamp01(m.v[i] * bright * 2.0);
            put(o, i, {base.r * (1 - g) + glowC.r * g * 1.2f, base.g * (1 - g) + glowC.g * g * 1.2f, base.b * (1 - g) + glowC.b * g * 1.2f});
        }
        break;
    }
    case PaintDaubs: {
        Img k;
        kuwahara(in, k, int(p(0) / 3 + 1));
        const int type = int(p(2));
        double sharp = p(1) / 10.0;
        if (type == 3) sharp *= 2;
        if (type == 4) { gaussImg(k, 1.0); sharp *= 0.3; }
        unsharp(k, 1.0, sharp);
        for (size_t i = 0; i < N; ++i) {
            const double n = hash01(X(i), Y(i), c.seed);
            double add = 0;
            if (type == 1) add = (n - 0.3) * 0.12;
            else if (type == 2) add = -(n - 0.3) * 0.12;
            else if (type == 5) add = n > 0.97 ? 0.5 : 0.0;
            for (int ch = 0; ch < 3; ++ch) o.c[ch][i] = clamp01(k.c[ch][i] + add);
        }
        break;
    }
    case PaletteKnife: {
        Img k;
        kuwahara(in, k, int(p(0) / 5 + 1));
        const int levels = 3 + int(p(1)) * 3;
        for (size_t i = 0; i < N; ++i) for (int ch = 0; ch < 3; ++ch) k.c[ch][i] = posterize(k.c[ch][i], levels);
        gaussImg(k, p(2) * 0.4);
        for (int ch = 0; ch < 3; ++ch) o.c[ch] = k.c[ch];
        break;
    }
    case PlasticWrap: {
        Plane hgt = L;
        gauss(hgt, p(2) * 0.5);
        const Plane g = gradMag(hgt);
        const double gain = 16.0 / std::max(1.0, 16.0 - p(1));
        for (size_t i = 0; i < N; ++i) {
            const double e = clamp01(g.v[i] * gain * 6.0);
            const double spec = e * e * p(0) / 20.0;
            for (int ch = 0; ch < 3; ++ch) o.c[ch][i] = clamp01(in.c[ch][i] + spec * (1 - in.c[ch][i]));
        }
        break;
    }
    case PosterEdges: {
        Plane b = L;
        gauss(b, 0.5 + p(0) * 0.3);
        const Plane g = gradMag(b);
        const int levels = 2 + int(p(2)) * 2;
        for (size_t i = 0; i < N; ++i) {
            const double ink = clamp01((g.v[i] * 10.0 - 0.15) * (0.4 + p(1) * 0.4));
            for (int ch = 0; ch < 3; ++ch) o.c[ch][i] = clamp01(posterize(in.c[ch][i], levels) * (1 - ink));
        }
        break;
    }
    case RoughPastels: {
        Img s = dirBlurImg(in, 45, int(p(0)) + 1);
        Img k;
        kuwahara(s, k, int(p(1)) / 4);
        applyTexture(k, int(p(2)), p(3), p(4), int(p(5)), p(6) > 0.5);
        for (int ch = 0; ch < 3; ++ch) o.c[ch] = k.c[ch];
        break;
    }
    case SmudgeStick: {
        Img s = dirBlurImg(in, 45, int(p(0)) * 2 + 1);
        const double hl = p(1) / 20.0, inten = p(2) / 10.0;
        for (size_t i = 0; i < N; ++i) {
            const double l = L.v[i];
            const double glow = hl > 0 ? smooth(1.0 - hl * 0.6, 1.0, l) * inten * 0.6 : 0.0;
            for (int ch = 0; ch < 3; ++ch) {
                const double v0 = std::pow(double(s.c[ch][i]), 1.15);
                o.c[ch][i] = clamp01(v0 + glow * (1 - v0));
            }
        }
        break;
    }
    case Sponge: {
        Img b = in;
        gaussImg(b, p(0) * 0.5);
        Plane t(in.w, in.h);
        for (size_t i = 0; i < N; ++i) t.v[i] = fbm(X(i), Y(i), 2 + p(0), c.seed, 3);
        gauss(t, p(2) * 0.2);
        const double def = p(1) / 25.0;
        for (size_t i = 0; i < N; ++i) {
            const double spot = (t.v[i] - 0.5) * (0.4 + def * 1.2);
            for (int ch = 0; ch < 3; ++ch) o.c[ch][i] = clamp01(b.c[ch][i] + spot * 0.6);
        }
        break;
    }
    case Underpainting: {
        Img k;
        kuwahara(in, k, int(p(0) / 6 + 1));
        gaussImg(k, p(0) * 0.4);
        applyTexture(k, int(p(2)), p(3), p(4) * (0.3 + p(1) / 40.0), int(p(5)), p(6) > 0.5);
        for (int ch = 0; ch < 3; ++ch) o.c[ch] = k.c[ch];
        break;
    }
    case Watercolor: {
        Img k;
        kuwahara(in, k, int(1 + (14 - p(0)) / 4));
        const Plane g = gradMag(lumOf(k));
        const double sh = p(1) / 10.0, tex = p(2) * 0.03;
        for (size_t i = 0; i < N; ++i) {
            const Rgb col = px(k, i);
            const float l = 0.299f * col.r + 0.587f * col.g + 0.114f * col.b;
            const double n = (hash01(X(i), Y(i), c.seed) - 0.5) * tex;
            const double dark = g.v[i] * (2.0 + sh * 6.0) + sh * 0.15 * (1 - l);
            const Rgb sat = {l + (col.r - l) * 1.25f, l + (col.g - l) * 1.25f, l + (col.b - l) * 1.25f};
            put(o, i, {float(sat.r - dark + n), float(sat.g - dark + n), float(sat.b - dark + n)});
        }
        break;
    }
    // ---------------------------------------------------------------- Brush Strokes
    case AccentedEdges: {
        Plane b = L;
        gauss(b, p(2) * 0.3);
        Plane g = gradMag(b);
        boxBlur(g, int(p(0) / 2));
        const double br = p(1) / 50.0;
        for (size_t i = 0; i < N; ++i) {
            const float e = clamp01(g.v[i] * 8.0);
            const float target = float(br);
            for (int ch = 0; ch < 3; ++ch) o.c[ch][i] = lerpf(in.c[ch][i], target, e * float(std::abs(br - 0.5) * 2 + 0.3));
        }
        break;
    }
    case AngledStrokes: {
        const int len = int(p(1));
        Img a = dirBlurImg(in, 45, len), b = dirBlurImg(in, -45, len);
        const double bal = p(0) / 100.0;
        for (size_t i = 0; i < N; ++i) {
            const float t = smooth(bal - 0.1, bal + 0.1, L.v[i]);
            for (int ch = 0; ch < 3; ++ch) o.c[ch][i] = lerpf(b.c[ch][i], a.c[ch][i], t);
        }
        unsharp(o, 1.0, p(2) / 5.0);
        break;
    }
    case Crosshatch: {
        const int len = int(p(0));
        const Plane h1 = strokes(in, 45, len, c.seed), h2 = strokes(in, -45, len, c.seed + 5);
        const double st = p(2) * 0.12;
        for (size_t i = 0; i < N; ++i) {
            const double hatch = (h1.v[i] + h2.v[i] - 1.0) * st;
            for (int ch = 0; ch < 3; ++ch) o.c[ch][i] = clamp01(in.c[ch][i] + hatch);
        }
        unsharp(o, 1.0, p(1) / 10.0);
        break;
    }
    case DarkStrokes: {
        const Plane s1 = strokes(in, 45, 6, c.seed), s2 = strokes(in, -45, 14, c.seed + 3);
        const double bal = p(0) / 10.0, bl = p(1) / 10.0, wh = p(2) / 10.0;
        for (size_t i = 0; i < N; ++i) {
            const double l = L.v[i];
            const bool dark = l < 0.3 + bal * 0.4;
            for (int ch = 0; ch < 3; ++ch) {
                const double v0 = in.c[ch][i];
                o.c[ch][i] = dark ? clamp01(v0 * (1 - bl * 0.7) - (s1.v[i] - 0.5) * 0.2) : clamp01(v0 + (1 - v0) * wh * 0.6 + (s2.v[i] - 0.5) * 0.15);
            }
        }
        break;
    }
    case InkOutlines: {
        Img s = dirBlurImg(in, 45, int(p(0)) + 1);
        const Plane g = gradMag(L);
        const double dk = p(1) / 50.0, lt = p(2) / 50.0;
        for (size_t i = 0; i < N; ++i) {
            const double ink = clamp01(g.v[i] * 6.0) * (0.5 + dk);
            for (int ch = 0; ch < 3; ++ch) {
                double v0 = s.c[ch][i];
                v0 = v0 < 0.5 ? v0 * (1 - dk * 0.8) : v0 + (1 - v0) * lt * 0.8;
                o.c[ch][i] = clamp01(v0 * (1 - ink));
            }
        }
        break;
    }
    case Spatter: case SprayedStrokes: {
        const double r = f == Spatter ? p(0) : p(1);
        Plane dx(in.w, in.h), dy(in.w, in.h);
        const double ang = f == SprayedStrokes ? directionAngle(int(p(2))) * kPi / 180.0 : 0.0;
        for (size_t i = 0; i < N; ++i) {
            const double a = hash01(X(i), Y(i), c.seed) * 2 * kPi, m = hash01(X(i), Y(i), c.seed + 9) * r;
            dx.v[i] = float(std::cos(a) * m);
            dy.v[i] = float(std::sin(a) * m);
        }
        Img d = in;
        displace(in, d, dx, dy);
        if (f == Spatter) gaussImg(d, p(1) * 0.3);
        else d = dirBlurImg(d, ang * 180.0 / kPi, int(p(0)) + 1);
        for (int ch = 0; ch < 3; ++ch) o.c[ch] = d.c[ch];
        break;
    }
    case SumiE: {
        Img k;
        kuwahara(in, k, int(p(0) / 4 + 1));
        Plane ink(in.w, in.h);
        for (size_t i = 0; i < N; ++i) ink.v[i] = 1 - L.v[i];
        gauss(ink, p(0) * 0.5);
        const double con = p(2) / 40.0, pr = p(1) / 15.0;
        for (size_t i = 0; i < N; ++i) {
            const double d = clamp01((ink.v[i] - 0.4) * (1.5 + con * 3)) * (0.5 + pr);
            for (int ch = 0; ch < 3; ++ch) o.c[ch][i] = clamp01(k.c[ch][i] * (1 - d));
        }
        break;
    }
    // ---------------------------------------------------------------- Distort
    case DiffuseGlow: {
        const double grain = p(0) / 10.0, glow = p(1) / 20.0, clear = p(2) / 20.0;
        for (size_t i = 0; i < N; ++i) {
            const double l = L.v[i];
            const double g = smooth(clear * 0.9, 1.0, l) * glow;
            const bool dot = hash01(X(i), Y(i), c.seed) < grain * 0.35 * g;
            const float t = clamp01(dot ? g + 0.5 : g);
            put(o, i, mixc(px(in, i), c.bg, t));
        }
        break;
    }
    case Glass: {
        const int type = int(p(2));
        const double scale = p(3) / 100.0;
        const bool inv = p(4) > 0.5;
        Plane hgt(in.w, in.h);
        for (size_t i = 0; i < N; ++i) {
            const double x = X(i) / scale, y = Y(i) / scale;
            double v;
            switch (type) {
            case 0: { const double s = 16; v = 0.5 + 0.5 * std::sin((x - std::floor(x / s) * s) / s * kPi) * std::sin((y - std::floor(y / s) * s) / s * kPi); break; }
            case 1: v = textureHeight(2, x, y, 1.0); break;
            case 2: v = fbm(x, y, 3, c.seed, 2); break;
            default: { const double s = 10; const double fx = x - std::floor(x / s) * s - s / 2, fy = y - std::floor(y / s) * s - s / 2;
                       v = std::max(0.0, 1.0 - (fx * fx + fy * fy) / (s * s / 4)); break; }
            }
            hgt.v[i] = float(inv ? 1 - v : v);
        }
        gauss(hgt, p(1) * 0.5);
        Plane gx, gy;
        gradMag(hgt, &gx, &gy);
        const double amt = p(0) * 3.0;
        for (size_t i = 0; i < N; ++i) { gx.v[i] *= float(amt); gy.v[i] *= float(amt); }
        displace(in, o, gx, gy);
        break;
    }
    case OceanRipple: {
        const double s = p(0) * 3 + 2, m = p(1) * 0.75;
        Plane dx(in.w, in.h), dy(in.w, in.h);
        for (size_t i = 0; i < N; ++i) {
            dx.v[i] = float((vnoise(X(i), Y(i), s, c.seed) - 0.5) * 2 * m);
            dy.v[i] = float((vnoise(X(i), Y(i), s, c.seed + 7) - 0.5) * 2 * m);
        }
        displace(in, o, dx, dy);
        break;
    }
    // ---------------------------------------------------------------- Sketch (foreground = ink, background = paper)
    case BasRelief: case Plaster: {
        Plane hgt = L;
        if (f == Plaster) {
            const double bal = p(0) / 50.0;
            for (float &x : hgt.v) x = smooth(bal - 0.15, bal + 0.15, x);
        }
        gauss(hgt, p(1) * 0.5);
        const double relief = f == BasRelief ? p(0) * 1.5 : 10.0;
        const Plane s = shadeOf(hgt, int(p(2)), relief);
        for (size_t i = 0; i < N; ++i) put(o, i, mixc(c.fg, c.bg, clamp01(0.5 + (s.v[i] - 1.0) * 2.5 + (f == Plaster ? (hgt.v[i] - 0.5) * 0.3 : 0.0))));
        break;
    }
    case ChalkCharcoal: {
        const Plane ch = strokes(in, 45, 8, c.seed), ck = strokes(in, -45, 8, c.seed + 2);
        const double ca = p(0) / 20.0, ka = p(1) / 20.0, pr = p(2) / 5.0;
        const Rgb grey = mixc(c.fg, c.bg, 0.5f);
        for (size_t i = 0; i < N; ++i) {
            const double l = L.v[i];
            const float coal = clamp01((ca * 0.8 + 0.2 - l) * 3.0 + (ch.v[i] - 0.5) * (0.6 + pr));
            const float chalk = clamp01((l - (1 - ka * 0.8 - 0.2)) * 3.0 + (ck.v[i] - 0.5) * (0.6 + pr));
            Rgb col = mixc(grey, c.fg, coal);
            col = mixc(col, c.bg, chalk);
            put(o, i, col);
        }
        break;
    }
    case Charcoal: {
        const Plane st = strokes(in, 45, int(p(0)) * 3 + 3, c.seed);
        const Plane g = gradMag(L);
        const double bal = p(2) / 100.0, det = p(1) / 5.0;
        Plane ink(in.w, in.h);
        for (size_t i = 0; i < N; ++i)
            ink.v[i] = clamp01((bal - L.v[i]) * 3.0 + 0.5 + (st.v[i] - 0.5) * 0.9 + g.v[i] * det * 4.0);
        inkOnPaper(o, ink, c);
        break;
    }
    case Chrome: {
        Plane hgt = L;
        gauss(hgt, p(1) * 0.6 + 0.5);
        const double freq = 1.5 + p(0) * 0.4;
        for (size_t i = 0; i < N; ++i) {
            const float v = clamp01(0.5 + 0.5 * std::sin(hgt.v[i] * kPi * freq * 2));
            put(o, i, {v, v, v});
        }
        break;
    }
    case ConteCrayon: {
        const double fl = p(0) / 15.0, bl = p(1) / 15.0;
        const Rgb mid = mixc(c.fg, c.bg, 0.5f);
        for (size_t i = 0; i < N; ++i) {
            const double l = L.v[i];
            Rgb col = mixc(mid, c.fg, clamp01((0.5 - l) * 2 * fl * 1.6));
            col = mixc(col, c.bg, clamp01((l - 0.5) * 2 * bl * 1.6));
            put(o, i, col);
        }
        applyTexture(o, int(p(2)), p(3), p(4), int(p(5)), p(6) > 0.5);
        break;
    }
    case GraphicPen: {
        const Plane st = strokes(in, directionAngle(int(p(2))), int(p(0)) * 2, c.seed);
        const double bal = p(1) / 100.0;
        Plane ink(in.w, in.h);
        for (size_t i = 0; i < N; ++i) ink.v[i] = (L.v[i] + (st.v[i] - 0.5) * 0.8) < bal ? 1.f : 0.f;
        inkOnPaper(o, ink, c);
        break;
    }
    case HalftonePattern: {
        const double size = 2 + p(0) * 1.5, con = 1.0 + p(1) / 5.0;
        const int type = int(p(2));
        const double cx = 0, cy = 0;
        Q_UNUSED(cx); Q_UNUSED(cy);
        Plane ink(in.w, in.h);
        for (size_t i = 0; i < N; ++i) {
            const double x = X(i), y = Y(i);
            double pat;
            if (type == 0) pat = 0.5 + 0.5 * std::sin(std::hypot(x, y) / size * kPi);
            else if (type == 2) pat = 0.5 + 0.5 * std::sin(y / size * kPi);
            else pat = 0.25 * (2 + std::sin(x / size * kPi) + std::sin(y / size * kPi));
            ink.v[i] = clamp01(0.5 + ((pat - 0.5) - (L.v[i] - 0.5)) * con);
        }
        inkOnPaper(o, ink, c);
        break;
    }
    case NotePaper: {
        const double bal = p(0) / 50.0, gr = p(1) / 20.0, rel = p(2);
        Plane hgt(in.w, in.h);
        for (size_t i = 0; i < N; ++i) hgt.v[i] = L.v[i] < bal ? 1.f : 0.f;
        gauss(hgt, 1.0);
        const Plane s = shadeOf(hgt, 3, rel * 0.6);
        for (size_t i = 0; i < N; ++i) {
            const double n = (hash01(X(i), Y(i), c.seed) - 0.5) * gr * 0.25;
            Rgb col = mixc(c.bg, mixc(c.fg, c.bg, 0.6f), hgt.v[i]);
            const float k = float(s.v[i] + n);
            put(o, i, {col.r * k, col.g * k, col.b * k});
        }
        break;
    }
    case Photocopy: {
        Plane b = L;
        gauss(b, p(0) * 0.5);
        Plane ink(in.w, in.h);
        const double dk = p(1) / 50.0;
        for (size_t i = 0; i < N; ++i) ink.v[i] = clamp01((b.v[i] - L.v[i]) * (6 + dk * 30) + (L.v[i] < 0.15 ? dk : 0.0));
        inkOnPaper(o, ink, c);
        break;
    }
    case Reticulation: {
        Plane n(in.w, in.h);
        for (size_t i = 0; i < N; ++i) n.v[i] = hash01(X(i), Y(i), c.seed);
        gauss(n, 1.0);
        const double den = p(0) / 50.0, fl = p(1) / 50.0, bl = p(2) / 50.0;
        Plane ink(in.w, in.h);
        for (size_t i = 0; i < N; ++i) {
            const double clump = (n.v[i] - 0.5) * (2 + den * 8);
            const double t = clamp01((0.5 - L.v[i]) * 2 + clump);
            ink.v[i] = float(bl + (fl - bl) * t + (1 - fl) * (t > 0.75 ? 1 : 0) * 0.5);
        }
        inkOnPaper(o, ink, c);
        break;
    }
    case Stamp: {
        Plane b = L;
        gauss(b, p(1) * 0.3);
        const double bal = p(0) / 50.0;
        Plane ink(in.w, in.h);
        for (size_t i = 0; i < N; ++i) ink.v[i] = smooth(bal + 0.02, bal - 0.02, b.v[i]);
        inkOnPaper(o, ink, c);
        break;
    }
    case TornEdges: {
        Plane b = L;
        gauss(b, p(1) * 0.2);
        const double bal = p(0) / 50.0, con = p(2) / 25.0;
        Plane ink(in.w, in.h);
        for (size_t i = 0; i < N; ++i) {
            const double j = (fbm(X(i), Y(i), 3, c.seed, 2) - 0.5) * 0.25;
            ink.v[i] = smooth(bal + 0.05 / (con + 0.2), bal - 0.05 / (con + 0.2), b.v[i] + j);
        }
        inkOnPaper(o, ink, c);
        break;
    }
    case WaterPaper: {
        const int len = int(p(0));
        const Plane fib = strokes(in, 90, len, c.seed);
        const Plane fib2 = strokes(in, 0, len / 2 + 2, c.seed + 4);
        Img s = dirBlurImg(in, 90, std::max(1, len / 5));
        const double br = (p(1) - 50) / 100.0, con = p(2) / 50.0;
        for (size_t i = 0; i < N; ++i) {
            const double t = (fib.v[i] + fib2.v[i] - 1.0) * 0.12;
            for (int ch = 0; ch < 3; ++ch) o.c[ch][i] = clamp01((s.c[ch][i] - 0.5) * con + 0.5 + br + t);
        }
        break;
    }
    // ---------------------------------------------------------------- Stylize
    case GlowingEdges: {
        Img b = in;
        gaussImg(b, p(2) * 0.3);
        const double br = p(1) / 6.0;
        for (int ch = 0; ch < 3; ++ch) {
            Plane g = gradMag(channel(b, ch));
            boxBlur(g, int(p(0) / 2));
            for (size_t i = 0; i < N; ++i) o.c[ch][i] = clamp01(g.v[i] * 6.0 * br);
        }
        break;
    }
    // ---------------------------------------------------------------- Texture
    case Craquelure: {
        const double sp = p(0) + 2, dp = p(1) / 10.0, br = p(2) / 10.0;
        Plane hgt(in.w, in.h);
        for (size_t i = 0; i < N; ++i) {
            const CellHit h = cellAt(X(i), Y(i), sp, c.seed);
            hgt.v[i] = smooth(0.0, 1.5 + dp, h.d2 - h.d1);
        }
        const Plane s = shadeOf(hgt, 3, 1.5 + dp * 3);
        for (size_t i = 0; i < N; ++i) {
            const float k = float(s.v[i] * (0.75 + 0.25 * hgt.v[i]) * (0.8 + br * 0.3));
            for (int ch = 0; ch < 3; ++ch) o.c[ch][i] = clamp01(in.c[ch][i] * k);
        }
        break;
    }
    case Grain: {
        const double in_ = p(0) / 100.0, con = 0.5 + p(1) / 100.0;
        const int type = int(p(2));
        for (size_t i = 0; i < N; ++i) {
            const int x = X(i), y = Y(i);
            double n = hash01(x, y, c.seed) - 0.5;
            bool mono = true;
            switch (type) {
            case 1: n = vnoise(x, y, 1.5, c.seed) - 0.5; break;
            case 2: n = hash01(x, y, c.seed) > 0.96 ? (hash01(x, y, c.seed + 1) - 0.5) * 2 : 0; break;
            case 3: n = (fbm(x, y, 4, c.seed, 2) - 0.5) * 1.4; break;
            case 4: n = (n > 0 ? 0.5 : -0.5); break;
            case 5: n = vnoise(x, y, 3, c.seed) - 0.5; mono = false; break;
            case 6: n = hash01(x, y, c.seed) > 0.85 - in_ * 0.3 ? -0.6 : 0.0; break;
            case 7: n = hash01(0, y, c.seed) - 0.5; break;
            case 8: n = hash01(x, 0, c.seed) - 0.5; break;
            case 9: n = hash01(x, y, c.seed) > 0.9 ? 0.5 : (hash01(x, y, c.seed) < 0.1 ? -0.5 : 0); break;
            default: mono = false; break;
            }
            for (int ch = 0; ch < 3; ++ch) {
                const double nn = mono ? n : (type == 5 ? vnoise(x, y, 3, c.seed + ch * 31u) - 0.5 : hash01(x, y, c.seed + ch * 17u) - 0.5);
                o.c[ch][i] = clamp01((in.c[ch][i] - 0.5) * con + 0.5 + nn * in_ * 0.8);
            }
        }
        break;
    }
    case MosaicTiles: {
        const double size = p(0) + 2, grout = p(1), lighten = p(2) / 10.0;
        Plane hgt(in.w, in.h);
        Plane isGrout(in.w, in.h);
        for (size_t i = 0; i < N; ++i) {
            const CellHit h = cellAt(X(i), Y(i), size, c.seed, 0.35);
            const double edge = (h.d2 - h.d1) * 0.5;
            hgt.v[i] = smooth(grout * 0.5, grout * 0.5 + 2, edge);
            isGrout.v[i] = edge < grout * 0.5 ? 1.f : 0.f;
        }
        const Plane s = shadeOf(hgt, 3, 1.5);
        for (size_t i = 0; i < N; ++i)
            for (int ch = 0; ch < 3; ++ch) {
                const double base = in.c[ch][i] * s.v[i];
                o.c[ch][i] = clamp01(isGrout.v[i] > 0.5 ? base * 0.6 + lighten * 0.4 : base);
            }
        break;
    }
    case Patchwork: {
        const int sq = int((p(0) + 1) * 4);
        Img b = in;
        gaussImg(b, 1.0);
        Plane hgt(in.w, in.h);
        for (int y = 0; y < in.h; ++y) {
            for (int x = 0; x < in.w; ++x) {
                const int X0 = in.ox + x, Y0 = in.oy + y;
                const int ci = int(std::floor(double(X0) / sq)), cj = int(std::floor(double(Y0) / sq));
                const int sx = qBound(0, ci * sq + sq / 2 - in.ox, in.w - 1), sy = qBound(0, cj * sq + sq / 2 - in.oy, in.h - 1);
                const size_t i = size_t(y) * in.w + x, si = size_t(sy) * in.w + sx;
                for (int ch = 0; ch < 3; ++ch) o.c[ch][i] = b.c[ch][si];
                const int fx = X0 - ci * sq, fy = Y0 - cj * sq;
                const double edge = std::min({fx, sq - 1 - fx, fy, sq - 1 - fy});
                hgt.v[i] = float(smooth(0, 2, edge) * (0.5 + 0.5 * hash01(ci, cj, c.seed)));
            }
        }
        const Plane s = shadeOf(hgt, 3, p(1) * 0.4);
        for (size_t i = 0; i < N; ++i) for (int ch = 0; ch < 3; ++ch) o.c[ch][i] = clamp01(o.c[ch][i] * s.v[i]);
        break;
    }
    case StainedGlass: {
        const double cell = p(0) * 2 + 2, bd = p(1) * 0.5, light = p(2) / 10.0;
        Img b = in;
        gaussImg(b, 1.5);
        for (size_t i = 0; i < N; ++i) {
            const CellHit h = cellAt(X(i), Y(i), cell, c.seed);
            if ((h.d2 - h.d1) * 0.5 < bd) { put(o, i, c.fg); continue; }
            const int sx = qBound(0, int(h.sx) - in.ox, in.w - 1), sy = qBound(0, int(h.sy) - in.oy, in.h - 1);
            const size_t si = size_t(sy) * in.w + sx;
            const double glow = light * 0.4 * std::max(0.0, 1.0 - h.d1 / (cell * 0.6));
            put(o, i, {float(b.c[0][si] + glow), float(b.c[1][si] + glow), float(b.c[2][si] + glow)});
        }
        break;
    }
    case Texturizer:
        applyTexture(o, int(p(0)), p(1), p(2), int(p(3)), p(4) > 0.5);
        break;
    }
}

} // namespace IsArt
