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

#include <QFontMetrics>
#include <QPainter>

struct KisGuidesDecoration::Private
{
    KisGuidesConfig guidesConfig;
    QList<QPair<Qt::Orientation, int>> selected;
    QString readoutText;
    QPointF readoutPos;
};

void KisGuidesDecoration::setSelectedGuides(const QList<QPair<Qt::Orientation, int>> &guides)
{
    m_d->selected = guides;
}

void KisGuidesDecoration::setDragReadout(const QString &text, const QPointF &widgetPos)
{
    m_d->readoutText = text;
    m_d->readoutPos = widgetPos;
}

QColor KisGuidesDecoration::selectedGuideColor(const QColor &c)
{
    // Selected guides switch to a contrasting color, as in the classic
    // editor: light guides (cyan by default) turn blue, blue or dark guides
    // turn cyan.
    const bool blueish = c.blue() > 200 && c.red() < 110 && c.green() < 160;
    if (blueish || c.lightness() < 110) {
        return QColor(74, 255, 255);
    }
    return QColor(0, 0, 255);
}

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
    painter.setTransform(QTransform());
    painter.setRenderHints(QPainter::Antialiasing, false);

    auto penFor = [&](Qt::Orientation o, int index, qreal pos) {
        QPen pen = guidesPen;
        QColor c = m_d->guidesConfig.guideColor(o, pos);
        if (m_d->selected.contains(qMakePair(o, index))) {
            c = selectedGuideColor(c);
        }
        pen.setColor(c);
        return pen;
    };

    const QList<qreal> &hLines = m_d->guidesConfig.horizontalGuideLines();
    for (int i = 0; i < hLines.size(); i++) {
        const qreal guide = hLines[i];
        if (guide < updateArea.top() - borderDelta ||
            guide > updateArea.bottom() + borderDelta) {

            continue;
        }

        const QPoint p0 = converter->documentToWidget(QPointF(updateArea.left() - borderDelta, guide)).toPoint();
        const QPoint p1 = converter->documentToWidget(QPointF(updateArea.right() + borderDelta, guide)).toPoint();
        painter.setPen(penFor(Qt::Horizontal, i, guide));
        painter.drawLine(p0, p1);
    }

    const QList<qreal> &vLines = m_d->guidesConfig.verticalGuideLines();
    for (int i = 0; i < vLines.size(); i++) {
        const qreal guide = vLines[i];
        if (guide < updateArea.left() - borderDelta ||
            guide > updateArea.right() + borderDelta) {

            continue;
        }

        const QPoint p0 = converter->documentToWidget(QPointF(guide, updateArea.top() - borderDelta)).toPoint();
        const QPoint p1 = converter->documentToWidget(QPointF(guide, updateArea.bottom() + borderDelta)).toPoint();
        painter.setPen(penFor(Qt::Vertical, i, guide));
        painter.drawLine(p0, p1);
    }

    // Position tag next to the pointer while dragging, same look as the
    // Free Transform W/H tag.
    if (!m_d->readoutText.isEmpty()) {
        QFont font = painter.font();
        font.setPixelSize(12);
        painter.setFont(font);
        const QFontMetrics fm(font);
        const int pad = 6;
        const QSizeF size(fm.horizontalAdvance(m_d->readoutText) + 2 * pad, fm.height() + pad);
        const QRectF box(m_d->readoutPos + QPointF(16, 12), size);

        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(50, 50, 50, 235));
        painter.drawRoundedRect(box, 4, 4);
        painter.setPen(QColor(240, 240, 240));
        painter.drawText(box, Qt::AlignCenter, m_d->readoutText);
    }

    painter.restore();
}
