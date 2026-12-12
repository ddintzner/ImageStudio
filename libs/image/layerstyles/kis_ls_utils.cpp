/*
 *  SPDX-FileCopyrightText: 2015 Dmitry Kazakov <dimula73@gmail.com>
 *  SPDX-FileCopyrightText: 2021 L. E. Segovia <amy@amyspark.me>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "kis_ls_utils.h"

#include <resources/KoAbstractGradient.h>
#include <resources/KoStopGradient.h>
#include <QtMath>
#include <KoColorSpace.h>
#include <resources/KoPattern.h>


#include "psd.h"

#include "kis_default_bounds.h"
#include "kis_pixel_selection.h"
#include "kis_random_accessor_ng.h"
#include "kis_iterator_ng.h"

#include "kis_convolution_kernel.h"
#include "kis_convolution_painter.h"
#include "kis_gaussian_kernel.h"

#include "kis_fill_painter.h"
#include "kis_gradient_painter.h"
#include "kis_layer_style_filter_environment.h"
#include "kis_selection_filters.h"
#include "kis_multiple_projection.h"
#include "kis_default_bounds_base.h"
#include "kis_cached_paint_device.h"

#include <QThread>
#include <QVector>
#include <thread>
#include <vector>
#include <algorithm>
#include <cmath>
#include <limits>
#include <KoIntegerMaths.h>

namespace KisLsUtils
{

    namespace {
    /**
     * ImageStudio: Bevel & Emboss grows or shrinks the layer's shape once per
     * pixel of Size (60 passes for Size 60), each pass costing about 2 x
     * radius operations per pixel on one thread. A pixel's result only
     * depends on pixels within the radius, and the filter treats everything
     * outside the rect it is given as empty, so horizontal strips are run on
     * all cores, each on a private copy of the strip plus a radius-high
     * margin above and below (clipped to applyRect). The margin rows are
     * thrown away, so the result is identical to one pass over applyRect.
     */
    bool growSelectionInStrips(KisPixelSelectionSP selection, int growSize, const QRect &rect)
    {
        const int radius = qAbs(growSize);
        const int threads = qMin(QThread::idealThreadCount(), 32);
        if (threads < 2 || radius < 2 || rect.width() < 64 || rect.height() < 128) return false;

        const int stripHeight = qMax((rect.height() + threads - 1) / threads, qMax(32, radius));
        QVector<QRect> strips;
        for (int y = rect.top(); y <= rect.bottom(); y += stripHeight) {
            strips << QRect(rect.left(), y, rect.width(), qMin(stripHeight, rect.bottom() - y + 1));
        }
        if (strips.size() < 2) return false;

        // read once on this thread; the workers only touch their own copies
        QVector<quint8> source(rect.width() * rect.height());
        selection->readBytes(source.data(), rect);
        QVector<quint8> result(source.size());

        auto runStrip = [&](const QRect &strip) {
            const QRect proc = strip.adjusted(0, -radius, 0, radius) & rect;
            KisPixelSelectionSP scratch = new KisPixelSelection(selection->defaultBounds());
            scratch->writeBytes(source.constData() + (proc.top() - rect.top()) * rect.width(), proc);
            if (growSize > 0) {
                KisGrowSelectionFilter filter(radius, radius);
                filter.process(scratch, proc);
            } else {
                KisShrinkSelectionFilter filter(radius, radius, false);
                filter.process(scratch, proc);
            }
            scratch->readBytes(result.data() + (strip.top() - rect.top()) * rect.width(), strip);
        };

        std::vector<std::thread> workers;
        workers.reserve(strips.size() - 1);
        for (int i = 1; i < strips.size(); i++) {
            const QRect strip = strips[i];
            workers.emplace_back([&runStrip, strip]() { runStrip(strip); });
        }
        runStrip(strips[0]);
        for (std::thread &t : workers) t.join();

        selection->writeBytes(result.constData(), rect);
        return true;
    }
    }

    void inscribedDiskRadii(const quint8 *mask, int w, int h,
                            bool outsideInSet, int maxRadius, qint16 *result)
    {
        if (w <= 0 || h <= 0) return;
        maxRadius = qMax(0, maxRadius);
        const int vCap = maxRadius + 1; // clearance that fits every radius

        // 1. per column: distance to the nearest pixel outside the set, up
        //    or down the column (0 = the pixel itself is outside)
        QVector<qint16> clear(w * h);
        {
            QVector<qint16> up(w);
            for (int x = 0; x < w; x++) up[x] = outsideInSet ? vCap : 1;
            for (int y = 0; y < h; y++) {
                const quint8 *row = mask + y * w;
                qint16 *c = clear.data() + y * w;
                for (int x = 0; x < w; x++) {
                    if (!row[x]) { up[x] = 0; c[x] = 0; continue; }
                    // up[x] is the distance from the previous row; one more here
                    up[x] = qint16(qMin<int>(vCap, (y == 0 ? up[x] : up[x] + 1)));
                    c[x] = up[x];
                }
                if (y == 0) {
                    // the first row: distance to the row above the mask
                    for (int x = 0; x < w; x++) {
                        if (row[x]) { up[x] = qint16(outsideInSet ? vCap : 1); c[x] = up[x]; }
                    }
                }
            }
            QVector<qint16> down(w);
            for (int x = 0; x < w; x++) down[x] = outsideInSet ? vCap : 1;
            for (int y = h - 1; y >= 0; y--) {
                const quint8 *row = mask + y * w;
                qint16 *c = clear.data() + y * w;
                for (int x = 0; x < w; x++) {
                    if (!row[x]) { down[x] = 0; continue; }
                    const int d = (y == h - 1) ? (outsideInSet ? vCap : 1) : qMin<int>(vCap, down[x] + 1);
                    down[x] = qint16(d);
                    if (d < c[x]) c[x] = qint16(d);
                }
            }
        }

        // 2. table: largest radius r (>= d) whose disk fits a column at
        //    horizontal offset d with clearance v, or d - 1 if none does.
        //    Column extent of the disk at offset d, as in computeBorder().
        const int vSize = vCap + 1;
        QVector<qint16> table((maxRadius + 1) * vSize);
        for (int d = 0; d <= maxRadius; d++) {
            for (int v = 0; v < vSize; v++) {
                int best = d - 1;
                for (int r = maxRadius; r >= d; r--) {
                    int extent;
                    if (d == 0) {
                        extent = r;
                    } else {
                        const double tmp = d - 0.5;
                        extent = int(std::rint(std::sqrt(double(r) * r - tmp * tmp)));
                    }
                    if (extent < v) { best = r; break; }
                }
                table[d * vSize + v] = qint16(best);
            }
        }

        // 3. per pixel: widen the disk until a column doesn't fit. Pixels
        //    whose whole (2 maxRadius + 1) square is in the set (most of a
        //    large shape's inside) take maxRadius from a summed-area table.
        QVector<quint32> area((w + 1) * (h + 1), 0);
        for (int y = 0; y < h; y++) {
            const quint8 *row = mask + y * w;
            const quint32 *above = area.constData() + y * (w + 1);
            quint32 *cur = area.data() + (y + 1) * (w + 1);
            quint32 rowSum = 0;
            for (int x = 0; x < w; x++) {
                rowSum += row[x] ? 1 : 0;
                cur[x + 1] = above[x + 1] + rowSum;
            }
        }
        auto squareInSet = [&](int x, int y) -> bool {
            const int x0 = x - maxRadius, x1 = x + maxRadius + 1;
            const int y0 = y - maxRadius, y1 = y + maxRadius + 1;
            const int cx0 = qMax(0, x0), cx1 = qMin(w, x1), cy0 = qMax(0, y0), cy1 = qMin(h, y1);
            const bool clipped = cx0 != x0 || cx1 != x1 || cy0 != y0 || cy1 != y1;
            if (clipped && !outsideInSet) return false;
            const quint32 inside = area[cy1 * (w + 1) + cx1] - area[cy0 * (w + 1) + cx1]
                                 - area[cy1 * (w + 1) + cx0] + area[cy0 * (w + 1) + cx0];
            return inside == quint32((cx1 - cx0) * (cy1 - cy0));
        };

        const qint16 outsideColumn = qint16(outsideInSet ? vCap : 0);
        for (int y = 0; y < h; y++) {
            const qint16 *c = clear.constData() + y * w;
            qint16 *out = result + y * w;
            for (int x = 0; x < w; x++) {
                if (!c[x]) { out[x] = -1; continue; }
                if (squareInSet(x, y)) { out[x] = qint16(maxRadius); continue; }
                int m = std::numeric_limits<int>::max();
                int r = maxRadius;
                for (int d = 0; d <= maxRadius; d++) {
                    const int xl = x - d, xr = x + d;
                    const int vl = xl >= 0 ? c[xl] : outsideColumn;
                    const int vr = xr < w ? c[xr] : outsideColumn;
                    const qint16 *t = table.constData() + d * vSize;
                    m = qMin(m, int(qMin(t[vl], t[vr])));
                    if (m < d) { r = d - 1; break; }
                    if (d == maxRadius) r = qMin(m, maxRadius);
                }
                out[x] = qint16(r);
            }
        }
    }

    namespace {
    // reads rect of a selection; true when every value is 0 or 255
    bool readMask(KisPixelSelectionSP selection, const QRect &rect, QVector<quint8> *bytes)
    {
        bytes->resize(rect.width() * rect.height());
        selection->readBytes(bytes->data(), rect);
        for (quint8 v : *bytes) {
            if (v != 0 && v != 255) return false;
        }
        return true;
    }

    // one radius map: pixels of `bytes` passing `inSet` define the set
    template <class Pred>
    QVector<qint16> radiusMap(const QVector<quint8> &bytes, int w, int h, bool outsideInSet, int maxRadius, Pred inSet)
    {
        QVector<quint8> mask(bytes.size());
        for (int i = 0; i < bytes.size(); i++) mask[i] = inSet(bytes[i]) ? 1 : 0;
        QVector<qint16> radii(bytes.size());
        inscribedDiskRadii(mask.constData(), w, h, outsideInSet, maxRadius, radii.data());
        return radii;
    }

    bool legacyBevelRequested()
    {
        static const bool legacy = qEnvironmentVariableIsSet("IMAGESTUDIO_FX_BEVEL_LEGACY");
        return legacy;
    }
    }

    namespace {
    /**
     * Grey erosion of an 8-bit mask by GIMP's disk of any radius up to
     * maxRadius, per pixel and on demand. Two radius maps say up to which
     * radius the disk only sees 255s (full) and only non-zeros (any); the
     * value is 255 below, 0 above, and in between (where the disk reaches
     * the soft edge) the true minimum over the disk, read column by column
     * starting at each column's distance to its first non-255 pixel. Soft
     * edges wider than a few radii (feathered masks) are interpolated
     * instead, to keep the cost bounded.
     */
    struct DiskEroder
    {
        static const int exactBand = 4;

        int w = 0, h = 0, maxRadius = 0;
        quint8 outsideValue = 0;
        QVector<quint8> values;
        QVector<qint16> full, any, clearance, extent;

        DiskEroder(QVector<quint8> v, int w_, int h_, quint8 outside, int maxR, bool binary)
            : w(w_), h(h_), maxRadius(maxR), outsideValue(outside), values(std::move(v))
        {
            const bool outsideIn = outside == 255;
            QVector<quint8> mask(values.size());
            for (int i = 0; i < values.size(); i++) mask[i] = values[i] == 255;
            full.resize(values.size());
            inscribedDiskRadii(mask.constData(), w, h, outsideIn, maxRadius, full.data());
            if (binary) {
                any = full;
                return;
            }
            for (int i = 0; i < values.size(); i++) mask[i] = values[i] > 0;
            any.resize(values.size());
            inscribedDiskRadii(mask.constData(), w, h, outsideIn || outside > 0, maxRadius, any.data());

            // column clearance of the all-255 set (as in inscribedDiskRadii)
            const int cap = maxRadius + 1;
            clearance.resize(values.size());
            QVector<qint16> run(w, qint16(outsideIn ? cap : 1));
            for (int y = 0; y < h; y++) {
                for (int x = 0; x < w; x++) {
                    const int i = y * w + x;
                    if (values[i] != 255) { run[x] = 0; clearance[i] = 0; continue; }
                    run[x] = qint16(y == 0 ? (outsideIn ? cap : 1) : qMin(cap, run[x] + 1));
                    clearance[i] = run[x];
                }
            }
            run.fill(qint16(outsideIn ? cap : 1));
            for (int y = h - 1; y >= 0; y--) {
                for (int x = 0; x < w; x++) {
                    const int i = y * w + x;
                    if (values[i] != 255) { run[x] = 0; continue; }
                    run[x] = qint16(y == h - 1 ? (outsideIn ? cap : 1) : qMin(cap, run[x] + 1));
                    clearance[i] = qMin(clearance[i], run[x]);
                }
            }
            extent.resize((maxRadius + 1) * (maxRadius + 1));
            for (int r = 0; r <= maxRadius; r++) {
                for (int d = 0; d <= r; d++) {
                    const double tmp = d - 0.5;
                    extent[r * (maxRadius + 1) + d] = qint16(d == 0 ? r : int(std::rint(std::sqrt(double(r) * r - tmp * tmp))));
                }
            }
        }

        quint8 at(int x, int y) const {
            return (x < 0 || y < 0 || x >= w || y >= h) ? outsideValue : values[y * w + x];
        }

        /// eroded value (0..255) at pixel x, y for radius r >= 1
        int value(int x, int y, int r) const {
            const int idx = y * w + x;
            const int f = full[idx], a = any[idx];
            if (r <= f) return 255;
            if (r > a) return 0;

            if (a - qMax(f, 0) > exactBand) {
                // wide soft edge: a straight line between the two radii
                const qreal lo = f >= 0 ? f : 0;
                const qreal tlo = f >= 0 ? 255.0 : values[idx];
                return qRound(tlo * (a + 1 - r) / (a + 1 - lo));
            }

            int m = 255;
            const qint16 *ext = extent.constData() + r * (maxRadius + 1);
            for (int d = 0; d <= r && m > 0; d++) {
                const int c = ext[d];
                for (int side = 0; side < (d ? 2 : 1); side++) {
                    const int cx = side ? x + d : x - d;
                    if (cx < 0 || cx >= w) { m = qMin<int>(m, outsideValue); continue; }
                    const int v = clearance[y * w + cx];
                    if (c < v) continue; // everything this column sees is 255
                    for (int dy = qMax(v, 0); dy <= c && m > 0; dy++) {
                        m = qMin<int>(m, at(cx, y - dy));
                        m = qMin<int>(m, at(cx, y + dy));
                    }
                }
            }
            return m;
        }
    };
    }

    void paintBevelRamp(KisPixelSelectionSP src, KisPixelSelectionSP dst,
                        const QRect &applyRect, int size, int initialSize, bool invert)
    {
        if (size <= 0 || applyRect.isEmpty()) return;

        // grow sizes run from initialSize - 1 down to initialSize - size
        const int maxGrow = qMax(0, initialSize - 1);
        const int maxShrink = qMax(0, size - initialSize);

        // the classic code painted each step over the filter's change rect
        // (applyRect grown by g for a grow; KisShrinkSelectionFilter's is
        // applyRect itself); outside applyRect the step's mask was the
        // unprocessed shape
        const QRect paintRect = applyRect.adjusted(-maxGrow, -maxGrow, maxGrow, maxGrow);
        const int pw = paintRect.width(), ph = paintRect.height();

        QVector<quint8> shape(pw * ph);
        src->readBytes(shape.data(), paintRect);
        QVector<quint8> out(pw * ph);
        dst->readBytes(out.data(), paintRect);

        const int w = applyRect.width(), h = applyRect.height();
        QVector<quint8> inner(w * h);
        src->readBytes(inner.data(), applyRect);
        bool binary = true;
        for (quint8 v : inner) if (v != 0 && v != 255) { binary = false; break; }

        // pixels outside applyRect are empty, like the classic filters see them
        QScopedPointer<DiskEroder> shrink, grow;
        if (maxShrink > 0) {
            shrink.reset(new DiskEroder(inner, w, h, 0, maxShrink, binary));
        }
        if (maxGrow > 0) {
            QVector<quint8> inverted(inner.size());
            for (int i = 0; i < inner.size(); i++) inverted[i] = 255 - inner[i];
            grow.reset(new DiskEroder(inverted, w, h, 255, maxGrow, binary));
        }

        QVector<quint8> values(size);
        for (int i = 0; i < size; i++) {
            values[i] = invert ? quint8(qRound(qreal(size - i - 1) / size * 255.0))
                               : quint8(qRound(qreal(i + 1) / size * 255.0));
        }

        for (int py = 0; py < ph; py++) {
            const int y = paintRect.top() + py;
            for (int px = 0; px < pw; px++) {
                const int x = paintRect.left() + px;
                quint8 &d = out[py * pw + px];

                if (applyRect.contains(x, y)) {
                    const int ix = x - applyRect.left(), iy = y - applyRect.top();
                    const quint8 a = inner[iy * w + ix];

                    // step i's mask (0..255), never increasing with i
                    auto maskAt = [&](int i) -> int {
                        const int g = initialSize - i - 1;
                        if (g > 0) return 255 - grow->value(ix, iy, g);
                        if (g == 0) return a;
                        return shrink->value(ix, iy, -g);
                    };

                    // steps with a full mask just overwrite: find the last one
                    int lo = 0, hi = size; // first step whose mask is below 255
                    while (lo < hi) {
                        const int mid = (lo + hi) / 2;
                        if (maskAt(mid) == 255) lo = mid + 1; else hi = mid;
                    }
                    if (lo > 0) d = values[lo - 1];
                    for (int i = lo; i < size; i++) {
                        const int m = maskAt(i);
                        if (m <= 0) break;
                        d = quint8(UINT8_BLEND(values[i], d, m));
                    }
                } else {
                    // the margin: grow steps whose change rect reaches it
                    // paint through the unprocessed shape
                    const int dist = qMax(qMax(applyRect.left() - x, x - applyRect.right()),
                                          qMax(applyRect.top() - y, y - applyRect.bottom()));
                    const int m = shape[py * pw + px];
                    if (!m) continue;
                    for (int i = 0; i < size; i++) {
                        const int g = initialSize - i - 1;
                        if (g <= 0 || g < dist) continue;
                        d = m == 255 ? values[i] : quint8(UINT8_BLEND(values[i], d, m));
                    }
                }
            }
        }

        dst->writeBytes(out.constData(), paintRect);
    }

    QRect growSelectionUniform(KisPixelSelectionSP selection, int growSize, const QRect &applyRect)
    {
        QRect changeRect = applyRect;

        // ImageStudio: hard-edged shapes (the usual case) in one exact pass
        if (growSize != 0 && !legacyBevelRequested() && !applyRect.isEmpty()) {
            QVector<quint8> bytes;
            if (readMask(selection, applyRect, &bytes)) {
                const int r = qAbs(growSize);
                const int w = applyRect.width(), h = applyRect.height();
                QVector<qint16> radii = growSize > 0
                    ? radiusMap(bytes, w, h, true, r, [](quint8 v) { return v == 0; })
                    : radiusMap(bytes, w, h, false, r, [](quint8 v) { return v == 255; });
                for (int i = 0; i < bytes.size(); i++) {
                    const bool keep = radii[i] >= r;
                    bytes[i] = growSize > 0 ? (keep ? 0 : 255) : (keep ? 255 : 0);
                }
                selection->writeBytes(bytes.constData(), applyRect);
                if (growSize > 0) {
                    KisGrowSelectionFilter filter(growSize, growSize);
                    return filter.changeRect(applyRect, selection->defaultBounds());
                } else {
                    KisShrinkSelectionFilter filter(-growSize, -growSize, false);
                    return filter.changeRect(applyRect, selection->defaultBounds());
                }
            }
        }

        if (growSize > 0) {
            KisGrowSelectionFilter filter(growSize, growSize);
            changeRect = filter.changeRect(applyRect, selection->defaultBounds());
            if (!growSelectionInStrips(selection, growSize, applyRect)) {
                filter.process(selection, applyRect);
            }
        } else if (growSize < 0) {
            KisShrinkSelectionFilter filter(qAbs(growSize), qAbs(growSize), false);
            changeRect = filter.changeRect(applyRect, selection->defaultBounds());
            if (!growSelectionInStrips(selection, growSize, applyRect)) {
                filter.process(selection, applyRect);
            }
        }

        return changeRect;
    }

    void selectionFromAlphaChannel(KisPaintDeviceSP srcDevice,
                                      KisSelectionSP dstSelection,
                                      const QRect &srcRect)
    {
        const KoColorSpace *cs = srcDevice->colorSpace();


        KisPixelSelectionSP selection = dstSelection->pixelSelection();

        KisSequentialConstIterator srcIt(srcDevice, srcRect);
        KisSequentialIterator dstIt(selection, srcRect);

        while (srcIt.nextPixel() && dstIt.nextPixel()) {
            quint8 *dstPtr = dstIt.rawData();
            const quint8* srcPtr = srcIt.rawDataConst();
            *dstPtr = cs->opacityU8(srcPtr);
        }

    }

    void findEdge(KisPixelSelectionSP selection, const QRect &applyRect, const bool edgeHidden)
    {
        KisSequentialIterator dstIt(selection, applyRect);

        if (edgeHidden) {
            while(dstIt.nextPixel()) {
                quint8 *pixelPtr = dstIt.rawData();

                *pixelPtr =
                    (*pixelPtr < 24) ?
                    *pixelPtr * 10 : 0xFF;

            }
        } else {
            while(dstIt.nextPixel()) {
                quint8 *pixelPtr = dstIt.rawData();
                *pixelPtr = 0xFF;

            }
        }
    }

    namespace {
        // ImageStudio: color math for the gradient Method
        qreal srgbToLinear(qreal c) { return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); }
        qreal linearToSrgb(qreal c) { return c <= 0.0031308 ? c * 12.92 : 1.055 * std::pow(c, 1.0 / 2.4) - 0.055; }

        void linearToOklab(const qreal rgb[3], qreal lab[3])
        {
            const qreal l = std::cbrt(0.4122214708 * rgb[0] + 0.5363325363 * rgb[1] + 0.0514459929 * rgb[2]);
            const qreal m = std::cbrt(0.2119034982 * rgb[0] + 0.6806995451 * rgb[1] + 0.1073969566 * rgb[2]);
            const qreal s = std::cbrt(0.0883024619 * rgb[0] + 0.2817188376 * rgb[1] + 0.6299787005 * rgb[2]);
            lab[0] = 0.2104542553 * l + 0.7936177850 * m - 0.0040720468 * s;
            lab[1] = 1.9779984951 * l - 2.4285922050 * m + 0.4505937099 * s;
            lab[2] = 0.0259040371 * l + 0.7827717662 * m - 0.8086757660 * s;
        }

        void oklabToLinear(const qreal lab[3], qreal rgb[3])
        {
            const qreal l_ = lab[0] + 0.3963377774 * lab[1] + 0.2158037573 * lab[2];
            const qreal m_ = lab[0] - 0.1055613458 * lab[1] - 0.0638541728 * lab[2];
            const qreal s_ = lab[0] - 0.0894841775 * lab[1] - 1.2914855480 * lab[2];
            const qreal l = l_ * l_ * l_, m = m_ * m_ * m_, s = s_ * s_ * s_;
            rgb[0] = +4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s;
            rgb[1] = -1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s;
            rgb[2] = -0.0041960863 * l - 0.7034134838 * m + 1.7076926963 * s;
        }

        QColor mixColors(const QColor &a, const QColor &b, qreal f, psd_gradient_method method)
        {
            if (method == psd_gradient_method_smooth) {
                f = f * f * (3.0 - 2.0 * f);
            }
            const qreal alpha = a.alphaF() + (b.alphaF() - a.alphaF()) * f;
            qreal ca[3] = {a.redF(), a.greenF(), a.blueF()};
            qreal cb[3] = {b.redF(), b.greenF(), b.blueF()};
            qreal out[3];

            if (method == psd_gradient_method_linear || method == psd_gradient_method_perceptual) {
                for (int i = 0; i < 3; i++) { ca[i] = srgbToLinear(ca[i]); cb[i] = srgbToLinear(cb[i]); }
                if (method == psd_gradient_method_perceptual) {
                    qreal la[3], lb[3], lo[3];
                    linearToOklab(ca, la);
                    linearToOklab(cb, lb);
                    for (int i = 0; i < 3; i++) lo[i] = la[i] + (lb[i] - la[i]) * f;
                    oklabToLinear(lo, out);
                } else {
                    for (int i = 0; i < 3; i++) out[i] = ca[i] + (cb[i] - ca[i]) * f;
                }
                for (int i = 0; i < 3; i++) out[i] = linearToSrgb(qBound(0.0, out[i], 1.0));
            } else {
                for (int i = 0; i < 3; i++) out[i] = ca[i] + (cb[i] - ca[i]) * f;
            }

            QColor result;
            result.setRgbF(qBound(0.0, out[0], 1.0), qBound(0.0, out[1], 1.0), qBound(0.0, out[2], 1.0), qBound(0.0, alpha, 1.0));
            return result;
        }
    }

    KoAbstractGradientSP gradientWithMethod(KoAbstractGradientSP gradient, psd_gradient_method method)
    {
        if (!gradient || method == psd_gradient_method_classic) return gradient;

        KoStopGradientSP stopGradient = gradient.dynamicCast<KoStopGradient>();
        if (!stopGradient) return gradient; // segment gradients keep their own interpolation

        QList<KoGradientStop> stops = stopGradient->stops();
        if (stops.size() < 2) return gradient;
        std::sort(stops.begin(), stops.end(), KoGradientStopValueSort());

        const int samples = 128;
        QList<KoGradientStop> result;
        for (int i = 0; i <= samples; i++) {
            const qreal t = qreal(i) / samples;
            int right = 0;
            while (right < stops.size() - 1 && stops[right].position < t) right++;
            const int left = qMax(0, right - 1);
            const KoGradientStop &a = stops[left];
            const KoGradientStop &b = stops[right];
            const qreal span = b.position - a.position;
            const qreal f = span > 1e-6 ? qBound(0.0, (t - a.position) / span, 1.0) : (t >= b.position ? 1.0 : 0.0);
            const QColor c = mixColors(a.color.toQColor(), b.color.toQColor(), f, method);
            result << KoGradientStop(t, KoColor(c, a.color.colorSpace()), COLORSTOP);
        }

        KoStopGradientSP copy = stopGradient->clone().dynamicCast<KoStopGradient>();
        if (!copy) return gradient;
        copy->setStops(result);
        return copy;
    }

    qreal psBlurRadius(qreal size)
    {
        if (size <= 0) return 0;
        return qMax(qreal(0.0), (0.42 * size - 0.3) / 0.3);
    }

    QRect growRectFromRadius(const QRect &rc, qreal radius)
    {
        int halfSize = KisGaussianKernel::kernelSizeFromRadius(radius) / 2;
        return rc.adjusted(-halfSize, -halfSize, halfSize, halfSize);
    }

    void applyGaussianWithTransaction(KisPixelSelectionSP selection,
                                      const QRect &applyRect,
                                      qreal radius)
    {
        // ImageStudio: three box blurs, constant cost for any Size
        if (KisGaussianKernel::applyGaussianU8Fast(selection, applyRect, radius)) {
            return;
        }

        KisGaussianKernel::applyGaussian(selection, applyRect,
                                         radius, radius,
                                         QBitArray(), 0, true,
                                         BORDER_IGNORE);
    }

    namespace Private {
        void getGradientTable(const KoAbstractGradient *gradient,
                              QVector<KoColor> *table,
                              const KoColorSpace *colorSpace)
        {
            KIS_ASSERT_RECOVER_RETURN(table->size() == 256);

            for (int i = 0; i < 256; i++) {
                gradient->colorAt(((*table)[i]), qreal(i) / 255.0);
                (*table)[i].convertTo(colorSpace);
            }
        }

        struct LinearGradientIndex
        {
            int popOneIndex(int selectionAlpha) {
                return 255 - selectionAlpha;
            }

            bool nextPixel() {
                return true;
            }
        };

        struct JitterGradientIndex
        {
            JitterGradientIndex(const QRect &applyRect,
                                int jitter,
                                const KisLayerStyleFilterEnvironment *env)
                : randomSelection(env->cachedRandomSelection(applyRect)),
                  noiseIt(randomSelection, applyRect),
                  m_jitterCoeff(jitter * 255 / 100)
                {
                }

            int popOneIndex(int selectionAlpha) {
                int gradientIndex = 255 - selectionAlpha;
                gradientIndex += m_jitterCoeff * *noiseIt.rawDataConst() >> 8;
                gradientIndex &= 0xFF;

                return gradientIndex;
            }

            bool nextPixel() {
                return noiseIt.nextPixel();
            }

        private:
            KisPixelSelectionSP randomSelection;
            KisSequentialConstIterator noiseIt;
            int m_jitterCoeff;
        };

        template <class IndexFetcher>
        void applyGradientImpl(KisPaintDeviceSP device,
                               KisPixelSelectionSP selection,
                               const QRect &applyRect,
                               const QVector<KoColor> &table,
                               bool edgeHidden,
                               IndexFetcher &indexFetcher)
        {
            KIS_ASSERT_RECOVER_RETURN(
                *table.first().colorSpace() == *device->colorSpace());

            const KoColorSpace *cs = device->colorSpace();
            const int pixelSize = cs->pixelSize();

            KisSequentialConstIterator selIt(selection, applyRect);
            KisSequentialIterator dstIt(device, applyRect);

            if (edgeHidden) {

                while (selIt.nextPixel() &&
                       dstIt.nextPixel() &&
                       indexFetcher.nextPixel()) {

                    quint8 selAlpha = *selIt.rawDataConst();
                    int gradientIndex = indexFetcher.popOneIndex(selAlpha);
                    const KoColor &color = table[gradientIndex];
                    quint8 tableAlpha = color.opacityU8();

                    memcpy(dstIt.rawData(), color.data(), pixelSize);

                    if (selAlpha < 24 && tableAlpha == 255) {
                        tableAlpha = int(selAlpha) * 10 * tableAlpha >> 8;
                        cs->setOpacity(dstIt.rawData(), tableAlpha, 1);
                    }

                }

            } else {

                while (selIt.nextPixel() &&
                       dstIt.nextPixel() &&
                       indexFetcher.nextPixel()) {

                    int gradientIndex = indexFetcher.popOneIndex(*selIt.rawDataConst());
                    const KoColor &color = table[gradientIndex];
                    memcpy(dstIt.rawData(), color.data(), pixelSize);
                }
            }
        }

        void applyGradient(KisPaintDeviceSP device,
                           KisPixelSelectionSP selection,
                           const QRect &applyRect,
                           const QVector<KoColor> &table,
                           bool edgeHidden,
                           int jitter,
                           const KisLayerStyleFilterEnvironment *env)
        {
            if (!jitter) {
                LinearGradientIndex fetcher;
                applyGradientImpl(device, selection, applyRect, table, edgeHidden, fetcher);
            } else {
                JitterGradientIndex fetcher(applyRect, jitter, env);
                applyGradientImpl(device, selection, applyRect, table, edgeHidden, fetcher);
            }
        }
    }

    const int noiseNeedBorder = 8;

    void applyNoise(KisPixelSelectionSP selection,
                    const QRect &applyRect,
                    int noise,
                    const psd_layer_effects_context *context,
                    KisLayerStyleFilterEnvironment *env)
    {
        Q_UNUSED(context);

        const QRect overlayRect = kisGrowRect(applyRect, noiseNeedBorder);

        KisPixelSelectionSP randomSelection = env->cachedRandomSelection(overlayRect);


        KisCachedSelection::Guard s1(*env->cachedSelection());
        KisPixelSelectionSP randomOverlay = s1.selection()->pixelSelection();

        KisSequentialConstIterator noiseIt(randomSelection, overlayRect);
        KisSequentialConstIterator srcIt(selection, overlayRect);
        KisRandomAccessorSP dstIt = randomOverlay->createRandomAccessorNG();

        while (noiseIt.nextPixel() && srcIt.nextPixel()) {
            int itX = noiseIt.x();
            int itY = noiseIt.y();

            int x = itX + (*noiseIt.rawDataConst() >> 4) - 8;
            int y = itY + (*noiseIt.rawDataConst() & 0x0F) - 8;
            x = (x + itX) >> 1;
            y = (y + itY) >> 1;

            dstIt->moveTo(x, y);

            quint8 dstAlpha = *dstIt->rawData();
            quint8 srcAlpha = *srcIt.rawDataConst();

            int value = qMin(255, dstAlpha + srcAlpha);

            *dstIt->rawData() = value;
        }

        KisPainter gc(selection);
        gc.setOpacityF(qreal(noise) / 100.0);
        gc.setCompositeOpId(COMPOSITE_COPY);
        gc.bitBlt(applyRect.topLeft(), randomOverlay, applyRect);
    }

    //const int FULL_PERCENT_RANGE = 100;

    void adjustRange(KisPixelSelectionSP selection, const QRect &applyRect, const int range)
    {
        KIS_ASSERT_RECOVER_RETURN(range >= 1 && range <= 100);

        quint8 rangeTable[256];
        for(int i = 0; i < 256; i ++) {
            quint8 value = i * 100 / range;
            rangeTable[i] = qMin(value, quint8(255));
        }

        KisSequentialIterator dstIt(selection, applyRect);

        while (dstIt.nextPixel()) {
            quint8 *pixelPtr = dstIt.rawData();
            *pixelPtr = rangeTable[*pixelPtr];
        }
    }

    void applyContourCorrection(KisPixelSelectionSP selection,
                                const QRect &applyRect,
                                const quint8 *lookup_table,
                                bool antiAliased,
                                bool edgeHidden)
    {
        quint8 contour[PSD_LOOKUP_TABLE_SIZE] = {
            0x00, 0x0b, 0x16, 0x21, 0x2c, 0x37, 0x42, 0x4d, 0x58, 0x63, 0x6e, 0x79, 0x84, 0x8f, 0x9a, 0xa5,
            0xb0, 0xbb, 0xc6, 0xd1, 0xdc, 0xf2, 0xfd, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
            0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
            0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
            0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
            0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
            0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
            0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
            0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
            0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
            0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
            0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
            0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
            0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
            0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
            0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff};

        if (edgeHidden) {
            if (antiAliased) {
                for (int i = 0; i < PSD_LOOKUP_TABLE_SIZE; i++) {
                    contour[i] = contour[i] * lookup_table[i] >> 8;
                }
            } else {
                for (int i = 0; i < PSD_LOOKUP_TABLE_SIZE; i++) {
                    contour[i] = contour[i] * lookup_table[(int)((int)(i / 2.55) * 2.55 + 0.5)] >> 8;
                }
            }
        } else {
            if (antiAliased) {
                for (int i = 0; i < PSD_LOOKUP_TABLE_SIZE; i++) {
                    contour[i] = lookup_table[i];
                }
            } else {
                for (int i = 0; i < PSD_LOOKUP_TABLE_SIZE; i++) {
                    contour[i] = lookup_table[(int)((int)(i / 2.55) * 2.55 + 0.5)];
                }
            }
        }

        KisSequentialIterator dstIt(selection, applyRect);
        while (dstIt.nextPixel()) {
            quint8 *pixelPtr = dstIt.rawData();
            *pixelPtr = contour[*pixelPtr];
        }
    }

    void knockOutSelection(KisPixelSelectionSP selection,
                           KisPixelSelectionSP knockOutSelection,
                           const QRect &srcRect,
                           const QRect &dstRect,
                           const QRect &totalNeedRect,
                           const bool knockOutInverted)
    {
        KIS_ASSERT_RECOVER_RETURN(knockOutSelection);

        QRect knockOutRect = !knockOutInverted ? srcRect : totalNeedRect;
        knockOutRect &= dstRect;

        KisPainter gc(selection);
        gc.setCompositeOpId(COMPOSITE_ERASE);
        gc.bitBlt(knockOutRect.topLeft(), knockOutSelection, knockOutRect);
    }

    void fillPattern(KisPaintDeviceSP fillDevice,
                     const QRect &applyRect,
                     KisLayerStyleFilterEnvironment *env,
                     int scale,
                     KoPatternSP pattern,
                     int horizontalPhase,
                     int verticalPhase,
                     bool alignWithLayer)
    {
        KIS_SAFE_ASSERT_RECOVER_RETURN(pattern);

        QSize psize(pattern->width(), pattern->height());

        QPoint patternOffset(qreal(psize.width()) * horizontalPhase / 100,
                             qreal(psize.height()) * verticalPhase / 100);

        const QRect boundsRect = alignWithLayer ?
            env->layerBounds() : env->defaultBounds();

        patternOffset -= boundsRect.topLeft();

        patternOffset.rx() %= psize.width();
        patternOffset.ry() %= psize.height();

        QRect fillRect = applyRect | applyRect.translated(patternOffset);

        KisFillPainter gc(fillDevice);
        QTransform transform;
        transform.translate(-patternOffset.x(), -patternOffset.y());
        qreal scaleNorm = qreal(scale*0.01);
        transform.scale(scaleNorm, scaleNorm);
        gc.fillRectNoCompose(fillRect, pattern, transform);
        gc.end();
    }

    void fillOverlayDevice(KisPaintDeviceSP fillDevice,
                           const QRect &applyRect,
                           const psd_layer_effects_overlay_base *config,
                           KisResourcesInterfaceSP resourcesInterface,
                           KisLayerStyleFilterEnvironment *env)
    {
        if (config->fillType() == psd_fill_solid_color) {
            KoColor color(config->color(), fillDevice->colorSpace());
            fillDevice->setDefaultPixel(color);

        } else if (config->fillType() == psd_fill_pattern) {
            KoPatternSP pattern = config->pattern(resourcesInterface);

            KIS_SAFE_ASSERT_RECOVER_RETURN(pattern);

            if (pattern->hasAlpha()) {
                pattern = env->cachedFlattenedPattern(pattern);
            }

            fillPattern(fillDevice, applyRect, env,
                        config->scale(), pattern,
                        config->horizontalPhase(),
                        config->verticalPhase(),
                        config->alignWithLayer());
        } else if (config->fillType() == psd_fill_gradient) {
            const QRect boundsRect = config->alignWithLayer() ?
                env->layerBounds() : env->defaultBounds();

            QPoint center = boundsRect.center();
            center += QPoint(boundsRect.width() * config->gradientXOffset() / 100,
                             boundsRect.height() * config->gradientYOffset() / 100);

            int width = (boundsRect.width() * config->scale() + 100) / 200;
            int height = (boundsRect.height() * config->scale() + 100) / 200;

            /* copy paste from libpsd */

            int angle = config->angle();
            int corner_angle = (int)(atan((qreal)boundsRect.height() / boundsRect.width()) * 180 / M_PI + 0.5);
            int sign_x = 1;
            int sign_y = 1;


            if(angle < 0) {
                angle += 360;
            }

            if (angle >= 90 && angle < 180) {
                angle = 180 - angle;
                sign_x = -1;
            } else if (angle >= 180 && angle < 270) {
                angle = angle - 180;
                sign_x = -1;
                sign_y = -1;
            } else if (angle >= 270 && angle <= 360) {
                angle = 360 - angle;
                sign_y = -1;
            }

            int radius_x = 0;
            int radius_y = 0;

            if (angle <= corner_angle) {
                radius_x = width;
                radius_y = (int)(radius_x * tan(kisDegreesToRadians(qreal(angle))) + 0.5);
            } else {
                radius_y = height;
                radius_x = (int)(radius_y / tan(kisDegreesToRadians(qreal(angle))) + 0.5);
            }

            int radius_corner = (int)(std::sqrt((qreal)(radius_x * radius_x + radius_y * radius_y)) + 0.5);

            /* end of copy paste from libpsd */

            KisGradientPainter gc(fillDevice);
            gc.setGradient(gradientWithMethod(config->gradient(resourcesInterface), config->gradientMethod()));
            QPointF gradStart;
            QPointF gradEnd;
            KisGradientPainter::enumGradientRepeat repeat =
                KisGradientPainter::GradientRepeatNone;

            QPoint rectangularOffset(sign_x * radius_x, -sign_y * radius_y);


            switch(config->style())
            {
            case psd_gradient_style_linear:
                gc.setGradientShape(KisGradientPainter::GradientShapeLinear);
                repeat = KisGradientPainter::GradientRepeatNone;
                gradStart = center - rectangularOffset;
                gradEnd = center + rectangularOffset;
                break;

            case psd_gradient_style_radial:
                gc.setGradientShape(KisGradientPainter::GradientShapeRadial);
                repeat = KisGradientPainter::GradientRepeatNone;
                gradStart = center;
                gradEnd = center + QPointF(radius_corner, 0);
                break;

            case psd_gradient_style_angle:
                gc.setGradientShape(KisGradientPainter::GradientShapeConical);
                repeat = KisGradientPainter::GradientRepeatNone;
                gradStart = center;
                gradEnd = center + rectangularOffset;
                break;

            case psd_gradient_style_reflected:
                gc.setGradientShape(KisGradientPainter::GradientShapeLinear);
                repeat = KisGradientPainter::GradientRepeatAlternate;
                gradStart = center - rectangularOffset;
                gradEnd = center;
                break;

            case psd_gradient_style_diamond:
                gc.setGradientShape(KisGradientPainter::GradientShapeBiLinear);
                repeat = KisGradientPainter::GradientRepeatNone;
                gradStart = center - rectangularOffset;
                gradEnd = center + rectangularOffset;
                break;
            default:
                qFatal("Gradient Overlay: unknown switch case!");
                break;
            }

            gc.paintGradient(gradStart, gradEnd,
                             repeat, 0.0,
                             config->reverse(),
                             applyRect,
                             config->dither());
        }
    }

    void applyFinalSelection(const QString &projectionId,
                             KisSelectionSP baseSelection,
                             KisPaintDeviceSP srcDevice,
                             KisMultipleProjection *dst,
                             const QRect &/*srcRect*/,
                             const QRect &dstRect,
                             const psd_layer_effects_context */*context*/,
                             const psd_layer_effects_shadow_base *config,
                             KisResourcesInterfaceSP resourcesInterface,
                             const KisLayerStyleFilterEnvironment *env)
    {
        const KoColor effectColor(config->color(), srcDevice->colorSpace());

        const QRect effectRect(dstRect);
        const QString compositeOp = config->blendMode();
        const quint8 opacityU8 = quint8(qRound(255.0 / 100.0 * config->opacity()));
        KisPaintDeviceSP dstDevice = dst->getProjection(projectionId, compositeOp, opacityU8, QBitArray(), srcDevice);

        if (config->fillType() == psd_fill_solid_color) {
            KisFillPainter gc(dstDevice);
            gc.setCompositeOpId(COMPOSITE_COPY);
            gc.setSelection(baseSelection);
            gc.fillSelection(effectRect, effectColor);
            gc.end();

        } else if (config->fillType() == psd_fill_gradient) {
            if (!config->gradient(resourcesInterface)) {
                warnKrita << "KisLsUtils::applyFinalSelection: Gradient object is null! Skipping...";
                return;
            }

            QVector<KoColor> table(256);
            KoAbstractGradientSP gradient = gradientWithMethod(config->gradient(resourcesInterface), config->gradientMethod());
            Private::getGradientTable(gradient.data(), &table, dstDevice->colorSpace());

            Private::applyGradient(dstDevice, baseSelection->pixelSelection(),
                                   effectRect, table,
                                   true, config->jitter(), env);
        }

        //dstDevice->convertToQImage(0, QRect(0,0,300,300)).save("6_device_shadow.png");
    }

    bool checkEffectEnabled(const psd_layer_effects_shadow_base *config, KisMultipleProjection *dst)
    {
        bool result = config->effectEnabled();

        if (!result) {
            dst->freeAllProjections();
        }

        return result;
    }
}
