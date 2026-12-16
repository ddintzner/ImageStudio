/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisToolSelectQuick.h"

#include <QPainter>
#include <QtConcurrent>

#include <KisCursorOverrideLock.h>
#include <KisOptimizedBrushOutline.h>
#include <KoPointerEvent.h>
#include <canvas/kis_canvas2.h>
#include <kis_cursor.h>
#include <kis_image.h>
#include <kis_paint_device.h>
#include <kis_pixel_selection.h>
#include <kis_selection.h>
#include <kis_selection_options.h>
#include <kis_selection_tool_helper.h>
#include <KisViewManager.h>
#include <klocalizedstring.h>
#include <ksharedconfig.h>

#include "KisSmartSelectToolUtils.h"

KisToolSelectQuick::KisToolSelectQuick(KoCanvasBase *canvas)
    : KisToolSelect(canvas, KisCursor::crossCursor(), i18n("Quick Selection"))
{
    setObjectName("tool_select_quick");
    connect(&m_watcher, &QFutureWatcher<QPair<QImage, QRect>>::finished,
            this, &KisToolSelectQuick::slotPreviewReady);
}

KisToolSelectQuick::~KisToolSelectQuick()
{
    m_watcher.waitForFinished();
}

void KisToolSelectQuick::activate(const QSet<KoShape*> &shapes)
{
    KisToolSelect::activate(shapes);
    m_config = KSharedConfig::openConfig()->group(toolId());
    m_brushSize = m_config.readEntry("brushSize", 30.0);
    m_hardness = m_config.readEntry("hardness", 100);
    m_spacing = m_config.readEntry("spacing", 25);
    m_sizeControl = m_config.readEntry("sizeControl", 0);
    m_autoEnhance = m_config.readEntry("autoEnhance", false);

    // [ and ] resize the brush, as they do for the painting tools
    if (QAction *a = action("increase_brush_size")) {
        connect(a, SIGNAL(triggered()), this, SLOT(increaseBrushSize()), Qt::UniqueConnection);
    }
    if (QAction *a = action("decrease_brush_size")) {
        connect(a, SIGNAL(triggered()), this, SLOT(decreaseBrushSize()), Qt::UniqueConnection);
    }
}

void KisToolSelectQuick::deactivate()
{
    cancelStroke();
    if (QAction *a = action("increase_brush_size")) disconnect(a, nullptr, this, nullptr);
    if (QAction *a = action("decrease_brush_size")) disconnect(a, nullptr, this, nullptr);
    m_cursorVisible = false;
    updateOutlineArea();
    KisToolSelect::deactivate();
}

void KisToolSelectQuick::setBrushSize(qreal px)
{
    m_brushSize = qBound<qreal>(1, px, 5000);
    if (m_config.isValid()) m_config.writeEntry("brushSize", m_brushSize);
    updateOutlineArea();
}

void KisToolSelectQuick::setHardness(int percent)
{
    m_hardness = qBound(0, percent, 100);
    if (m_config.isValid()) m_config.writeEntry("hardness", m_hardness);
}

void KisToolSelectQuick::setSpacing(int percent)
{
    m_spacing = qBound(1, percent, 1000);
    if (m_config.isValid()) m_config.writeEntry("spacing", m_spacing);
}

void KisToolSelectQuick::setSizeControl(int control)
{
    m_sizeControl = qBound(0, control, 2);
    if (m_config.isValid()) m_config.writeEntry("sizeControl", m_sizeControl);
}

void KisToolSelectQuick::setAutoEnhance(bool on)
{
    m_autoEnhance = on;
    if (m_config.isValid()) m_config.writeEntry("autoEnhance", on);
}

namespace {
// the classic editor's bracket steps
qreal nextSize(qreal size, bool up)
{
    const qreal steps[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 20, 30, 40, 50, 60, 70, 80, 90, 100,
                           125, 150, 175, 200, 250, 300, 350, 400, 500, 600, 700, 800, 900,
                           1000, 1250, 1500, 1750, 2000, 2500, 3000, 3500, 4000, 4500, 5000};
    if (up) {
        for (qreal s : steps) if (s > size + 0.5) return s;
        return 5000;
    }
    qreal best = 1;
    for (qreal s : steps) if (s < size - 0.5) best = s;
    return best;
}
}

void KisToolSelectQuick::increaseBrushSize()
{
    setBrushSize(nextSize(m_brushSize, true));
    Q_EMIT brushSizeChangedByKey(m_brushSize);
}

void KisToolSelectQuick::decreaseBrushSize()
{
    setBrushSize(nextSize(m_brushSize, false));
    Q_EMIT brushSizeChangedByKey(m_brushSize);
}

void KisToolSelectQuick::resetCursorStyle()
{
    // the brush circle is drawn by paint(); the pointer is a small cross
    useCursor(KisCursor::crossCursor());
}

void KisToolSelectQuick::mouseMoveEvent(KoPointerEvent *event)
{
    KisToolSelect::mouseMoveEvent(event);
    updateOutlineArea();
    m_cursorPos = convertToPixelCoord(event);
    m_cursorVisible = true;
    updateOutlineArea();
}

void KisToolSelectQuick::updateOutlineArea()
{
    const qreal r = m_brushSize / 2.0 + 2;
    updateCanvasPixelRect(QRectF(m_cursorPos - QPointF(r, r), QSizeF(2 * r, 2 * r)));
}

void KisToolSelectQuick::beginPrimaryAction(KoPointerEvent *event)
{
    KisToolSelect::beginPrimaryAction(event);
    if (isMovingSelection()) return;

    KisNodeSP node = currentNode();
    KisPaintDeviceSP dev;
    if (!node || !(dev = node->projection()) || !selectionEditable()) {
        event->ignore();
        return;
    }
    if (!beginSelectInteraction()) return;

    m_watcher.waitForFinished();

    const SelectionAction action = selectionAction();
    m_subtract = action == SELECTION_SUBTRACT;
    m_replace = action == SELECTION_REPLACE || action == SELECTION_DEFAULT;

    // Snapshots: the cut reads them on a worker thread while the user drags
    KisPaintDeviceSP source = sampleLayersMode() == SampleAllLayers
        ? KisPaintDeviceSP(image()->projection()) : dev;
    m_source = new KisPaintDevice(*source);

    KisPixelSelectionSP existing;
    KisCanvas2 *kisCanvas = dynamic_cast<KisCanvas2 *>(canvas());
    if (!m_replace && kisCanvas && kisCanvas->viewManager()->selection()) {
        existing = new KisPixelSelection(*kisCanvas->viewManager()->selection()->pixelSelection());
    }

    m_session.reset(new KisSmartSelect::QuickSelectSession(
        image()->bounds().size(), KisSmartSelectToolUtils::readPixels(m_source),
        KisSmartSelectToolUtils::readMask(existing), m_subtract));
    m_pending.clear();
    m_hasLastDab = false;
    m_previewOutline = QPainterPath();

    addDabsTo(convertToPixelCoord(event), event->pressure());
    startPreviewIfIdle();
}

void KisToolSelectQuick::addDabsTo(const QPointF &pos, qreal pressure)
{
    const qreal size = m_sizeControl == 1 ? m_brushSize * qBound<qreal>(0.02, pressure, 1.0) : m_brushSize;
    const qreal radius = qMax<qreal>(0.5, size / 2.0);
    if (!m_hasLastDab) {
        m_pending.append({pos, radius});
        m_lastDab = pos;
        m_hasLastDab = true;
        return;
    }
    const qreal step = qMax<qreal>(1.0, m_brushSize * m_spacing / 100.0);
    QPointF from = m_lastDab;
    qreal dist = QLineF(from, pos).length();
    while (dist >= step) {
        const QPointF next = from + (pos - from) * (step / dist);
        m_pending.append({next, radius});
        from = next;
        dist = QLineF(from, pos).length();
    }
    m_lastDab = from;
}

void KisToolSelectQuick::continuePrimaryAction(KoPointerEvent *event)
{
    if (isMovingSelection() || !isSelecting() || !m_session) {
        KisToolSelect::continuePrimaryAction(event);
        return;
    }
    updateOutlineArea();
    m_cursorPos = convertToPixelCoord(event);
    updateOutlineArea();
    addDabsTo(m_cursorPos, event->pressure());
    startPreviewIfIdle();
}

void KisToolSelectQuick::startPreviewIfIdle()
{
    if (!m_session || m_watcher.isRunning() || m_pending.isEmpty()) return;
    const QSharedPointer<KisSmartSelect::QuickSelectSession> session = m_session;
    const QVector<Dab> dabs = m_pending;
    m_pending.clear();
    m_watcher.setFuture(QtConcurrent::run([session, dabs]() {
        for (const Dab &dab : dabs) session->addDab(dab.center, dab.radius);
        QRect rect;
        const QImage mask = session->update(true, &rect);
        return qMakePair(mask, rect);
    }));
}

void KisToolSelectQuick::slotPreviewReady()
{
    if (!m_session || !isSelecting()) return;
    const QPair<QImage, QRect> result = m_watcher.result();
    if (!result.first.isNull()) {
        if (!m_previewRect.isEmpty()) updateCanvasPixelRect(m_previewRect.adjusted(-2, -2, 2, 2));
        m_previewOutline = KisSmartSelect::outline(result.first).translated(result.second.topLeft());
        m_previewRect = result.second;
        updateCanvasPixelRect(m_previewRect.adjusted(-2, -2, 2, 2));
    }
    startPreviewIfIdle();
}

void KisToolSelectQuick::endPrimaryAction(KoPointerEvent *event)
{
    if (isMovingSelection() || !isSelecting() || !m_session) {
        KisToolSelect::endPrimaryAction(event);
        return;
    }

    m_watcher.waitForFinished();
    KisCanvas2 *kisCanvas = dynamic_cast<KisCanvas2 *>(canvas());

    QImage mask;
    QRect rect;
    {
        KisCursorOverrideLock cursorLock(KisCursor::waitCursor());
        for (const Dab &dab : qAsConst(m_pending)) m_session->addDab(dab.center, dab.radius);
        m_pending.clear();
        mask = m_session->update(false, &rect);
        if (m_autoEnhance && !mask.isNull()) {
            const QImage guide = KisSmartSelectToolUtils::readPixels(m_source)(rect, rect.size());
            mask = KisSmartSelect::autoEnhance(guide, mask);
        }
    }

    if (!mask.isNull() && kisCanvas) {
        SelectionAction action = SELECTION_ADD;
        if (m_replace) {
            action = SELECTION_REPLACE;
        } else if (m_subtract) {
            // the session returns what is left; the selection needs what goes
            action = SELECTION_SUBTRACT;
            KisSelectionSP current = kisCanvas->viewManager()->selection();
            const QImage existing = current
                ? KisSmartSelectToolUtils::readMask(current->pixelSelection())(rect) : QImage();
            QImage removal(rect.size(), QImage::Format_Grayscale8);
            removal.fill(0);
            if (!existing.isNull()) {
                for (int y = 0; y < rect.height(); ++y) {
                    const uchar *e = existing.constScanLine(y);
                    const uchar *k = mask.constScanLine(y);
                    uchar *r = removal.scanLine(y);
                    for (int x = 0; x < rect.width(); ++x) {
                        r[x] = e[x] ? uchar(qBound(0, 255 - (k[x] * 255) / e[x], 255)) : 0;
                    }
                }
            }
            mask = removal;
        }

        KisPixelSelectionSP selection =
            KisSmartSelectToolUtils::toPixelSelection(mask, rect, currentNode()->projection());
        KisSelectionToolHelper helper(kisCanvas, kundo2_i18n("Quick Selection"));
        helper.selectPixelSelection(selection, action);

        // as in the classic editor: after the first stroke, New becomes Add
        if (m_replace && selectionOptionWidget()) {
            selectionOptionWidget()->setAction(SELECTION_ADD);
        }
    }

    cancelStroke();
    endSelectInteraction();
}

void KisToolSelectQuick::cancelStroke()
{
    m_watcher.waitForFinished();
    m_session.clear();
    m_pending.clear();
    m_source = nullptr;
    m_hasLastDab = false;
    if (!m_previewRect.isEmpty()) updateCanvasPixelRect(m_previewRect.adjusted(-2, -2, 2, 2));
    m_previewOutline = QPainterPath();
    m_previewRect = QRectF();
}

void KisToolSelectQuick::paint(QPainter &painter, const KoViewConverter &converter)
{
    Q_UNUSED(converter);

    if (!m_previewOutline.isEmpty()) {
        // marching-ants style outline of the selection as it grows
        const QPainterPath path = pixelToView(m_previewOutline);
        painter.save();
        painter.setRenderHint(QPainter::Antialiasing, false);
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(Qt::white, 0));
        painter.drawPath(path);
        QPen dashes(Qt::black, 0);
        dashes.setDashPattern({4, 4});
        painter.setPen(dashes);
        painter.drawPath(path);
        painter.restore();
    }

    if (m_cursorVisible && !isMovingSelection()) {
        QPainterPath circle;
        const qreal r = m_brushSize / 2.0;
        circle.addEllipse(m_cursorPos, r, r);
        // + or - in the middle shows Add or Subtract, as in the classic editor
        const SelectionAction action = isSelecting()
            ? (m_subtract ? SELECTION_SUBTRACT : SELECTION_ADD) : selectionAction();
        const QPointF c = pixelToView(m_cursorPos);
        QPainterPath sign;
        if (action == SELECTION_ADD || action == SELECTION_SUBTRACT) {
            sign.moveTo(c + QPointF(-3, 0));
            sign.lineTo(c + QPointF(3, 0));
            if (action == SELECTION_ADD) {
                sign.moveTo(c + QPointF(0, -3));
                sign.lineTo(c + QPointF(0, 3));
            }
        }
        QPainterPath view = pixelToView(circle);
        view.addPath(sign);
        paintToolOutline(&painter, KisOptimizedBrushOutline(view));
    }
}
