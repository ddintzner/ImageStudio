/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_TOOL_PS_SHAPES_H
#define KIS_TOOL_PS_SHAPES_H

#include <QPainterPath>
#include <QVariant>

#include <kis_icon.h>
#include <kis_tool_rectangle_base.h>
#include <kis_tool_shape.h>
#include <KoToolFactoryBase.h>
#include "kis_tool_paint.h"

class KoCanvasBase;

/**
 * ImageStudio Polygon tool, like the classic editor's: press at the center
 * and drag out to a corner; the drag sets the size and the turn. Shift
 * turns in 15 degree steps. Sides, Star (with Indent Sides By) and Smooth
 * Corners come from the options bar.
 */
class ImageStudioPolygonTool : public KisToolShape
{
    Q_OBJECT
public:
    ImageStudioPolygonTool(KoCanvasBase *canvas);
    ~ImageStudioPolygonTool() override;

    bool usesDrawModes() const override { return true; }

    void beginPrimaryAction(KoPointerEvent *event) override;
    void continuePrimaryAction(KoPointerEvent *event) override;
    void endPrimaryAction(KoPointerEvent *event) override;
    void paint(QPainter &gc, const KoViewConverter &converter) override;

    /// options bar: sides, starShape, indent, smoothCorners
    Q_INVOKABLE QVariant barOption(const QString &key) const;
    Q_INVOKABLE void setBarOption(const QString &key, const QVariant &value);

public Q_SLOTS:
    void requestStrokeEnd() override;
    void requestStrokeCancellation() override;

private:
    QPainterPath currentPath() const;   ///< image pixels
    void updatePreview();

    QPointF m_center;
    QPointF m_end;
    bool m_dragging {false};
    bool m_snapAngle {false};
    QRectF m_lastUpdate;
};

class ImageStudioPolygonToolFactory : public KisToolPaintFactoryBase
{
public:
    ImageStudioPolygonToolFactory()
        : KisToolPaintFactoryBase("ImageStudioPolygonTool")
    {
        setToolTip(i18n("Polygon Tool"));
        setSection(ToolBoxSection::Shape);
        setActivationShapeId(KRITA_TOOL_ACTIVATION_ID);
        setIconName(koIconNameCStr("krita_tool_polygon"));
        setPriority(4);
    }
    KoToolBase *createTool(KoCanvasBase *canvas) override { return new ImageStudioPolygonTool(canvas); }
};

/**
 * ImageStudio Custom Shape tool: drags out the shape chosen in the options
 * bar's Shape picker, like a rectangle (Shift keeps its proportions, Alt
 * draws from the center).
 */
class ImageStudioCustomShapeTool : public KisToolRectangleBase
{
    Q_OBJECT
public:
    ImageStudioCustomShapeTool(KoCanvasBase *canvas);
    ~ImageStudioCustomShapeTool() override;

    bool usesDrawModes() const override { return true; }

    /// options bar: customShape (id)
    Q_INVOKABLE QVariant barOption(const QString &key) const;
    Q_INVOKABLE void setBarOption(const QString &key, const QVariant &value);

protected:
    void finishRect(const QRectF &rect, qreal roundCornersX, qreal roundCornersY) override;
    void paintRectangle(QPainter &gc, const QRectF &imageRect) override;
    bool showRoundCornersGUI() const override { return false; }
};

class ImageStudioCustomShapeToolFactory : public KisToolPaintFactoryBase
{
public:
    ImageStudioCustomShapeToolFactory()
        : KisToolPaintFactoryBase("ImageStudioCustomShapeTool")
    {
        setToolTip(i18n("Custom Shape Tool"));
        setSection(ToolBoxSection::Shape);
        setActivationShapeId(KRITA_TOOL_ACTIVATION_ID);
        setIconName(koIconNameCStr("tool_custom_shape"));
        setPriority(6);
    }
    KoToolBase *createTool(KoCanvasBase *canvas) override { return new ImageStudioCustomShapeTool(canvas); }
};

#endif
