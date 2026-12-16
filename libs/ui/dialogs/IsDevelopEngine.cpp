/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "IsDevelopEngine.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <memory>
#include <sstream>
#include <thread>

namespace IsDevelop {

// ======================================================================= parameters

namespace {

const ParamInfo kParams[ParamCount] = {
    {"temperature", "Temperature", -100, 100, 0, 0, 0},
    {"tint", "Tint", -100, 100, 0, 0, 0},
    {"exposure", "Exposure", -5, 5, 0, 0, 2},
    {"contrast", "Contrast", -100, 100, 0, 0, 0},
    {"highlights", "Highlights", -100, 100, 0, 0, 0},
    {"shadows", "Shadows", -100, 100, 0, 0, 0},
    {"whites", "Whites", -100, 100, 0, 0, 0},
    {"blacks", "Blacks", -100, 100, 0, 0, 0},
    {"texture", "Texture", -100, 100, 0, 0, 0},
    {"clarity", "Clarity", -100, 100, 0, 0, 0},
    {"dehaze", "Dehaze", -100, 100, 0, 0, 0},
    {"vibrance", "Vibrance", -100, 100, 0, 0, 0},
    {"saturation", "Saturation", -100, 100, 0, 0, 0},

    {"pc_highlights", "Highlights", -100, 100, 0, 0, 0},
    {"pc_lights", "Lights", -100, 100, 0, 0, 0},
    {"pc_darks", "Darks", -100, 100, 0, 0, 0},
    {"pc_shadows", "Shadows", -100, 100, 0, 0, 0},
    {"pc_split1", "Shadows split", 10, 70, 25, 25, 0},
    {"pc_split2", "Midtones split", 20, 80, 50, 50, 0},
    {"pc_split3", "Highlights split", 30, 90, 75, 75, 0},

    {"sharpen_amount", "Amount", 0, 150, 0, 40, 0},
    {"sharpen_radius", "Radius", 0.5, 3.0, 1.0, 1.0, 1},
    {"sharpen_detail", "Detail", 0, 100, 25, 25, 0},
    {"sharpen_masking", "Masking", 0, 100, 0, 0, 0},
    {"nr_luminance", "Luminance", 0, 100, 0, 0, 0},
    {"nr_lum_detail", "Luminance Detail", 0, 100, 50, 50, 0},
    {"nr_lum_contrast", "Luminance Contrast", 0, 100, 0, 0, 0},
    {"nr_color", "Color", 0, 100, 0, 25, 0},
    {"nr_color_detail", "Color Detail", 0, 100, 50, 50, 0},
    {"nr_color_smooth", "Color Smoothness", 0, 100, 50, 50, 0},

    {"hue_red", "Reds", -100, 100, 0, 0, 0}, {"hue_orange", "Oranges", -100, 100, 0, 0, 0},
    {"hue_yellow", "Yellows", -100, 100, 0, 0, 0}, {"hue_green", "Greens", -100, 100, 0, 0, 0},
    {"hue_aqua", "Aquas", -100, 100, 0, 0, 0}, {"hue_blue", "Blues", -100, 100, 0, 0, 0},
    {"hue_purple", "Purples", -100, 100, 0, 0, 0}, {"hue_magenta", "Magentas", -100, 100, 0, 0, 0},
    {"sat_red", "Reds", -100, 100, 0, 0, 0}, {"sat_orange", "Oranges", -100, 100, 0, 0, 0},
    {"sat_yellow", "Yellows", -100, 100, 0, 0, 0}, {"sat_green", "Greens", -100, 100, 0, 0, 0},
    {"sat_aqua", "Aquas", -100, 100, 0, 0, 0}, {"sat_blue", "Blues", -100, 100, 0, 0, 0},
    {"sat_purple", "Purples", -100, 100, 0, 0, 0}, {"sat_magenta", "Magentas", -100, 100, 0, 0, 0},
    {"lum_red", "Reds", -100, 100, 0, 0, 0}, {"lum_orange", "Oranges", -100, 100, 0, 0, 0},
    {"lum_yellow", "Yellows", -100, 100, 0, 0, 0}, {"lum_green", "Greens", -100, 100, 0, 0, 0},
    {"lum_aqua", "Aquas", -100, 100, 0, 0, 0}, {"lum_blue", "Blues", -100, 100, 0, 0, 0},
    {"lum_purple", "Purples", -100, 100, 0, 0, 0}, {"lum_magenta", "Magentas", -100, 100, 0, 0, 0},
    {"gray_red", "Reds", -100, 100, 0, 0, 0}, {"gray_orange", "Oranges", -100, 100, 0, 0, 0},
    {"gray_yellow", "Yellows", -100, 100, 0, 0, 0}, {"gray_green", "Greens", -100, 100, 0, 0, 0},
    {"gray_aqua", "Aquas", -100, 100, 0, 0, 0}, {"gray_blue", "Blues", -100, 100, 0, 0, 0},
    {"gray_purple", "Purples", -100, 100, 0, 0, 0}, {"gray_magenta", "Magentas", -100, 100, 0, 0, 0},

    {"st_high_hue", "Hue", 0, 360, 0, 0, 0},
    {"st_high_sat", "Saturation", 0, 100, 0, 0, 0},
    {"st_balance", "Balance", -100, 100, 0, 0, 0},
    {"st_shadow_hue", "Hue", 0, 360, 0, 0, 0},
    {"st_shadow_sat", "Saturation", 0, 100, 0, 0, 0},

    {"lens_distortion", "Distortion", -100, 100, 0, 0, 0},
    {"defringe_purple", "Purple Amount", 0, 20, 0, 0, 0},
    {"defringe_purple_lo", "Purple Hue low", 0, 100, 30, 30, 0},
    {"defringe_purple_hi", "Purple Hue high", 0, 100, 70, 70, 0},
    {"defringe_green", "Green Amount", 0, 20, 0, 0, 0},
    {"defringe_green_lo", "Green Hue low", 0, 100, 40, 40, 0},
    {"defringe_green_hi", "Green Hue high", 0, 100, 60, 60, 0},
    {"lens_vignette", "Amount", -100, 100, 0, 0, 0},
    {"lens_vignette_mid", "Midpoint", 0, 100, 50, 50, 0},

    {"grain_amount", "Amount", 0, 100, 0, 0, 0},
    {"grain_size", "Size", 0, 100, 25, 25, 0},
    {"grain_roughness", "Roughness", 0, 100, 50, 50, 0},
    {"pcv_amount", "Amount", -100, 100, 0, 0, 0},
    {"pcv_midpoint", "Midpoint", 0, 100, 50, 50, 0},
    {"pcv_roundness", "Roundness", -100, 100, 0, 0, 0},
    {"pcv_feather", "Feather", 0, 100, 50, 50, 0},
    {"pcv_highlights", "Highlights", 0, 100, 0, 0, 0},

    {"cal_shadow_tint", "Tint", -100, 100, 0, 0, 0},
    {"cal_red_hue", "Hue", -100, 100, 0, 0, 0}, {"cal_red_sat", "Saturation", -100, 100, 0, 0, 0},
    {"cal_green_hue", "Hue", -100, 100, 0, 0, 0}, {"cal_green_sat", "Saturation", -100, 100, 0, 0, 0},
    {"cal_blue_hue", "Hue", -100, 100, 0, 0, 0}, {"cal_blue_sat", "Saturation", -100, 100, 0, 0, 0},
};

const Curve kLinear = {{0, 0}, {255, 255}};

template<class F>
void parallelFor(int n, F &&fn, bool threads, int grain = 1)
{
    if (n <= 0) return;
    int t = threads ? int(std::max(1u, std::thread::hardware_concurrency())) : 1;
    t = std::min(t, std::max(1, n / std::max(1, grain)));
    if (t <= 1) {
        for (int i = 0; i < n; ++i) fn(i);
        return;
    }
    std::atomic<int> next(0);
    auto work = [&]() {
        for (;;) {
            const int i = next.fetch_add(1);
            if (i >= n) break;
            fn(i);
        }
    };
    std::vector<std::thread> pool;
    pool.reserve(size_t(t - 1));
    for (int k = 1; k < t; ++k) pool.emplace_back(work);
    work();
    for (std::thread &th : pool) th.join();
}

inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float smoothstep(float a, float b, float x)
{
    const float t = clampf((x - a) / (b - a), 0.f, 1.f);
    return t * t * (3 - 2 * t);
}

inline float fastLog2(float x)
{
    union { float f; uint32_t i; } v{x};
    const float e = float(int((v.i >> 23) & 255) - 127);
    v.i = (v.i & 0x007FFFFF) | 0x3F800000;
    const float m = v.f;
    // log2(m) = 2/ln2 * atanh((m-1)/(m+1)), series to t^7 (error < 3e-5)
    const float t = (m - 1.f) / (m + 1.f), t2 = t * t;
    return e + 2.885390082f * t * (1.f + t2 * (0.333333333f + t2 * (0.2f + t2 * 0.142857143f)));
}

inline float fastExp2(float x)
{
    x = clampf(x, -126.f, 126.f);
    const float fl = std::floor(x);
    const float f = x - fl;
    const float p = 1.f + f * (0.6960656421638072f + f * (0.224494337302845f + f * 0.07944023841053369f));
    union { float f; uint32_t i; } v{p};
    v.i += uint32_t(int(fl)) << 23;
    return v.f;
}

struct Tables {
    float dec16[65536];
    float enc[4097];
    float dec[4097];
    Tables()
    {
        for (int i = 0; i < 65536; ++i) dec16[i] = decode(i / 65535.f);
        for (int i = 0; i <= 4096; ++i) { enc[i] = encode(i / 4096.f); dec[i] = decode(i / 4096.f); }
    }
};
const Tables &tables()
{
    static const Tables t;
    return t;
}

inline float encFast(const Tables &t, float l)
{
    if (l <= 0) return 0;
    if (l >= 1) return 1;
    const float x = l * 4096.f;
    const int i = int(x);
    const float f = x - float(i);
    return t.enc[i] + (t.enc[i + 1] - t.enc[i]) * f;
}

inline float decFast(const Tables &t, float e)
{
    if (e <= 0) return 0;
    if (e >= 1) return 1;
    const float x = e * 4096.f;
    const int i = int(x);
    const float f = x - float(i);
    return t.dec[i] + (t.dec[i + 1] - t.dec[i]) * f;
}

//! encoded value for linear values above 1 too (sRGB curve continued)
inline float encodeExt(float l)
{
    if (l <= 1.f) return encode(std::max(0.f, l));
    return 1.055f * std::pow(l, 1.f / 2.4f) - 0.055f;
}

// monotone cubic (Fritsch-Carlson) through curve points, sampled to n values over 0..1
std::vector<float> sampleCurve(const Curve &c, int n)
{
    std::vector<float> out(static_cast<size_t>(n));
    Curve pts = c;
    std::sort(pts.begin(), pts.end());
    if (pts.size() < 2) pts = kLinear;
    const size_t k = pts.size();
    std::vector<double> x(k), y(k), d(k - 1), m(k);
    for (size_t i = 0; i < k; ++i) { x[i] = pts[i].first / 255.0; y[i] = pts[i].second / 255.0; }
    for (size_t i = 0; i + 1 < k; ++i) d[i] = (y[i + 1] - y[i]) / std::max(1e-6, x[i + 1] - x[i]);
    m[0] = d[0];
    m[k - 1] = d[k - 2];
    for (size_t i = 1; i + 1 < k; ++i) m[i] = (d[i - 1] * d[i] <= 0) ? 0 : (d[i - 1] + d[i]) / 2;
    for (size_t i = 0; i + 1 < k; ++i) {
        if (std::abs(d[i]) < 1e-9) { m[i] = m[i + 1] = 0; continue; }
        const double a = m[i] / d[i], b = m[i + 1] / d[i], s = a * a + b * b;
        if (s > 9) { const double t = 3 / std::sqrt(s); m[i] = t * a * d[i]; m[i + 1] = t * b * d[i]; }
    }
    for (int j = 0; j < n; ++j) {
        const double t = double(j) / (n - 1);
        double v;
        if (t <= x[0]) v = y[0];
        else if (t >= x[k - 1]) v = y[k - 1];
        else {
            size_t i = 0;
            while (i + 2 < k && t > x[i + 1]) ++i;
            const double h = x[i + 1] - x[i], u = (t - x[i]) / h;
            const double h00 = 2 * u * u * u - 3 * u * u + 1, h10 = u * u * u - 2 * u * u + u;
            const double h01 = -2 * u * u * u + 3 * u * u, h11 = u * u * u - u * u;
            v = h00 * y[i] + h10 * h * m[i] + h01 * y[i + 1] + h11 * h * m[i + 1];
        }
        out[size_t(j)] = float(std::min(1.0, std::max(0.0, v)));
    }
    return out;
}

inline float lookup(const std::vector<float> &t, float x)
{
    const int n = int(t.size()) - 1;
    const float p = clampf(x, 0, 1) * n;
    const int i = std::min(n - 1, int(p));
    const float f = p - float(i);
    return t[size_t(i)] + (t[size_t(i) + 1] - t[size_t(i)]) * f;
}

// RGB <-> HSV (h in degrees)
inline void rgbToHsv(float r, float g, float b, float &h, float &s, float &v)
{
    const float mx = std::max(r, std::max(g, b)), mn = std::min(r, std::min(g, b));
    v = mx;
    const float c = mx - mn;
    s = mx > 1e-6f ? c / mx : 0;
    if (c < 1e-6f) { h = 0; return; }
    if (mx == r) h = 60.f * std::fmod((g - b) / c + 6.f, 6.f);
    else if (mx == g) h = 60.f * ((b - r) / c + 2.f);
    else h = 60.f * ((r - g) / c + 4.f);
}

inline void hsvToRgb(float h, float s, float v, float &r, float &g, float &b)
{
    h = std::fmod(h, 360.f);
    if (h < 0) h += 360.f;
    const float c = v * s, x = c * (1 - std::abs(std::fmod(h / 60.f, 2.f) - 1)), m = v - c;
    float rr, gg, bb;
    if (h < 60) { rr = c; gg = x; bb = 0; }
    else if (h < 120) { rr = x; gg = c; bb = 0; }
    else if (h < 180) { rr = 0; gg = c; bb = x; }
    else if (h < 240) { rr = 0; gg = x; bb = c; }
    else if (h < 300) { rr = x; gg = 0; bb = c; }
    else { rr = c; gg = 0; bb = x; }
    r = rr + m; g = gg + m; b = bb + m;
}

const float kHueCenters[8] = {0, 30, 60, 120, 180, 240, 270, 300};

// weights of the 8 HSL colours for a hue (partition of unity between neighbours)
inline void hueWeights(float h, float w[8])
{
    for (int i = 0; i < 8; ++i) w[i] = 0;
    h = std::fmod(h + 360.f, 360.f);
    for (int i = 0; i < 8; ++i) {
        const float a = kHueCenters[i];
        const float b = (i == 7) ? 360.f : kHueCenters[i + 1];
        if (h >= a && h < b) {
            const float t = (h - a) / (b - a);
            const float st = t * t * (3 - 2 * t);
            w[i] = 1 - st;
            w[(i + 1) % 8] = st;
            return;
        }
    }
}

inline float lumaLin(float r, float g, float b) { return 0.2126f * r + 0.7152f * g + 0.0722f * b; }

// separable box mean over a w*h plane, edges clamped
void boxBlur(const float *in, float *out, int w, int h, int r, std::vector<float> &tmp)
{
    if (r <= 0) { std::memcpy(out, in, sizeof(float) * size_t(w) * h); return; }
    tmp.resize(size_t(w) * h);
    const float inv = 1.f / float(2 * r + 1);
    auto cx = [w](int x) { return x < 0 ? 0 : (x >= w ? w - 1 : x); };
    for (int y = 0; y < h; ++y) {
        const float *row = in + size_t(y) * w;
        float *o = tmp.data() + size_t(y) * w;
        float sum = 0;
        for (int k = -r; k <= r; ++k) sum += row[cx(k)];
        int x = 0;
        for (; x < w && (x - r < 0 || x + r + 1 >= w); ++x) {
            o[x] = sum * inv;
            sum += row[cx(x + r + 1)] - row[cx(x - r)];
            if (x - r >= 0 && x + r + 1 < w) { ++x; break; }
        }
        for (; x + r + 1 < w && x - r >= 0; ++x) {
            o[x] = sum * inv;
            sum += row[x + r + 1] - row[x - r];
        }
        for (; x < w; ++x) {
            o[x] = sum * inv;
            sum += row[cx(x + r + 1)] - row[cx(x - r)];
        }
    }
    // columns: running sums over whole rows at once (cache friendly)
    std::vector<float> acc(static_cast<size_t>(w), 0.f);
    auto rowp = [&](int y) { return tmp.data() + size_t(y < 0 ? 0 : (y >= h ? h - 1 : y)) * w; };
    for (int k = -r; k <= r; ++k) {
        const float *rr = rowp(k);
        for (int x = 0; x < w; ++x) acc[size_t(x)] += rr[x];
    }
    for (int y = 0; y < h; ++y) {
        float *o = out + size_t(y) * w;
        const float *add = rowp(y + r + 1), *sub = rowp(y - r);
        for (int x = 0; x < w; ++x) {
            o[x] = acc[size_t(x)] * inv;
            acc[size_t(x)] += add[x] - sub[x];
        }
    }
}

void gaussBlur(const float *in, float *out, int w, int h, float sigma, std::vector<float> &tmp)
{
    const int r = std::max(1, int(std::ceil(sigma * 3)));
    std::vector<float> k(size_t(2 * r + 1));
    float sum = 0;
    for (int i = -r; i <= r; ++i) { k[size_t(i + r)] = std::exp(-0.5f * i * i / (sigma * sigma)); sum += k[size_t(i + r)]; }
    for (float &v : k) v /= sum;
    tmp.resize(size_t(w) * h);
    for (int y = 0; y < h; ++y) {
        const float *row = in + size_t(y) * w;
        float *o = tmp.data() + size_t(y) * w;
        for (int x = 0; x < w; ++x) {
            float s = 0;
            for (int i = -r; i <= r; ++i) s += k[size_t(i + r)] * row[std::min(w - 1, std::max(0, x + i))];
            o[x] = s;
        }
    }
    for (int y = 0; y < h; ++y) {
        float *o = out + size_t(y) * w;
        for (int x = 0; x < w; ++x) {
            float s = 0;
            for (int i = -r; i <= r; ++i) s += k[size_t(i + r)] * tmp[size_t(std::min(h - 1, std::max(0, y + i))) * w + x];
            o[x] = s;
        }
    }
}

// self-guided filter: returns box-averaged coefficients (mean a, mean b)
void guidedCoefficients(const std::vector<float> &I, int w, int h, int r, float eps,
                        std::vector<float> &ma, std::vector<float> &mb)
{
    const size_t n = size_t(w) * h;
    std::vector<float> m(n), m2(n), sq(n), a(n), b(n), tmp;
    for (size_t i = 0; i < n; ++i) sq[i] = I[i] * I[i];
    boxBlur(I.data(), m.data(), w, h, r, tmp);
    boxBlur(sq.data(), m2.data(), w, h, r, tmp);
    for (size_t i = 0; i < n; ++i) {
        const float var = std::max(0.f, m2[i] - m[i] * m[i]);
        a[i] = var / (var + eps);
        b[i] = m[i] - a[i] * m[i];
    }
    ma.resize(n);
    mb.resize(n);
    boxBlur(a.data(), ma.data(), w, h, r, tmp);
    boxBlur(b.data(), mb.data(), w, h, r, tmp);
}

inline float hash2(int x, int y, int seed)
{
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + uint32_t(seed) * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return float(h & 0xFFFFFF) / float(0xFFFFFF) * 2.f - 1.f;
}

inline float valueNoise(float x, float y, int seed)
{
    const float fx = std::floor(x), fy = std::floor(y);
    const int ix = int(fx), iy = int(fy);
    float tx = x - fx, ty = y - fy;
    tx = tx * tx * (3 - 2 * tx);
    ty = ty * ty * (3 - 2 * ty);
    const float a = hash2(ix, iy, seed), b = hash2(ix + 1, iy, seed);
    const float c = hash2(ix, iy + 1, seed), d = hash2(ix + 1, iy + 1, seed);
    return (a + (b - a) * tx) + ((c + (d - c) * tx) - (a + (b - a) * tx)) * ty;
}

} // namespace

const ParamInfo &info(Param p) { return kParams[p]; }

float decode(float e)
{
    e = std::max(0.f, e);
    return e <= 0.04045f ? e / 12.92f : std::pow((e + 0.055f) / 1.055f, 2.4f);
}

float encode(float l)
{
    l = std::max(0.f, std::min(1.f, l));
    return l <= 0.0031308f ? l * 12.92f : 1.055f * std::pow(l, 1.f / 2.4f) - 0.055f;
}

// ======================================================================= settings

Settings::Settings(bool raw)
{
    for (int i = 0; i < ParamCount; ++i) v[i] = raw ? kParams[i].rawDef : kParams[i].def;
    for (Curve &c : curve) c = kLinear;
}

bool Settings::operator==(const Settings &o) const
{
    for (int i = 0; i < ParamCount; ++i)
        if (std::abs(v[i] - o.v[i]) > 1e-9) return false;
    for (int i = 0; i < 4; ++i)
        if (curve[i] != o.curve[i]) return false;
    return treatment == o.treatment && profile == o.profile && wbMode == o.wbMode
        && pcvStyle == o.pcvStyle && removeCA == o.removeCA;
}

std::string Settings::curveToString(const Curve &c)
{
    std::ostringstream s;
    for (size_t i = 0; i < c.size(); ++i) {
        if (i) s << ';';
        s << c[i].first << ',' << c[i].second;
    }
    return s.str();
}

Curve Settings::curveFromString(const std::string &s)
{
    Curve c;
    std::stringstream ss(s);
    std::string item;
    while (std::getline(ss, item, ';')) {
        const size_t comma = item.find(',');
        if (comma == std::string::npos) continue;
        try {
            const double x = std::stod(item.substr(0, comma)), y = std::stod(item.substr(comma + 1));
            c.emplace_back(std::min(255.0, std::max(0.0, x)), std::min(255.0, std::max(0.0, y)));
        } catch (...) {
        }
    }
    std::sort(c.begin(), c.end());
    if (c.size() < 2) c = kLinear;
    return c;
}

static const char *const kCurveKeys[4] = {"curve_rgb", "curve_red", "curve_green", "curve_blue"};

std::map<std::string, std::string> Settings::toMap() const
{
    std::map<std::string, std::string> m;
    const Settings d(false);
    for (int i = 0; i < ParamCount; ++i) {
        std::ostringstream s;
        s << v[i];
        m[kParams[i].key] = s.str();
    }
    for (int i = 0; i < 4; ++i)
        if (curve[i] != kLinear) m[kCurveKeys[i]] = curveToString(curve[i]);
    m["treatment"] = std::to_string(treatment);
    m["profile"] = std::to_string(profile);
    m["wb_mode"] = std::to_string(wbMode);
    m["pcv_style"] = std::to_string(pcvStyle);
    m["remove_ca"] = removeCA ? "1" : "0";
    return m;
}

Settings Settings::fromMap(const std::map<std::string, std::string> &m, bool raw)
{
    Settings s(raw);
    auto num = [&](const char *key, double &out) {
        auto it = m.find(key);
        if (it == m.end()) return;
        try { out = std::stod(it->second); } catch (...) {}
    };
    for (int i = 0; i < ParamCount; ++i) {
        num(kParams[i].key, s.v[i]);
        s.v[i] = std::min(kParams[i].max, std::max(kParams[i].min, s.v[i]));
    }
    for (int i = 0; i < 4; ++i) {
        auto it = m.find(kCurveKeys[i]);
        if (it != m.end()) s.curve[i] = curveFromString(it->second);
    }
    double d;
    d = s.treatment; num("treatment", d); s.treatment = int(d) ? BlackWhite : Color;
    d = s.profile; num("profile", d); s.profile = std::min(int(ProfileCount) - 1, std::max(0, int(d)));
    d = s.wbMode; num("wb_mode", d); s.wbMode = std::min(2, std::max(0, int(d)));
    d = s.pcvStyle; num("pcv_style", d); s.pcvStyle = std::min(2, std::max(0, int(d)));
    d = s.removeCA ? 1 : 0; num("remove_ca", d); s.removeCA = d != 0;
    return s;
}

Curve curvePreset(CurvePreset p)
{
    switch (p) {
    case CurveMedium: return {{0, 0}, {64, 56}, {128, 128}, {192, 196}, {255, 255}};
    case CurveStrong: return {{0, 0}, {64, 48}, {128, 128}, {192, 208}, {255, 255}};
    default: return kLinear;
    }
}

// ======================================================================= analysis

Analysis analyse(const SourceView &src, bool threads)
{
    Analysis a;
    if (src.w <= 0 || src.h <= 0) return a;
    const Tables &T = tables();
    const int L = std::max(src.w, src.h);
    const double k = std::min(1.0, 1024.0 / L);
    a.gw = std::max(1, int(std::lround(src.w * k)));
    a.gh = std::max(1, int(std::lround(src.h * k)));
    const int gw = a.gw, gh = a.gh;
    const size_t n = size_t(gw) * gh;
    std::vector<float> R(n), G(n), B(n);

    // area average in linear light
    parallelFor(gh, [&](int gy) {
        const int y0 = int(std::floor(double(gy) * src.h / gh));
        const int y1 = std::max(y0 + 1, int(std::floor(double(gy + 1) * src.h / gh)));
        const int ystep = std::max(1, (y1 - y0) / 4);
        for (int gx = 0; gx < gw; ++gx) {
            const int x0 = int(std::floor(double(gx) * src.w / gw));
            const int x1 = std::max(x0 + 1, int(std::floor(double(gx + 1) * src.w / gw)));
            const int xstep = std::max(1, (x1 - x0) / 4);
            double r = 0, g = 0, b = 0;
            int cnt = 0;
            for (int y = y0; y < std::min(y1, src.h); y += ystep)
                for (int x = x0; x < std::min(x1, src.w); x += xstep) {
                    b += T.dec16[src.at(0, x, y)];
                    g += T.dec16[src.at(1, x, y)];
                    r += T.dec16[src.at(2, x, y)];
                    ++cnt;
                }
            const size_t i = size_t(gy) * gw + gx;
            const double inv = cnt ? 1.0 / cnt : 0;
            R[i] = float(r * inv); G[i] = float(g * inv); B[i] = float(b * inv);
        }
    }, threads, 8);

    a.logY.resize(n);
    std::vector<float> Y(n);
    for (size_t i = 0; i < n; ++i) {
        Y[i] = lumaLin(R[i], G[i], B[i]);
        a.logY[i] = std::log2(std::max(Y[i], 1e-5f));
    }
    const int G0 = std::max(gw, gh);
    std::vector<float> aL, bL, aM, bM;
    guidedCoefficients(a.logY, gw, gh, std::max(1, int(std::lround(0.04 * G0))), 0.6f, aL, bL);
    guidedCoefficients(a.logY, gw, gh, std::max(1, int(std::lround(0.012 * G0))), 0.15f, aM, bM);

    // air light: brightest 0.1% of the dark channel
    std::vector<float> dc(n), tmp;
    for (size_t i = 0; i < n; ++i) dc[i] = std::min(R[i], std::min(G[i], B[i]));
    std::vector<float> dcb(n);
    boxBlur(dc.data(), dcb.data(), gw, gh, std::max(1, int(std::lround(0.008 * G0))), tmp);
    {
        std::vector<size_t> idx(n);
        for (size_t i = 0; i < n; ++i) idx[i] = i;
        const size_t top = std::max<size_t>(1, n / 1000);
        std::nth_element(idx.begin(), idx.begin() + std::ptrdiff_t(top), idx.end(),
                         [&](size_t l, size_t r) { return dcb[l] > dcb[r]; });
        double ar = 0, ag = 0, ab = 0;
        for (size_t i = 0; i < top; ++i) { ar += R[idx[i]]; ag += G[idx[i]]; ab += B[idx[i]]; }
        a.airLight[0] = float(std::max(0.05, ar / top));
        a.airLight[1] = float(std::max(0.05, ag / top));
        a.airLight[2] = float(std::max(0.05, ab / top));
    }
    std::vector<float> dn(n);
    for (size_t i = 0; i < n; ++i)
        dn[i] = std::min(R[i] / a.airLight[0], std::min(G[i] / a.airLight[1], B[i] / a.airLight[2]));
    std::vector<float> dnb(n);
    boxBlur(dn.data(), dnb.data(), gw, gh, std::max(1, int(std::lround(0.008 * G0))), tmp);
    std::vector<float> da, db;
    guidedCoefficients(dnb, gw, gh, std::max(1, int(std::lround(0.02 * G0))), 0.01f, da, db);
    a.dark.resize(n);
    for (size_t i = 0; i < n; ++i) a.dark[i] = clampf(da[i] * dnb[i] + db[i], 0, 1);

    a.aL = std::move(aL); a.bL = std::move(bL);
    a.aM = std::move(aM); a.bM = std::move(bM);
    a.packed.resize(n * 5);
    for (size_t i = 0; i < n; ++i) {
        a.packed[i * 5 + 0] = a.aL[i]; a.packed[i * 5 + 1] = a.bL[i];
        a.packed[i * 5 + 2] = a.aM[i]; a.packed[i * 5 + 3] = a.bM[i];
        a.packed[i * 5 + 4] = a.dark[i];
    }

    // statistics
    {
        std::vector<float> s = Y;
        auto pct = [&](double p) {
            const size_t k = std::min(n - 1, size_t(p * double(n - 1)));
            std::nth_element(s.begin(), s.begin() + std::ptrdiff_t(k), s.end());
            return s[k];
        };
        a.p005 = pct(0.005); a.p05 = pct(0.05); a.p50 = pct(0.5); a.p95 = pct(0.95); a.p995 = pct(0.995);
        double sr = 0, sg = 0, sb = 0;
        int c = 0;
        for (size_t i = 0; i < n; ++i) {
            if (Y[i] < a.p05 || Y[i] > a.p95 || std::max(R[i], std::max(G[i], B[i])) > 0.98f) continue;
            sr += R[i]; sg += G[i]; sb += B[i]; ++c;
        }
        if (c > 0) { a.greyR = float(sr / c); a.greyG = float(sg / c); a.greyB = float(sb / c); }
    }

    // lateral chromatic aberration: scale of R and B against G that best lines up edges
    {
        const double cx = gw / 2.0, cy = gh / 2.0;
        auto sample = [&](const std::vector<float> &P, double x, double y) {
            x = std::min(double(gw - 1), std::max(0.0, x));
            y = std::min(double(gh - 1), std::max(0.0, y));
            const int ix = std::min(gw - 2, int(x)), iy = std::min(gh - 2, int(y));
            if (gw < 2 || gh < 2) return P[0];
            const float fx = float(x - ix), fy = float(y - iy);
            const float *p = P.data() + size_t(iy) * gw + ix;
            return (p[0] * (1 - fx) + p[1] * fx) * (1 - fy) + (p[gw] * (1 - fx) + p[gw + 1] * fx) * fy;
        };
        struct Pt { int x, y; float wgt; };
        std::vector<Pt> pts;
        const double maxR = std::hypot(cx, cy);
        for (int y = 1; y + 1 < gh; y += 1)
            for (int x = 1; x + 1 < gw; x += 1) {
                const double rr = std::hypot(x - cx, y - cy) / maxR;
                if (rr < 0.4) continue;
                const size_t i = size_t(y) * gw + x;
                const float gx = G[i + 1] - G[i - 1], gy = G[i + gw] - G[i - gw];
                const float m = gx * gx + gy * gy;
                if (m > 0.004f) pts.push_back({x, y, float(rr)});
            }
        if (pts.size() > 60000) {
            std::vector<Pt> keep;
            const size_t step = pts.size() / 60000 + 1;
            for (size_t i = 0; i < pts.size(); i += step) keep.push_back(pts[i]);
            pts.swap(keep);
        }
        const double mr = a.greyR / std::max(1e-4f, a.greyG), mb = a.greyB / std::max(1e-4f, a.greyG);
        auto best = [&](const std::vector<float> &C, double norm) {
            double bestS = 0, bestE = 1e300;
            for (int k2 = -16; k2 <= 16; ++k2) {
                const double s = k2 * 0.00025;
                double e = 0;
                for (const Pt &p : pts) {
                    const float v = sample(C, cx + (p.x - cx) * (1 + s), cy + (p.y - cy) * (1 + s));
                    const double dlt = v / norm - G[size_t(p.y) * gw + p.x];
                    e += dlt * dlt;
                }
                if (e < bestE) { bestE = e; bestS = s; }
            }
            return float(bestS);
        };
        if (pts.size() > 200) {
            a.caRed = best(R, mr);
            a.caBlue = best(B, mb);
        }
    }
    return a;
}

// ======================================================================= tables

namespace {
double parametric(double x, const double edges[5], const double reg[4])
{
    double off = 0;
    for (int r = 0; r < 4; ++r) {
        if (reg[r] == 0) continue;
        const double lo = edges[r], hi = edges[r + 1];
        const double c = (lo + hi) / 2, half = (hi - lo) / 2 + 0.12;
        const double d = std::abs(x - c) / half;
        if (d < 1) off += reg[r] / 100.0 * 0.22 * (0.5 + 0.5 * std::cos(d * M_PI));
    }
    x += off * std::min(1.0, x * 8) * std::min(1.0, (1.0 - x) * 8);
    return std::min(1.0, std::max(0.0, x));
}
} // namespace

std::vector<float> curveForDisplay(const Settings &s, int n, bool withPointCurve)
{
    const double *v = s.v;
    double sp[3] = {v[PcSplit1] / 100.0, v[PcSplit2] / 100.0, v[PcSplit3] / 100.0};
    std::sort(sp, sp + 3);
    const double edges[5] = {0.0, sp[0], sp[1], sp[2], 1.0};
    const double reg[4] = {v[PcShadows], v[PcDarks], v[PcLights], v[PcHighlights]};
    const std::vector<float> rgb = sampleCurve(s.curve[0], 1024);
    std::vector<float> out(static_cast<size_t>(n));
    float prev = 0;
    for (int i = 0; i < n; ++i) {
        double x = parametric(double(i) / (n - 1), edges, reg);
        if (withPointCurve) x = lookup(rgb, float(x));
        prev = std::max(prev, float(x));
        out[size_t(i)] = prev;
    }
    return out;
}

std::vector<float> pointCurve(const Curve &c, int n) { return sampleCurve(c, n); }

Prepared prepare(const Settings &s, const Analysis &a)
{
    (void)a;
    Prepared p;
    p.s = s;
    const double *v = s.v;

    // white balance (relative, -100..100) + exposure, luminance kept
    {
        const float t = float(v[Temperature] / 100.0), g = float(v[Tint] / 100.0);
        float r = std::exp2(0.5f * t), gg = std::exp2(-0.35f * g), b = std::exp2(-0.5f * t);
        const float y = lumaLin(r, gg, b);
        const float ev = std::exp2(float(v[Exposure]));
        p.gain[0] = r / y * ev; p.gain[1] = gg / y * ev; p.gain[2] = b / y * ev;
    }

    // ---- 1D tone table: log2 luminance (-16..4) -> encoded tone -> linear luminance.
    // Indexing by log2 keeps pow() out of the per-pixel loop.
    const int N = 4096;
    p.tone.resize(N + 1);
    double contrast = v[Contrast] / 100.0;
    if (s.profile == ProfileVivid) contrast += 0.15;
    if (s.profile == ProfileFlat) contrast -= 0.3;
    const double gamma = std::exp2(contrast * 0.8);
    const double pivot = 0.45;
    double sp[3] = {v[PcSplit1] / 100.0, v[PcSplit2] / 100.0, v[PcSplit3] / 100.0};
    std::sort(sp, sp + 3);
    const double edges[5] = {0.0, sp[0], sp[1], sp[2], 1.0};
    const double reg[4] = {v[PcShadows], v[PcDarks], v[PcLights], v[PcHighlights]};
    const std::vector<float> rgbCurve = sampleCurve(s.curve[0], 1024);
    const bool curveIdentity = s.curve[0] == kLinear;
    for (int i = 0; i <= N; ++i) {
        const double lg = -16.0 + 20.0 * i / N;
        double x = encodeExt(float(std::exp2(lg)));
        // Whites and Blacks move the end points
        x *= 1.0 + v[Whites] / 100.0 * 0.25;
        x += v[Blacks] / 100.0 * 0.06 * std::max(0.0, 1.0 - x);
        x = std::min(1.0, std::max(0.0, x));
        // Contrast: S curve around the pivot (identity at 0)
        if (gamma != 1.0) {
            if (x < pivot) x = pivot * std::pow(x / pivot, gamma);
            else x = 1.0 - (1.0 - pivot) * std::pow(std::max(0.0, (1.0 - x) / (1.0 - pivot)), gamma);
        }
        x = parametric(x, edges, reg);
        if (!curveIdentity) x = lookup(rgbCurve, float(x));
        p.tone[size_t(i)] = float(x);
    }
    for (int i = 1; i <= N; ++i) p.tone[size_t(i)] = std::max(p.tone[size_t(i)], p.tone[size_t(i) - 1]);
    for (int i = 0; i <= N; ++i) p.tone[size_t(i)] = decode(p.tone[size_t(i)]);

    // ---- 3D colour table
    p.monochrome = s.treatment == BlackWhite || s.profile == ProfileMonochrome;
    const int S = p.lutSize;
    p.lut.resize(size_t(S) * S * S * 3);
    const std::vector<float> cr = sampleCurve(s.curve[1], 1024), cg = sampleCurve(s.curve[2], 1024),
                             cb = sampleCurve(s.curve[3], 1024);
    const bool chanCurves = !(s.curve[1] == kLinear && s.curve[2] == kLinear && s.curve[3] == kLinear);
    float hueAdj[8], satAdj[8], lumAdj[8], grayAdj[8];
    for (int i = 0; i < 8; ++i) {
        hueAdj[i] = float(v[HueRed + i] / 100.0 * 30.0);
        satAdj[i] = float(v[SatRed + i] / 100.0);
        lumAdj[i] = float(v[LumRed + i] / 100.0);
        grayAdj[i] = float(v[GrayRed + i] / 100.0);
    }
    float profSat = 1.f;
    if (s.profile == ProfileVivid) profSat = 1.15f;
    if (s.profile == ProfileFlat) profSat = 0.88f;
    const float vib = float(v[Vibrance] / 100.0), sat = float(v[Saturation] / 100.0);
    const float calHue[3] = {float(v[CalRedHue] / 100.0 * 20), float(v[CalGreenHue] / 100.0 * 20), float(v[CalBlueHue] / 100.0 * 20)};
    const float calSat[3] = {float(v[CalRedSat] / 100.0), float(v[CalGreenSat] / 100.0), float(v[CalBlueSat] / 100.0)};
    const float shTint = float(v[CalShadowTint] / 100.0);
    const float hiHue = float(v[StHighHue]), hiSat = float(v[StHighSat] / 100.0);
    const float shHue = float(v[StShadowHue]), shSat = float(v[StShadowSat] / 100.0);
    const float balMid = 0.5f - float(v[StBalance] / 100.0) * 0.35f;
    float hiCol[3], shCol[3];
    hsvToRgb(hiHue, 1, 1, hiCol[0], hiCol[1], hiCol[2]);
    hsvToRgb(shHue, 1, 1, shCol[0], shCol[1], shCol[2]);
    for (int c = 0; c < 3; ++c) {
        // tint colours around zero, luminance neutral
        const float yh = lumaLin(hiCol[0], hiCol[1], hiCol[2]), ys = lumaLin(shCol[0], shCol[1], shCol[2]);
        (void)yh; (void)ys;
    }
    const float yHi = 0.2126f * hiCol[0] + 0.7152f * hiCol[1] + 0.0722f * hiCol[2];
    const float ySh = 0.2126f * shCol[0] + 0.7152f * shCol[1] + 0.0722f * shCol[2];

    const Tables &T = tables();
    for (int bi = 0; bi < S; ++bi)
        for (int gi = 0; gi < S; ++gi)
            for (int ri = 0; ri < S; ++ri) {
                float r = ri / float(S - 1), g = gi / float(S - 1), b = bi / float(S - 1);
                if (chanCurves) { r = lookup(cr, r); g = lookup(cg, g); b = lookup(cb, b); }
                // luminance to keep (linear)
                const float yOrig = lumaLin(decFast(T, r), decFast(T, g), decFast(T, b));
                float h, sv, vv;
                rgbToHsv(r, g, b, h, sv, vv);
                const float s0 = sv;
                // calibration: primaries move hue / saturation of colours near them
                {
                    const float wr = clampf(r - std::max(g, b), 0, 1), wg = clampf(g - std::max(r, b), 0, 1),
                                wb = clampf(b - std::max(r, g), 0, 1);
                    h += wr * calHue[0] + wg * calHue[1] + wb * calHue[2];
                    sv *= std::max(0.f, 1 + wr * calSat[0] + wg * calSat[1] + wb * calSat[2]);
                }
                float w[8];
                hueWeights(h, w);
                float dh = 0, ds = 0, dl = 0, dg = 0;
                for (int i = 0; i < 8; ++i) { dh += w[i] * hueAdj[i]; ds += w[i] * satAdj[i]; dl += w[i] * lumAdj[i]; dg += w[i] * grayAdj[i]; }
                h += dh;
                sv *= std::max(0.f, 1 + ds);
                // Vibrance (protects skin and already saturated colours) then Saturation
                if (vib != 0) {
                    const float hh = std::fmod(h + 360.f, 360.f);
                    const float skin = vib > 0 ? std::exp(-((hh - 25) / 22) * ((hh - 25) / 22)) * 0.6f : 0.f;
                    sv *= std::max(0.f, 1 + vib * (1 - sv) * (1 - skin));
                }
                sv *= std::max(0.f, 1 + sat) * profSat;
                sv = clampf(sv, 0, 1);
                float nr, ng, nb;
                hsvToRgb(h, sv, vv, nr, ng, nb);
                // back to the original luminance, then the HSL luminance change
                float lr = decFast(T, nr), lg = decFast(T, ng), lb = decFast(T, nb);
                const float yNow = std::max(1e-6f, lumaLin(lr, lg, lb));
                float yTarget = yOrig * std::exp2(dl * 1.2f * s0);
                if (p.monochrome) {
                    const float gy = clampf(yOrig * std::exp2(dg * 1.6f * s0), 0, 1);
                    lr = lg = lb = gy;
                } else {
                    const float k = yTarget / yNow;
                    lr *= k; lg *= k; lb *= k;
                    const float mx = std::max(lr, std::max(lg, lb));
                    if (mx > 1) {
                        yTarget = std::min(1.f, yTarget);
                        const float f = (1 - yTarget) / std::max(1e-6f, mx - yTarget);
                        lr = yTarget + (lr - yTarget) * f; lg = yTarget + (lg - yTarget) * f; lb = yTarget + (lb - yTarget) * f;
                    }
                }
                float er = encFast(T, lr), eg = encFast(T, lg), eb = encFast(T, lb);
                // calibration shadow tint (green - magenta) in the shadows
                if (shTint != 0) {
                    const float L = 0.2126f * er + 0.7152f * eg + 0.0722f * eb;
                    const float wsh = (1 - L) * (1 - L) * 0.06f * shTint;
                    er += wsh * 0.5f; eb += wsh * 0.5f; eg -= wsh;
                }
                // Split Toning
                if (hiSat > 0 || shSat > 0) {
                    const float L = clampf(0.2126f * er + 0.7152f * eg + 0.0722f * eb, 0, 1);
                    const float wh = smoothstep(balMid - 0.35f, balMid + 0.35f, L);
                    const float ws = 1 - wh;
                    const float env = 4 * L * (1 - L) * 0.6f + 0.4f * (1 - std::abs(2 * L - 1));
                    const float kh = hiSat * wh * env * 0.35f, ks = shSat * ws * env * 0.35f;
                    er += kh * (hiCol[0] - yHi) + ks * (shCol[0] - ySh);
                    eg += kh * (hiCol[1] - yHi) + ks * (shCol[1] - ySh);
                    eb += kh * (hiCol[2] - yHi) + ks * (shCol[2] - ySh);
                }
                float *o = p.lut.data() + ((size_t(bi) * S + gi) * S + ri) * 3;
                o[0] = clampf(er, 0, 1); o[1] = clampf(eg, 0, 1); o[2] = clampf(eb, 0, 1);
            }

    p.needsGeometry = v[LensDistortion] != 0 || s.removeCA;
    return p;
}

int margin(const Prepared &p, const Frame &f)
{
    const double *v = p.s.v;
    const double L = std::max(f.imageW, f.imageH);
    int m = 2;
    if (v[Texture] != 0 || v[DefringePurple] > 0 || v[DefringeGreen] > 0)
        m = std::max(m, int(std::lround(std::max(1.0, 0.0012 * L * f.scale))) + 2);
    if (v[SharpenAmount] > 0) m = std::max(m, int(std::ceil(3 * v[SharpenRadius] * f.scale)) + 3);
    if (v[NrLuminance] > 0) m = std::max(m, int(std::lround((1 + 3 * v[NrLuminance] / 100.0) * std::max(0.35, f.scale))) + 2);
    if (v[NrColor] > 0) m = std::max(m, int(std::lround((2 + 10 * v[NrColor] / 100.0) * std::max(0.35, f.scale))) + 2);
    return m;
}

// ======================================================================= render

namespace {

struct Ctx {
    const SourceView *src;
    const Analysis *a;
    const Prepared *p;
    Frame f;
    ViewMode mode;
    const Tables *T;
    const float *packed = nullptr;   // aL bL aM bM dark per grid cell
    double cx, cy, halfDiag;     // full-size coordinates
    float k1;                    // distortion
    float caR, caB;
    int rT, rN, rC;
    float sigma;
    bool tex, sharp, nrl, nrc, fringe, lensVig, dehaze, pcv, grain, geom;
    int iox = 0, ioy = 0;            // integer source offset (no geometry)
};

inline void sampleGrid(const Ctx &c, float gx, float gy, float out[5])
{
    const Analysis &a = *c.a;
    gx = clampf(gx, 0, float(a.gw - 1));
    gy = clampf(gy, 0, float(a.gh - 1));
    const int ix = std::min(std::max(0, a.gw - 2), int(gx)), iy = std::min(std::max(0, a.gh - 2), int(gy));
    const float fx = a.gw > 1 ? gx - ix : 0, fy = a.gh > 1 ? gy - iy : 0;
    const int dx = a.gw > 1 ? 5 : 0;
    const size_t rowStep = a.gh > 1 ? size_t(a.gw) * 5 : 0;
    const float *p0 = c.packed + (size_t(iy) * a.gw + ix) * 5;
    const float *p1 = p0 + rowStep;
    for (int k = 0; k < 5; ++k) {
        const float top = p0[k] + (p0[k + dx] - p0[k]) * fx;
        const float bot = p1[k] + (p1[k + dx] - p1[k]) * fx;
        out[k] = top + (bot - top) * fy;
    }
}

inline float srcLin(const Ctx &c, int ch, double sx, double sy)
{
    const SourceView &s = *c.src;
    sx = std::min(double(s.w - 1), std::max(0.0, sx));
    sy = std::min(double(s.h - 1), std::max(0.0, sy));
    const int ix = std::min(std::max(0, s.w - 2), int(sx)), iy = std::min(std::max(0, s.h - 2), int(sy));
    const float fx = s.w > 1 ? float(sx - ix) : 0, fy = s.h > 1 ? float(sy - iy) : 0;
    const int jx = s.w > 1 ? ix + 1 : ix, jy = s.h > 1 ? iy + 1 : iy;
    const float *d = c.T->dec16;
    const float a = d[s.at(ch, ix, iy)], b = d[s.at(ch, jx, iy)], e = d[s.at(ch, ix, jy)], g = d[s.at(ch, jx, jy)];
    return (a + (b - a) * fx) + ((e + (g - e) * fx) - (a + (b - a) * fx)) * fy;
}

void renderBand(const Ctx &c, int x0, int x1, int by0, int by1, int M,
                const std::function<void(int, const float *, int)> &sink)
{
    const SourceView &S = *c.src;
    const Prepared &P = *c.p;
    const double *v = P.s.v;
    const Tables &T = *c.T;
    const int bw = (x1 - x0) + 2 * M, bh = (by1 - by0) + 2 * M;
    const int bx = x0 - M, byy = by0 - M;
    const size_t n = size_t(bw) * bh;
    std::unique_ptr<float[]> buf(new float[n * 6]);
    float *R = buf.get(), *G = R + n, *B = G + n, *A = B + n, *I0 = A + n, *Y1 = I0 + n;
    std::vector<float> tmp;

    const double sc = c.f.scale;
    // ---- stage A: source (with lens geometry), white balance, exposure, lens vignetting, dehaze
    for (int j = 0; j < bh; ++j) {
        const int Yr = byy + j;
        const double uy = (Yr + 0.5) / sc;
        float g5[5];
        for (int i = 0; i < bw; ++i) {
            const int Xr = bx + i;
            const double ux = (Xr + 0.5) / sc;
            const size_t k = size_t(j) * bw + i;
            float r, g, b, al;
            if (c.geom) {
                const double dx = ux - c.cx, dy = uy - c.cy;
                const double rn2 = (dx * dx + dy * dy) / (c.halfDiag * c.halfDiag);
                const double fct = 1.0 + c.k1 * rn2;
                auto at = [&](double s2, int ch) {
                    const double qx = (c.cx + dx * fct * s2) * sc - 0.5 - S.ox;
                    const double qy = (c.cy + dy * fct * s2) * sc - 0.5 - S.oy;
                    return srcLin(c, ch, qx, qy);
                };
                g = at(1.0, 1);
                r = c.caR != 0 ? at(1.0 + c.caR, 2) : at(1.0, 2);
                b = c.caB != 0 ? at(1.0 + c.caB, 0) : at(1.0, 0);
                const double qx = (c.cx + dx * fct) * sc - 0.5 - S.ox, qy = (c.cy + dy * fct) * sc - 0.5 - S.oy;
                const int ax = std::min(S.w - 1, std::max(0, int(std::lround(qx)))), ay = std::min(S.h - 1, std::max(0, int(std::lround(qy))));
                al = S.at(3, ax, ay) / 65535.f;
            } else {
                const int sx = std::min(S.w - 1, std::max(0, Xr - c.iox)),
                          sy = std::min(S.h - 1, std::max(0, Yr - c.ioy));
                b = T.dec16[S.at(0, sx, sy)];
                g = T.dec16[S.at(1, sx, sy)];
                r = T.dec16[S.at(2, sx, sy)];
                al = S.at(3, sx, sy) / 65535.f;
            }
            I0[k] = fastLog2(std::max(lumaLin(r, g, b), 1e-5f));
            r *= P.gain[0]; g *= P.gain[1]; b *= P.gain[2];
            if (c.lensVig) {
                const double rn = std::hypot(ux - c.cx, uy - c.cy) / c.halfDiag;
                const double m0 = v[LensVignetteMid] / 100.0 * 0.8;
                const double t = std::max(0.0, (rn - m0) / std::max(0.05, 1.0 - m0));
                const float gain = float(1.0 + v[LensVignette] / 100.0 * t * t * 1.2);
                r *= gain; g *= gain; b *= gain;
            }
            if (c.dehaze) {
                sampleGrid(c, float(ux / c.f.imageW * c.a->gw - 0.5), float(uy / c.f.imageH * c.a->gh - 0.5), g5);
                const float kz = float(v[Dehaze] / 100.0);
                const float *Al = c.a->airLight;
                const float ev = std::exp2(float(v[Exposure]));
                if (kz > 0) {
                    const float t = std::max(0.1f, 1 - 0.95f * kz * g5[4]);
                    r = std::max(0.f, (r - Al[0] * ev * (1 - t)) / t);
                    g = std::max(0.f, (g - Al[1] * ev * (1 - t)) / t);
                    b = std::max(0.f, (b - Al[2] * ev * (1 - t)) / t);
                } else {
                    const float m = -kz * 0.5f * (1 - g5[4] * 0.5f);
                    r += (Al[0] * ev * 0.9f - r) * m;
                    g += (Al[1] * ev * 0.9f - g) * m;
                    b += (Al[2] * ev * 0.9f - b) * m;
                }
            }
            R[k] = r; G[k] = g; B[k] = b; A[k] = al;
            Y1[k] = std::max(lumaLin(r, g, b), 1e-6f);
        }
    }

    // ---- neighbourhoods
    std::vector<float> texB, gss, nrB, chR, chB, chG;
    if (c.tex || c.fringe) { texB.resize(n); boxBlur(I0, texB.data(), bw, bh, c.rT, tmp); }
    if (c.sharp) { gss.resize(n); gaussBlur(I0, gss.data(), bw, bh, c.sigma, tmp); }
    if (c.nrl) { nrB.resize(n); boxBlur(I0, nrB.data(), bw, bh, c.rN, tmp); }
    if (c.nrc) {
        std::vector<float> qr(n), qb(n), qg(n);
        for (size_t k = 0; k < n; ++k) { qr[k] = R[k] / Y1[k]; qg[k] = G[k] / Y1[k]; qb[k] = B[k] / Y1[k]; }
        chR.resize(n); chG.resize(n); chB.resize(n);
        boxBlur(qr.data(), chR.data(), bw, bh, c.rC, tmp);
        boxBlur(qg.data(), chG.data(), bw, bh, c.rC, tmp);
        boxBlur(qb.data(), chB.data(), bw, bh, c.rC, tmp);
    }

    // ---- per output pixel
    const int ow = x1 - x0;
    std::vector<float> row(size_t(ow) * 4);
    const int S3 = P.lutSize;
    const float hl = float(v[Highlights] / 100.0), sh = float(v[Shadows] / 100.0);
    const float cla = float(v[Clarity] / 100.0), txa = float(v[Texture] / 100.0);
    const float sAmt = float(v[SharpenAmount] / 100.0);
    const float sLim = float(0.04 + 0.5 * v[SharpenDetail] / 100.0);
    const float sMask = float(v[SharpenMasking] / 100.0);
    const float nrA = float(v[NrLuminance] / 100.0), nrDet = float(v[NrLumDetail] / 100.0),
                nrCon = float(v[NrLumContrast] / 100.0);
    const float ncA = float(v[NrColor] / 100.0), ncDet = float(v[NrColorDetail] / 100.0);
    const double L = std::max(c.f.imageW, c.f.imageH);
    const int gw = c.a->gw, gh = c.a->gh;
    std::vector<float> grow(size_t(gw) * 5);
    for (int j = M; j < bh - M; ++j) {
        const int Yr = byy + j;
        const double uy = (Yr + 0.5) / sc;
        {
            const float gy = clampf(float(uy / c.f.imageH * gh - 0.5), 0, float(gh - 1));
            const int iy = std::min(std::max(0, gh - 2), int(gy));
            const float fy = gh > 1 ? gy - iy : 0;
            const float *r0 = c.packed + size_t(iy) * gw * 5;
            const float *r1 = gh > 1 ? r0 + size_t(gw) * 5 : r0;
            const size_t q0 = size_t(std::max(0, int((float(x0) + 0.5f) * gw / c.f.imageW / sc) - 2)) * 5;
            const size_t q1 = size_t(std::min(gw, int((float(x1) + 0.5f) * gw / c.f.imageW / sc) + 3)) * 5;
            for (size_t q = q0; q < q1; ++q) grow[q] = r0[q] + (r1[q] - r0[q]) * fy;
        }
        const float gxs = float(gw / c.f.imageW / sc);
        for (int i = M; i < bw - M; ++i) {
            const size_t k = size_t(j) * bw + i;
            const int Xr = bx + i;
            const double ux = (Xr + 0.5) / sc;
            float g5[5];
            {
                const float gx = clampf((float(Xr) + 0.5f) * gxs - 0.5f, 0, float(gw - 1));
                const int ix = std::min(std::max(0, gw - 2), int(gx));
                const float fx = gw > 1 ? gx - ix : 0;
                const float *p0 = grow.data() + size_t(ix) * 5;
                const float *p1 = gw > 1 ? p0 + 5 : p0;
                for (int q = 0; q < 5; ++q) g5[q] = p0[q] + (p1[q] - p0[q]) * fx;
            }
            float r = R[k], g = G[k], b = B[k];
            const float i0 = I0[k];
            float y1 = Y1[k];
            const float l1 = fastLog2(y1);
            const float base0 = g5[0] * i0 + g5[1];
            const float d = l1 - i0;
            float base = base0 + d;
            const float detail = i0 - base0;
            base += hl * 1.6f * smoothstep(-3.2f, 0.2f, base) + sh * 1.8f * (1 - smoothstep(-6.5f, -2.2f, base));
            float nY = base + detail;
            if (cla != 0) {
                const float mid = 1 - std::min(1.f, std::abs((l1 + 2.4f) / 2.6f));
                nY += cla * 1.2f * mid * (i0 - (g5[2] * i0 + g5[3]));
            }
            float edge = 0;
            if (c.tex || c.fringe) edge = i0 - texB[k];
            if (c.tex) nY += clampf(txa * 1.5f * edge, -0.6f, 0.6f);
            float smask = 1;
            if (c.sharp) {
                float usm = clampf(i0 - gss[k], -sLim, sLim);
                if (sMask > 0) {
                    const size_t kl = k - 1, kr = k + 1, ku = k - size_t(bw), kd = k + size_t(bw);
                    const float gm = std::hypot(gss[kr] - gss[kl], gss[kd] - gss[ku]);
                    smask = smoothstep(sMask * 0.35f, sMask * 0.35f + 0.12f, gm);
                }
                nY += sAmt * 1.4f * usm * smask;
            }
            if (c.nrl) {
                const float dv = i0 - nrB[k];
                const float keep = smoothstep(0.08f, 0.5f, std::abs(dv)) * nrDet;
                nY -= nrA * (1 - keep) * dv * (1 - nrCon * 0.5f);
            }
            if (c.nrc) {
                const float keep = ncDet * 0.5f;
                const float m = ncA * (1 - keep);
                r = y1 * (r / y1 + (chR[k] - r / y1) * m);
                g = y1 * (g / y1 + (chG[k] - g / y1) * m);
                b = y1 * (b / y1 + (chB[k] - b / y1) * m);
                y1 = std::max(1e-6f, lumaLin(r, g, b));
            }
            if (c.fringe) {
                float h, s2, vv;
                rgbToHsv(r, g, b, h, s2, vv);
                const float near = smoothstep(0.05f, 0.35f, std::abs(edge));
                float f = 0;
                if (v[DefringePurple] > 0) {
                    const float lo = float(240 + v[DefringePurpleLo] * 0.9), hi = float(240 + v[DefringePurpleHi] * 0.9);
                    if (h >= lo && h <= hi) f = std::max(f, float(v[DefringePurple] / 20.0));
                }
                if (v[DefringeGreen] > 0) {
                    const float lo = float(60 + v[DefringeGreenLo] * 1.2), hi = float(60 + v[DefringeGreenHi] * 1.2);
                    if (h >= lo && h <= hi) f = std::max(f, float(v[DefringeGreen] / 20.0));
                }
                f *= near;
                if (f > 0) {
                    r = y1 + (r - y1) * (1 - f);
                    g = y1 + (g - y1) * (1 - f);
                    b = y1 + (b - y1) * (1 - f);
                }
            }
            // tone
            const float ti = clampf((nY + 16.f) * (4096.f / 20.f), 0.f, 4095.999f);
            const int tii = int(ti);
            const float yOut = P.tone[size_t(tii)] + (P.tone[size_t(tii) + 1] - P.tone[size_t(tii)]) * (ti - float(tii));
            const float kk = yOut / y1;
            r *= kk; g *= kk; b *= kk;
            const float mx = std::max(r, std::max(g, b));
            if (mx > 1) {
                const float f = (1 - yOut) / std::max(1e-6f, mx - yOut);
                r = yOut + (r - yOut) * f; g = yOut + (g - yOut) * f; b = yOut + (b - yOut) * f;
            }
            float er = encFast(T, r), eg = encFast(T, g), eb = encFast(T, b);
            // colour table (trilinear)
            {
                const float fr = er * (S3 - 1), fg = eg * (S3 - 1), fb = eb * (S3 - 1);
                const int ir = std::min(S3 - 2, int(fr)), ig = std::min(S3 - 2, int(fg)), ib = std::min(S3 - 2, int(fb));
                const float tr = fr - ir, tg = fg - ig, tb = fb - ib;
                const float *q = P.lut.data() + ((size_t(ib) * S3 + ig) * S3 + ir) * 3;
                const size_t dx = 3, dy = size_t(S3) * 3, dz = size_t(S3) * S3 * 3;
                float o[3];
                for (int ch = 0; ch < 3; ++ch) {
                    const float c000 = q[ch], c100 = q[dx + ch];
                    const float c010 = q[dy + ch], c110 = q[dy + dx + ch];
                    const float c001 = q[dz + ch], c101 = q[dz + dx + ch];
                    const float c011 = q[dz + dy + ch], c111 = q[dz + dy + dx + ch];
                    const float x00 = c000 + (c100 - c000) * tr, x10 = c010 + (c110 - c010) * tr;
                    const float x01 = c001 + (c101 - c001) * tr, x11 = c011 + (c111 - c011) * tr;
                    const float y0 = x00 + (x10 - x00) * tg, y1b = x01 + (x11 - x01) * tg;
                    o[ch] = y0 + (y1b - y0) * tb;
                }
                er = o[0]; eg = o[1]; eb = o[2];
            }
            // Post Crop Vignetting
            if (c.pcv) {
                const double dx = (ux - c.cx) / (c.f.imageW / 2), dy = (uy - c.cy) / (c.f.imageH / 2);
                const double round = v[PcvRoundness] / 100.0;
                double rr;
                if (round >= 0) {
                    const double ar = c.f.imageW / c.f.imageH;
                    const double ex = dx, ey = dy * (1.0 + round * (1.0 / ar - 1.0));
                    rr = std::hypot(ex, ey) / 1.4142;
                } else {
                    const double pw = 2.0 + (-round) * 6.0;
                    rr = std::pow(std::pow(std::abs(dx), pw) + std::pow(std::abs(dy), pw), 1.0 / pw) / std::pow(2.0, 1.0 / pw);
                }
                const double start = v[PcvMidpoint] / 100.0 * 0.9;
                const double feather = 0.02 + v[PcvFeather] / 100.0 * 0.9;
                const float t = smoothstep(float(start), float(start + feather), float(rr));
                const float amt = float(v[PcvAmount] / 100.0);
                if (P.s.pcvStyle == PaintOverlay) {
                    const float tgt = amt < 0 ? 0.f : 1.f;
                    const float m = std::abs(amt) * t;
                    er += (tgt - er) * m; eg += (tgt - eg) * m; eb += (tgt - eb) * m;
                } else {
                    float fct = 1 + amt * t;
                    if (P.s.pcvStyle == HighlightPriority && amt < 0) {
                        const float Le = 0.2126f * er + 0.7152f * eg + 0.0722f * eb;
                        const float protect = float(v[PcvHighlights] / 100.0) * smoothstep(0.6f, 1.0f, Le);
                        fct = fct + (1 - fct) * protect;
                    }
                    if (P.s.pcvStyle == ColorPriority) {
                        const float Le = 0.2126f * er + 0.7152f * eg + 0.0722f * eb;
                        const float nL = clampf(Le * fct, 0, 1);
                        er += nL - Le; eg += nL - Le; eb += nL - Le;
                    } else {
                        er *= fct; eg *= fct; eb *= fct;
                        if (amt > 0) { er += (1 - er) * amt * t * 0.5f; eg += (1 - eg) * amt * t * 0.5f; eb += (1 - eb) * amt * t * 0.5f; }
                    }
                }
            }
            // Grain (in full-size pixels, so the preview matches the result)
            if (c.grain) {
                const double px = 1.0 + v[GrainSize] / 100.0 * 4.0 * std::max(1.0, L / 3000.0);
                const float n1 = valueNoise(float(ux / px), float(uy / px), 17);
                const float n2 = valueNoise(float(ux / px * 2.3), float(uy / px * 2.3), 91);
                const float rough = float(v[GrainRoughness] / 100.0);
                const float nz = n1 * (1 - rough) + n2 * rough;
                const float Le = 0.2126f * er + 0.7152f * eg + 0.0722f * eb;
                const float a2 = float(v[GrainAmount] / 100.0) * 0.12f * nz * (0.35f + 2.6f * Le * (1 - Le));
                er += a2; eg += a2; eb += a2;
            }
            er = clampf(er, 0, 1); eg = clampf(eg, 0, 1); eb = clampf(eb, 0, 1);
            switch (c.mode) {
            case ViewClipHigh: {
                const float pr = (er >= 0.999f) ? 1.f : 0.f, pg = (eg >= 0.999f) ? 1.f : 0.f, pb = (eb >= 0.999f) ? 1.f : 0.f;
                er = pr; eg = pg; eb = pb;
                break;
            }
            case ViewClipLow: {
                er = (er <= 0.001f) ? 0.f : 1.f; eg = (eg <= 0.001f) ? 0.f : 1.f; eb = (eb <= 0.001f) ? 0.f : 1.f;
                break;
            }
            case ViewSharpenMask: er = eg = eb = smask; break;
            case ViewSharpenGray:
            case ViewNoiseGray: { const float Le = 0.2126f * er + 0.7152f * eg + 0.0722f * eb; er = eg = eb = Le; break; }
            default: break;
            }
            float *o = row.data() + size_t(i - M) * 4;
            o[0] = er; o[1] = eg; o[2] = eb; o[3] = A[k];
        }
        sink(Yr, row.data(), ow);
    }
}

} // namespace

void render(const SourceView &src, const Analysis &a, const Prepared &p, const Frame &f,
            int x0, int y0, int x1, int y1,
            const std::function<void(int, const float *, int)> &sink,
            bool threads, ViewMode mode, const std::function<bool()> &cancelled)
{
    if (x1 <= x0 || y1 <= y0 || !a.valid() || src.w <= 0 || src.h <= 0) return;
    Ctx c;
    c.src = &src; c.a = &a; c.p = &p; c.f = f; c.mode = mode; c.T = &tables();
    c.packed = a.packed.data();
    const double *v = p.s.v;
    c.cx = f.imageW / 2; c.cy = f.imageH / 2;
    c.halfDiag = std::max(1.0, std::hypot(f.imageW, f.imageH) / 2);
    c.k1 = float(-v[LensDistortion] / 100.0 * 0.15);
    c.caR = p.s.removeCA ? -a.caRed : 0;
    c.caB = p.s.removeCA ? -a.caBlue : 0;
    const double L = std::max(f.imageW, f.imageH);
    c.rT = std::max(1, int(std::lround(0.0012 * L * f.scale)));
    c.rN = std::max(1, int(std::lround((1 + 3 * v[NrLuminance] / 100.0) * std::max(0.35, f.scale))));
    c.rC = std::max(1, int(std::lround((2 + 10 * v[NrColor] / 100.0) * std::max(0.35, f.scale))));
    c.sigma = float(std::max(0.3, v[SharpenRadius] * f.scale));
    c.tex = v[Texture] != 0;
    c.sharp = v[SharpenAmount] > 0 && v[SharpenRadius] * f.scale >= 0.3;
    c.nrl = v[NrLuminance] > 0;
    c.nrc = v[NrColor] > 0;
    c.fringe = v[DefringePurple] > 0 || v[DefringeGreen] > 0;
    c.lensVig = v[LensVignette] != 0;
    c.dehaze = v[Dehaze] != 0;
    c.pcv = v[PcvAmount] != 0;
    c.grain = v[GrainAmount] > 0;
    c.geom = p.needsGeometry;
    c.iox = int(std::lround(src.ox));
    c.ioy = int(std::lround(src.oy));
    if (mode == ViewSharpenMask && !c.sharp) c.mode = ViewNormal;
    const int M = margin(p, f);
    const int bandH = 48;
    const int bands = (y1 - y0 + bandH - 1) / bandH;
    parallelFor(bands, [&](int bi) {
        if (cancelled && cancelled()) return;
        const int b0 = y0 + bi * bandH;
        const int b1 = std::min(y1, b0 + bandH);
        renderBand(c, x0, x1, b0, b1, M, sink);
    }, threads);
}

// ======================================================================= auto

void autoTone(Settings &s, const Analysis &a)
{
    const double med = std::max(1e-4f, a.p50);
    const double ev = std::log2(0.16 / med) * 0.75;
    s.v[Exposure] = std::round(std::min(2.5, std::max(-2.5, ev)) * 20) / 20.0;
    const double gain = std::exp2(s.v[Exposure]);
    const double hiE = encode(float(std::min(1.0, a.p995 * gain)));
    const double loE = encode(float(a.p005 * gain));
    const double spread = encode(float(std::min(1.0, a.p95 * gain))) - encode(float(a.p05 * gain));
    s.v[Contrast] = std::round(std::min(40.0, std::max(-30.0, (0.7 - spread) * 80)));
    s.v[Highlights] = std::round(std::min(0.0, std::max(-70.0, -(hiE - 0.85) * 300)));
    s.v[Shadows] = std::round(std::min(60.0, std::max(0.0, (0.12 - loE) * 300)));
    s.v[Whites] = std::round(std::min(40.0, std::max(-40.0, (0.97 - hiE) * 150)));
    s.v[Blacks] = std::round(std::min(30.0, std::max(-40.0, (0.02 - loE) * 300)));
}

void whiteBalanceFrom(double r, double g, double b, double &temperature, double &tint)
{
    r = std::max(1e-5, r); g = std::max(1e-5, g); b = std::max(1e-5, b);
    const double t = std::log2(b / r);
    const double m = std::sqrt(r * b);
    const double gt = -std::log2(m / g) / 0.35;
    temperature = std::round(std::min(100.0, std::max(-100.0, t * 100)));
    tint = std::round(std::min(100.0, std::max(-100.0, gt * 100)));
}

void autoWhiteBalance(Settings &s, const Analysis &a)
{
    whiteBalanceFrom(a.greyR, a.greyG, a.greyB, s.v[Temperature], s.v[Tint]);
    s.wbMode = WbAuto;
}

void autoGrayMix(Settings &s)
{
    const double mix[8] = {-8, -12, -14, -18, -10, 6, 12, 4};
    for (int i = 0; i < 8; ++i) s.v[GrayRed + i] = mix[i];
}

// ======================================================================= .xmp

bool readXmpSettings(const std::string &x, Settings &s)
{
    bool any = false;
    auto value = [&](const std::string &key, std::string &out) {
        const std::string a = "crs:" + key + "=\"";
        size_t p = x.find(a);
        if (p != std::string::npos) {
            p += a.size();
            const size_t e = x.find('"', p);
            if (e == std::string::npos) return false;
            out = x.substr(p, e - p);
            return true;
        }
        const std::string b = "<crs:" + key + ">";
        p = x.find(b);
        if (p != std::string::npos) {
            p += b.size();
            const size_t e = x.find("</crs:" + key + ">", p);
            if (e == std::string::npos) return false;
            out = x.substr(p, e - p);
            return true;
        }
        return false;
    };
    auto num = [&](const char *key, Param prm, double scale = 1.0) {
        std::string v;
        if (!value(key, v)) return;
        try {
            const double d = std::stod(v) * scale;
            s.v[prm] = std::min(info(prm).max, std::max(info(prm).min, d));
            any = true;
        } catch (...) {}
    };
    num("IncrementalTemperature", Temperature);
    num("IncrementalTint", Tint);
    num("Exposure2012", Exposure); num("Contrast2012", Contrast);
    num("Highlights2012", Highlights); num("Shadows2012", Shadows);
    num("Whites2012", Whites); num("Blacks2012", Blacks);
    num("Texture", Texture); num("Clarity2012", Clarity); num("Dehaze", Dehaze);
    num("Vibrance", Vibrance); num("Saturation", Saturation);
    num("ParametricShadows", PcShadows); num("ParametricDarks", PcDarks);
    num("ParametricLights", PcLights); num("ParametricHighlights", PcHighlights);
    num("ParametricShadowSplit", PcSplit1); num("ParametricMidtoneSplit", PcSplit2); num("ParametricHighlightSplit", PcSplit3);
    num("Sharpness", SharpenAmount); num("SharpenRadius", SharpenRadius);
    num("SharpenDetail", SharpenDetail); num("SharpenEdgeMasking", SharpenMasking);
    num("LuminanceSmoothing", NrLuminance); num("LuminanceNoiseReductionDetail", NrLumDetail);
    num("LuminanceNoiseReductionContrast", NrLumContrast); num("ColorNoiseReduction", NrColor);
    num("ColorNoiseReductionDetail", NrColorDetail); num("ColorNoiseReductionSmoothness", NrColorSmooth);
    const char *names[8] = {"Red", "Orange", "Yellow", "Green", "Aqua", "Blue", "Purple", "Magenta"};
    for (int i = 0; i < 8; ++i) {
        num((std::string("HueAdjustment") + names[i]).c_str(), Param(HueRed + i));
        num((std::string("SaturationAdjustment") + names[i]).c_str(), Param(SatRed + i));
        num((std::string("LuminanceAdjustment") + names[i]).c_str(), Param(LumRed + i));
        num((std::string("GrayMixer") + names[i]).c_str(), Param(GrayRed + i));
    }
    num("SplitToningHighlightHue", StHighHue); num("SplitToningHighlightSaturation", StHighSat);
    num("SplitToningBalance", StBalance);
    num("SplitToningShadowHue", StShadowHue); num("SplitToningShadowSaturation", StShadowSat);
    num("LensManualDistortionAmount", LensDistortion);
    num("DefringePurpleAmount", DefringePurple); num("DefringePurpleHueLo", DefringePurpleLo); num("DefringePurpleHueHi", DefringePurpleHi);
    num("DefringeGreenAmount", DefringeGreen); num("DefringeGreenHueLo", DefringeGreenLo); num("DefringeGreenHueHi", DefringeGreenHi);
    num("VignetteAmount", LensVignette); num("VignetteMidpoint", LensVignetteMid);
    num("GrainAmount", GrainAmount); num("GrainSize", GrainSize); num("GrainFrequency", GrainRoughness);
    num("PostCropVignetteAmount", PcvAmount); num("PostCropVignetteMidpoint", PcvMidpoint);
    num("PostCropVignetteRoundness", PcvRoundness); num("PostCropVignetteFeather", PcvFeather);
    num("PostCropVignetteHighlightContrast", PcvHighlights);
    num("ShadowTint", CalShadowTint);
    num("RedHue", CalRedHue); num("RedSaturation", CalRedSat);
    num("GreenHue", CalGreenHue); num("GreenSaturation", CalGreenSat);
    num("BlueHue", CalBlueHue); num("BlueSaturation", CalBlueSat);
    std::string v;
    if (value("PostCropVignetteStyle", v)) { s.pcvStyle = std::min(2, std::max(0, std::atoi(v.c_str()) - 1)); any = true; }
    if (value("ConvertToGrayscale", v)) { s.treatment = (v == "True" || v == "true") ? BlackWhite : Color; any = true; }
    if (value("AutoLateralCA", v)) { s.removeCA = std::atoi(v.c_str()) != 0; any = true; }
    const char *curveKeys[4] = {"ToneCurvePV2012", "ToneCurvePV2012Red", "ToneCurvePV2012Green", "ToneCurvePV2012Blue"};
    for (int i = 0; i < 4; ++i) {
        std::string seq;
        if (!value(curveKeys[i], seq)) continue;
        Curve c;
        size_t p = 0;
        while ((p = seq.find("<rdf:li>", p)) != std::string::npos) {
            p += 8;
            const size_t e = seq.find("</rdf:li>", p);
            if (e == std::string::npos) break;
            const std::string item = seq.substr(p, e - p);
            const size_t comma = item.find(',');
            if (comma != std::string::npos) {
                try { c.emplace_back(std::stod(item.substr(0, comma)), std::stod(item.substr(comma + 1))); } catch (...) {}
            }
            p = e;
        }
        if (c.size() >= 2) { std::sort(c.begin(), c.end()); s.curve[i] = c; any = true; }
    }
    return any;
}

} // namespace IsDevelop
