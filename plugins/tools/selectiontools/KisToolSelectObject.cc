/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisToolSelectObject.h"

#include <QPainter>

#include <KisCursorOverrideLock.h>
#include <KoPointerEvent.h>
#include <canvas/kis_canvas2.h>
#include <kis_cursor.h>
#include <kis_image.h>
#include <kis_paint_device.h>
#include <kis_painter.h>
#include <kis_pixel_selection.h>
#include <kis_selection.h>
#include <kis_selection_options.h>
#include <kis_selection_tool_helper.h>
#include <KisViewManager.h>
#include <klocalizedstring.h>
#include <ksharedconfig.h>

#include "KisSmartSelectToolUtils.h"

KisToolSelectObject::KisToolSelectObject(KoCanvasBase *canvas)
    : KisToolSelect(canvas, KisCursor::crossCursor(), i18n("Object Selection"))
{
    setObjectName("tool_select_object");
}

KisToolSelectObject::~KisToolSelectObject()
{
}

void KisToolSelectObject::activate(const QSet<KoShape*> &shapes)
{
    KisToolSelect::activate(shapes);
    m_config = KSharedConfig::openConfig()->group(toolId());
    m_mode = m_config.readEntry("mode", int(Rectangle));
    m_autoEnhance = m_config.readEntry("autoEnhance", true);
    m_objectSubtract = m_config.readEntry("objectSubtract", true);
}

void KisToolSelectObject::deactivate()
{
    clearRegion();
    KisToolSelect::deactivate();
}

void KisToolSelectObject::setObjectMode(int mode)
{
    m_mode = qBound(0, mode, 1);
    if (m_config.isValid()) m_config.writeEntry("mode", m_mode);
}

void KisToolSelectObject::setAutoEnhance(bool on)
{
    m_autoEnhance = on;
    if (m_config.isValid()) m_config.writeEntry("autoEnhance", on);
}

void KisToolSelectObject::setObjectSubtract(bool on)
{
    m_objectSubtract = on;
    if (m_config.isValid()) m_config.writeEntry("objectSubtract", on);
}

void KisToolSelectObject::resetCursorStyle()
{
    if (selectionAction() == SELECTION_ADD) {
        useCursor(KisCursor::load("tool_rectangular_selection_cursor_add.png", 6, 6));
    } else if (selectionAction() == SELECTION_SUBTRACT) {
        useCursor(KisCursor::load("tool_rectangular_selection_cursor_sub.png", 6, 6));
    } else if (selectionAction() == SELECTION_INTERSECT) {
        useCursor(KisCursor::load("tool_rectangular_selection_cursor_inter.png", 6, 6));
    } else {
        useCursor(KisCursor::load("tool_rectangular_selection_cursor.png", 6, 6));
    }
}

QPolygonF KisToolSelectObject::region() const
{
    if (m_mode == Lasso) return m_lasso;
    return QPolygonF(QRectF(m_start, m_current).normalized());
}

void KisToolSelectObject::clearRegion()
{
    const QRectF old = region().boundingRect();
    m_lasso.clear();
    m_start = m_current = QPointF();
    if (!old.isEmpty()) updateCanvasPixelRect(old.adjusted(-3, -3, 3, 3));
}

void KisToolSelectObject::beginPrimaryAction(KoPointerEvent *event)
{
    KisToolSelect::beginPrimaryAction(event);
    if (isMovingSelection()) return;

    KisNodeSP node = currentNode();
    if (!node || !node->projection() || !selectionEditable()) {
        event->ignore();
        return;
    }
    if (!beginSelectInteraction()) return;

    m_start = m_current = convertToPixelCoord(event);
    m_lasso.clear();
    m_lasso << m_start;
}

void KisToolSelectObject::continuePrimaryAction(KoPointerEvent *event)
{
    if (isMovingSelection() || !isSelecting()) {
        KisToolSelect::continuePrimaryAction(event);
        return;
    }
    const QRectF old = region().boundingRect();
    m_current = convertToPixelCoord(event);
    if (m_mode == Lasso) m_lasso << m_current;
    updateCanvasPixelRect(old.united(region().boundingRect()).adjusted(-3, -3, 3, 3));
}

void KisToolSelectObject::endPrimaryAction(KoPointerEvent *event)
{
    if (isMovingSelection() || !isSelecting()) {
        KisToolSelect::endPrimaryAction(event);
        return;
    }
    m_current = convertToPixelCoord(event);
    finish();
    clearRegion();
    endSelectInteraction();
}

void KisToolSelectObject::finish()
{
    KisCanvas2 *kisCanvas = dynamic_cast<KisCanvas2 *>(canvas());
    KisNodeSP node = currentNode();
    if (!kisCanvas || !node || !node->projection()) return;

    const QPolygonF poly = region();
    const QRectF bounds = poly.boundingRect();
    if (bounds.width() < 3 || bounds.height() < 3) {
        // a click without a drag deselects in New mode, like the marquee
        if (selectionAction() == SELECTION_REPLACE || selectionAction() == SELECTION_DEFAULT) {
            KisSelectionToolHelper helper(kisCanvas, kundo2_i18n("Deselect"));
            helper.selectPixelSelection(new KisPixelSelection(new KisSelectionDefaultBounds(node->projection())),
                                        SELECTION_REPLACE);
        }
        return;
    }

    const SelectionAction action = selectionAction();
    const bool replace = action == SELECTION_REPLACE || action == SELECTION_DEFAULT;

    KisPixelSelectionSP selection;
    if (action == SELECTION_SUBTRACT && !m_objectSubtract) {
        // Object Subtract off: take away exactly the drawn region
        selection = new KisPixelSelection(new KisSelectionDefaultBounds(node->projection()));
        KisPainter painter(selection);
        painter.setPaintColor(KoColor(Qt::black, selection->colorSpace()));
        painter.setAntiAliasPolygonFill(true);
        painter.setFillStyle(KisPainter::FillStyleForegroundColor);
        painter.setStrokeStyle(KisPainter::StrokeStyleNone);
        QPainterPath path;
        path.addPolygon(poly);
        path.closeSubpath();
        painter.paintPainterPath(path);
        selection->invalidateOutlineCache();
    } else {
        KisCursorOverrideLock cursorLock(KisCursor::waitCursor());
        KisPaintDeviceSP source = sampleLayersMode() == SampleAllLayers
            ? KisPaintDeviceSP(image()->projection()) : node->projection();
        const KisSmartSelect::ReadPixels pixels = KisSmartSelectToolUtils::readPixels(source);
        QRect rect;
        QImage mask = KisSmartSelect::objectSelect(image()->bounds().size(), pixels, poly, &rect);
        if (mask.isNull()) return;
        if (m_autoEnhance) mask = KisSmartSelect::autoEnhance(pixels(rect, rect.size()), mask);
        selection = KisSmartSelectToolUtils::toPixelSelection(mask, rect, node->projection());
    }

    KisSelectionToolHelper helper(kisCanvas, kundo2_i18n("Object Selection"));
    helper.selectPixelSelection(selection, replace ? SELECTION_REPLACE : action);

    // as in the classic editor: after the first selection, New becomes Add
    if (replace && selectionOptionWidget()) {
        selectionOptionWidget()->setAction(SELECTION_ADD);
    }
}

void KisToolSelectObject::paint(QPainter &painter, const KoViewConverter &converter)
{
    Q_UNUSED(converter);
    if (!isSelecting()) return;
    const QPolygonF poly = region();
    if (poly.size() < 2) return;

    QPainterPath path;
    path.addPolygon(pixelToView(poly));
    if (m_mode == Lasso) path.closeSubpath();
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(Qt::white, 0));
    painter.drawPath(path);
    QPen dashes(Qt::black, 0);
    dashes.setDashPattern({4, 4});
    painter.setPen(dashes);
    painter.drawPath(path);
    painter.restore();
}
