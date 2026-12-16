/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisPaintSymmetry.h"

#include <QLineF>
#include <QStringList>
#include <QtMath>

namespace {

// canonical sizes, in units of the base radius (half the canvas's short side)
const qreal CircleRadius = 0.6;
const qreal WavyAmplitude = 0.06;
const qreal WavyLength = 0.8;
const qreal SpiralTurns = 4.0;
const qreal SpiralEnd = 1.45;      // reaches past a square canvas's corners
const qreal LineReach = 4.0;       // lines cross the canvas whatever the placement

struct KindInfo {
    KisPaintSymmetry::Kind kind;
    const char *id;
    const char *menu;
    const char *icon;
};

const KindInfo Kinds[] = {
    {KisPaintSymmetry::Off, "Off", "Symmetry Off", "symmetry_off"},
    {KisPaintSymmetry::Vertical, "Vertical", "Vertical", "symmetry_vertical"},
    {KisPaintSymmetry::Horizontal, "Horizontal", "Horizontal", "symmetry_horizontal"},
    {KisPaintSymmetry::DualAxis, "DualAxis", "Dual Axis", "symmetry_dual_axis"},
    {KisPaintSymmetry::Diagonal, "Diagonal", "Diagonal", "symmetry_diagonal"},
    {KisPaintSymmetry::Wavy, "Wavy", "Wavy", "symmetry_wavy"},
    {KisPaintSymmetry::Circle, "Circle", "Circle", "symmetry_circle"},
    {KisPaintSymmetry::Spiral, "Spiral", "Spiral", "symmetry_spiral"},
    {KisPaintSymmetry::ParallelLines, "ParallelLines", "Parallel Lines", "symmetry_parallel"},
    {KisPaintSymmetry::Radial, "Radial", "Radial", "symmetry_radial"},
    {KisPaintSymmetry::Mandala, "Mandala", "Mandala", "symmetry_mandala"},
    {KisPaintSymmetry::CustomPath, "Path", "Selected Path", "symmetry_path"},
};

const KindInfo &info(KisPaintSymmetry::Kind kind)
{
    for (const KindInfo &k : Kinds) {
        if (k.kind == kind) return k;
    }
    return Kinds[0];
}

QTransform reflectX() { return QTransform(-1, 0, 0, 1, 0, 0); }
QTransform reflectY() { return QTransform(1, 0, 0, -1, 0, 0); }

QString pathToString(const QPainterPath &path)
{
    QStringList out;
    for (int i = 0; i < path.elementCount(); ++i) {
        const QPainterPath::Element e = path.elementAt(i);
        const QString xy = QString::number(e.x, 'g', 17) + QLatin1Char(' ') + QString::number(e.y, 'g', 17);
        switch (e.type) {
        case QPainterPath::MoveToElement: out << QStringLiteral("M ") + xy; break;
        case QPainterPath::LineToElement: out << QStringLiteral("L ") + xy; break;
        case QPainterPath::CurveToElement: out << QStringLiteral("C ") + xy; break;
        case QPainterPath::CurveToDataElement: out << xy; break;
        }
    }
    return out.join(QLatin1Char(' '));
}

QPainterPath pathFromString(const QString &text)
{
    QPainterPath path;
    const QStringList t = text.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    auto num = [&t](int i) { return i < t.size() ? t[i].toDouble() : 0.0; };
    for (int i = 0; i < t.size();) {
        if (t[i] == QLatin1String("M")) { path.moveTo(num(i + 1), num(i + 2)); i += 3; }
        else if (t[i] == QLatin1String("L")) { path.lineTo(num(i + 1), num(i + 2)); i += 3; }
        else if (t[i] == QLatin1String("C")) {
            path.cubicTo(num(i + 1), num(i + 2), num(i + 3), num(i + 4), num(i + 5), num(i + 6));
            i += 7;
        } else {
            ++i;
        }
    }
    return path;
}

} // namespace

QString KisPaintSymmetry::kindName(Kind kind)
{
    if (kind == CustomPath) return QStringLiteral("Path Symmetry");
    return QString::fromLatin1(info(kind).menu) + QStringLiteral(" Symmetry");
}

QString KisPaintSymmetry::menuName(Kind kind)
{
    return QString::fromLatin1(info(kind).menu);
}

QString KisPaintSymmetry::iconName(Kind kind)
{
    return QString::fromLatin1(info(kind).icon);
}

KisPaintSymmetry KisPaintSymmetry::preset(Kind kind, const QSizeF &canvas, int segments)
{
    KisPaintSymmetry s;
    s.m_kind = kind;
    s.m_canvas = canvas;
    s.m_center = QPointF(canvas.width() / 2.0, canvas.height() / 2.0);
    s.m_segments = qBound(2, segments, kind == Mandala ? 10 : 12);
    if (kind == Diagonal) {
        // corner to corner, bottom left to top right, like Photoshop's
        s.m_angle = -qRadiansToDegrees(std::atan2(canvas.height(), canvas.width()));
    }
    s.rebuildCurve();
    return s;
}

namespace {

/// The path's components (subpaths, split at each move), in drawing order
QVector<QPainterPath> subpaths(const QPainterPath &path)
{
    QVector<QPainterPath> out;
    for (int i = 0; i < path.elementCount(); ++i) {
        const QPainterPath::Element e = path.elementAt(i);
        if (e.type == QPainterPath::MoveToElement || out.isEmpty()) {
            out << QPainterPath();
            out.last().moveTo(e.x, e.y);
            if (e.type == QPainterPath::MoveToElement) continue;
        }
        if (e.type == QPainterPath::LineToElement) {
            out.last().lineTo(e.x, e.y);
        } else if (e.type == QPainterPath::CurveToElement && i + 2 < path.elementCount()) {
            const QPainterPath::Element c2 = path.elementAt(i + 1);
            const QPainterPath::Element end = path.elementAt(i + 2);
            out.last().cubicTo(e.x, e.y, c2.x, c2.y, end.x, end.y);
            i += 2;
        }
    }
    return out;
}

} // namespace

KisPaintSymmetry KisPaintSymmetry::fromPath(const QPainterPath &path, const QSizeF &canvas,
                                            const QVector<int> &components)
{
    KisPaintSymmetry s;
    s.m_kind = CustomPath;
    s.m_canvas = canvas;
    s.m_customPath = path;
    const int count = subpaths(path).size();
    for (int c : components) {
        if (c >= 0 && c < count && !s.m_components.contains(c)) s.m_components << c;
    }
    s.m_center = s.guide().boundingRect().center();
    s.rebuildCurve();
    return s;
}

void KisPaintSymmetry::lockToComponentNear(const QPointF &strokeStart)
{
    m_lockedComponent = -1;
    if (m_kind != CustomPath || m_curve.size() < 2) return;
    QPointF q, t;
    int which = -1;
    if (nearestOnCurve(strokeStart, &q, &t, &which)) m_lockedComponent = which;
}

qreal KisPaintSymmetry::baseRadius() const
{
    return 0.5 * qMin(m_canvas.width(), m_canvas.height());
}

void KisPaintSymmetry::setPlacement(const QPointF &center, qreal angleDegrees, qreal scale)
{
    if (m_kind == CustomPath) {
        QTransform t;
        t.translate(center.x(), center.y());
        t.rotate(angleDegrees - m_angle);
        t.scale(scale / m_scale, scale / m_scale);
        t.translate(-m_center.x(), -m_center.y());
        m_customPath = t.map(m_customPath);
    }
    m_center = center;
    m_angle = angleDegrees;
    m_scale = qMax(0.01, scale);
    rebuildCurve();
}

QTransform KisPaintSymmetry::placement() const
{
    const qreal unit = baseRadius() * m_scale;
    QTransform t;
    t.translate(m_center.x(), m_center.y());
    t.rotate(m_angle);
    t.scale(unit, unit);
    return t;
}

void KisPaintSymmetry::transformBy(const QTransform &t)
{
    // decompose the similarity: where the pivot goes, how a unit x vector turns and grows
    const QPointF c = t.map(m_center);
    const QLineF unit = t.map(QLineF(m_center, m_center + QPointF(1, 0)));
    const qreal angle = m_angle - unit.angle(); // QLineF angles are counter-clockwise
    setPlacement(c, angle, m_scale * unit.length());
}

QPointF KisPaintSymmetry::pivot() const
{
    return m_center;
}

QPolygonF KisPaintSymmetry::frame() const
{
    if (m_kind == CustomPath) {
        return QPolygonF(guide().boundingRect());
    }
    const qreal r = (m_kind == Circle) ? CircleRadius : 1.0;
    return placement().map(QPolygonF(QRectF(-r, -r, 2 * r, 2 * r)));
}

void KisPaintSymmetry::rebuildCurve()
{
    m_curve.clear();
    m_lockedComponent = -1;
    if (m_kind == CustomPath) {
        // one polygon per component, so a component maps to one entry
        const QVector<QPainterPath> parts = subpaths(m_customPath);
        for (int i = 0; i < parts.size(); ++i) {
            if (!m_components.isEmpty() && !m_components.contains(i)) continue;
            QPolygonF poly;
            for (const QPolygonF &p : parts[i].toSubpathPolygons()) poly += p;
            if (poly.size() >= 2) m_curve << poly;
        }
    }
}

QPainterPath KisPaintSymmetry::guide() const
{
    QPainterPath g;
    const qreal L = LineReach * qMax(m_canvas.width(), m_canvas.height()) / qMax(1.0, baseRadius() * m_scale);

    auto line = [&g](qreal x1, qreal y1, qreal x2, qreal y2) { g.moveTo(x1, y1); g.lineTo(x2, y2); };

    switch (m_kind) {
    case Off:
        return g;
    case CustomPath: {
        if (m_components.isEmpty()) return m_customPath;
        const QVector<QPainterPath> parts = subpaths(m_customPath);
        QPainterPath used;
        for (int c : m_components) {
            if (c >= 0 && c < parts.size()) used.addPath(parts[c]);
        }
        return used;
    }
    case Vertical:
        line(0, -L, 0, L);
        break;
    case Horizontal:
    case Diagonal:
        line(-L, 0, L, 0);
        break;
    case DualAxis:
        line(0, -L, 0, L);
        line(-L, 0, L, 0);
        break;
    case ParallelLines: {
        const qreal d = (m_canvas.width() / 6.0) / baseRadius();
        line(-d, -L, -d, L);
        line(d, -L, d, L);
        break;
    }
    case Radial:
    case Mandala:
        for (int k = 0; k < m_segments; ++k) {
            const qreal a = 2 * M_PI * k / m_segments - M_PI / 2;
            line(0, 0, L * std::cos(a), L * std::sin(a));
        }
        break;
    case Circle:
        g.addEllipse(QPointF(), CircleRadius, CircleRadius);
        break;
    case Wavy: {
        const int n = qMin(20000, int(2 * L / 0.01));
        for (int i = 0; i <= n; ++i) {
            const qreal y = -L + 2 * L * i / n;
            const qreal x = WavyAmplitude * std::sin(2 * M_PI * y / WavyLength);
            if (i == 0) g.moveTo(x, y); else g.lineTo(x, y);
        }
        break;
    }
    case Spiral: {
        const qreal b = SpiralEnd / (SpiralTurns * 2 * M_PI);
        const int n = 720;
        for (int i = 0; i <= n; ++i) {
            const qreal th = SpiralTurns * 2 * M_PI * i / n;
            const QPointF p(b * th * std::cos(th), b * th * std::sin(th));
            if (i == 0) g.moveTo(p); else g.lineTo(p);
        }
        break;
    }
    }
    return placement().map(g);
}

QPainterPath KisPaintSymmetry::clippedGuide(const QRectF &rect) const
{
    if (m_kind == Circle || m_kind == CustomPath) return guide();

    // Liang-Barsky for every segment, joining the pieces that stay inside
    auto clip = [&rect](QPointF a, QPointF b, QPointF *ca, QPointF *cb) -> bool {
        qreal t0 = 0, t1 = 1;
        const qreal dx = b.x() - a.x(), dy = b.y() - a.y();
        const qreal p[4] = {-dx, dx, -dy, dy};
        const qreal q[4] = {a.x() - rect.left(), rect.right() - a.x(), a.y() - rect.top(), rect.bottom() - a.y()};
        for (int i = 0; i < 4; ++i) {
            if (qFuzzyIsNull(p[i])) {
                if (q[i] < 0) return false;
                continue;
            }
            const qreal r = q[i] / p[i];
            if (p[i] < 0) { if (r > t1) return false; if (r > t0) t0 = r; }
            else { if (r < t0) return false; if (r < t1) t1 = r; }
        }
        *ca = a + t0 * (b - a);
        *cb = a + t1 * (b - a);
        return true;
    };

    QPainterPath out;
    for (const QPolygonF &poly : guide().toSubpathPolygons()) {
        bool open = false;
        for (int i = 0; i + 1 < poly.size(); ++i) {
            QPointF a, b;
            if (!clip(poly[i], poly[i + 1], &a, &b)) { open = false; continue; }
            if (!open || out.currentPosition() != a) out.moveTo(a);
            out.lineTo(b);
            // a cut end starts a new piece
            open = (b == poly[i + 1]);
        }
    }
    return out;
}

int KisPaintSymmetry::copyCount() const
{
    switch (m_kind) {
    case Off: return 0;
    case DualAxis: return 3;
    case ParallelLines: return 2;
    case Radial: return m_segments - 1;
    case Mandala: return 2 * m_segments - 1;
    default: return 1;
    }
}

bool KisPaintSymmetry::isAffine() const
{
    switch (m_kind) {
    case Vertical: case Horizontal: case DualAxis: case Diagonal:
    case ParallelLines: case Radial: case Mandala:
        return true;
    default:
        return false;
    }
}

QVector<QTransform> KisPaintSymmetry::transforms() const
{
    QVector<QTransform> canonical;
    switch (m_kind) {
    case Vertical:
        canonical << reflectX();
        break;
    case Horizontal:
    case Diagonal:
        canonical << reflectY();
        break;
    case DualAxis:
        canonical << reflectX() << reflectY() << QTransform(-1, 0, 0, -1, 0, 0);
        break;
    case ParallelLines: {
        const qreal d = (m_canvas.width() / 6.0) / baseRadius();
        canonical << QTransform(-1, 0, 0, 1, -2 * d, 0) << QTransform(-1, 0, 0, 1, 2 * d, 0);
        break;
    }
    case Radial:
    case Mandala:
        for (int k = 1; k < m_segments; ++k) {
            canonical << QTransform().rotate(360.0 * k / m_segments);
        }
        if (m_kind == Mandala) {
            // the mirror of each segment, across the spoke pointing up
            for (int k = 0; k < m_segments; ++k) {
                canonical << reflectX() * QTransform().rotate(360.0 * k / m_segments);
            }
        }
        break;
    default:
        return {};
    }

    const QTransform P = placement();
    const QTransform Pi = P.inverted();
    QVector<QTransform> result;
    for (const QTransform &c : canonical) {
        result << Pi * c * P;   // QTransform composes left to right
    }
    return result;
}

bool KisPaintSymmetry::nearestOnCurve(const QPointF &p, QPointF *q, QPointF *tangent, int *component) const
{
    qreal best = std::numeric_limits<qreal>::max();
    bool found = false;
    for (int ci = 0; ci < m_curve.size(); ++ci) {
        if (m_lockedComponent >= 0 && ci != m_lockedComponent) continue;
        const QPolygonF &poly = m_curve[ci];
        const int n = poly.size();
        const bool closed = n > 2 && poly.first() == poly.last();
        for (int i = 0; i + 1 < n; ++i) {
            const QPointF a = poly[i];
            const QPointF d = poly[i + 1] - a;
            const qreal len2 = QPointF::dotProduct(d, d);
            if (len2 <= 1e-12) continue;
            qreal t = QPointF::dotProduct(p - a, d) / len2;
            // an open path's ends carry on as straight lines, so the mirror
            // reaches the whole canvas instead of pivoting around an end point
            const qreal lo = (!closed && i == 0) ? -1e9 : 0.0;
            const qreal hi = (!closed && i + 2 == n) ? 1e9 : 1.0;
            t = qBound(lo, t, hi);
            const QPointF c = a + t * d;
            const QPointF e = p - c;
            const qreal dist = QPointF::dotProduct(e, e);
            if (dist < best) {
                best = dist;
                *q = c;
                *tangent = d / std::sqrt(len2);
                if (component) *component = ci;
                found = true;
            }
        }
    }
    return found;
}

bool KisPaintSymmetry::map(int copy, const QPointF &p, QPointF *out, QTransform *local) const
{
    if (copy < 0 || copy >= copyCount()) return false;

    if (isAffine()) {
        const QTransform t = transforms().value(copy);
        *out = t.map(p);
        if (local) *local = t;
        return true;
    }

    auto mapOne = [this](const QPointF &pt, QPointF *res) -> bool {
        const QTransform P = placement();
        const QTransform Pi = P.inverted();
        switch (m_kind) {
        case Circle: {
            const QPointF c = Pi.map(pt);
            const qreal r = std::hypot(c.x(), c.y());
            const qreal r2 = 2 * CircleRadius - r;
            if (r2 <= 1e-6 || r <= 1e-9) return false;
            *res = P.map(c * (r2 / r));
            return true;
        }
        case Wavy: {
            // like Vertical, but across a wavy line
            const QPointF c = Pi.map(pt);
            const qreal axis = WavyAmplitude * std::sin(2 * M_PI * c.y() / WavyLength);
            *res = P.map(QPointF(2 * axis - c.x(), c.y()));
            return true;
        }
        case Spiral: {
            // across the nearest arm, along the ray from the center
            const QPointF c = Pi.map(pt);
            const qreal r = std::hypot(c.x(), c.y());
            if (r <= 1e-9) return false;
            qreal th = std::atan2(c.y(), c.x());
            if (th < 0) th += 2 * M_PI;
            const qreal b = SpiralEnd / (SpiralTurns * 2 * M_PI);
            const qreal pitch = 2 * M_PI * b;
            const qreal k = std::round((r - b * th) / pitch);
            const qreal arm = b * th + qMax<qreal>(0.0, k) * pitch;
            const qreal r2 = 2 * arm - r;
            if (r2 <= 1e-6) return false;
            *res = P.map(c * (r2 / r));
            return true;
        }
        case CustomPath: {
            QPointF q, tangent;
            if (!nearestOnCurve(pt, &q, &tangent)) return false;
            *res = 2 * q - pt;
            return true;
        }
        default:
            return false;
        }
    };

    if (!mapOne(p, out)) return false;

    if (local) {
        // the mirror's affine form near p, from finite differences
        const qreal h = 0.5;
        QPointF px, py;
        if (!mapOne(p + QPointF(h, 0), &px) || !mapOne(p + QPointF(0, h), &py)) {
            *local = QTransform(-1, 0, 0, 1, 0, 0);
        } else {
            const QPointF jx = (px - *out) / h;
            const QPointF jy = (py - *out) / h;
            *local = QTransform(jx.x(), jx.y(), jy.x(), jy.y(),
                                out->x() - jx.x() * p.x() - jy.x() * p.y(),
                                out->y() - jx.y() * p.x() - jy.y() * p.y());
        }
    }
    return true;
}

QVector<QPolygonF> KisPaintSymmetry::mapPolyline(int copy, const QPolygonF &stroke, qreal step) const
{
    QVector<QPolygonF> pieces;
    QPolygonF current;
    QPointF lastIn, lastOut;
    bool haveLast = false;

    auto push = [&](const QPointF &in) {
        QPointF o;
        if (!map(copy, in, &o)) {
            if (current.size() > 0) pieces << current;
            current.clear();
            haveLast = false;
            return;
        }
        if (haveLast) {
            const qreal dIn = QLineF(lastIn, in).length();
            const qreal dOut = QLineF(lastOut, o).length();
            if (dOut > qMax(8.0 * step, 6.0 * dIn)) {   // the mirror jumped to another arm
                pieces << current;
                current.clear();
            }
        }
        current << o;
        lastIn = in;
        lastOut = o;
        haveLast = true;
    };

    for (int i = 0; i < stroke.size(); ++i) {
        if (i == 0 || isAffine()) {
            push(stroke[i]);
            continue;
        }
        const QPointF a = stroke[i - 1];
        const QPointF b = stroke[i];
        const int n = qMax(1, int(std::ceil(QLineF(a, b).length() / step)));
        for (int j = 1; j <= n; ++j) push(a + (b - a) * (qreal(j) / n));
    }
    if (current.size() > 0) pieces << current;
    return pieces;
}

QString KisPaintSymmetry::toString() const
{
    QStringList s;
    s << QStringLiteral("kind=") + QString::fromLatin1(info(m_kind).id)
      << QStringLiteral("segments=") + QString::number(m_segments)
      << QStringLiteral("w=") + QString::number(m_canvas.width(), 'g', 17)
      << QStringLiteral("h=") + QString::number(m_canvas.height(), 'g', 17)
      << QStringLiteral("cx=") + QString::number(m_center.x(), 'g', 17)
      << QStringLiteral("cy=") + QString::number(m_center.y(), 'g', 17)
      << QStringLiteral("angle=") + QString::number(m_angle, 'g', 17)
      << QStringLiteral("scale=") + QString::number(m_scale, 'g', 17);
    if (m_kind == CustomPath) {
        QStringList comps;
        for (int c : m_components) comps << QString::number(c);
        if (!comps.isEmpty()) s << QStringLiteral("comps=") + comps.join(QLatin1Char(','));
        s << QStringLiteral("path=") + pathToString(m_customPath);
    }
    return s.join(QLatin1Char(';'));
}

KisPaintSymmetry KisPaintSymmetry::fromString(const QString &text)
{
    KisPaintSymmetry s;
    for (const QString &part : text.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
        const int eq = part.indexOf(QLatin1Char('='));
        if (eq < 0) continue;
        const QString key = part.left(eq);
        const QString value = part.mid(eq + 1);
        if (key == QLatin1String("kind")) {
            for (const KindInfo &k : Kinds) {
                if (value == QLatin1String(k.id)) s.m_kind = k.kind;
            }
        }
        else if (key == QLatin1String("segments")) s.m_segments = value.toInt();
        else if (key == QLatin1String("w")) s.m_canvas.setWidth(value.toDouble());
        else if (key == QLatin1String("h")) s.m_canvas.setHeight(value.toDouble());
        else if (key == QLatin1String("cx")) s.m_center.setX(value.toDouble());
        else if (key == QLatin1String("cy")) s.m_center.setY(value.toDouble());
        else if (key == QLatin1String("angle")) s.m_angle = value.toDouble();
        else if (key == QLatin1String("scale")) s.m_scale = value.toDouble();
        else if (key == QLatin1String("path")) s.m_customPath = pathFromString(value);
        else if (key == QLatin1String("comps")) {
            for (const QString &c : value.split(QLatin1Char(','), Qt::SkipEmptyParts)) s.m_components << c.toInt();
        }
    }
    s.m_segments = qBound(2, s.m_segments, 12);
    if (s.m_scale <= 0) s.m_scale = 1.0;
    s.rebuildCurve();
    return s;
}

bool KisPaintSymmetry::operator==(const KisPaintSymmetry &rhs) const
{
    return m_kind == rhs.m_kind && m_segments == rhs.m_segments && m_canvas == rhs.m_canvas
        && m_center == rhs.m_center && qFuzzyCompare(1 + m_angle, 1 + rhs.m_angle)
        && qFuzzyCompare(m_scale, rhs.m_scale) && m_customPath == rhs.m_customPath
        && m_components == rhs.m_components;
}
