/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "IsBlurGallery.h"
#include "IsGalleryKernels.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QImage>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QRadioButton>
#include <QToolButton>
#include <QVBoxLayout>
#include <QtMath>

#include <cmath>
#include <functional>

#include <KisGlobalResourcesInterface.h>
#include <filter/kis_filter_category_ids.h>
#include <filter/kis_filter_configuration.h>
#include <kis_config_widget.h>
#include <kis_default_bounds_base.h>
#include <kis_lod_transform.h>
#include <kis_paint_device.h>
#include <widgets/IsPsValueField.h>

namespace {

// ================================================================== settings model

struct NPin { double x, y, blur; };
struct NEllipse { double cx, cy, rx, ry, angle, feather, amount; };   // Iris (amount = blur px) and Spin (amount = degrees)
struct NTilt { double cx, cy, angle, focus, fade, blur; };
struct NPath { QVector<QPointF> pts; double speed, taper; };

enum Tool { TField, TIris, TTilt, TPath, TSpin, ToolCount };

struct Gallery {
    bool on[ToolCount] = {false, false, false, false, false};
    QVector<NPin> pins;
    QVector<NEllipse> irises;
    QVector<NTilt> tilts;
    QVector<NPath> paths;
    QVector<NEllipse> spins;
    bool centered = true;
    double focus = 100, bokeh = 0, bokehColor = 0, lightLo = 191, lightHi = 255, noise = 0;
    int noiseDist = 0;   // 0 Uniform, 1 Gaussian
    bool mono = false;
};

const char *const onKeys[ToolCount] = {"field_on", "iris_on", "tilt_on", "path_on", "spin_on"};

QVector<QVector<double>> numbers(const QString &s, int per)
{
    QVector<QVector<double>> out;
    for (const QString &item : s.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
        const QStringList parts = item.split(QLatin1Char(','));
        if (parts.size() != per) continue;
        QVector<double> v;
        bool ok = true;
        for (const QString &p : parts) { v << p.toDouble(&ok); if (!ok) break; }
        if (ok) out << v;
    }
    return out;
}

QString joinNumbers(const QVector<QVector<double>> &items)
{
    QStringList list;
    for (const QVector<double> &v : items) {
        QStringList p;
        for (double d : v) p << QString::number(d, 'g', 6);
        list << p.join(QLatin1Char(','));
    }
    return list.join(QLatin1Char(';'));
}

Gallery readGallery(const KisPropertiesConfigurationSP c)
{
    Gallery g;
    if (!c) return g;
    for (int t = 0; t < ToolCount; ++t) g.on[t] = c->getInt(onKeys[t], 0) != 0;
    for (const auto &v : numbers(c->getString("field"), 3)) g.pins << NPin{v[0], v[1], v[2]};
    for (const auto &v : numbers(c->getString("iris"), 7)) g.irises << NEllipse{v[0], v[1], v[2], v[3], v[4], v[5], v[6]};
    for (const auto &v : numbers(c->getString("tilt"), 6)) g.tilts << NTilt{v[0], v[1], v[2], v[3], v[4], v[5]};
    for (const auto &v : numbers(c->getString("spin"), 7)) g.spins << NEllipse{v[0], v[1], v[2], v[3], v[4], v[5], v[6]};
    // paths: "x,y,x,y,...:speed:taper" separated by '/'
    for (const QString &p : c->getString("path").split(QLatin1Char('/'), Qt::SkipEmptyParts)) {
        const QStringList parts = p.split(QLatin1Char(':'));
        if (parts.size() != 3) continue;
        const QStringList xy = parts[0].split(QLatin1Char(','), Qt::SkipEmptyParts);
        NPath path{{}, parts[1].toDouble(), parts[2].toDouble()};
        for (int i = 0; i + 1 < xy.size(); i += 2) path.pts << QPointF(xy[i].toDouble(), xy[i + 1].toDouble());
        if (path.pts.size() >= 2) g.paths << path;
    }
    g.centered = c->getInt("centered", 1) != 0;
    g.focus = c->getDouble("focus", 100);
    g.bokeh = c->getDouble("bokeh", 0);
    g.bokehColor = c->getDouble("bokeh_color", 0);
    g.lightLo = c->getDouble("light_lo", 191);
    g.lightHi = c->getDouble("light_hi", 255);
    g.noise = c->getDouble("noise", 0);
    g.noiseDist = c->getInt("noise_dist", 0);
    g.mono = c->getInt("noise_mono", 0) != 0;
    return g;
}

void writeGallery(const Gallery &g, KisPropertiesConfigurationSP c)
{
    for (int t = 0; t < ToolCount; ++t) c->setProperty(onKeys[t], g.on[t] ? 1 : 0);
    QVector<QVector<double>> v;
    for (const NPin &p : g.pins) v << QVector<double>{p.x, p.y, p.blur};
    c->setProperty("field", joinNumbers(v));
    v.clear();
    for (const NEllipse &e : g.irises) v << QVector<double>{e.cx, e.cy, e.rx, e.ry, e.angle, e.feather, e.amount};
    c->setProperty("iris", joinNumbers(v));
    v.clear();
    for (const NTilt &t : g.tilts) v << QVector<double>{t.cx, t.cy, t.angle, t.focus, t.fade, t.blur};
    c->setProperty("tilt", joinNumbers(v));
    v.clear();
    for (const NEllipse &e : g.spins) v << QVector<double>{e.cx, e.cy, e.rx, e.ry, e.angle, e.feather, e.amount};
    c->setProperty("spin", joinNumbers(v));
    QStringList paths;
    for (const NPath &p : g.paths) {
        QStringList xy;
        for (const QPointF &pt : p.pts) xy << QString::number(pt.x(), 'g', 6) << QString::number(pt.y(), 'g', 6);
        paths << xy.join(QLatin1Char(',')) + QLatin1Char(':') + QString::number(p.speed) + QLatin1Char(':') + QString::number(p.taper);
    }
    c->setProperty("path", paths.join(QLatin1Char('/')));
    c->setProperty("centered", g.centered ? 1 : 0);
    c->setProperty("focus", g.focus);
    c->setProperty("bokeh", g.bokeh);
    c->setProperty("bokeh_color", g.bokehColor);
    c->setProperty("light_lo", g.lightLo);
    c->setProperty("light_hi", g.lightHi);
    c->setProperty("noise", g.noise);
    c->setProperty("noise_dist", g.noiseDist);
    c->setProperty("noise_mono", g.mono ? 1 : 0);
}

NEllipse defaultIris(QPointF at) { return {at.x(), at.y(), 0.2, 0.14, 0, 0.55, 15}; }
NEllipse defaultSpin(QPointF at) { return {at.x(), at.y(), 0.15, 0.15, 0, 0.6, 15}; }
NTilt defaultTilt(QPointF at) { return {at.x(), at.y(), 0, 0.06, 0.1, 15}; }

Gallery defaultGallery(IsBlurGalleryFilter::Kind kind)
{
    Gallery g;
    const QPointF c(0.5, 0.5);
    switch (kind) {
    case IsBlurGalleryFilter::Field: g.on[TField] = true; g.pins << NPin{0.5, 0.5, 15}; break;
    case IsBlurGalleryFilter::Iris: g.on[TIris] = true; g.irises << defaultIris(c); break;
    case IsBlurGalleryFilter::TiltShift: g.on[TTilt] = true; g.tilts << defaultTilt(c); break;
    case IsBlurGalleryFilter::PathBlur: g.on[TPath] = true; g.paths << NPath{{QPointF(0.3, 0.55), QPointF(0.7, 0.45)}, 50, 0}; break;
    case IsBlurGalleryFilter::Spin: g.on[TSpin] = true; g.spins << defaultSpin(c); break;
    }
    return g;
}

// ================================================================== the gallery view

/// Layer thumbnail with the pins, ellipses, focus lines and paths to drag.
class IsGalleryView : public QWidget
{
public:
    IsGalleryView(QWidget *parent, const QImage &thumb, double aspect)
        : QWidget(parent), m_thumb(thumb), m_aspect(aspect > 0 ? aspect : 1.5)
    {
        setMinimumSize(560, 380);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        setFocusPolicy(Qt::StrongFocus);
        setMouseTracking(true);
        setToolTip(i18n("Click to add a pin. Drag pins and handles to change the blur. Delete removes the selected pin."));
    }

    Gallery g;
    Tool tool = TField;
    struct Sel { int tool = -1; int index = -1; };
    Sel sel;
    std::function<void()> changed;
    std::function<void()> selectionChanged;
    //! values for a new pin of each tool (from the panel)
    std::function<double(Tool)> newAmount;
    std::function<QPair<double, double>()> newSpeedTaper;

    void finishPath() { m_drawingPath = -1; }

protected:
    enum Handle { HNone, HCenter, HRx, HRy, HFeather, HFocus, HFade, HRotate, HPoint };

    QRectF imageRect() const
    {
        QRectF r = QRectF(rect()).adjusted(8, 8, -8, -8);
        if (r.width() / r.height() > m_aspect) {
            const double w = r.height() * m_aspect;
            r.adjust((r.width() - w) / 2, 0, -(r.width() - w) / 2, 0);
        } else {
            const double h = r.width() / m_aspect;
            r.adjust(0, (r.height() - h) / 2, 0, -(r.height() - h) / 2);
        }
        return r;
    }
    QPointF toW(double x, double y) const { const QRectF r = imageRect(); return {r.left() + x * r.width(), r.top() + y * r.height()}; }
    QPointF fromW(const QPointF &p) const
    {
        const QRectF r = imageRect();
        return {qBound(-0.5, (p.x() - r.left()) / r.width(), 1.5), qBound(-0.5, (p.y() - r.top()) / r.height(), 1.5)};
    }
    double lenW(double frac) const { return frac * imageRect().width(); }

    static QPointF rot(double deg, double x, double y)
    {
        const double a = qDegreesToRadians(deg);
        return {x * std::cos(a) - y * std::sin(a), x * std::sin(a) + y * std::cos(a)};
    }

    QVector<QPair<Handle, QPointF>> handlesOf(int t, int i) const
    {
        QVector<QPair<Handle, QPointF>> h;
        if (t == TField) {
            h << qMakePair(HCenter, toW(g.pins[i].x, g.pins[i].y));
        } else if (t == TIris || t == TSpin) {
            const NEllipse &e = t == TIris ? g.irises[i] : g.spins[i];
            const QPointF c = toW(e.cx, e.cy);
            const double rx = lenW(e.rx), ry = lenW(e.ry);
            h << qMakePair(HCenter, c) << qMakePair(HRx, c + rot(e.angle, rx, 0)) << qMakePair(HRy, c + rot(e.angle, 0, -ry))
              << qMakePair(HFeather, c + rot(e.angle, e.feather * rx * 0.7071067811865476, -e.feather * ry * 0.7071067811865476));
        } else if (t == TTilt) {
            const NTilt &tl = g.tilts[i];
            const QPointF c = toW(tl.cx, tl.cy);
            const QPointF n = rot(tl.angle, 0, 1);
            h << qMakePair(HCenter, c) << qMakePair(HFocus, c + n * lenW(tl.focus))
              << qMakePair(HFade, c + n * lenW(tl.focus + tl.fade)) << qMakePair(HRotate, c + rot(tl.angle, 60, 0));
        } else if (t == TPath) {
            for (const QPointF &p : g.paths[i].pts) h << qMakePair(HPoint, toW(p.x(), p.y()));
        }
        return h;
    }
    int countOf(int t) const
    {
        switch (t) {
        case TField: return g.pins.size();
        case TIris: return g.irises.size();
        case TTilt: return g.tilts.size();
        case TPath: return g.paths.size();
        case TSpin: return g.spins.size();
        }
        return 0;
    }

    bool hit(const QPointF &p, int &t, int &i, Handle &h, int &point) const
    {
        QVector<int> order{int(tool)};
        for (int k = 0; k < ToolCount; ++k) if (k != tool && g.on[k]) order << k;
        for (int k : order) {
            if (!g.on[k] && k != tool) continue;
            for (int n = countOf(k) - 1; n >= 0; --n) {
                const auto hs = handlesOf(k, n);
                for (int j = 0; j < hs.size(); ++j) {
                    if (QLineF(hs[j].second, p).length() <= 7.0) { t = k; i = n; h = hs[j].first; point = j; return true; }
                }
            }
        }
        return false;
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(rect(), QColor(40, 40, 40));
        const QRectF r = imageRect();
        if (!m_thumb.isNull()) p.drawImage(r, m_thumb);
        else p.fillRect(r, QColor(90, 90, 90));
        p.setRenderHint(QPainter::Antialiasing);
        p.setClipRect(r.adjusted(-1, -1, 1, 1));
        auto pen = [&](bool dashed, bool selected) {
            QPen pe(selected ? QColor(255, 255, 255) : QColor(235, 235, 235, 200), selected ? 1.6 : 1.2);
            if (dashed) pe.setStyle(Qt::DashLine);
            return pe;
        };
        auto outlined = [&](const std::function<void()> &draw, bool dashed, bool selected) {
            p.setPen(QPen(QColor(0, 0, 0, 140), selected ? 3.2 : 2.6, dashed ? Qt::DashLine : Qt::SolidLine));
            draw();
            p.setPen(pen(dashed, selected));
            draw();
        };
        for (int t = 0; t < ToolCount; ++t) {
            if (!g.on[t]) continue;
            for (int i = 0; i < countOf(t); ++i) {
                const bool s = sel.tool == t && sel.index == i;
                if (t == TIris || t == TSpin) {
                    const NEllipse &e = t == TIris ? g.irises[i] : g.spins[i];
                    const QPointF c = toW(e.cx, e.cy);
                    p.save();
                    p.translate(c);
                    p.rotate(e.angle);
                    const double rx = lenW(e.rx), ry = lenW(e.ry);
                    p.setBrush(Qt::NoBrush);
                    outlined([&] { p.drawEllipse(QPointF(), rx, ry); }, false, s);
                    outlined([&] { p.drawEllipse(QPointF(), rx * e.feather, ry * e.feather); }, true, s);
                    p.restore();
                } else if (t == TTilt) {
                    const NTilt &tl = g.tilts[i];
                    const QPointF c = toW(tl.cx, tl.cy);
                    const QPointF u = rot(tl.angle, 1, 0), n = rot(tl.angle, 0, 1);
                    const double far = width() + height();
                    for (int side = -1; side <= 1; side += 2) {
                        const QPointF f = c + n * side * lenW(tl.focus), d = c + n * side * lenW(tl.focus + tl.fade);
                        outlined([&] { p.drawLine(f - u * far, f + u * far); }, false, s);
                        outlined([&] { p.drawLine(d - u * far, d + u * far); }, true, s);
                    }
                } else if (t == TPath) {
                    const NPath &pa = g.paths[i];
                    QPolygonF poly;
                    for (const QPointF &q : pa.pts) poly << toW(q.x(), q.y());
                    outlined([&] { p.drawPolyline(poly); }, false, s);
                    if (poly.size() >= 2) {
                        const QPointF a = poly[poly.size() - 2], b = poly.last();
                        const double ang = std::atan2(b.y() - a.y(), b.x() - a.x());
                        const QPointF l = b - QPointF(std::cos(ang - 0.45), std::sin(ang - 0.45)) * 10;
                        const QPointF rr = b - QPointF(std::cos(ang + 0.45), std::sin(ang + 0.45)) * 10;
                        outlined([&] { p.drawLine(b, l); p.drawLine(b, rr); }, false, s);
                    }
                }
                // handles
                const auto hs = handlesOf(t, i);
                for (const auto &h : hs) {
                    const bool centre = h.first == HCenter;
                    if (!s && !centre && t != TPath) continue;
                    p.setPen(QPen(QColor(0, 0, 0, 160), 1.0));
                    p.setBrush(s ? QColor(255, 255, 255) : QColor(220, 220, 220));
                    const double rad = centre ? 5.5 : 3.5;
                    p.drawEllipse(h.second, rad, rad);
                    if (centre && t == TField) {   // PS pin: a ring round the dot
                        p.setBrush(Qt::NoBrush);
                        p.setPen(QPen(QColor(0, 0, 0, 140), 3));
                        p.drawEllipse(h.second, 12, 12);
                        p.setPen(QPen(QColor(240, 240, 240), 1.4));
                        p.drawEllipse(h.second, 12, 12);
                    }
                }
            }
        }
    }

    void mousePressEvent(QMouseEvent *e) override
    {
        setFocus();
        const QPointF pos = e->position();
        if (e->button() != Qt::LeftButton) return;
        int t, i, point;
        Handle h;
        if (hit(pos, t, i, h, point)) {
            m_drag = h; m_dragPoint = point;
            select(t, i);
            m_last = pos;
            return;
        }
        const QPointF n = fromW(pos);
        if (!imageRect().contains(pos)) return;
        g.on[tool] = true;
        switch (tool) {
        case TField: g.pins << NPin{n.x(), n.y(), newAmount(TField)}; break;
        case TIris: { NEllipse it = defaultIris(n); it.amount = newAmount(TIris); g.irises << it; break; }
        case TTilt: { NTilt it = defaultTilt(n); it.blur = newAmount(TTilt); g.tilts << it; break; }
        case TSpin: { NEllipse it = defaultSpin(n); it.amount = newAmount(TSpin); g.spins << it; break; }
        case TPath:
            if (m_drawingPath >= 0 && m_drawingPath < g.paths.size()) {
                g.paths[m_drawingPath].pts << n;
                select(TPath, m_drawingPath);
                m_drag = HPoint; m_dragPoint = g.paths[m_drawingPath].pts.size() - 1;
                m_last = pos;
                update();
                if (changed) changed();
                return;
            } else {
                const auto st = newSpeedTaper();
                g.paths << NPath{{n, n}, st.first, st.second};
                m_drawingPath = g.paths.size() - 1;
                select(TPath, m_drawingPath);
                m_drag = HPoint; m_dragPoint = 1;
                m_last = pos;
                update();
                return;
            }
        default: break;
        }
        select(tool, countOf(tool) - 1);
        m_drag = HCenter;
        m_last = pos;
        update();
        if (changed) changed();
    }

    void mouseMoveEvent(QMouseEvent *e) override
    {
        const QPointF pos = e->position();
        if (!(e->buttons() & Qt::LeftButton) || m_drag == HNone || sel.tool < 0) {
            int t, i, point;
            Handle h;
            setCursor(hit(pos, t, i, h, point) ? Qt::SizeAllCursor : Qt::CrossCursor);
            return;
        }
        const QPointF n = fromW(pos);
        const QPointF dn = fromW(pos) - fromW(m_last);
        m_last = pos;
        const int i = sel.index;
        const double W = imageRect().width();
        auto ellipseDrag = [&](NEllipse &el) {
            const QPointF c = toW(el.cx, el.cy);
            const QPointF v = pos - c;
            const double a = qDegreesToRadians(el.angle);
            switch (m_drag) {
            case HCenter: el.cx += dn.x(); el.cy += dn.y(); break;
            case HRx:
                el.rx = std::max(0.01, std::hypot(v.x(), v.y()) / W);
                el.angle = qRadiansToDegrees(std::atan2(v.y(), v.x()));
                break;
            case HRy: el.ry = std::max(0.01, std::abs(v.x() * std::sin(a) - v.y() * std::cos(a)) / W); break;
            case HFeather: {
                const double lx = (v.x() * std::cos(a) + v.y() * std::sin(a)) / std::max(1.0, el.rx * W);
                const double ly = (-v.x() * std::sin(a) + v.y() * std::cos(a)) / std::max(1.0, el.ry * W);
                el.feather = qBound(0.02, std::hypot(lx, ly), 0.98);
                break;
            }
            default: break;
            }
        };
        switch (sel.tool) {
        case TField: g.pins[i].x += dn.x(); g.pins[i].y += dn.y(); break;
        case TIris: ellipseDrag(g.irises[i]); break;
        case TSpin: ellipseDrag(g.spins[i]); break;
        case TTilt: {
            NTilt &t = g.tilts[i];
            const QPointF v = pos - toW(t.cx, t.cy);
            const QPointF nn = rot(t.angle, 0, 1);
            const double d = std::abs(v.x() * nn.x() + v.y() * nn.y()) / W;
            if (m_drag == HCenter) { t.cx += dn.x(); t.cy += dn.y(); }
            else if (m_drag == HFocus) t.focus = std::max(0.0, d);
            else if (m_drag == HFade) t.fade = std::max(0.002, d - t.focus);
            else if (m_drag == HRotate) t.angle = qRadiansToDegrees(std::atan2(v.y(), v.x()));
            break;
        }
        case TPath:
            if (m_dragPoint >= 0 && m_dragPoint < g.paths[i].pts.size()) g.paths[i].pts[m_dragPoint] = n;
            break;
        }
        update();
        if (changed) changed();
    }

    void mouseReleaseEvent(QMouseEvent *) override
    {
        if (m_drag != HNone && changed) changed();
        m_drag = HNone;
    }

    void mouseDoubleClickEvent(QMouseEvent *) override { finishPath(); }

    void keyPressEvent(QKeyEvent *e) override
    {
        if ((e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace) && sel.tool >= 0) {
            const int i = sel.index;
            switch (sel.tool) {
            case TField: if (i < g.pins.size()) g.pins.remove(i); break;
            case TIris: if (i < g.irises.size()) g.irises.remove(i); break;
            case TTilt: if (i < g.tilts.size()) g.tilts.remove(i); break;
            case TPath: if (i < g.paths.size()) g.paths.remove(i); break;
            case TSpin: if (i < g.spins.size()) g.spins.remove(i); break;
            }
            finishPath();
            select(-1, -1);
            update();
            if (changed) changed();
            return;
        }
        if (e->key() == Qt::Key_Escape || e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) {
            if (m_drawingPath >= 0) { finishPath(); return; }
        }
        QWidget::keyPressEvent(e);
    }

public:
    void select(int t, int i)
    {
        sel.tool = t;
        sel.index = i;
        if (!(t == TPath && i == m_drawingPath)) m_drawingPath = -1;   // picking another item ends a path being drawn
        if (selectionChanged) selectionChanged();
        update();
    }

private:
    QImage m_thumb;
    double m_aspect;
    Handle m_drag = HNone;
    int m_dragPoint = -1;
    int m_drawingPath = -1;
    QPointF m_last;
};

// ================================================================== the gallery dialog body

class IsBlurGalleryWidget : public KisConfigWidget
{
public:
    IsBlurGalleryWidget(QWidget *parent, const QString &filterId, IsBlurGalleryFilter::Kind kind, const KisPaintDeviceSP dev)
        : KisConfigWidget(parent)
        , m_filterId(filterId)
    {
        QImage thumb;
        double aspect = 1.5;
        if (dev && dev->defaultBounds()) {
            const QRect canvas = dev->defaultBounds()->bounds();
            if (!canvas.isEmpty() && canvas.width() < (1 << 20) && canvas.height() < (1 << 20)) {
                aspect = double(canvas.width()) / canvas.height();
                const QSize s = canvas.size().scaled(900, 640, Qt::KeepAspectRatio);
                thumb = const_cast<KisPaintDevice *>(dev.data())->createThumbnailUncached(s.width(), s.height(), canvas);
            }
        }

        QHBoxLayout *main = new QHBoxLayout(this);
        main->setContentsMargins(0, 0, 0, 0);
        main->setSpacing(10);

        // left: tool strip (PS options bar row) + the view
        QVBoxLayout *left = new QVBoxLayout();
        left->setSpacing(6);
        QHBoxLayout *strip = new QHBoxLayout();
        strip->setSpacing(2);
        m_toolGroup = new QButtonGroup(this);
        const QStringList names = {i18n("Field Blur"), i18n("Iris Blur"), i18n("Tilt-Shift"), i18n("Path Blur"), i18n("Spin Blur")};
        for (int t = 0; t < ToolCount; ++t) {
            QToolButton *b = new QToolButton(this);
            b->setText(names[t]);
            b->setCheckable(true);
            b->setToolTip(i18n("Click on the image to add a %1 pin", names[t]));
            m_toolGroup->addButton(b, t);
            strip->addWidget(b);
        }
        strip->addSpacing(12);
        m_focus = new IsPsValueField(i18n("Focus:"), i18n("%"), 0, 100, 0, 1.0, this);
        m_focus->setLabelWidth(44);
        m_focus->setSliderVisible(false);
        m_focus->setToolTip(i18n("How sharp the focus areas of Iris Blur and Tilt-Shift stay"));
        strip->addWidget(m_focus);
        strip->addStretch(1);
        left->addLayout(strip);
        m_view = new IsGalleryView(this, thumb, aspect);
        left->addWidget(m_view, 1);
        main->addLayout(left, 1);

        // right: Blur Tools, Effects, Noise (PS panels)
        QVBoxLayout *right = new QVBoxLayout();
        right->setSpacing(8);
        QGroupBox *tools = new QGroupBox(i18n("Blur Tools"), this);
        QVBoxLayout *tl = new QVBoxLayout(tools);
        tl->setSpacing(4);
        auto section = [&](Tool t, const QString &title) {
            QCheckBox *cb = new QCheckBox(title, tools);
            QFont f = cb->font();
            f.setBold(true);
            cb->setFont(f);
            tl->addWidget(cb);
            m_on[t] = cb;
            connect(cb, &QCheckBox::toggled, this, [this, t](bool on) {
                if (m_syncing) return;
                m_view->g.on[t] = on;
                if (on && countOf(t) == 0) addDefault(t);
                m_view->update();
                emitChanged();
            });
        };
        auto field = [&](const QString &label, const QString &unit, double min, double max, double exp, double def) {
            IsPsValueField *w = new IsPsValueField(label, unit, min, max, 0, exp, tools);
            w->setLabelWidth(80);
            w->setValue(def);
            tl->addWidget(w);
            return w;
        };
        section(TField, i18n("Field Blur"));
        m_amount[TField] = field(i18n("Blur:"), i18n("px"), 0, 500, 2.0, 15);
        section(TIris, i18n("Iris Blur"));
        m_amount[TIris] = field(i18n("Blur:"), i18n("px"), 0, 500, 2.0, 15);
        section(TTilt, i18n("Tilt-Shift"));
        m_amount[TTilt] = field(i18n("Blur:"), i18n("px"), 0, 500, 2.0, 15);
        section(TPath, i18n("Path Blur"));
        m_amount[TPath] = nullptr;
        m_speed = field(i18n("Speed:"), i18n("%"), 0, 500, 1.0, 50);
        m_taper = field(i18n("Taper:"), i18n("%"), 0, 100, 1.0, 0);
        m_centered = new QCheckBox(i18n("Centered Blur"), tools);
        m_centered->setChecked(true);
        tl->addWidget(m_centered);
        section(TSpin, i18n("Spin Blur"));
        m_amount[TSpin] = field(i18n("Blur Angle:"), QStringLiteral("°"), 0, 360, 1.0, 15);
        right->addWidget(tools);

        QGroupBox *fx = new QGroupBox(i18n("Effects"), this);
        QVBoxLayout *fl = new QVBoxLayout(fx);
        fl->setSpacing(4);
        auto fxField = [&](QWidget *box, QVBoxLayout *l, const QString &label, const QString &unit, double min, double max, double def) {
            IsPsValueField *w = new IsPsValueField(label, unit, min, max, 0, 1.0, box);
            w->setLabelWidth(80);
            w->setValue(def);
            l->addWidget(w);
            return w;
        };
        m_bokeh = fxField(fx, fl, i18n("Light Bokeh:"), i18n("%"), 0, 100, 0);
        m_bokehColor = fxField(fx, fl, i18n("Bokeh Color:"), i18n("%"), 0, 100, 0);
        fl->addWidget(new QLabel(i18n("Light Range:"), fx));
        m_lightLo = fxField(fx, fl, QString(), QString(), 0, 255, 191);
        m_lightHi = fxField(fx, fl, QString(), QString(), 0, 255, 255);
        m_lightLo->setToolTip(i18n("Darkest light that gets bokeh"));
        m_lightHi->setToolTip(i18n("Brightest light that gets bokeh"));
        right->addWidget(fx);

        QGroupBox *nz = new QGroupBox(i18n("Noise"), this);
        QVBoxLayout *nl = new QVBoxLayout(nz);
        nl->setSpacing(4);
        m_noise = fxField(nz, nl, i18n("Amount:"), i18n("%"), 0, 100, 0);
        QHBoxLayout *dist = new QHBoxLayout();
        m_uniform = new QRadioButton(i18n("Uniform"), nz);
        m_gaussian = new QRadioButton(i18n("Gaussian"), nz);
        m_uniform->setChecked(true);
        dist->addWidget(m_uniform);
        dist->addWidget(m_gaussian);
        dist->addStretch(1);
        nl->addLayout(dist);
        m_mono = new QCheckBox(i18n("Monochromatic"), nz);
        nl->addWidget(m_mono);
        right->addWidget(nz);
        right->addStretch(1);
        main->addLayout(right, 0);

        // PS puts "Remove all pins" in the options bar; the shell moves it to the button column
        QPushButton *removeAll = new QPushButton(i18n("Remove All Pins"), this);
        removeAll->setProperty("imagestudioDialogButton", true);
        right->addWidget(removeAll);
        connect(removeAll, &QPushButton::clicked, this, [this]() {
            Gallery &g = m_view->g;
            g.pins.clear(); g.irises.clear(); g.tilts.clear(); g.paths.clear(); g.spins.clear();
            m_view->finishPath();
            m_view->select(-1, -1);
            emitChanged();
        });

        // wiring
        m_view->newAmount = [this](Tool t) { return m_amount[t] ? m_amount[t]->value() : 15.0; };
        m_view->newSpeedTaper = [this]() { return qMakePair(m_speed->value(), m_taper->value()); };
        m_view->changed = [this]() { syncChecks(); emitChanged(); };
        m_view->selectionChanged = [this]() { loadSelection(); };
        connect(m_toolGroup, &QButtonGroup::idClicked, this, [this](int t) {
            m_view->tool = Tool(t);
            m_view->finishPath();
        });
        for (int t = 0; t < ToolCount; ++t) {
            if (!m_amount[t]) continue;
            connect(m_amount[t], &IsPsValueField::valueChanged, this, [this, t](double v) {
                if (m_syncing) return;
                Gallery &g = m_view->g;
                const auto &s = m_view->sel;
                // the selected pin of that tool, else every pin of it
                auto apply = [&](auto &list, auto setter) {
                    if (s.tool == t && s.index >= 0 && s.index < list.size()) setter(list[s.index]);
                    else for (auto &it : list) setter(it);
                };
                switch (t) {
                case TField: apply(g.pins, [v](NPin &p) { p.blur = v; }); break;
                case TIris: apply(g.irises, [v](NEllipse &e) { e.amount = v; }); break;
                case TTilt: apply(g.tilts, [v](NTilt &e) { e.blur = v; }); break;
                case TSpin: apply(g.spins, [v](NEllipse &e) { e.amount = v; }); break;
                default: break;
                }
                emitChanged();
            });
        }
        auto pathValues = [this]() {
            if (m_syncing) return;
            Gallery &g = m_view->g;
            const auto &s = m_view->sel;
            for (int i = 0; i < g.paths.size(); ++i) {
                if (s.tool == TPath && s.index >= 0 && s.index != i) continue;
                g.paths[i].speed = m_speed->value();
                g.paths[i].taper = m_taper->value();
            }
            emitChanged();
        };
        connect(m_speed, &IsPsValueField::valueChanged, this, pathValues);
        connect(m_taper, &IsPsValueField::valueChanged, this, pathValues);
        auto globals = [this]() {
            if (m_syncing) return;
            Gallery &g = m_view->g;
            g.centered = m_centered->isChecked();
            g.focus = m_focus->value();
            g.bokeh = m_bokeh->value();
            g.bokehColor = m_bokehColor->value();
            g.lightLo = m_lightLo->value();
            g.lightHi = std::max(m_lightLo->value(), m_lightHi->value());
            g.noise = m_noise->value();
            g.noiseDist = m_gaussian->isChecked() ? 1 : 0;
            g.mono = m_mono->isChecked();
            emitChanged();
        };
        for (IsPsValueField *f : {m_focus, m_bokeh, m_bokehColor, m_lightLo, m_lightHi, m_noise})
            connect(f, &IsPsValueField::valueChanged, this, globals);
        connect(m_centered, &QCheckBox::toggled, this, globals);
        connect(m_gaussian, &QRadioButton::toggled, this, globals);
        connect(m_mono, &QCheckBox::toggled, this, globals);

        const Tool start = Tool(int(kind));
        m_view->tool = start;
        if (m_toolGroup->button(start)) m_toolGroup->button(start)->setChecked(true);
        m_view->g = defaultGallery(kind);
        syncAll();
    }

    void setConfiguration(const KisPropertiesConfigurationSP config) override
    {
        const Gallery g = readGallery(config);
        bool any = false;
        for (bool b : g.on) any = any || b;
        if (any) m_view->g = g;
        m_view->select(-1, -1);
        syncAll();
    }

    KisPropertiesConfigurationSP configuration() const override
    {
        KisFilterConfigurationSP config = new KisFilterConfiguration(m_filterId, 1, KisGlobalResourcesInterface::instance());
        writeGallery(m_view->g, config);
        return config;
    }

private:
    int countOf(Tool t) const
    {
        const Gallery &g = m_view->g;
        switch (t) {
        case TField: return g.pins.size();
        case TIris: return g.irises.size();
        case TTilt: return g.tilts.size();
        case TPath: return g.paths.size();
        case TSpin: return g.spins.size();
        default: return 0;
        }
    }

    void addDefault(Tool t)
    {
        Gallery &g = m_view->g;
        const QPointF c(0.5, 0.5);
        switch (t) {
        case TField: g.pins << NPin{0.5, 0.5, m_amount[TField]->value()}; break;
        case TIris: { NEllipse e = defaultIris(c); e.amount = m_amount[TIris]->value(); g.irises << e; break; }
        case TTilt: { NTilt e = defaultTilt(c); e.blur = m_amount[TTilt]->value(); g.tilts << e; break; }
        case TPath: g.paths << NPath{{QPointF(0.3, 0.55), QPointF(0.7, 0.45)}, m_speed->value(), m_taper->value()}; break;
        case TSpin: { NEllipse e = defaultSpin(c); e.amount = m_amount[TSpin]->value(); g.spins << e; break; }
        default: break;
        }
    }

    void syncChecks()
    {
        m_syncing = true;
        for (int t = 0; t < ToolCount; ++t) m_on[t]->setChecked(m_view->g.on[t]);
        m_syncing = false;
    }

    void syncAll()
    {
        const Gallery &g = m_view->g;
        m_syncing = true;
        for (int t = 0; t < ToolCount; ++t) m_on[t]->setChecked(g.on[t]);
        if (!g.pins.isEmpty()) m_amount[TField]->setValue(g.pins.first().blur);
        if (!g.irises.isEmpty()) m_amount[TIris]->setValue(g.irises.first().amount);
        if (!g.tilts.isEmpty()) m_amount[TTilt]->setValue(g.tilts.first().blur);
        if (!g.spins.isEmpty()) m_amount[TSpin]->setValue(g.spins.first().amount);
        if (!g.paths.isEmpty()) { m_speed->setValue(g.paths.first().speed); m_taper->setValue(g.paths.first().taper); }
        m_centered->setChecked(g.centered);
        m_focus->setValue(g.focus);
        m_bokeh->setValue(g.bokeh);
        m_bokehColor->setValue(g.bokehColor);
        m_lightLo->setValue(g.lightLo);
        m_lightHi->setValue(g.lightHi);
        m_noise->setValue(g.noise);
        (g.noiseDist == 1 ? m_gaussian : m_uniform)->setChecked(true);
        m_mono->setChecked(g.mono);
        m_syncing = false;
        m_view->update();
    }

    void loadSelection()
    {
        const Gallery &g = m_view->g;
        const auto &s = m_view->sel;
        if (s.tool < 0) return;
        m_syncing = true;
        const int i = s.index;
        switch (s.tool) {
        case TField: if (i < g.pins.size()) m_amount[TField]->setValue(g.pins[i].blur); break;
        case TIris: if (i < g.irises.size()) m_amount[TIris]->setValue(g.irises[i].amount); break;
        case TTilt: if (i < g.tilts.size()) m_amount[TTilt]->setValue(g.tilts[i].blur); break;
        case TSpin: if (i < g.spins.size()) m_amount[TSpin]->setValue(g.spins[i].amount); break;
        case TPath: if (i < g.paths.size()) { m_speed->setValue(g.paths[i].speed); m_taper->setValue(g.paths[i].taper); } break;
        }
        m_syncing = false;
        // picking a pin of another blur makes that blur the one new clicks add
        if (s.tool != m_view->tool && m_toolGroup->button(s.tool)) {
            m_view->tool = Tool(s.tool);
            m_toolGroup->button(s.tool)->setChecked(true);
        }
    }

    void emitChanged()
    {
        m_view->update();
        Q_EMIT sigConfigurationItemChanged();
    }

    QString m_filterId;
    IsGalleryView *m_view = nullptr;
    QButtonGroup *m_toolGroup = nullptr;
    QCheckBox *m_on[ToolCount] = {};
    IsPsValueField *m_amount[ToolCount] = {};
    IsPsValueField *m_speed = nullptr;
    IsPsValueField *m_taper = nullptr;
    QCheckBox *m_centered = nullptr;
    IsPsValueField *m_focus = nullptr;
    IsPsValueField *m_bokeh = nullptr;
    IsPsValueField *m_bokehColor = nullptr;
    IsPsValueField *m_lightLo = nullptr;
    IsPsValueField *m_lightHi = nullptr;
    IsPsValueField *m_noise = nullptr;
    QRadioButton *m_uniform = nullptr;
    QRadioButton *m_gaussian = nullptr;
    QCheckBox *m_mono = nullptr;
    bool m_syncing = false;
};

QString galleryEntry(IsBlurGalleryFilter::Kind k)
{
    switch (k) {
    case IsBlurGalleryFilter::Field: return i18n("&Field Blur...");
    case IsBlurGalleryFilter::Iris: return i18n("&Iris Blur...");
    case IsBlurGalleryFilter::TiltShift: return i18n("&Tilt-Shift...");
    case IsBlurGalleryFilter::PathBlur: return i18n("&Path Blur...");
    case IsBlurGalleryFilter::Spin: return i18n("&Spin Blur...");
    }
    return QString();
}

} // namespace

// ================================================================== filter

KoID IsBlurGalleryFilter::idFor(Kind kind)
{
    switch (kind) {
    case Field: return KoID("is_field_blur", i18n("Field Blur"));
    case Iris: return KoID("is_iris_blur", i18n("Iris Blur"));
    case TiltShift: return KoID("is_tilt_shift", i18n("Tilt-Shift"));
    case PathBlur: return KoID("is_path_blur", i18n("Path Blur"));
    case Spin: return KoID("is_spin_blur", i18n("Spin Blur"));
    }
    return KoID();
}

QList<IsBlurGalleryFilter::Kind> IsBlurGalleryFilter::all()
{
    return {Field, Iris, TiltShift, PathBlur, Spin};
}

IsBlurGalleryFilter::IsBlurGalleryFilter(Kind kind)
    : IsPlaneFilter(idFor(kind), FiltersCategoryBlurId, galleryEntry(kind))
    , m_kind(kind)
{
    // pins are relative to the whole canvas and blurs reach far: one job,
    // split over the cores inside the engine
    setSupportsThreading(false);
}

KisFilterConfigurationSP IsBlurGalleryFilter::defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const
{
    KisFilterConfigurationSP c = factoryConfiguration(resourcesInterface);
    writeGallery(defaultGallery(m_kind), c);
    return c;
}

KisConfigWidget *IsBlurGalleryFilter::createConfigurationWidget(QWidget *parent, const KisPaintDeviceSP dev, bool) const
{
    return new IsBlurGalleryWidget(parent, id(), m_kind, dev);
}

QRect IsBlurGalleryFilter::inputRect(const QRect &applyRect, const QRect &canvas, const KisFilterConfigurationSP, int) const
{
    return canvas.isEmpty() ? applyRect.adjusted(-256, -256, 256, 256) : (canvas | applyRect);
}

void IsBlurGalleryFilter::run(const Planes &in, Planes &out, int, const KisFilterConfigurationSP config) const
{
    const RunContext &ctx = context();
    const QRect canvas = !ctx.canvas.isEmpty() ? ctx.canvas : QRect(in.ox, in.oy, in.w, in.h);
    const Gallery g = readGallery(config);
    const double W = canvas.width(), H = canvas.height();
    KisLodTransformScalar lod(ctx.lod);
    auto px = [&](double v) { return lod.scale(v); };
    auto X = [&](double nx) { return canvas.x() + nx * W; };
    auto Y = [&](double ny) { return canvas.y() + ny * H; };

    IsGallery::Params p;
    if (g.on[TField]) for (const NPin &q : g.pins) p.pins.push_back({X(q.x), Y(q.y), px(q.blur)});
    if (g.on[TIris]) for (const NEllipse &e : g.irises) p.irises.push_back({X(e.cx), Y(e.cy), e.rx * W, e.ry * W, e.angle, e.feather, px(e.amount)});
    if (g.on[TTilt]) for (const NTilt &t : g.tilts) p.tilts.push_back({X(t.cx), Y(t.cy), t.angle, t.focus * W, t.fade * W, px(t.blur)});
    if (g.on[TSpin]) for (const NEllipse &e : g.spins) p.spins.push_back({X(e.cx), Y(e.cy), e.rx * W, e.ry * W, e.angle, e.feather, e.amount});
    if (g.on[TPath]) {
        for (const NPath &pa : g.paths) {
            IsGallery::Path path;
            for (const QPointF &q : pa.pts) path.pts.emplace_back(X(q.x()), Y(q.y()));
            path.speed = pa.speed / 100.0;
            path.taper = pa.taper / 100.0;
            p.paths.push_back(std::move(path));
        }
    }
    p.centered = g.centered;
    p.focus = qBound(0.0, g.focus / 100.0, 1.0);
    p.bokeh = qBound(0.0, g.bokeh / 100.0, 1.0);
    p.bokehColor = qBound(0.0, g.bokehColor / 100.0, 1.0);
    p.lightLo = qBound(0.0, g.lightLo / 255.0, 1.0);
    p.lightHi = qBound(p.lightLo, g.lightHi / 255.0, 1.0);
    p.noise = qBound(0.0, g.noise / 100.0, 1.0);
    p.gaussianNoise = g.noiseDist == 1;
    p.monoNoise = g.mono;
    p.seed = quint32(config ? config->getInt("is_seed", 1) : 1);
    p.diag = std::hypot(W, H);

    const bool nothing = p.pins.empty() && p.irises.empty() && p.tilts.empty() && p.spins.empty() && p.paths.empty();
    if (nothing) {
        for (int y = 0; y < out.h; ++y) {
            const int sy = y + out.oy - in.oy;
            for (int c = 0; c < 4; ++c)
                std::copy_n(&in.c[c][size_t(sy) * in.w + (out.ox - in.ox)], out.w, &out.c[c][size_t(y) * out.w]);
        }
        return;
    }
    IsGallery::render(in, out, p);
}
