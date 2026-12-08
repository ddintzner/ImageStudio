/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef IS_BLUR_KERNELS_H
#define IS_BLUR_KERNELS_H

/**
 * The pixel work of the PS blurs in IsBlurFilters, free of Krita types so
 * it can be tested and timed on its own (tools/filter-bench).
 * All radii are in pixels of the planes (already scaled for low-res preview).
 */

#include "IsPlanes.h"

#include <QtGlobal>
#include <QtMath>

#include <cmath>
#include <cstdlib>
#include <mutex>
#include <vector>

namespace IsBlurKernels {

inline quint16 clamp16(double v)
{
    return quint16(v <= 0.0 ? 0 : v >= 65535.0 ? 65535 : v + 0.5);
}

/// premultiplied copy of a plane set (colour * alpha / 65535)
inline void isPremultiply(const IsPlanes &in, IsPlanes &pm, bool ownThreads)
{
    pm.resize(in.w, in.h);
    pm.ox = in.ox;
    pm.oy = in.oy;
    auto body = [&](int y0, int y1) {
        const size_t i0 = size_t(y0) * in.w;
        const size_t i1 = size_t(y1) * in.w;
        for (size_t i = i0; i < i1; ++i) {
            const quint32 a = in.c[3][i];
            pm.c[3][i] = quint16(a);
            for (int c = 0; c < 3; ++c) pm.c[c][i] = quint16((quint32(in.c[c][i]) * a + 32767) / 65535);
        }
    };
    if (ownThreads) isParallelFor(in.h, body, 32);
    else body(0, in.h);
}

/// out pixel from premultiplied sums (any common scale)
inline void storeFromPremult(IsPlanes &out, size_t i, double c0, double c1, double c2, double a, double alphaScale)
{
    if (a <= 0.0) {
        out.c[0][i] = out.c[1][i] = out.c[2][i] = out.c[3][i] = 0;
        return;
    }
    const double k = 65535.0 / a;
    out.c[0][i] = clamp16(c0 * k);
    out.c[1][i] = clamp16(c1 * k);
    out.c[2][i] = clamp16(c2 * k);
    out.c[3][i] = clamp16(a * alphaScale);
}

/// bilinear sample of all four (premultiplied) planes, edges repeat
inline void sampleBilinear(const IsPlanes &p, double fx, double fy, double acc[4])
{
    fx = qBound(0.0, fx, double(p.w - 1));
    fy = qBound(0.0, fy, double(p.h - 1));
    const int x0 = std::min(int(fx), p.w - 2 < 0 ? 0 : p.w - 2);
    const int y0 = std::min(int(fy), p.h - 2 < 0 ? 0 : p.h - 2);
    const int x1 = std::min(x0 + 1, p.w - 1);
    const int y1 = std::min(y0 + 1, p.h - 1);
    const double tx = fx - x0;
    const double ty = fy - y0;
    const double w00 = (1 - tx) * (1 - ty), w10 = tx * (1 - ty), w01 = (1 - tx) * ty, w11 = tx * ty;
    const size_t i00 = size_t(y0) * p.w + x0, i10 = size_t(y0) * p.w + x1;
    const size_t i01 = size_t(y1) * p.w + x0, i11 = size_t(y1) * p.w + x1;
    for (int c = 0; c < 4; ++c) {
        const quint16 *d = p.c[c].data();
        acc[c] += w00 * d[i00] + w10 * d[i10] + w01 * d[i01] + w11 * d[i11];
    }
}

inline double hashUnit(int x, int y)
{
    quint32 h = quint32(x) * 374761393u + quint32(y) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return double(h ^ (h >> 16)) / 4294967296.0 - 0.5;
}

struct KernelRun { int dy; int x0; int x1; };

/// downscale factor for a Shape Blur radius: the kernel stays about 20 cells wide
inline int shapeStep(int r) { return std::max(1, r / 20); 
}

/// Average: every pixel gets the alpha (and selection) weighted mean colour; alpha stays.
/// \p mask: selection values over out (or null)
inline void average(const IsPlanes &in, IsPlanes &out, const quint8 *mask)
{
    std::mutex lock;
    double total[4] = {0, 0, 0, 0};   // sum(c * w) x3, sum(w)
    isParallelFor(out.h, [&](int y0, int y1) {
        double s[4] = {0, 0, 0, 0};
        for (int y = y0; y < y1; ++y) {
            for (int x = 0; x < out.w; ++x) {
                const size_t i = size_t(y) * out.w + x;
                double w = in.c[3][i];
                if (mask) w *= mask[i] / 255.0;
                if (w <= 0) continue;
                s[0] += w * in.c[0][i];
                s[1] += w * in.c[1][i];
                s[2] += w * in.c[2][i];
                s[3] += w;
            }
        }
        std::lock_guard<std::mutex> g(lock);
        for (int c = 0; c < 4; ++c) total[c] += s[c];
    }, 64);

    const size_t n = size_t(out.w) * out.h;
    if (total[3] <= 0) {
        for (int c = 0; c < 4; ++c) out.c[c] = in.c[c];
        return;
    }
    const quint16 mean[3] = {clamp16(total[0] / total[3]), clamp16(total[1] / total[3]), clamp16(total[2] / total[3])};
    for (int c = 0; c < 3; ++c) std::fill(out.c[c].begin(), out.c[c].begin() + n, mean[c]);
    out.c[3] = in.c[3];   // keeps the layer's shape, like PS
}

/// Box Blur with radius \p r; \p in reaches at least r beyond out on every side.
inline void boxBlur(const IsPlanes &in, IsPlanes &out, int r)
{
    const int bx = out.ox - in.ox;
    const int by = out.oy - in.oy;
    if (r <= 0) {
        for (int y = 0; y < out.h; ++y)
            for (int x = 0; x < out.w; ++x)
                for (int c = 0; c < 4; ++c) out.at(c, x, y) = in.at(c, x + bx, y + by);
        return;
    }
    const int k = 2 * r + 1;
    const int rows = out.h + 2 * r;          // in rows used: by - r .. by + out.h + r - 1
    const int row0 = by - r;

    // horizontal running sums -> row means (premultiplied), 16 bit
    std::vector<quint16> tmp[4];
    for (auto &t : tmp) t.assign(size_t(out.w) * rows, 0);
    isParallelFor(rows, [&](int y0, int y1) {
        std::vector<quint32> v(size_t(in.w));
        for (int yy = y0; yy < y1; ++yy) {
            const int y = row0 + yy;
            const size_t ro = size_t(y) * in.w;
            for (int ch = 0; ch < 4; ++ch) {
                if (ch < 3) {
                    for (int x = 0; x < in.w; ++x)
                        v[x] = (quint32(in.c[ch][ro + x]) * in.c[3][ro + x] + 32767) / 65535;
                } else {
                    for (int x = 0; x < in.w; ++x) v[x] = in.c[3][ro + x];
                }
                quint64 sum = 0;
                const int xs = bx - r;
                for (int x = xs; x < xs + k; ++x) sum += v[x];
                quint16 *dst = &tmp[ch][size_t(yy) * out.w];
                dst[0] = quint16((sum + k / 2) / k);
                for (int x = 1; x < out.w; ++x) {
                    sum += v[xs + x + k - 1];
                    sum -= v[xs + x - 1];
                    dst[x] = quint16((sum + k / 2) / k);
                }
            }
        }
    }, 16);

    // vertical running sums over strips of columns
    isParallelFor(out.w, [&](int x0, int x1) {
        const int n = x1 - x0;
        std::vector<quint32> acc[4];
        for (int ch = 0; ch < 4; ++ch) {
            acc[ch].assign(size_t(n), 0);
            for (int yy = 0; yy < k; ++yy) {
                const quint16 *src = &tmp[ch][size_t(yy) * out.w + x0];
                for (int i = 0; i < n; ++i) acc[ch][i] += src[i];
            }
        }
        for (int y = 0; y < out.h; ++y) {
            if (y > 0) {
                for (int ch = 0; ch < 4; ++ch) {
                    const quint16 *add = &tmp[ch][size_t(y + k - 1) * out.w + x0];
                    const quint16 *sub = &tmp[ch][size_t(y - 1) * out.w + x0];
                    quint32 *a = acc[ch].data();
                    for (int i = 0; i < n; ++i) a[i] = a[i] + add[i] - sub[i];
                }
            }
            for (int i = 0; i < n; ++i) {
                storeFromPremult(out, size_t(y) * out.w + x0 + i,
                                 acc[0][i], acc[1][i], acc[2][i], acc[3][i], 1.0 / k);
            }
        }
    }, 32);
}

/// Radial Blur. \p amount 1-100, \p quality 0 Draft 1 Good 2 Best, centre (cx, cy) in in's pixels.
/// \p in must hold the whole image (pixels come from anywhere).
inline void radialBlur(const IsPlanes &in, IsPlanes &out, double amount, bool zoom, int quality, double cx, double cy)
{
    // total sweep: an angle (Spin) or a scale range (Zoom)
    const double span = zoom ? amount / 100.0 * 0.8 : amount * 0.75 * M_PI / 180.0;

    // short passes instead of one long one: N^passes samples' worth
    const int passes = quality == 0 ? 1 : quality == 1 ? 2 : 3;
    const int N = quality == 0 ? 16 : quality == 1 ? 12 : 8;

    // premultiplied RGBA, interleaved: one bilinear tap reads 8 adjacent bytes
    const int W = in.w, H = in.h;
    std::vector<quint16> A(size_t(W) * H * 4), B;
    isParallelFor(H, [&](int y0, int y1) {
        for (size_t i = size_t(y0) * W; i < size_t(y1) * W; ++i) {
            const quint32 al = in.c[3][i];
            A[i * 4 + 0] = quint16((quint32(in.c[0][i]) * al + 32767) / 65535);
            A[i * 4 + 1] = quint16((quint32(in.c[1][i]) * al + 32767) / 65535);
            A[i * 4 + 2] = quint16((quint32(in.c[2][i]) * al + 32767) / 65535);
            A[i * 4 + 3] = quint16(al);
        }
    }, 32);
    if (passes > 1) B.resize(A.size());

    const int ox = out.ox - in.ox;
    const int oy = out.oy - in.oy;
    const double maxX = W - 1.001, maxY = H - 1.001;

    for (int pass = 0; pass < passes; ++pass) {
        const bool last = pass == passes - 1;
        // coarse sweep first, then finer ones fill the gaps
        const double spacing = span / std::pow(double(N), pass + 1);
        // the last pass only has to cover the output
        const int x0 = last ? ox : 0, w = last ? out.w : W;
        const int y0 = last ? oy : 0, h = last ? out.h : H;
        const quint16 *src = A.data();
        // the sample offsets of this pass, worked out once
        std::vector<double> c1(static_cast<size_t>(N)), c2(static_cast<size_t>(N));
        for (int j = 0; j < N; ++j) {
            const double t = (j - (N - 1) * 0.5) * spacing;
            c1[j] = zoom ? 1.0 + t : std::cos(t);
            c2[j] = zoom ? 0.0 : std::sin(t);
        }
        isParallelFor(h, [&](int r0, int r1) {
            for (int yy = r0; yy < r1; ++yy) {
                const int y = y0 + yy;
                for (int xx = 0; xx < w; ++xx) {
                    const int x = x0 + xx;
                    double vx = x - cx;
                    double vy = y - cy;
                    if (quality == 0) {
                        // Draft: a per-pixel offset hides the gaps between few samples
                        const double jt = hashUnit(x + in.ox, y + in.oy) * spacing;
                        if (zoom) {
                            vx *= 1.0 + jt;
                            vy *= 1.0 + jt;
                        } else {
                            const double rx = vx - vy * jt, ry = vy + vx * jt;   // small-angle turn
                            vx = rx;
                            vy = ry;
                        }
                    }
                    float acc[4] = {0, 0, 0, 0};
                    for (int j = 0; j < N; ++j) {
                        double fx = cx + vx * c1[j] - vy * c2[j];
                        double fy = cy + vx * c2[j] + vy * c1[j];
                        fx = fx < 0 ? 0 : fx > maxX ? maxX : fx;   // edges repeat
                        fy = fy < 0 ? 0 : fy > maxY ? maxY : fy;
                        const int ix = int(fx), iy = int(fy);
                        const float tx = float(fx - ix), ty = float(fy - iy);
                        const quint16 *p0 = src + (size_t(iy) * W + ix) * 4;
                        const quint16 *p1 = p0 + size_t(W) * 4;
                        const float w00 = (1 - tx) * (1 - ty), w10 = tx * (1 - ty), w01 = (1 - tx) * ty, w11 = tx * ty;
                        for (int c = 0; c < 4; ++c)
                            acc[c] += w00 * p0[c] + w10 * p0[4 + c] + w01 * p1[c] + w11 * p1[4 + c];
                    }
                    if (last) {
                        storeFromPremult(out, size_t(yy) * out.w + xx, acc[0], acc[1], acc[2], acc[3], 1.0 / N);
                    } else {
                        quint16 *d = &B[(size_t(y) * W + x) * 4];
                        for (int c = 0; c < 4; ++c) d[c] = quint16(acc[c] / N + 0.5f);
                    }
                }
            }
        }, 8);
        if (!last) std::swap(A, B);
    }
}

/// Shape Blur: \p runs = the kernel at the reduced scale \p s (see shapeStep()).
inline void shapeBlur(const IsPlanes &in, IsPlanes &out, int s, const std::vector<KernelRun> &runs)
{
    double weight = 0;
    for (const KernelRun &k : runs) weight += k.x1 - k.x0 + 1;

    // 1. premultiplied, reduced by s (box average); cell (X, Y) = in pixels [X*s, X*s+s)
    const int sw = (in.w + s - 1) / s;
    const int sh = (in.h + s - 1) / s;
    IsPlanes small;
    small.resize(sw, sh);
    isParallelFor(sh, [&](int y0, int y1) {
        for (int Y = y0; Y < y1; ++Y) {
            for (int X = 0; X < sw; ++X) {
                double acc[4] = {0, 0, 0, 0};
                int n = 0;
                for (int y = Y * s; y < std::min(in.h, Y * s + s); ++y) {
                    for (int x = X * s; x < std::min(in.w, X * s + s); ++x) {
                        const size_t i = size_t(y) * in.w + x;
                        const double a = in.c[3][i];
                        acc[0] += in.c[0][i] * a / 65535.0;
                        acc[1] += in.c[1][i] * a / 65535.0;
                        acc[2] += in.c[2][i] * a / 65535.0;
                        acc[3] += a;
                        ++n;
                    }
                }
                const size_t o = size_t(Y) * sw + X;
                for (int c = 0; c < 4; ++c) small.c[c][o] = clamp16(acc[c] / std::max(1, n));
            }
        }
    }, 8);

    // 2. small cells the output needs (bilinear upsampling reads +-1)
    const int lx = out.ox - in.ox, ly = out.oy - in.oy;
    const int X0 = std::max(0, lx / s - 1);
    const int X1 = std::min(sw - 1, (lx + out.w - 1) / s + 1);
    const int Y0 = std::max(0, ly / s - 1);
    const int Y1 = std::min(sh - 1, (ly + out.h - 1) / s + 1);
    const int cw = X1 - X0 + 1, chh = Y1 - Y0 + 1;
    std::vector<float> conv[4];
    for (auto &v : conv) v.assign(size_t(cw) * chh, 0.f);

    // 3. bands of rows: interleaved row prefix sums for the rows a band
    //    reads, then each kernel run is one subtraction per channel
    const int band = 32;
    const int bands = (chh + band - 1) / band;
    int dyMin = 0, dyMax = 0;
    for (const KernelRun &k : runs) { dyMin = std::min(dyMin, k.dy); dyMax = std::max(dyMax, k.dy); }
    isParallelFor(bands, [&](int b0, int b1) {
        std::vector<quint32> prefix;
        for (int bi = b0; bi < b1; ++bi) {
            const int j0 = bi * band, j1 = std::min(chh, j0 + band);
            const int rowLo = Y0 + j0 + dyMin, rowHi = Y0 + j1 - 1 + dyMax;   // may leave the grid: clamped
            const int nRows = rowHi - rowLo + 1;
            const size_t stride = size_t(sw + 1) * 4;
            prefix.resize(stride * nRows);
            for (int rr = 0; rr < nRows; ++rr) {
                const int Y = qBound(0, rowLo + rr, sh - 1);
                quint32 *p = &prefix[stride * rr];
                p[0] = p[1] = p[2] = p[3] = 0;
                for (int X = 0; X < sw; ++X) {
                    const size_t si = size_t(Y) * sw + X;
                    for (int c = 0; c < 4; ++c) p[(X + 1) * 4 + c] = p[X * 4 + c] + small.c[c][si];
                }
            }
            for (int j = j0; j < j1; ++j) {
                const int Y = Y0 + j;
                for (int i = 0; i < cw; ++i) {
                    const int X = X0 + i;
                    quint64 sum[4] = {0, 0, 0, 0};
                    for (const KernelRun &k : runs) {
                        const quint32 *p = &prefix[stride * (Y + k.dy - rowLo)];
                        const int a = std::max(0, X + k.x0) * 4;
                        const int e = (std::min(sw - 1, X + k.x1) + 1) * 4;
                        if (e <= a) continue;
                        sum[0] += p[e] - p[a];
                        sum[1] += p[e + 1] - p[a + 1];
                        sum[2] += p[e + 2] - p[a + 2];
                        sum[3] += p[e + 3] - p[a + 3];
                    }
                    for (int c = 0; c < 4; ++c) conv[c][size_t(j) * cw + i] = float(sum[c] / weight);
                }
            }
        }
    }, 1);

    // 4. back to full size (bilinear between cell centres), un-premultiply
    isParallelFor(out.h, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            const double fy = qBound(0.0, (ly + y + 0.5) / s - 0.5 - Y0, double(chh - 1));
            const int j0 = std::min(int(fy), std::max(0, chh - 2));
            const int j1 = std::min(j0 + 1, chh - 1);
            const double ty = fy - j0;
            for (int x = 0; x < out.w; ++x) {
                const double fx = qBound(0.0, (lx + x + 0.5) / s - 0.5 - X0, double(cw - 1));
                const int i0 = std::min(int(fx), std::max(0, cw - 2));
                const int i1 = std::min(i0 + 1, cw - 1);
                const double tx = fx - i0;
                double v[4];
                for (int c = 0; c < 4; ++c) {
                    const float *d = conv[c].data();
                    v[c] = (1 - ty) * ((1 - tx) * d[size_t(j0) * cw + i0] + tx * d[size_t(j0) * cw + i1])
                         + ty * ((1 - tx) * d[size_t(j1) * cw + i0] + tx * d[size_t(j1) * cw + i1]);
                }
                storeFromPremult(out, size_t(y) * out.w + x, v[0], v[1], v[2], v[3], 1.0);
            }
        }
    }, 16);
}

/// Smart Blur: radius \p r, threshold \p thr (16-bit units), quality 0-2, mode 0-2; border \p b.
inline void smartBlur(const IsPlanes &in, IsPlanes &out, int b, int r, double thr, int quality, int mode)
{
    const int step = quality == 2 ? 1 : std::max(1, quality == 1 ? r / 6 : r / 3);
    // taps: the centre, every step-th pixel out to the radius, and the rim
    std::vector<int> taps {0};
    for (int d = step; d < r; d += step) { taps.push_back(d); taps.push_back(-d); }
    taps.push_back(r);
    taps.push_back(-r);

    auto similar = [thr](const quint16 *a0, const quint16 *a1, const quint16 *a2, size_t i, size_t j) {
        return std::abs(int(a0[i]) - int(a0[j])) <= thr
            && std::abs(int(a1[i]) - int(a1[j])) <= thr
            && std::abs(int(a2[i]) - int(a2[j])) <= thr;
    };
    const quint16 *c0 = in.c[0].data(), *c1 = in.c[1].data(), *c2 = in.c[2].data(), *ca = in.c[3].data();

    // horizontal pass over every input row, output columns only (straight colour)
    IsPlanes tmp;
    tmp.resize(out.w, in.h);
    for (int y = 0; y < in.h; ++y) {
        for (int x = 0; x < out.w; ++x) {
            const size_t ci = size_t(y) * in.w + (x + b);
            double s0 = 0, s1 = 0, s2 = 0, sa = 0;
            int n = 0;
            for (const int d : taps) {
                const size_t j = ci + d;
                if (d != 0 && !similar(c0, c1, c2, ci, j)) continue;
                const double a = ca[j];
                s0 += c0[j] * a; s1 += c1[j] * a; s2 += c2[j] * a; sa += a; ++n;
            }
            const size_t o = size_t(y) * out.w + x;
            if (sa > 0) {
                tmp.c[0][o] = clamp16(s0 / sa); tmp.c[1][o] = clamp16(s1 / sa); tmp.c[2][o] = clamp16(s2 / sa);
            } else {
                tmp.c[0][o] = c0[ci]; tmp.c[1][o] = c1[ci]; tmp.c[2][o] = c2[ci];
            }
            tmp.c[3][o] = clamp16(sa / std::max(1, n));
        }
    }
    // vertical pass; the threshold test still compares with the original centre
    for (int y = 0; y < out.h; ++y) {
        for (int x = 0; x < out.w; ++x) {
            const size_t ci = size_t(y + b) * in.w + (x + b);
            double s0 = 0, s1 = 0, s2 = 0, sa = 0;
            int n = 0;
            for (const int d : taps) {
                const size_t ji = size_t(y + b + d) * in.w + (x + b);
                if (d != 0 && !similar(c0, c1, c2, ci, ji)) continue;
                const size_t t = size_t(y + b + d) * out.w + x;
                const double a = tmp.c[3][t];
                s0 += tmp.c[0][t] * a; s1 += tmp.c[1][t] * a; s2 += tmp.c[2][t] * a; sa += a; ++n;
            }
            const size_t o = size_t(y) * out.w + x;
            if (sa > 0) {
                out.c[0][o] = clamp16(s0 / sa); out.c[1][o] = clamp16(s1 / sa); out.c[2][o] = clamp16(s2 / sa);
            } else {
                out.c[0][o] = c0[ci]; out.c[1][o] = c1[ci]; out.c[2][o] = c2[ci];
            }
            out.c[3][o] = clamp16(sa / std::max(1, n));

            if (mode != 0) {
                // an edge: a right or lower neighbour beyond the threshold
                const bool edge = !similar(c0, c1, c2, ci, ci + 1) || !similar(c0, c1, c2, ci, ci + in.w);
                if (mode == 1) {
                    const quint16 v = edge ? 65535 : 0;
                    out.c[0][o] = out.c[1][o] = out.c[2][o] = v;
                    out.c[3][o] = ca[ci];
                } else if (edge) {
                    out.c[0][o] = out.c[1][o] = out.c[2][o] = 65535;
                }
            }
        }
    }
}

/// Surface Blur: radius \p r, \p fall = 2.5 x threshold (8-bit levels); border \p b.
inline void surfaceBlur(const IsPlanes &in, IsPlanes &out, int b, int r, double fall)
{
    const quint16 *ca = in.c[3].data();
    out.c[3].assign(size_t(out.w) * out.h, 0);
    for (int y = 0; y < out.h; ++y)
        for (int x = 0; x < out.w; ++x)
            out.c[3][size_t(y) * out.w + x] = ca[size_t(y + b) * in.w + x + b];

    if (r <= 2) {
        // tiny window: direct (the histograms win from radius 3 up)
        for (int c = 0; c < 3; ++c) {
            const quint16 *cc = in.c[c].data();
            for (int y = 0; y < out.h; ++y) {
                for (int x = 0; x < out.w; ++x) {
                    const size_t ci = size_t(y + b) * in.w + x + b;
                    const double v0 = cc[ci] / 257.0;
                    double num = 0, den = 0;
                    for (int dy = -r; dy <= r; ++dy) {
                        const size_t row = size_t(y + b + dy) * in.w + x + b;
                        for (int dx = -r; dx <= r; ++dx) {
                            const size_t j = row + dx;
                            const double w = (1.0 - std::abs(cc[j] / 257.0 - v0) / fall) * ca[j];
                            if (w <= 0) continue;
                            num += w * cc[j];
                            den += w;
                        }
                    }
                    out.c[c][size_t(y) * out.w + x] = den > 0 ? clamp16(num / den) : cc[ci];
                }
            }
        }
        return;
    }

    // constant time per pixel (Perreault): a histogram per column, slid down
    // the rows, and a window histogram slid along each row
    const int bw = qBound(1, int(fall / 6.0), 8);         // levels per bin
    const int B = (256 + bw - 1) / bw;
    std::vector<quint32> colCnt(size_t(in.w) * B);
    std::vector<quint64> colSum(size_t(in.w) * B);
    std::vector<quint64> winCnt(static_cast<size_t>(B)), winSum(static_cast<size_t>(B));

    for (int c = 0; c < 3; ++c) {
        const quint16 *cc = in.c[c].data();
        std::fill(colCnt.begin(), colCnt.end(), 0);
        std::fill(colSum.begin(), colSum.end(), 0);
        auto addPixel = [&](int x, int y, int sign) {
            const size_t i = size_t(y) * in.w + x;
            const quint32 a = ca[i] >> 8;
            if (!a) return;
            const size_t k = size_t(x) * B + (cc[i] >> 8) / bw;
            if (sign > 0) { colCnt[k] += a; colSum[k] += quint64(a) * cc[i]; }
            else { colCnt[k] -= a; colSum[k] -= quint64(a) * cc[i]; }
        };
        // rows b - r .. b + r - 1 for the first output row (the loop adds the last)
        for (int y = b - r; y < b + r; ++y)
            for (int x = 0; x < in.w; ++x) addPixel(x, y, +1);

        for (int y = 0; y < out.h; ++y) {
            const int yc = y + b;
            for (int x = 0; x < in.w; ++x) {
                addPixel(x, yc + r, +1);
                if (y > 0) addPixel(x, yc - r - 1, -1);
            }
            std::fill(winCnt.begin(), winCnt.end(), 0);
            std::fill(winSum.begin(), winSum.end(), 0);
            for (int x = b - r; x <= b + r; ++x) {
                const size_t k = size_t(x) * B;
                for (int i = 0; i < B; ++i) { winCnt[i] += colCnt[k + i]; winSum[i] += colSum[k + i]; }
            }
            for (int x = 0; x < out.w; ++x) {
                if (x > 0) {
                    const size_t ka = size_t(x + b + r) * B;
                    const size_t ks = size_t(x + b - r - 1) * B;
                    for (int i = 0; i < B; ++i) {
                        winCnt[i] += colCnt[ka + i];
                        winCnt[i] -= colCnt[ks + i];
                        winSum[i] += colSum[ka + i];
                        winSum[i] -= colSum[ks + i];
                    }
                }
                const size_t ci = size_t(yc) * in.w + x + b;
                const double v0 = cc[ci] / 257.0;
                const int lo = std::max(0, int((v0 - fall) / bw));
                const int hi = std::min(B - 1, int((v0 + fall) / bw));
                double num = 0, den = 0;
                for (int i = lo; i <= hi; ++i) {
                    if (!winCnt[i]) continue;
                    const double mean = double(winSum[i]) / winCnt[i];
                    const double w = 1.0 - std::abs(mean / 257.0 - v0) / fall;
                    if (w <= 0) continue;
                    num += w * winSum[i];
                    den += w * winCnt[i];
                }
                out.c[c][size_t(y) * out.w + x] = den > 0 ? clamp16(num / den) : cc[ci];
            }
        }
    }
}

} // namespace IsBlurKernels

#endif
