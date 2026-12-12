/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef IS_GALLERY_KERNELS_H
#define IS_GALLERY_KERNELS_H

#include "IsBlurKernels.h"
#include "IsPlanes.h"

#include <cmath>
#include <utility>
#include <vector>

/**
 * Blur Gallery engine (Field, Iris, Tilt-Shift, Path, Spin) without Krita
 * types, so tools/filter-bench can check and time it.
 *
 * Speed: every blur reads a mip pyramid of the image (2 x 2 box steps,
 * about a third of the pixel count in all). Field / Iris / Tilt-Shift give
 * each pixel a blur radius and mix the two pyramid levels round it with a
 * cubic B-spline (smooth, Gaussian-like), so the cost per pixel is the same
 * for a 2 px and a 500 px blur. Spin and Path walk at most ~40 taps along
 * the arc / path on the level that keeps the taps about a pixel apart.
 *
 * All positions and sizes are in pixels of the device (already scaled to
 * the level of detail by the caller), in absolute image coordinates.
 */
namespace IsGallery {

constexpr double kPi = 3.14159265358979323846;

struct Pin { double x, y, blur; };
struct Iris { double cx, cy, rx, ry, angle, feather, blur; };   // angle in degrees, feather 0..1 of radius
struct Tilt { double cx, cy, angle, focus, fade, blur; };        // focus/fade: half widths
struct Spin { double cx, cy, rx, ry, angle, feather, blurAngle; };
struct Path { std::vector<std::pair<double, double>> pts; double speed; double taper; };

struct Params {
    std::vector<Pin> pins;
    std::vector<Iris> irises;
    std::vector<Tilt> tilts;
    std::vector<Spin> spins;
    std::vector<Path> paths;
    bool centered = true;      //!< Path: blur both ways along the path
    double focus = 1.0;        //!< 0..1: sharpness kept in the Iris / Tilt-Shift focus areas
    double bokeh = 0.0;        //!< Light Bokeh 0..1
    double bokehColor = 0.0;   //!< Bokeh Color 0..1
    double lightLo = 191 / 255.0, lightHi = 1.0;
    double noise = 0.0;        //!< Noise amount 0..1
    bool gaussianNoise = false;
    bool monoNoise = false;
    quint32 seed = 1;
    double diag = 0.0;         //!< canvas diagonal (path field falloff); 0 = from the input size
};

// ------------------------------------------------------------------ buffers

struct Img16 {   // premultiplied B G R A, interleaved
    int w = 0, h = 0;
    std::vector<quint16> d;
    void resize(int W, int H) { w = W; h = H; d.assign(size_t(W) * H * 4, 0); }
    const quint16 *px(int x, int y) const { return &d[(size_t(y) * w + x) * 4]; }
};

struct ImgF {    // premultiplied B G R A, interleaved, may exceed 1.0 (bokeh)
    int w = 0, h = 0;
    std::vector<float> d;
    void resize(int W, int H) { w = W; h = H; d.assign(size_t(W) * H * 4, 0.f); }
};

inline double smooth01(double t)
{
    t = t <= 0 ? 0 : t >= 1 ? 1 : t;
    return t * t * (3 - 2 * t);
}

inline quint32 mix32(quint32 h)
{
    h ^= h >> 16; h *= 0x7FEB352Du; h ^= h >> 15; h *= 0x846CA68Bu; h ^= h >> 16;
    return h;
}

/// premultiplied interleaved copy of \p in
inline void toPremult(const IsPlanes &in, Img16 &o)
{
    o.resize(in.w, in.h);
    isParallelFor(in.h, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            quint16 *d = &o.d[size_t(y) * in.w * 4];
            const size_t r = size_t(y) * in.w;
            for (int x = 0; x < in.w; ++x) {
                const quint32 a = in.c[3][r + x];
                for (int c = 0; c < 3; ++c) d[x * 4 + c] = quint16((quint32(in.c[c][r + x]) * a + 32767) / 65535);
                d[x * 4 + 3] = quint16(a);
            }
        }
    }, 32);
}

/// mip pyramid: levels[k] is the image shrunk by 2^(k+1). \p bokeh brightens lights first.
inline void buildPyramid(const Img16 &src, std::vector<ImgF> &levels, int maxLevels,
                         double bokeh, double bokehColor, double lo, double hi)
{
    levels.clear();
    if (src.w < 2 && src.h < 2) return;
    const bool boost = bokeh > 0.001;
    const double rampW = std::max(0.02, (hi - lo) * 0.3);
    auto load = [&](const quint16 *p, float out[4]) {
        const double a = p[3];
        double b = p[0], g = p[1], r = p[2];
        if (boost && a > 0) {
            const double L = (0.114 * b + 0.587 * g + 0.299 * r) / a;
            const double wgt = L > hi + 0.002 ? 0.0 : smooth01((L - lo) / rampW);
            if (wgt > 0) {
                const double La = L * a;
                const double sat = 1.0 + bokehColor * 2.0 * wgt;
                const double k = 1.0 + bokeh * 4.0 * wgt;
                b = (La + (b - La) * sat) * k;
                g = (La + (g - La) * sat) * k;
                r = (La + (r - La) * sat) * k;
            }
        }
        out[0] = float(b); out[1] = float(g); out[2] = float(r); out[3] = float(a);
    };
    // level 0 (half size) straight from the 16-bit source
    {
        ImgF l0;
        l0.resize(std::max(1, (src.w + 1) / 2), std::max(1, (src.h + 1) / 2));
        isParallelFor(l0.h, [&](int y0, int y1) {
            float a[4], b[4], c[4], e[4];
            for (int y = y0; y < y1; ++y) {
                const int sy0 = std::min(2 * y, src.h - 1), sy1 = std::min(2 * y + 1, src.h - 1);
                for (int x = 0; x < l0.w; ++x) {
                    const int sx0 = std::min(2 * x, src.w - 1), sx1 = std::min(2 * x + 1, src.w - 1);
                    load(src.px(sx0, sy0), a); load(src.px(sx1, sy0), b);
                    load(src.px(sx0, sy1), c); load(src.px(sx1, sy1), e);
                    float *o = &l0.d[(size_t(y) * l0.w + x) * 4];
                    for (int k = 0; k < 4; ++k) o[k] = 0.25f * (a[k] + b[k] + c[k] + e[k]);
                }
            }
        }, 16);
        levels.push_back(std::move(l0));
    }
    while (int(levels.size()) < maxLevels) {
        const ImgF &s = levels.back();
        if (s.w <= 2 && s.h <= 2) break;
        ImgF n;
        n.resize(std::max(1, (s.w + 1) / 2), std::max(1, (s.h + 1) / 2));
        isParallelFor(n.h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                const int sy0 = std::min(2 * y, s.h - 1), sy1 = std::min(2 * y + 1, s.h - 1);
                for (int x = 0; x < n.w; ++x) {
                    const int sx0 = std::min(2 * x, s.w - 1), sx1 = std::min(2 * x + 1, s.w - 1);
                    const float *a = &s.d[(size_t(sy0) * s.w + sx0) * 4], *b = &s.d[(size_t(sy0) * s.w + sx1) * 4];
                    const float *c = &s.d[(size_t(sy1) * s.w + sx0) * 4], *e = &s.d[(size_t(sy1) * s.w + sx1) * 4];
                    float *o = &n.d[(size_t(y) * n.w + x) * 4];
                    for (int k = 0; k < 4; ++k) o[k] = 0.25f * (a[k] + b[k] + c[k] + e[k]);
                }
            }
        }, 16);
        levels.push_back(std::move(n));
    }
}

/// cubic B-spline sample (smooth, no ringing) of a pyramid level at level coords (u, v)
inline void sampleSpline(const ImgF &L, double u, double v, double acc[4], double weight)
{
    const int ix = int(std::floor(u)), iy = int(std::floor(v));
    const double tx = u - ix, ty = v - iy;
    auto wts = [](double t, double w[4]) {
        const double t2 = t * t, t3 = t2 * t;
        w[0] = (1 - t) * (1 - t) * (1 - t) / 6.0;
        w[1] = (3 * t3 - 6 * t2 + 4) / 6.0;
        w[2] = (-3 * t3 + 3 * t2 + 3 * t + 1) / 6.0;
        w[3] = t3 / 6.0;
    };
    double wx[4], wy[4];
    wts(tx, wx); wts(ty, wy);
    int xs[4];
    for (int i = 0; i < 4; ++i) xs[i] = qBound(0, ix - 1 + i, L.w - 1);
    for (int j = 0; j < 4; ++j) {
        const int yy = qBound(0, iy - 1 + j, L.h - 1);
        const float *row = &L.d[size_t(yy) * L.w * 4];
        double r[4] = {0, 0, 0, 0};
        for (int i = 0; i < 4; ++i) {
            const float *p = row + xs[i] * 4;
            r[0] += wx[i] * p[0]; r[1] += wx[i] * p[1]; r[2] += wx[i] * p[2]; r[3] += wx[i] * p[3];
        }
        const double k = wy[j] * weight;
        acc[0] += k * r[0]; acc[1] += k * r[1]; acc[2] += k * r[2]; acc[3] += k * r[3];
    }
}

/// bilinear sample: level -1 = the 16-bit source, else pyramid level (coords of that level)
inline void sampleLinear(const Img16 &src, const std::vector<ImgF> &levels, int level, double u, double v, float acc[4])
{
    const int w = level < 0 ? src.w : levels[size_t(level)].w;
    const int h = level < 0 ? src.h : levels[size_t(level)].h;
    const float fu = float(u < 0 ? 0 : u > w - 1 ? w - 1 : u);
    const float fv = float(v < 0 ? 0 : v > h - 1 ? h - 1 : v);
    const int x0 = int(fu), y0 = int(fv);
    const int x1 = std::min(x0 + 1, w - 1), y1 = std::min(y0 + 1, h - 1);
    const float tx = fu - x0, ty = fv - y0;
    const float w00 = (1 - tx) * (1 - ty), w10 = tx * (1 - ty), w01 = (1 - tx) * ty, w11 = tx * ty;
    const size_t i00 = (size_t(y0) * w + x0) * 4, i10 = (size_t(y0) * w + x1) * 4;
    const size_t i01 = (size_t(y1) * w + x0) * 4, i11 = (size_t(y1) * w + x1) * 4;
    if (level < 0) {
        const quint16 *d = src.d.data();
        for (int c = 0; c < 4; ++c) acc[c] += w00 * d[i00 + c] + w10 * d[i10 + c] + w01 * d[i01 + c] + w11 * d[i11 + c];
    } else {
        const float *d = levels[size_t(level)].d.data();
        for (int c = 0; c < 4; ++c) acc[c] += w00 * d[i00 + c] + w10 * d[i10 + c] + w01 * d[i01 + c] + w11 * d[i11 + c];
    }
}

/// level to read for taps \p spacing source pixels apart (-1 = source)
inline int levelFor(double spacing, int count)
{
    int k = -1;
    double s = 1.0;
    while (k + 1 < count && spacing >= 2.0 * s) { ++k; s *= 2.0; }
    return k;
}

/// source coords -> coords of \p level
inline double toLevel(double v, int level)
{
    if (level < 0) return v;
    const double s = double(1 << (level + 1));
    return (v + 0.5) / s - 0.5;
}

// ------------------------------------------------------------------ geometry

/// 0 inside feather .. 1 at the ellipse edge and outside
inline double ellipseRamp(double x, double y, double cx, double cy, double rx, double ry, double angleDeg, double feather)
{
    const double a = angleDeg * kPi / 180.0;
    const double ca = std::cos(a), sa = std::sin(a);
    const double dx = x - cx, dy = y - cy;
    const double lx = (dx * ca + dy * sa) / std::max(0.5, rx);
    const double ly = (-dx * sa + dy * ca) / std::max(0.5, ry);
    const double q = std::sqrt(lx * lx + ly * ly);
    if (q <= feather) return 0.0;
    if (q >= 1.0) return 1.0;
    return smooth01((q - feather) / std::max(1e-6, 1.0 - feather));
}

/// blur radius (px) of Field / Iris / Tilt-Shift at (x, y); -1 if none of them is on
inline double radiusAt(const Params &p, double x, double y)
{
    double r = -1;
    if (!p.pins.empty()) {
        if (p.pins.size() == 1) r = p.pins[0].blur;
        else {
            double sw = 0, sb = 0;
            for (const Pin &pin : p.pins) {
                const double d2 = (x - pin.x) * (x - pin.x) + (y - pin.y) * (y - pin.y);
                const double w = 1.0 / (d2 + 1.0);
                sw += w; sb += w * pin.blur;
            }
            r = sb / sw;
        }
    }
    const double keep = 1.0 - p.focus;
    if (!p.irises.empty()) {
        double m = 1e30;
        for (const Iris &i : p.irises) {
            const double v = ellipseRamp(x, y, i.cx, i.cy, i.rx, i.ry, i.angle, i.feather);
            m = std::min(m, i.blur * (keep + (1 - keep) * v));
        }
        r = std::max(r, m);
    }
    if (!p.tilts.empty()) {
        double m = 1e30;
        for (const Tilt &t : p.tilts) {
            const double a = t.angle * kPi / 180.0;
            const double d = std::abs(-(x - t.cx) * std::sin(a) + (y - t.cy) * std::cos(a));
            const double v = d <= t.focus ? 0.0 : smooth01((d - t.focus) / std::max(1.0, t.fade));
            m = std::min(m, t.blur * (keep + (1 - keep) * v));
        }
        r = std::max(r, m);
    }
    return r;
}

// ------------------------------------------------------------------ Spin

/**
 * Fills \p dst (the box x0..x1, y0..y1 of \p cur) with smears along lines or
 * arcs. A smear of L px has no detail finer than ~L / 24 along it and its taps
 * already read a level that coarse, so long smears are worked out on a grid
 * 2^j times coarser (j ~ log2(L / 64)) and scaled up; short ones per pixel.
 * lenAt(px, py): smear length at a local pixel centre (< 1 = untouched);
 * smear(px, py, acc): adds the premultiplied average there.
 */
template<class LenF, class SmearF>
inline void multiRes(const Img16 &cur, int x0, int y0, int x1, int y1, Img16 &dst, LenF lenAt, SmearF smear)
{
    const int w = x1 - x0, h = y1 - y0;
    dst.resize(w, h);
    auto gridOf = [](double len, int &j, double &t) {
        const double jf = len > 64.0 ? std::log2(len / 64.0) : 0.0;
        j = std::min(5, int(jf));
        t = j >= 5 ? 0.0 : jf - j;
    };
    bool used[7] = {false, false, false, false, false, false, false};
    for (int y = 0; y < h; y += 8) {
        for (int x = 0; x < w; x += 8) {
            int j; double t;
            gridOf(lenAt(x0 + x + 0.5, y0 + y + 0.5), j, t);
            used[j] = true;
            if (t > 0) used[j + 1] = true;
        }
    }
    // neighbours of a sampled cell can need the next grid too
    for (int j = 5; j >= 1; --j) if (used[j]) used[j + 1 > 5 ? 5 : j + 1] = true;
    std::vector<ImgF> grids(5);   // grids[j - 1]: smear every 2^j px (only those in use)
    for (int j = 1; j <= 5; ++j) {
        if (!used[j]) continue;
        ImgF &g = grids[size_t(j - 1)];
        const int sc = 1 << j;
        g.resize((w + sc - 1) / sc, (h + sc - 1) / sc);
        isParallelFor(g.h, [&](int b, int e) {
            for (int v = b; v < e; ++v) {
                for (int u = 0; u < g.w; ++u) {
                    float acc[4] = {0, 0, 0, 0};
                    const double px = x0 + (u + 0.5) * sc, py = y0 + (v + 0.5) * sc;
                    if (lenAt(px, py) < 1.0) sampleLinear(cur, grids, -1, px - 0.5, py - 0.5, acc);
                    else smear(px, py, acc);
                    std::copy_n(acc, 4, &g.d[(size_t(v) * g.w + u) * 4]);
                }
            }
        }, 4);
    }
    isParallelFor(h, [&](int b, int e) {
        for (int y = b; y < e; ++y) {
            for (int x = 0; x < w; ++x) {
                quint16 *o = &dst.d[(size_t(y) * w + x) * 4];
                const quint16 *src = cur.px(x0 + x, y0 + y);
                const double len = lenAt(x0 + x + 0.5, y0 + y + 0.5);
                if (len < 1.0) { std::copy_n(src, 4, o); continue; }
                int j; double t;
                gridOf(len, j, t);
                if (j > 0 && grids[size_t(j - 1)].d.empty()) { j = 0; t = 0; }
                if (t > 0 && grids[size_t(j)].d.empty()) t = 0;
                float lo[4] = {0, 0, 0, 0}, hi[4] = {0, 0, 0, 0};
                if (j == 0) smear(x0 + x + 0.5, y0 + y + 0.5, lo);
                else sampleLinear(cur, grids, j - 1, toLevel(x, j - 1), toLevel(y, j - 1), lo);
                if (t > 0) sampleLinear(cur, grids, j, toLevel(x, j), toLevel(y, j), hi);
                for (int c = 0; c < 4; ++c) o[c] = IsBlurKernels::clamp16((1 - t) * lo[c] + t * hi[c]);
            }
        }
    }, 8);
}


inline void spinBlur(Img16 &cur, int ox, int oy, const Spin &s)
{
    const double rad = s.blurAngle * kPi / 180.0;
    if (rad <= 0.0) return;
    const double R = std::max(s.rx, s.ry);
    const int x0 = std::max(0, int(std::floor(s.cx - R - ox))), x1 = std::min(cur.w, int(std::ceil(s.cx + R - ox)) + 1);
    const int y0 = std::max(0, int(std::floor(s.cy - R - oy))), y1 = std::min(cur.h, int(std::ceil(s.cy + R - oy)) + 1);
    if (x0 >= x1 || y0 >= y1) return;
    std::vector<ImgF> levels;
    buildPyramid(cur, levels, 6, 0, 0, 0, 1);
    const double a = s.angle * kPi / 180.0, ca = std::cos(a), sa = std::sin(a);
    const double rx = std::max(0.5, s.rx), ry = std::max(0.5, s.ry);
    const double cx = s.cx - ox, cy = s.cy - oy;   // local
    auto arcAt = [&](double px, double py, double &w) {
        w = 1.0 - ellipseRamp(px, py, cx, cy, rx, ry, s.angle, s.feather);
        return w <= 0.0 ? 0.0 : rad * w * std::sqrt((px - cx) * (px - cx) + (py - cy) * (py - cy));
    };
    auto lenAt = [&](double px, double py) { double w; const double l = arcAt(px, py, w); return l < 0.5 ? 0.0 : std::max(1.0, l); };
    auto smear = [&](double px0, double py0, float out[4]) {
        double w;
        const double arc = arcAt(px0, py0, w);
        const int lv = levelFor(arc / 40.0, int(levels.size()));
        const double sp = lv < 0 ? 1.0 : double(1 << (lv + 1));
        const int n = qBound(2, int(std::ceil(arc / sp)) + 1, 48);
        const double dx = px0 - cx, dy = py0 - cy;
        const double ux = (dx * ca + dy * sa) / rx, uy = (-dx * sa + dy * ca) / ry;
        float acc[4] = {0, 0, 0, 0};
        // rotate (ux, uy) step by step instead of calling cos/sin per tap
        const double dph = rad * w / n;
        const double cd = std::cos(dph), sd = std::sin(dph);
        const double ph0 = -0.5 * rad * w + 0.5 * dph;
        double qx = ux * std::cos(ph0) - uy * std::sin(ph0);
        double qy = ux * std::sin(ph0) + uy * std::cos(ph0);
        for (int i = 0; i < n; ++i) {
            const double vx = qx * rx, vy = qy * ry;
            const double nqx = qx * cd - qy * sd;
            qy = qx * sd + qy * cd;
            qx = nqx;
            const double px = cx + vx * ca - vy * sa - 0.5;
            const double py = cy + vx * sa + vy * ca - 0.5;
            sampleLinear(cur, levels, lv, toLevel(px, lv), toLevel(py, lv), acc);
        }
        for (int c = 0; c < 4; ++c) out[c] += acc[c] / n;
    };
    Img16 dst;
    multiRes(cur, x0, y0, x1, y1, dst, lenAt, smear);
    for (int y = y0; y < y1; ++y)
        std::copy_n(&dst.d[size_t(y - y0) * dst.w * 4], size_t(dst.w) * 4, &cur.d[(size_t(y) * cur.w + x0) * 4]);
}

// ------------------------------------------------------------------ Path

inline void pathBlur(Img16 &cur, int ox, int oy, const Params &p)
{
    if (p.paths.empty()) return;
    struct Seg { double ax, ay, bx, by, tx, ty, len, t0, t1, scale, taper; };
    std::vector<Seg> segs;
    for (const Path &path : p.paths) {
        if (path.pts.size() < 2) continue;
        double total = 0;
        for (size_t i = 1; i < path.pts.size(); ++i)
            total += std::hypot(path.pts[i].first - path.pts[i - 1].first, path.pts[i].second - path.pts[i - 1].second);
        if (total < 1) continue;
        const double length = total * path.speed * 0.25;
        double run = 0;
        for (size_t i = 1; i < path.pts.size(); ++i) {
            const auto &A = path.pts[i - 1], &B = path.pts[i];
            const double l = std::hypot(B.first - A.first, B.second - A.second);
            if (l < 1e-6) continue;
            segs.push_back({A.first, A.second, B.first, B.second, (B.first - A.first) / l, (B.second - A.second) / l,
                            l, run / total, (run + l) / total, length, qBound(0.0, path.taper, 1.0)});
            run += l;
        }
    }
    if (segs.empty()) return;
    // field on a coarse grid: direction (weighted tangents) and blur length
    const int g = 8;
    const int gw = cur.w / g + 2, gh = cur.h / g + 2;
    std::vector<float> fld(size_t(gw) * gh * 3);   // dir x, dir y, length
    const double diag = p.diag > 0 ? p.diag : std::hypot(cur.w, cur.h);
    const double soft2 = (0.03 * diag) * (0.03 * diag);
    isParallelFor(gh, [&](int b, int e) {
        for (int j = b; j < e; ++j) {
            for (int i = 0; i < gw; ++i) {
                const double X = ox + i * g, Y = oy + j * g;
                double sx = 0, sy = 0, sl = 0, sw = 0;
                for (const Seg &s : segs) {
                    const double t = qBound(0.0, ((X - s.ax) * s.tx + (Y - s.ay) * s.ty) / s.len, 1.0);
                    const double nx = s.ax + t * (s.bx - s.ax), ny = s.ay + t * (s.by - s.ay);
                    const double d2 = (X - nx) * (X - nx) + (Y - ny) * (Y - ny);
                    const double w = 1.0 / (d2 + soft2);
                    sx += w * s.tx; sy += w * s.ty; sw += w;
                    // taper: the blur fades towards the ends of the path
                    const double u = 2.0 * (s.t0 + t * (s.t1 - s.t0)) - 1.0;
                    sl += w * s.scale * (1.0 - s.taper * u * u);
                }
                const double n = std::hypot(sx, sy);
                const size_t k = size_t(j) * gw + i;
                fld[k * 3] = n > 1e-12 ? float(sx / n) : 0.f;
                fld[k * 3 + 1] = n > 1e-12 ? float(sy / n) : 0.f;
                fld[k * 3 + 2] = float(sl / sw);
            }
        }
    }, 4);
    auto field = [&](double x, double y, double &dx, double &dy, double &len) {
        const double gx = qBound(0.0, x / g, double(gw - 1) - 1e-6), gy = qBound(0.0, y / g, double(gh - 1) - 1e-6);
        const int i = int(gx), j = int(gy);
        const double tx = gx - i, ty = gy - j;
        const float *a = &fld[(size_t(j) * gw + i) * 3];
        const float *b = a + size_t(gw) * 3;
        const double w00 = (1 - tx) * (1 - ty), w10 = tx * (1 - ty), w01 = (1 - tx) * ty, w11 = tx * ty;
        dx = w00 * a[0] + w10 * a[3] + w01 * b[0] + w11 * b[3];
        dy = w00 * a[1] + w10 * a[4] + w01 * b[1] + w11 * b[4];
        len = w00 * a[2] + w10 * a[5] + w01 * b[2] + w11 * b[5];
        const double n2 = dx * dx + dy * dy;
        if (n2 > 1e-18) { const double inv = 1.0 / std::sqrt(n2); dx *= inv; dy *= inv; }
    };
    std::vector<ImgF> levels;
    buildPyramid(cur, levels, 7, 0, 0, 0, 1);

    // premultiplied average along the field line through (px, py) (local pixel-centre coords)
    auto smear = [&](double px0, double py0, float acc[4]) {
        double dx, dy, len;
        field(px0, py0, dx, dy, len);
        if (len < 1.0 || (dx == 0 && dy == 0)) {
            sampleLinear(cur, levels, -1, px0 - 0.5, py0 - 0.5, acc);
            return;
        }
        // ~24 taps on the level whose pixels are about one tap apart
        const int lv = levelFor(len / 24.0, int(levels.size()));
        const double sp = lv < 0 ? 1.0 : double(1 << (lv + 1));
        const int n = qBound(2, int(std::ceil(len / sp)) + 1, 26);
        const double step = len / n;
        float sum[4] = {0, 0, 0, 0};
        int taken = 0;
        // follow the field; the direction is looked up again every ~24 px
        const int refresh = std::max(1, int(24.0 / std::max(1e-3, step)));
        for (int dir = (p.centered ? -1 : 1); dir <= 1; dir += 2) {
            const int steps = p.centered ? n / 2 : n;
            double px = px0, py = py0, pdx = dx * dir, pdy = dy * dir;
            for (int s = 0; s < steps; ++s) {
                double ndx = pdx, ndy = pdy;
                if (s > 0 && s % refresh == 0) {
                    double nl;
                    field(px, py, ndx, ndy, nl);
                    if (ndx * pdx + ndy * pdy < 0) { ndx = -ndx; ndy = -ndy; }
                    if (ndx == 0 && ndy == 0) { ndx = pdx; ndy = pdy; }
                }
                px += ndx * step; py += ndy * step;
                pdx = ndx; pdy = ndy;
                sampleLinear(cur, levels, lv, toLevel(px - 0.5, lv), toLevel(py - 0.5, lv), sum);
                ++taken;
            }
        }
        sampleLinear(cur, levels, -1, px0 - 0.5, py0 - 0.5, sum);
        ++taken;
        for (int c = 0; c < 4; ++c) acc[c] += sum[c] / taken;
    };

    auto lenAt = [&](double px, double py) {
        double dx, dy, len;
        field(px, py, dx, dy, len);
        return (dx == 0 && dy == 0) ? 0.0 : len;
    };
    Img16 dst;
    multiRes(cur, 0, 0, cur.w, cur.h, dst, lenAt, smear);
    cur = std::move(dst);
}

// ------------------------------------------------------------------ all together

/// \p in covers the area that can be read (whole canvas), \p out the area to fill
inline void render(const IsPlanes &in, IsPlanes &out, const Params &p)
{
    Img16 cur;
    toPremult(in, cur);
    pathBlur(cur, in.ox, in.oy, p);
    for (const Spin &s : p.spins) spinBlur(cur, in.ox, in.oy, s);

    const bool radial = !p.pins.empty() || !p.irises.empty() || !p.tilts.empty();
    std::vector<ImgF> levels;
    double sigmaMax = 0;
    if (radial) {
        for (const Pin &q : p.pins) sigmaMax = std::max(sigmaMax, q.blur / 2);
        for (const Iris &q : p.irises) sigmaMax = std::max(sigmaMax, q.blur / 2);
        for (const Tilt &q : p.tilts) sigmaMax = std::max(sigmaMax, q.blur / 2);
        int need = 1;
        while (0.645 * double(1 << need) < sigmaMax && need < 14) ++need;
        buildPyramid(cur, levels, need, p.bokeh, p.bokehColor, p.lightLo, p.lightHi);
    }
    const int nl = int(levels.size());
    const bool pathOn = !p.paths.empty();
    isParallelFor(out.h, [&](int b, int e) {
        for (int y = b; y < e; ++y) {
            const int sy = y + out.oy - in.oy;
            for (int x = 0; x < out.w; ++x) {
                const int sx = x + out.ox - in.ox;
                const double X = x + out.ox + 0.5, Y = y + out.oy + 0.5;
                const quint16 *s = cur.px(qBound(0, sx, cur.w - 1), qBound(0, sy, cur.h - 1));
                double acc[4] = {double(s[0]), double(s[1]), double(s[2]), double(s[3])};
                double blurred = pathOn ? 1.0 : 0.0;
                if (radial && nl > 0) {
                    const double sigma = std::max(0.0, radiusAt(p, X, Y)) / 2.0;
                    if (sigma > 0.05) {
                        // level k (pyramid index k - 1) has sigma 0.645 * 2^k; level 0 = the pixel
                        double lo = 0, hi = 0.645 * 2;
                        int k = 0;
                        while (k + 1 < nl + 1 && sigma > hi) { ++k; lo = hi; hi *= 2; }
                        double t = qBound(0.0, (sigma - lo) / (hi - lo), 1.0);
                        if (k >= nl) { k = nl - 1; t = 1.0; }
                        double mix[4] = {0, 0, 0, 0};
                        const double sxc = sx + 0.5, syc = sy + 0.5;
                        if (k == 0) {
                            for (int c = 0; c < 4; ++c) mix[c] = (1 - t) * acc[c];
                        } else {
                            const double sc = double(1 << k);
                            sampleSpline(levels[size_t(k - 1)], sxc / sc - 0.5, syc / sc - 0.5, mix, 1 - t);
                        }
                        const double sc2 = double(1 << (k + 1));
                        if (t > 0) sampleSpline(levels[size_t(k)], sxc / sc2 - 0.5, syc / sc2 - 0.5, mix, t);
                        for (int c = 0; c < 4; ++c) acc[c] = mix[c];
                        blurred = std::max(blurred, std::min(1.0, sigma / 1.5));
                    }
                }
                if (!pathOn && !p.spins.empty()) {
                    for (const Spin &sp : p.spins)
                        blurred = std::max(blurred, 1.0 - ellipseRamp(X, Y, sp.cx, sp.cy, sp.rx, sp.ry, sp.angle, sp.feather));
                }
                const double a = acc[3];
                const size_t i = size_t(y) * out.w + x;
                if (a <= 0.5) { out.c[0][i] = out.c[1][i] = out.c[2][i] = out.c[3][i] = 0; continue; }
                double col[3] = {acc[0] * 65535.0 / a, acc[1] * 65535.0 / a, acc[2] * 65535.0 / a};
                if (p.noise > 0 && blurred > 0) {
                    const quint32 base = mix32(quint32(int(X)) * 0x9E3779B1u ^ mix32(quint32(int(Y)) + p.seed));
                    for (int c = 0; c < 3; ++c) {
                        const quint32 h = p.monoNoise ? base : mix32(base + quint32(c) * 0x632BE5ABu);
                        double n;
                        if (p.gaussianNoise) {
                            n = ((h & 1023) + ((h >> 10) & 1023) + ((h >> 20) & 1023)) / 1535.0 - 1.0;   // ~bell
                            n *= 1.7;
                        } else {
                            n = (h & 0xFFFF) / 32767.5 - 1.0;
                        }
                        col[c] += n * p.noise * 0.5 * 65535.0 * blurred;
                    }
                }
                out.c[0][i] = IsBlurKernels::clamp16(col[0]);
                out.c[1][i] = IsBlurKernels::clamp16(col[1]);
                out.c[2][i] = IsBlurKernels::clamp16(col[2]);
                out.c[3][i] = IsBlurKernels::clamp16(a);
            }
        }
    }, 8);
}

} // namespace IsGallery

#endif
