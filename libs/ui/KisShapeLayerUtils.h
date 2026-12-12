/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_SHAPE_LAYER_UTILS_H
#define KIS_SHAPE_LAYER_UTILS_H

#include <QColor>
#include <QIcon>
#include <QList>
#include <QPainterPath>
#include <QRectF>
#include <QString>
#include <QStringList>

#include <kis_types.h>

#include "kritaui_export.h"

class KisViewManager;
class KoPathShape;
class KoShape;
class QWidget;

/**
 * ImageStudio shape layers.
 *
 * A shape layer is a vector (shape) layer that holds one or more filled
 * and/or stroked path shapes and no text: what the shape tools and the Pen
 * make in Shape mode, and what a .psd shape layer (fill + vector mask)
 * opens as. As in the classic editor each new shape gets its own layer,
 * named after the tool ("Rectangle 1"), the Layers panel shows its fill
 * colour with a shape badge, the options bar and the Properties panel edit
 * its fill, stroke and size, and the Paths panel lists its outline.
 */
namespace KisShapeLayerUtils
{
/// The drawing modes of the shape tools and the Pen (the options bar's first list)
enum DrawMode { ShapeMode = 0, PathMode = 1, PixelsMode = 2 };

/// Path operations: what a new shape does to the selected shape layer
enum PathOperation { NewLayer = -1, Combine = 0, Subtract = 1, Intersect = 2, Exclude = 3 };

/// Stroke dash presets of the Stroke Options pop-up
enum StrokeType { StrokeSolid = 0, StrokeDashed = 1, StrokeDotted = 2 };

/// Fill and stroke of a shape, in the options bar's terms
struct KRITAUI_EXPORT Style {
    bool fillNone {false};
    QColor fill {Qt::black};
    bool strokeNone {true};
    QColor stroke {Qt::black};
    qreal strokeWidth {1.0};          ///< pixels
    int strokeType {StrokeSolid};
    int strokeAlign {1};              ///< 0 inside, 1 center, 2 outside (only center draws today)
    int cap {0};                      ///< 0 butt, 1 round, 2 square
    int join {0};                     ///< 0 miter, 1 round, 2 bevel
    qreal dash {4.0};                 ///< dash length in stroke widths (More Options)
    qreal gap {2.0};                  ///< gap length in stroke widths

    bool operator==(const Style &o) const;
    bool operator!=(const Style &o) const { return !(*this == o); }
};

/// Which parts of a Style a change touches
enum StyleField {
    FieldFill = 0x1, FieldStroke = 0x2, FieldStrokeWidth = 0x4, FieldStrokeType = 0x8,
    FieldStrokeOptions = 0x10, FieldAll = 0xff
};

/// The style the next shape gets (remembered between sessions)
KRITAUI_EXPORT Style nextStyle(KisViewManager *view = nullptr);
KRITAUI_EXPORT void setNextStyle(const Style &style);

/// The style of the first shape on @p node (a shape layer)
KRITAUI_EXPORT Style styleOf(KisNodeSP node);

/// Sets fill and stroke of @p shape; @p pixelsPerPoint is the image resolution
KRITAUI_EXPORT void applyStyle(KoShape *shape, const Style &style, qreal pixelsPerPoint);

/**
 * Changes the selected shape layers (one undo step) the way the options bar
 * and the Properties panel do; with no shape layer selected it sets the
 * style for the next shape instead. Only the fields in @p fields change.
 */
KRITAUI_EXPORT void applyToSelection(KisViewManager *view, const Style &style, int fields);

/// True for a vector layer holding only path shapes (no text)
KRITAUI_EXPORT bool isShapeLayer(KisNodeSP node);

/// The selected shape layers (the active one first)
KRITAUI_EXPORT KisNodeList selectedShapeLayers(KisViewManager *view);

/// The fill colour the Layers panel shows (invalid for no fill)
KRITAUI_EXPORT QColor thumbnailColor(KisNodeSP node);

/// The layer's outline in image pixels (all its shapes)
KRITAUI_EXPORT QPainterPath outline(KisNodeSP node);

/// Bounds of the layer's shapes in image pixels, stroke left out
KRITAUI_EXPORT QRectF bounds(KisNodeSP node);

/**
 * Puts @p shape (document points, owned) on a new shape layer named
 * "<baseName> N" above the active layer (inside it when it is a group),
 * gives it the options bar's fill and stroke and selects the layer, as
 * one undo step.
 */
KRITAUI_EXPORT void addShapeLayer(KisViewManager *view, KoShape *shape, const QString &baseName);

/// The Pen's "Make: Shape": a shape layer from the path selected in the
/// Paths panel (or the Work Path). Returns false when there is no path.
KRITAUI_EXPORT bool makeShapeFromActivePath(KisViewManager *view);

/// Resize / move the selected shape layers to @p rect (pixels), one undo step
KRITAUI_EXPORT void setBounds(KisViewManager *view, const QRectF &rect);

/// "Rectangle 1", "Rectangle 2"... the first free name for @p base in @p image
KRITAUI_EXPORT QString nextLayerName(KisImageSP image, const QString &base);

/// The base layer name for a tool ("Rectangle", "Ellipse", "Polygon", "Line", "Shape")
KRITAUI_EXPORT QString baseNameForTool(const QString &toolId);

/// Mode of a shape tool or the Pen (Shape is the default, like the classic editor)
KRITAUI_EXPORT int drawMode(const QString &toolId);
KRITAUI_EXPORT void setDrawMode(const QString &toolId, int mode);

/// Path operation the options bar has chosen for the next shape
KRITAUI_EXPORT int pathOperation();
KRITAUI_EXPORT void setPathOperation(int op);

/// Adds @p pixels (image pixel coordinates) to the path selected in the
/// Paths panel, or replaces the Work Path, as Path mode does
KRITAUI_EXPORT void addToWorkPath(KisImageSP image, const QPainterPath &pixels);

/**
 * Combines @p pixels (image pixels) with the outline of shape layer
 * @p layer by @p op (Subtract / Intersect / Exclude), replacing the
 * layer's shapes by one path shape. Returns false when nothing changed.
 */
KRITAUI_EXPORT bool combineInto(KisViewManager *view, KisNodeSP layer, const QPainterPath &pixels, int op);

/// Corner radius (pixels) of the live rectangles on @p node, or -1 when it has none
KRITAUI_EXPORT qreal cornerRadius(KisNodeSP node);
/// Sets the corner radius of the live rectangles on the selected shape layers
KRITAUI_EXPORT void setCornerRadius(KisViewManager *view, qreal pixels);
/// "Rectangle", "Ellipse", "Polygon", "Path"... what the Properties panel calls the layer's shape
KRITAUI_EXPORT QString shapeKind(KisNodeSP node);
/// True when every shape on @p node is still a live (parametric) shape
KRITAUI_EXPORT bool isLiveShape(KisNodeSP node);

/// Merge Shape Components: the active shape layer's shapes become one path
KRITAUI_EXPORT bool mergeComponents(KisViewManager *view);

/// Path alignment: 0 left, 1 horizontal centers, 2 right, 3 top, 4 vertical
/// centers, 5 bottom, 6 distribute widths, 7 distribute heights. The
/// selected shape layers line up with each other, or with the canvas when
/// @p toCanvas is set or only one is selected.
KRITAUI_EXPORT void alignShapeLayers(KisViewManager *view, int how, bool toCanvas);

/// Path arrangement of the shapes selected on the canvas within their
/// layer: 0 to front, 1 forward, 2 backward, 3 to back
KRITAUI_EXPORT void arrangeShapes(KisViewManager *view, int how);

// ---- custom shapes ----

struct KRITAUI_EXPORT CustomShape {
    QString id;
    QString name;
    QString group;
    QString svgPath;      ///< SVG path data in an 18 x 18 box
};

/// The built-in custom shapes followed by the ones the user defined
KRITAUI_EXPORT QList<CustomShape> customShapes();
KRITAUI_EXPORT QString currentCustomShape();
KRITAUI_EXPORT void setCurrentCustomShape(const QString &id);
/// The outline of custom shape @p id fitted into @p rect
KRITAUI_EXPORT QPainterPath customShapePath(const QString &id, const QRectF &rect);
/// Edit > Define Custom Shape: stores @p path (any size) under @p name
KRITAUI_EXPORT void defineCustomShape(const QString &name, const QPainterPath &path);
/// The path of custom shape @p id as an icon, drawn in @p w's text colour
KRITAUI_EXPORT QIcon customShapeIcon(const QString &id, const QWidget *w = nullptr);

/// A path shape (in points) for a path in image pixels
KRITAUI_EXPORT KoPathShape *pathShapeFromPixels(const QPainterPath &pixels, qreal xRes, qreal yRes);

/// A regular polygon or star with @p sides corners fitted into @p rect
KRITAUI_EXPORT QPainterPath polygonPath(const QRectF &rect, int sides, bool star, qreal indentPercent,
                                        bool smoothCorners);

/// The little shape badge the Layers panel draws on a shape layer's thumbnail
KRITAUI_EXPORT QPixmap badge(int size, qreal devicePixelRatio);
}

#endif
