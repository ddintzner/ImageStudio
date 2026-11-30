/*
 *  SPDX-FileCopyrightText: 2016 Dmitry Kazakov <dimula73@gmail.com>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "kis_guides_decoration.h"

#include <KisDocument.h>
#include "kis_config.h"
#include "kis_guides_config.h"
#include "kis_coordinates_converter.h"
#include "kis_canvas2.h"

struct KisGuidesDecoration::Private
{
    KisGuidesConfig guidesConfig;
};

KisGuidesDecoration::KisGuidesDecoration(QPointer<KisView> view)
    : KisCanvasDecoration(GUIDES_DECORATION_ID, view),
      m_d(new Private)
{
    setPriority(90);
}

KisGuidesDecoration::~KisGuidesDecoration()
{
}

void KisGuidesDecoration::setGuidesConfig(const KisGuidesConfig &value)
{
    m_d->guidesConfig = value;
}

const KisGuidesConfig& KisGuidesDecoration::guidesConfig() const
{
    return m_d->guidesConfig;
}


void KisGuidesDecoration::drawDecoration(QPainter &painter, const QRectF& updateAreaIn, const KisCoordinatesConverter *converter, KisCanvas2 *canvas)
{

    const qreal borderDelta = 2.0;
    const QPen guidesPen(m_d->guidesConfig.guidesPen());

    // Guides run across the whole canvas widget, past the image edges, as in
    // the classic desktop editor. The OpenGL canvas only passes the image
    // rectangle here, so widen it to the widget.
    QRectF updateArea = updateAreaIn;
    if (canvas && canvas->canvasWidget()) {
        updateArea = converter->widgetToDocument(QRectF(canvas->canvasWidget()->rect()));
    }

    painter.save();
    painter.setPen(guidesPen);
    painter.setTransform(QTransform());
    painter.setRenderHints(QPainter::Antialiasing, false);
    painter.setRenderHints(QPainter::Antialiasing, false);

    Q_FOREACH (qreal guide, m_d->guidesConfig.horizontalGuideLines()) {
        if (guide < updateArea.top() - borderDelta ||
            guide > updateArea.bottom() + borderDelta) {

            continue;
        }

        const QPoint p0 = converter->documentToWidget(QPointF(updateArea.left() - borderDelta, guide)).toPoint();
        const QPoint p1 = converter->documentToWidget(QPointF(updateArea.right() + borderDelta, guide)).toPoint();
        painter.drawLine(p0, p1);
    }

    Q_FOREACH (qreal guide, m_d->guidesConfig.verticalGuideLines()) {
        if (guide < updateArea.left() - borderDelta ||
            guide > updateArea.right() + borderDelta) {

            continue;
        }

        const QPoint p0 = converter->documentToWidget(QPointF(guide, updateArea.top() - borderDelta)).toPoint();
        const QPoint p1 = converter->documentToWidget(QPointF(guide, updateArea.bottom() + borderDelta)).toPoint();
        painter.drawLine(p0, p1);
    }

    painter.restore();
}
