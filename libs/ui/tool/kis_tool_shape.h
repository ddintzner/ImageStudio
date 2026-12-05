/*
 *  SPDX-FileCopyrightText: 2005 Adrian Page <adrian@pagenet.plus.com>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef KIS_TOOL_SHAPE_H_
#define KIS_TOOL_SHAPE_H_


#include <kritaui_export.h>
#include <kconfig.h>
#include <kconfiggroup.h>

#include <kis_painter.h>

#include "kis_tool_paint.h"
#include "KisSelectionToolFactoryBase.h"
#include "KisToolShapeUtils.h"

#include "ui_wdggeometryoptions.h"

class KoCanvasBase;
class KoPathShape;


class WdgGeometryOptions : public QWidget, public Ui::WdgGeometryOptions
{
    Q_OBJECT

public:
    WdgGeometryOptions(QWidget *parent) : QWidget(parent) {
        setupUi(this);
    }
};

/**
 * Base for tools specialized in drawing shapes
 */
class KRITAUI_EXPORT KisToolShape : public KisToolPaint
{

    Q_OBJECT

public:
    KisToolShape(KoCanvasBase * canvas, const QCursor & cursor);
    ~KisToolShape() override;
    int flags() const override;
    WdgGeometryOptions *m_shapeOptionsWidget;

public Q_SLOTS:
    void activate(const QSet<KoShape*> &shapes) override;
    virtual void outlineSettingChanged(int value);
    virtual void fillSettingChanged(int value);
    virtual void patternRotationSettingChanged(qreal value);
    virtual void patternScaleSettingChanged(qreal value);

protected:
    QWidget* createOptionWidget() override;

    KisToolShapeUtils::FillStyle fillStyle();
    KisToolShapeUtils::StrokeStyle strokeStyle();
    QTransform fillTransform();

    qreal currentStrokeWidth() const;

    struct KRITAUI_EXPORT ShapeAddInfo {
        bool shouldAddShape = false;
        bool shouldAddSelectionShape = false;

        void markAsSelectionShapeIfNeeded(KoShape *shape) const;
    };

    ShapeAddInfo shouldAddShape(KisNodeSP currentNode) const;

    /// @p forceNewLayer puts the shape on a new vector layer, as the classic
    /// editor's Shape mode does, instead of the active vector layer
    void addShape(KoShape* shape, bool forceNewLayer = false);

    void addPathShape(KoPathShape* pathShape, const KUndo2MagicString& name);

    // ---- ImageStudio: Shape / Path / Pixels modes, like the classic editor ----

    /// True for the tools that have the Shape / Path / Pixels list
    /// (Rectangle, Ellipse, Polygon, Line, Custom Shape)
    virtual bool usesDrawModes() const { return false; }
    /// The mode chosen in the options bar (KisShapeLayerUtils::DrawMode)
    int drawMode() const;
    /// Only Pixels mode paints on the active layer; Shape and Path don't need a paintable one
    bool needsPaintableNode() const;
    /**
     * At the press: decides the path operation from the modifiers, like the
     * classic editor (with a shape layer selected Shift = Combine, Alt =
     * Subtract, Shift+Alt = Intersect) or else from the options bar.
     * Returns the modifiers that were used up by it.
     */
    Qt::KeyboardModifiers decidePathOperation(Qt::KeyboardModifiers modifiers);
    /**
     * Finishes a drawn shape in the current mode: a new shape layer (or
     * added to the selected one), the Work Path, or pixels painted in the
     * foreground colour. @p shape is in document points (owned here, may be
     * null in Path/Pixels mode); @p pixels is the same outline in image pixels.
     */
    void commitDrawnShape(KoShape *shape, const QPainterPath &pixels, const KUndo2MagicString &name);
    /// Puts @p shape on a new shape layer named after the tool, above the
    /// active layer, and selects that layer
    void addShapeOnNewLayer(KoShape *shape);

    int m_pathOperation {-1};

    /**
     * Use these methods in subclassed to notify when the user starts and
     * finishes making a shape, and override to be notified
     */
    virtual void beginShape() {}
    virtual void endShape() {}

    KConfigGroup m_configGroup;
};

#endif // KIS_TOOL_SHAPE_H_

