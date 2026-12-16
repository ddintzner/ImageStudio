/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_PAINT_SYMMETRY_H
#define KIS_PAINT_SYMMETRY_H

#include <QPainterPath>
#include <QPointF>
#include <QPolygonF>
#include <QSizeF>
#include <QString>
#include <QTransform>
#include <QVector>

#include "kritaui_export.h"

/**
 * Photoshop-style paint symmetry: one symmetry "path" that mirrors every
 * brush, pencil and eraser stroke.
 *
 * The line based kinds (Vertical, Horizontal, Dual Axis, Diagonal, Parallel
 * Lines, Radial, Mandala) are exact affine copies. The curve based kinds
 * (Wavy, Circle, Spiral and a path the user drew) mirror each point across
 * the nearest point of the curve, so a copy can bend; the freehand helper
 * cuts such a copy into short steps and breaks it where the mirror jumps.
 *
 * A symmetry is placed by a similarity (center, angle, uniform scale), the
 * same handles Photoshop's Transform Symmetry box gives. All geometry is in
 * image pixels. Plain Qt only, so a preview harness can use it as is.
 */
class KRITAUI_EXPORT KisPaintSymmetry
{
public:
    enum Kind {
        Off = 0,
        Vertical,
        Horizontal,
        DualAxis,
        Diagonal,
        Wavy,
        Circle,
        Spiral,
        ParallelLines,
        Radial,
        Mandala,
        CustomPath   ///< "Selected Path": a path from the Paths panel
    };

    KisPaintSymmetry() = default;

    /// The symmetry Photoshop makes for @p kind on a canvas of @p canvas:
    /// centered, sized to the canvas. @p segments only matters for Radial
    /// (2-12) and Mandala (2-10).
    static KisPaintSymmetry preset(Kind kind, const QSizeF &canvas, int segments = 5);

    /// "Selected Path": mirror across @p path (image pixels). With several
    /// components (separate lines drawn into one path), @p components picks
    /// the ones that mirror (indices in drawing order); empty takes them all.
    static KisPaintSymmetry fromPath(const QPainterPath &path, const QSizeF &canvas,
                                     const QVector<int> &components = {});

    /// The whole stored path of a path symmetry, all components (image pixels)
    QPainterPath customPath() const { return m_customPath; }
    QVector<int> components() const { return m_components; }

    /**
     * A path symmetry with several components mirrors one stroke across one
     * component only: the one nearest the point where the stroke starts.
     * Otherwise a stroke that wanders closer to another line would flip to
     * that line halfway and its copy would land somewhere else.
     */
    void lockToComponentNear(const QPointF &strokeStart);

    Kind kind() const { return m_kind; }
    bool isOn() const { return m_kind != Off; }
    int segments() const { return m_segments; }

    /// Name Photoshop gives its path, "Dual Axis Symmetry" (a number is added by the panel)
    static QString kindName(Kind kind);
    /// Name in the options-bar menu, "Dual Axis"
    static QString menuName(Kind kind);
    /// Icon name of the menu entry, "symmetry_dual_axis"
    static QString iconName(Kind kind);

    QPointF center() const { return m_center; }
    qreal angle() const { return m_angle; }      ///< degrees, clockwise on screen
    qreal scale() const { return m_scale; }
    void setPlacement(const QPointF &center, qreal angleDegrees, qreal scale);
    /// The placement as one transform: canonical symmetry space to image pixels
    QTransform placement() const;
    /// Move/rotate/scale the whole symmetry by @p t (a similarity) after its
    /// current placement. Used by Transform Symmetry; a custom path is mapped too.
    void transformBy(const QTransform &t);

    /// The blue guide, in image pixels. Lines are long enough to cross the
    /// whole canvas; the caller clips to the canvas when drawing.
    QPainterPath guide() const;
    /// The guide cut to @p rect (the canvas): what the Paths panel stores
    QPainterPath clippedGuide(const QRectF &rect) const;
    /// The guide's center handle / pivot, in image pixels
    QPointF pivot() const;
    /// The Transform Symmetry box, in image pixels (four corners, may be rotated)
    QPolygonF frame() const;

    /// Number of mirrored copies a stroke gets (the stroke itself not counted)
    int copyCount() const;

    /// True when every copy is an affine map: use transforms()
    bool isAffine() const;
    /// One transform per copy, image pixels to image pixels (affine kinds)
    QVector<QTransform> transforms() const;

    /**
     * Map @p p for copy @p copy. Returns false when the copy has no point
     * there (a circle mirror beyond the center). @p local receives the
     * mirror's local affine form at @p p (a reflection across the tangent),
     * which tells the brush how to turn and flip its tip.
     */
    bool map(int copy, const QPointF &p, QPointF *out, QTransform *local = nullptr) const;

    /**
     * Map a stroke polyline for one copy; the result is cut into pieces
     * where the mirror jumps from one side of a curve to another. Points are
     * added every @p step pixels so a copy follows a curved mirror.
     */
    QVector<QPolygonF> mapPolyline(int copy, const QPolygonF &stroke, qreal step = 3.0) const;

    /// Saved with the path in the document, "kind=Radial;segments=5;cx=...".
    QString toString() const;
    static KisPaintSymmetry fromString(const QString &text);

    bool operator==(const KisPaintSymmetry &rhs) const;
    bool operator!=(const KisPaintSymmetry &rhs) const { return !(*this == rhs); }

private:
    qreal baseRadius() const;
    void rebuildCurve();
    bool nearestOnCurve(const QPointF &p, QPointF *q, QPointF *tangent, int *component = nullptr) const;

    Kind m_kind {Off};
    QSizeF m_canvas;
    int m_segments {5};
    QPointF m_center;
    qreal m_angle {0.0};
    qreal m_scale {1.0};
    QPainterPath m_customPath;       ///< CustomPath only, image pixels
    QVector<int> m_components;       ///< CustomPath: components that mirror (empty: all)
    int m_lockedComponent {-1};      ///< index into m_curve for this stroke, -1 for any

    QVector<QPolygonF> m_curve;      ///< flattened mirror curve(s), image pixels (cache)
};

#endif // KIS_PAINT_SYMMETRY_H
