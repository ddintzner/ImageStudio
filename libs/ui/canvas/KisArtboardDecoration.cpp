/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <QVariant>
#include "KisArtboardDecoration.h"

#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>

#include "artboards/IsArtboards.h"
#include "KisView.h"
#include "KisViewManager.h"
#include "kis_canvas2.h"
#include "kis_coordinates_converter.h"
#include "kis_group_layer.h"
#include "kis_image.h"
#include "kis_node_manager.h"
#include "kis_projection_leaf.h"

const QString KisArtboardDecoration::Id = QStringLiteral("imagestudio_artboards");

namespace {
QFont labelFont(bool selected)
{
    QFont font;
    font.setPixelSize(12);
    font.setBold(selected);
    return font;
}

/// gap between an artboard's top edge and its name, in widget pixels
const qreal LabelGap = 5.0;
}

KisArtboardDecoration::KisArtboardDecoration(QPointer<KisView> view)
    : KisCanvasDecoration(Id, view)
{
    setVisible(true);
    connectImage();
    if (view && view->viewManager() && view->viewManager()->nodeManager()) {
        connect(view->viewManager()->nodeManager(), SIGNAL(sigNodeActivated(KisNodeSP)),
                this, SLOT(requestUpdate()));
    }
}

KisArtboardDecoration::~KisArtboardDecoration()
{
}

void KisArtboardDecoration::connectImage()
{
    if (!view() || !view()->image()) return;
    KisImage *image = view()->image().data();
    connect(image, SIGNAL(sigLayersChangedAsync()), this, SLOT(requestUpdate()));
    connect(image, SIGNAL(sigNodeChanged(KisNodeSP)), this, SLOT(requestUpdate()));
    connect(image, SIGNAL(sigNodeAddedAsync(KisNodeSP, KisNodeAdditionFlags)), this, SLOT(requestUpdate()));
    connect(image, SIGNAL(sigRemoveNodeAsync(KisNodeSP)), this, SLOT(requestUpdate()));
    connect(image, SIGNAL(sigSizeChanged(QPointF, QPointF)), this, SLOT(requestUpdate()));
}

void KisArtboardDecoration::requestUpdate()
{
    if (view() && view()->canvasBase()) view()->canvasBase()->updateCanvasDecorations();
}

QRectF KisArtboardDecoration::labelRect(KisGroupLayerSP artboard, const KisCoordinatesConverter *converter)
{
    if (!artboard || !converter) return QRectF();
    const QPointF topLeft = converter->imageToWidget(QPointF(artboard->artboardInfo().rect.topLeft()));
    const QFontMetricsF fm(labelFont(true));
    const qreal w = fm.horizontalAdvance(artboard->name()) + 2;
    const qreal h = fm.height();
    return QRectF(topLeft.x(), topLeft.y() - LabelGap - h, w, h);
}

KisGroupLayerSP KisArtboardDecoration::labelAt(KisImageSP image, const KisCoordinatesConverter *converter,
                                               const QPointF &widgetPoint)
{
    Q_FOREACH (KisGroupLayerSP ab, IsArtboards::artboards(image)) {
        if (!ab->visible()) continue;
        if (labelRect(ab, converter).adjusted(-2, -2, 2, 2).contains(widgetPoint)) return ab;
    }
    return KisGroupLayerSP();
}

void KisArtboardDecoration::drawDecoration(QPainter &gc, const QRectF &,
                                           const KisCoordinatesConverter *converter, KisCanvas2 *canvas)
{
    if (!canvas || !converter) return;
    KisImageSP image = canvas->image();
    if (!image) return;

    const QList<KisGroupLayerSP> boards = IsArtboards::artboards(image);
    const QList<KisGroupLayerSP> frames = IsArtboards::frames(image);
    if (boards.isEmpty() && frames.isEmpty()) return;

    KisNodeSP current = view() ? view()->currentNode() : KisNodeSP();
    KisGroupLayerSP selected = IsArtboards::artboardOf(current);
    const QTransform t = converter->imageToWidgetTransform();

    gc.save();
    gc.setRenderHint(QPainter::Antialiasing, false);

    if (!boards.isEmpty()) {
        // Matte: the canvas around the artboards. Layers on no artboard
        // stay visible where they have pixels.
        QPainterPath matte;
        matte.addRect(QRectF(image->bounds()));
        QPainterPath keep;
        for (KisGroupLayerSP ab : boards) {
            if (ab->visible()) keep.addRect(QRectF(ab->artboardInfo().rect));
        }
        for (KisNodeSP node = image->root()->firstChild(); node; node = node->nextSibling()) {
            if (IsArtboards::asArtboard(node) || !node->visible() || !node->projectionLeaf()->isLayer()) continue;
            const QRect bounds = node->exactBounds();
            if (!bounds.isEmpty()) keep.addRect(QRectF(bounds));
        }
        matte = matte.subtracted(keep);
        gc.fillPath(t.map(matte), IsArtboards::matteColor());

        // borders and names
        const bool borders = IsArtboards::showBorders();
        for (KisGroupLayerSP ab : boards) {
            if (!ab->visible()) continue;
            const QRectF r = t.mapRect(QRectF(ab->artboardInfo().rect));
            if (borders) {
                gc.setPen(QPen(QColor(0, 0, 0, 110), 1));
                gc.setBrush(Qt::NoBrush);
                gc.drawRect(r.adjusted(-0.5, -0.5, 0.5, 0.5));
            }
            const bool isSelected = ab == selected;
            gc.setFont(labelFont(isSelected));
            gc.setPen(isSelected ? QColor(Qt::white) : QColor(0xa8, 0xa8, 0xa8));
            const QRectF label = labelRect(ab, converter);
            gc.drawText(label, Qt::AlignLeft | Qt::AlignBottom | Qt::TextSingleLine, ab->name());
        }
    }

    // empty frames: grey placeholder with an X
    gc.setRenderHint(QPainter::Antialiasing, true);
    for (KisGroupLayerSP frame : frames) {
        if (!frame->visible() || frame->childCount() > 0) continue;
        const KisFrameInfo info = frame->frameInfo();
        QPainterPath shape;
        if (info.shape == KisFrameInfo::Ellipse) {
            shape.addEllipse(QRectF(info.rect));
        } else {
            shape.addRect(QRectF(info.rect));
        }
        const QPainterPath mapped = t.map(shape);
        gc.fillPath(mapped, QColor(0xd8, 0xd8, 0xd8));
        gc.save();
        gc.setClipPath(mapped);
        const QPolygonF corners = t.map(QPolygonF(QRectF(info.rect)));
        gc.setPen(QPen(QColor(0xa0, 0xa0, 0xa0), 1));
        gc.drawLine(corners[0], corners[2]);
        gc.drawLine(corners[1], corners[3]);
        gc.restore();
        gc.setPen(QPen(QColor(0x90, 0x90, 0x90), 1));
        gc.setBrush(Qt::NoBrush);
        gc.drawPath(mapped);
    }

    gc.restore();
}
