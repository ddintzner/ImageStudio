/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "IsPsFilters.h"
#include "IsFieldsWidget.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QVBoxLayout>
#include <QtMath>

#include <algorithm>
#include <thread>

#include <KoColorConversionTransformation.h>
#include <KoColorSpace.h>
#include <KoColorSpaceRegistry.h>
#include <KoColorModelStandardIds.h>
#include <KoUpdater.h>
#include <KisGlobalResourcesInterface.h>
#include <filter/kis_filter_category_ids.h>
#include <filter/kis_filter_configuration.h>
#include <kis_config_widget.h>
#include <kis_default_bounds_base.h>
#include <kis_paint_device.h>
#include <kis_lod_transform.h>
#include <kis_selection.h>
#include <kis_pixel_selection.h>
#include <widgets/IsPsValueField.h>

using namespace IsFields;

namespace {

// ------------------------------------------------------------------ helpers

using Planes = IsPlaneFilter::Planes;

/// out[i] = max (or min) of in[i .. i + 2w], i in [0, n), in has n + 2w values.
/// van Herk / Gil-Werman: O(1) per value whatever the width.
template <bool Max>
void slidingExtreme(const quint16 *in, int stride, int n, int w, quint16 *out, int outStride,
                    std::vector<quint16> &g, std::vector<quint16> &h)
{
    const int k = 2 * w + 1;
    const int len = n + 2 * w;
    g.resize(size_t(len));
    h.resize(size_t(len));
    auto pick = [](quint16 a, quint16 b) { return Max ? std::max(a, b) : std::min(a, b); };
    for (int i = 0; i < len; ++i) {
        const quint16 v = in[size_t(i) * stride];
        g[i] = (i % k == 0) ? v : pick(g[i - 1], v);
    }
    for (int i = len - 1; i >= 0; --i) {
        const quint16 v = in[size_t(i) * stride];
        h[i] = (i == len - 1 || (i + 1) % k == 0) ? v : pick(h[i + 1], v);
    }
    for (int i = 0; i < n; ++i) {
        out[size_t(i) * outStride] = pick(h[i], g[i + k - 1]);
    }
}

inline int radiusOf(const KisFilterConfigurationSP config, int def)
{
    return qMax(1, config ? config->getInt("radius", def) : def);
}

} // namespace

// ------------------------------------------------------------------ frame


IsPlaneFilter::IsPlaneFilter(const KoID &id, const KoID &category, const QString &entry)
    : KisFilter(id, category, entry)
{
    setColorSpaceIndependence(FULLY_INDEPENDENT);
    setSupportsPainting(false);
    setSupportsAdjustmentLayers(true);
    setSupportsThreading(true);
    setSupportsLevelOfDetail(false);
}

namespace {
thread_local IsPlaneFilter::RunContext t_context;
thread_local KisSelectionSP t_selection;
}

const IsPlaneFilter::RunContext &IsPlaneFilter::context()
{
    return t_context;
}

void IsPlaneFilter::parallelFor(int n, const std::function<void(int, int)> &fn, int grain)
{
    isParallelFor(n, fn, grain);
}

QRect IsPlaneFilter::inputRect(const QRect &applyRect, const QRect &, const KisFilterConfigurationSP config, int lod) const
{
    const int b = borderAt(config, lod);
    return applyRect.adjusted(-b, -b, b, b);
}

QRect IsPlaneFilter::neededRect(const QRect &rect, const KisFilterConfigurationSP config, int lod) const
{
    const int b = borderAt(config, lod);
    return rect.adjusted(-b, -b, b, b);
}

QRect IsPlaneFilter::changedRect(const QRect &rect, const KisFilterConfigurationSP config, int lod) const
{
    const int b = borderAt(config, lod);
    return rect.adjusted(-b, -b, b, b);
}

void IsPlaneFilter::processWithSelection(KisPaintDeviceSP device,
                                         const QRect &applyRect,
                                         KisSelectionSP selection,
                                         const KisFilterConfigurationSP config,
                                         KoUpdater *progressUpdater) const
{
    t_selection = selection;
    processImpl(device, applyRect, config, progressUpdater);
    t_selection = nullptr;
}

void IsPlaneFilter::processImpl(KisPaintDeviceSP device,
                                const QRect &applyRect,
                                const KisFilterConfigurationSP config,
                                KoUpdater *progressUpdater) const
{
    if (!device || applyRect.isEmpty()) return;

    const KoColorSpace *cs = device->colorSpace();
    const KoColorSpace *work = (cs->colorModelId() == RGBAColorModelID)
        ? KoColorSpaceRegistry::instance()->colorSpace(RGBAColorModelID.id(), Integer16BitsColorDepthID.id(), cs->profile())
        : KoColorSpaceRegistry::instance()->rgb16();
    if (!work) work = KoColorSpaceRegistry::instance()->rgb16();
    const auto intent = KoColorConversionTransformation::internalRenderingIntent();
    const auto flags = KoColorConversionTransformation::internalConversionFlags();

    // filters that run as one job split their own work over the cores;
    // threaded ones already run one tile per core
    const bool ownThreads = !supportsThreading();
    auto rows = [ownThreads](int n, const std::function<void(int, int)> &fn) {
        if (ownThreads) parallelFor(n, fn, 32);
        else fn(0, n);
    };

    RunContext &ctx = t_context;
    ctx = RunContext();
    ctx.lod = device->defaultBounds() ? device->defaultBounds()->currentLevelOfDetail() : 0;
    ctx.canvas = device->defaultBounds() ? device->defaultBounds()->bounds() : QRect();
    // devices without an image report an 'infinite' rect: treat as unknown
    if (ctx.canvas.width() > (1 << 20) || ctx.canvas.height() > (1 << 20)) ctx.canvas = QRect();
    if (t_selection) {
        ctx.selectionRect = t_selection->selectedExactRect();
        if (wantsSelectionMask()) {
            ctx.maskRect = applyRect;
            ctx.mask.assign(size_t(applyRect.width()) * applyRect.height(), 0);
            t_selection->projection()->readBytes(ctx.mask.data(), applyRect);
        }
    }

    const QRect need = inputRect(applyRect, ctx.canvas, config, ctx.lod) | applyRect;
    const int bl = applyRect.left() - need.left();
    const int bt = applyRect.top() - need.top();
    const int br = need.right() - applyRect.right();
    const int bb = need.bottom() - applyRect.bottom();
    const int b = std::min(std::min(bl, bt), std::min(br, bb));

    // the canvas edge repeats outward, like PS (no dark/transparent rim)
    QRect src = ctx.canvas.isEmpty() ? need : (need & ctx.canvas);
    if (src.isEmpty()) src = need;

    const int ps = int(cs->pixelSize());
    std::vector<quint8> raw(size_t(src.width()) * src.height() * ps);
    device->readBytes(raw.data(), src);
    std::vector<quint16> px(size_t(src.width()) * src.height() * 4);
    rows(src.height(), [&](int y0, int y1) {
        QScopedPointer<KoColorConversionTransformation> toWork(cs->createColorConverter(work, intent, flags));
        const size_t off = size_t(y0) * src.width();
        toWork->transform(raw.data() + off * ps, reinterpret_cast<quint8 *>(px.data() + off * 4),
                          src.width() * (y1 - y0));
    });

    Planes in;
    in.resize(need.width(), need.height());
    in.ox = need.x();
    in.oy = need.y();
    rows(need.height(), [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            const int sy = qBound(src.top(), need.top() + y, src.bottom()) - src.top();
            const size_t rowOff = size_t(y) * in.w;
            for (int x = 0; x < need.width(); ++x) {
                const int sx = qBound(src.left(), need.left() + x, src.right()) - src.left();
                const quint16 *p = px.data() + (size_t(sy) * src.width() + sx) * 4;
                in.c[0][rowOff + x] = p[0];
                in.c[1][rowOff + x] = p[1];
                in.c[2][rowOff + x] = p[2];
                in.c[3][rowOff + x] = p[3];
            }
        }
    });
    std::vector<quint16>().swap(px);
    if (progressUpdater) progressUpdater->setProgress(10);

    Planes out;
    out.resize(applyRect.width(), applyRect.height());
    out.ox = applyRect.x();
    out.oy = applyRect.y();
    run(in, out, b, config);
    if (progressUpdater) progressUpdater->setProgress(90);

    const size_t n = size_t(applyRect.width()) * applyRect.height();
    px.assign(n * 4, 0);
    raw.assign(n * ps, 0);
    rows(applyRect.height(), [&](int y0, int y1) {
        const size_t i0 = size_t(y0) * applyRect.width();
        const size_t i1 = size_t(y1) * applyRect.width();
        for (size_t i = i0; i < i1; ++i) {
            for (int c = 0; c < 4; ++c) px[i * 4 + c] = out.c[c][i];
        }
        QScopedPointer<KoColorConversionTransformation> fromWork(work->createColorConverter(cs, intent, flags));
        fromWork->transform(reinterpret_cast<const quint8 *>(px.data() + i0 * 4), raw.data() + i0 * ps, int(i1 - i0));
    });
    device->writeBytes(raw.data(), applyRect);
    ctx = RunContext();
    if (progressUpdater) progressUpdater->setProgress(100);
}

// ------------------------------------------------------------------ Maximum / Minimum

IsMaxMinFilter::IsMaxMinFilter(bool maximum)
    : IsPlaneFilter(maximum ? maximumId() : minimumId(), FiltersCategoryOtherId,
                    maximum ? i18n("Ma&ximum...") : i18n("Mi&nimum..."))
    , m_maximum(maximum)
{
}

KisFilterConfigurationSP IsMaxMinFilter::defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const
{
    KisFilterConfigurationSP config = factoryConfiguration(resourcesInterface);
    config->setProperty("radius", 1);
    config->setProperty("preserve", 0);   // 0 squareness, 1 roundness
    return config;
}

KisConfigWidget *IsMaxMinFilter::createConfigurationWidget(QWidget *parent, const KisPaintDeviceSP, bool) const
{
    return new IsFieldsWidget(parent, id(),
        {{"radius", i18n("Radius:"), i18n("Pixels"), 1, 500, 0, 2.5, 1, true}},
        {{"preserve", i18n("Preserve:"), {i18n("Squareness"), i18n("Roundness")}, 0}});
}

int IsMaxMinFilter::border(const KisFilterConfigurationSP config) const
{
    return radiusOf(config, 1);
}

void IsMaxMinFilter::run(const Planes &in, Planes &out, int r, const KisFilterConfigurationSP config) const
{
    const bool round = config && config->getInt("preserve", 0) == 1;
    std::vector<quint16> g, h;
    auto extreme = [this, &g, &h](const quint16 *src, int stride, int n, int w, quint16 *dst, int dstStride) {
        if (m_maximum) slidingExtreme<true>(src, stride, n, w, dst, dstStride, g, h);
        else slidingExtreme<false>(src, stride, n, w, dst, dstStride, g, h);
    };

    for (int c = 0; c < 4; ++c) {
        if (!round) {
            // square: rows, then columns
            std::vector<quint16> tmp(size_t(out.w) * in.h);
            for (int y = 0; y < in.h; ++y) {
                extreme(&in.c[c][size_t(y) * in.w], 1, out.w, r, &tmp[size_t(y) * out.w], 1);
            }
            for (int x = 0; x < out.w; ++x) {
                extreme(&tmp[x], out.w, out.h, r, &out.c[c][x], out.w);
            }
        } else {
            // round: for each row of the disc, a run as wide as the disc there
            std::vector<quint16> run(size_t(out.w));
            for (int y = 0; y < out.h; ++y) {
                quint16 *dst = &out.c[c][size_t(y) * out.w];
                std::fill(dst, dst + out.w, m_maximum ? quint16(0) : quint16(65535));
                for (int dy = -r; dy <= r; ++dy) {
                    const int w = int(qFloor(qSqrt(double(r) * r - double(dy) * dy) + 0.5));
                    const quint16 *row = &in.c[c][size_t(y + r + dy) * in.w + (r - w)];
                    extreme(row, 1, out.w, w, run.data(), 1);
                    for (int x = 0; x < out.w; ++x) {
                        dst[x] = m_maximum ? std::max(dst[x], run[x]) : std::min(dst[x], run[x]);
                    }
                }
            }
        }
    }
}

// ------------------------------------------------------------------ Median / Dust & Scratches

IsMedianFilter::IsMedianFilter(bool dust)
    : IsPlaneFilter(dust ? dustId() : medianId(), FiltersCategoryOtherId,
                    dust ? i18n("&Dust && Scratches...") : i18n("&Median..."))
    , m_dust(dust)
{
}

KisFilterConfigurationSP IsMedianFilter::defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const
{
    KisFilterConfigurationSP config = factoryConfiguration(resourcesInterface);
    config->setProperty("radius", 1);
    if (m_dust) config->setProperty("threshold", 0);
    return config;
}

KisConfigWidget *IsMedianFilter::createConfigurationWidget(QWidget *parent, const KisPaintDeviceSP, bool) const
{
    QList<FieldSpec> fields = {{"radius", i18n("Radius:"), i18n("Pixels"), 1, 500, 0, 2.5, 1, true}};
    if (m_dust) fields << FieldSpec{"threshold", i18n("Threshold:"), i18n("levels"), 0, 255, 0, 1.0, 0, true};
    return new IsFieldsWidget(parent, id(), fields);
}

int IsMedianFilter::border(const KisFilterConfigurationSP config) const
{
    return radiusOf(config, 1);
}

void IsMedianFilter::run(const Planes &in, Planes &out, int r, const KisFilterConfigurationSP config) const
{
    const int threshold = m_dust && config ? config->getInt("threshold", 0) : 0;

    // disc half-widths
    std::vector<int> half(size_t(2 * r + 1));
    for (int dy = -r; dy <= r; ++dy) {
        half[size_t(dy + r)] = int(qFloor(qSqrt(double(r) * r - double(dy) * dy) + 0.5));
    }
    int count = 0;
    for (int hw : half) count += 2 * hw + 1;
    const int target = count / 2;   // the median is the (target)-th value, 0-based

    for (int c = 0; c < 4; ++c) {
        for (int y = 0; y < out.h; ++y) {
            // Huang's sliding histogram over 256 bins (16-bit values >> 8)
            int hist[256] = {0};
            for (int dy = -r; dy <= r; ++dy) {
                const int hw = half[size_t(dy + r)];
                for (int dx = -hw; dx <= hw; ++dx) {
                    hist[in.at(c, r + dx, y + r + dy) >> 8]++;
                }
            }
            int med = 0;
            int below = 0;   // values in bins < med
            while (below + hist[med] <= target) { below += hist[med]; ++med; }

            for (int x = 0; x < out.w; ++x) {
                if (x > 0) {
                    for (int dy = -r; dy <= r; ++dy) {
                        const int hw = half[size_t(dy + r)];
                        const int yy = y + r + dy;
                        const int vOut = in.at(c, r + x - 1 - hw, yy) >> 8;
                        const int vIn = in.at(c, r + x + hw, yy) >> 8;
                        hist[vOut]--;
                        if (vOut < med) below--;
                        hist[vIn]++;
                        if (vIn < med) below++;
                    }
                    while (below > target) { --med; below -= hist[med]; }
                    while (below + hist[med] <= target) { below += hist[med]; ++med; }
                }
                const quint16 m = quint16(med * 257);
                const quint16 orig = in.at(c, x + r, y + r);
                if (threshold > 0 && qAbs(int(orig >> 8) - med) <= threshold) {
                    out.at(c, x, y) = orig;
                } else {
                    out.at(c, x, y) = m;
                }
            }
        }
    }
}

// ------------------------------------------------------------------ Emboss

IsEmbossFilter::IsEmbossFilter()
    : IsPlaneFilter(id(), FiltersCategoryEmbossId, i18n("&Emboss..."))
{
}

KisFilterConfigurationSP IsEmbossFilter::defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const
{
    KisFilterConfigurationSP config = factoryConfiguration(resourcesInterface);
    config->setProperty("angle", 135);
    config->setProperty("height", 3);
    config->setProperty("amount", 100);
    return config;
}

KisConfigWidget *IsEmbossFilter::createConfigurationWidget(QWidget *parent, const KisPaintDeviceSP, bool) const
{
    return new IsFieldsWidget(parent, id().id(),
        {{"angle", i18n("Angle:"), QStringLiteral("°"), -180, 180, 0, 1.0, 135, true},
         {"height", i18n("Height:"), i18n("Pixels"), 1, 100, 0, 1.0, 3, true},
         {"amount", i18n("Amount:"), i18n("%"), 1, 500, 0, 1.0, 100, true}});
}

int IsEmbossFilter::border(const KisFilterConfigurationSP config) const
{
    return qMax(1, config ? config->getInt("height", 3) : 3);
}

void IsEmbossFilter::run(const Planes &in, Planes &out, int b, const KisFilterConfigurationSP config) const
{
    const double angle = qDegreesToRadians(config ? config->getDouble("angle", 135) : 135.0);
    const int height = qMax(1, config ? config->getInt("height", 3) : 3);
    const double amount = (config ? config->getDouble("amount", 100) : 100.0) / 100.0;

    // light comes from the angle; compare the pixel toward the light with the
    // one away from it, around mid grey (PS keeps colour only at the edges)
    const double hx = qCos(angle) * height * 0.5;
    const double hy = -qSin(angle) * height * 0.5;
    const int ox = qRound(hx);
    const int oy = qRound(hy);

    for (int y = 0; y < out.h; ++y) {
        for (int x = 0; x < out.w; ++x) {
            const int cx = x + b;
            const int cy = y + b;
            const int ax = qBound(0, cx + ox, in.w - 1), ay = qBound(0, cy + oy, in.h - 1);
            const int bx = qBound(0, cx - ox, in.w - 1), by = qBound(0, cy - oy, in.h - 1);
            for (int c = 0; c < 3; ++c) {
                const double d = double(in.at(c, bx, by)) - double(in.at(c, ax, ay));
                out.at(c, x, y) = quint16(qBound(0.0, 32768.0 + d * amount, 65535.0));
            }
            out.at(3, x, y) = in.at(3, cx, cy);
        }
    }
}

// ------------------------------------------------------------------ Find Edges

IsFindEdgesFilter::IsFindEdgesFilter()
    : IsPlaneFilter(id(), FiltersCategoryEdgeDetectionId, i18n("&Find Edges"))
{
    setShowConfigurationWidget(false);   // PS: applies at once
}

void IsFindEdgesFilter::run(const Planes &in, Planes &out, int b, const KisFilterConfigurationSP) const
{
    // Sobel per channel, inverted: flat areas go white, edges keep their colour
    for (int y = 0; y < out.h; ++y) {
        for (int x = 0; x < out.w; ++x) {
            const int cx = x + b;
            const int cy = y + b;
            for (int c = 0; c < 3; ++c) {
                auto p = [&](int dx, int dy) { return double(in.at(c, cx + dx, cy + dy)); };
                const double gx = (p(1, -1) + 2 * p(1, 0) + p(1, 1)) - (p(-1, -1) + 2 * p(-1, 0) + p(-1, 1));
                const double gy = (p(-1, 1) + 2 * p(0, 1) + p(1, 1)) - (p(-1, -1) + 2 * p(0, -1) + p(1, -1));
                const double mag = qSqrt(gx * gx + gy * gy) * 0.25;
                out.at(c, x, y) = quint16(qBound(0.0, 65535.0 - mag, 65535.0));
            }
            out.at(3, x, y) = in.at(3, cx, cy);
        }
    }
}

// ------------------------------------------------------------------ Blur More / Sharpen More / Sharpen Edges

KoID IsQuickFilter::idFor(Kind kind)
{
    switch (kind) {
    case BlurMore: return KoID("is_blur_more", i18n("Blur More"));
    case SharpenMore: return KoID("is_sharpen_more", i18n("Sharpen More"));
    default: return KoID("is_sharpen_edges", i18n("Sharpen Edges"));
    }
}

IsQuickFilter::IsQuickFilter(Kind kind)
    : IsPlaneFilter(idFor(kind), kind == BlurMore ? FiltersCategoryBlurId : FiltersCategoryEnhanceId,
                    kind == BlurMore ? i18n("Blur &More") : kind == SharpenMore ? i18n("Sharpen &More")
                                                                                : i18n("Sharpen &Edges"))
    , m_kind(kind)
{
    setShowConfigurationWidget(false);
}

void IsQuickFilter::run(const Planes &in, Planes &out, int b, const KisFilterConfigurationSP) const
{
    // Blur More: 5x5 binomial; Sharpen More: strong 3x3 sharpen;
    // Sharpen Edges: the plain sharpen only where there is an edge
    static const double binom[5] = {1, 4, 6, 4, 1};
    for (int y = 0; y < out.h; ++y) {
        for (int x = 0; x < out.w; ++x) {
            const int cx = x + b;
            const int cy = y + b;
            if (m_kind == BlurMore) {
                for (int c = 0; c < 4; ++c) {
                    double sum = 0;
                    for (int j = -2; j <= 2; ++j)
                        for (int i = -2; i <= 2; ++i)
                            sum += binom[i + 2] * binom[j + 2] * in.at(c, cx + i, cy + j);
                    out.at(c, x, y) = quint16(qBound(0.0, sum / 256.0 + 0.5, 65535.0));
                }
                continue;
            }
            double edge = 0;
            if (m_kind == SharpenEdges) {
                for (int c = 0; c < 3; ++c) {
                    auto p = [&](int dx, int dy) { return double(in.at(c, cx + dx, cy + dy)); };
                    const double gx = (p(1, -1) + 2 * p(1, 0) + p(1, 1)) - (p(-1, -1) + 2 * p(-1, 0) + p(-1, 1));
                    const double gy = (p(-1, 1) + 2 * p(0, 1) + p(1, 1)) - (p(-1, -1) + 2 * p(0, -1) + p(1, -1));
                    edge = qMax(edge, qSqrt(gx * gx + gy * gy) * 0.25);
                }
            }
            for (int c = 0; c < 3; ++c) {
                const double v = in.at(c, cx, cy);
                const double n4 = double(in.at(c, cx - 1, cy)) + in.at(c, cx + 1, cy) + in.at(c, cx, cy - 1) + in.at(c, cx, cy + 1);
                double r;
                if (m_kind == SharpenMore) {
                    const double n8 = n4 + in.at(c, cx - 1, cy - 1) + in.at(c, cx + 1, cy - 1)
                                         + in.at(c, cx - 1, cy + 1) + in.at(c, cx + 1, cy + 1);
                    r = v + (8 * v - n8) * 0.5;
                } else {
                    // about 10% of full range counts as an edge
                    const double t = qBound(0.0, (edge - 4000.0) / 4000.0, 1.0);
                    r = v + (4 * v - n4) * 0.5 * t;
                }
                out.at(c, x, y) = quint16(qBound(0.0, r, 65535.0));
            }
            out.at(3, x, y) = in.at(3, cx, cy);
        }
    }
}

// ------------------------------------------------------------------ Color Halftone

IsColorHalftoneFilter::IsColorHalftoneFilter()
    : IsPlaneFilter(id(), FiltersCategoryArtisticId, i18n("Color &Halftone..."))
{
}

KisFilterConfigurationSP IsColorHalftoneFilter::defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const
{
    KisFilterConfigurationSP config = factoryConfiguration(resourcesInterface);
    config->setProperty("radius", 8);
    config->setProperty("angle1", 108);
    config->setProperty("angle2", 162);
    config->setProperty("angle3", 90);
    config->setProperty("angle4", 45);
    return config;
}

KisConfigWidget *IsColorHalftoneFilter::createConfigurationWidget(QWidget *parent, const KisPaintDeviceSP, bool) const
{
    return new IsFieldsWidget(parent, id().id(),
        {{"radius", i18n("Max. Radius:"), i18n("Pixels"), 4, 127, 0, 1.0, 8, false},
         {"angle1", i18n("Channel 1:"), QStringLiteral("\u00b0"), -360, 360, 0, 1.0, 108, false},
         {"angle2", i18n("Channel 2:"), QStringLiteral("\u00b0"), -360, 360, 0, 1.0, 162, false},
         {"angle3", i18n("Channel 3:"), QStringLiteral("\u00b0"), -360, 360, 0, 1.0, 90, false},
         {"angle4", i18n("Channel 4:"), QStringLiteral("\u00b0"), -360, 360, 0, 1.0, 45, false}});
}

int IsColorHalftoneFilter::border(const KisFilterConfigurationSP config) const
{
    // a dot's cell can reach this far
    return 2 * qBound(4, config ? config->getInt("radius", 8) : 8, 127) + 2;
}

void IsColorHalftoneFilter::run(const Planes &in, Planes &out, int b, const KisFilterConfigurationSP config) const
{
    const double maxR = qBound(4, config ? config->getInt("radius", 8) : 8, 127);
    const double cell = maxR * 2.0 / M_SQRT2 * 1.0;   // dots just touch at full value
    // RGB images use channels 1-3: red, green, blue (planes 2, 1, 0)
    const int plane[3] = {2, 1, 0};
    const QString key[3] = {"angle1", "angle2", "angle3"};
    const double def[3] = {108, 162, 90};

    for (int k = 0; k < 3; ++k) {
        const int c = plane[k];
        const double a = qDegreesToRadians(config ? config->getDouble(key[k], def[k]) : def[k]);
        const double ca = qCos(a), sa = qSin(a);
        for (int y = 0; y < out.h; ++y) {
            for (int x = 0; x < out.w; ++x) {
                // position in the rotated screen (absolute coordinates keep
                // the screen continuous across tiles)
                const double px = x + out.ox, py = y + out.oy;
                const double u = px * ca + py * sa;
                const double v = -px * sa + py * ca;
                const double cu = (qFloor(u / cell) + 0.5) * cell;
                const double cv = (qFloor(v / cell) + 0.5) * cell;
                // the cell centre back in image space, for the sample
                const int sx = qBound(0, qRound(cu * ca - cv * sa) - in.ox, in.w - 1);
                const int sy = qBound(0, qRound(cu * sa + cv * ca) - in.oy, in.h - 1);
                const double value = in.at(c, sx, sy) / 65535.0;
                // brighter channel = bigger dot of that colour (dot area ~ value)
                const double r = maxR * qSqrt(value);
                const double d = qSqrt((u - cu) * (u - cu) + (v - cv) * (v - cv));
                const double cover = qBound(0.0, r - d + 0.5, 1.0);
                out.at(c, x, y) = quint16(cover * 65535.0 + 0.5);
            }
        }
    }
    for (int y = 0; y < out.h; ++y)
        for (int x = 0; x < out.w; ++x) out.at(3, x, y) = in.at(3, x + b, y + b);
}
