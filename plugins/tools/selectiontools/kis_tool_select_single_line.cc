/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "kis_tool_select_single_line.h"

#include <QPainter>

#include <klocalizedstring.h>

#include "KoPointerEvent.h"
#include "KoViewConverter.h"

#include "canvas/kis_canvas2.h"
#include "kis_command_utils.h"
#include "kis_cursor.h"
#include "kis_default_bounds.h"
#include "kis_image.h"
#include "kis_painter.h"
#include "kis_pixel_selection.h"
#include "kis_processing_applicator.h"
#include "kis_selection_tool_helper.h"

KisToolSelectSingleLine::KisToolSelectSingleLine(KoCanvasBase *canvas, Qt::Orientation orientation)
    : KisToolSelect(canvas,
                    KisCursor::load("tool_rectangular_selection_cursor.png", 6, 6),
                    orientation == Qt::Horizontal ? i18n("Single Row Selection")
                                                  : i18n("Single Column Selection"))
    , m_orientation(orientation)
{
    setObjectName(orientation == Qt::Horizontal ? "tool_select_single_row" : "tool_select_single_column");
}

KisToolSelectSingleLine::~KisToolSelectSingleLine()
{
}

QRect KisToolSelectSingleLine::lineRect(const QPoint &pixel) const
{
    KisImageSP img = image();
    if (!img) return QRect();
    const QRect bounds = img->bounds();
    if (m_orientation == Qt::Horizontal) {
        const int y = qBound(bounds.top(), pixel.y(), bounds.bottom());
        return QRect(bounds.left(), y, bounds.width(), 1);
    }
    const int x = qBound(bounds.left(), pixel.x(), bounds.right());
    return QRect(x, bounds.top(), 1, bounds.height());
}

void KisToolSelectSingleLine::updatePreview(const QPoint &pixel)
{
    const QRect old = m_previewRect;
    m_previewRect = lineRect(pixel);
    m_previewActive = m_previewRect.isValid();
    if (old.isValid()) {
        updateCanvasPixelRect(QRectF(old).adjusted(-2, -2, 2, 2));
    }
    if (m_previewActive) {
        updateCanvasPixelRect(QRectF(m_previewRect).adjusted(-2, -2, 2, 2));
    }
}

void KisToolSelectSingleLine::clearPreview()
{
    if (m_previewActive) {
        updateCanvasPixelRect(QRectF(m_previewRect).adjusted(-2, -2, 2, 2));
    }
    m_previewActive = false;
    m_previewRect = QRect();
}

void KisToolSelectSingleLine::deactivate()
{
    clearPreview();
    KisToolSelect::deactivate();
}

void KisToolSelectSingleLine::paint(QPainter &painter, const KoViewConverter &converter)
{
    Q_UNUSED(converter);
    if (!m_previewActive) return;

    const QRectF viewRect = pixelToView(QRectF(m_previewRect));
    painter.save();
    QPen pen(Qt::black, 1, Qt::DashLine);
    pen.setCosmetic(true);
    painter.setPen(QPen(Qt::white, 1));
    painter.drawRect(viewRect);
    painter.setPen(pen);
    painter.drawRect(viewRect);
    painter.restore();
}

void KisToolSelectSingleLine::beginPrimaryAction(KoPointerEvent *event)
{
    KisToolSelectBase::beginPrimaryAction(event);
    if (isMovingSelection()) {
        return;
    }

    if (!currentNode() || !selectionEditable() || !image()) {
        event->ignore();
        return;
    }

    beginSelectInteraction();
    updatePreview(convertToImagePixelCoordFloored(event));
}

void KisToolSelectSingleLine::continuePrimaryAction(KoPointerEvent *event)
{
    if (isMovingSelection()) {
        KisToolSelectBase::continuePrimaryAction(event);
        return;
    }
    if (isSelecting()) {
        updatePreview(convertToImagePixelCoordFloored(event));
    }
}

void KisToolSelectSingleLine::endPrimaryAction(KoPointerEvent *event)
{
    if (isMovingSelection()) {
        KisToolSelectBase::endPrimaryAction(event);
        return;
    }
    if (!isSelecting()) {
        return;
    }

    const QRect rc = lineRect(convertToImagePixelCoordFloored(event));
    clearPreview();
    endSelectInteraction();

    KisCanvas2 *kisCanvas = dynamic_cast<KisCanvas2 *>(canvas());
    if (!kisCanvas || !rc.isValid()) {
        return;
    }

    const KUndo2MagicString title = m_orientation == Qt::Horizontal
        ? kundo2_i18n("Select Single Row")
        : kundo2_i18n("Select Single Column");

    KisSelectionToolHelper helper(kisCanvas, title);

    KisProcessingApplicator applicator(currentImage(),
                                       currentNode(),
                                       KisProcessingApplicator::NONE,
                                       KisImageSignalVector(),
                                       title);

    KisPixelSelectionSP tmpSel = new KisPixelSelection(new KisDefaultBounds(currentImage()));

    KUndo2Command *cmd = new KisCommandUtils::LambdaCommand(
        [tmpSel, rc]() mutable -> KUndo2Command * {
            tmpSel->select(rc, MAX_SELECTED);
            QPainterPath path;
            path.addRect(rc);
            tmpSel->setOutlineCache(path);
            return 0;
        });

    applicator.applyCommand(cmd, KisStrokeJobData::SEQUENTIAL);
    helper.selectPixelSelection(applicator, tmpSel, selectionAction());
    applicator.end();
}
