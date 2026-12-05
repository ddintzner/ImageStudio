/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_SELECT_AND_MASK_REFINER_H
#define KIS_SELECT_AND_MASK_REFINER_H

#include <QImage>
#include <QPointF>
#include <QPolygonF>
#include <QSharedPointer>
#include <QVector>

#include "kritaui_export.h"

/**
 * The image math behind Select > Select and Mask. Plain Qt so it can run
 * in tests and preview harnesses: masks are Format_Grayscale8 images
 * (255 = selected), the guide is the layer's pixels as Format_RGB32 /
 * Format_ARGB32.
 */
namespace KisSelectAndMaskRefiner {

struct Params {
    qreal radius {0};          ///< Edge Detection radius, px (0-250)
    bool smartRadius {false};
    qreal smooth {0};          ///< 0-100
    qreal feather {0};         ///< px (0-1000)
    qreal contrast {0};        ///< % (0-100)
    qreal shiftEdge {0};       ///< % (-100..100)
    bool decontaminate {false};
    qreal amount {100};        ///< % decontamination strength

    /// the same settings at a smaller working scale (preview)
    Params scaled(qreal s) const;
};

/// A brush or lasso edit made in the workspace, in image pixels
struct Edit {
    enum Kind {
        RefineAdd,      ///< Refine Edge Brush: adds to the refinement area
        RefineErase,    ///< Refine Edge Brush with Alt / minus
        PaintAdd,       ///< Brush tool, add mode
        PaintSubtract,  ///< Brush tool, subtract mode
        LassoAdd,
        LassoSubtract,
        Clear,          ///< Clear Selection button
        Invert,         ///< Invert button
        QuickAdd,       ///< Quick Selection tool stroke
        QuickSubtract,  ///< Quick Selection tool stroke with Alt / minus
        ObjectAdd,      ///< Object Selection tool rectangle or lasso
        ObjectSubtract  ///< ... with Alt / minus
    };
    Kind kind {PaintAdd};
    QVector<QPointF> points;   ///< stroke points or lasso polygon
    qreal radius {12};         ///< brush radius

    /// Quick/Object Selection edits are slow to redo on every slider
    /// change: the last result is kept, keyed by the mask it started from
    struct Cache {
        QSize size;
        uint inputKey {0};
        QImage result;
    };
    QSharedPointer<Cache> cache {new Cache};

    bool isSmart() const { return kind >= QuickAdd; }
};

/// Applies @p edits to the starting @p mask (brush/lasso) and the
/// refinement area @p area (Refine Edge Brush), both at scale @p scale.
/// Quick and Object Selection edits need the image @p guide (same size
/// as @p mask); without it they are skipped.
KRITAUI_EXPORT void applyEdits(QImage &mask, QImage &area, const QVector<Edit> &edits, qreal scale,
                               const QImage &guide = QImage());

/// The refined mask. @p area may be null (no Refine Edge Brush strokes).
/// When @p band is not null it receives the refinement band (Show Edge).
KRITAUI_EXPORT QImage refine(const QImage &guide, const QImage &mask, const QImage &area,
                             const Params &params, QImage *band = nullptr);

/// Decontaminate Colors: replaces colours in soft edge pixels with those of
/// nearby fully selected pixels, by @p amount (0-100). Returns ARGB32 with
/// the colours changed and the alpha untouched.
KRITAUI_EXPORT QImage decontaminate(const QImage &pixels, const QImage &mask, qreal radius, qreal amount);

KRITAUI_EXPORT QImage invert(const QImage &mask);
}

#endif
