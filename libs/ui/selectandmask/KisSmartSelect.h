/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_SMART_SELECT_H
#define KIS_SMART_SELECT_H

#include <QImage>
#include <QPainterPath>
#include <QPointF>
#include <QPolygonF>
#include <QRect>
#include <QScopedPointer>
#include <QVector>

#include <functional>

#include "kritaui_export.h"

/**
 * The image math behind the Quick Selection and Object Selection tools.
 *
 * Both are edge-aware segmentations solved with a graph cut: every pixel is
 * a node, neighbours are joined by edges that are cheap to cut where the
 * colour changes, and each pixel is pulled towards "selected" or "not
 * selected" by colour models (Gaussian mixtures) learnt from the user's
 * strokes or from the inside/outside of the drawn region. No learned
 * models and nothing leaves the machine.
 *
 * Plain Qt so it runs in tests and preview harnesses: masks are
 * Format_Grayscale8 (255 = selected), pixels Format_RGB32/ARGB32.
 */
namespace KisSmartSelect {

/// Reads the layer (or merged image) pixels of @p rect in image
/// coordinates, scaled to @p size (equal to rect.size() for full size)
using ReadPixels = std::function<QImage(const QRect &rect, const QSize &size)>;
/// Reads the current selection of @p rect at full size (Grayscale8);
/// a null image means nothing is selected
using ReadMask = std::function<QImage(const QRect &rect)>;

/**
 * Quick Selection: one session per brush stroke (press to release).
 * Add mode grows the selection from the brushed pixels out to the nearest
 * strong edges; Subtract mode shrinks it the same way.
 */
class KRITAUI_EXPORT QuickSelectSession
{
public:
    QuickSelectSession(const QSize &imageSize, ReadPixels pixels, ReadMask mask, bool subtract);
    ~QuickSelectSession();

    /// a dab of the brush, in image pixels
    void addDab(const QPointF &center, qreal radius);
    bool hasDabs() const;

    /**
     * Runs the cut for the dabs so far. @p preview limits the work so it
     * can run while dragging. Returns the whole new selection inside
     * *rect (existing selection included), or a null image.
     */
    QImage update(bool preview, QRect *rect);

    /// the last result (same as the last update())
    QImage result(QRect *rect) const;

private:
    struct Private;
    QScopedPointer<Private> d;
};

/**
 * Object Selection: the object inside @p region (a rectangle or lasso, in
 * image pixels). Returns the object's mask covering *rect.
 */
KRITAUI_EXPORT QImage objectSelect(const QSize &imageSize, const ReadPixels &pixels,
                                   const QPolygonF &region, QRect *rect);

/**
 * Auto-Enhance: smooths blocky edges and lets them flow towards image
 * edges (a light Select and Mask pass: radius, smooth, contrast).
 * @p guide and @p mask cover the same rect at the same size.
 */
KRITAUI_EXPORT QImage autoEnhance(const QImage &guide, const QImage &mask);

/// An outline of the mask (threshold 50%) for drawing marching ants,
/// in the mask's pixel coordinates
KRITAUI_EXPORT QPainterPath outline(const QImage &mask);

/// Max-flow self test used by the unit test and harnesses: returns the
/// flow value of a random graph checked against a slow reference solver.
KRITAUI_EXPORT bool selfTest(int seed);
}

#endif
