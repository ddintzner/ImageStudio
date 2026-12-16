/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_LAYER_MASK_OVERLAY_DECORATION_H
#define KIS_LAYER_MASK_OVERLAY_DECORATION_H

#include <QImage>
#include <QColor>

#include "kis_canvas_decoration.h"
#include "kis_types.h"

/**
 * ImageStudio: the \ key of the classic editor. Shows the active layer's
 * mask over the image as a coloured overlay: the hidden areas are tinted
 * with the mask's Mask Options colour and opacity (red, 50% by default).
 * Selecting another layer turns it off.
 */
class KRITAUI_EXPORT KisLayerMaskOverlayDecoration : public KisCanvasDecoration
{
    Q_OBJECT
public:
    static const QString Id;

    explicit KisLayerMaskOverlayDecoration(QPointer<KisView> view);
    ~KisLayerMaskOverlayDecoration() override;

    /// turns the overlay on for the active layer's mask, or off
    void toggle();
    /// called when the active node changes: off when another layer is targeted
    void activeNodeChanged();

protected:
    void drawDecoration(QPainter &gc, const QRectF &updateArea,
                        const KisCoordinatesConverter *converter, KisCanvas2 *canvas) override;

private:
    KisNodeSP activeLayer() const;
    void requestUpdate();

    KisNodeWSP m_layer;
    QMetaObject::Connection m_imageConnection;
    // the overlay image, rebuilt when the mask or its options change
    QImage m_cache;
    const void *m_cacheMask {nullptr};
    int m_cacheSequence {-1};
    QColor m_cacheColor;
    int m_cacheOpacity {-1};
    QRect m_cacheBounds;
};

#endif
