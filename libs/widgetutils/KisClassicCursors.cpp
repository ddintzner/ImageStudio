/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "KisClassicCursors.h"

#include <QGuiApplication>
#include <QHash>
#include <QPainter>
#include <QPainterPath>
#include <QtMath>
#include <functional>
#include <cmath>

namespace {

const int cursorSize = 32; // logical px

qreal screenRatio()
{
    return qGuiApp ? qMax(qreal(1.0), qGuiApp->devicePixelRatio()) : qreal(1.0);
}

QPixmap blankPixmap(qreal dpr)
{
    QPixmap pm(qCeil(cursorSize * dpr), qCeil(cursorSize * dpr));
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    return pm;
}

// draw a shape the classic way: 1 px white rim around a black body
void paintRimmed(QPainter &p, const QPainterPath &body, const QPainterPath &strokes,
                 const QColor &fill = Qt::black, qreal rimWidth = 3.0)
{
    p.setRenderHint(QPainter::Antialiasing, true);

    // white rim
    QPen rim(Qt::white, rimWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(rim);
    p.setBrush(Qt::white);
    p.drawPath(body);
    p.setBrush(Qt::NoBrush);
    p.drawPath(strokes);

    // body
    p.setPen(QPen(Qt::black, 1.0, Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin));
    p.setBrush(fill);
    p.drawPath(body);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(Qt::black, 1.2, Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin));
    p.drawPath(strokes);
}

// filled arrowhead with its tip at @p tip, pointing along @p dir (unit)
QPainterPath arrowHead(const QPointF &tip, const QPointF &dir, qreal length, qreal halfWidth)
{
    const QPointF n(-dir.y(), dir.x());
    const QPointF base = tip - dir * length;
    QPainterPath path;
    path.moveTo(tip);
    path.lineTo(base + n * halfWidth);
    path.lineTo(base - n * halfWidth);
    path.closeSubpath();
    return path;
}

QPointF unit(qreal degrees)
{
    const qreal r = qDegreesToRadians(degrees);
    return QPointF(std::cos(r), std::sin(r));
}

// classic pointer outline, tip at (x, y)
QPainterPath pointerPath(qreal x, qreal y)
{
    QPainterPath path;
    path.moveTo(x, y);
    path.lineTo(x, y + 15.5);
    path.lineTo(x + 3.6, y + 12.2);
    path.lineTo(x + 6.2, y + 17.8);
    path.lineTo(x + 8.4, y + 16.8);
    path.lineTo(x + 5.9, y + 11.4);
    path.lineTo(x + 10.8, y + 11.4);
    path.closeSubpath();
    return path;
}

QCursor cached(const QString &key, std::function<QPixmap(qreal)> make, int hx, int hy)
{
    static QHash<QString, QCursor> cache;
    const qreal dpr = screenRatio();
    const QString k = key + QString("@%1").arg(dpr);
    auto it = cache.constFind(k);
    if (it != cache.constEnd()) return *it;
    const QCursor c(make(dpr), hx, hy);
    cache.insert(k, c);
    return c;
}

int roundAngle(qreal a, int step)
{
    int r = qRound(a / step) * step;
    r %= 360;
    if (r < 0) r += 360;
    return r;
}

}

QPixmap KisClassicCursors::scalePixmap(qreal angle, qreal dpr)
{
    QPixmap pm = blankPixmap(dpr);
    QPainter p(&pm);
    const QPointF c(centerHotSpot, centerHotSpot);
    const QPointF d = unit(angle);
    const qreal half = 9.5;   // tip to center
    const qreal head = 5.0;

    QPainterPath body;
    body.addPath(arrowHead(c + d * half, d, head, 3.6));
    body.addPath(arrowHead(c - d * half, -d, head, 3.6));
    QPainterPath shaft;
    shaft.moveTo(c + d * (half - head + 0.5));
    shaft.lineTo(c - d * (half - head + 0.5));

    paintRimmed(p, body, shaft);
    return pm;
}

QPixmap KisClassicCursors::rotatePixmap(qreal outwardAngle, qreal dpr)
{
    QPixmap pm = blankPixmap(dpr);
    QPainter p(&pm);
    const QPointF hot(centerHotSpot, centerHotSpot);
    const QPointF u = unit(outwardAngle);
    const qreal radius = 13.0;
    const qreal span = 42.0; // degrees each side of the middle
    const QPointF center = hot - u * radius;

    // the arc, bulging outward through the hot spot
    QPainterPath arc;
    const int steps = 16;
    QPointF first, last;
    for (int i = 0; i <= steps; ++i) {
        const qreal a = outwardAngle - span + 2.0 * span * i / steps;
        const QPointF pt = center + unit(a) * radius;
        if (i == 0) { arc.moveTo(pt); first = pt; } else { arc.lineTo(pt); }
        last = pt;
    }

    // heads at both ends, along the tangent, pointing away from the middle
    const qreal a0 = outwardAngle - span;
    const qreal a1 = outwardAngle + span;
    const QPointF t0 = unit(a0 - 90.0); // tangent at the start, away from the middle
    const QPointF t1 = unit(a1 + 90.0); // tangent at the end, away from the middle
    QPainterPath body;
    body.addPath(arrowHead(first + t0 * 4.0, t0, 4.8, 3.4));
    body.addPath(arrowHead(last + t1 * 4.0, t1, 4.8, 3.4));

    paintRimmed(p, body, arc);
    return pm;
}

QPixmap KisClassicCursors::arrowPixmap(qreal dpr)
{
    QPixmap pm = blankPixmap(dpr);
    QPainter p(&pm);
    paintRimmed(p, pointerPath(1.5, 1.5), QPainterPath(), Qt::black);
    return pm;
}

QPixmap KisClassicCursors::movePixmap(qreal dpr)
{
    QPixmap pm = blankPixmap(dpr);
    QPainter p(&pm);

    // tailless arrowhead with a notch in its base, tip at the hot spot
    const qreal x = 1.5, y = 1.5;
    QPainterPath head;
    head.moveTo(x, y);
    head.lineTo(x, y + 16.0);
    head.lineTo(x + 5.0, y + 12.0);
    head.lineTo(x + 11.2, y + 11.2);
    head.closeSubpath();
    paintRimmed(p, head, QPainterPath(), Qt::black);

    // four-way arrow badge below-right of the arrowhead
    const QPointF c(19.0, 19.0);
    const qreal reach = 8.0;  // center to each arrow tip
    const qreal len = 3.6;    // arrowhead length
    const qreal stem = 0.45;  // half the shaft width
    QPainterPath badge;
    badge.setFillRule(Qt::WindingFill);
    const QPointF dirs[4] = {QPointF(1, 0), QPointF(-1, 0), QPointF(0, 1), QPointF(0, -1)};
    for (const QPointF &d : dirs) {
        badge.addPath(arrowHead(c + d * reach, d, len, 2.4));
    }
    badge.addRect(QRectF(c.x() - reach + len - 0.3, c.y() - stem, 2 * (reach - len + 0.3), 2 * stem));
    badge.addRect(QRectF(c.x() - stem, c.y() - reach + len - 0.3, 2 * stem, 2 * (reach - len + 0.3)));
    // a thinner rim than the arrowhead's keeps the badge light at 150%+
    paintRimmed(p, badge.simplified(), QPainterPath(), Qt::black, qMax(qreal(2.0), 3.0 / dpr));
    return pm;
}

QPixmap KisClassicCursors::distortPixmap(qreal dpr)
{
    QPixmap pm = blankPixmap(dpr);
    QPainter p(&pm);
    paintRimmed(p, pointerPath(1.5, 1.5), QPainterPath(), QColor(200, 200, 200));
    return pm;
}

QPixmap KisClassicCursors::skewPixmap(qreal edgeAngle, qreal dpr)
{
    QPixmap pm = blankPixmap(dpr);
    QPainter p(&pm);
    paintRimmed(p, pointerPath(1.5, 1.5), QPainterPath(), QColor(200, 200, 200));

    // small double arrow below-right of the pointer, along the edge
    const QPointF c(21.0, 22.0);
    const QPointF d = unit(edgeAngle);
    const qreal half = 6.5;
    QPainterPath body;
    body.addPath(arrowHead(c + d * half, d, 3.5, 2.8));
    body.addPath(arrowHead(c - d * half, -d, 3.5, 2.8));
    QPainterPath shaft;
    shaft.moveTo(c + d * (half - 3.0));
    shaft.lineTo(c - d * (half - 3.0));
    paintRimmed(p, body, shaft);
    return pm;
}

QCursor KisClassicCursors::scale(qreal angle)
{
    // a double arrow looks the same both ways round
    int a = roundAngle(angle, 5) % 180;
    return cached(QString("scale%1").arg(a), [a](qreal dpr) { return scalePixmap(a, dpr); },
                  centerHotSpot, centerHotSpot);
}

QCursor KisClassicCursors::rotate(qreal outwardAngle)
{
    const int a = roundAngle(outwardAngle, 15);
    return cached(QString("rotate%1").arg(a), [a](qreal dpr) { return rotatePixmap(a, dpr); },
                  centerHotSpot, centerHotSpot);
}

QCursor KisClassicCursors::distort()
{
    return cached("distort", [](qreal dpr) { return distortPixmap(dpr); }, 2, 2);
}

QCursor KisClassicCursors::skew(qreal edgeAngle)
{
    const int a = roundAngle(edgeAngle, 5) % 180;
    return cached(QString("skew%1").arg(a), [a](qreal dpr) { return skewPixmap(a, dpr); }, 2, 2);
}

QCursor KisClassicCursors::move()
{
    return cached("move", [](qreal dpr) { return movePixmap(dpr); }, 2, 2);
}

QCursor KisClassicCursors::arrow()
{
    return cached("arrow", [](qreal dpr) { return arrowPixmap(dpr); }, 2, 2);
}
