/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "kis_tool_ps_shapes.h"

#include <QPainter>
#include <QtMath>

#include <KConfigGroup>
#include <KSharedConfig>
#include <KoCanvasBase.h>
#include <KoPointerEvent.h>
#include <KoViewConverter.h>
#include <klocalizedstring.h>

#include <KisShapeLayerUtils.h>
#include <kis_cursor.h>
#include <kis_image.h>

namespace {
KConfigGroup polygonConfig()
{
    return KSharedConfig::openConfig()->group(QStringLiteral("ImageStudioPolygonTool"));
}
}

// ---------------------------------------------------------------------------
// Polygon

ImageStudioPolygonTool::ImageStudioPolygonTool(KoCanvasBase *canvas)
    : KisToolShape(canvas, KisCursor::load("tool_rectangle_cursor.png", 6, 6))
{
    setObjectName("tool_imagestudio_polygon");
    setIsOpacityPresetMode(true);
}

ImageStudioPolygonTool::~ImageStudioPolygonTool()
{
}

QVariant ImageStudioPolygonTool::barOption(const QString &key) const
{
    KConfigGroup cfg = polygonConfig();
    if (key == "sides") return cfg.readEntry("sides", 5);
    if (key == "starShape") return cfg.readEntry("star", false);
    if (key == "indent") return cfg.readEntry("indent", 50.0);
    if (key == "smoothCorners") return cfg.readEntry("smoothCorners", false);
    return QVariant();
}

void ImageStudioPolygonTool::setBarOption(const QString &key, const QVariant &value)
{
    KConfigGroup cfg = polygonConfig();
    if (key == "sides") cfg.writeEntry("sides", qBound(3, value.toInt(), 100));
    else if (key == "starShape") cfg.writeEntry("star", value.toBool());
    else if (key == "indent") cfg.writeEntry("indent", qBound(1.0, value.toReal(), 99.0));
    else if (key == "smoothCorners") cfg.writeEntry("smoothCorners", value.toBool());
}

QPainterPath ImageStudioPolygonTool::currentPath() const
{
    const QPointF d = m_end - m_center;
    const qreal radius = std::hypot(d.x(), d.y());
    if (radius < 0.5) return QPainterPath();

    qreal angle = qRadiansToDegrees(std::atan2(d.y(), d.x())) + 90.0;   // first corner points at the pointer
    if (m_snapAngle) angle = qRound(angle / 15.0) * 15.0;

    KConfigGroup cfg = polygonConfig();
    const QRectF box(m_center.x() - radius, m_center.y() - radius, 2 * radius, 2 * radius);
    const QPainterPath path = KisShapeLayerUtils::polygonPath(box, cfg.readEntry("sides", 5), cfg.readEntry("star", false),
                                                              cfg.readEntry("indent", 50.0),
                                                              cfg.readEntry("smoothCorners", false));
    QTransform t;
    t.translate(m_center.x(), m_center.y());
    t.rotate(angle);
    t.translate(-m_center.x(), -m_center.y());
    return t.map(path);
}

void ImageStudioPolygonTool::updatePreview()
{
    const QRectF r = currentPath().boundingRect();
    const QRectF dirty = (r | m_lastUpdate).adjusted(-4, -4, 4, 4);
    m_lastUpdate = r;
    canvas()->updateCanvas(convertToPt(dirty));
}

void ImageStudioPolygonTool::beginPrimaryAction(KoPointerEvent *event)
{
    if (needsPaintableNode() && (!nodeEditable() || nodePaintAbility() != KisToolPaint::PAINT)) {
        event->ignore();
        return;
    }
    setMode(KisTool::PAINT_MODE);
    beginShape();
    const Qt::KeyboardModifiers used = decidePathOperation(event->modifiers());
    m_snapAngle = (event->modifiers() & Qt::ShiftModifier) && !(used & Qt::ShiftModifier);
    m_center = m_end = convertToPixelCoordAndSnap(event, QPointF(), false);
    m_dragging = true;
    m_lastUpdate = QRectF();
    event->accept();
}

void ImageStudioPolygonTool::continuePrimaryAction(KoPointerEvent *event)
{
    CHECK_MODE_SANITY_OR_RETURN(KisTool::PAINT_MODE);
    m_end = convertToPixelCoordAndSnap(event, QPointF(), false);
    m_snapAngle = event->modifiers() & Qt::ShiftModifier;
    updatePreview();
}

void ImageStudioPolygonTool::endPrimaryAction(KoPointerEvent *event)
{
    CHECK_MODE_SANITY_OR_RETURN(KisTool::PAINT_MODE);
    if (event->spontaneous()) {
        requestStrokeEnd();
    } else {
        requestStrokeCancellation();
    }
    event->accept();
}

void ImageStudioPolygonTool::requestStrokeEnd()
{
    if (!m_dragging) return;
    m_dragging = false;
    setMode(KisTool::HOVER_MODE);
    const QPainterPath path = currentPath();
    updatePreview();
    if (!path.isEmpty()) {
        commitDrawnShape(nullptr, path, kundo2_i18n("Draw Polygon"));
    }
    endShape();
}

void ImageStudioPolygonTool::requestStrokeCancellation()
{
    if (!m_dragging) return;
    m_dragging = false;
    setMode(KisTool::HOVER_MODE);
    updatePreview();
    endShape();
}

void ImageStudioPolygonTool::paint(QPainter &gc, const KoViewConverter &converter)
{
    if (m_dragging) {
        paintToolOutline(&gc, pixelToView(currentPath()));
    }
    KisToolShape::paint(gc, converter);
}

// ---------------------------------------------------------------------------
// Custom Shape

ImageStudioCustomShapeTool::ImageStudioCustomShapeTool(KoCanvasBase *canvas)
    : KisToolRectangleBase(canvas, KisToolRectangleBase::PAINT, KisCursor::load("tool_rectangle_cursor.png", 6, 6))
{
    setObjectName("tool_imagestudio_custom_shape");
    setIsOpacityPresetMode(true);
}

ImageStudioCustomShapeTool::~ImageStudioCustomShapeTool()
{
}

QVariant ImageStudioCustomShapeTool::barOption(const QString &key) const
{
    if (key == "customShape") return KisShapeLayerUtils::currentCustomShape();
    return QVariant();
}

void ImageStudioCustomShapeTool::setBarOption(const QString &key, const QVariant &value)
{
    if (key == "customShape") KisShapeLayerUtils::setCurrentCustomShape(value.toString());
}

void ImageStudioCustomShapeTool::finishRect(const QRectF &rect, qreal roundCornersX, qreal roundCornersY)
{
    Q_UNUSED(roundCornersX);
    Q_UNUSED(roundCornersY);
    if (rect.isEmpty()) return;
    QPainterPath path = KisShapeLayerUtils::customShapePath(KisShapeLayerUtils::currentCustomShape(), rect);
    getRotatedPath(path, rect.center(), getRotationAngle());
    commitDrawnShape(nullptr, path, kundo2_i18n("Draw Custom Shape"));
}

void ImageStudioCustomShapeTool::paintRectangle(QPainter &gc, const QRectF &imageRect)
{
    QPainterPath path = KisShapeLayerUtils::customShapePath(KisShapeLayerUtils::currentCustomShape(), imageRect);
    getRotatedPath(path, imageRect.center(), getRotationAngle());
    paintToolOutline(&gc, pixelToView(path));
}
