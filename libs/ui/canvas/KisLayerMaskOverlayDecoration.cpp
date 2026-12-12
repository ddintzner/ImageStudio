/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <QVariant>
#include "KisLayerMaskOverlayDecoration.h"

#include <QPainter>
#include <QVector>

#include <KisLayerMaskLink.h>
#include "KisLayerMaskActions.h"
#include "KisView.h"
#include "kis_canvas2.h"
#include "kis_coordinates_converter.h"
#include "kis_image.h"
#include "kis_mask.h"
#include "kis_node.h"
#include "kis_pixel_selection.h"
#include "kis_selection.h"

const QString KisLayerMaskOverlayDecoration::Id = QStringLiteral("imagestudio_layer_mask_overlay");

namespace {
/// the overlay is kept at most this many pixels on its longer side
const int MaxOverlaySide = 4096;
}

KisLayerMaskOverlayDecoration::KisLayerMaskOverlayDecoration(QPointer<KisView> view)
    : KisCanvasDecoration(Id, view)
{
    setVisible(false);
}

KisLayerMaskOverlayDecoration::~KisLayerMaskOverlayDecoration()
{
}

KisNodeSP KisLayerMaskOverlayDecoration::activeLayer() const
{
    KisNodeSP node = view() ? view()->currentNode() : KisNodeSP();
    if (node && KisLayerMaskLink::isLayerMask(node)) node = node->parent();
    return node;
}

void KisLayerMaskOverlayDecoration::toggle()
{
    if (visible()) {
        setVisible(false);
        m_layer = nullptr;
    } else {
        KisNodeSP layer = activeLayer();
        if (!KisLayerMaskLink::maskOf(layer)) return;
        m_layer = layer;
        setVisible(true);
        // repaint as the mask is painted
        QObject::disconnect(m_imageConnection);
        if (view() && view()->image()) {
            m_imageConnection = connect(view()->image().data(), &KisImage::sigImageUpdated, this, [this]() {
                if (visible()) requestUpdate();
            });
        }
    }
    requestUpdate();
}

void KisLayerMaskOverlayDecoration::activeNodeChanged()
{
    if (!visible()) return;
    KisNodeSP layer = m_layer;
    if (activeLayer() != layer) {
        setVisible(false);
        m_layer = nullptr;
        m_cache = QImage();
        requestUpdate();
    }
}

void KisLayerMaskOverlayDecoration::requestUpdate()
{
    if (view() && view()->canvasBase()) view()->canvasBase()->updateCanvasDecorations();
}

void KisLayerMaskOverlayDecoration::drawDecoration(QPainter &gc, const QRectF &,
                                                   const KisCoordinatesConverter *converter, KisCanvas2 *canvas)
{
    if (!canvas) return;
    KisNodeSP layer = m_layer;
    KisNodeSP maskNode = KisLayerMaskLink::maskOf(layer);
    KisMask *mask = dynamic_cast<KisMask *>(maskNode.data());
    KisImageSP image = canvas->image();
    if (!mask || !image || !mask->selection()) return;

    KisPixelSelectionSP ps = mask->selection()->pixelSelection();
    const QRect bounds = image->bounds();
    if (bounds.isEmpty() || !ps) return;

    const QColor color = KisLayerMaskActions::overlayColor(maskNode);
    const int opacity = KisLayerMaskActions::overlayOpacity(maskNode);
    const int sequence = ps->sequenceNumber();

    if (m_cache.isNull() || m_cacheMask != mask || m_cacheSequence != sequence ||
        m_cacheColor != color || m_cacheOpacity != opacity || m_cacheBounds != bounds) {

        const qreal scale = qMin<qreal>(1.0, qreal(MaxOverlaySide) / qMax(bounds.width(), bounds.height()));
        const QSize size(qMax(1, qRound(bounds.width() * scale)), qMax(1, qRound(bounds.height() * scale)));

        QImage img(size, QImage::Format_Indexed8);
        // a hidden pixel (0) gets the full tint, a shown one (255) none
        QVector<QRgb> table(256);
        for (int v = 0; v < 256; ++v) {
            const int a = (255 - v) * opacity / 100;
            table[v] = qPremultiply(qRgba(color.red(), color.green(), color.blue(), a));
        }
        img.setColorTable(table);

        QVector<quint8> row(bounds.width());
        for (int y = 0; y < size.height(); ++y) {
            const int sy = bounds.y() + qMin(bounds.height() - 1, int(y / scale));
            ps->readBytes(row.data(), bounds.x(), sy, bounds.width(), 1);
            uchar *dst = img.scanLine(y);
            if (scale >= 1.0) {
                memcpy(dst, row.constData(), size_t(size.width()));
            } else {
                for (int x = 0; x < size.width(); ++x) {
                    dst[x] = row[qMin(bounds.width() - 1, int(x / scale))];
                }
            }
        }

        m_cache = img;
        m_cacheMask = mask;
        m_cacheSequence = sequence;
        m_cacheColor = color;
        m_cacheOpacity = opacity;
        m_cacheBounds = bounds;
    }

    gc.save();
    gc.setTransform(converter->imageToWidgetTransform(), true);
    gc.drawImage(QRectF(bounds), m_cache);
    gc.restore();
}
