/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "IsDistortFilters.h"
#include "IsBlurKernels.h"
#include "IsFieldsWidget.h"

#include <QFileDialog>
#include <QFileInfo>
#include <QHash>
#include <QImage>
#include <QImageReader>
#include <QMouseEvent>
#include <QMutex>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QRandomGenerator>
#include <QtMath>

#include <cmath>

#include <filter/kis_filter_category_ids.h>
#include <kis_lod_transform.h>

using namespace IsFields;
using Planes = IsPlaneFilter::Planes;
using IsBlurKernels::clamp16;

namespace {

// ------------------------------------------------------------------ curve (Shear)

struct CurvePoint { double y; double x; };   // y 0..1 down the image, x -1..1 of half the width

QList<CurvePoint> parseCurve(const QString &s)
{
    QList<CurvePoint> pts;
    Q_FOREACH (const QString &p, s.split(';', Qt::SkipEmptyParts)) {
        const QStringList v = p.split(':');
        if (v.size() == 2) pts.append({qBound(0.0, v[0].toDouble(), 1.0), qBound(-1.0, v[1].toDouble(), 1.0)});
    }
    std::sort(pts.begin(), pts.end(), [](const CurvePoint &a, const CurvePoint &b) { return a.y < b.y; });
    if (pts.isEmpty() || pts.first().y > 0) pts.prepend({0.0, pts.isEmpty() ? 0.0 : pts.first().x});
    if (pts.last().y < 1) pts.append({1.0, pts.last().x});
    return pts;
}

QString curveString(const QList<CurvePoint> &pts)
{
    QStringList out;
    for (const CurvePoint &p : pts) out << QString::number(p.y, 'f', 4) + ':' + QString::number(p.x, 'f', 4);
    return out.join(';');
}

/// Catmull-Rom through the points
double curveAt(const QList<CurvePoint> &p, double y)
{
    if (p.size() < 2) return p.isEmpty() ? 0.0 : p.first().x;
    int i = 0;
    while (i < p.size() - 2 && y > p[i + 1].y) ++i;
    const CurvePoint &p1 = p[i], &p2 = p[i + 1];
    const CurvePoint &p0 = i > 0 ? p[i - 1] : p1;
    const CurvePoint &p3 = i + 2 < p.size() ? p[i + 2] : p2;
    const double span = std::max(1e-6, p2.y - p1.y);
    const double t = qBound(0.0, (y - p1.y) / span, 1.0);
    const double m1 = (p2.x - p0.x) / std::max(1e-6, p2.y - p0.y) * span;
    const double m2 = (p3.x - p1.x) / std::max(1e-6, p3.y - p1.y) * span;
    const double t2 = t * t, t3 = t2 * t;
    return (2 * t3 - 3 * t2 + 1) * p1.x + (t3 - 2 * t2 + t) * m1 + (-2 * t3 + 3 * t2) * p2.x + (t3 - t2) * m2;
}

class IsShearCurveBox : public QWidget
{
public:
    explicit IsShearCurveBox(QWidget *parent) : QWidget(parent)
    {
        setFixedSize(200, 200);
        setCursor(Qt::CrossCursor);
        reset();
    }
    std::function<void()> changed;
    QList<CurvePoint> points() const { return m_pts; }
    void setPoints(const QList<CurvePoint> &p) { m_pts = p; update(); }
    void reset() { m_pts = {{0.0, 0.0}, {1.0, 0.0}}; update(); }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.fillRect(rect(), QColor(58, 58, 58));
        // the grid, bent by the curve (what PS shows)
        p.setPen(QPen(QColor(150, 150, 150), 1));
        for (int i = 0; i <= 10; ++i) {
            const double gx = i / 10.0;
            QPainterPath path;
            for (int k = 0; k <= 50; ++k) {
                const double y = k / 50.0;
                const QPointF pt((gx + curveAt(m_pts, y) * 0.5) * width(), y * height());
                if (k == 0) path.moveTo(pt); else path.lineTo(pt);
            }
            p.drawPath(path);
            p.drawLine(QPointF(0, gx * height()), QPointF(width(), gx * height()));
        }
        p.setPen(QPen(QColor(240, 240, 240), 1.5));
        QPainterPath c;
        for (int k = 0; k <= 100; ++k) {
            const double y = k / 100.0;
            const QPointF pt((0.5 + curveAt(m_pts, y) * 0.5) * width(), y * height());
            if (k == 0) c.moveTo(pt); else c.lineTo(pt);
        }
        p.drawPath(c);
        p.setBrush(Qt::white);
        for (const CurvePoint &pt : m_pts) p.drawRect(QRectF((0.5 + pt.x * 0.5) * width() - 3, pt.y * height() - 3, 6, 6));
    }
    void mousePressEvent(QMouseEvent *e) override
    {
        const QPointF n = norm(e->position());
        m_drag = -1;
        for (int i = 0; i < m_pts.size(); ++i) {
            if (std::abs(m_pts[i].y - n.y()) * height() < 6 && std::abs(m_pts[i].x - n.x()) * width() * 0.5 < 6) m_drag = i;
        }
        if (m_drag < 0) {
            m_pts.append({n.y(), n.x()});
            std::sort(m_pts.begin(), m_pts.end(), [](const CurvePoint &a, const CurvePoint &b) { return a.y < b.y; });
            for (int i = 0; i < m_pts.size(); ++i) if (m_pts[i].y == n.y()) m_drag = i;
        }
        moveTo(n);
    }
    void mouseMoveEvent(QMouseEvent *e) override { if (m_drag >= 0) moveTo(norm(e->position())); }
    void mouseReleaseEvent(QMouseEvent *e) override
    {
        // dragged out of the box: removed (not the two ends)
        if (m_drag > 0 && m_drag < m_pts.size() - 1 && !rect().contains(e->position().toPoint())) {
            m_pts.removeAt(m_drag);
            update();
            if (changed) changed();
        }
        m_drag = -1;
    }

private:
    QPointF norm(const QPointF &pos) const
    {
        return QPointF(qBound(-1.0, pos.x() / width() * 2.0 - 1.0, 1.0), qBound(0.0, pos.y() / height(), 1.0));
    }
    void moveTo(const QPointF &n)
    {
        if (m_drag < 0) return;
        CurvePoint &p = m_pts[m_drag];
        p.x = n.x();
        if (m_drag > 0 && m_drag < m_pts.size() - 1) {
            p.y = qBound(m_pts[m_drag - 1].y + 0.01, n.y(), m_pts[m_drag + 1].y - 0.01);
        }
        update();
        if (changed) changed();
    }
    QList<CurvePoint> m_pts;
    int m_drag = -1;
};

class IsShearWidget : public IsFieldsWidget
{
public:
    IsShearWidget(QWidget *parent, const QString &id)
        : IsFieldsWidget(parent, id, {}, {{"undefined", i18n("Undefined Areas:"), {i18n("Wrap Around"), i18n("Repeat Edge Pixels")}, 0, true}})
    {
        m_box = new IsShearCurveBox(this);
        m_box->changed = [this]() { Q_EMIT sigConfigurationItemChanged(); };
        mainLayout()->insertWidget(0, m_box, 0, Qt::AlignHCenter);
        QPushButton *def = new QPushButton(i18n("Default"), this);
        def->setProperty("imagestudioDialogButton", true);
        mainLayout()->insertWidget(mainLayout()->count() - 1, def);
        connect(def, &QPushButton::clicked, this, [this]() { m_box->reset(); Q_EMIT sigConfigurationItemChanged(); });
    }
    void setConfiguration(const KisPropertiesConfigurationSP config) override
    {
        IsFieldsWidget::setConfiguration(config);
        m_box->setPoints(parseCurve(config->getString("curve", "0:0;1:0")));
    }
    KisPropertiesConfigurationSP configuration() const override
    {
        KisPropertiesConfigurationSP config = IsFieldsWidget::configuration();
        config->setProperty("curve", curveString(m_box->points()));
        return config;
    }
private:
    IsShearCurveBox *m_box;
};

/// fields + a Randomize button that changes "seed" (Wave)
class IsSeededWidget : public IsFieldsWidget
{
public:
    IsSeededWidget(QWidget *parent, const QString &id, const QList<FieldSpec> &f, const QList<ChoiceSpec> &c)
        : IsFieldsWidget(parent, id, f, c)
    {
        QPushButton *r = new QPushButton(i18n("Randomize"), this);
        r->setProperty("imagestudioDialogButton", true);
        mainLayout()->insertWidget(mainLayout()->count() - 1, r);
        connect(r, &QPushButton::clicked, this, [this]() {
            m_seed = int(QRandomGenerator::global()->bounded(1, 1 << 30));
            Q_EMIT sigConfigurationItemChanged();
        });
    }
    void setConfiguration(const KisPropertiesConfigurationSP config) override
    {
        IsFieldsWidget::setConfiguration(config);
        m_seed = config->getInt("seed", m_seed);
    }
    KisPropertiesConfigurationSP configuration() const override
    {
        KisPropertiesConfigurationSP config = IsFieldsWidget::configuration();
        config->setProperty("seed", m_seed);
        return config;
    }
private:
    int m_seed = 1;
};

/// Displace: scales, map fit, undefined areas, and the map file
class IsDisplaceWidget : public IsFieldsWidget
{
public:
    IsDisplaceWidget(QWidget *parent, const QString &id)
        : IsFieldsWidget(parent, id,
              {{"scale_h", i18n("Horizontal Scale"), QString(), -999, 999, 0, 1.0, 10, false},
               {"scale_v", i18n("Vertical Scale"), QString(), -999, 999, 0, 1.0, 10, false}},
              {{"fit", i18n("Displacement Map:"), {i18n("Stretch to Fit"), i18n("Tile")}, 0, true},
               {"undefined", i18n("Undefined Areas:"), {i18n("Wrap Around"), i18n("Repeat Edge Pixels")}, 1, true}})
    {
        m_file = new QLabel(i18n("No map chosen"), this);
        m_file->setWordWrap(true);
        QPushButton *choose = new QPushButton(i18n("Choose Map..."), this);
        mainLayout()->insertWidget(mainLayout()->count() - 1, choose);
        mainLayout()->insertWidget(mainLayout()->count() - 1, m_file);
        connect(choose, &QPushButton::clicked, this, [this]() {
            const QString path = QFileDialog::getOpenFileName(this, i18n("Choose a displacement map"), QString(),
                i18n("Images (*.psd *.png *.jpg *.jpeg *.tif *.tiff *.bmp *.webp)"));
            if (path.isEmpty()) return;
            m_path = path;
            m_file->setText(QFileInfo(path).fileName());
            Q_EMIT sigConfigurationItemChanged();
        });
    }
    void setConfiguration(const KisPropertiesConfigurationSP config) override
    {
        IsFieldsWidget::setConfiguration(config);
        m_path = config->getString("map", QString());
        m_file->setText(m_path.isEmpty() ? i18n("No map chosen") : QFileInfo(m_path).fileName());
    }
    KisPropertiesConfigurationSP configuration() const override
    {
        KisPropertiesConfigurationSP config = IsFieldsWidget::configuration();
        config->setProperty("map", m_path);
        return config;
    }
private:
    QLabel *m_file;
    QString m_path;
};

/// displacement maps by path, read once
QImage displacementMap(const QString &path)
{
    static QMutex mutex;
    static QHash<QString, QImage> cache;
    if (path.isEmpty()) return QImage();
    const QString key = path + QLatin1Char('@') + QString::number(QFileInfo(path).lastModified().toMSecsSinceEpoch());
    QMutexLocker l(&mutex);
    auto it = cache.constFind(key);
    if (it != cache.constEnd()) return it.value();
    QImageReader reader(path);
    QImage img = reader.read().convertToFormat(QImage::Format_RGB32);
    if (cache.size() > 8) cache.clear();
    cache.insert(key, img);
    return img;
}

inline quint32 hash3(int x, int y, quint32 seed)
{
    quint32 h = seed * 0x9E3779B9u ^ quint32(x) * 0x85EBCA6Bu ^ quint32(y) * 0xC2B2AE35u;
    h ^= h >> 16; h *= 0x7FEB352Du; h ^= h >> 15; h *= 0x846CA68Bu; h ^= h >> 16;
    return h;
}
inline double unit(quint32 h) { return (h & 0xFFFFFFu) / double(0x1000000); }

inline double waveShape(int type, double phase)
{
    // phase in turns
    const double f = phase - std::floor(phase);
    switch (type) {
    case 1: return f < 0.5 ? 4 * f - 1 : 3 - 4 * f;   // triangle
    case 2: return f < 0.5 ? 1.0 : -1.0;              // square
    default: return std::sin(2 * M_PI * phase);       // sine
    }
}

} // namespace

// ================================================================== registration

KoID IsDistortFilter::idFor(Kind kind)
{
    switch (kind) {
    case Displace: return KoID("is_displace", i18n("Displace"));
    case Pinch: return KoID("is_pinch", i18n("Pinch"));
    case Polar: return KoID("is_polar_coordinates", i18n("Polar Coordinates"));
    case Ripple: return KoID("is_ripple", i18n("Ripple"));
    case Shear: return KoID("is_shear", i18n("Shear"));
    case Spherize: return KoID("is_spherize", i18n("Spherize"));
    case Twirl: return KoID("is_twirl", i18n("Twirl"));
    case Wave: return KoID("is_wave", i18n("Wave"));
    case ZigZag: return KoID("is_zigzag", i18n("ZigZag"));
    }
    return KoID();
}

QList<IsDistortFilter::Kind> IsDistortFilter::all()
{
    return {Displace, Pinch, Polar, Ripple, Shear, Spherize, Twirl, Wave, ZigZag};
}

namespace {
QString distortEntry(IsDistortFilter::Kind k)
{
    switch (k) {
    case IsDistortFilter::Displace: return i18n("&Displace...");
    case IsDistortFilter::Pinch: return i18n("&Pinch...");
    case IsDistortFilter::Polar: return i18n("P&olar Coordinates...");
    case IsDistortFilter::Ripple: return i18n("&Ripple...");
    case IsDistortFilter::Shear: return i18n("S&hear...");
    case IsDistortFilter::Spherize: return i18n("&Spherize...");
    case IsDistortFilter::Twirl: return i18n("&Twirl...");
    case IsDistortFilter::Wave: return i18n("&Wave...");
    case IsDistortFilter::ZigZag: return i18n("&ZigZag...");
    }
    return QString();
}
} // namespace

IsDistortFilter::IsDistortFilter(Kind kind)
    : IsPlaneFilter(idFor(kind), FiltersCategoryMapId, distortEntry(kind))
    , m_kind(kind)
{
    // one job over the whole image, split over the cores inside
    setSupportsThreading(false);
}

KisFilterConfigurationSP IsDistortFilter::defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const
{
    KisFilterConfigurationSP c = factoryConfiguration(resourcesInterface);
    switch (m_kind) {
    case Displace: c->setProperty("scale_h", 10); c->setProperty("scale_v", 10); c->setProperty("fit", 0); c->setProperty("undefined", 1); c->setProperty("map", QString()); break;
    case Pinch: c->setProperty("amount", 50); break;
    case Polar: c->setProperty("mode", 0); break;
    case Ripple: c->setProperty("amount", 100); c->setProperty("size", 1); break;
    case Shear: c->setProperty("curve", QString("0:0;1:0")); c->setProperty("undefined", 0); break;
    case Spherize: c->setProperty("amount", 100); c->setProperty("mode", 0); break;
    case Twirl: c->setProperty("angle", 50); break;
    case Wave:
        c->setProperty("generators", 5); c->setProperty("wl_min", 10); c->setProperty("wl_max", 120);
        c->setProperty("amp_min", 5); c->setProperty("amp_max", 35); c->setProperty("scale_h", 100); c->setProperty("scale_v", 100);
        c->setProperty("type", 0); c->setProperty("undefined", 1); c->setProperty("seed", 1);
        break;
    case ZigZag: c->setProperty("amount", 10); c->setProperty("ridges", 5); c->setProperty("style", 2); break;
    }
    return c;
}

KisConfigWidget *IsDistortFilter::createConfigurationWidget(QWidget *parent, const KisPaintDeviceSP, bool) const
{
    const QString id = this->id();
    switch (m_kind) {
    case Displace: return new IsDisplaceWidget(parent, id);
    case Pinch: return new IsFieldsWidget(parent, id, {{"amount", i18n("Amount"), i18n("%"), -100, 100, 0, 1.0, 50, true}});
    case Polar:
        return new IsFieldsWidget(parent, id, {},
            {{"mode", QString(), {i18n("Rectangular to Polar"), i18n("Polar to Rectangular")}, 0, true}});
    case Ripple:
        return new IsFieldsWidget(parent, id, {{"amount", i18n("Amount"), i18n("%"), -999, 999, 0, 1.0, 100, true}},
            {{"size", i18n("Size:"), {i18n("Small"), i18n("Medium"), i18n("Large")}, 1}});
    case Shear: return new IsShearWidget(parent, id);
    case Spherize:
        return new IsFieldsWidget(parent, id, {{"amount", i18n("Amount"), i18n("%"), -100, 100, 0, 1.0, 100, true}},
            {{"mode", i18n("Mode:"), {i18n("Normal"), i18n("Horizontal only"), i18n("Vertical only")}, 0}});
    case Twirl: return new IsFieldsWidget(parent, id, {{"angle", i18n("Angle:"), QStringLiteral("°"), -999, 999, 0, 1.0, 50, true}});
    case Wave:
        return new IsSeededWidget(parent, id,
            {{"generators", i18n("Number of Generators:"), QString(), 1, 999, 0, 2.0, 5, true},
             {"wl_min", i18n("Wavelength Min.:"), QString(), 1, 998, 0, 1.0, 10, false},
             {"wl_max", i18n("Wavelength Max.:"), QString(), 2, 999, 0, 1.0, 120, false},
             {"amp_min", i18n("Amplitude Min.:"), QString(), 1, 998, 0, 1.0, 5, false},
             {"amp_max", i18n("Amplitude Max.:"), QString(), 2, 999, 0, 1.0, 35, false},
             {"scale_h", i18n("Scale Horiz.:"), i18n("%"), 1, 100, 0, 1.0, 100, false},
             {"scale_v", i18n("Scale Vert.:"), i18n("%"), 1, 100, 0, 1.0, 100, false}},
            {{"type", i18n("Type:"), {i18n("Sine"), i18n("Triangle"), i18n("Square")}, 0, true},
             {"undefined", i18n("Undefined Areas:"), {i18n("Wrap Around"), i18n("Repeat Edge Pixels")}, 1, true}});
    case ZigZag:
        return new IsFieldsWidget(parent, id,
            {{"amount", i18n("Amount"), QString(), -100, 100, 0, 1.0, 10, true},
             {"ridges", i18n("Ridges"), QString(), 1, 20, 0, 1.0, 5, true}},
            {{"style", i18n("Style:"), {i18n("Around center"), i18n("Out from center"), i18n("Pond ripples")}, 2}});
    }
    return nullptr;
}

QRect IsDistortFilter::inputRect(const QRect &applyRect, const QRect &canvas, const KisFilterConfigurationSP config, int lod) const
{
    const QRect whole = canvas.isEmpty() ? applyRect.adjusted(-512, -512, 512, 512) : (canvas | applyRect);
    const RunContext &ctx = context();
    const QRect ref = !ctx.selectionRect.isEmpty() ? ctx.selectionRect : canvas;
    // bicubic reads two pixels either side of the sample point
    const int tap = 3;

    switch (m_kind) {
    case Pinch:
    case Spherize:
    case Twirl:
    case ZigZag: {
        // these only move pixels inside the ellipse of the selection (or
        // image), and every sample comes from inside it too (ZigZag's push
        // can reach ~3% past it): read that, not the whole layer. This is
        // what keeps the 100% preview box and partial updates cheap.
        if (ref.isEmpty()) return whole;
        const int gx = (m_kind == ZigZag ? ref.width() / 25 : 0) + tap;
        const int gy = (m_kind == ZigZag ? ref.height() / 25 : 0) + tap;
        return ref.adjusted(-gx, -gy, gx, gy) | applyRect;
    }
    case Ripple: {
        // the farthest a ripple moves a pixel: amount * wavelength * 0.18
        const int size = config ? config->getInt("size", 1) : 1;
        const double wl = KisLodTransformScalar(lod).scale(size == 0 ? 9.0 : size == 1 ? 18.0 : 36.0);
        const double amount = std::abs((config ? config->getInt("amount", 100) : 100) / 100.0);
        const int reach = int(std::ceil(amount * wl * 0.18)) + tap;
        return applyRect.adjusted(-reach, -reach, reach, reach);
    }
    default:
        // Polar, Shear, Wave, Displace can fetch from anywhere (or wrap)
        return whole;
    }
}

// ================================================================== the warp

void IsDistortFilter::run(const Planes &in, Planes &out, int, const KisFilterConfigurationSP config) const
{
    const RunContext &ctx = context();
    KisLodTransformScalar lodT(ctx.lod);
    auto px = [&](double v) { return lodT.scale(v); };   // full-size pixels -> this level of detail

    const QRect canvas = !ctx.canvas.isEmpty() ? ctx.canvas : QRect(in.ox, in.oy, in.w, in.h);
    const QRectF ref = !ctx.selectionRect.isEmpty() ? QRectF(ctx.selectionRect) : QRectF(canvas);
    const double cx = ref.center().x(), cy = ref.center().y();
    const double rx = std::max(1.0, ref.width() / 2.0), ry = std::max(1.0, ref.height() / 2.0);

    auto geti = [&](const char *k, int d) { return config ? config->getInt(k, d) : d; };
    const bool wrap = geti("undefined", m_kind == Shear ? 0 : 1) == 0 && (m_kind == Shear || m_kind == Wave || m_kind == Displace);

    // premultiplied, interleaved: bicubic taps read neighbouring bytes
    const int W = in.w, H = in.h;
    std::vector<float> src(size_t(W) * H * 4);
    parallelFor(H, [&](int y0, int y1) {
        for (size_t i = size_t(y0) * W; i < size_t(y1) * W; ++i) {
            const float a = in.c[3][i];
            src[i * 4 + 0] = in.c[0][i] * a / 65535.f;
            src[i * 4 + 1] = in.c[1][i] * a / 65535.f;
            src[i * 4 + 2] = in.c[2][i] * a / 65535.f;
            src[i * 4 + 3] = a;
        }
    }, 32);

    // absolute image position -> in-plane index, with PS's undefined areas
    auto fetch = [&](int X, int Y) -> const float * {
        if (wrap) {
            X = canvas.x() + ((X - canvas.x()) % canvas.width() + canvas.width()) % canvas.width();
            Y = canvas.y() + ((Y - canvas.y()) % canvas.height() + canvas.height()) % canvas.height();
        }
        const int lx = qBound(0, X - in.ox, W - 1), ly = qBound(0, Y - in.oy, H - 1);
        return &src[(size_t(ly) * W + lx) * 4];
    };
    // Catmull-Rom bicubic at an absolute position (pixel centres at +0.5)
    auto sample = [&](double fx, double fy, float acc[4]) {
        fx -= 0.5; fy -= 0.5;
        const int ix = int(std::floor(fx)), iy = int(std::floor(fy));
        const float tx = float(fx - ix), ty = float(fy - iy);
        float wx[4], wy[4];
        auto weights = [](float t, float w[4]) {
            const float t2 = t * t, t3 = t2 * t;
            w[0] = -0.5f * t3 + t2 - 0.5f * t;
            w[1] = 1.5f * t3 - 2.5f * t2 + 1.f;
            w[2] = -1.5f * t3 + 2.f * t2 + 0.5f * t;
            w[3] = 0.5f * t3 - 0.5f * t2;
        };
        weights(tx, wx);
        weights(ty, wy);
        acc[0] = acc[1] = acc[2] = acc[3] = 0;
        for (int j = 0; j < 4; ++j) {
            for (int i = 0; i < 4; ++i) {
                const float *p = fetch(ix - 1 + i, iy - 1 + j);
                const float w = wx[i] * wy[j];
                acc[0] += w * p[0]; acc[1] += w * p[1]; acc[2] += w * p[2]; acc[3] += w * p[3];
            }
        }
    };

    // per-kind set-up
    const double amount = geti("amount", m_kind == Ripple ? 100 : m_kind == ZigZag ? 10 : m_kind == Pinch ? 50 : 100) / 100.0;
    const int mode = geti("mode", 0);
    QList<CurvePoint> curve;
    if (m_kind == Shear) curve = parseCurve(config ? config->getString("curve", "0:0;1:0") : QString("0:0;1:0"));

    struct Gen { double wl, amp, phase, wl2, amp2, phase2; };
    std::vector<Gen> gens;
    int waveType = 0;
    if (m_kind == Wave) {
        const int n = qBound(1, geti("generators", 5), 999);
        const quint32 seed = quint32(geti("seed", 1));
        const double wl0 = geti("wl_min", 10), wl1 = std::max(wl0, double(geti("wl_max", 120)));
        const double a0 = geti("amp_min", 5), a1 = std::max(a0, double(geti("amp_max", 35)));
        for (int g = 0; g < n; ++g) {
            auto r = [&](int k) { return unit(hash3(g, k, seed)); };
            gens.push_back({px(wl0 + (wl1 - wl0) * r(1)), px(a0 + (a1 - a0) * r(2)), r(3),
                            px(wl0 + (wl1 - wl0) * r(4)), px(a0 + (a1 - a0) * r(5)), r(6)});
        }
        waveType = qBound(0, geti("type", 0), 2);
    }
    const double scaleH = geti("scale_h", m_kind == Wave ? 100 : 10) / 100.0;
    const double scaleV = geti("scale_v", m_kind == Wave ? 100 : 10) / 100.0;

    QImage map;
    if (m_kind == Displace) map = displacementMap(config ? config->getString("map", QString()) : QString());
    const bool tileMap = geti("fit", 0) == 1;

    // read once, not per pixel (a config lookup per pixel cost seconds on big images)
    const double twirlAngle = qDegreesToRadians(double(geti("angle", 50)));
    const int zzRidges = qBound(1, geti("ridges", 5), 20);
    const int zzStyle = geti("style", 2);

    const double rippleWl = px(geti("size", 1) == 0 ? 9.0 : geti("size", 1) == 1 ? 18.0 : 36.0);

    parallelFor(out.h, [&](int y0, int y1) {
        float acc[4];
        for (int y = y0; y < y1; ++y) {
            const double Y = out.oy + y + 0.5;
            for (int x = 0; x < out.w; ++x) {
                const double X = out.ox + x + 0.5;
                double sx = X, sy = Y;
                const double u = (X - cx) / rx, v = (Y - cy) / ry;
                const double r = std::sqrt(u * u + v * v);
                bool inside = true;

                switch (m_kind) {
                case Pinch:
                    if (r < 1.0 && r > 0) {
                        // GIMP-style pinch: + squeezes toward the centre
                        const double f = std::pow(std::sin(M_PI_2 * r), -amount);
                        sx = cx + u * rx * f;
                        sy = cy + v * ry * f;
                    } else inside = r <= 0;
                    break;
                case Spherize: {
                    double uu = u, vv = v;
                    const double rr = mode == 1 ? std::abs(u) : mode == 2 ? std::abs(v) : r;
                    if (rr < 1.0 && rr > 0) {
                        const double fwd = std::asin(rr) / M_PI_2;          // magnify the centre
                        const double bwd = std::sin(rr * M_PI_2);           // shrink it
                        const double target = amount >= 0 ? rr + amount * (fwd - rr) : rr - amount * (bwd - rr);
                        const double k = target / rr;
                        if (mode != 2) uu *= k;
                        if (mode != 1) vv *= k;
                        sx = cx + uu * rx;
                        sy = cy + vv * ry;
                    } else inside = rr <= 0;
                    break;
                }
                case Twirl:
                    if (r < 1.0) {
                        const double a = twirlAngle * (1 - r) * (1 - r);
                        const double cs = std::cos(a), sn = std::sin(a);
                        sx = cx + (u * cs - v * sn) * rx;
                        sy = cy + (u * sn + v * cs) * ry;
                    } else inside = false;
                    break;
                case ZigZag:
                    if (r < 1.0) {
                        const double wave = std::sin(r * zzRidges * 2 * M_PI) * (1 - r);
                        double uu = u, vv = v;
                        if (zzStyle == 0 || zzStyle == 2) {
                            const double a = amount * 1.2 * wave;   // turn
                            const double cs = std::cos(a), sn = std::sin(a);
                            uu = u * cs - v * sn;
                            vv = u * sn + v * cs;
                        }
                        if (zzStyle == 1 || zzStyle == 2) {
                            const double k = 1 + amount * 0.3 * wave / std::max(r, 0.05) * 0.1;
                            uu *= k;
                            vv *= k;
                        }
                        sx = cx + uu * rx;
                        sy = cy + vv * ry;
                    } else inside = false;
                    break;
                case Polar: {
                    const double w = ref.width(), h = ref.height();
                    if (mode == 0) {
                        // rectangular -> polar: angle across, radius down
                        if (r > 1.0) { inside = false; break; }
                        double ang = std::atan2(u, -v);          // 0 at the top, clockwise
                        if (ang < 0) ang += 2 * M_PI;
                        sx = ref.left() + ang / (2 * M_PI) * w;
                        sy = ref.top() + r * h;
                    } else {
                        const double ang = (X - ref.left()) / w * 2 * M_PI;
                        const double rad = (Y - ref.top()) / h;
                        sx = cx + std::sin(ang) * rad * rx;
                        sy = cy - std::cos(ang) * rad * ry;
                    }
                    break;
                }
                case Ripple: {
                    const double a = amount * rippleWl * 0.18;
                    const double jx = unit(hash3(int(std::floor(Y / (rippleWl * 3))), 1, 7)) * 2 * M_PI;
                    const double jy = unit(hash3(int(std::floor(X / (rippleWl * 3))), 2, 7)) * 2 * M_PI;
                    sx = X + a * std::sin(Y / rippleWl * 2 * M_PI + jx);
                    sy = Y + a * std::sin(X / rippleWl * 2 * M_PI + jy);
                    break;
                }
                case Shear: {
                    const double t = (Y - canvas.top()) / std::max(1, canvas.height());
                    sx = X - curveAt(curve, t) * canvas.width() / 2.0;
                    break;
                }
                case Wave: {
                    double dx = 0, dy = 0;
                    for (const Gen &g : gens) {
                        dx += g.amp * waveShape(waveType, Y / g.wl + g.phase);
                        dy += g.amp2 * waveShape(waveType, X / g.wl2 + g.phase2);
                    }
                    const double n = double(gens.size());
                    sx = X + dx / std::sqrt(n) * scaleH;
                    sy = Y + dy / std::sqrt(n) * scaleV;
                    break;
                }
                case Displace: {
                    if (map.isNull()) break;
                    int mx, my;
                    if (tileMap) {
                        mx = ((int(X - canvas.left()) % map.width()) + map.width()) % map.width();
                        my = ((int(Y - canvas.top()) % map.height()) + map.height()) % map.height();
                    } else {
                        mx = qBound(0, int((X - canvas.left()) / canvas.width() * map.width()), map.width() - 1);
                        my = qBound(0, int((Y - canvas.top()) / canvas.height() * map.height()), map.height() - 1);
                    }
                    const QRgb m = reinterpret_cast<const QRgb *>(map.constScanLine(my))[mx];
                    // 128 grey = no move, scale 100% = 128 pixels, like PS
                    sx = X + (qRed(m) - 128) / 128.0 * px(128.0) * scaleH;
                    sy = Y + (qGreen(m) - 128) / 128.0 * px(128.0) * scaleV;
                    break;
                }
                }

                const size_t o = size_t(y) * out.w + x;
                if (!inside) {
                    const size_t i = size_t(out.oy + y - in.oy) * W + (out.ox + x - in.ox);
                    for (int c = 0; c < 4; ++c) out.c[c][o] = in.c[c][i];
                    continue;
                }
                sample(sx, sy, acc);
                IsBlurKernels::storeFromPremult(out, o, acc[0], acc[1], acc[2], acc[3], 1.0);
            }
        }
    }, 8);
}
