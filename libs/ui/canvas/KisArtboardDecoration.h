/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef KIS_ARTBOARD_DECORATION_H
#define KIS_ARTBOARD_DECORATION_H

#include "kis_canvas_decoration.h"
#include "kis_types.h"

class KisCoordinatesConverter;

/**
 * ImageStudio: draws artboards and frames on the canvas, like the classic
 * editor. In a document with artboards the canvas around them gets the
 * matte colour, each artboard a thin border and its name above its
 * top-left corner (white and bold when it is the selected one). Empty
 * frames show a grey placeholder with an X.
 */
class KRITAUI_EXPORT KisArtboardDecoration : public KisCanvasDecoration
{
    Q_OBJECT
public:
    static const QString Id;

    explicit KisArtboardDecoration(QPointer<KisView> view);
    ~KisArtboardDecoration() override;

    /// The artboard whose name label is under @p widgetPoint, or null
    static KisGroupLayerSP labelAt(KisImageSP image, const KisCoordinatesConverter *converter,
                                   const QPointF &widgetPoint);
    /// The name label of @p artboard in widget pixels
    static QRectF labelRect(KisGroupLayerSP artboard, const KisCoordinatesConverter *converter);

protected:
    void drawDecoration(QPainter &gc, const QRectF &updateArea,
                        const KisCoordinatesConverter *converter, KisCanvas2 *canvas) override;

private Q_SLOTS:
    void requestUpdate();

private:
    void connectImage();
};

#endif
