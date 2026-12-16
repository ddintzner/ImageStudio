/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisSelectAndMaskRefiner.h"

#include "KisSmartSelect.h"

#include <QPainter>
#include <QPainterPath>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <vector>

namespace KisSelectAndMaskRefiner {

namespace {

typedef std::vector<float> Buf;

Buf fromMask(const QImage &m)
{
    const int w = m.width(), h = m.height();
    Buf b(size_t(w) * h);
    for (int y = 0; y < h; ++y) {
        const uchar *s = m.constScanLine(y);
        float *d = b.data() + size_t(y) * w;
        for (int x = 0; x < w; ++x) d[x] = s[x] / 255.0f;
    }
    return b;
}

QImage toMask(const Buf &b, int w, int h)
{
    QImage m(w, h, QImage::Format_Grayscale8);
    for (int y = 0; y < h; ++y) {
        uchar *d = m.scanLine(y);
        const float *s = b.data() + size_t(y) * w;
        for (int x = 0; x < w; ++x) d[x] = uchar(qBound(0.0f, s[x], 1.0f) * 255.0f + 0.5f);
    }
    return m;
}

Buf luminance(const QImage &guide)
{
    const QImage g = guide.format() == QImage::Format_RGB32 || guide.format() == QImage::Format_ARGB32
        ? guide : guide.convertToFormat(QImage::Format_ARGB32);
    const int w = g.width(), h = g.height();
    Buf b(size_t(w) * h);
    for (int y = 0; y < h; ++y) {
        const QRgb *s = reinterpret_cast<const QRgb *>(g.constScanLine(y));
        float *d = b.data() + size_t(y) * w;
        for (int x = 0; x < w; ++x) {
            d[x] = (0.299f * qRed(s[x]) + 0.587f * qGreen(s[x]) + 0.114f * qBlue(s[x])) / 255.0f;
        }
    }
    return b;
}

/// mean over a (2r+1)^2 window, clamped at the borders (integral image)
Buf boxMean(const Buf &src, int w, int h, int r)
{
    if (r <= 0) return src;
    std::vector<double> ii(size_t(w + 1) * (h + 1), 0.0);
    for (int y = 0; y < h; ++y) {
        double row = 0;
        for (int x = 0; x < w; ++x) {
            row += src[size_t(y) * w + x];
            ii[size_t(y + 1) * (w + 1) + x + 1] = ii[size_t(y) * (w + 1) + x + 1] + row;
        }
    }
    Buf out(src.size());
    for (int y = 0; y < h; ++y) {
        const int y0 = std::max(0, y - r), y1 = std::min(h - 1, y + r);
        for (int x = 0; x < w; ++x) {
            const int x0 = std::max(0, x - r), x1 = std::min(w - 1, x + r);
            const double sum = ii[size_t(y1 + 1) * (w + 1) + x1 + 1] - ii[size_t(y0) * (w + 1) + x1 + 1]
                             - ii[size_t(y1 + 1) * (w + 1) + x0] + ii[size_t(y0) * (w + 1) + x0];
            out[size_t(y) * w + x] = float(sum / double((x1 - x0 + 1) * (y1 - y0 + 1)));
        }
    }
    return out;
}

/// close to a gaussian of the given sigma: three box passes
Buf blur(const Buf &src, int w, int h, qreal sigma)
{
    if (sigma <= 0.05) return src;
    // box radius giving the same variance over three passes
    const qreal ideal = std::sqrt(4.0 * sigma * sigma + 1.0) / 2.0 - 0.5;
    const int r = std::max(1, int(std::round(ideal)));
    Buf b = boxMean(src, w, h, r);
    b = boxMean(b, w, h, r);
    return boxMean(b, w, h, r);
}

/// distance (chamfer 3-4, in px) from every pixel to the nearest edge of
/// the thresholded mask
Buf edgeDistance(const Buf &m, int w, int h)
{
    const float inf = 1e9f;
    Buf d(m.size(), inf);
    auto in = [&](int x, int y) { return m[size_t(y) * w + x] >= 0.5f; };
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const bool v = in(x, y);
            if ((x > 0 && in(x - 1, y) != v) || (x < w - 1 && in(x + 1, y) != v) ||
                (y > 0 && in(x, y - 1) != v) || (y < h - 1 && in(x, y + 1) != v)) {
                d[size_t(y) * w + x] = 0;
            } else if (m[size_t(y) * w + x] > 0.02f && m[size_t(y) * w + x] < 0.98f) {
                d[size_t(y) * w + x] = 0;      // soft pixels are edge too
            }
        }
    }
    auto at = [&](int x, int y) -> float & { return d[size_t(y) * w + x]; };
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            float v = at(x, y);
            if (x > 0) v = std::min(v, at(x - 1, y) + 3);
            if (y > 0) {
                v = std::min(v, at(x, y - 1) + 3);
                if (x > 0) v = std::min(v, at(x - 1, y - 1) + 4);
                if (x < w - 1) v = std::min(v, at(x + 1, y - 1) + 4);
            }
            at(x, y) = v;
        }
    }
    for (int y = h - 1; y >= 0; --y) {
        for (int x = w - 1; x >= 0; --x) {
            float v = at(x, y);
            if (x < w - 1) v = std::min(v, at(x + 1, y) + 3);
            if (y < h - 1) {
                v = std::min(v, at(x, y + 1) + 3);
                if (x < w - 1) v = std::min(v, at(x + 1, y + 1) + 4);
                if (x > 0) v = std::min(v, at(x - 1, y + 1) + 4);
            }
            at(x, y) = v;
        }
    }
    for (float &v : d) v /= 3.0f;
    return d;
}

/// guided filter (He et al.) of @p p with the grey guide @p I
Buf guidedFilter(const Buf &I, const Buf &p, int w, int h, int r, float eps)
{
    const size_t n = I.size();
    Buf Ip(n), II(n);
    for (size_t i = 0; i < n; ++i) { Ip[i] = I[i] * p[i]; II[i] = I[i] * I[i]; }
    const Buf mI = boxMean(I, w, h, r), mp = boxMean(p, w, h, r);
    const Buf mIp = boxMean(Ip, w, h, r), mII = boxMean(II, w, h, r);
    Buf a(n), b(n);
    for (size_t i = 0; i < n; ++i) {
        const float cov = mIp[i] - mI[i] * mp[i];
        const float var = mII[i] - mI[i] * mI[i];
        a[i] = cov / (var + eps);
        b[i] = mp[i] - a[i] * mI[i];
    }
    const Buf ma = boxMean(a, w, h, r), mb = boxMean(b, w, h, r);
    Buf q(n);
    for (size_t i = 0; i < n; ++i) q[i] = ma[i] * I[i] + mb[i];
    return q;
}

}

Params Params::scaled(qreal s) const
{
    Params p = *this;
    p.radius = radius * s;
    p.feather = feather * s;
    p.smooth = smooth * s;
    return p;
}

namespace {

QImage alphaToMask(const QImage &argb)
{
    QImage out(argb.size(), QImage::Format_Grayscale8);
    for (int y = 0; y < argb.height(); ++y) {
        const QRgb *s = reinterpret_cast<const QRgb *>(argb.constScanLine(y));
        uchar *d = out.scanLine(y);
        for (int x = 0; x < argb.width(); ++x) d[x] = uchar(qAlpha(s[x]));
    }
    return out;
}

void maskToAlpha(const QImage &mask, QImage &argb)
{
    for (int y = 0; y < mask.height(); ++y) {
        const uchar *s = mask.constScanLine(y);
        QRgb *d = reinterpret_cast<QRgb *>(argb.scanLine(y));
        for (int x = 0; x < mask.width(); ++x) d[x] = qRgba(s[x], s[x], s[x], s[x]);
    }
}

/// a Quick or Object Selection edit on @p current (Grayscale8)
QImage smartEdit(const QImage &guide, const QImage &current, const Edit &e, qreal scale)
{
    const KisSmartSelect::ReadPixels pixels = [&guide](const QRect &rect, const QSize &size) {
        const QImage c = guide.copy(rect);
        return size == rect.size() ? c : c.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    };
    QImage out = current.copy();
    QRect rect;
    if (e.kind == Edit::QuickAdd || e.kind == Edit::QuickSubtract) {
        const KisSmartSelect::ReadMask readMask = [&current](const QRect &r) { return current.copy(r); };
        KisSmartSelect::QuickSelectSession session(guide.size(), pixels, readMask, e.kind == Edit::QuickSubtract);
        // dabs a quarter of the brush apart along the stroke
        const qreal r = std::max<qreal>(0.5, e.radius * scale);
        QPointF last = e.points.first() * scale;
        session.addDab(last, r);
        for (int i = 1; i < e.points.size(); ++i) {
            const QPointF p = e.points[i] * scale;
            const qreal len = QLineF(last, p).length();
            const int steps = int(len / std::max<qreal>(1.0, r / 2));
            for (int k = 1; k <= steps; ++k) session.addDab(last + (p - last) * (qreal(k) / steps), r);
            if (steps > 0) last = p;
        }
        const QImage result = session.update(false, &rect);
        if (result.isNull()) return out;
        QPainter p(&out);
        p.setCompositionMode(QPainter::CompositionMode_Source);
        p.drawImage(rect.topLeft(), result);
        return out;
    }

    QPolygonF poly;
    for (const QPointF &pt : e.points) poly << pt * scale;
    const QImage object = KisSmartSelect::objectSelect(guide.size(), pixels, poly, &rect);
    if (object.isNull()) return out;
    const bool subtract = e.kind == Edit::ObjectSubtract;
    for (int y = 0; y < rect.height(); ++y) {
        const uchar *o = object.constScanLine(y);
        uchar *d = out.scanLine(rect.y() + y) + rect.x();
        for (int x = 0; x < rect.width(); ++x) {
            d[x] = subtract ? uchar(std::min<int>(d[x], 255 - o[x])) : std::max(d[x], o[x]);
        }
    }
    return out;
}

}

void applyEdits(QImage &mask, QImage &area, const QVector<Edit> &edits, qreal scale, const QImage &guide)
{
    if (edits.isEmpty()) return;
    // paint on ARGB copies (alpha carries the value), then write back
    QImage m(mask.size(), QImage::Format_ARGB32_Premultiplied);
    QImage a(mask.size(), QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < mask.height(); ++y) {
        const uchar *ms = mask.constScanLine(y);
        const uchar *as = area.isNull() ? nullptr : area.constScanLine(y);
        QRgb *md = reinterpret_cast<QRgb *>(m.scanLine(y));
        QRgb *ad = reinterpret_cast<QRgb *>(a.scanLine(y));
        for (int x = 0; x < mask.width(); ++x) {
            md[x] = qRgba(ms[x], ms[x], ms[x], ms[x]);
            const int av = as ? as[x] : 0;
            ad[x] = qRgba(av, av, av, av);
        }
    }
    for (const Edit &e : edits) {
        if (e.isSmart()) {
            if (guide.isNull() || guide.size() != mask.size() || e.points.isEmpty()) continue;
            const QImage current = alphaToMask(m);
            const uint key = qHashBits(current.constBits(), size_t(current.sizeInBytes()));
            Edit::Cache &cache = *e.cache;
            if (cache.size != current.size() || cache.inputKey != key || cache.result.isNull()) {
                cache.result = smartEdit(guide.format() == QImage::Format_ARGB32 ? guide
                                         : guide.convertToFormat(QImage::Format_ARGB32), current, e, scale);
                cache.size = current.size();
                cache.inputKey = key;
            }
            maskToAlpha(cache.result, m);
            continue;
        }
        if (e.kind == Edit::Clear) {
            m.fill(Qt::transparent);
            continue;
        }
        if (e.kind == Edit::Invert) {
            for (int y = 0; y < m.height(); ++y) {
                QRgb *d = reinterpret_cast<QRgb *>(m.scanLine(y));
                for (int x = 0; x < m.width(); ++x) {
                    const int v = 255 - qAlpha(d[x]);
                    d[x] = qRgba(v, v, v, v);
                }
            }
            continue;
        }
        if (e.points.isEmpty()) continue;
        QVector<QPointF> pts;
        for (const QPointF &pt : e.points) pts << pt * scale;
        const bool erase = e.kind == Edit::RefineErase || e.kind == Edit::PaintSubtract || e.kind == Edit::LassoSubtract;
        QPainter p((e.kind == Edit::RefineAdd || e.kind == Edit::RefineErase) ? &a : &m);
        p.setRenderHint(QPainter::Antialiasing);
        p.setCompositionMode(erase ? QPainter::CompositionMode_DestinationOut : QPainter::CompositionMode_SourceOver);
        if (e.kind == Edit::LassoAdd || e.kind == Edit::LassoSubtract) {
            p.setPen(Qt::NoPen);
            p.setBrush(Qt::white);
            p.drawPolygon(QPolygonF(pts));
        } else {
            const qreal r = std::max<qreal>(0.5, e.radius * scale);
            if (pts.size() == 1) {
                p.setPen(Qt::NoPen);
                p.setBrush(Qt::white);
                p.drawEllipse(pts.first(), r, r);
            } else {
                p.setPen(QPen(Qt::white, 2 * r, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                p.setBrush(Qt::NoBrush);
                p.drawPolyline(QPolygonF(pts));
            }
        }
    }
    if (area.isNull() || area.size() != mask.size()) {
        area = QImage(mask.size(), QImage::Format_Grayscale8);
    }
    for (int y = 0; y < mask.height(); ++y) {
        uchar *md = mask.scanLine(y);
        uchar *ad = area.scanLine(y);
        const QRgb *ms = reinterpret_cast<const QRgb *>(m.constScanLine(y));
        const QRgb *as = reinterpret_cast<const QRgb *>(a.constScanLine(y));
        for (int x = 0; x < mask.width(); ++x) {
            md[x] = uchar(qAlpha(ms[x]));
            ad[x] = uchar(qAlpha(as[x]));
        }
    }
}

QImage refine(const QImage &guide, const QImage &mask, const QImage &area,
              const Params &params, QImage *bandOut)
{
    const int w = mask.width(), h = mask.height();
    if (w == 0 || h == 0) return mask;
    Buf m = fromMask(mask);
    const size_t n = m.size();

    // 1. Edge Detection: re-estimate the matte inside the band around the
    //    edge (and wherever the Refine Edge Brush painted), guided by the
    //    image, so soft detail such as hair is found
    Buf band(n, 0.0f);
    const bool haveArea = !area.isNull() && area.size() == mask.size();
    if (params.radius >= 0.5 || haveArea) {
        const Buf I = luminance(guide.size() == mask.size() ? guide : guide.scaled(mask.size()));
        const Buf dist = edgeDistance(m, w, h);
        Buf soft(n, 1.0f);
        if (params.smartRadius && params.radius >= 0.5) {
            // Smart Radius: hard, high-contrast edges keep a narrow band,
            // soft or busy ones get the full radius
            Buf grad(n, 0.0f);
            for (int y = 1; y < h - 1; ++y) {
                for (int x = 1; x < w - 1; ++x) {
                    const size_t i = size_t(y) * w + x;
                    const float gx = I[i + 1] - I[i - 1], gy = I[i + w] - I[i - w];
                    grad[i] = std::sqrt(gx * gx + gy * gy);
                }
            }
            const Buf mean = boxMean(grad, w, h, std::max(1, int(params.radius / 3)));
            const Buf peak = boxMean(grad, w, h, 1);
            for (size_t i = 0; i < n; ++i) {
                // a single strong step reads as sharp; texture as soft
                const float ratio = peak[i] > 1e-4f ? mean[i] / peak[i] : 1.0f;
                soft[i] = 0.25f + 0.75f * std::min(1.0f, ratio * 2.0f);
            }
        }
        const Buf areaBuf = haveArea ? fromMask(area) : Buf();
        bool any = false;
        for (size_t i = 0; i < n; ++i) {
            float v = 0;
            if (params.radius >= 0.5) {
                const float r = float(params.radius) * soft[i];
                // full weight inside the radius, a 1.5px fade at its border
                v = std::clamp((r + 0.75f - dist[i]) / 1.5f, 0.0f, 1.0f);
            }
            if (haveArea) v = std::max(v, areaBuf[i]);
            band[i] = v;
            any = any || v > 0;
        }
        if (any) {
            const int r = std::max(2, int(std::round(std::max<qreal>(params.radius, 4.0) / 2.0)));
            const Buf q = guidedFilter(I, m, w, h, r, 0.0008f);
            for (size_t i = 0; i < n; ++i) {
                if (band[i] > 0) m[i] = std::clamp(m[i] + (q[i] - m[i]) * band[i], 0.0f, 1.0f);
            }
        }
    }
    if (bandOut) *bandOut = toMask(band, w, h);

    // 2. Smooth: round off hills and valleys in the outline
    if (params.smooth >= 0.5) {
        const Buf b = blur(m, w, h, params.smooth * 0.5);
        const float k = 1.0f + float(params.smooth) * 0.25f;
        for (size_t i = 0; i < n; ++i) {
            // keep the edge as soft as it was, only move it
            const float hard = std::clamp((b[i] - 0.5f) * k * 2.0f + 0.5f, 0.0f, 1.0f);
            const float orig = m[i];
            const float softness = 1.0f - std::abs(orig - 0.5f) * 2.0f;   // 1 at mid grey
            m[i] = hard * (1.0f - softness) + b[i] * softness;
        }
    }

    // 3. Feather
    if (params.feather > 0.05) m = blur(m, w, h, params.feather);

    // 4. Contrast: harden soft transitions
    if (params.contrast > 0.5) {
        const float k = 1.0f / std::max(0.01f, 1.0f - float(params.contrast) / 100.0f);
        for (float &v : m) v = std::clamp((v - 0.5f) * k + 0.5f, 0.0f, 1.0f);
    }

    // 5. Shift Edge: move soft borders out (+) or in (-)
    if (std::abs(params.shiftEdge) > 0.5) {
        const float gamma = std::pow(2.0f, -float(params.shiftEdge) / 40.0f);
        for (float &v : m) {
            if (v > 0 && v < 1) v = std::pow(v, gamma);
        }
    }

    return toMask(m, w, h);
}

QImage decontaminate(const QImage &pixels, const QImage &mask, qreal radius, qreal amount)
{
    QImage src = pixels.convertToFormat(QImage::Format_ARGB32);
    const int w = src.width(), h = src.height();
    if (mask.size() != src.size() || amount <= 0) return src;
    const size_t n = size_t(w) * h;
    Buf wt(n), r(n), g(n), b(n);
    const Buf m = fromMask(mask);
    for (int y = 0; y < h; ++y) {
        const QRgb *s = reinterpret_cast<const QRgb *>(src.constScanLine(y));
        for (int x = 0; x < w; ++x) {
            const size_t i = size_t(y) * w + x;
            const float k = m[i] >= 0.97f ? 1.0f : 0.0f;
            wt[i] = k; r[i] = k * qRed(s[x]); g[i] = k * qGreen(s[x]); b[i] = k * qBlue(s[x]);
        }
    }
    // spread the solid colours outward until every soft pixel has one
    int rad = std::max(2, int(radius) + 2);
    Buf mw, mr, mg, mb;
    for (int pass = 0; pass < 4; ++pass, rad *= 2) {
        mw = boxMean(wt, w, h, rad); mr = boxMean(r, w, h, rad);
        mg = boxMean(g, w, h, rad); mb = boxMean(b, w, h, rad);
        bool missing = false;
        for (size_t i = 0; i < n; ++i) {
            if (m[i] > 0.0f && m[i] < 0.97f && mw[i] <= 1e-4f) { missing = true; break; }
        }
        if (!missing) break;
    }
    const float strength = float(amount) / 100.0f;
    for (int y = 0; y < h; ++y) {
        QRgb *s = reinterpret_cast<QRgb *>(src.scanLine(y));
        for (int x = 0; x < w; ++x) {
            const size_t i = size_t(y) * w + x;
            if (m[i] <= 0.0f || m[i] >= 0.97f || mw[i] <= 1e-4f) continue;
            const float t = strength * (1.0f - m[i]);   // softer edge, stronger replacement
            const float cr = mr[i] / mw[i], cg = mg[i] / mw[i], cb = mb[i] / mw[i];
            s[x] = qRgba(int(qRed(s[x]) + (cr - qRed(s[x])) * t + 0.5f),
                         int(qGreen(s[x]) + (cg - qGreen(s[x])) * t + 0.5f),
                         int(qBlue(s[x]) + (cb - qBlue(s[x])) * t + 0.5f),
                         qAlpha(s[x]));
        }
    }
    return src;
}

QImage invert(const QImage &mask)
{
    QImage out = mask;
    out.invertPixels();
    return out;
}

}
