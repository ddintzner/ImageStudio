/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef KISCLASSICCURSORS_H
#define KISCLASSICCURSORS_H

#include <kritawidgetutils_export.h>

#include <QCursor>
#include <QPixmap>

/**
 * ImageStudio: the transform-box cursors of the classic editor, drawn in
 * code (our own art): black arrows with a white rim, turned to the box.
 *
 * Angles are in degrees on screen, 0 = pointing right, clockwise positive
 * (Qt's y-down convention). Pixmaps are drawn at the screen ratio, so the
 * cursors stay sharp at 150% and 200%.
 */
class KRITAWIDGETUTILS_EXPORT KisClassicCursors
{
public:
    /// straight double-headed arrow along @p angle (resize on a handle)
    static QCursor scale(qreal angle);

    /// curved double-headed arrow; @p outwardAngle is the direction from
    /// the box center to the pointer, the curve bulges that way (rotate)
    static QCursor rotate(qreal outwardAngle);

    /// light arrowhead (Ctrl on a corner: distort)
    static QCursor distort();

    /// light arrowhead with a small double arrow along @p edgeAngle
    /// (Ctrl on a side: skew)
    static QCursor skew(qreal edgeAngle);

    /// plain black arrowhead (inside the box)
    static QCursor arrow();

    /// Move tool: black arrowhead with a small four-way arrow badge
    /// below-right of it, as in the classic editor
    static QCursor move();

    /// pixmaps behind the cursors, for previews and tests
    static QPixmap scalePixmap(qreal angle, qreal dpr);
    static QPixmap rotatePixmap(qreal outwardAngle, qreal dpr);
    static QPixmap distortPixmap(qreal dpr);
    static QPixmap skewPixmap(qreal edgeAngle, qreal dpr);
    static QPixmap arrowPixmap(qreal dpr);
    static QPixmap movePixmap(qreal dpr);

    /// the hot spot of the centered cursors (scale, rotate), logical px
    static const int centerHotSpot = 16;
};

#endif
