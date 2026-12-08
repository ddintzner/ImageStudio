/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "IsMediumFilters.h"
#include "IsBlurKernels.h"
#include "IsFieldsWidget.h"

#include <QImage>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QtMath>

#include <cmath>

#include <filter/kis_filter_category_ids.h>
#include <kis_default_bounds_base.h>
#include <kis_lod_transform.h>
#include <kis_paint_device.h>

using namespace IsFields;
using Planes = IsPlaneFilter::Planes;
using IsBlurKernels::clamp16;

namespace {

inline quint32 hash3(int x, int y, quint32 seed)
{
    quint32 h = seed * 0x9E3779B9u ^ quint32(x) * 0x85EBCA6Bu ^ quint32(y) * 0xC2B2AE35u;
    h ^= h >> 16; h *= 0x7FEB352Du; h ^= h >> 15; h *= 0x846CA68Bu; h ^= h >> 16;
    return h;
}
inline double unit(quint32 h) { return (h & 0xFFFFFFu) / double(0x1000000); }
inline int floorDiv(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }

struct Rgbf { double b, g, r; };
inline Rgbf colorOf(const KisFilterConfigurationSP config, const char *key, const QColor &def)
{
    QColor c(config ? config->getString(key, def.name()) : def.name());
    if (!c.isValid()) c = def;
    return {c.blueF(), c.greenF(), c.redF()};
}

inline double lumAt(const Planes &p, size_t i)
{
    return (0.299 * p.c[2][i] + 0.587 * p.c[1][i] + 0.114 * p.c[0][i]) / 65535.0;
}

inline double lodPx(double v)
{
    KisLodTransformScalar t(IsPlaneFilter::context().lod);
    return t.scale(v);
}

// ------------------------------------------------------------------ light / flare position picker

/// A thumbnail of the layer with a crosshair to drag (Lens Flare centre, light position).
class IsPointPicker : public QWidget
{
public:
    IsPointPicker(QWidget *parent, const QImage &thumb)
        : QWidget(parent), m_thumb(thumb)
    {
        const QSize s = thumb.isNull() ? QSize(300, 180) : thumb.size().scaled(300, 180, Qt::KeepAspectRatio);
        setFixedSize(s);
        setCursor(Qt::CrossCursor);
        setToolTip(i18n("Drag to place it"));
    }
    std::function<void()> changed;
    QPointF point() const { return m_p; }
    void setPoint(const QPointF &p) { m_p = QPointF(qBound(0.0, p.x(), 1.0), qBound(0.0, p.y(), 1.0)); update(); }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(rect(), QColor(58, 58, 58));
        if (!m_thumb.isNull()) p.drawImage(rect(), m_thumb);
        const QPointF c(m_p.x() * width(), m_p.y() * height());
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(Qt::black, 3));
        p.drawLine(c - QPointF(8, 0), c + QPointF(8, 0));
        p.drawLine(c - QPointF(0, 8), c + QPointF(0, 8));
        p.setPen(QPen(Qt::white, 1));
        p.drawLine(c - QPointF(8, 0), c + QPointF(8, 0));
        p.drawLine(c - QPointF(0, 8), c + QPointF(0, 8));
        p.setPen(QPen(QColor(40, 40, 40), 1));
        p.drawRect(rect().adjusted(0, 0, -1, -1));
    }
    void mousePressEvent(QMouseEvent *e) override { move(e->position()); }
    void mouseMoveEvent(QMouseEvent *e) override { if (e->buttons() & Qt::LeftButton) move(e->position()); }

private:
    void move(const QPointF &pos)
    {
        setPoint(QPointF(pos.x() / width(), pos.y() / height()));
        if (changed) changed();
    }
    QImage m_thumb;
    QPointF m_p {0.5, 0.5};
};

class IsPickerFieldsWidget : public IsFieldsWidget
{
public:
    IsPickerFieldsWidget(QWidget *parent, const QString &id, const KisPaintDeviceSP dev, QPointF def,
                         const QList<FieldSpec> &f, const QList<ChoiceSpec> &c)
        : IsFieldsWidget(parent, id, f, c)
        , m_def(def)
    {
        QImage thumb;
        if (dev && dev->defaultBounds()) {
            const QRect canvas = dev->defaultBounds()->bounds();
            if (!canvas.isEmpty() && canvas.width() < (1 << 20)) thumb = const_cast<KisPaintDevice *>(dev.data())->createThumbnailUncached(300, 180, canvas);
        }
        m_picker = new IsPointPicker(this, thumb);
        m_picker->setPoint(def);
        m_picker->changed = [this]() { Q_EMIT sigConfigurationItemChanged(); };
        mainLayout()->insertWidget(0, m_picker, 0, Qt::AlignHCenter);
    }
    void setConfiguration(const KisPropertiesConfigurationSP config) override
    {
        IsFieldsWidget::setConfiguration(config);
        m_picker->setPoint(QPointF(config->getDouble("cx", m_def.x()), config->getDouble("cy", m_def.y())));
    }
    KisPropertiesConfigurationSP configuration() const override
    {
        KisPropertiesConfigurationSP config = IsFieldsWidget::configuration();
        config->setProperty("cx", m_picker->point().x());
        config->setProperty("cy", m_picker->point().y());
        return config;
    }
private:
    IsPointPicker *m_picker;
    QPointF m_def;
};

// ------------------------------------------------------------------ float plane helpers

/// separable Gaussian of a float plane (w x h); result only needs rows [r0, r1)
void gaussian(const std::vector<float> &src, std::vector<float> &dst, int w, int h, double sigma)
{
    const int r = std::max(1, int(std::ceil(sigma * 3)));
    std::vector<float> k(size_t(2 * r + 1));
    double sum = 0;
    for (int i = -r; i <= r; ++i) { k[i + r] = float(std::exp(-i * i / (2 * sigma * sigma))); sum += k[i + r]; }
    for (auto &v : k) v = float(v / sum);
    std::vector<float> tmp(src.size());
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            float s = 0;
            for (int i = -r; i <= r; ++i) s += k[i + r] * src[size_t(y) * w + qBound(0, x + i, w - 1)];
            tmp[size_t(y) * w + x] = s;
        }
    }
    dst.assign(src.size(), 0.f);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            float s = 0;
            for (int i = -r; i <= r; ++i) s += k[i + r] * tmp[size_t(qBound(0, y + i, h - 1)) * w + x];
            dst[size_t(y) * w + x] = s;
        }
    }
}

/// disc average of radius r (row runs over prefix sums)
void discBlur(const std::vector<float> &src, std::vector<float> &dst, int w, int h, int r)
{
    std::vector<double> pre(size_t(w + 1) * h);
    for (int y = 0; y < h; ++y) {
        double *p = &pre[size_t(y) * (w + 1)];
        p[0] = 0;
        for (int x = 0; x < w; ++x) p[x + 1] = p[x] + src[size_t(y) * w + x];
    }
    std::vector<int> half(size_t(2 * r + 1));
    int area = 0;
    for (int dy = -r; dy <= r; ++dy) { half[dy + r] = int(std::sqrt(double(r * r - dy * dy))); area += 2 * half[dy + r] + 1; }
    dst.assign(src.size(), 0.f);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            double s = 0;
            int n = 0;
            for (int dy = -r; dy <= r; ++dy) {
                const int yy = qBound(0, y + dy, h - 1);
                const int a = std::max(0, x - half[dy + r]), b = std::min(w - 1, x + half[dy + r]);
                s += pre[size_t(yy) * (w + 1) + b + 1] - pre[size_t(yy) * (w + 1) + a];
                n += b - a + 1;
            }
            dst[size_t(y) * w + x] = float(s / std::max(1, n));
        }
    }
    Q_UNUSED(area);
}

/// straight-line average of length 2r + 1 at \p angle (degrees)
void motionBlur(const std::vector<float> &src, std::vector<float> &dst, int w, int h, int r, double angle)
{
    const double dx = std::cos(qDegreesToRadians(angle)), dy = -std::sin(qDegreesToRadians(angle));
    dst.assign(src.size(), 0.f);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            double s = 0;
            for (int i = -r; i <= r; ++i) {
                const double fx = qBound(0.0, x + i * dx, w - 1.001), fy = qBound(0.0, y + i * dy, h - 1.001);
                const int ix = int(fx), iy = int(fy);
                const double tx = fx - ix, ty = fy - iy;
                const size_t o = size_t(iy) * w + ix;
                const size_t o2 = iy + 1 < h ? o + w : o;
                const float *p = src.data();
                s += (1 - ty) * ((1 - tx) * p[o] + tx * p[ix + 1 < w ? o + 1 : o])
                   + ty * ((1 - tx) * p[o2] + tx * p[ix + 1 < w ? o2 + 1 : o2]);
            }
            dst[size_t(y) * w + x] = float(s / (2 * r + 1));
        }
    }
}

} // namespace

// ================================================================== registration

KoID IsMediumFilter::idFor(Kind kind)
{
    switch (kind) {
    case Crystallize: return KoID("is_crystallize", i18n("Crystallize"));
    case Pointillize: return KoID("is_pointillize", i18n("Pointillize"));
    case LensFlare: return KoID("is_lens_flare", i18n("Lens Flare"));
    case LightingEffects: return KoID("is_lighting_effects", i18n("Lighting Effects"));
    case Extrude: return KoID("is_extrude", i18n("Extrude"));
    case SmartSharpen: return KoID("is_smart_sharpen", i18n("Smart Sharpen"));
    case ReduceNoise: return KoID("is_reduce_noise", i18n("Reduce Noise"));
    case BumpMap: return KoID("is_bump_map", i18n("Generate Bump Map"));
    }
    return KoID();
}

QList<IsMediumFilter::Kind> IsMediumFilter::all()
{
    return {Crystallize, Pointillize, LensFlare, LightingEffects, Extrude, SmartSharpen, ReduceNoise, BumpMap};
}

namespace {
QString mediumEntry(IsMediumFilter::Kind k)
{
    switch (k) {
    case IsMediumFilter::Crystallize: return i18n("C&rystallize...");
    case IsMediumFilter::Pointillize: return i18n("&Pointillize...");
    case IsMediumFilter::LensFlare: return i18n("&Lens Flare...");
    case IsMediumFilter::LightingEffects: return i18n("Lighting &Effects...");
    case IsMediumFilter::Extrude: return i18n("E&xtrude...");
    case IsMediumFilter::SmartSharpen: return i18n("S&mart Sharpen...");
    case IsMediumFilter::ReduceNoise: return i18n("&Reduce Noise...");
    case IsMediumFilter::BumpMap: return i18n("Generate &Bump Map...");
    }
    return QString();
}
KoID mediumCategory(IsMediumFilter::Kind k)
{
    switch (k) {
    case IsMediumFilter::SmartSharpen: case IsMediumFilter::ReduceNoise: return FiltersCategoryEnhanceId;
    case IsMediumFilter::LensFlare: case IsMediumFilter::LightingEffects: case IsMediumFilter::BumpMap: return FiltersCategoryMapId;
    default: return FiltersCategoryArtisticId;
    }
}
} // namespace

IsMediumFilter::IsMediumFilter(Kind kind)
    : IsPlaneFilter(idFor(kind), mediumCategory(kind), mediumEntry(kind))
    , m_kind(kind)
{
    if (kind == Extrude) {
        // blocks overlap across the whole image
        setSupportsThreading(false);
    }
}

KisFilterConfigurationSP IsMediumFilter::defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const
{
    KisFilterConfigurationSP c = factoryConfiguration(resourcesInterface);
    switch (m_kind) {
    case Crystallize: c->setProperty("cell", 10); break;
    case Pointillize: c->setProperty("cell", 5); break;
    case LensFlare: c->setProperty("brightness", 100); c->setProperty("lens", 0); c->setProperty("cx", 0.3); c->setProperty("cy", 0.3); break;
    case LightingEffects:
        c->setProperty("type", 0); c->setProperty("intensity", 35); c->setProperty("hotspot", 50);
        c->setProperty("exposure", 0); c->setProperty("gloss", 0); c->setProperty("metallic", 0); c->setProperty("ambience", 8);
        c->setProperty("texture", 0); c->setProperty("height", 50); c->setProperty("cx", 0.5); c->setProperty("cy", 0.4);
        break;
    case Extrude:
        c->setProperty("type", 0); c->setProperty("size", 30); c->setProperty("depth", 30); c->setProperty("depth_mode", 0);
        c->setProperty("solid", 0); c->setProperty("mask_incomplete", 0);
        break;
    case SmartSharpen:
        c->setProperty("amount", 200); c->setProperty("radius", 1.0); c->setProperty("noise", 10); c->setProperty("remove", 1);
        c->setProperty("angle", 0); c->setProperty("sh_fade", 0); c->setProperty("sh_tonal", 50); c->setProperty("hl_fade", 0); c->setProperty("hl_tonal", 50);
        break;
    case ReduceNoise:
        c->setProperty("strength", 6); c->setProperty("preserve", 60); c->setProperty("color", 45); c->setProperty("sharpen", 25); c->setProperty("jpeg", 0);
        break;
    case BumpMap:
        c->setProperty("invert", 0); c->setProperty("blur", 2); c->setProperty("detail", 50); c->setProperty("contrast", 50);
        break;
    }
    return c;
}

KisConfigWidget *IsMediumFilter::createConfigurationWidget(QWidget *parent, const KisPaintDeviceSP dev, bool) const
{
    const QString id = this->id();
    switch (m_kind) {
    case Crystallize:
        return new IsFieldsWidget(parent, id, {{"cell", i18n("Cell Size"), QString(), 3, 300, 0, 2.0, 10, true}});
    case Pointillize:
        return new IsFieldsWidget(parent, id, {{"cell", i18n("Cell Size"), QString(), 3, 300, 0, 2.0, 5, true}});
    case LensFlare:
        return new IsPickerFieldsWidget(parent, id, dev, QPointF(0.3, 0.3),
            {{"brightness", i18n("Brightness:"), i18n("%"), 10, 300, 0, 1.0, 100, true}},
            {{"lens", i18n("Lens Type:"), {i18n("50-300mm Zoom"), i18n("35mm Prime"), i18n("105mm Prime"), i18n("Movie Prime")}, 0, true}});
    case LightingEffects:
        return new IsPickerFieldsWidget(parent, id, dev, QPointF(0.5, 0.4),
            {{"intensity", i18n("Intensity:"), QString(), -100, 100, 0, 1.0, 35, true},
             {"hotspot", i18n("Hotspot:"), QString(), 0, 100, 0, 1.0, 50, true},
             {"exposure", i18n("Exposure:"), QString(), -100, 100, 0, 1.0, 0, true},
             {"gloss", i18n("Gloss:"), QString(), -100, 100, 0, 1.0, 0, true},
             {"metallic", i18n("Metallic:"), QString(), -100, 100, 0, 1.0, 0, true},
             {"ambience", i18n("Ambience:"), QString(), -100, 100, 0, 1.0, 8, true},
             {"height", i18n("Height:"), QString(), 0, 100, 0, 1.0, 50, true}},
            {{"type", i18n("Light:"), {i18n("Spot"), i18n("Point"), i18n("Infinite")}, 0},
             {"texture", i18n("Texture:"), {i18n("None"), i18n("Red"), i18n("Green"), i18n("Blue"), i18n("Transparency"), i18n("Luminance")}, 0}});
    case Extrude:
        return new IsFieldsWidget(parent, id,
            {{"size", i18n("Size:"), i18n("pixels"), 2, 255, 0, 1.0, 30, false},
             {"depth", i18n("Depth:"), QString(), 1, 255, 0, 1.0, 30, false}},
            {{"type", i18n("Type:"), {i18n("Blocks"), i18n("Pyramids")}, 0, true},
             {"depth_mode", QString(), {i18n("Random"), i18n("Level-based")}, 0, true},
             {"solid", i18n("Solid Front Faces"), {i18n("Off"), i18n("On")}, 0},
             {"mask_incomplete", i18n("Mask Incomplete Blocks"), {i18n("Off"), i18n("On")}, 0}});
    case SmartSharpen:
        return new IsFieldsWidget(parent, id,
            {{"amount", i18n("Amount:"), i18n("%"), 1, 500, 0, 1.0, 200, true},
             {"radius", i18n("Radius:"), i18n("px"), 0.1, 64, 1, 2.0, 1.0, true},
             {"noise", i18n("Reduce Noise:"), i18n("%"), 0, 100, 0, 1.0, 10, true},
             {"angle", i18n("Angle:"), QStringLiteral("°"), -180, 180, 0, 1.0, 0, false},
             {"sh_fade", i18n("Shadows Fade Amount:"), i18n("%"), 0, 100, 0, 1.0, 0, true},
             {"sh_tonal", i18n("Shadows Tonal Width:"), i18n("%"), 0, 100, 0, 1.0, 50, true},
             {"hl_fade", i18n("Highlights Fade Amount:"), i18n("%"), 0, 100, 0, 1.0, 0, true},
             {"hl_tonal", i18n("Highlights Tonal Width:"), i18n("%"), 0, 100, 0, 1.0, 50, true}},
            {{"remove", i18n("Remove:"), {i18n("Gaussian Blur"), i18n("Lens Blur"), i18n("Motion Blur")}, 1}});
    case ReduceNoise:
        return new IsFieldsWidget(parent, id,
            {{"strength", i18n("Strength:"), QString(), 0, 10, 0, 1.0, 6, true},
             {"preserve", i18n("Preserve Details:"), i18n("%"), 0, 100, 0, 1.0, 60, true},
             {"color", i18n("Reduce Color Noise:"), i18n("%"), 0, 100, 0, 1.0, 45, true},
             {"sharpen", i18n("Sharpen Details:"), i18n("%"), 0, 100, 0, 1.0, 25, true}},
            {{"jpeg", i18n("Remove JPEG Artifact"), {i18n("Off"), i18n("On")}, 0}});
    case BumpMap:
        return new IsFieldsWidget(parent, id,
            {{"blur", i18n("Blur:"), i18n("px"), 0, 20, 0, 1.0, 2, true},
             {"detail", i18n("Detail Scale:"), i18n("%"), 0, 100, 0, 1.0, 50, true},
             {"contrast", i18n("Contrast:"), i18n("%"), 0, 100, 0, 1.0, 50, true}},
            {{"invert", i18n("Invert Height"), {i18n("Off"), i18n("On")}, 0}});
    }
    return nullptr;
}

bool IsMediumFilter::supportsLevelOfDetail(const KisFilterConfigurationSP, int) const
{
    return m_kind != Extrude;
}

int IsMediumFilter::border(const KisFilterConfigurationSP config) const
{
    return borderAt(config, 0);
}

int IsMediumFilter::borderAt(const KisFilterConfigurationSP config, int lod) const
{
    KisLodTransformScalar t(lod);
    auto geti = [&](const char *k, int d) { return config ? config->getInt(k, d) : d; };
    switch (m_kind) {
    case Crystallize: case Pointillize: return int(std::ceil(t.scale(double(geti("cell", 10))))) * 2 + 3;
    case LightingEffects: return 2;
    case SmartSharpen: return int(std::ceil(t.scale(config ? config->getDouble("radius", 1.0) : 1.0) * 3)) + 3;
    case ReduceNoise: return 12;
    case BumpMap: return int(std::ceil(t.scale(double(geti("blur", 2))) * 3)) + 12;
    case Extrude: return 1024;
    default: return 0;
    }
}

QRect IsMediumFilter::inputRect(const QRect &applyRect, const QRect &canvas, const KisFilterConfigurationSP config, int lod) const
{
    if (m_kind == Extrude) return canvas.isEmpty() ? applyRect.adjusted(-256, -256, 256, 256) : (canvas | applyRect);
    return IsPlaneFilter::inputRect(applyRect, canvas, config, lod);
}

void IsMediumFilter::run(const Planes &in, Planes &out, int b, const KisFilterConfigurationSP config) const
{
    switch (m_kind) {
    case Crystallize: case Pointillize: runCells(in, out, config); break;
    case LensFlare: runFlare(in, out, config); break;
    case LightingEffects: runLighting(in, out, b, config); break;
    case Extrude: runExtrude(in, out, config); break;
    case SmartSharpen: runSmartSharpen(in, out, b, config); break;
    case ReduceNoise: runReduceNoise(in, out, b, config); break;
    case BumpMap: runBumpMap(in, out, b, config); break;
    }
}

// ================================================================== Crystallize / Pointillize

void IsMediumFilter::runCells(const Planes &in, Planes &out, const KisFilterConfigurationSP config) const
{
    const int cell = std::max(2, int(std::lround(lodPx(config ? config->getInt("cell", 10) : 10))));
    const bool dots = m_kind == Pointillize;
    const Rgbf bg = colorOf(config, "is_bg", Qt::white);
    // a seed point in each grid cell, jittered by the absolute cell index
    auto seed = [&](int i, int j, double &sx, double &sy) {
        sx = (i + 0.15 + 0.7 * unit(hash3(i, j, 51))) * cell;
        sy = (j + 0.15 + 0.7 * unit(hash3(i, j, 52))) * cell;
    };
    auto colorAt = [&](double sx, double sy, double c[4]) {
        // 3 x 3 average round the seed (alpha weighted)
        const int ix = int(std::floor(sx)) - in.ox, iy = int(std::floor(sy)) - in.oy;
        double s[4] = {0, 0, 0, 0};
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                const size_t i = size_t(qBound(0, iy + dy, in.h - 1)) * in.w + qBound(0, ix + dx, in.w - 1);
                const double a = in.c[3][i];
                for (int k = 0; k < 3; ++k) s[k] += in.c[k][i] * a;
                s[3] += a;
            }
        }
        for (int k = 0; k < 3; ++k) c[k] = s[3] > 0 ? s[k] / s[3] : 0;
        c[3] = s[3] / 9.0;
    };
    for (int y = 0; y < out.h; ++y) {
        const double Y = out.oy + y + 0.5;
        for (int x = 0; x < out.w; ++x) {
            const double X = out.ox + x + 0.5;
            const int ci = floorDiv(int(std::floor(X)), cell), cj = floorDiv(int(std::floor(Y)), cell);
            double best = 1e300, bx = 0, by = 0;
            for (int j = cj - 1; j <= cj + 1; ++j) {
                for (int i = ci - 1; i <= ci + 1; ++i) {
                    double sx, sy;
                    seed(i, j, sx, sy);
                    const double d = (sx - X) * (sx - X) + (sy - Y) * (sy - Y);
                    if (d < best) { best = d; bx = sx; by = sy; }
                }
            }
            const size_t o = size_t(y) * out.w + x;
            double c[4];
            if (dots && std::sqrt(best) > cell * 0.58) {
                // canvas between the dots: the background colour
                out.c[0][o] = clamp16(bg.b * 65535); out.c[1][o] = clamp16(bg.g * 65535); out.c[2][o] = clamp16(bg.r * 65535);
                out.c[3][o] = 65535;
                continue;
            }
            colorAt(bx, by, c);
            for (int k = 0; k < 4; ++k) out.c[k][o] = clamp16(c[k]);
        }
    }
}

// ================================================================== Lens Flare

void IsMediumFilter::runFlare(const Planes &in, Planes &out, const KisFilterConfigurationSP config) const
{
    const RunContext &ctx = context();
    const QRect canvas = !ctx.canvas.isEmpty() ? ctx.canvas : QRect(out.ox, out.oy, out.w, out.h);
    const double bright = (config ? config->getInt("brightness", 100) : 100) / 100.0;
    const int lens = config ? config->getInt("lens", 0) : 0;
    const double fx = canvas.x() + (config ? config->getDouble("cx", 0.3) : 0.3) * canvas.width();
    const double fy = canvas.y() + (config ? config->getDouble("cy", 0.3) : 0.3) * canvas.height();
    const double cx = canvas.center().x(), cy = canvas.center().y();
    const double diag = std::hypot(canvas.width(), canvas.height());
    const double glowR = diag * (lens == 1 ? 0.035 : lens == 2 ? 0.025 : lens == 3 ? 0.02 : 0.03);

    struct Ghost { double t, r, cr, cg, cb; };
    std::vector<Ghost> ghosts;
    if (lens != 3) {
        const double base[][5] = {{0.45, 0.020, 0.6, 0.9, 1.0}, {0.75, 0.035, 1.0, 0.7, 0.4}, {1.1, 0.012, 0.5, 1.0, 0.6},
                                  {1.35, 0.06, 0.4, 0.6, 1.0}, {1.6, 0.025, 1.0, 0.5, 0.8}, {-0.3, 0.015, 0.8, 0.8, 1.0}};
        const int n = lens == 0 ? 6 : lens == 1 ? 4 : 3;
        for (int i = 0; i < n; ++i) ghosts.push_back({base[i][0], base[i][1] * diag, base[i][2], base[i][3], base[i][4]});
    }
    for (int y = 0; y < out.h; ++y) {
        const double Y = out.oy + y + 0.5;
        for (int x = 0; x < out.w; ++x) {
            const double X = out.ox + x + 0.5;
            const double dx = X - fx, dy = Y - fy, d = std::hypot(dx, dy);
            double add[3] = {0, 0, 0};
            // hot core + soft glow
            const double core = std::exp(-d * d / (2 * glowR * glowR * 0.08)) + 0.35 * std::exp(-d / (glowR * 2.5));
            add[0] += core; add[1] += core * 0.95; add[2] += core * 0.85;
            // rays
            const double ang = std::atan2(dy, dx);
            const double rays = std::pow(std::abs(std::cos(ang * (lens == 2 ? 6 : 8))), 60) * std::exp(-d / (glowR * 4)) * 0.5;
            add[0] += rays; add[1] += rays; add[2] += rays;
            // halo ring
            const double ringR = glowR * 3.2;
            const double ring = std::exp(-std::pow((d - ringR) / (glowR * 0.25), 2)) * 0.12;
            add[0] += ring * 0.6; add[1] += ring * 0.8; add[2] += ring;
            if (lens == 3) {
                // Movie Prime: a long horizontal streak
                const double streak = std::exp(-std::abs(dy) / (glowR * 0.08)) * std::exp(-std::abs(dx) / (diag * 0.3)) * 0.6;
                add[0] += streak * 0.6; add[1] += streak * 0.8; add[2] += streak;
            }
            // ghosts along the line through the image centre
            for (const Ghost &g : ghosts) {
                const double gx = fx + (cx - fx) * g.t * 2, gy = fy + (cy - fy) * g.t * 2;
                const double gd = std::hypot(X - gx, Y - gy);
                if (gd > g.r * 1.3) continue;
                const double e = qBound(0.0, (g.r - gd) / (g.r * 0.3), 1.0) * 0.18;
                add[0] += e * g.cr; add[1] += e * g.cg; add[2] += e * g.cb;
            }
            const size_t i = size_t(Y - 0.5 - in.oy) * in.w + size_t(X - 0.5 - in.ox);
            const size_t o = size_t(y) * out.w + x;
            const double a = in.c[3][i] / 65535.0;
            const double lumAdd = std::min(1.0, (add[0] + add[1] + add[2]) / 3 * bright);
            const double na = a + lumAdd * (1 - a);
            // screen the light over the pixels (premultiplied)
            const double rgb[3] = {in.c[2][i] / 65535.0 * a, in.c[1][i] / 65535.0 * a, in.c[0][i] / 65535.0 * a};
            double res[3];
            for (int k = 0; k < 3; ++k) {
                const double l = std::min(1.0, add[k] * bright);
                res[k] = 1 - (1 - rgb[k]) * (1 - l);
            }
            out.c[2][o] = clamp16(na > 0 ? res[0] / na * 65535 : 0);
            out.c[1][o] = clamp16(na > 0 ? res[1] / na * 65535 : 0);
            out.c[0][o] = clamp16(na > 0 ? res[2] / na * 65535 : 0);
            out.c[3][o] = clamp16(na * 65535);
        }
    }
}

// ================================================================== Lighting Effects

void IsMediumFilter::runLighting(const Planes &in, Planes &out, int b, const KisFilterConfigurationSP config) const
{
    const RunContext &ctx = context();
    const QRect canvas = !ctx.canvas.isEmpty() ? ctx.canvas : QRect(out.ox, out.oy, out.w, out.h);
    auto geti = [&](const char *k, int d) { return config ? config->getInt(k, d) : d; };
    const int type = geti("type", 0);
    const double intensity = geti("intensity", 35) / 100.0;
    const double hotspot = geti("hotspot", 50) / 100.0;
    const double exposure = std::pow(2.0, geti("exposure", 0) / 50.0);
    const double gloss = (geti("gloss", 0) + 100) / 200.0;         // 0 matte .. 1 shiny
    const double metallic = (geti("metallic", 0) + 100) / 200.0;   // 0 plastic .. 1 metal
    const double ambience = geti("ambience", 8) / 100.0;
    const int texture = geti("texture", 0);
    const double height = geti("height", 50) / 100.0;
    const double lx = canvas.x() + (config ? config->getDouble("cx", 0.5) : 0.5) * canvas.width();
    const double ly = canvas.y() + (config ? config->getDouble("cy", 0.4) : 0.4) * canvas.height();
    const double size = std::max(canvas.width(), canvas.height());
    const double lz = size * 0.5;
    const Rgbf light = colorOf(config, "light_color", Qt::white);

    auto heightAt = [&](int x, int y) -> double {
        const size_t i = size_t(qBound(0, y, in.h - 1)) * in.w + qBound(0, x, in.w - 1);
        switch (texture) {
        case 1: return in.c[2][i] / 65535.0;
        case 2: return in.c[1][i] / 65535.0;
        case 3: return in.c[0][i] / 65535.0;
        case 4: return in.c[3][i] / 65535.0;
        case 5: return lumAt(in, i);
        default: return 0.0;
        }
    };
    const double hs = height * size / 100.0;   // relief strength

    for (int y = 0; y < out.h; ++y) {
        for (int x = 0; x < out.w; ++x) {
            const int ix = x + b, iy = y + b;
            const size_t i = size_t(iy) * in.w + ix;
            const double X = out.ox + x + 0.5, Y = out.oy + y + 0.5;
            // surface normal from the texture channel
            double nx = 0, ny = 0, nz = 1;
            if (texture) {
                nx = -(heightAt(ix + 1, iy) - heightAt(ix - 1, iy)) * hs;
                ny = -(heightAt(ix, iy + 1) - heightAt(ix, iy - 1)) * hs;
                const double l = std::sqrt(nx * nx + ny * ny + 1);
                nx /= l; ny /= l; nz = 1 / l;
            }
            // light direction and strength
            double Lx, Ly, Lz, att = 1;
            if (type == 2) {
                Lx = lx - canvas.center().x(); Ly = ly - canvas.center().y(); Lz = size * 0.5;
            } else {
                Lx = lx - X; Ly = ly - Y; Lz = lz;
            }
            const double Ll = std::sqrt(Lx * Lx + Ly * Ly + Lz * Lz);
            Lx /= Ll; Ly /= Ll; Lz /= Ll;
            if (type == 0) {
                // spot: bright pool round the light's footprint, Hotspot = its sharpness
                const double d = std::hypot(X - lx, Y - ly) / (size * 0.45);
                att = std::exp(-std::pow(d, 2.0 + hotspot * 4.0) * 2.0);
            } else if (type == 1) {
                const double d = std::hypot(X - lx, Y - ly) / (size * 0.7);
                att = 1.0 / (1.0 + d * d * 2.0);
            }
            const double diff = std::max(0.0, nx * Lx + ny * Ly + nz * Lz);
            // Blinn specular, viewer straight above
            double hx = Lx, hy = Ly, hz = Lz + 1;
            const double hl = std::sqrt(hx * hx + hy * hy + hz * hz);
            hx /= hl; hy /= hl; hz /= hl;
            const double spec = std::pow(std::max(0.0, nx * hx + ny * hy + nz * hz), 4 + gloss * 120) * gloss;

            const size_t o = size_t(y) * out.w + x;
            const double surf[3] = {in.c[0][i] / 65535.0, in.c[1][i] / 65535.0, in.c[2][i] / 65535.0};
            const double lc[3] = {light.b, light.g, light.r};
            for (int k = 0; k < 3; ++k) {
                const double specCol = metallic * surf[k] + (1 - metallic) * lc[k];
                const double v = surf[k] * (ambience + diff * att * intensity * 2.0 * lc[k]) + spec * att * intensity * specCol;
                out.c[k][o] = clamp16(v * exposure * 65535.0);
            }
            out.c[3][o] = in.c[3][i];
        }
    }
}

// ================================================================== Extrude

void IsMediumFilter::runExtrude(const Planes &in, Planes &out, const KisFilterConfigurationSP config) const
{
    const RunContext &ctx = context();
    auto geti = [&](const char *k, int d) { return config ? config->getInt(k, d) : d; };
    const QRect canvas = !ctx.canvas.isEmpty() ? ctx.canvas : QRect(in.ox, in.oy, in.w, in.h);
    const int size = qBound(2, geti("size", 30), 255);
    const int depthMax = qBound(1, geti("depth", 30), 255);
    const bool pyramids = geti("type", 0) == 1;
    const bool levelBased = geti("depth_mode", 0) == 1;
    const bool solid = geti("solid", 0) == 1;
    const bool maskIncomplete = geti("mask_incomplete", 0) == 1;

    // 8-bit work image of the whole input (this is a stylise effect)
    QImage src(in.w, in.h, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < in.h; ++y) {
        QRgb *row = reinterpret_cast<QRgb *>(src.scanLine(y));
        for (int x = 0; x < in.w; ++x) {
            const size_t i = size_t(y) * in.w + x;
            row[x] = qPremultiply(qRgba(in.c[2][i] >> 8, in.c[1][i] >> 8, in.c[0][i] >> 8, in.c[3][i] >> 8));
        }
    }
    QImage dst = src.copy();
    QPainter p(&dst);
    p.setRenderHint(QPainter::Antialiasing);
    p.translate(-in.ox, -in.oy);

    struct Block { QRect r; double depth; QColor avg; };
    std::vector<Block> blocks;
    for (int by = canvas.top(); by < canvas.bottom() + 1; by += size) {
        for (int bx = canvas.left(); bx < canvas.right() + 1; bx += size) {
            QRect r(bx, by, size, size);
            const bool incomplete = !canvas.contains(r);
            if (incomplete && maskIncomplete) continue;
            r &= canvas;
            double s[4] = {0, 0, 0, 0};
            int n = 0;
            for (int y = r.top(); y <= r.bottom(); y += 2) {
                for (int x = r.left(); x <= r.right(); x += 2) {
                    const size_t i = size_t(y - in.oy) * in.w + (x - in.ox);
                    for (int c = 0; c < 4; ++c) s[c] += in.c[c][i];
                    ++n;
                }
            }
            n = std::max(1, n);
            const QColor avg = QColor::fromRgba64(quint16(s[2] / n), quint16(s[1] / n), quint16(s[0] / n), 65535);
            const double lum = (0.299 * s[2] + 0.587 * s[1] + 0.114 * s[0]) / n / 65535.0;
            const double depth = levelBased ? lum * depthMax : unit(hash3(bx, by, 61)) * depthMax;
            blocks.push_back({r, depth, avg});
        }
    }
    std::sort(blocks.begin(), blocks.end(), [](const Block &a, const Block &b) { return a.depth < b.depth; });

    const QPointF C = QRectF(canvas).center();
    const double persp = 1.0 / std::max(canvas.width(), canvas.height());
    for (const Block &bk : blocks) {
        // the front face comes toward the viewer: away from the centre, a bit bigger
        const double k = bk.depth * persp * 4.0;
        auto lift = [&](const QPointF &pt) { return pt + (pt - C) * k; };
        const QRectF base(bk.r);
        const QPointF a = lift(base.topLeft()), b2 = lift(base.topRight()), c2 = lift(base.bottomRight()), d = lift(base.bottomLeft());
        auto shade = [&](double f) { return QColor::fromRgbF(bk.avg.redF() * f, bk.avg.greenF() * f, bk.avg.blueF() * f); };
        p.setPen(Qt::NoPen);
        if (pyramids) {
            const QPointF apex = lift(base.center()) + (lift(base.center()) - base.center()) * 0.5;
            p.setBrush(shade(1.15)); p.drawPolygon(QPolygonF({base.topLeft(), base.topRight(), apex}));
            p.setBrush(shade(0.8)); p.drawPolygon(QPolygonF({base.topRight(), base.bottomRight(), apex}));
            p.setBrush(shade(0.6)); p.drawPolygon(QPolygonF({base.bottomRight(), base.bottomLeft(), apex}));
            p.setBrush(shade(0.95)); p.drawPolygon(QPolygonF({base.bottomLeft(), base.topLeft(), apex}));
            continue;
        }
        p.setBrush(shade(1.1)); p.drawPolygon(QPolygonF({base.topLeft(), base.topRight(), b2, a}));
        p.setBrush(shade(0.75)); p.drawPolygon(QPolygonF({base.topRight(), base.bottomRight(), c2, b2}));
        p.setBrush(shade(0.55)); p.drawPolygon(QPolygonF({base.bottomRight(), base.bottomLeft(), d, c2}));
        p.setBrush(shade(0.9)); p.drawPolygon(QPolygonF({base.bottomLeft(), base.topLeft(), a, d}));
        const QRectF front = QRectF(a, c2).normalized();
        if (solid) {
            p.setBrush(bk.avg);
            p.drawRect(front);
        } else {
            p.drawImage(front, src, QRectF(base).translated(-in.ox, -in.oy));
        }
    }
    p.end();

    for (int y = 0; y < out.h; ++y) {
        const QRgb *row = reinterpret_cast<const QRgb *>(dst.constScanLine(y + out.oy - in.oy));
        for (int x = 0; x < out.w; ++x) {
            const QRgb v = qUnpremultiply(row[x + out.ox - in.ox]);
            const size_t o = size_t(y) * out.w + x;
            out.c[2][o] = quint16(qRed(v) * 257);
            out.c[1][o] = quint16(qGreen(v) * 257);
            out.c[0][o] = quint16(qBlue(v) * 257);
            out.c[3][o] = quint16(qAlpha(v) * 257);
        }
    }
}

// ================================================================== Smart Sharpen

void IsMediumFilter::runSmartSharpen(const Planes &in, Planes &out, int b, const KisFilterConfigurationSP config) const
{
    auto geti = [&](const char *k, int d) { return config ? config->getInt(k, d) : d; };
    const double amount = geti("amount", 200) / 100.0;
    const double radius = std::max(0.1, lodPx(config ? config->getDouble("radius", 1.0) : 1.0));
    const double noise = geti("noise", 10) / 100.0;
    const int remove = geti("remove", 1);
    const double shFade = geti("sh_fade", 0) / 100.0, shTonal = std::max(0.01, geti("sh_tonal", 50) / 100.0);
    const double hlFade = geti("hl_fade", 0) / 100.0, hlTonal = std::max(0.01, geti("hl_tonal", 50) / 100.0);

    // sharpen the lightness only: no colour fringes
    std::vector<float> L(size_t(in.w) * in.h), B;
    for (size_t i = 0; i < L.size(); ++i) L[i] = float(lumAt(in, i));
    if (remove == 0) gaussian(L, B, in.w, in.h, radius);
    else if (remove == 1) discBlur(L, B, in.w, in.h, std::max(1, int(std::lround(radius))));
    else motionBlur(L, B, in.w, in.h, std::max(1, int(std::lround(radius))), geti("angle", 0));

    const double nThr = noise * 0.03;   // detail smaller than this is noise
    for (int y = 0; y < out.h; ++y) {
        for (int x = 0; x < out.w; ++x) {
            const size_t i = size_t(y + b) * in.w + (x + b);
            const double l = L[i];
            double detail = l - B[i];
            // Reduce Noise: soft threshold
            detail = detail > 0 ? std::max(0.0, detail - nThr) : std::min(0.0, detail + nThr);
            double gain = amount;
            if (shFade > 0 && l < shTonal) gain *= 1 - shFade * (1 - l / shTonal);
            if (hlFade > 0 && l > 1 - hlTonal) gain *= 1 - hlFade * ((l - (1 - hlTonal)) / hlTonal);
            const double delta = gain * detail * 65535.0;
            const size_t o = size_t(y) * out.w + x;
            for (int c = 0; c < 3; ++c) out.c[c][o] = clamp16(in.c[c][i] + delta);
            out.c[3][o] = in.c[3][i];
        }
    }
}

// ================================================================== Reduce Noise

void IsMediumFilter::runReduceNoise(const Planes &in, Planes &out, int b, const KisFilterConfigurationSP config) const
{
    auto geti = [&](const char *k, int d) { return config ? config->getInt(k, d) : d; };
    const double strength = geti("strength", 6) / 10.0;
    const double preserve = geti("preserve", 60) / 100.0;
    const double colorNoise = geti("color", 45) / 100.0;
    const double sharpen = geti("sharpen", 25) / 100.0;
    const bool jpeg = geti("jpeg", 0) == 1;
    const int W = in.w, H = in.h;
    const size_t n = size_t(W) * H;

    // Y Cb Cr
    std::vector<float> Y(n), Cb(n), Cr(n);
    for (size_t i = 0; i < n; ++i) {
        const double r = in.c[2][i] / 65535.0, g = in.c[1][i] / 65535.0, bl = in.c[0][i] / 65535.0;
        Y[i] = float(0.299 * r + 0.587 * g + 0.114 * bl);
        Cb[i] = float(-0.168736 * r - 0.331264 * g + 0.5 * bl);
        Cr[i] = float(0.5 * r - 0.418688 * g - 0.081312 * bl);
    }
    // JPEG artifacts: soften 8 x 8 block seams where the step is small
    if (jpeg) {
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x + 1 < W; ++x) {
                if (((in.ox + x) & 7) != 7) continue;
                const size_t i = size_t(y) * W + x;
                const float d = Y[i + 1] - Y[i];
                if (std::abs(d) < 0.03f) { Y[i] += d * 0.25f; Y[i + 1] -= d * 0.25f; }
            }
        }
        for (int y = 0; y + 1 < H; ++y) {
            if (((in.oy + y) & 7) != 7) continue;
            for (int x = 0; x < W; ++x) {
                const size_t i = size_t(y) * W + x;
                const float d = Y[i + W] - Y[i];
                if (std::abs(d) < 0.03f) { Y[i] += d * 0.25f; Y[i + W] -= d * 0.25f; }
            }
        }
    }
    // lightness: edge-preserving average (Preserve Details = tighter threshold)
    const int r = 2 + int(strength * 3);
    const double thr = 0.01 + (1 - preserve) * 0.12;
    std::vector<float> Yd(n);
    for (int y = b; y < H - b; ++y) {
        for (int x = b; x < W - b; ++x) {
            const size_t i = size_t(y) * W + x;
            double s = 0, w = 0;
            for (int dy = -r; dy <= r; ++dy) {
                for (int dx = -r; dx <= r; ++dx) {
                    const size_t j = size_t(y + dy) * W + (x + dx);
                    const double k = 1 - std::abs(Y[j] - Y[i]) / thr;
                    if (k <= 0) continue;
                    s += k * Y[j];
                    w += k;
                }
            }
            Yd[i] = float(Y[i] + (s / w - Y[i]) * strength);
        }
    }
    // colour noise: plain box blur of the chroma
    const int cr = 1 + int(colorNoise * 7);
    auto boxChroma = [&](std::vector<float> &C) {
        std::vector<float> t(n), o(n);
        for (int y = 0; y < H; ++y) {
            double s = 0;
            for (int x = -cr; x <= cr; ++x) s += C[size_t(y) * W + qBound(0, x, W - 1)];
            for (int x = 0; x < W; ++x) {
                t[size_t(y) * W + x] = float(s / (2 * cr + 1));
                s += C[size_t(y) * W + qBound(0, x + cr + 1, W - 1)] - C[size_t(y) * W + qBound(0, x - cr, W - 1)];
            }
        }
        for (int x = 0; x < W; ++x) {
            double s = 0;
            for (int y = -cr; y <= cr; ++y) s += t[size_t(qBound(0, y, H - 1)) * W + x];
            for (int y = 0; y < H; ++y) {
                o[size_t(y) * W + x] = float(s / (2 * cr + 1));
                s += t[size_t(qBound(0, y + cr + 1, H - 1)) * W + x] - t[size_t(qBound(0, y - cr, H - 1)) * W + x];
            }
        }
        C.swap(o);
    };
    if (colorNoise > 0) { boxChroma(Cb); boxChroma(Cr); }

    for (int y = 0; y < out.h; ++y) {
        for (int x = 0; x < out.w; ++x) {
            const size_t i = size_t(y + b) * W + (x + b);
            // Sharpen Details: a small unsharp on the cleaned lightness
            const double nb = (Yd[i - 1] + Yd[i + 1] + Yd[i - W] + Yd[i + W]) / 4.0;
            const double yy = Yd[i] + (Yd[i] - nb) * sharpen * 1.5;
            const double cb = Cb[i], crr = Cr[i];
            const size_t o = size_t(y) * out.w + x;
            out.c[2][o] = clamp16((yy + 1.402 * crr) * 65535.0);
            out.c[1][o] = clamp16((yy - 0.344136 * cb - 0.714136 * crr) * 65535.0);
            out.c[0][o] = clamp16((yy + 1.772 * cb) * 65535.0);
            out.c[3][o] = in.c[3][i];
        }
    }
}

// ================================================================== Generate Bump Map

void IsMediumFilter::runBumpMap(const Planes &in, Planes &out, int b, const KisFilterConfigurationSP config) const
{
    auto geti = [&](const char *k, int d) { return config ? config->getInt(k, d) : d; };
    const double blur = lodPx(geti("blur", 2));
    const double detail = geti("detail", 50) / 100.0;
    const double contrast = geti("contrast", 50) / 50.0;   // 1 = as is
    const bool invert = geti("invert", 0) == 1;
    std::vector<float> L(size_t(in.w) * in.h), base, fine;
    for (size_t i = 0; i < L.size(); ++i) L[i] = float(lumAt(in, i));
    if (blur > 0.3) gaussian(L, base, in.w, in.h, blur); else base = L;
    gaussian(L, fine, in.w, in.h, std::max(1.0, lodPx(3.0)));
    for (int y = 0; y < out.h; ++y) {
        for (int x = 0; x < out.w; ++x) {
            const size_t i = size_t(y + b) * in.w + (x + b);
            double h = 0.5 + (base[i] - 0.5) * contrast + (L[i] - fine[i]) * detail * 2.0;
            if (invert) h = 1 - h;
            const quint16 v = clamp16(h * 65535.0);
            const size_t o = size_t(y) * out.w + x;
            out.c[0][o] = out.c[1][o] = out.c[2][o] = v;
            out.c[3][o] = in.c[3][i];
        }
    }
}
