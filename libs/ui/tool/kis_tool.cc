/*
 *  SPDX-FileCopyrightText: 2006, 2010 Boudewijn Rempt <boud@valdyas.org>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "kis_tool.h"
#include "KisEmbeddedObjectActions.h"
#include <KoToolRegistry.h>
#include <KoToolFactoryBase.h>
#include "KisImageStudioCursors.h"
#include <QCursor>
#include <QLabel>
#include <QWidget>
#include <QApplication>
#include <QFontMetricsF>
#include <QPolygonF>
#include <QTransform>

#include <klocalizedstring.h>
#include <QAction>
#include <kactioncollection.h>

#include <kis_icon.h>
#include <KoConfig.h>
#include <KoColorSpaceRegistry.h>
#include <KoColorModelStandardIds.h>
#include <KoColor.h>
#include <KoCanvasBase.h>
#include <KoCanvasController.h>
#include <KoToolBase.h>
#include <KoID.h>
#include <KoPointerEvent.h>
#include <KoViewConverter.h>
#include <KoSelection.h>
#include <resources/KoAbstractGradient.h>
#include <KoSnapGuide.h>

#include <KisViewManager.h>
#include "kis_node_manager.h"
#include <kis_selection.h>
#include <kis_image.h>
#include <kis_group_layer.h>
#include <kis_adjustment_layer.h>
#include <kis_mask.h>
#include <kis_paint_layer.h>
#include <kis_painter.h>
#include <brushengine/kis_paintop_preset.h>
#include <brushengine/kis_paintop_settings.h>
#include <resources/KoPattern.h>
#include <kis_floating_message.h>
#include <KisResourceServerProvider.h>

#include "opengl/kis_opengl_canvas2.h"
#include <QSet>
#include <QtMath>
#include <cmath>
#include "kis_canvas_resource_provider.h"
#include "canvas/kis_canvas2.h"
#include "kis_coordinates_converter.h"
#include "filter/kis_filter_configuration.h"
#include "kis_config.h"
#include "kis_config_notifier.h"
#include "kis_cursor.h"
#include <kis_selection_mask.h>
#include "kis_resources_snapshot.h"
#include <KisView.h>
#include "kis_action_registry.h"
#include "kis_tool_utils.h"
#include <KisOptimizedBrushOutline.h>
#include <QTimer>
#include <QElapsedTimer>
#include "kis_painting_tweaks.h"
#include "KisLayerMaskEditing.h"
#include <KisLayerMaskLink.h>


struct Q_DECL_HIDDEN KisTool::Private {
    QCursor cursor; // the cursor that should be shown on tool activation.

    // From the canvas resources
    KoPatternSP currentPattern;
    KoAbstractGradientSP currentGradient;
    KoColor currentFgColor;
    KoColor currentBgColor;
    float currentExposure{1.0};
    KisFilterConfigurationSP currentGenerator;
    QWidget* optionWidget{0};
    ToolMode m_mode{HOVER_MODE};
    bool m_isActive{false};

    // marching ants for in-progress selection shapes
    QTimer *antsTimer{nullptr};
    QRectF antsDocRect;
};

KisTool::KisTool(KoCanvasBase * canvas, const QCursor & cursor)
    : KoToolBase(canvas)
    , d(new Private)
{
    d->cursor = cursor;

    connect(KisConfigNotifier::instance(), SIGNAL(configChanged()), SLOT(resetCursorStyle()));
    connect(this, SIGNAL(isActiveChanged(bool)), SLOT(resetCursorStyle()));
}

KisTool::~KisTool()
{
    delete d;
}

void KisTool::activate(const QSet<KoShape*> &shapes)
{
    KoToolBase::activate(shapes);

    resetCursorStyle();

    if (!canvas()) return;
    if (!canvas()->resourceManager()) return;


    d->currentFgColor = canvas()->resourceManager()->resource(KoCanvasResource::ForegroundColor).value<KoColor>();
    d->currentBgColor = canvas()->resourceManager()->resource(KoCanvasResource::BackgroundColor).value<KoColor>();

    if (canvas()->resourceManager()->hasResource(KoCanvasResource::CurrentPattern)) {
        d->currentPattern = canvas()->resourceManager()->resource(KoCanvasResource::CurrentPattern).value<KoPatternSP>();
    }

    if (canvas()->resourceManager()->hasResource(KoCanvasResource::CurrentGradient)) {
        d->currentGradient = canvas()->resourceManager()->resource(KoCanvasResource::CurrentGradient).value<KoAbstractGradientSP>();
    }

    KisPaintOpPresetSP preset = canvas()->resourceManager()->resource(KoCanvasResource::CurrentPaintOpPreset).value<KisPaintOpPresetSP>();
    if (preset && preset->settings()) {
        preset->settings()->activate();
    }

    if (canvas()->resourceManager()->hasResource(KoCanvasResource::HdrExposure)) {
        d->currentExposure = static_cast<float>(canvas()->resourceManager()->resource(KoCanvasResource::HdrExposure).toDouble());
    }

    if (canvas()->resourceManager()->hasResource(KoCanvasResource::CurrentGeneratorConfiguration)) {
        d->currentGenerator = canvas()->resourceManager()->resource(KoCanvasResource::CurrentGeneratorConfiguration).value<KisFilterConfiguration*>();
    }

    d->m_isActive = true;
    Q_EMIT isActiveChanged(true);
}

void KisTool::deactivate()
{
    d->m_isActive = false;
    Q_EMIT isActiveChanged(false);

    KoToolBase::deactivate();
}

void KisTool::canvasResourceChanged(int key, const QVariant & v)
{
    switch (key) {
    case(KoCanvasResource::ForegroundColor):
        d->currentFgColor = v.value<KoColor>();
        break;
    case(KoCanvasResource::BackgroundColor):
        d->currentBgColor = v.value<KoColor>();
        break;
    case(KoCanvasResource::CurrentPattern):
        d->currentPattern = v.value<KoPatternSP>();
        break;
    case(KoCanvasResource::CurrentGradient):
        d->currentGradient = v.value<KoAbstractGradientSP>();
        break;
    case(KoCanvasResource::HdrExposure):
        d->currentExposure = static_cast<float>(v.toDouble());
        break;
    case(KoCanvasResource::CurrentGeneratorConfiguration):
        d->currentGenerator = static_cast<KisFilterConfiguration*>(v.value<void *>());
        break;
    case(KoCanvasResource::CurrentKritaNode):
        resetCursorStyle();
        break;
    default:
        break; // Do nothing
    };
}

void KisTool::updateSettingsViews()
{
}

QPointF KisTool::widgetCenterInWidgetPixels()
{
    KisCanvas2 *kritaCanvas = dynamic_cast<KisCanvas2*>(canvas());
    Q_ASSERT(kritaCanvas);

    const KisCoordinatesConverter *converter = kritaCanvas->coordinatesConverter();
    return converter->flakeToWidget(converter->flakeCenterPoint());
}

QPointF KisTool::convertDocumentToWidget(const QPointF& pt)
{
    KisCanvas2 *kritaCanvas = dynamic_cast<KisCanvas2*>(canvas());
    Q_ASSERT(kritaCanvas);

    return kritaCanvas->coordinatesConverter()->documentToWidget(pt);
}

QPointF KisTool::convertToPixelCoord(KoPointerEvent *e)
{
    if (!image())
        return e->point;

    return image()->documentToPixel(e->point);
}

QPointF KisTool::convertToPixelCoord(const QPointF& pt)
{
    if (!image())
        return pt;

    return image()->documentToPixel(pt);
}

QPointF KisTool::convertToPixelCoordAndAlignOnWidget(const QPointF &pt)
{
    KisCanvas2 *canvas2 = dynamic_cast<KisCanvas2 *>(canvas());
    KIS_ASSERT(canvas2);
    const KisCoordinatesConverter *converter = canvas2->coordinatesConverter();
    const QPointF imagePos = converter->widgetToImage(QPointF(converter->documentToWidget(pt).toPoint()));
    return imagePos;
}

QPointF KisTool::convertToPixelCoordAndSnap(KoPointerEvent *e, const QPointF &offset, bool useModifiers)
{
    if (!image())
        return e->point;

    KoSnapGuide *snapGuide = canvas()->snapGuide();
    QPointF pos = snapGuide->snap(e->point, offset, useModifiers ? e->modifiers() : Qt::NoModifier);

    return image()->documentToPixel(pos);
}

QPointF KisTool::convertToPixelCoordAndSnap(const QPointF& pt, const QPointF &offset)
{
    if (!image())
        return pt;

    KoSnapGuide *snapGuide = canvas()->snapGuide();
    QPointF pos = snapGuide->snap(pt, offset, Qt::NoModifier);

    return image()->documentToPixel(pos);
}

QPoint KisTool::convertToImagePixelCoordFloored(KoPointerEvent *e)
{
    if (!image())
        return e->point.toPoint();

    return image()->documentToImagePixelFloored(e->point);
}

QPointF KisTool::viewToPixel(const QPointF &viewCoord) const
{
    if (!image())
        return viewCoord;

    return image()->documentToPixel(canvas()->viewConverter()->viewToDocument(viewCoord));
}

QRectF KisTool::convertToPt(const QRectF &rect)
{
    if (!image())
        return rect;
    QRectF r;
    //We add 1 in the following to the extreme coords because a pixel always has size
    r.setCoords(int(rect.left()) / image()->xRes(), int(rect.top()) / image()->yRes(),
                int(rect.right()) / image()->xRes(), int( rect.bottom()) / image()->yRes());
    return r;
}

qreal KisTool::convertToPt(qreal value)
{
    const qreal avgResolution = 0.5 * (image()->xRes() + image()->yRes());
    return value / avgResolution;
}

QPointF KisTool::pixelToView(const QPoint &pixelCoord) const
{
    if (!image())
        return pixelCoord;
    QPointF documentCoord = image()->pixelToDocument(pixelCoord);
    return canvas()->viewConverter()->documentToView(documentCoord);
}

QPointF KisTool::pixelToView(const QPointF &pixelCoord) const
{
    if (!image())
        return pixelCoord;
    QPointF documentCoord = image()->pixelToDocument(pixelCoord);
    return canvas()->viewConverter()->documentToView(documentCoord);
}

QRectF KisTool::pixelToView(const QRectF &pixelRect) const
{
    if (!image()) {
        return pixelRect;
    }
    QPointF topLeft = pixelToView(pixelRect.topLeft());
    QPointF bottomRight = pixelToView(pixelRect.bottomRight());
    return {topLeft, bottomRight};
}

QPainterPath KisTool::pixelToView(const QPainterPath &pixelPolygon) const
{
    QTransform matrix;
    qreal zoomX, zoomY;
    canvas()->viewConverter()->zoom(&zoomX, &zoomY);
    matrix.scale(zoomX/image()->xRes(), zoomY/ image()->yRes());
    return matrix.map(pixelPolygon);
}

KisOptimizedBrushOutline KisTool::pixelToView(const KisOptimizedBrushOutline &path) const
{
    KisCanvas2 *canvas2 = dynamic_cast<KisCanvas2 *>(canvas());
    KIS_ASSERT(canvas2);
    const KisCoordinatesConverter *coordsConverter = canvas2->coordinatesConverter();
    return path.mapped(coordsConverter->imageToDocumentTransform() * coordsConverter->documentToFlakeTransform());
}


QPolygonF KisTool::pixelToView(const QPolygonF &pixelPath) const
{
    QTransform matrix;
    qreal zoomX, zoomY;
    canvas()->viewConverter()->zoom(&zoomX, &zoomY);
    matrix.scale(zoomX/image()->xRes(), zoomY/ image()->yRes());
    return matrix.map(pixelPath);
}

void KisTool::updateCanvasPixelRect(const QRectF &pixelRect)
{
    canvas()->updateCanvas(convertToPt(pixelRect));
}

void KisTool::updateCanvasViewRect(const QRectF &viewRect)
{
    canvas()->updateCanvas(canvas()->viewConverter()->viewToDocument(viewRect));
}

KisImageWSP KisTool::image() const
{
    // For now, krita tools only work in krita, not for a krita shape. Krita shapes are for 2.1
    KisCanvas2 * kisCanvas = dynamic_cast<KisCanvas2*>(canvas());
    if (kisCanvas) {
        return kisCanvas->currentImage();
    }

    return 0;

}

QCursor KisTool::cursor() const
{
    return d->cursor;
}

KoPatternSP KisTool::currentPattern()
{
    return d->currentPattern;
}

KoAbstractGradientSP KisTool::currentGradient()
{
    return d->currentGradient;
}

KisPaintOpPresetSP KisTool::currentPaintOpPreset()
{
    QVariant v = canvas()->resourceManager()->resource(KoCanvasResource::CurrentPaintOpPreset);
    if (v.isNull()) {
        return 0;
    }
    else {
        return v.value<KisPaintOpPresetSP>();
    }
}

KisNodeSP KisTool::currentNode() const
{
    KisNodeSP node = canvas()->resourceManager()->resource(KoCanvasResource::CurrentKritaNode).value<KisNodeWSP>();
    return node;
}

KisNodeList KisTool::selectedNodes() const
{
    KisCanvas2 * kiscanvas = static_cast<KisCanvas2*>(canvas());
    KisViewManager* viewManager = kiscanvas->viewManager();
    return viewManager->nodeManager()->selectedNodes();
}

KoColor KisTool::currentFgColor()
{
    return d->currentFgColor;
}

KoColor KisTool::currentBgColor()
{
    return d->currentBgColor;
}

KisImageWSP KisTool::currentImage()
{
    return image();
}

KisFilterConfigurationSP  KisTool::currentGenerator()
{
    return d->currentGenerator;
}

void KisTool::setMode(ToolMode mode) {
    d->m_mode = mode;
}

KisTool::ToolMode KisTool::mode() const {
    return d->m_mode;
}

void KisTool::setCursor(const QCursor &cursor)
{
    d->cursor = cursor;
}

KisTool::AlternateAction KisTool::actionToAlternateAction(ToolAction action) {
    KIS_ASSERT_RECOVER_RETURN_VALUE(action != Primary, Secondary);
    return (AlternateAction)action;
}

void KisTool::activatePrimaryAction()
{
    resetCursorStyle();
}

void KisTool::deactivatePrimaryAction()
{
    resetCursorStyle();
}

void KisTool::beginPrimaryAction(KoPointerEvent *event)
{
    Q_UNUSED(event);
}

void KisTool::beginPrimaryDoubleClickAction(KoPointerEvent *event)
{
    beginPrimaryAction(event);
}

void KisTool::continuePrimaryAction(KoPointerEvent *event)
{
    Q_UNUSED(event);
}

void KisTool::endPrimaryAction(KoPointerEvent *event)
{
    Q_UNUSED(event);
}

bool KisTool::primaryActionSupportsHiResEvents() const
{
    return false;
}

void KisTool::activateAlternateAction(AlternateAction action)
{
    Q_UNUSED(action);
}

void KisTool::deactivateAlternateAction(AlternateAction action)
{
    Q_UNUSED(action);
}

void KisTool::beginAlternateAction(KoPointerEvent *event, AlternateAction action)
{
    Q_UNUSED(event);
    Q_UNUSED(action);
}

void KisTool::beginAlternateDoubleClickAction(KoPointerEvent *event, AlternateAction action)
{
    beginAlternateAction(event, action);
}

void KisTool::continueAlternateAction(KoPointerEvent *event, AlternateAction action)
{
    Q_UNUSED(event);
    Q_UNUSED(action);
}

void KisTool::endAlternateAction(KoPointerEvent *event, AlternateAction action)
{
    Q_UNUSED(event);
    Q_UNUSED(action);
}

bool KisTool::alternateActionSupportsHiResEvents(AlternateAction action) const
{
    Q_UNUSED(action);
    return false;
}

bool KisTool::supportsPaintingAssistants() const
{
    return false;
}

void KisTool::mouseDoubleClickEvent(KoPointerEvent *event)
{
    Q_UNUSED(event);
}

void KisTool::mouseTripleClickEvent(KoPointerEvent *event)
{
    mouseDoubleClickEvent(event);
}

void KisTool::mousePressEvent(KoPointerEvent *event)
{
    Q_UNUSED(event);
}

void KisTool::mouseReleaseEvent(KoPointerEvent *event)
{
    Q_UNUSED(event);
}

void KisTool::mouseMoveEvent(KoPointerEvent *event)
{
    Q_UNUSED(event);
}

void KisTool::deleteSelection()
{
    // ImageStudio: with a layer mask targeted, Delete fills the selection in
    // the mask with the background colour (as a grey), as in the classic
    // editor. The mask has no Layers-panel row, so the selected rows would
    // otherwise send the clear to its layer.
    if (KisLayerMaskLink::isLayerMask(currentNode())) {
        if (!blockUntilOperationsFinished()) return;
        KisCanvas2 *kiscanvas = static_cast<KisCanvas2*>(canvas());
        KisLayerMaskEditing::fillMask(image(), currentNode(), kiscanvas->viewManager()->selection(),
                                      canvas()->resourceManager()->backgroundColor(),
                                      kundo2_i18n("Clear"));
        return;
    }

    KisResourcesSnapshotSP resources =
        new KisResourcesSnapshot(image(), currentNode(), this->canvas()->resourceManager(), 0, selectedNodes());

    if (!blockUntilOperationsFinished()) {
        return;
    }

    if (!KisToolUtils::clearImage(image(), resources->selectedNodes(), resources->activeSelection())) {
        KoToolBase::deleteSelection();
    }
}

bool KisTool::warnIfEmbeddedObject()
{
    KisNodeSP node = currentNode();
    if (!node || !node->inherits("KisEmbeddedObjectLayer")) return false;

    QString name;
    if (KoToolFactoryBase *factory = KoToolRegistry::instance()->value(toolId())) {
        name = factory->toolTip();
        const int bracket = name.indexOf(QLatin1String(" ("));
        if (bracket > 0) name.truncate(bracket);
        name = name.toLower();
    }
    return KisEmbeddedObjectActions::warnNotDirectlyEditable(node, name);
}

KisTool::NodePaintAbility KisTool::nodePaintAbility()
{
    KisNodeSP node = currentNode();

    if (canvas()->resourceManager()->resource(KoCanvasResource::CurrentPaintOpPreset).isNull()) {
        return NodePaintAbility::UNPAINTABLE;
    }

    if (!node) {
        return NodePaintAbility::UNPAINTABLE;
    }

    if (node->inherits("KisShapeLayer")) {
        return NodePaintAbility::VECTOR;
    }
    if (node->inherits("KisCloneLayer")) {
        return NodePaintAbility::CLONE;
    }
    if (node->paintDevice()) {

        KisPaintOpPresetSP currentPaintOpPreset = canvas()->resourceManager()->resource(KoCanvasResource::CurrentPaintOpPreset).value<KisPaintOpPresetSP>();
        if (currentPaintOpPreset->paintOp().id() == "mypaintbrush") {
            const KoColorSpace *colorSpace = node->paintDevice()->colorSpace();
            if (colorSpace->colorModelId() != RGBAColorModelID) {
                return NodePaintAbility::MYPAINTBRUSH_UNPAINTABLE;
            }
        }

        return NodePaintAbility::PAINT;
    }

    return NodePaintAbility::UNPAINTABLE;
}

void KisTool::newActivationWithExternalSource(KisPaintDeviceSP externalSource)
{
    Q_UNUSED(externalSource);
}

QWidget* KisTool::createOptionWidget()
{
    d->optionWidget = new QLabel(i18n("No options"));
    d->optionWidget->setObjectName("SpecialSpacer");
    return d->optionWidget;
}

#define NEAR_VAL -1000.0
#define FAR_VAL 1000.0
#define PROGRAM_VERTEX_ATTRIBUTE 0

void KisTool::paintToolOutline(QPainter* painter, const KisOptimizedBrushOutline &path)
{
    KisOpenGLCanvas2 *canvasWidget = dynamic_cast<KisOpenGLCanvas2 *>(canvas()->canvasWidget());
    if (canvasWidget)  {
        painter->beginNativePainting();
        canvasWidget->paintToolOutline(path, decorationThickness());
        painter->endNativePainting();
    }
    else {
        painter->save();
        painter->setCompositionMode(QPainter::RasterOp_SourceXorDestination);
        QPen p = QColor(128, 255, 128);
        p.setCosmetic(true);
        p.setWidth(decorationThickness());
        painter->setPen(p);

        for (auto it = path.begin(); it != path.end(); ++it) {
            painter->drawPolyline(*it);
        }

        painter->restore();
    }
}

namespace {
QFont measureTagFont()
{
    QFont font = QApplication::font();
    font.setPixelSize(11);
    return font;
}

// ImageStudio: labels that start with one of these tokens get a small drawn
// glyph instead of text (fonts on Windows don't all carry the arrow glyphs):
// "|<-" for horizontal distance, a down arrow onto a bar for vertical distance.
const qreal measureGlyphSize = 9.0;

int measureGlyphKind(const QString &label)
{
    if (label.startsWith(QChar(0xE001))) return 1;
    if (label.startsWith(QChar(0xE002))) return 2;
    if (label.startsWith(QChar(0xE003))) return 3;
    if (label.startsWith(QChar(0xE004))) return 4;
    return 0;
}

QString measureLabelText(const QString &label)
{
    return measureGlyphKind(label) ? label.mid(1) : label;
}

qreal measureLabelWidth(const QFontMetricsF &fm, const QString &label)
{
    const qreal glyph = measureGlyphKind(label) ? measureGlyphSize + 2.0 : 0.0;
    return glyph + fm.horizontalAdvance(measureLabelText(label));
}

void paintMeasureGlyph(QPainter *painter, int kind, const QRectF &cell)
{
    const qreal s = measureGlyphSize;
    const QPointF o(qRound(cell.left()) + 0.5, qRound(cell.center().y() - s / 2.0) + 0.5);
    painter->save();
    QPen pen(painter->pen().color(), 1.0);
    pen.setCapStyle(Qt::FlatCap);
    painter->setPen(pen);
    painter->setRenderHint(QPainter::Antialiasing, false);
    if (kind == 1) {
        // arrow pointing right onto a bar, as the classic editor draws it
        painter->drawLine(o + QPointF(s - 1, 1), o + QPointF(s - 1, s - 1));
        painter->drawLine(o + QPointF(0, s / 2), o + QPointF(s - 3, s / 2));
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->drawLine(o + QPointF(s - 3, s / 2), o + QPointF(s - 6, s / 2 - 3));
        painter->drawLine(o + QPointF(s - 3, s / 2), o + QPointF(s - 6, s / 2 + 3));
    } else if (kind == 2) {
        // arrow pointing down onto a bar
        painter->drawLine(o + QPointF(s / 2, 0), o + QPointF(s / 2, s - 3));
        painter->drawLine(o + QPointF(1, s - 1), o + QPointF(s - 1, s - 1));
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->drawLine(o + QPointF(s / 2, s - 3), o + QPointF(s / 2 - 3, s - 6));
        painter->drawLine(o + QPointF(s / 2, s - 3), o + QPointF(s / 2 + 3, s - 6));
    } else if (kind == 3) {
        // bar on the left, arrow pointing left onto it
        painter->drawLine(o + QPointF(0, 1), o + QPointF(0, s - 1));
        painter->drawLine(o + QPointF(2, s / 2), o + QPointF(s - 1, s / 2));
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->drawLine(o + QPointF(2, s / 2), o + QPointF(5, s / 2 - 3));
        painter->drawLine(o + QPointF(2, s / 2), o + QPointF(5, s / 2 + 3));
    } else if (kind == 4) {
        // arrow pointing up onto a bar
        painter->drawLine(o + QPointF(1, 0), o + QPointF(s - 1, 0));
        painter->drawLine(o + QPointF(s / 2, 2), o + QPointF(s / 2, s - 1));
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->drawLine(o + QPointF(s / 2, 2), o + QPointF(s / 2 - 3, 5));
        painter->drawLine(o + QPointF(s / 2, 2), o + QPointF(s / 2 + 3, 5));
    }
    painter->restore();
}
}

namespace {
struct PendingTransformGrab {
    bool valid = false;
    QPointF docPoint;
    Qt::KeyboardModifiers modifiers;
};
PendingTransformGrab &pendingTransformGrab()
{
    static PendingTransformGrab grab;
    return grab;
}
}

void KisTool::setPendingTransformGrab(const QPointF &docPoint, Qt::KeyboardModifiers modifiers)
{
    PendingTransformGrab &g = pendingTransformGrab();
    g.valid = true;
    g.docPoint = docPoint;
    g.modifiers = modifiers;
}

bool KisTool::takePendingTransformGrab(QPointF *docPoint, Qt::KeyboardModifiers *modifiers)
{
    PendingTransformGrab &g = pendingTransformGrab();
    if (!g.valid) return false;
    g.valid = false;
    if (docPoint) *docPoint = g.docPoint;
    if (modifiers) *modifiers = g.modifiers;
    return true;
}

QString KisTool::measureTagGlyphDX(bool negative)
{
    return QString(QChar(negative ? 0xE003 : 0xE001));
}

QString KisTool::measureTagGlyphDY(bool negative)
{
    return QString(QChar(negative ? 0xE004 : 0xE002));
}

QRectF KisTool::measureTagRect(const QPointF &viewAnchor,
                               const QList<QPair<QString, QString>> &rows,
                               MeasureTagPlacement placement) const
{
    const QFontMetricsF fm(measureTagFont());
    qreal labelWidth = 0;
    qreal valueWidth = 0;
    for (const auto &row : rows) {
        labelWidth = qMax(labelWidth, measureLabelWidth(fm, row.first));
        valueWidth = qMax(valueWidth, fm.horizontalAdvance(row.second));
    }
    const qreal padX = 7.0;
    const qreal padY = 4.0;
    const qreal gap = 4.0;
    const QSizeF size(padX * 2 + labelWidth + gap + valueWidth,
                      padY * 2 + fm.height() * rows.size());

    const qreal offset = 16.0;
    QRectF rect(viewAnchor + QPointF(offset, offset), size);
    if (placement == MeasureTagAboveRight) {
        // the classic Move readout: its lower-left corner 11 px right of
        // and 17 px above the pointer tip, clear of the arrow cursor
        // (measured on the classic editor at 150% display scale)
        rect.moveBottomLeft(viewAnchor + QPointF(11.0, -17.0));
    }

    const QWidget *widget = canvas() ? canvas()->canvasWidget() : nullptr;
    if (widget) {
        const QRectF bounds = widget->rect();
        if (rect.right() > bounds.right() - 2) {
            rect.moveRight(viewAnchor.x() - offset);
        }
        if (rect.bottom() > bounds.bottom() - 2) {
            rect.moveBottom(viewAnchor.y() - offset);
        }
        if (rect.top() < bounds.top() + 2) {
            rect.moveTop(viewAnchor.y() + offset + 8.0);
        }
    }
    return rect;
}

namespace {

// UI scale step of the classic editor: 1 or 2 (the screen ratio rounded)
int classicUiScale(qreal dpr)
{
    return qMax(1, qRound(dpr));
}

// Liang-Barsky clip of segment a-b to rc; false if nothing is left
bool clipSegment(QPointF &a, QPointF &b, const QRectF &rc)
{
    qreal t0 = 0.0, t1 = 1.0;
    const qreal dx = b.x() - a.x();
    const qreal dy = b.y() - a.y();
    const qreal p[4] = {-dx, dx, -dy, dy};
    const qreal q[4] = {a.x() - rc.left(), rc.right() - a.x(),
                        a.y() - rc.top(), rc.bottom() - a.y()};
    for (int i = 0; i < 4; ++i) {
        if (qFuzzyIsNull(p[i])) {
            if (q[i] < 0) return false;
        } else {
            const qreal r = q[i] / p[i];
            if (p[i] < 0) {
                if (r > t1) return false;
                if (r > t0) t0 = r;
            } else {
                if (r < t0) return false;
                if (r < t1) t1 = r;
            }
        }
    }
    const QPointF a0 = a;
    a = a0 + t0 * QPointF(dx, dy);
    b = a0 + t1 * QPointF(dx, dy);
    return true;
}

// handle square in device pixels around a device-space center
QRect classicHandleDeviceRect(const QPointF &deviceCenter, int scale)
{
    const int size = 7 * scale;
    const int cx = qRound(deviceCenter.x());
    const int cy = qRound(deviceCenter.y());
    return QRect(cx - size / 2, cy - size / 2, size, size);
}

}

QRectF KisTool::classicHandleRect(const QPointF &widgetCenter, qreal dpr)
{
    dpr = qMax(dpr, qreal(1e-3));
    const QRect r = classicHandleDeviceRect(widgetCenter * dpr, classicUiScale(dpr));
    return QRectF(r.x() / dpr, r.y() / dpr, r.width() / dpr, r.height() / dpr);
}

void KisTool::paintClassicTransformBox(QPainter &gc,
                                       const QPolygonF &quad,
                                       const QVector<QPointF> &handles)
{
    QPaintDevice *device = gc.device();
    if (!device || quad.size() < 2) return;

    const qreal dpr = qMax(device->devicePixelRatioF(), qreal(1e-3));
    const int scale = classicUiScale(dpr);
    const int border = scale;
    const qreal period = 2.0 * scale;

    // current painter coordinates -> device pixels
    const QTransform toDevice = gc.transform() * QTransform::fromScale(dpr, dpr);

    // ImageStudio: the classic editor draws two looks. With its graphics
    // processor on (the default) the box is a thin solid blue line with
    // white, blue-edged square handles; with the graphics processor off it
    // falls back to a grey dotted line with hollow handles. We follow it:
    // the GPU (OpenGL) canvas gets the blue box, the software canvas the
    // dotted one. Blue measured from DDintzner's screenshots (Dec 2026).
    if (dynamic_cast<KisOpenGLCanvas2*>(device)) {
        static const QColor boxBlue(55, 142, 240);
        const int handleSize = 6 * scale;
        QPolygonF deviceQuad;
        Q_FOREACH (const QPointF &pt, quad) deviceQuad << toDevice.map(pt);
        bool axisAligned = true;
        for (int i = 0; i < deviceQuad.size(); ++i) {
            const QPointF d = deviceQuad[(i + 1) % deviceQuad.size()] - deviceQuad[i];
            if (qAbs(d.x()) > 0.01 && qAbs(d.y()) > 0.01) axisAligned = false;
        }

        gc.save();
        gc.setTransform(QTransform::fromScale(1.0 / dpr, 1.0 / dpr));
        gc.setRenderHint(QPainter::Antialiasing, !axisAligned);
        QPen pen(boxBlue);
        pen.setWidth(1);
        pen.setCosmetic(true);
        gc.setPen(pen);
        gc.setBrush(Qt::NoBrush);
        if (axisAligned) {
            // land the 1 px line on whole device pixels
            QPolygonF snapped;
            Q_FOREACH (const QPointF &pt, deviceQuad) snapped << QPointF(qFloor(pt.x()) + 0.5, qFloor(pt.y()) + 0.5);
            gc.drawPolygon(snapped);
        } else {
            gc.drawPolygon(deviceQuad);
        }
        gc.setRenderHint(QPainter::Antialiasing, false);
        Q_FOREACH (const QPointF &pt, handles) {
            const QPointF c = toDevice.map(pt);
            const QRect hr(qFloor(c.x()) - handleSize / 2, qFloor(c.y()) - handleSize / 2, handleSize, handleSize);
            gc.fillRect(hr, boxBlue);
            gc.fillRect(hr.adjusted(border, border, -border, -border), Qt::white);
        }
        gc.restore();
        return;
    }

    QVector<QRect> handleRects;
    Q_FOREACH (const QPointF &pt, handles) {
        handleRects << classicHandleDeviceRect(toDevice.map(pt), scale);
    }

    QVector<QRect> deviceRects;

    // dotted outline: one device pixel every `period`, measured from each
    // corner, left out inside the handles (they are hollow)
    const QRectF deviceBounds = QRectF(0, 0, device->width() * dpr, device->height() * dpr).adjusted(-16, -16, 16, 16);
    QSet<QPair<int, int>> seen;
    for (int i = 0; i < quad.size(); ++i) {
        QPointF a = toDevice.map(quad[i]);
        QPointF b = toDevice.map(quad[(i + 1) % quad.size()]);
        const QPointF start = a;
        const qreal fullLen = std::hypot(b.x() - a.x(), b.y() - a.y());
        if (fullLen < 0.5 || !clipSegment(a, b, deviceBounds)) continue;

        const QPointF dir = (b - a) / std::hypot(b.x() - a.x(), b.y() - a.y());
        // keep the dot phase anchored at the corner when the edge is clipped
        const qreal skipped = std::hypot(a.x() - start.x(), a.y() - start.y());
        const qreal len = std::hypot(b.x() - a.x(), b.y() - a.y());
        qreal d = std::ceil(skipped / period) * period - skipped;
        for (; d <= len; d += period) {
            const QPointF p = a + dir * d;
            const int px = qFloor(p.x());
            const int py = qFloor(p.y());
            bool inHandle = false;
            Q_FOREACH (const QRect &hr, handleRects) {
                if (hr.adjusted(-1, -1, 1, 1).contains(px, py)) {
                    inHandle = true;
                    break;
                }
            }
            if (inHandle) continue;
            const QPair<int, int> key(px, py);
            if (seen.contains(key)) continue;
            seen.insert(key);
            deviceRects << QRect(px, py, 1, 1);
        }
    }

    // hollow handles
    Q_FOREACH (const QRect &hr, handleRects) {
        const int s = hr.width();
        deviceRects << QRect(hr.left(), hr.top(), s, border);
        deviceRects << QRect(hr.left(), hr.top() + s - border, s, border);
        deviceRects << QRect(hr.left(), hr.top() + border, border, s - 2 * border);
        deviceRects << QRect(hr.left() + s - border, hr.top() + border, border, s - 2 * border);
    }

    if (deviceRects.isEmpty()) return;

    static const QColor boxGrey(128, 128, 128);

    KisOpenGLCanvas2 *glCanvas = dynamic_cast<KisOpenGLCanvas2*>(device);
    if (glCanvas) {
        QVector<QRectF> widgetRects;
        widgetRects.reserve(deviceRects.size());
        Q_FOREACH (const QRect &r, deviceRects) {
            widgetRects << QRectF(r.x() / dpr, r.y() / dpr, r.width() / dpr, r.height() / dpr);
        }
        gc.beginNativePainting();
        glCanvas->paintContrastRects(widgetRects, boxGrey);
        gc.endNativePainting();
    } else {
        gc.save();
        gc.setTransform(QTransform::fromScale(1.0 / dpr, 1.0 / dpr));
        gc.setRenderHint(QPainter::Antialiasing, false);
        gc.setCompositionMode(QPainter::CompositionMode_Difference);
        Q_FOREACH (const QRect &r, deviceRects) {
            gc.fillRect(r, boxGrey);
        }
        gc.restore();
    }
}

QRectF KisTool::paintMeasureTag(QPainter *painter, const QPointF &viewAnchor,
                                const QList<QPair<QString, QString>> &rows,
                                MeasureTagPlacement placement)
{
    if (rows.isEmpty()) return QRectF();

    const QRectF rect = measureTagRect(viewAnchor, rows, placement);
    const QFont font = measureTagFont();
    const QFontMetricsF fm(font);
    qreal labelWidth = 0;
    bool hasGlyphs = false;
    for (const auto &row : rows) {
        labelWidth = qMax(labelWidth, measureLabelWidth(fm, row.first));
        hasGlyphs |= measureGlyphKind(row.first) != 0;
    }

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(QPen(QColor(78, 78, 78), 1.0));
    painter->setBrush(QColor(38, 38, 38, 235));
    painter->drawRoundedRect(rect.adjusted(0.5, 0.5, -0.5, -0.5), 4.0, 4.0);

    painter->setFont(font);
    painter->setPen(QColor(232, 232, 232));
    qreal y = rect.top() + 4.0;
    for (const auto &row : rows) {
        const QRectF labelRect(rect.left() + 7.0, y, labelWidth, fm.height());
        const int glyph = measureGlyphKind(row.first);
        if (glyph) {
            paintMeasureGlyph(painter, glyph, labelRect);
            const QRectF textRect = labelRect.adjusted(measureGlyphSize + 2.0, 0, 0, 0);
            painter->drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter, measureLabelText(row.first));
        } else {
            painter->drawText(labelRect, (hasGlyphs ? Qt::AlignLeft : Qt::AlignRight) | Qt::AlignVCenter, row.first);
        }
        const QRectF valueRect(labelRect.right() + 4.0, y,
                               rect.right() - 7.0 - labelRect.right() - 4.0, fm.height());
        // values line up on their right edge, as in the classic editor
        painter->drawText(valueRect, Qt::AlignRight | Qt::AlignVCenter, row.second);
        y += fm.height();
    }
    painter->restore();
    return rect;
}

void KisTool::paintSelectionAnts(QPainter *painter, const QPainterPath &viewPath)
{
    // Same look as the finished selection (KisSelectionDecoration): a white
    // solid line under black 4px dashes, scaled by the decoration thickness.
    static const int antLength = 4;
    static const int antSpace = 4;
    static const int antStepMs = 150;
    static QElapsedTimer clock;
    if (!clock.isValid()) clock.start();

    QPen antsPen;
    QPen outlinePen;
    KisPaintingTweaks::initAntsPen(&antsPen, &outlinePen, antLength, antSpace);
    antsPen.setWidth(decorationThickness());
    outlinePen.setWidth(decorationThickness());
    antsPen.setDashOffset((clock.elapsed() / antStepMs) % (antLength + antSpace));

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, false);
    painter->setBrush(Qt::NoBrush);
    painter->setPen(outlinePen);
    painter->drawPath(viewPath);
    painter->setPen(antsPen);
    painter->drawPath(viewPath);
    painter->restore();

    // Keep the ants marching: ask for one more repaint of this area after a
    // step. Each repaint that still draws ants schedules the next one, so the
    // animation stops on its own once the shape is finished or cancelled.
    const qreal margin = 2.0 * decorationThickness() + 2.0;
    d->antsDocRect = canvas()->viewConverter()->viewToDocument(
        viewPath.boundingRect().adjusted(-margin, -margin, margin, margin));

    if (!d->antsTimer) {
        d->antsTimer = new QTimer(this);
        d->antsTimer->setSingleShot(true);
        connect(d->antsTimer, &QTimer::timeout, this, [this]() {
            if (canvas() && !d->antsDocRect.isEmpty()) {
                canvas()->updateCanvas(d->antsDocRect);
            }
        });
    }
    if (!d->antsTimer->isActive()) {
        d->antsTimer->start(antStepMs);
    }
}

void KisTool::resetCursorStyle()
{
    // ImageStudio: Preferences > Cursors > Other Cursors: Precise (or Caps Lock)
    if (!(flags() & FLAG_USES_CUSTOM_PRESET) && KisImageStudioCursors::effectiveOtherCursorsPrecise()) {
        useCursor(KisCursor::crossCursor());
        return;
    }
    useCursor(d->cursor);
}

bool KisTool::overrideCursorIfNotEditable(bool checkVisibility)
{
    // override cursor for canvas iff this tool is active
    // and we can't paint on the active layer
    if (isActive()) {
        KisNodeSP node = currentNode();
        if (node && !node->isEditable(checkVisibility)) {
            canvas()->setCursor(Qt::ForbiddenCursor);
            return true;
        }
    }
    return false;
}

bool KisTool::blockUntilOperationsFinished()
{
    KisCanvas2 * kiscanvas = static_cast<KisCanvas2*>(canvas());
    KisViewManager* viewManager = kiscanvas->viewManager();
    return viewManager->blockUntilOperationsFinished(image());
}

void KisTool::blockUntilOperationsFinishedForced()
{
    KisCanvas2 * kiscanvas = static_cast<KisCanvas2*>(canvas());
    KisViewManager* viewManager = kiscanvas->viewManager();
    viewManager->blockUntilOperationsFinishedForced(image());
}

bool KisTool::isActive() const
{
    return d->m_isActive;
}

bool KisTool::nodeEditable(bool checkVisibility)
{
    KisNodeSP node = currentNode();
    if (!node) {
        return false;
    }

    if (!currentPaintOpPreset()) {
        return false;
    }

    bool blockedNoIndirectPainting = false;

    const bool presetUsesIndirectPainting =
        !currentPaintOpPreset()->settings()->paintIncremental();

    if (!presetUsesIndirectPainting) {
        const KisIndirectPaintingSupport *indirectPaintingLayer =
                dynamic_cast<const KisIndirectPaintingSupport*>(node.data());
        if (indirectPaintingLayer) {
            blockedNoIndirectPainting = !indirectPaintingLayer->supportsNonIndirectPainting();
        }
    }

    // ImageStudio: Move and Free Transform pass false, so they work on hidden layers
    bool nodeEditable = node->isEditable(checkVisibility) && !blockedNoIndirectPainting;

    if (!nodeEditable) {
        KisCanvas2 * kiscanvas = static_cast<KisCanvas2*>(canvas());
        QString message = KisToolUtils::nodeEditableMessage(node, blockedNoIndirectPainting);
        kiscanvas->viewManager()->showFloatingMessage(message, KisIconUtils::loadIcon("object-locked"));
    }
    return nodeEditable;
}

bool KisTool::selectionEditable()
{
    KisCanvas2 * kisCanvas = static_cast<KisCanvas2*>(canvas());
    KisViewManager * view = kisCanvas->viewManager();

    bool editable = view->selectionEditable();
    if (!editable) {
        KisCanvas2 * kiscanvas = static_cast<KisCanvas2*>(canvas());
        kiscanvas->viewManager()->showFloatingMessage(i18n("Local selection is locked."), KisIconUtils::loadIcon("object-locked"));
    }
    return editable;
}

void KisTool::listenToModifiers(bool listen)
{
    Q_UNUSED(listen);
}

bool KisTool::listeningToModifiers()
{
    return false;
}
