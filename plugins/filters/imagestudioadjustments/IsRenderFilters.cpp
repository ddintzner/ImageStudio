/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "IsRenderFilters.h"
#include "IsFieldsWidget.h"

#include <QImage>
#include <QKeyEvent>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QRadialGradient>
#include <QtMath>

#include <cmath>
#include <functional>

#include <filter/kis_filter_category_ids.h>
#include <kis_default_bounds_base.h>
#include <kis_lod_transform.h>
#include <kis_paint_device.h>

using namespace IsFields;
using Planes = IsPlaneFilter::Planes;

namespace {

double cfg(const KisFilterConfigurationSP c, const char *k, double d) { return c ? c->getDouble(k, d) : d; }
int cfgi(const KisFilterConfigurationSP c, const char *k, int d) { return c ? c->getInt(k, d) : d; }

/// small seeded generator (same sequence on every tile)
struct Rng {
    quint32 s;
    explicit Rng(quint32 seed) : s(seed * 2654435761u + 0x9E3779B9u) { if (!s) s = 1; }
    double next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (s & 0xFFFFFF) / 16777216.0; }
    double range(double a, double b) { return a + (b - a) * next(); }
};

QColor shade(const QColor &c, double f)
{
    return QColor::fromRgbF(qBound(0.0, c.redF() * f, 1.0), qBound(0.0, c.greenF() * f, 1.0), qBound(0.0, c.blueF() * f, 1.0), c.alphaF());
}
QColor mixColor(const QColor &a, const QColor &b, double t)
{
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t, a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF() + (b.blueF() - a.blueF()) * t, a.alphaF() + (b.alphaF() - a.alphaF()) * t);
}
inline QPointF dirOf(double deg) { const double a = qDegreesToRadians(deg); return {std::sin(a), -std::cos(a)}; }   // 0 = up

/// tapered, slightly bent limb from \p a to \p b
void limb(QPainter &p, QPointF a, QPointF b, double w0, double w1, double bend, const QColor &col, const QPointF &light)
{
    const QPointF d = b - a;
    const double len = std::hypot(d.x(), d.y());
    if (len < 1e-6) return;
    const QPointF n(-d.y() / len, d.x() / len);
    const QPointF c = (a + b) / 2 + n * bend * len;
    QPainterPath path;
    path.moveTo(a + n * w0 / 2);
    path.quadTo(c + n * (w0 + w1) / 4, b + n * w1 / 2);
    path.lineTo(b - n * w1 / 2);
    path.quadTo(c - n * (w0 + w1) / 4, a - n * w0 / 2);
    path.closeSubpath();
    p.fillPath(path, col);
    if (w0 > 2.5) {   // light side
        const double side = (n.x() * light.x() + n.y() * light.y()) >= 0 ? 1.0 : -1.0;
        QPainterPath hl;
        hl.moveTo(a + n * side * w0 * 0.25);
        hl.quadTo(c + n * side * (w0 + w1) * 0.12, b + n * side * w1 * 0.25);
        p.strokePath(hl, QPen(shade(col, 1.35), std::max(0.6, w1 * 0.3), Qt::SolidLine, Qt::RoundCap));
    }
}

// ================================================================== Tree

struct TreeStyle {
    QColor bark, leafA, leafB;
    int kids;
    double spread, ratio, droop;
    int leaf;   // 0 round, 1 needle, 2 long, 3 blossom
    int form;   // 0 broadleaf, 1 conifer, 2 palm, 3 dead
    double narrow;
};

TreeStyle treeStyle(int t)
{
    switch (t) {
    case 1: return {QColor(95, 60, 40), QColor(200, 60, 30), QColor(240, 150, 40), 3, 32, 0.72, 0.0, 0, 0, 1.0};      // Maple
    case 2: return {QColor(230, 228, 220), QColor(120, 170, 60), QColor(170, 200, 80), 2, 24, 0.75, 0.0, 0, 0, 0.8};  // Birch
    case 3: return {QColor(90, 55, 50), QColor(245, 180, 200), QColor(255, 225, 235), 3, 38, 0.7, 0.0, 3, 0, 1.0};    // Cherry Blossom
    case 4: return {QColor(100, 70, 45), QColor(70, 130, 50), QColor(110, 160, 60), 3, 40, 0.68, 0.0, 0, 0, 1.1};     // Apple
    case 5: return {QColor(90, 75, 50), QColor(120, 160, 60), QColor(160, 190, 90), 3, 50, 0.7, 0.55, 2, 0, 1.0};     // Willow
    case 6: return {QColor(85, 55, 35), QColor(30, 80, 40), QColor(50, 110, 55), 2, 0, 0, 0, 1, 1, 1.0};               // Pine
    case 7: return {QColor(80, 55, 35), QColor(30, 75, 45), QColor(45, 100, 60), 2, 0, 0, 0, 1, 1, 0.45};              // Cypress
    case 8: return {QColor(130, 100, 65), QColor(60, 130, 50), QColor(100, 160, 60), 2, 0, 0, 0, 2, 2, 1.0};           // Palm
    case 9: return {QColor(80, 70, 60), QColor(), QColor(), 2, 34, 0.74, 0.0, 0, 3, 1.0};                              // Dead Tree
    default: return {QColor(90, 62, 40), QColor(50, 105, 40), QColor(95, 145, 55), 3, 36, 0.7, 0.0, 0, 0, 1.0};      // Oak
    }
}

void drawLeaf(QPainter &p, QPointF at, double size, double angle, const TreeStyle &st, Rng &r, const QPointF &light, const QPointF &fromCentre)
{
    QColor c = mixColor(st.leafA, st.leafB, r.next());
    const double lit = (fromCentre.x() * light.x() + fromCentre.y() * light.y());
    c = shade(c, 0.85 + 0.3 * qBound(-1.0, lit, 1.0));
    p.save();
    p.translate(at);
    p.rotate(angle);
    p.setPen(Qt::NoPen);
    p.setBrush(c);
    switch (st.leaf) {
    case 1: p.setPen(QPen(c, std::max(0.6, size * 0.12))); p.drawLine(QPointF(0, 0), QPointF(0, -size * 1.4)); break;
    case 2: p.drawEllipse(QPointF(0, size), size * 0.18, size * 1.1); break;
    case 3:
        for (int k = 0; k < 5; ++k) { p.rotate(72); p.drawEllipse(QPointF(0, -size * 0.45), size * 0.32, size * 0.45); }
        p.setBrush(QColor(250, 220, 120));
        p.drawEllipse(QPointF(0, 0), size * 0.15, size * 0.15);
        break;
    default: p.drawEllipse(QPointF(0, 0), size * 0.42, size * 0.62); break;
    }
    p.restore();
}

void broadleaf(QPainter &p, QPointF at, double ang, double len, double thick, int depth, const TreeStyle &st,
               Rng &r, double leafAmt, double leafSize, const QPointF &light, const QPointF &centre, bool leaves)
{
    QPointF d = dirOf(ang);
    if (st.droop > 0) d += QPointF(0, st.droop * (6 - depth) * 0.18);
    const double dl = std::hypot(d.x(), d.y());
    const QPointF end = at + d / dl * len;
    limb(p, at, end, thick, thick * 0.66, r.range(-0.12, 0.12), st.bark, light);
    if (depth <= 0 || len < 2) {
        if (leaves) {
            const int n = int(std::lround(leafAmt * 9));
            for (int i = 0; i < n; ++i) {
                const QPointF o(r.range(-1, 1) * leafSize * 1.8, r.range(-1, 1) * leafSize * 1.8);
                const QPointF fc = end + o - centre;
                const double fl = std::max(1e-6, std::hypot(fc.x(), fc.y()));
                drawLeaf(p, end + o, leafSize * r.range(0.75, 1.2), r.range(0, 360), st, r, light, fc / fl);
            }
        }
        return;
    }
    for (int i = 0; i < st.kids; ++i) {
        const double t = st.kids == 1 ? 0.0 : double(i) / (st.kids - 1) - 0.5;
        const double a = ang + st.spread * 2 * t * r.range(0.7, 1.3) * st.narrow + r.range(-8, 8);
        broadleaf(p, end, a, len * st.ratio * r.range(0.8, 1.1), thick * 0.66, depth - 1, st, r, leafAmt, leafSize, light, centre, leaves);
    }
}

void drawTree(QPainter &p, const QRectF &canvas, const KisFilterConfigurationSP c)
{
    const TreeStyle st = treeStyle(cfgi(c, "type", 0));
    Rng r(quint32(cfgi(c, "arrangement", 1)) * 7919u + 13u);
    const double H = canvas.height();
    const double heightF = cfg(c, "branch_height", 100) / 100.0, thickF = cfg(c, "branch_thickness", 100) / 100.0;
    const double leafAmt = cfg(c, "leaves_amount", 100) / 100.0, leafSize = cfg(c, "leaves_size", 100) / 100.0 * 0.012 * H;
    const int lightDir = qBound(1, cfgi(c, "light", 3), 5);
    const QPointF light = dirOf(-60 + (lightDir - 1) * 30.0);
    const QPointF base(canvas.center().x(), canvas.bottom() - 0.03 * H);
    const double trunk = 0.22 * H * heightF, thick = 0.035 * H * thickF;
    p.setRenderHint(QPainter::Antialiasing);
    switch (st.form) {
    case 1: {   // conifer: straight trunk, tiers of drooping branches with needles
        const double top = trunk * 3.1;
        limb(p, base, base + QPointF(0, -top), thick, thick * 0.15, 0, st.bark, light);
        const int tiers = 16;
        for (int k = 0; k < tiers; ++k) {
            const double t = 0.18 + 0.82 * k / double(tiers - 1);
            const QPointF at = base + QPointF(0, -top * t);
            const double bl = top * 0.42 * st.narrow * (1.0 - t) * r.range(0.85, 1.1) + top * 0.03;
            for (int side = -1; side <= 1; side += 2) {
                const double a = side * r.range(95, 115);
                const QPointF end = at + dirOf(a) * bl + QPointF(0, bl * 0.25);
                limb(p, at, end, thick * 0.25 * (1 - t) + 1, 0.8, 0.05 * side, st.bark, light);
                if (leafAmt > 0) {
                    const int n = int(bl / std::max(1.0, leafSize * 0.6) * leafAmt) + 1;
                    for (int i = 0; i < n; ++i) {
                        const double s = r.next();
                        const QPointF q = at + (end - at) * s + QPointF(r.range(-1, 1), r.range(-1, 1)) * leafSize * 0.6;
                        drawLeaf(p, q, leafSize * r.range(0.8, 1.2), side * r.range(40, 140), st, r, light, QPointF(side, -0.3));
                    }
                }
            }
        }
        break;
    }
    case 2: {   // palm: curved ringed trunk and fronds
        const QPointF top = base + QPointF(trunk * 0.35, -trunk * 2.6);
        QPainterPath spine;
        spine.moveTo(base);
        spine.quadTo(base + QPointF(-trunk * 0.1, -trunk * 1.3), top);
        const int segs = 22;
        for (int i = 0; i < segs; ++i) {
            const QPointF a = spine.pointAtPercent(double(i) / segs), b = spine.pointAtPercent(double(i + 1) / segs);
            const double w = thick * (1.0 - 0.45 * i / segs);
            limb(p, a, b, w, w * 0.95, 0, i % 2 ? st.bark : shade(st.bark, 0.85), light);
        }
        const int fronds = 9;
        for (int f = 0; f < fronds; ++f) {
            const double a = -150 + 300.0 * f / (fronds - 1) + r.range(-8, 8);
            const double fl = trunk * r.range(0.9, 1.25);
            QPainterPath fp;
            const QPointF tip = top + dirOf(a) * fl + QPointF(0, fl * 0.45 * std::abs(std::sin(qDegreesToRadians(a))));
            const QPointF ctrl = top + dirOf(a) * fl * 0.6 + QPointF(0, -fl * 0.15);
            fp.moveTo(top);
            fp.quadTo(ctrl, tip);
            p.strokePath(fp, QPen(shade(st.leafA, 0.8), std::max(1.0, thick * 0.12), Qt::SolidLine, Qt::RoundCap));
            if (leafAmt > 0) {
                const int n = int(28 * leafAmt);
                for (int i = 1; i < n; ++i) {
                    const double t = double(i) / n;
                    const QPointF q = fp.pointAtPercent(t);
                    const double ang = fp.angleAtPercent(t);
                    for (int side = -1; side <= 1; side += 2) {
                        const QPointF leafDir = QPointF(std::cos(qDegreesToRadians(-ang + side * 70)), std::sin(qDegreesToRadians(-ang + side * 70)));
                        const double ll = leafSize * 2.2 * (1 - 0.6 * t) * leafAmt;
                        p.setPen(QPen(mixColor(st.leafA, st.leafB, r.next()), std::max(0.8, leafSize * 0.25), Qt::SolidLine, Qt::RoundCap));
                        p.drawLine(q, q + leafDir * ll + QPointF(0, ll * 0.35));
                    }
                }
            }
        }
        break;
    }
    default: {
        const QPointF centre = base + QPointF(0, -trunk * 2.2);
        const int depth = st.form == 3 ? 7 : 6;
        broadleaf(p, base, r.range(-3, 3), trunk, thick, depth, st, r, leafAmt, leafSize, light, centre, st.form != 3 && leafAmt > 0);
        break;
    }
    }
}

// ================================================================== Picture Frame

QColor menuColor(int set, int i)
{
    static const QColor vines[] = {QColor(70, 110, 45), QColor(110, 75, 45), QColor(200, 160, 60), QColor(30, 30, 30), QColor(240, 240, 235)};
    static const QColor flowers[] = {QColor(240, 150, 185), QColor(210, 40, 50), QColor(250, 250, 245), QColor(250, 210, 60), QColor(150, 80, 190), QColor(80, 130, 230)};
    static const QColor leaves[] = {QColor(70, 140, 55), QColor(140, 190, 80), QColor(210, 120, 40), QColor(35, 85, 40)};
    switch (set) {
    case 0: return vines[qBound(0, i, 4)];
    case 1: return flowers[qBound(0, i, 5)];
    default: return leaves[qBound(0, i, 3)];
    }
}

void drawFrame(QPainter &p, const QRectF &canvas, const KisFilterConfigurationSP c)
{
    const int type = cfgi(c, "frame", 1);
    const double m0 = std::min(canvas.width(), canvas.height());
    const double margin = cfg(c, "margin", 10) / 100.0 * 0.15 * m0 + 0.01 * m0;
    const double size = (0.25 + cfg(c, "size", 50) / 100.0) * 0.04 * m0;
    const int nFlowers = 4 + int(cfg(c, "flowers", 30) / 100.0 * 40);
    const QColor vine = menuColor(0, cfgi(c, "vine_color", 0)), flower = menuColor(1, cfgi(c, "flower_color", 0)), leaf = menuColor(2, cfgi(c, "leaf_color", 0));
    Rng r(quint32(cfgi(c, "arrangement", 1)) * 104729u + 7u);
    const QRectF rect = canvas.adjusted(margin, margin, -margin, -margin);
    p.setRenderHint(QPainter::Antialiasing);

    // the frame path, walked by length
    QPainterPath frame;
    frame.addRect(rect);
    const double per = frame.length();
    auto at = [&](double s, QPointF &pos, QPointF &n) {
        double t = frame.percentAtLength(std::fmod(s + per, per));
        pos = frame.pointAtPercent(t);
        const double a = qDegreesToRadians(frame.angleAtPercent(t));
        n = QPointF(std::sin(a), std::cos(a));   // left normal of the walking direction (y down)
    };
    auto leafAt = [&](QPointF pos, double angle, double s, const QColor &col) {
        p.save();
        p.translate(pos);
        p.rotate(angle);
        QPainterPath lp;
        lp.moveTo(0, 0);
        lp.quadTo(s * 0.55, -s * 0.5, 0, -s * 1.3);
        lp.quadTo(-s * 0.55, -s * 0.5, 0, 0);
        p.fillPath(lp, col);
        p.setPen(QPen(shade(col, 0.7), std::max(0.5, s * 0.06)));
        p.drawLine(QPointF(0, 0), QPointF(0, -s * 1.1));
        p.restore();
    };
    auto flowerAt = [&](QPointF pos, double s) {
        p.save();
        p.translate(pos);
        p.rotate(r.range(0, 72));
        p.setPen(Qt::NoPen);
        for (int k = 0; k < 5; ++k) {
            p.rotate(72);
            p.setBrush(mixColor(flower, Qt::white, 0.15 * r.next()));
            p.drawEllipse(QPointF(0, -s * 0.55), s * 0.38, s * 0.55);
        }
        p.setBrush(QColor(250, 215, 90));
        p.drawEllipse(QPointF(0, 0), s * 0.22, s * 0.22);
        p.restore();
    };
    auto wavyVine = [&](double amp, double wave) {
        QPainterPath v;
        const int steps = int(per / 3);
        for (int i = 0; i <= steps; ++i) {
            const double s = per * i / steps;
            QPointF pos, n;
            at(s, pos, n);
            const QPointF q = pos + n * amp * std::sin(s / wave * 2 * M_PI);
            if (i == 0) v.moveTo(q); else v.lineTo(q);
        }
        p.strokePath(v, QPen(vine, std::max(1.0, size * 0.18), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    };

    switch (type) {
    case 0: case 1: case 2: {   // Vine with Leaves / Flowers / Leaf Garland
        const double wave = size * 7;
        if (type != 2) wavyVine(size * 0.6, wave);
        const double step = type == 2 ? size * 0.9 : wave / 2;
        int k = 0;
        for (double s = 0; s < per; s += step, ++k) {
            QPointF pos, n;
            at(s, pos, n);
            const double side = (k % 2) ? 1 : -1;
            const QPointF q = pos + n * size * 0.6 * std::sin(s / wave * 2 * M_PI);
            const double ang = qRadiansToDegrees(std::atan2(n.y(), n.x())) + 90 + side * r.range(35, 65);
            leafAt(q, ang, size * (type == 2 ? 1.4 : 1.0) * r.range(0.8, 1.15), mixColor(leaf, shade(leaf, 0.7), r.next() * 0.5));
        }
        if (type == 1) {
            for (int i = 0; i < nFlowers; ++i) {
                QPointF pos, n;
                at(per * (i + r.range(-0.2, 0.2)) / nFlowers, pos, n);
                flowerAt(pos, size * r.range(0.9, 1.3));
            }
        }
        break;
    }
    case 3: {   // Ivy Corners
        const QPointF corners[4] = {rect.topLeft(), rect.topRight(), rect.bottomRight(), rect.bottomLeft()};
        for (int ci = 0; ci < 4; ++ci) {
            const QPointF cc = corners[ci];
            const QPointF inward = (rect.center() - cc) / std::hypot(rect.center().x() - cc.x(), rect.center().y() - cc.y());
            for (int b = 0; b < 3; ++b) {
                QPainterPath v;
                v.moveTo(cc);
                const double reach = size * r.range(6, 11);
                const QPointF along = b == 0 ? QPointF(inward.x() > 0 ? 1 : -1, 0) : b == 1 ? QPointF(0, inward.y() > 0 ? 1 : -1) : inward;
                const QPointF endp = cc + along * reach;
                v.quadTo(cc + along * reach * 0.5 + QPointF(-along.y(), along.x()) * size * 1.5, endp);
                p.strokePath(v, QPen(vine, std::max(1.0, size * 0.16), Qt::SolidLine, Qt::RoundCap));
                for (int i = 1; i < 7; ++i) {
                    const double t = i / 7.0;
                    leafAt(v.pointAtPercent(t), -v.angleAtPercent(t) + 90 + (i % 2 ? 50 : -50), size * (1.1 - t * 0.5), leaf);
                }
            }
        }
        break;
    }
    case 4: {   // Double Line
        p.setPen(QPen(vine, std::max(1.0, size * 0.2)));
        p.setBrush(Qt::NoBrush);
        p.drawRect(rect);
        p.drawRect(rect.adjusted(size, size, -size, -size));
        p.setBrush(vine);
        for (const QPointF &cp : {rect.topLeft(), rect.topRight(), rect.bottomLeft(), rect.bottomRight()})
            p.drawRect(QRectF(cp - QPointF(size * 0.5, size * 0.5), QSizeF(size, size)).translated((rect.center() - cp).x() > 0 ? size * 0.5 : -size * 0.5,
                                                                                                 (rect.center() - cp).y() > 0 ? size * 0.5 : -size * 0.5));
        break;
    }
    case 5: {   // Rope
        const double step = size * 0.55;
        for (double s = 0; s < per; s += step) {
            QPointF pos, n;
            at(s, pos, n);
            const QPointF t(-n.y(), n.x());
            p.setPen(QPen(shade(vine, 0.7), std::max(1.0, size * 0.38), Qt::SolidLine, Qt::RoundCap));
            p.drawLine(pos - n * size * 0.4 - t * size * 0.25, pos + n * size * 0.4 + t * size * 0.25);
            p.setPen(QPen(shade(vine, 1.25), std::max(0.6, size * 0.12), Qt::SolidLine, Qt::RoundCap));
            p.drawLine(pos - n * size * 0.3 - t * size * 0.18, pos + n * size * 0.3 + t * size * 0.18);
        }
        break;
    }
    case 6: case 7: {   // Beads / Dotted
        const double step = type == 6 ? size * 1.1 : size * 0.9;
        const double rad = type == 6 ? size * 0.5 : size * 0.22;
        for (double s = 0; s < per; s += step) {
            QPointF pos, n;
            at(s, pos, n);
            if (type == 6) {
                QRadialGradient g(pos - QPointF(rad * 0.35, rad * 0.35), rad * 1.3);
                g.setColorAt(0, shade(vine, 1.8));
                g.setColorAt(1, shade(vine, 0.7));
                p.setBrush(g);
            } else {
                p.setBrush(vine);
            }
            p.setPen(Qt::NoPen);
            p.drawEllipse(pos, rad, rad);
        }
        break;
    }
    case 8: {   // Bamboo
        const double seg = size * 5;
        for (double s = 0; s < per; s += seg) {
            QPointF a, n, b, n2;
            at(s, a, n);
            at(std::min(per, s + seg * 0.95), b, n2);
            limb(p, a, b, size * 0.9, size * 0.9, 0, QColor(160, 170, 70), QPointF(-0.5, -0.8));
            p.setPen(QPen(QColor(110, 120, 45), std::max(1.0, size * 0.15)));
            p.drawLine(b + n2 * size * 0.5, b - n2 * size * 0.5);
        }
        break;
    }
    default: {  // Simple
        p.setPen(QPen(vine, std::max(1.0, size * 0.5), Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
        p.setBrush(Qt::NoBrush);
        p.drawRect(rect);
        break;
    }
    }
}

// ================================================================== Flame

QVector<QPointF> pathFrom(const QString &s)
{
    QVector<QPointF> pts;
    const QStringList v = s.split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (int i = 0; i + 1 < v.size(); i += 2) pts << QPointF(v[i].toDouble(), v[i + 1].toDouble());
    return pts;
}
QString pathTo(const QVector<QPointF> &pts)
{
    QStringList v;
    for (const QPointF &p : pts) v << QString::number(p.x(), 'g', 5) << QString::number(p.y(), 'g', 5);
    return v.join(QLatin1Char(','));
}
const char *defaultFlamePath() { return "0.2,0.8,0.5,0.75,0.8,0.8"; }

struct FlameOpts {
    double length, width, turbulent, jag, opacity, align;
    int lines, style, shape;
    bool randomLength;
};

void oneFlame(QPainter &p, QPointF base, QPointF up, const FlameOpts &o, Rng &r, double lenScale)
{
    const QPointF side(-up.y(), up.x());
    const int n = std::max(3, o.lines);
    base -= up * (1.0 - o.align) * o.width * 0.4 * r.next();
    const double freq = o.style == 1 ? 3.2 : o.style == 2 ? 1.0 : 2.0;
    const double ampK = o.style == 1 ? 0.35 : o.style == 2 ? 0.08 : 0.2;
    for (int j = 0; j < n; ++j) {
        const double t = double(j) / (n - 1) - 0.5;   // -0.5 .. 0.5 across the base
        const double x0 = t * o.width;
        double xend;
        switch (o.shape) {
        case 1: xend = 0; break;                 // To the center
        case 2: xend = x0 * 1.7; break;          // Spread
        case 3: xend = x0 * 0.25; break;         // Oval
        case 4: xend = 0; break;                 // Pointing
        default: xend = x0; break;               // Parallel
        }
        double L = o.length * lenScale * (1.0 - 0.55 * std::pow(std::abs(t) * 2, 1.6));
        if (o.randomLength) L *= r.range(0.75, 1.1);
        const double phase = r.range(0, 2 * M_PI);
        const int m = 26;
        QPainterPath line;
        line.moveTo(base + side * x0);
        QPointF tip;
        for (int k = 1; k <= m; ++k) {
            const double s = double(k) / m;
            double across = x0 + (xend - x0) * s;
            if (o.shape == 3 || o.shape == 4) across += x0 * 0.6 * std::sin(s * M_PI);   // bulge
            across += std::sin(s * freq * 2 * M_PI + phase) * o.width * ampK * o.turbulent * s;
            across += (r.next() - 0.5) * o.jag * o.width * 0.15 * s;
            tip = base + up * (L * s) + side * across;
            line.lineTo(tip);
        }
        // white core at the bottom middle, then yellow, orange and fading red tips
        const double edge = std::abs(t) * 2;
        const double a0 = o.opacity * (0.55 + 0.45 * (1 - edge));
        QLinearGradient g(base + side * x0, base + up * L + side * xend);
        QColor c0 = mixColor(QColor(255, 250, 225), QColor(255, 190, 70), edge);
        QColor c1(255, 200, 70), c2(225, 80, 20), c3(200, 40, 10);
        c0.setAlphaF(qBound(0.0, a0, 1.0));
        c1.setAlphaF(qBound(0.0, a0 * 0.85, 1.0));
        c2.setAlphaF(qBound(0.0, a0 * 0.5, 1.0));
        c3.setAlphaF(0.0);
        g.setColorAt(0, c0);
        g.setColorAt(0.35, c1);
        g.setColorAt(0.75, c2);
        g.setColorAt(1, c3);
        p.strokePath(line, QPen(QBrush(g), std::max(0.8, o.width / n * 1.6), Qt::SolidLine, Qt::FlatCap, Qt::RoundJoin));
        Q_UNUSED(tip);
    }
}

void candle(QPainter &p, QPointF base, const FlameOpts &o, double lenScale)
{
    const double h = o.length * 0.5 * lenScale, w = o.width * 0.35;
    QPainterPath drop;
    drop.moveTo(base + QPointF(0, -h));
    drop.cubicTo(base + QPointF(w * 0.9, -h * 0.45), base + QPointF(w, 0), base);
    drop.cubicTo(base + QPointF(-w, 0), base + QPointF(-w * 0.9, -h * 0.45), base + QPointF(0, -h));
    QRadialGradient g(base + QPointF(0, -h * 0.3), h * 0.8);
    g.setColorAt(0, QColor(255, 255, 240, int(255 * o.opacity)));
    g.setColorAt(0.45, QColor(255, 210, 90, int(230 * o.opacity)));
    g.setColorAt(1, QColor(230, 90, 20, 0));
    p.fillPath(drop, g);
    QRadialGradient glow(base + QPointF(0, -h * 0.4), h * 1.6);
    glow.setColorAt(0, QColor(255, 180, 60, int(70 * o.opacity)));
    glow.setColorAt(1, QColor(255, 120, 20, 0));
    p.setPen(Qt::NoPen);
    p.setBrush(glow);
    p.drawEllipse(base + QPointF(0, -h * 0.4), h * 1.6, h * 1.6);
}

void drawFlame(QPainter &p, const QRectF &canvas, const KisFilterConfigurationSP c, double lod)
{
    QVector<QPointF> pts = pathFrom(c ? c->getString("path", QString::fromLatin1(defaultFlamePath())) : QString::fromLatin1(defaultFlamePath()));
    if (pts.size() < 2) pts = pathFrom(QString::fromLatin1(defaultFlamePath()));
    QPainterPath path;
    for (int i = 0; i < pts.size(); ++i) {
        const QPointF q(canvas.left() + pts[i].x() * canvas.width(), canvas.top() + pts[i].y() * canvas.height());
        if (i == 0) path.moveTo(q); else path.lineTo(q);
    }
    const int type = cfgi(c, "type", 1);
    FlameOpts o;
    o.length = cfg(c, "length", 150) * lod;
    o.width = cfg(c, "width", 40) * lod;
    o.turbulent = cfg(c, "turbulent", 25) / 100.0;
    o.jag = cfg(c, "jag", 0) / 100.0;
    o.opacity = cfg(c, "opacity", 80) / 100.0;
    o.align = cfg(c, "align", 30) / 100.0;
    o.lines = 3 + int(cfg(c, "lines", 30) / 100.0 * 30);
    o.style = cfgi(c, "style", 0);
    o.shape = cfgi(c, "shape", 0);
    o.randomLength = cfgi(c, "random_length", 1) != 0;
    const double angle = cfg(c, "angle", 0);
    const double interval = std::max(2.0, cfg(c, "interval", 30) * lod * (type == 0 ? 0.35 : 1.0));
    Rng r(quint32(cfgi(c, "arrangement", 1)) * 15485863u + 3u);
    p.setRenderHint(QPainter::Antialiasing);
    p.setCompositionMode(QPainter::CompositionMode_Plus);
    const double total = path.length();
    for (double s = 0; s <= total + 1e-6; s += interval) {
        const double t = path.percentAtLength(s);
        const QPointF at = path.pointAtPercent(t);
        const double a = qDegreesToRadians(path.angleAtPercent(t));
        const QPointF tangent(std::cos(a), -std::sin(a));
        const QPointF normal(tangent.y(), -tangent.x());   // left of the walking direction: up for a left-to-right path
        QPointF up = normal;
        switch (type) {
        case 2: up = dirOf(angle); break;
        case 3: up = tangent; break;
        case 4: { const double k = qDegreesToRadians(r.range(-40, 40)); up = QPointF(normal.x() * std::cos(k) - normal.y() * std::sin(k), normal.x() * std::sin(k) + normal.y() * std::cos(k)); break; }
        default: break;
        }
        if (type == 5) {
            p.setCompositionMode(QPainter::CompositionMode_SourceOver);
            candle(p, at, o, 1.0);
            continue;
        }
        oneFlame(p, at, up, o, r, type == 0 ? 1.15 : 1.0);
    }
}

// ================================================================== path picker for Flame

class IsFlamePathView : public QWidget
{
public:
    IsFlamePathView(QWidget *parent, const QImage &thumb)
        : QWidget(parent), m_thumb(thumb)
    {
        const QSize s = thumb.isNull() ? QSize(320, 200) : thumb.size().scaled(320, 200, Qt::KeepAspectRatio);
        setFixedSize(s);
        setCursor(Qt::CrossCursor);
        setFocusPolicy(Qt::StrongFocus);
        setToolTip(i18n("Click to add path points, drag them to move, Delete removes the last one"));
    }
    std::function<void()> changed;
    QVector<QPointF> pts;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(rect(), QColor(58, 58, 58));
        if (!m_thumb.isNull()) p.drawImage(rect(), m_thumb);
        p.setRenderHint(QPainter::Antialiasing);
        QPolygonF poly;
        for (const QPointF &q : pts) poly << QPointF(q.x() * width(), q.y() * height());
        p.setPen(QPen(Qt::black, 3));
        p.drawPolyline(poly);
        p.setPen(QPen(Qt::white, 1.2));
        p.drawPolyline(poly);
        p.setBrush(Qt::white);
        p.setPen(QPen(Qt::black, 1));
        for (const QPointF &q : poly) p.drawRect(QRectF(q - QPointF(3, 3), QSizeF(6, 6)));
        p.setPen(QPen(QColor(40, 40, 40), 1));
        p.setBrush(Qt::NoBrush);
        p.drawRect(rect().adjusted(0, 0, -1, -1));
    }
    void mousePressEvent(QMouseEvent *e) override
    {
        setFocus();
        const QPointF n(e->position().x() / width(), e->position().y() / height());
        m_drag = -1;
        for (int i = 0; i < pts.size(); ++i)
            if (QLineF(QPointF(pts[i].x() * width(), pts[i].y() * height()), e->position()).length() < 7) m_drag = i;
        if (m_drag < 0) {
            pts << QPointF(qBound(0.0, n.x(), 1.0), qBound(0.0, n.y(), 1.0));
            m_drag = pts.size() - 1;
            if (changed) changed();
        }
        update();
    }
    void mouseMoveEvent(QMouseEvent *e) override
    {
        if (m_drag < 0 || !(e->buttons() & Qt::LeftButton)) return;
        pts[m_drag] = QPointF(qBound(0.0, e->position().x() / width(), 1.0), qBound(0.0, e->position().y() / height(), 1.0));
        update();
        if (changed) changed();
    }
    void mouseReleaseEvent(QMouseEvent *) override { m_drag = -1; }
    void keyPressEvent(QKeyEvent *e) override
    {
        if ((e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace) && pts.size() > 2) {
            pts.removeLast();
            update();
            if (changed) changed();
            return;
        }
        QWidget::keyPressEvent(e);
    }

private:
    QImage m_thumb;
    int m_drag = -1;
};

class IsFlameWidget : public IsFieldsWidget
{
public:
    IsFlameWidget(QWidget *parent, const QString &id, const KisPaintDeviceSP dev, const QList<FieldSpec> &f, const QList<ChoiceSpec> &c)
        : IsFieldsWidget(parent, id, f, c)
    {
        QImage thumb;
        if (dev && dev->defaultBounds()) {
            const QRect canvas = dev->defaultBounds()->bounds();
            if (!canvas.isEmpty() && canvas.width() < (1 << 20)) thumb = const_cast<KisPaintDevice *>(dev.data())->createThumbnailUncached(320, 200, canvas);
        }
        m_view = new IsFlamePathView(this, thumb);
        m_view->pts = pathFrom(QString::fromLatin1(defaultFlamePath()));
        m_view->changed = [this]() { Q_EMIT sigConfigurationItemChanged(); };
        QPushButton *reset = new QPushButton(i18n("Reset Path"), this);
        connect(reset, &QPushButton::clicked, this, [this]() {
            m_view->pts = pathFrom(QString::fromLatin1(defaultFlamePath()));
            m_view->update();
            Q_EMIT sigConfigurationItemChanged();
        });
        mainLayout()->insertWidget(0, m_view, 0, Qt::AlignHCenter);
        mainLayout()->insertWidget(1, reset, 0, Qt::AlignRight);
    }
    void setConfiguration(const KisPropertiesConfigurationSP config) override
    {
        IsFieldsWidget::setConfiguration(config);
        const QVector<QPointF> pts = pathFrom(config->getString("path", QString::fromLatin1(defaultFlamePath())));
        if (pts.size() >= 2) m_view->pts = pts;
        m_view->update();
    }
    KisPropertiesConfigurationSP configuration() const override
    {
        KisPropertiesConfigurationSP config = IsFieldsWidget::configuration();
        config->setProperty("path", pathTo(m_view->pts));
        return config;
    }

private:
    IsFlamePathView *m_view;
};

QString renderEntry(IsRenderFilter::Kind k)
{
    switch (k) {
    case IsRenderFilter::Flame: return i18n("Fla&me...");
    case IsRenderFilter::PictureFrame: return i18n("Picture &Frame...");
    case IsRenderFilter::Tree: return i18n("&Tree...");
    }
    return QString();
}

} // namespace

// ================================================================== filter

KoID IsRenderFilter::idFor(Kind kind)
{
    switch (kind) {
    case Flame: return KoID("is_flame", i18n("Flame"));
    case PictureFrame: return KoID("is_picture_frame", i18n("Picture Frame"));
    case Tree: return KoID("is_tree", i18n("Tree"));
    }
    return KoID();
}

QList<IsRenderFilter::Kind> IsRenderFilter::all() { return {Flame, PictureFrame, Tree}; }

IsRenderFilter::IsRenderFilter(Kind kind)
    : IsPlaneFilter(idFor(kind), FiltersCategoryMapId, renderEntry(kind))
    , m_kind(kind)
{
}

KisFilterConfigurationSP IsRenderFilter::defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const
{
    KisFilterConfigurationSP c = factoryConfiguration(resourcesInterface);
    switch (m_kind) {
    case Flame:
        c->setProperty("path", QString::fromLatin1(defaultFlamePath()));
        c->setProperty("type", 1); c->setProperty("length", 150); c->setProperty("width", 40); c->setProperty("angle", 0);
        c->setProperty("interval", 30); c->setProperty("lines", 30); c->setProperty("turbulent", 25); c->setProperty("jag", 0);
        c->setProperty("opacity", 80); c->setProperty("align", 30); c->setProperty("style", 0); c->setProperty("shape", 0);
        c->setProperty("random_length", 1); c->setProperty("arrangement", 1);
        break;
    case PictureFrame:
        c->setProperty("frame", 1); c->setProperty("margin", 10); c->setProperty("size", 50); c->setProperty("arrangement", 1);
        c->setProperty("flowers", 30); c->setProperty("vine_color", 0); c->setProperty("flower_color", 0); c->setProperty("leaf_color", 0);
        break;
    case Tree:
        c->setProperty("type", 0); c->setProperty("light", 3); c->setProperty("leaves_amount", 100); c->setProperty("leaves_size", 100);
        c->setProperty("branch_height", 100); c->setProperty("branch_thickness", 100); c->setProperty("arrangement", 1);
        break;
    }
    return c;
}

KisConfigWidget *IsRenderFilter::createConfigurationWidget(QWidget *parent, const KisPaintDeviceSP dev, bool) const
{
    const QString id = this->id();
    switch (m_kind) {
    case Flame:
        return new IsFlameWidget(parent, id, dev,
            {{"length", i18n("Length:"), i18n("px"), 1, 1000, 0, 2.0, 150, true},
             {"width", i18n("Width:"), i18n("px"), 1, 300, 0, 1.5, 40, true},
             {"angle", i18n("Angle:"), QStringLiteral("°"), -180, 180, 0, 1.0, 0, false},
             {"interval", i18n("Interval:"), i18n("px"), 2, 500, 0, 1.5, 30, true},
             {"lines", i18n("Flame Lines (Complexity):"), QString(), 1, 100, 0, 1.0, 30, true},
             {"turbulent", i18n("Turbulent:"), QString(), 0, 100, 0, 1.0, 25, true},
             {"jag", i18n("Jag:"), QString(), 0, 100, 0, 1.0, 0, true},
             {"opacity", i18n("Opacity:"), QString(), 1, 100, 0, 1.0, 80, true},
             {"align", i18n("Flame Bottom Alignment:"), QString(), 0, 100, 0, 1.0, 30, true},
             {"arrangement", i18n("Arrangement:"), QString(), 1, 100, 0, 1.0, 1, false}},
            {{"type", i18n("Flame Type:"), {i18n("One Flame Along Path"), i18n("Multiple Flames Along Path"), i18n("Multiple Flames One Direction"),
                                            i18n("Multiple Flames Path Directed"), i18n("Multiple Flames Various Angle"), i18n("Candle Light")}, 1},
             {"style", i18n("Flame Style:"), {i18n("Normal"), i18n("Violent"), i18n("Flat")}, 0},
             {"shape", i18n("Flame Shape:"), {i18n("Parallel"), i18n("To the center"), i18n("Spread"), i18n("Oval"), i18n("Pointing")}, 0},
             {"random_length", i18n("Randomize Length"), {i18n("Off"), i18n("On")}, 1}});
    case PictureFrame:
        return new IsFieldsWidget(parent, id,
            {{"margin", i18n("Margin:"), QString(), 0, 100, 0, 1.0, 10, true},
             {"size", i18n("Size:"), QString(), 0, 100, 0, 1.0, 50, true},
             {"flowers", i18n("Number of Flowers:"), QString(), 0, 100, 0, 1.0, 30, true},
             {"arrangement", i18n("Arrangement:"), QString(), 1, 100, 0, 1.0, 1, false}},
            {{"frame", i18n("Frame:"), {i18n("Vine with Leaves"), i18n("Vine with Flowers"), i18n("Leaf Garland"), i18n("Ivy Corners"), i18n("Double Line"),
                                        i18n("Rope"), i18n("Beads"), i18n("Dotted"), i18n("Bamboo"), i18n("Simple")}, 1},
             {"vine_color", i18n("Vine Color:"), {i18n("Green"), i18n("Brown"), i18n("Gold"), i18n("Black"), i18n("White")}, 0},
             {"flower_color", i18n("Flower Color:"), {i18n("Pink"), i18n("Red"), i18n("White"), i18n("Yellow"), i18n("Purple"), i18n("Blue")}, 0},
             {"leaf_color", i18n("Leaf Color:"), {i18n("Green"), i18n("Light Green"), i18n("Autumn"), i18n("Dark Green")}, 0}});
    case Tree:
        return new IsFieldsWidget(parent, id,
            {{"light", i18n("Light Direction:"), QString(), 1, 5, 0, 1.0, 3, true},
             {"leaves_amount", i18n("Leaves Amount:"), QString(), 0, 100, 0, 1.0, 100, true},
             {"leaves_size", i18n("Leaves Size:"), QString(), 0, 200, 0, 1.0, 100, true},
             {"branch_height", i18n("Branches Height:"), QString(), 50, 300, 0, 1.0, 100, true},
             {"branch_thickness", i18n("Branches Thickness:"), QString(), 0, 200, 0, 1.0, 100, true},
             {"arrangement", i18n("Arrangement:"), QString(), 1, 100, 0, 1.0, 1, false}},
            {{"type", i18n("Base Tree Type:"), {i18n("Oak"), i18n("Maple"), i18n("Birch"), i18n("Cherry Blossom"), i18n("Apple"),
                                                i18n("Willow"), i18n("Pine"), i18n("Cypress"), i18n("Palm"), i18n("Dead Tree")}, 0}});
    }
    return nullptr;
}

void IsRenderFilter::run(const Planes &in, Planes &out, int, const KisFilterConfigurationSP config) const
{
    const RunContext &ctx = context();
    const QRectF canvas = !ctx.canvas.isEmpty() ? QRectF(ctx.canvas) : QRectF(in.ox, in.oy, in.w, in.h);
    KisLodTransformScalar t(ctx.lod);
    const double lod = t.scale(1.0);

    QImage art(out.w, out.h, QImage::Format_ARGB32_Premultiplied);
    art.fill(Qt::transparent);
    {
        QPainter p(&art);
        p.translate(-out.ox, -out.oy);
        switch (m_kind) {
        case Flame: drawFlame(p, canvas, config, lod); break;
        case PictureFrame: drawFrame(p, canvas, config); break;
        case Tree: drawTree(p, canvas, config); break;
        }
    }
    // the art over the layer
    const int dx = out.ox - in.ox, dy = out.oy - in.oy;
    for (int y = 0; y < out.h; ++y) {
        const QRgb *row = reinterpret_cast<const QRgb *>(art.constScanLine(y));
        for (int x = 0; x < out.w; ++x) {
            const size_t d = size_t(y) * out.w + x;
            const size_t s = size_t(y + dy) * in.w + (x + dx);
            const double sa = qAlpha(row[x]) / 255.0;
            const double da = in.c[3][s] / 65535.0;
            const double oa = sa + da * (1 - sa);
            if (oa <= 0) { out.c[0][d] = out.c[1][d] = out.c[2][d] = out.c[3][d] = 0; continue; }
            const double src[3] = {qBlue(row[x]) / 255.0, qGreen(row[x]) / 255.0, qRed(row[x]) / 255.0};   // premultiplied
            for (int c = 0; c < 3; ++c) {
                const double dc = in.c[c][s] / 65535.0 * da;
                out.c[c][d] = quint16(qBound(0.0, (src[c] + dc * (1 - sa)) / oa, 1.0) * 65535.0 + 0.5);
            }
            out.c[3][d] = quint16(qBound(0.0, oa, 1.0) * 65535.0 + 0.5);
        }
    }
}
