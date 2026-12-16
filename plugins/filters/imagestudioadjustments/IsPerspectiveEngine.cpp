/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "IsPerspectiveEngine.h"

#include <QBuffer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QPainterPath>
#include <QtMath>

#include <algorithm>
#include <cmath>

namespace
{
using V3 = IsPpVec3;

inline V3 v3(double x, double y, double z) { V3 r; r.x = x; r.y = y; r.z = z; return r; }
inline V3 operator+(const V3 &a, const V3 &b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
inline V3 operator-(const V3 &a, const V3 &b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
inline V3 operator*(const V3 &a, double s) { return v3(a.x * s, a.y * s, a.z * s); }
inline double dot(const V3 &a, const V3 &b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross(const V3 &a, const V3 &b)
{
    return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}
inline double len(const V3 &a) { return std::sqrt(dot(a, a)); }
inline V3 unit(const V3 &a)
{
    const double l = len(a);
    return l > 1e-300 ? a * (1.0 / l) : a;
}
inline V3 hom(const QPointF &p) { return v3(p.x(), p.y(), 1.0); }

inline double clamp01(double v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }

bool convexQuad(const QPointF c[4])
{
    int sign = 0;
    for (int i = 0; i < 4; ++i) {
        const QPointF a = c[(i + 1) % 4] - c[i];
        const QPointF b = c[(i + 2) % 4] - c[(i + 1) % 4];
        const double z = a.x() * b.y() - a.y() * b.x();
        if (std::abs(z) < 1e-9) return false;
        const int s = z > 0 ? 1 : -1;
        if (sign == 0) sign = s;
        else if (s != sign) return false;
    }
    return true;
}

QPolygonF quadOf(const IsPpPlane &p)
{
    return QPolygonF({p.c[0], p.c[1], p.c[2], p.c[3]});
}

} // namespace

// ------------------------------------------------------------------ scene

void IsPpScene::solve()
{
    m_cx = imageSize.width() * 0.5;
    m_cy = imageSize.height() * 0.5;
    const double fallback = std::max(1, std::max(imageSize.width(), imageSize.height())) * 1.0;
    m_focal = fallback;

    // one camera for the image: from the first free plane whose vanishing
    // points are both finite (like PS, the first plane sets the camera)
    for (const IsPpPlane &p : planes) {
        if (p.parent >= 0) continue;
        const V3 v1 = cross(cross(hom(p.c[0]), hom(p.c[1])), cross(hom(p.c[3]), hom(p.c[2])));
        const V3 v2 = cross(cross(hom(p.c[0]), hom(p.c[3])), cross(hom(p.c[1]), hom(p.c[2])));
        const double scale = fallback * 1e-4;
        if (std::abs(v1.z) * 1e6 < scale * std::abs(v1.x) + scale * std::abs(v1.y)) continue;
        if (std::abs(v2.z) * 1e6 < scale * std::abs(v2.x) + scale * std::abs(v2.y)) continue;
        const double ax = v1.x / v1.z - m_cx, ay = v1.y / v1.z - m_cy;
        const double bx = v2.x / v2.z - m_cx, by = v2.y / v2.z - m_cy;
        const double f2 = -(ax * bx + ay * by);
        if (f2 > 1.0) {
            // keep it sane: between a very long tele and a fisheye
            m_focal = qBound(fallback * 0.15, std::sqrt(f2), fallback * 40.0);
            break;
        }
    }

    std::vector<IsPpSolved> out;
    out.reserve(planes.size());
    for (int i = 0; i < int(planes.size()); ++i) {
        out.push_back(solveOne(i, out));
    }
    m_solved.swap(out);
}

IsPpSolved IsPpScene::solveOne(int index, const std::vector<IsPpSolved> &done) const
{
    const IsPpPlane &p = planes[size_t(index)];
    IsPpSolved s;
    s.quad = quadOf(p);

    const double f = m_focal;
    auto kinv = [&](const V3 &h) { return v3((h.x - m_cx * h.z) / f, (h.y - m_cy * h.z) / f, h.z); };
    auto ray = [&](const QPointF &pt) { return v3((pt.x() - m_cx) / f, (pt.y() - m_cy) / f, 1.0); };
    auto project = [&](const V3 &X) { return QPointF(f * X.x / X.z + m_cx, f * X.y / X.z + m_cy); };

    const bool convex = convexQuad(p.c);

    const V3 vp1 = cross(cross(hom(p.c[0]), hom(p.c[1])), cross(hom(p.c[3]), hom(p.c[2])));
    const V3 vp2 = cross(cross(hom(p.c[0]), hom(p.c[3])), cross(hom(p.c[1]), hom(p.c[2])));

    V3 n;
    V3 X0;
    double k = 1.0;
    const IsPpSolved *parent = (p.parent >= 0 && p.parent < int(done.size())) ? &done[size_t(p.parent)] : nullptr;
    if (parent && len(parent->n) > 0) {
        // torn-off plane: the shared edge comes from the parent in 3D
        auto onParent = [&](const QPointF &pt) {
            const V3 r = ray(pt);
            const double den = dot(parent->n, r);
            const double d = dot(parent->n, parent->x0);
            return std::abs(den) > 1e-12 ? r * (d / den) : r;
        };
        X0 = onParent(p.c[0]);
        const V3 X1 = onParent(p.c[1]);
        V3 d2 = unit(kinv(vp2));
        n = unit(cross(X1 - X0, d2));
        if (len(n) < 1e-9) n = parent->n;
        k = parent->k;
    } else {
        const V3 d1 = unit(kinv(vp1));
        const V3 d2 = unit(kinv(vp2));
        n = unit(cross(d1, d2));
        X0 = ray(p.c[0]);
    }
    s.n = n;
    s.x0 = X0;

    const double D = dot(n, X0);
    auto onPlane = [&](const QPointF &pt, bool *front) {
        const V3 r = ray(pt);
        const double den = dot(n, r);
        if (std::abs(den) < 1e-12) { *front = false; return r; }
        const double lambda = D / den;
        *front = lambda > 0;
        return r * lambda;
    };
    bool f0 = true, f1 = true, f3 = true, f2b = true;
    const V3 X1 = onPlane(p.c[1], &f1);
    const V3 X3 = onPlane(p.c[3], &f3);
    const V3 X2 = onPlane(p.c[2], &f2b);
    Q_UNUSED(X2);
    onPlane(p.c[0], &f0);

    V3 e1 = unit(X1 - X0);
    V3 e2v = X3 - X0;
    e2v = e2v - e1 * dot(e2v, e1);
    V3 e2 = unit(e2v);
    if (parent && p.parentEdge >= 0) {
        // keep the parent's axes when unfolded across the shared edge, so
        // content moving between the planes does not turn or mirror
        V3 de = e1;          // along the shared edge
        const V3 away = e2;  // from the shared edge into this plane
        const int edge = p.parentEdge % 4;
        if (edge == 1 || edge == 3) {
            if (dot(de, parent->e2) < 0) de = de * -1.0;
            e2 = de;
            e1 = edge == 1 ? away : away * -1.0;
        } else {
            if (dot(de, parent->e1) < 0) de = de * -1.0;
            e1 = de;
            e2 = edge == 2 ? away : away * -1.0;
        }
    }
    if (!parent) {
        // one metric unit ~ one image pixel along the plane's longest edge
        double best = 0, best3 = 1;
        const V3 Xs[4] = {X0, X1, X2, X3};
        for (int i = 0; i < 4; ++i) {
            const double li = QLineF(p.c[i], p.c[(i + 1) % 4]).length();
            if (li > best) {
                best = li;
                best3 = std::max(1e-12, len(Xs[(i + 1) % 4] - Xs[i]));
            }
        }
        k = best > 0 ? best / best3 : 1.0;
    }
    s.k = k;
    s.e1 = e1;
    s.e2 = e2;

    // metric -> image: K [e1/k | e2/k | X0]
    auto Kv = [&](const V3 &v) { return v3(f * v.x + m_cx * v.z, f * v.y + m_cy * v.z, v.z); };
    const V3 a = Kv(e1 * (1.0 / k));
    const V3 b = Kv(e2 * (1.0 / k));
    const V3 c = Kv(X0);
    s.toImage = QTransform(a.x, a.y, a.z, b.x, b.y, b.z, c.x, c.y, c.z);
    bool inv = false;
    s.toMetric = s.toImage.inverted(&inv);
    s.metricQuad = s.toMetric.map(s.quad);

    const bool degenerate = !inv || len(e1) < 0.5 || len(e2) < 0.5 || std::abs(D) < 1e-12;
    if (!convex || degenerate || !(f0 && f1 && f2b && f3)) {
        s.status = IsPpSolved::NoVanishing;
    } else {
        s.status = IsPpSolved::Valid;
        // a vanishing point inside the plane can't be resolved
        for (const V3 &vp : {vp1, vp2}) {
            if (std::abs(vp.z) > 1e-12) {
                const QPointF v(vp.x / vp.z, vp.y / vp.z);
                if (s.quad.containsPoint(v, Qt::OddEvenFill)) s.status = IsPpSolved::NoVanishing;
            }
        }
        if (!parent && s.status == IsPpSolved::Valid) {
            // the plane's own camera: if its vanishing points can't come
            // from a real lens the aspect ratio is unknown (red)
            if (std::abs(vp1.z) > 1e-12 && std::abs(vp2.z) > 1e-12) {
                const double ax = vp1.x / vp1.z - m_cx, ay = vp1.y / vp1.z - m_cy;
                const double bx = vp2.x / vp2.z - m_cx, by = vp2.y / vp2.z - m_cy;
                if (-(ax * bx + ay * by) <= 0) s.status = IsPpSolved::NoAspect;
            }
        }
    }
    Q_UNUSED(project);
    return s;
}

std::vector<int> IsPpScene::planesAt(const QPointF &imagePt) const
{
    std::vector<int> r;
    for (int i = int(m_solved.size()) - 1; i >= 0; --i) {
        if (m_solved[size_t(i)].quad.containsPoint(imagePt, Qt::OddEvenFill)) r.push_back(i);
    }
    return r;
}

int IsPpScene::planeAt(const QPointF &imagePt, int prefer) const
{
    if (prefer >= 0 && prefer < int(m_solved.size())
        && m_solved[size_t(prefer)].quad.containsPoint(imagePt, Qt::OddEvenFill)) {
        return prefer;
    }
    const std::vector<int> all = planesAt(imagePt);
    return all.empty() ? -1 : all.front();
}

bool IsPpScene::toMetric(int plane, const QPointF &imagePt, QPointF *metric) const
{
    if (plane < 0 || plane >= int(m_solved.size())) {
        *metric = imagePt;
        return true;
    }
    const QTransform &t = m_solved[size_t(plane)].toMetric;
    const double w = t.m13() * imagePt.x() + t.m23() * imagePt.y() + t.m33();
    const double x = t.m11() * imagePt.x() + t.m21() * imagePt.y() + t.m31();
    const double y = t.m12() * imagePt.x() + t.m22() * imagePt.y() + t.m32();
    if (std::abs(w) < 1e-15) return false;
    *metric = QPointF(x / w, y / w);
    // in front of the camera: the image point must map back with w > 0
    const QTransform &ti = m_solved[size_t(plane)].toImage;
    const double wi = ti.m13() * metric->x() + ti.m23() * metric->y() + ti.m33();
    return wi > 0;
}

QPointF IsPpScene::toImage(int plane, const QPointF &metric) const
{
    if (plane < 0 || plane >= int(m_solved.size())) return metric;
    return m_solved[size_t(plane)].toImage.map(metric);
}

double IsPpScene::imageScaleAt(int plane, const QPointF &m) const
{
    if (plane < 0 || plane >= int(m_solved.size())) return 1.0;
    const QPointF p = toImage(plane, m);
    const double a = QLineF(p, toImage(plane, m + QPointF(1, 0))).length();
    const double b = QLineF(p, toImage(plane, m + QPointF(0, 1))).length();
    const double s = 0.5 * (a + b);
    return std::isfinite(s) && s > 1e-6 ? s : 1.0;
}

IsPpPlane IsPpScene::tearOff(int parentIndex, int edge) const
{
    IsPpPlane child;
    if (parentIndex < 0 || parentIndex >= int(m_solved.size())) return child;
    const IsPpPlane &pp = planes[size_t(parentIndex)];
    const IsPpSolved &ps = m_solved[size_t(parentIndex)];
    child.parent = parentIndex;
    child.parentEdge = edge;
    child.grid = pp.grid;
    child.angle = 90.0;
    child.c[0] = pp.c[edge % 4];
    child.c[1] = pp.c[(edge + 1) % 4];

    const double f = m_focal;
    auto ray = [&](const QPointF &pt) { return v3((pt.x() - m_cx) / f, (pt.y() - m_cy) / f, 1.0); };
    const double D = dot(ps.n, ps.x0);
    auto onParent = [&](const QPointF &pt) {
        const V3 r = ray(pt);
        const double den = dot(ps.n, r);
        return std::abs(den) > 1e-12 ? r * (D / den) : r;
    };
    const V3 XA = onParent(child.c[0]);
    const V3 XB = onParent(child.c[1]);
    const V3 XC = onParent(pp.c[(edge + 2) % 4]);
    const V3 XD = onParent(pp.c[(edge + 3) % 4]);
    const V3 mid = (XA + XB) * 0.5;
    child.fold = dot(ps.n, mid) >= 0 ? 1 : -1;

    // the far corners are placed by applyAngle(); give it the parent's depth
    const V3 de = unit(XB - XA);
    V3 v = (XC + XD) * 0.5 - XA;
    v = v - de * dot(v, de);
    const double w = len(v);
    const V3 dout = unit(v) * -1.0;
    const double a = qDegreesToRadians(child.angle);
    const V3 d3 = dout * -std::cos(a) + ps.n * (std::sin(a) * child.fold);
    double width = w;
    auto project = [&](const V3 &X) { return QPointF(f * X.x / X.z + m_cx, f * X.y / X.z + m_cy); };
    for (int tries = 0; tries < 30; ++tries) {
        const V3 A2 = XA + d3 * width;
        const V3 B2 = XB + d3 * width;
        if (A2.z > 1e-6 && B2.z > 1e-6) {
            child.c[2] = project(B2);
            child.c[3] = project(A2);
            break;
        }
        width *= 0.5;
    }
    return child;
}

void IsPpScene::applyAngle(int index)
{
    if (index < 0 || index >= int(planes.size())) return;
    IsPpPlane &p = planes[size_t(index)];
    if (p.parent < 0 || p.parent >= int(m_solved.size()) || index >= int(m_solved.size())) return;
    const IsPpSolved &ps = m_solved[size_t(p.parent)];
    const IsPpPlane &pp = planes[size_t(p.parent)];
    const int edge = p.parentEdge;

    const double f = m_focal;
    auto ray = [&](const QPointF &pt) { return v3((pt.x() - m_cx) / f, (pt.y() - m_cy) / f, 1.0); };
    const double D = dot(ps.n, ps.x0);
    auto onParent = [&](const QPointF &pt) {
        const V3 r = ray(pt);
        const double den = dot(ps.n, r);
        return std::abs(den) > 1e-12 ? r * (D / den) : r;
    };
    auto project = [&](const V3 &X) { return QPointF(f * X.x / X.z + m_cx, f * X.y / X.z + m_cy); };

    const V3 XA = onParent(p.c[0]);
    const V3 XB = onParent(p.c[1]);
    const V3 XC = onParent(pp.c[(edge + 2) % 4]);
    const V3 XD = onParent(pp.c[(edge + 3) % 4]);
    const V3 de = unit(XB - XA);
    V3 v = (XC + XD) * 0.5 - XA;
    v = v - de * dot(v, de);
    const V3 dout = unit(v) * -1.0;

    // keep the current width of the plane
    const IsPpSolved &cs = m_solved[size_t(index)];
    double width = 0;
    {
        const V3 r3 = ray(p.c[3]);
        const double den = dot(cs.n, r3);
        if (std::abs(den) > 1e-12) width = len(r3 * (dot(cs.n, cs.x0) / den) - XA);
    }
    if (!(width > 0) || !std::isfinite(width)) width = len(v);

    const double a = qDegreesToRadians(p.angle);
    const V3 d3 = dout * -std::cos(a) + ps.n * (std::sin(a) * p.fold);
    for (int tries = 0; tries < 30; ++tries) {
        const V3 A2 = XA + d3 * width;
        const V3 B2 = XB + d3 * width;
        if (A2.z > 1e-6 && B2.z > 1e-6) {
            p.c[2] = project(B2);
            p.c[3] = project(A2);
            break;
        }
        width *= 0.5;
    }
}

void IsPpScene::moveLinkedCorner(const QPointF &from, const QPointF &to)
{
    for (IsPpPlane &p : planes) {
        for (QPointF &c : p.c) {
            if (std::abs(c.x() - from.x()) < 1e-6 && std::abs(c.y() - from.y()) < 1e-6) c = to;
        }
    }
}

void IsPpScene::removePlane(int index)
{
    if (index < 0 || index >= int(planes.size())) return;
    planes.erase(planes.begin() + index);
    for (IsPpPlane &p : planes) {
        if (p.parent == index) {
            p.parent = -1;
            p.parentEdge = -1;
        } else if (p.parent > index) {
            --p.parent;
        }
    }
}

QString IsPpScene::toJson() const
{
    QJsonArray arr;
    for (const IsPpPlane &p : planes) {
        QJsonObject o;
        o["name"] = p.name;
        QJsonArray c;
        for (const QPointF &pt : p.c) {
            c.append(pt.x());
            c.append(pt.y());
        }
        o["c"] = c;
        o["grid"] = p.grid;
        o["parent"] = p.parent;
        o["edge"] = p.parentEdge;
        o["angle"] = p.angle;
        o["fold"] = p.fold;
        arr.append(o);
    }
    QJsonObject root;
    root["w"] = imageSize.width();
    root["h"] = imageSize.height();
    root["planes"] = arr;
    return QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Compact));
}

namespace
{
std::vector<IsPpPlane> planesFromJson(const QJsonArray &arr)
{
    std::vector<IsPpPlane> out;
    for (const QJsonValue &v : arr) {
        const QJsonObject o = v.toObject();
        IsPpPlane p;
        p.name = o["name"].toString();
        const QJsonArray c = o["c"].toArray();
        if (c.size() != 8) continue;
        for (int i = 0; i < 4; ++i) p.c[i] = QPointF(c[2 * i].toDouble(), c[2 * i + 1].toDouble());
        p.grid = o["grid"].toDouble(100.0);
        p.parent = o["parent"].toInt(-1);
        p.parentEdge = o["edge"].toInt(-1);
        p.angle = o["angle"].toDouble(90.0);
        p.fold = o["fold"].toInt(1) >= 0 ? 1 : -1;
        if (p.parent >= int(out.size())) p.parent = -1;
        out.push_back(p);
    }
    return out;
}
}

bool IsPpScene::fromJson(const QString &json)
{
    const QJsonDocument doc = QJsonDocument::fromJson(json.toUtf8());
    if (!doc.isObject()) return false;
    const QJsonObject root = doc.object();
    planes = planesFromJson(root["planes"].toArray());
    const QSize sz(root["w"].toInt(), root["h"].toInt());
    if (imageSize.isEmpty()) imageSize = sz;
    solve();
    return true;
}

// ------------------------------------------------------------------ session

namespace
{
QJsonArray pts(const std::vector<QPointF> &v)
{
    QJsonArray a;
    for (const QPointF &p : v) {
        a.append(p.x());
        a.append(p.y());
    }
    return a;
}
std::vector<QPointF> pts(const QJsonArray &a)
{
    std::vector<QPointF> v;
    for (int i = 0; i + 1 < a.size(); i += 2) v.emplace_back(a[i].toDouble(), a[i + 1].toDouble());
    return v;
}
QJsonArray pt(const QPointF &p) { return QJsonArray({p.x(), p.y()}); }
QPointF pt(const QJsonValue &v)
{
    const QJsonArray a = v.toArray();
    return a.size() == 2 ? QPointF(a[0].toDouble(), a[1].toDouble()) : QPointF();
}
}

namespace
{
bool samePlanes(const std::vector<IsPpPlane> &a, const std::vector<IsPpPlane> &b)
{
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        for (int k = 0; k < 4; ++k) {
            if (a[i].c[k] != b[i].c[k]) return false;
        }
        if (a[i].parent != b[i].parent || a[i].angle != b[i].angle) return false;
    }
    return true;
}
}

int IsPpSession::currentVersion()
{
    if (versions.empty() || !samePlanes(versions.back(), scene.planes)) versions.push_back(scene.planes);
    return int(versions.size()) - 1;
}

IsPpScene IsPpSession::sceneFor(int index) const
{
    if (index < 0 || index >= int(versions.size())) return scene;
    IsPpScene s;
    s.imageSize = scene.imageSize;
    s.planes = versions[size_t(index)];
    s.solve();
    return s;
}

QString IsPpSession::toJson(bool withOps) const
{
    QJsonObject root = QJsonDocument::fromJson(scene.toJson().toUtf8()).object();
    QJsonArray ms;
    for (const IsPpMeasure &m : measures) {
        QJsonObject o;
        o["plane"] = m.plane;
        o["a"] = pt(m.a);
        o["b"] = pt(m.b);
        o["name"] = m.name;
        ms.append(o);
    }
    root["measures"] = ms;
    if (withOps) {
        QJsonArray arr;
        bool clip = false;
        for (const IsPpOp &op : ops) {
            QJsonObject o;
            o["t"] = int(op.type);
            o["op"] = op.opacity;
            o["heal"] = op.heal;
            o["clip"] = op.clip;
            o["multi"] = op.multi;
            o["color"] = op.color.name(QColor::HexArgb);
            o["dia"] = op.diameter;
            o["hard"] = op.hardness;
            o["plane"] = op.plane;
            o["pts"] = pts(op.pts);
            o["sp"] = op.srcPlane;
            o["sa"] = pt(op.srcAnchor);
            o["da"] = pt(op.dstAnchor);
            o["cb"] = op.fromClipboard;
            o["sr"] = QJsonArray({op.srcRect.x(), op.srcRect.y(), op.srcRect.width(), op.srcRect.height()});
            o["dp"] = op.dstPlane;
            o["dc"] = pt(op.dstCenter);
            o["rot"] = op.rotation;
            o["sc"] = op.scale;
            o["flip"] = op.flip;
            o["flop"] = op.flop;
            o["fe"] = op.feather;
            o["lw"] = op.lineWidth;
            o["si"] = op.sceneIndex;
            clip = clip || op.fromClipboard;
            arr.append(o);
        }
        root["ops"] = arr;
        QJsonArray vers;
        for (const std::vector<IsPpPlane> &v : versions) {
            IsPpScene tmp;
            tmp.planes = v;
            vers.append(QJsonDocument::fromJson(tmp.toJson().toUtf8()).object()["planes"]);
        }
        root["versions"] = vers;
        if (clip && !clipboard.isNull()) {
            QByteArray png;
            QBuffer buf(&png);
            buf.open(QIODevice::WriteOnly);
            clipboard.save(&buf, "PNG");
            root["clipboard"] = QString::fromLatin1(png.toBase64());
        }
    }
    return QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Compact));
}

bool IsPpSession::fromJson(const QString &json)
{
    const QJsonDocument doc = QJsonDocument::fromJson(json.toUtf8());
    if (!doc.isObject()) return false;
    const QJsonObject root = doc.object();
    scene.planes = planesFromJson(root["planes"].toArray());
    if (scene.imageSize.isEmpty()) scene.imageSize = QSize(root["w"].toInt(), root["h"].toInt());
    scene.solve();
    measures.clear();
    for (const QJsonValue &v : root["measures"].toArray()) {
        const QJsonObject o = v.toObject();
        IsPpMeasure m;
        m.plane = o["plane"].toInt(-1);
        m.a = pt(o["a"]);
        m.b = pt(o["b"]);
        m.name = o["name"].toString();
        measures.push_back(m);
    }
    ops.clear();
    for (const QJsonValue &v : root["ops"].toArray()) {
        const QJsonObject o = v.toObject();
        IsPpOp op;
        op.type = IsPpOp::Type(qBound(0, o["t"].toInt(), int(IsPpOp::Measures)));
        op.opacity = o["op"].toDouble(100);
        op.heal = o["heal"].toInt();
        op.clip = o["clip"].toBool(true);
        op.multi = o["multi"].toBool(true);
        op.color = QColor(o["color"].toString());
        op.diameter = o["dia"].toDouble(60);
        op.hardness = o["hard"].toDouble(50);
        op.plane = o["plane"].toInt(-1);
        op.pts = pts(o["pts"].toArray());
        op.srcPlane = o["sp"].toInt(-1);
        op.srcAnchor = pt(o["sa"]);
        op.dstAnchor = pt(o["da"]);
        op.fromClipboard = o["cb"].toBool();
        const QJsonArray sr = o["sr"].toArray();
        if (sr.size() == 4) op.srcRect = QRectF(sr[0].toDouble(), sr[1].toDouble(), sr[2].toDouble(), sr[3].toDouble());
        op.dstPlane = o["dp"].toInt(-1);
        op.dstCenter = pt(o["dc"]);
        op.rotation = o["rot"].toDouble();
        op.scale = o["sc"].toDouble(1.0);
        op.flip = o["flip"].toBool();
        op.flop = o["flop"].toBool();
        op.feather = o["fe"].toDouble(1.0);
        op.lineWidth = o["lw"].toDouble(1.0);
        op.sceneIndex = o["si"].toInt(-1);
        ops.push_back(op);
    }
    versions.clear();
    for (const QJsonValue &v : root["versions"].toArray()) versions.push_back(planesFromJson(v.toArray()));
    clipboard = QImage();
    if (root.contains("clipboard")) {
        clipboard.loadFromData(QByteArray::fromBase64(root["clipboard"].toString().toLatin1()), "PNG");
    }
    return true;
}

// ------------------------------------------------------------------ pixels

namespace
{

/// A float RGBA patch (straight alpha, 0..1) over a buffer rect.
struct Patch {
    QRect r;
    std::vector<float> c[4];   // B G R A, like IsPlanes
    std::vector<float> mask;   // coverage 0..1
    void init(const QRect &rect)
    {
        r = rect;
        const size_t n = size_t(rect.width()) * rect.height();
        for (auto &v : c) v.assign(n, 0.f);
        mask.assign(n, 0.f);
    }
    size_t idx(int x, int y) const { return size_t(y - r.top()) * r.width() + (x - r.left()); }
};

/// bilinear sample of a snapshot (buffer coords); false outside it
bool sample(const IsPlanes &s, double x, double y, float out[4])
{
    x -= 0.5;
    y -= 0.5;
    const double fx = std::floor(x), fy = std::floor(y);
    const int x0 = int(fx) - s.ox, y0 = int(fy) - s.oy;
    if (x0 < -1 || y0 < -1 || x0 >= s.w || y0 >= s.h) return false;
    const double ax = x - fx, ay = y - fy;
    auto cl = [](int v, int n) { return v < 0 ? 0 : (v >= n ? n - 1 : v); };
    const int xa = cl(x0, s.w), xb = cl(x0 + 1, s.w), ya = cl(y0, s.h), yb = cl(y0 + 1, s.h);
    const double w00 = (1 - ax) * (1 - ay), w10 = ax * (1 - ay), w01 = (1 - ax) * ay, w11 = ax * ay;
    // premultiplied interpolation so transparent pixels don't darken edges
    double acc[4] = {0, 0, 0, 0};
    const int xs[4] = {xa, xb, xa, xb};
    const int ys[4] = {ya, ya, yb, yb};
    const double ws[4] = {w00, w10, w01, w11};
    for (int i = 0; i < 4; ++i) {
        const double a = s.at(3, xs[i], ys[i]) / 65535.0 * ws[i];
        acc[0] += s.at(0, xs[i], ys[i]) / 65535.0 * a;
        acc[1] += s.at(1, xs[i], ys[i]) / 65535.0 * a;
        acc[2] += s.at(2, xs[i], ys[i]) / 65535.0 * a;
        acc[3] += a;
    }
    if (acc[3] > 1e-9) {
        out[0] = float(acc[0] / acc[3]);
        out[1] = float(acc[1] / acc[3]);
        out[2] = float(acc[2] / acc[3]);
    } else {
        out[0] = out[1] = out[2] = 0.f;
    }
    out[3] = float(acc[3]);
    return true;
}

/// copies a buffer rect (clipped) into its own planes
IsPlanes snapshot(const IsPlanes &img, QRect r)
{
    r &= QRect(0, 0, img.w, img.h);
    IsPlanes s;
    if (r.isEmpty()) return s;
    s.resize(r.width(), r.height());
    s.ox = r.x();   // in buffer coords
    s.oy = r.y();
    for (int y = 0; y < r.height(); ++y) {
        for (int ch = 0; ch < 4; ++ch) {
            const quint16 *src = img.c[ch].data() + size_t(r.top() + y) * img.w + r.left();
            std::copy(src, src + r.width(), s.c[ch].data() + size_t(y) * r.width());
        }
    }
    return s;
}

/// separable box blur of a float field over w*h (radius r), in place
void boxBlur(std::vector<float> &v, int w, int h, int r)
{
    if (r < 1 || w <= 0 || h <= 0) return;
    std::vector<float> tmp(v.size());
    isParallelFor(h, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            const float *in = v.data() + size_t(y) * w;
            float *out = tmp.data() + size_t(y) * w;
            double sum = 0;
            int cnt = 0;
            for (int x = 0; x <= std::min(r, w - 1); ++x) { sum += in[x]; ++cnt; }
            for (int x = 0; x < w; ++x) {
                out[x] = float(sum / cnt);
                const int add = x + r + 1, rem = x - r;
                if (add < w) { sum += in[add]; ++cnt; }
                if (rem >= 0) { sum -= in[rem]; --cnt; }
            }
        }
    }, 16);
    isParallelFor(w, [&](int x0, int x1) {
        std::vector<float> col(static_cast<size_t>(h));
        for (int x = x0; x < x1; ++x) {
            double sum = 0;
            int cnt = 0;
            for (int y = 0; y <= std::min(r, h - 1); ++y) { sum += tmp[size_t(y) * w + x]; ++cnt; }
            for (int y = 0; y < h; ++y) {
                col[size_t(y)] = float(sum / cnt);
                const int add = y + r + 1, rem = y - r;
                if (add < h) { sum += tmp[size_t(add) * w + x]; ++cnt; }
                if (rem >= 0) { sum -= tmp[size_t(rem) * w + x]; --cnt; }
            }
            for (int y = 0; y < h; ++y) v[size_t(y) * w + x] = col[size_t(y)];
        }
    }, 16);
}

/**
 * Heal (PS "Heal: Luminance / On"): shifts the patch's low frequencies to
 * those of the pixels around it. The surroundings are averaged with the
 * patch area weighted out, so what lies under the patch (the object being
 * covered) does not leak in; a radius of half the patch lets every pixel
 * of the patch see its border.
 */
void heal(Patch &p, const IsPlanes &img, int mode)
{
    const int w = p.r.width(), h = p.r.height();
    const size_t n = size_t(w) * h;
    const int r = std::max(2, std::max(w, h) / 2);
    std::vector<float> wIn(n), wOut(n);
    for (size_t i = 0; i < n; ++i) {
        const float m = p.mask[i] > 0.02f ? 1.f : 0.f;
        wIn[i] = m;
        wOut[i] = 1.f - m;
    }
    std::vector<float> lp[3], ld[3];
    for (int ch = 0; ch < 3; ++ch) {
        lp[ch].resize(n);
        ld[ch].resize(n);
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const size_t i = size_t(y) * w + x;
                lp[ch][i] = p.c[ch][i] * wIn[i];
                const float d = img.at(ch, p.r.left() + x, p.r.top() + y) / 65535.f;
                ld[ch][i] = d * wOut[i];
            }
        }
    }
    for (int pass = 0; pass < 2; ++pass) {
        boxBlur(wIn, w, h, r);
        boxBlur(wOut, w, h, r);
        for (int ch = 0; ch < 3; ++ch) {
            boxBlur(lp[ch], w, h, r);
            boxBlur(ld[ch], w, h, r);
        }
    }
    for (size_t i = 0; i < n; ++i) {
        if (p.mask[i] <= 0.f) continue;
        if (wIn[i] < 1e-4f || wOut[i] < 1e-4f) continue;
        float d[3];
        for (int ch = 0; ch < 3; ++ch) d[ch] = ld[ch][i] / wOut[i] - lp[ch][i] / wIn[i];
        if (mode == 1) {
            const float y = 0.114f * d[0] + 0.587f * d[1] + 0.299f * d[2];   // B G R
            d[0] = d[1] = d[2] = y;
        }
        for (int ch = 0; ch < 3; ++ch) p.c[ch][i] = float(clamp01(p.c[ch][i] + d[ch]));
    }
}

/// source-over of the patch onto the buffer, mask * opacity
QRect composite(Patch &p, IsPlanes &img, double opacity)
{
    const float op = float(clamp01(opacity / 100.0));
    QRect changed;
    const int w = p.r.width();
    isParallelFor(p.r.height(), [&](int y0, int y1) {
        for (int yy = y0; yy < y1; ++yy) {
            const int y = p.r.top() + yy;
            for (int xx = 0; xx < w; ++xx) {
                const size_t i = size_t(yy) * w + xx;
                const float a = p.mask[i] * op * p.c[3][i];
                if (a <= 0.f) continue;
                const int x = p.r.left() + xx;
                const float da = img.at(3, x, y) / 65535.f;
                const float oa = a + da * (1.f - a);
                for (int ch = 0; ch < 3; ++ch) {
                    const float dc = img.at(ch, x, y) / 65535.f;
                    const float v = oa > 1e-6f ? (p.c[ch][i] * a + dc * da * (1.f - a)) / oa : 0.f;
                    img.at(ch, x, y) = quint16(qBound(0.f, v, 1.f) * 65535.f + 0.5f);
                }
                img.at(3, x, y) = quint16(qBound(0.f, oa, 1.f) * 65535.f + 0.5f);
            }
        }
    }, 8);
    for (size_t i = 0; i < p.mask.size(); ++i) {
        if (p.mask[i] > 0.f) {
            changed = p.r;
            break;
        }
    }
    return changed;
}

/// buffer rect of image-space points (clipped to the buffer), grown by \p margin
QRect bufferBounds(const IsPpTarget &t, const QPolygonF &imagePts, int margin)
{
    QRectF b;
    for (const QPointF &p : imagePts) {
        const QPointF q = t.toBuffer(p);
        if (!std::isfinite(q.x()) || !std::isfinite(q.y())) return QRect(0, 0, t.img->w, t.img->h);
        b |= QRectF(q, QSizeF(0.001, 0.001));
    }
    QRect r = b.toAlignedRect().adjusted(-margin, -margin, margin, margin);
    return r & QRect(0, 0, t.img->w, t.img->h);
}

/// image-space outline of a metric polygon on a plane (dense, so curves of
/// strong perspective are covered); empty or whole-buffer if it crosses the horizon
QPolygonF imageOutline(const IsPpScene &scene, int plane, const QPolygonF &metric, bool *crossesHorizon)
{
    QPolygonF out;
    *crossesHorizon = false;
    for (int i = 0; i < metric.size(); ++i) {
        const QPointF a = metric[i], b = metric[(i + 1) % metric.size()];
        for (int k = 0; k < 8; ++k) {
            const QPointF m = a + (b - a) * (k / 8.0);
            if (plane >= 0) {
                const QTransform &ti = scene.solved()[size_t(plane)].toImage;
                const double w = ti.m13() * m.x() + ti.m23() * m.y() + ti.m33();
                if (w <= 0) {
                    *crossesHorizon = true;
                    continue;
                }
            }
            out << scene.toImage(plane, m);
        }
    }
    return out;
}

struct Dab {
    int plane;
    QPointF m;     // metric centre
    QPointF img;   // image centre
};

std::vector<Dab> dabsOf(const IsPpScene &scene, const IsPpOp &op)
{
    std::vector<Dab> dabs;
    if (op.pts.empty()) return dabs;
    auto planeFor = [&](const QPointF &p) {
        if (!op.multi) return op.plane;
        const int q = scene.planeAt(p, op.plane);
        return q >= 0 ? q : op.plane;
    };
    auto add = [&](const QPointF &p) {
        const int q = planeFor(p);
        if (q < 0) return;
        QPointF m;
        if (!scene.toMetric(q, p, &m)) return;
        dabs.push_back({q, m, p});
    };
    add(op.pts.front());
    double carry = 0;
    for (size_t i = 1; i < op.pts.size(); ++i) {
        const QPointF a = op.pts[i - 1], b = op.pts[i];
        const double segLen = QLineF(a, b).length();
        double pos = carry;
        while (pos <= segLen) {
            const QPointF p = a + (b - a) * (segLen > 0 ? pos / segLen : 0);
            const int q = planeFor(p);
            QPointF m;
            double step = 1.0;
            if (q >= 0 && scene.toMetric(q, p, &m)) {
                step = std::max(0.5, 0.12 * op.diameter * scene.imageScaleAt(q, m));
            }
            if (pos > 0) add(p);
            pos += step;
        }
        carry = pos - segLen;
    }
    return dabs;
}

inline float falloff(double r, double hard)
{
    if (r >= 1.0) return 0.f;
    if (r <= hard) return 1.f;
    const double t = (r - hard) / std::max(1e-6, 1.0 - hard);
    return float(1.0 - t * t * (3.0 - 2.0 * t));
}

QRect applyStroke(const IsPpTarget &t, const IsPpScene &scene, const IsPpOp &op)
{
    const std::vector<Dab> dabs = dabsOf(scene, op);
    if (dabs.empty()) return QRect();
    const double R = std::max(0.5, op.diameter * 0.5);

    // dab bounds
    std::vector<QRect> boxes;
    QRect all;
    for (const Dab &d : dabs) {
        QPolygonF ring;
        for (int k = 0; k < 12; ++k) {
            const double a = k * M_PI / 6.0;
            ring << d.m + QPointF(R * std::cos(a), R * std::sin(a));
        }
        bool horizon = false;
        const QPolygonF img = imageOutline(scene, d.plane, ring, &horizon);
        const QRect b = horizon ? QRect() : bufferBounds(t, img, 2);
        boxes.push_back(b);
        all |= b;
    }
    if (all.isEmpty()) return QRect();

    Patch p;
    p.init(all);
    const double hard = clamp01(op.hardness / 100.0);
    for (size_t di = 0; di < dabs.size(); ++di) {
        const Dab &d = dabs[di];
        const QRect &b = boxes[di];
        if (b.isEmpty()) continue;
        const QPolygonF &quad = scene.solved()[size_t(d.plane)].quad;
        isParallelFor(b.height(), [&](int y0, int y1) {
            for (int yy = y0; yy < y1; ++yy) {
                const int y = b.top() + yy;
                for (int x = b.left(); x <= b.right(); ++x) {
                    const QPointF ip = t.toImage(x + 0.5, y + 0.5);
                    if (op.clip && !quad.containsPoint(ip, Qt::OddEvenFill)) continue;
                    QPointF m;
                    if (!scene.toMetric(d.plane, ip, &m)) continue;
                    const float a = falloff(QLineF(m, d.m).length() / R, hard);
                    float &dst = p.mask[p.idx(x, y)];
                    if (a > dst) dst = a;
                }
            }
        }, 4);
    }

    if (op.type == IsPpOp::Paint) {
        const float cb = float(op.color.blueF()), cg = float(op.color.greenF()), cr = float(op.color.redF());
        std::fill(p.c[0].begin(), p.c[0].end(), cb);
        std::fill(p.c[1].begin(), p.c[1].end(), cg);
        std::fill(p.c[2].begin(), p.c[2].end(), cr);
        std::fill(p.c[3].begin(), p.c[3].end(), 1.f);
    } else {
        if (op.srcPlane < 0 || op.srcPlane >= int(scene.solved().size())) return QRect();
        // where the source lies: map a grid over the stroke area
        auto srcOf = [&](const QPointF &ip, QPointF *srcImg) {
            int q = op.multi ? scene.planeAt(ip, op.plane) : op.plane;
            if (q < 0) q = op.plane;
            QPointF m;
            if (!scene.toMetric(q, ip, &m)) return false;
            const QPointF sm = m - op.dstAnchor + op.srcAnchor;
            *srcImg = scene.toImage(op.srcPlane, sm);
            return std::isfinite(srcImg->x()) && std::isfinite(srcImg->y());
        };
        QPolygonF probe;
        for (int gy = 0; gy <= 8; ++gy) {
            for (int gx = 0; gx <= 8; ++gx) {
                const QPointF ip = t.toImage(all.left() + all.width() * gx / 8.0, all.top() + all.height() * gy / 8.0);
                QPointF s;
                if (srcOf(ip, &s)) probe << s;
            }
        }
        const IsPlanes snap = snapshot(*t.img, bufferBounds(t, probe, 4 + int(all.width() / 8)));
        if (snap.w == 0) return QRect();
        isParallelFor(all.height(), [&](int y0, int y1) {
            for (int yy = y0; yy < y1; ++yy) {
                const int y = all.top() + yy;
                for (int x = all.left(); x <= all.right(); ++x) {
                    const size_t i = p.idx(x, y);
                    if (p.mask[i] <= 0.f) continue;
                    QPointF s;
                    float px[4];
                    if (!srcOf(t.toImage(x + 0.5, y + 0.5), &s)) { p.mask[i] = 0; continue; }
                    const QPointF b = t.toBuffer(s);
                    if (!sample(snap, b.x(), b.y(), px)) { p.mask[i] = 0; continue; }
                    for (int ch = 0; ch < 4; ++ch) p.c[ch][i] = px[ch];
                }
            }
        }, 4);
    }

    if (op.heal > 0) {
        // grow the patch so heal sees the surroundings
        const int g = std::max(4, std::max(all.width(), all.height()) / 2);
        const QRect grown = all.adjusted(-g, -g, g, g) & QRect(0, 0, t.img->w, t.img->h);
        Patch big;
        big.init(grown);
        for (int y = all.top(); y <= all.bottom(); ++y) {
            for (int x = all.left(); x <= all.right(); ++x) {
                const size_t a = p.idx(x, y), b = big.idx(x, y);
                big.mask[b] = p.mask[a];
                for (int ch = 0; ch < 4; ++ch) big.c[ch][b] = p.c[ch][a];
            }
        }
        heal(big, *t.img, op.heal);
        composite(big, *t.img, op.opacity);
        return all;
    }
    return composite(p, *t.img, op.opacity);
}

} // namespace

QPolygonF IsPp::floatCorners(const IsPpOp &op, const QImage &clipboard)
{
    QSizeF size = op.srcRect.size();
    if (op.fromClipboard && size.isEmpty()) size = clipboard.size();
    const double w = size.width() * op.scale * 0.5, h = size.height() * op.scale * 0.5;
    QTransform tr;
    tr.translate(op.dstCenter.x(), op.dstCenter.y());
    tr.rotate(op.rotation);
    tr.scale(op.flip ? -1 : 1, op.flop ? -1 : 1);
    return tr.map(QPolygonF({QPointF(-w, -h), QPointF(w, -h), QPointF(w, h), QPointF(-w, h)}));
}

QRectF IsPp::opBounds(const IsPpScene &scene, const IsPpOp &op, const QImage &clipboard)
{
    QRectF r;
    if (op.type == IsPpOp::Float) {
        bool horizon = false;
        const QPolygonF img = imageOutline(scene, op.dstPlane, floatCorners(op, clipboard), &horizon);
        if (horizon) return QRectF(QPointF(0, 0), QSizeF(scene.imageSize));
        r = img.boundingRect().adjusted(-op.feather * 4 - 2, -op.feather * 4 - 2, op.feather * 4 + 2, op.feather * 4 + 2);
    } else if (op.type == IsPpOp::Paint || op.type == IsPpOp::Stamp) {
        QPolygonF poly;
        for (const QPointF &p : op.pts) poly << p;
        double grow = op.diameter;
        for (const QPointF &p : op.pts) {
            const int q = scene.planeAt(p, op.plane);
            QPointF m;
            if (q >= 0 && scene.toMetric(q, p, &m)) grow = std::max(grow, op.diameter * scene.imageScaleAt(q, m));
        }
        r = poly.boundingRect().adjusted(-grow, -grow, grow, grow);
        if (op.heal > 0) r = r.adjusted(-r.width() / 2, -r.height() / 2, r.width() / 2, r.height() / 2);
    } else {
        r = QRectF(QPointF(0, 0), QSizeF(scene.imageSize));
    }
    return r;
}

QRect IsPp::apply(const IsPpTarget &t, const IsPpScene &scene, const IsPpOp &op, const QImage &clipboard,
                  const std::vector<IsPpMeasure> &measures)
{
    if (!t.img || t.img->w <= 0) return QRect();

    if (op.type == IsPpOp::Paint || op.type == IsPpOp::Stamp) return applyStroke(t, scene, op);

    if (op.type == IsPpOp::Grids || op.type == IsPpOp::Measures) {
        // vector overlay: drawn with QPainter into a coverage mask
        QImage cover(t.img->w, t.img->h, QImage::Format_Alpha8);
        cover.fill(0);
        QPainter gp(&cover);
        gp.setRenderHint(QPainter::Antialiasing, true);
        gp.setTransform(QTransform::fromScale(t.scale, t.scale) * QTransform::fromTranslate(-t.img->ox, -t.img->oy));
        QPen pen(Qt::black, op.lineWidth);
        pen.setCosmetic(true);
        gp.setPen(pen);
        if (op.type == IsPpOp::Grids) {
            for (size_t i = 0; i < scene.solved().size(); ++i) {
                const IsPpSolved &s = scene.solved()[i];
                const double g = std::max(1.0, scene.planes[i].grid);
                QPainterPath clipPath;
                clipPath.addPolygon(s.quad);
                clipPath.closeSubpath();
                gp.save();
                gp.setClipPath(clipPath);
                const QRectF mb = s.metricQuad.boundingRect();
                const int lines = int(mb.width() / g) + int(mb.height() / g);
                if (lines < 4000) {
                    for (double u = std::floor(mb.left() / g) * g; u <= mb.right(); u += g) {
                        bool h = false;
                        const QPolygonF l = imageOutline(scene, int(i), QPolygonF({QPointF(u, mb.top()), QPointF(u, mb.bottom())}), &h);
                        if (!h) gp.drawPolyline(l);
                    }
                    for (double v = std::floor(mb.top() / g) * g; v <= mb.bottom(); v += g) {
                        bool h = false;
                        const QPolygonF l = imageOutline(scene, int(i), QPolygonF({QPointF(mb.left(), v), QPointF(mb.right(), v)}), &h);
                        if (!h) gp.drawPolyline(l);
                    }
                }
                gp.restore();
                gp.drawPolygon(s.quad);
            }
        } else {
            QFont font = gp.font();
            font.setPixelSize(std::max(9, int(12 / t.scale)));
            gp.setFont(font);
            for (const IsPpMeasure &m : measures) {
                const QPointF a = scene.toImage(m.plane, m.a), b = scene.toImage(m.plane, m.b);
                gp.drawLine(a, b);
                const QLineF ln(a, b);
                const QPointF nrm = ln.length() > 0 ? QPointF(-ln.dy(), ln.dx()) / ln.length() * 5.0 : QPointF();
                gp.drawLine(a - nrm, a + nrm);
                gp.drawLine(b - nrm, b + nrm);
                gp.drawText(ln.center() + nrm * 2, QString::number(QLineF(m.a, m.b).length(), 'f', 1));
            }
        }
        gp.end();
        Patch p;
        p.init(QRect(0, 0, t.img->w, t.img->h));
        for (int y = 0; y < t.img->h; ++y) {
            const uchar *row = cover.constScanLine(y);
            for (int x = 0; x < t.img->w; ++x) p.mask[size_t(y) * t.img->w + x] = row[x] / 255.f;
        }
        const float cb = float(op.color.blueF()), cg = float(op.color.greenF()), cr = float(op.color.redF());
        std::fill(p.c[0].begin(), p.c[0].end(), cb);
        std::fill(p.c[1].begin(), p.c[1].end(), cg);
        std::fill(p.c[2].begin(), p.c[2].end(), cr);
        std::fill(p.c[3].begin(), p.c[3].end(), 1.f);
        return composite(p, *t.img, 100.0);
    }

    // ---- floating selection
    const QPolygonF corners = floatCorners(op, clipboard);
    QPolygonF grownCorners;
    {
        const QPointF c = op.dstCenter;
        for (const QPointF &p : corners) {
            const QPointF d = p - c;
            const double l = std::hypot(d.x(), d.y());
            grownCorners << (l > 0 ? p + d / l * (op.feather * 1.5 + 1) : p);
        }
    }
    bool horizon = false;
    const QPolygonF outline = imageOutline(scene, op.dstPlane, grownCorners, &horizon);
    const QRect box = horizon ? QRect(0, 0, t.img->w, t.img->h) : bufferBounds(t, outline, 2);
    if (box.isEmpty()) return QRect();

    QSizeF size = op.srcRect.size();
    if (op.fromClipboard && size.isEmpty()) size = clipboard.size();
    const double hw = size.width() * 0.5, hh = size.height() * 0.5;
    QTransform toLocal;   // dst metric -> content local (unscaled source units, centred)
    toLocal.translate(op.dstCenter.x(), op.dstCenter.y());
    toLocal.rotate(op.rotation);
    toLocal.scale((op.flip ? -1 : 1) * op.scale, (op.flop ? -1 : 1) * op.scale);
    toLocal = toLocal.inverted();

    IsPlanes clipPlanes;
    IsPlanes snap;
    if (op.fromClipboard) {
        if (clipboard.isNull()) return QRect();
        IsPp::fromQImage(clipboard, clipPlanes);
    } else {
        if (op.srcPlane < 0 || op.srcPlane >= int(scene.solved().size())) return QRect();
        bool h2 = false;
        const QPolygonF srcOutline = imageOutline(scene, op.srcPlane, QPolygonF(op.srcRect.adjusted(-2, -2, 2, 2)), &h2);
        snap = snapshot(*t.img, h2 ? QRect(0, 0, t.img->w, t.img->h) : bufferBounds(t, srcOutline, 3));
        if (snap.w == 0) return QRect();
    }

    const QPolygonF clipQuad = (op.clip && op.dstPlane >= 0) ? scene.solved()[size_t(op.dstPlane)].quad : QPolygonF();
    const double fe = std::max(0.0, op.feather);
    const QPointF srcCenter = op.srcRect.center();

    Patch p;
    p.init(box);
    isParallelFor(box.height(), [&](int y0, int y1) {
        for (int yy = y0; yy < y1; ++yy) {
            const int y = box.top() + yy;
            for (int x = box.left(); x <= box.right(); ++x) {
                const QPointF ip = t.toImage(x + 0.5, y + 0.5);
                if (!clipQuad.isEmpty() && !clipQuad.containsPoint(ip, Qt::OddEvenFill)) continue;
                QPointF m;
                if (!scene.toMetric(op.dstPlane, ip, &m)) continue;
                const QPointF l = toLocal.map(m);
                const double inside = std::min(std::min(l.x() + hw, hw - l.x()), std::min(l.y() + hh, hh - l.y()));
                if (inside <= 0) continue;
                const float a = fe > 0.01 ? float(clamp01(inside / fe)) : 1.f;
                float px[4];
                bool ok;
                if (op.fromClipboard) {
                    const QPointF s = l + QPointF(hw, hh) + (op.srcRect.isEmpty() ? QPointF() : op.srcRect.topLeft());
                    ok = sample(clipPlanes, s.x(), s.y(), px);
                } else {
                    const QPointF sImg = scene.toImage(op.srcPlane, srcCenter + l);
                    const QPointF b = t.toBuffer(sImg);
                    ok = std::isfinite(b.x()) && sample(snap, b.x(), b.y(), px);
                }
                if (!ok) continue;
                const size_t i = p.idx(x, y);
                p.mask[i] = a;
                for (int ch = 0; ch < 4; ++ch) p.c[ch][i] = px[ch];
            }
        }
    }, 4);

    if (op.heal > 0) {
        const int g = std::max(4, std::max(box.width(), box.height()) / 2);
        const QRect grown = box.adjusted(-g, -g, g, g) & QRect(0, 0, t.img->w, t.img->h);
        Patch big;
        big.init(grown);
        for (int y = box.top(); y <= box.bottom(); ++y) {
            for (int x = box.left(); x <= box.right(); ++x) {
                const size_t a = p.idx(x, y), b = big.idx(x, y);
                big.mask[b] = p.mask[a];
                for (int ch = 0; ch < 4; ++ch) big.c[ch][b] = p.c[ch][a];
            }
        }
        heal(big, *t.img, op.heal);
        composite(big, *t.img, op.opacity);
        return box;
    }
    return composite(p, *t.img, op.opacity);
}

void IsPp::fromQImage(const QImage &src, IsPlanes &dst)
{
    const QImage img = src.convertToFormat(QImage::Format_ARGB32);
    dst.resize(img.width(), img.height());
    dst.ox = dst.oy = 0;
    for (int y = 0; y < img.height(); ++y) {
        const QRgb *row = reinterpret_cast<const QRgb *>(img.constScanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            const QRgb c = row[x];
            dst.at(0, x, y) = quint16(qBlue(c) * 257);
            dst.at(1, x, y) = quint16(qGreen(c) * 257);
            dst.at(2, x, y) = quint16(qRed(c) * 257);
            dst.at(3, x, y) = quint16(qAlpha(c) * 257);
        }
    }
}

QImage IsPp::toQImage(const IsPlanes &src)
{
    QImage img(src.w, src.h, QImage::Format_ARGB32);
    for (int y = 0; y < src.h; ++y) {
        QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < src.w; ++x) {
            row[x] = qRgba(src.at(2, x, y) >> 8, src.at(1, x, y) >> 8, src.at(0, x, y) >> 8, src.at(3, x, y) >> 8);
        }
    }
    return img;
}
