/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "IsBigFilters.h"
#include "IsBlurKernels.h"
#include "IsFieldsWidget.h"

#include <QtMath>

#include <climits>
#include <cmath>

#include <filter/kis_filter_category_ids.h>
#include <kis_lod_transform.h>

using namespace IsFields;
using Planes = IsPlaneFilter::Planes;
using IsBlurKernels::clamp16;
using IsBlurKernels::KernelRun;

namespace {

inline double lodScale() { KisLodTransformScalar t(IsPlaneFilter::context().lod); return t.scale(1.0); }

inline unsigned mix32(unsigned h)
{
    h ^= h >> 16; h *= 0x7FEB352Du; h ^= h >> 15; h *= 0x846CA68Bu; h ^= h >> 16;
    return h;
}
inline float hash01(int x, int y, unsigned seed)
{
    return float(mix32(unsigned(x) * 0x9E3779B1u ^ mix32(unsigned(y) * 0x85EBCA77u + seed)) & 0xFFFFFF) / 16777216.f;
}

double cfg(const KisFilterConfigurationSP c, const char *k, double d) { return c ? c->getDouble(k, d) : d; }
int cfgi(const KisFilterConfigurationSP c, const char *k, int d) { return c ? c->getInt(k, d) : d; }

/// separable Gaussian-like blur (3 box passes) of a float plane, edges repeat
void boxPass(std::vector<float> &v, int w, int h, int r)
{
    if (r <= 0) return;
    std::vector<float> line(size_t(std::max(w, h)));
    const float k = 1.f / float(2 * r + 1);
    for (int y = 0; y < h; ++y) {
        float *row = &v[size_t(y) * w];
        double s = 0;
        for (int i = -r; i <= r; ++i) s += row[qBound(0, i, w - 1)];
        for (int x = 0; x < w; ++x) {
            line[x] = float(s) * k;
            s += row[std::min(x + r + 1, w - 1)] - row[std::max(x - r, 0)];
        }
        std::copy_n(line.data(), w, row);
    }
    for (int x = 0; x < w; ++x) {
        double s = 0;
        for (int i = -r; i <= r; ++i) s += v[size_t(qBound(0, i, h - 1)) * w + x];
        for (int y = 0; y < h; ++y) {
            line[y] = float(s) * k;
            s += v[size_t(std::min(y + r + 1, h - 1)) * w + x] - v[size_t(std::max(y - r, 0)) * w + x];
        }
        for (int y = 0; y < h; ++y) v[size_t(y) * w + x] = line[y];
    }
}
void gaussPlane(std::vector<float> &v, int w, int h, double sigma)
{
    if (sigma < 0.4) return;
    const int r = std::max(1, int(std::lround((std::sqrt(4.0 * sigma * sigma + 1.0) - 1) / 2)));
    for (int i = 0; i < 3; ++i) boxPass(v, w, h, r);
}
int gaussReach(double sigma) { return sigma < 0.4 ? 0 : 3 * std::max(1, int(std::lround((std::sqrt(4.0 * sigma * sigma + 1.0) - 1) / 2))) + 1; }

inline float bilin(const std::vector<float> &v, int w, int h, double x, double y)
{
    x = qBound(0.0, x, double(w - 1));
    y = qBound(0.0, y, double(h - 1));
    const int x0 = int(x), y0 = int(y);
    const int x1 = std::min(x0 + 1, w - 1), y1 = std::min(y0 + 1, h - 1);
    const float tx = float(x - x0), ty = float(y - y0);
    const size_t a = size_t(y0) * w, b = size_t(y1) * w;
    return (1 - ty) * ((1 - tx) * v[a + x0] + tx * v[a + x1]) + ty * ((1 - tx) * v[b + x0] + tx * v[b + x1]);
}

// ------------------------------------------------------------------ Oil Paint sizes

struct OilSizes { double tensor, colorLen, bristleLen; int pre; };
OilSizes oilSizes(const KisFilterConfigurationSP c, double scaleLod)
{
    const double styl = cfg(c, "stylization", 2.5), clean = cfg(c, "cleanliness", 5), sc = cfg(c, "scale", 1.0), bristle = cfg(c, "bristle", 3);
    OilSizes s;
    s.tensor = (1.5 + styl * 0.8) * sc * scaleLod;
    s.colorLen = (3 + clean * 3) * sc * scaleLod;
    s.bristleLen = (3 + bristle * 1.5) * sc * scaleLod;
    s.pre = int(std::lround(styl * 0.4 * sc * scaleLod));
    return s;
}

// ------------------------------------------------------------------ Lens Blur iris

/// polygon iris (\p sides, curvature 0..1 towards a circle, rotation degrees) as row runs of radius r
std::vector<KernelRun> irisKernel(int sides, double curvature, double rotation, int r)
{
    std::vector<KernelRun> runs;
    const double seg = 2 * M_PI / sides;
    const double rot = qDegreesToRadians(rotation) - M_PI / 2;
    for (int dy = -r; dy <= r; ++dy) {
        int start = INT_MIN;
        for (int dx = -r; dx <= r + 1; ++dx) {
            bool inside = false;
            if (dx <= r) {
                const double d = std::hypot(dx, dy);
                if (d <= 0.5) inside = true;
                else {
                    double a = std::atan2(double(dy), double(dx)) - rot;
                    a = a - std::floor(a / seg) * seg - seg / 2;
                    const double poly = std::cos(seg / 2) / std::cos(a);
                    const double edge = poly + curvature * (1.0 - poly);
                    inside = d <= (r + 0.5) * edge;
                }
            }
            if (inside && start == INT_MIN) start = dx;
            if (!inside && start != INT_MIN) { runs.push_back({dy, start, dx - 1}); start = INT_MIN; }
        }
    }
    if (runs.empty()) runs.push_back({0, 0, 0});
    return runs;
}

} // namespace

// ================================================================== registration

KoID IsBigFilter::idFor(Kind kind)
{
    switch (kind) {
    case OilPaint: return KoID("is_oil_paint", i18n("Oil Paint"));
    case LensBlur: return KoID("is_lens_blur", i18n("Lens Blur"));
    case LensCorrection: return KoID("is_lens_correction", i18n("Lens Correction"));
    case ShakeReduction: return KoID("is_shake_reduction", i18n("Shake Reduction"));
    }
    return KoID();
}

QList<IsBigFilter::Kind> IsBigFilter::all() { return {OilPaint, LensBlur, LensCorrection, ShakeReduction}; }

namespace {
QString bigEntry(IsBigFilter::Kind k)
{
    switch (k) {
    case IsBigFilter::OilPaint: return i18n("&Oil Paint...");
    case IsBigFilter::LensBlur: return i18n("&Lens Blur...");
    case IsBigFilter::LensCorrection: return i18n("Le&ns Correction...");
    case IsBigFilter::ShakeReduction: return i18n("Shake &Reduction...");
    }
    return QString();
}
KoID bigCategory(IsBigFilter::Kind k)
{
    switch (k) {
    case IsBigFilter::OilPaint: return FiltersCategoryArtisticId;
    case IsBigFilter::LensBlur: return FiltersCategoryBlurId;
    default: return FiltersCategoryEnhanceId;
    }
}
} // namespace

IsBigFilter::IsBigFilter(Kind kind)
    : IsPlaneFilter(idFor(kind), bigCategory(kind), bigEntry(kind))
    , m_kind(kind)
{
    // Lens Correction warps relative to the canvas centre and reads anywhere
    if (kind == LensCorrection) setSupportsThreading(false);
    // the shake direction is found once for the whole image
    if (kind == ShakeReduction) setSupportsThreading(false);
}

KisFilterConfigurationSP IsBigFilter::defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const
{
    KisFilterConfigurationSP c = factoryConfiguration(resourcesInterface);
    switch (m_kind) {
    case OilPaint:
        c->setProperty("stylization", 2.5); c->setProperty("cleanliness", 5.0); c->setProperty("scale", 1.0);
        c->setProperty("bristle", 3.0); c->setProperty("lighting", 1); c->setProperty("angle", -60); c->setProperty("shine", 1.0);
        break;
    case LensBlur:
        c->setProperty("source", 0); c->setProperty("focal", 0); c->setProperty("invert", 0);
        c->setProperty("shape", 3); c->setProperty("radius", 15); c->setProperty("curvature", 0); c->setProperty("rotation", 0);
        c->setProperty("brightness", 0); c->setProperty("threshold", 255);
        c->setProperty("noise", 0.0); c->setProperty("distribution", 0); c->setProperty("mono", 0);
        break;
    case LensCorrection:
        c->setProperty("distortion", 0.0); c->setProperty("ca_rc", 0.0); c->setProperty("ca_gm", 0.0); c->setProperty("ca_by", 0.0);
        c->setProperty("vig_amount", 0); c->setProperty("vig_mid", 50); c->setProperty("vpersp", 0); c->setProperty("hpersp", 0);
        c->setProperty("angle", 0.0); c->setProperty("scale", 100); c->setProperty("edge", 1);
        break;
    case ShakeReduction:
        c->setProperty("bounds", 15); c->setProperty("source_noise", 0); c->setProperty("smoothing", 30);
        c->setProperty("suppression", 30); c->setProperty("direction", 0); c->setProperty("angle", 0);
        break;
    }
    return c;
}

KisConfigWidget *IsBigFilter::createConfigurationWidget(QWidget *parent, const KisPaintDeviceSP, bool) const
{
    const QString id = this->id();
    switch (m_kind) {
    case OilPaint:
        return new IsFieldsWidget(parent, id,
            {{"stylization", i18n("Stylization:"), QString(), 0.1, 10, 1, 1.0, 2.5, true},
             {"cleanliness", i18n("Cleanliness:"), QString(), 0, 10, 1, 1.0, 5.0, true},
             {"scale", i18n("Scale:"), QString(), 0.1, 10, 1, 2.0, 1.0, true},
             {"bristle", i18n("Bristle Detail:"), QString(), 0, 10, 1, 1.0, 3.0, true},
             {"angle", i18n("Angle:"), QStringLiteral("°"), -180, 180, 0, 1.0, -60, true},
             {"shine", i18n("Shine:"), QString(), 0, 10, 1, 1.0, 1.0, true}},
            {{"lighting", i18n("Lighting"), {i18n("Off"), i18n("On")}, 1}});
    case LensBlur:
        return new IsFieldsWidget(parent, id,
            {{"focal", i18n("Blur Focal Distance:"), QString(), 0, 255, 0, 1.0, 0, true},
             {"radius", i18n("Radius:"), QString(), 0, 100, 0, 1.0, 15, true},
             {"curvature", i18n("Blade Curvature:"), QString(), 0, 100, 0, 1.0, 0, true},
             {"rotation", i18n("Rotation:"), QStringLiteral("°"), 0, 360, 0, 1.0, 0, true},
             {"brightness", i18n("Brightness:"), QString(), 0, 100, 0, 1.0, 0, true},
             {"threshold", i18n("Threshold:"), QString(), 0, 255, 0, 1.0, 255, true},
             {"noise", i18n("Amount:"), QString(), 0, 100, 0, 1.0, 0, true}},
            {{"source", i18n("Source:"), {i18n("None"), i18n("Transparency")}, 0},
             {"invert", i18n("Invert"), {i18n("Off"), i18n("On")}, 0},
             {"shape", i18n("Shape:"), {i18n("Triangle (3)"), i18n("Square (4)"), i18n("Pentagon (5)"), i18n("Hexagon (6)"), i18n("Heptagon (7)"), i18n("Octagon (8)")}, 3},
             {"distribution", i18n("Distribution"), {i18n("Uniform"), i18n("Gaussian")}, 0, true},
             {"mono", i18n("Monochromatic"), {i18n("Off"), i18n("On")}, 0}});
    case LensCorrection:
        return new IsFieldsWidget(parent, id,
            {{"distortion", i18n("Remove Distortion:"), QString(), -100, 100, 2, 1.0, 0, true},
             {"ca_rc", i18n("Fix Red/Cyan Fringe:"), QString(), -100, 100, 2, 1.0, 0, true},
             {"ca_gm", i18n("Fix Green/Magenta Fringe:"), QString(), -100, 100, 2, 1.0, 0, true},
             {"ca_by", i18n("Fix Blue/Yellow Fringe:"), QString(), -100, 100, 2, 1.0, 0, true},
             {"vig_amount", i18n("Vignette Amount:"), QString(), -100, 100, 0, 1.0, 0, true},
             {"vig_mid", i18n("Midpoint:"), QString(), 0, 100, 0, 1.0, 50, true},
             {"vpersp", i18n("Vertical Perspective:"), QString(), -100, 100, 0, 1.0, 0, true},
             {"hpersp", i18n("Horizontal Perspective:"), QString(), -100, 100, 0, 1.0, 0, true},
             {"angle", i18n("Angle:"), QStringLiteral("°"), 0, 360, 2, 1.0, 0, false},
             {"scale", i18n("Scale:"), i18n("%"), 50, 150, 0, 1.0, 100, true}},
            {{"edge", i18n("Edge:"), {i18n("Edge Extension"), i18n("Transparency"), i18n("Black Color"), i18n("White Color")}, 1}});
    case ShakeReduction:
        return new IsFieldsWidget(parent, id,
            {{"bounds", i18n("Blur Trace Bounds:"), i18n("px"), 1, 199, 0, 1.5, 15, true},
             {"smoothing", i18n("Smoothing:"), i18n("%"), 0, 100, 0, 1.0, 30, true},
             {"suppression", i18n("Artifact Suppression:"), i18n("%"), 0, 100, 0, 1.0, 30, true},
             {"angle", i18n("Angle:"), QStringLiteral("°"), -90, 90, 0, 1.0, 0, false}},
            {{"source_noise", i18n("Source Noise:"), {i18n("Auto"), i18n("Low"), i18n("Medium"), i18n("High")}, 0},
             {"direction", i18n("Shake Direction:"), {i18n("Auto"), i18n("Angle")}, 0}});
    }
    return nullptr;
}

int IsBigFilter::border(const KisFilterConfigurationSP config) const { return borderAt(config, 0); }

int IsBigFilter::borderAt(const KisFilterConfigurationSP config, int lod) const
{
    KisLodTransformScalar t(lod);
    switch (m_kind) {
    case OilPaint: {
        const OilSizes s = oilSizes(config, t.scale(1.0));
        return int(s.colorLen / 2 + s.bristleLen / 2) + gaussReach(s.tensor) + gaussReach(1.0) + s.pre * 3 + 4;
    }
    case LensBlur: {
        const int r = int(std::ceil(t.scale(cfg(config, "radius", 15))));
        return r + 2 * IsBlurKernels::shapeStep(r) + 1;
    }
    case LensCorrection: case ShakeReduction: return 16384;
    }
    return 0;
}

QRect IsBigFilter::inputRect(const QRect &applyRect, const QRect &canvas, const KisFilterConfigurationSP config, int lod) const
{
    if (m_kind == LensCorrection || m_kind == ShakeReduction) return canvas.isEmpty() ? applyRect.adjusted(-256, -256, 256, 256) : (canvas | applyRect);
    return IsPlaneFilter::inputRect(applyRect, canvas, config, lod);
}

void IsBigFilter::run(const Planes &in, Planes &out, int, const KisFilterConfigurationSP config) const
{
    switch (m_kind) {
    case OilPaint: runOilPaint(in, out, config); break;
    case LensBlur: runLensBlur(in, out, config); break;
    case LensCorrection: runLensCorrection(in, out, config); break;
    case ShakeReduction: runShakeReduction(in, out, config); break;
    }
}

// ================================================================== Oil Paint

void IsBigFilter::runOilPaint(const Planes &in, Planes &out, const KisFilterConfigurationSP config) const
{
    const int w = in.w, h = in.h;
    const size_t N = size_t(w) * h;
    const OilSizes s = oilSizes(config, lodScale());
    const bool lighting = cfgi(config, "lighting", 1) != 0;
    const double angle = qDegreesToRadians(cfg(config, "angle", -60));
    const double shine = cfg(config, "shine", 1.0);
    const double bristle = cfg(config, "bristle", 3.0);

    // straight colour (R, G, B) and luminance, lightly pre-smoothed (Stylization)
    std::vector<float> col[3], L(N);
    for (int c = 0; c < 3; ++c) {
        col[c].resize(N);
        const std::vector<quint16> &src = in.c[2 - c];
        for (size_t i = 0; i < N; ++i) col[c][i] = src[i] / 65535.f;
        if (s.pre > 0) for (int k = 0; k < 3; ++k) boxPass(col[c], w, h, s.pre);
    }
    for (size_t i = 0; i < N; ++i) L[i] = 0.299f * col[0][i] + 0.587f * col[1][i] + 0.114f * col[2][i];

    // flow: smoothed structure tensor; strokes run across the gradient
    std::vector<float> Ls = L;
    gaussPlane(Ls, w, h, 1.0);
    std::vector<float> jxx(N), jxy(N), jyy(N);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const size_t i = size_t(y) * w + x;
            const float gx = 0.5f * (Ls[size_t(y) * w + std::min(x + 1, w - 1)] - Ls[size_t(y) * w + std::max(x - 1, 0)]);
            const float gy = 0.5f * (Ls[size_t(std::min(y + 1, h - 1)) * w + x] - Ls[size_t(std::max(y - 1, 0)) * w + x]);
            jxx[i] = gx * gx; jxy[i] = gx * gy; jyy[i] = gy * gy;
        }
    }
    gaussPlane(jxx, w, h, s.tensor);
    gaussPlane(jxy, w, h, s.tensor);
    gaussPlane(jyy, w, h, s.tensor);
    std::vector<float> tx(N), ty(N);
    for (size_t i = 0; i < N; ++i) {
        const double th = 0.5 * std::atan2(2.0 * jxy[i], double(jxx[i]) - jyy[i]);   // gradient direction
        tx[i] = float(-std::sin(th));
        ty[i] = float(std::cos(th));
    }

    // line integral along the flow (both ways), bilinear taps ~1 px apart
    auto lic = [&](const std::vector<float> *src, int nsrc, double len, int x, int y, float *res) {
        const int steps = std::max(1, int(std::lround(len / 2)));
        for (int c = 0; c < nsrc; ++c) res[c] = src[c][size_t(y) * w + x];
        int n = 1;
        for (int dir = -1; dir <= 1; dir += 2) {
            double px = x, py = y;
            double dx = tx[size_t(y) * w + x] * dir, dy = ty[size_t(y) * w + x] * dir;
            for (int k = 0; k < steps; ++k) {
                const int ix = qBound(0, int(std::lround(px)), w - 1), iy = qBound(0, int(std::lround(py)), h - 1);
                double ndx = tx[size_t(iy) * w + ix], ndy = ty[size_t(iy) * w + ix];
                if (ndx * dx + ndy * dy < 0) { ndx = -ndx; ndy = -ndy; }
                dx = ndx; dy = ndy;
                px += dx; py += dy;
                for (int c = 0; c < nsrc; ++c) res[c] += bilin(src[c], w, h, px, py);
                ++n;
            }
        }
        for (int c = 0; c < nsrc; ++c) res[c] /= n;
    };

    std::vector<float> noise(N);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) noise[size_t(y) * w + x] = hash01(in.ox + x, in.oy + y, 77);

    // the output area plus 1 px for the lighting slopes
    const int bx = out.ox - in.ox, by = out.oy - in.oy;
    const int ax0 = std::max(0, bx - 1), ay0 = std::max(0, by - 1);
    const int ax1 = std::min(w, bx + out.w + 1), ay1 = std::min(h, by + out.h + 1);
    const int aw = ax1 - ax0, ah = ay1 - ay0;
    std::vector<float> paint[3], height(size_t(aw) * ah);
    for (auto &p : paint) p.assign(size_t(aw) * ah, 0.f);
    const double bristleAmp = 0.15 + bristle * 0.06;
    // Krita already runs tiles of this filter on all cores
    {
        for (int y = ay0; y < ay1; ++y) {
            for (int x = ax0; x < ax1; ++x) {
                float c3[3], nb;
                lic(col, 3, s.colorLen, x, y, c3);
                lic(&noise, 1, s.bristleLen, x, y, &nb);
                const size_t o = size_t(y - ay0) * aw + (x - ax0);
                for (int c = 0; c < 3; ++c) paint[c][o] = c3[c];
                const float stretch = float(std::sqrt(std::max(1.0, s.bristleLen)) * 0.9);
                const float b = (nb - 0.5f) * stretch;
                height[o] = 0.35f * (0.299f * c3[0] + 0.587f * c3[1] + 0.114f * c3[2]) + float(bristleAmp) * b;
            }
        }
    }

    const double lx = std::cos(angle), ly = -std::sin(angle);
    const double relief = 6.0 + shine * 2.0;
    for (int y = 0; y < out.h; ++y) {
        for (int x = 0; x < out.w; ++x) {
            const int X = bx + x - ax0, Y = by + y - ay0;
            const size_t o = size_t(Y) * aw + X;
            double shade = 1.0, spec = 0.0;
            if (lighting) {
                const double gx = (height[size_t(Y) * aw + std::min(X + 1, aw - 1)] - height[size_t(Y) * aw + std::max(X - 1, 0)]) * 0.5 * relief;
                const double gy = (height[size_t(std::min(Y + 1, ah - 1)) * aw + X] - height[size_t(std::max(Y - 1, 0)) * aw + X]) * 0.5 * relief;
                const double d = (-gx * lx - gy * ly + 1.0) / std::sqrt(gx * gx + gy * gy + 1.0) / std::sqrt(2.0);
                shade = 0.3 + 0.7 * d / (1.0 / std::sqrt(2.0));
                spec = std::pow(std::max(0.0, d), 24.0) * shine * 0.05;
            }
            const size_t i = size_t(y) * out.w + x;
            const size_t si = size_t(y + by) * w + (x + bx);
            out.c[2][i] = clamp16((paint[0][o] * shade + spec) * 65535.0);
            out.c[1][i] = clamp16((paint[1][o] * shade + spec) * 65535.0);
            out.c[0][i] = clamp16((paint[2][o] * shade + spec) * 65535.0);
            out.c[3][i] = in.c[3][si];
        }
    }
}

// ================================================================== Lens Blur

void IsBigFilter::runLensBlur(const Planes &in, Planes &out, const KisFilterConfigurationSP config) const
{
    const double R = cfg(config, "radius", 15) * lodScale();
    const int sides = 3 + qBound(0, cfgi(config, "shape", 3), 5);
    const double curv = cfg(config, "curvature", 0) / 100.0, rotation = cfg(config, "rotation", 0);
    const double bright = cfg(config, "brightness", 0) / 100.0, thr = cfg(config, "threshold", 255) / 255.0;
    const int source = cfgi(config, "source", 0);
    const double focal = cfg(config, "focal", 0);
    const bool invert = cfgi(config, "invert", 0) != 0;
    const double noise = cfg(config, "noise", 0) / 100.0;
    const bool gaussian = cfgi(config, "distribution", 0) == 1, mono = cfgi(config, "mono", 0) != 0;
    const size_t N = size_t(in.w) * in.h;

    // highlights above the threshold get extra light that the iris spreads (kept /16 to fit 16 bits)
    const bool spec = bright > 0 && thr < 1.0;
    Planes hi;
    if (spec) {
        hi.resize(in.w, in.h);
        hi.ox = in.ox; hi.oy = in.oy;
        const double gain = bright * 12.0;
        for (size_t i = 0; i < N; ++i) {
            const double L = (0.114 * in.c[0][i] + 0.587 * in.c[1][i] + 0.299 * in.c[2][i]) / 65535.0;
            const double e = L > thr ? (L - thr) / std::max(1e-3, 1.0 - thr) * gain : 0.0;
            for (int c = 0; c < 3; ++c) hi.c[c][i] = clamp16(in.c[c][i] * e / 16.0);
            hi.c[3][i] = 65535;
        }
    }

    auto blurAt = [&](double radius, Planes &dst, Planes *dstHi) {
        dst.resize(out.w, out.h);
        dst.ox = out.ox; dst.oy = out.oy;
        const int r = int(std::lround(radius));
        if (r < 1) {
            for (int y = 0; y < out.h; ++y)
                for (int c = 0; c < 4; ++c)
                    std::copy_n(&in.c[c][size_t(y + out.oy - in.oy) * in.w + (out.ox - in.ox)], out.w, &dst.c[c][size_t(y) * out.w]);
            if (dstHi) { dstHi->resize(out.w, out.h); }
            return;
        }
        const int st = IsBlurKernels::shapeStep(r);
        const int rs = std::max(1, int(std::lround(double(r) / st)));
        const std::vector<KernelRun> runs = irisKernel(sides, curv, rotation, rs);
        IsBlurKernels::shapeBlur(in, dst, st, runs);
        if (dstHi) {
            dstHi->resize(out.w, out.h);
            dstHi->ox = out.ox; dstHi->oy = out.oy;
            IsBlurKernels::shapeBlur(hi, *dstHi, st, runs);
        }
    };

    // depth: one blur, or four radii mixed per pixel by the distance from the focal plane
    const int levels = source == 1 ? 4 : 1;
    std::vector<Planes> lv(size_t(levels + 1)), lvHi(size_t(levels + 1));
    for (int k = 1; k <= levels; ++k) blurAt(R * k / levels, lv[size_t(k)], spec ? &lvHi[size_t(k)] : nullptr);
    if (levels > 1) blurAt(0, lv[0], spec ? &lvHi[0] : nullptr);

    for (int y = 0; y < out.h; ++y) {
        for (int x = 0; x < out.w; ++x) {
            const size_t i = size_t(y) * out.w + x;
            const size_t si = size_t(y + out.oy - in.oy) * in.w + (x + out.ox - in.ox);
            double f = 1.0;
            if (source == 1) {
                double d = in.c[3][si] / 65535.0 * 255.0;
                if (invert) d = 255.0 - d;
                f = qBound(0.0, std::abs(d - focal) / std::max(1.0, std::max(focal, 255.0 - focal)), 1.0);
            }
            double c4[4];
            if (levels == 1) {
                for (int c = 0; c < 4; ++c) c4[c] = lv[1].c[c][i] + (spec && c < 3 ? 16.0 * lvHi[1].c[c][i] : 0.0);
            } else {
                // level 0 is the sharp image, level k the blur at R * k / levels
                const double pos = f * levels;
                const int k0 = std::min(levels, int(pos)), k1 = std::min(levels, k0 + 1);
                const double t = pos - k0;
                for (int c = 0; c < 4; ++c) {
                    const double a = lv[size_t(k0)].c[c][i], b = lv[size_t(k1)].c[c][i];
                    c4[c] = a + (b - a) * t;
                    if (spec && c < 3) {
                        const double ha = lvHi[size_t(k0)].c[c][i], hb = lvHi[size_t(k1)].c[c][i];
                        c4[c] += 16.0 * (ha + (hb - ha) * t);
                    }
                }
            }
            if (noise > 0) {
                const unsigned base = mix32(unsigned(x + out.ox) * 0x9E3779B1u ^ mix32(unsigned(y + out.oy) + 5u));
                for (int c = 0; c < 3; ++c) {
                    const unsigned hsh = mono ? base : mix32(base + unsigned(c) * 0x632BE5ABu);
                    double n = gaussian ? (((hsh & 1023) + ((hsh >> 10) & 1023) + ((hsh >> 20) & 1023)) / 1535.0 - 1.0) * 1.7
                                        : (hsh & 0xFFFF) / 32767.5 - 1.0;
                    c4[c] += n * noise * 0.5 * 65535.0;
                }
            }
            for (int c = 0; c < 4; ++c) out.c[c][i] = clamp16(c4[c]);
        }
    }
}

// ================================================================== Lens Correction

void IsBigFilter::runLensCorrection(const Planes &in, Planes &out, const KisFilterConfigurationSP config) const
{
    const RunContext &ctx = context();
    const QRect canvas = !ctx.canvas.isEmpty() ? ctx.canvas : QRect(in.ox, in.oy, in.w, in.h);
    const double cx = canvas.x() + canvas.width() / 2.0, cy = canvas.y() + canvas.height() / 2.0;
    const double Rn = 0.5 * std::hypot(canvas.width(), canvas.height());
    const double k = cfg(config, "distortion", 0) / 100.0 * 0.35;
    const double caR = 1.0 + cfg(config, "ca_rc", 0) / 100.0 * 0.004;
    const double caG = 1.0 + cfg(config, "ca_gm", 0) / 100.0 * 0.004;
    const double caB = 1.0 + cfg(config, "ca_by", 0) / 100.0 * 0.004;
    const double vig = cfg(config, "vig_amount", 0) / 100.0;
    const double mid = cfg(config, "vig_mid", 50) / 100.0 * 0.9;
    const double vp = cfg(config, "vpersp", 0) / 100.0 * 0.5, hp = cfg(config, "hpersp", 0) / 100.0 * 0.5;
    const double ang = qDegreesToRadians(cfg(config, "angle", 0));
    const double sc = std::max(0.1, cfg(config, "scale", 100) / 100.0);
    const int edge = cfgi(config, "edge", 1);
    const double ca = std::cos(-ang), sa = std::sin(-ang);

    // premultiplied float copy for clean bilinear sampling
    const size_t N = size_t(in.w) * in.h;
    std::vector<float> pm[4];
    for (auto &p : pm) p.resize(N);
    for (size_t i = 0; i < N; ++i) {
        const float a = in.c[3][i] / 65535.f;
        pm[3][i] = a;
        for (int c = 0; c < 3; ++c) pm[c][i] = in.c[c][i] / 65535.f * a;
    }
    const double cl = canvas.left() - in.ox, ct = canvas.top() - in.oy;
    const double cr = cl + canvas.width() - 1, cb = ct + canvas.height() - 1;
    auto sample = [&](int c, double u, double v, bool &outside) {
        const double x = cx + u * Rn - in.ox - 0.5, y = cy + v * Rn - in.oy - 0.5;
        outside = x < cl - 0.5 || y < ct - 0.5 || x > cr + 0.5 || y > cb + 0.5;
        return bilin(pm[c], in.w, in.h, qBound(cl, x, cr), qBound(ct, y, cb));
    };

    IsPlaneFilter::parallelFor(out.h, [&](int r0, int r1) {
        for (int y = r0; y < r1; ++y) {
            for (int x = 0; x < out.w; ++x) {
                double u = (out.ox + x + 0.5 - cx) / Rn, v = (out.oy + y + 0.5 - cy) / Rn;
                u /= sc; v /= sc;
                const double ru = u * ca - v * sa, rv = u * sa + v * ca;
                u = ru; v = rv;
                const double den = 1.0 + hp * u + vp * v;
                if (std::abs(den) > 1e-4) { u /= den; v /= den; }
                const double r2 = u * u + v * v;
                const double f = 1.0 + k * r2;
                u *= f; v *= f;
                bool o1, o2, o3;
                const float a = sample(3, u * caG, v * caG, o2);
                const float g = sample(1, u * caG, v * caG, o2);
                const float rr = sample(2, u * caR, v * caR, o1);   // planes: 0 B, 1 G, 2 R
                const float bb = sample(0, u * caB, v * caB, o3);
                double col[3] = {bb, g, rr};
                double alpha = a;
                if (o2 && edge != 0) {
                    if (edge == 1) { alpha = 0; col[0] = col[1] = col[2] = 0; }
                    else { const double e = edge == 2 ? 0.0 : 1.0; alpha = 1; col[0] = col[1] = col[2] = e; }
                }
                // vignette on the lens position (+ lightens the corners, - darkens)
                if (vig != 0 && alpha > 0) {
                    const double rn = std::sqrt(r2);
                    const double t = qBound(0.0, (rn - mid) / std::max(0.05, 1.0 - mid), 1.0);
                    const double m = std::max(0.0, 1.0 + vig * t * t * 1.2);
                    for (double &cc : col) cc *= m;
                }
                const size_t i = size_t(y) * out.w + x;
                if (alpha <= 1e-6) { out.c[0][i] = out.c[1][i] = out.c[2][i] = out.c[3][i] = 0; continue; }
                for (int c = 0; c < 3; ++c) out.c[c][i] = clamp16(col[c] / alpha * 65535.0);
                out.c[3][i] = clamp16(alpha * 65535.0);
            }
        }
    }, 8);
}

// ================================================================== Shake Reduction

void IsBigFilter::runShakeReduction(const Planes &in, Planes &out, const KisFilterConfigurationSP config) const
{
    const int w = in.w, h = in.h;
    const size_t N = size_t(w) * h;
    const int len = std::max(1, int(std::lround(cfg(config, "bounds", 15) * lodScale()))) | 1;
    const int noiseLevel = cfgi(config, "source_noise", 0);
    const double smoothing = cfg(config, "smoothing", 30) / 100.0;
    const double suppression = cfg(config, "suppression", 30) / 100.0;

    auto copyThrough = [&]() {
        for (int y = 0; y < out.h; ++y)
            for (int c = 0; c < 4; ++c)
                std::copy_n(&in.c[c][size_t(y + out.oy - in.oy) * w + (out.ox - in.ox)], out.w, &out.c[c][size_t(y) * out.w]);
    };
    if (len < 3 || w < 8 || h < 8) { copyThrough(); return; }

    // 1. shake direction: motion blur flattens gradients along it, so it is the
    //    direction with the least gradient energy (structure tensor of the image)
    double angle;
    if (cfgi(config, "direction", 0) == 1) {
        angle = qDegreesToRadians(cfg(config, "angle", 0));
    } else {
        double sxx = 0, sxy = 0, syy = 0;
        for (int y = 1; y < h - 1; y += 2) {
            for (int x = 1; x < w - 1; x += 2) {
                auto L = [&](int xx, int yy) { const size_t i = size_t(yy) * w + xx; return 0.299 * in.c[2][i] + 0.587 * in.c[1][i] + 0.114 * in.c[0][i]; };
                const double gx = L(x + 1, y) - L(x - 1, y), gy = L(x, y + 1) - L(x, y - 1);
                sxx += gx * gx; sxy += gx * gy; syy += gy * gy;
            }
        }
        // eigenvector of the smaller eigenvalue
        const double th = 0.5 * std::atan2(2 * sxy, sxx - syy);   // strongest gradient
        angle = th + M_PI / 2;
    }
    const double ca = std::cos(angle), sa = std::sin(angle);

    // 2. rotated frame where the shake runs along x: u = x cos + y sin, v = -x sin + y cos
    const double cx = w / 2.0, cy = h / 2.0;
    const int rw = int(std::ceil(std::abs(w * ca) + std::abs(h * sa))) + 2 + len;
    const int rh = int(std::ceil(std::abs(w * sa) + std::abs(h * ca))) + 2;
    const double rcx = rw / 2.0, rcy = rh / 2.0;
    const int iters = noiseLevel == 1 ? 20 : noiseLevel == 2 ? 12 : noiseLevel == 3 ? 6 : 10;
    const int half = len / 2;
    const float invLen = 1.f / len;

    auto boxH = [&](const std::vector<float> &src, std::vector<float> &dst) {
        dst.resize(src.size());
        IsPlaneFilter::parallelFor(rh, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                const float *row = &src[size_t(y) * rw];
                float *o = &dst[size_t(y) * rw];
                double s = 0;
                for (int i = -half; i <= half; ++i) s += row[qBound(0, i, rw - 1)];
                for (int x = 0; x < rw; ++x) {
                    o[x] = float(s) * invLen;
                    s += row[std::min(x + half + 1, rw - 1)] - row[std::max(x - half, 0)];
                }
            }
        }, 16);
    };

    std::vector<float> obs(size_t(rw) * rh), est, tmp, ratio, lo, hi;
    std::vector<float> result[4];
    for (int ch = 0; ch < 4; ++ch) {
        // premultiplied channel into the rotated frame (edges repeat)
        std::vector<float> src(N);
        for (size_t i = 0; i < N; ++i)
            src[i] = ch == 3 ? in.c[3][i] / 65535.f : in.c[ch][i] / 65535.f * (in.c[3][i] / 65535.f);
        IsPlaneFilter::parallelFor(rh, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                for (int x = 0; x < rw; ++x) {
                    const double u = x + 0.5 - rcx, v = y + 0.5 - rcy;
                    const double X = cx + u * ca - v * sa - 0.5, Y = cy + u * sa + v * ca - 0.5;
                    obs[size_t(y) * rw + x] = bilin(src, w, h, X, Y);
                }
            }
        }, 16);
        if (ch == 3) {
            result[3] = std::move(src);   // alpha is not deconvolved
            continue;
        }
        // limits for ringing: the observed range along the trace, widened as suppression drops
        lo.assign(obs.size(), 0.f); hi.assign(obs.size(), 0.f);
        IsPlaneFilter::parallelFor(rh, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                for (int x = 0; x < rw; ++x) {
                    float mn = 1e9f, mx = -1e9f;
                    for (int i = -half; i <= half; i += std::max(1, half / 4)) {
                        const float v = obs[size_t(y) * rw + qBound(0, x + i, rw - 1)];
                        mn = std::min(mn, v); mx = std::max(mx, v);
                    }
                    const float m = float((1.0 - suppression) * 0.25 + 0.01);
                    lo[size_t(y) * rw + x] = mn - m;
                    hi[size_t(y) * rw + x] = mx + m;
                }
            }
        }, 16);
        // 3. Richardson-Lucy with a straight box trace (symmetric, so the
        //    correlation step is the same box)
        est = obs;
        for (int it = 0; it < iters; ++it) {
            boxH(est, tmp);
            ratio.resize(obs.size());
            for (size_t i = 0; i < obs.size(); ++i) ratio[i] = (obs[i] + 1e-4f) / (tmp[i] + 1e-4f);
            boxH(ratio, tmp);
            for (size_t i = 0; i < est.size(); ++i) est[i] = qBound(lo[i], est[i] * tmp[i], hi[i]);
            if (smoothing > 0) {
                tmp = est;
                gaussPlane(tmp, rw, rh, 0.7);
                const float s = float(smoothing * 0.5);
                for (size_t i = 0; i < est.size(); ++i) est[i] += s * (tmp[i] - est[i]);
            }
        }
        // back to the image frame (only the output area)
        result[ch].assign(size_t(out.w) * out.h, 0.f);
        IsPlaneFilter::parallelFor(out.h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                for (int x = 0; x < out.w; ++x) {
                    const double X = out.ox - in.ox + x + 0.5 - cx, Y = out.oy - in.oy + y + 0.5 - cy;
                    const double u = X * ca + Y * sa, v = -X * sa + Y * ca;
                    result[ch][size_t(y) * out.w + x] = bilin(est, rw, rh, u + rcx - 0.5, v + rcy - 0.5);
                }
            }
        }, 16);
    }
    for (int y = 0; y < out.h; ++y) {
        for (int x = 0; x < out.w; ++x) {
            const size_t i = size_t(y) * out.w + x;
            const size_t si = size_t(y + out.oy - in.oy) * w + (x + out.ox - in.ox);
            const float a = result[3][si];
            out.c[3][i] = in.c[3][si];
            for (int c = 0; c < 3; ++c) out.c[c][i] = a > 1e-5f ? clamp16(result[c][i] / a * 65535.0) : in.c[c][si];
        }
    }
}
