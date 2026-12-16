/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "kis_tool_rotate_view.h"

#include <QtMath>

#include "kis_cursor.h"
#include "kis_canvas2.h"
#include "kis_canvas_controller.h"

#include <KoPointerEvent.h>
#include <KoIcon.h>
#include <klocalizedstring.h>

KisToolRotateView::KisToolRotateView(KoCanvasBase *canvas)
    : KisTool(canvas, KisCursor::rotateCanvasSmoothCursor())
{
    setObjectName("tool_rotate_view");
}

KisToolRotateView::~KisToolRotateView()
{
}

qreal KisToolRotateView::pointerAngle(const QPointF &widgetPos) const
{
    KisCanvas2 *kisCanvas = dynamic_cast<KisCanvas2 *>(canvas());
    if (!kisCanvas || !kisCanvas->canvasWidget()) return 0;
    const QPointF center = QRectF(kisCanvas->canvasWidget()->rect()).center();
    const QPointF d = widgetPos - center;
    return qRadiansToDegrees(std::atan2(d.y(), d.x()));
}

void KisToolRotateView::beginPrimaryAction(KoPointerEvent *event)
{
    KisCanvas2 *kisCanvas = dynamic_cast<KisCanvas2 *>(canvas());
    if (!kisCanvas) return;
    m_startPointerAngle = pointerAngle(event->pos());
    m_startViewAngle = kisCanvas->rotationAngle();
    useCursor(KisCursor::rotateCanvasSmoothCursor());
}

void KisToolRotateView::continuePrimaryAction(KoPointerEvent *event)
{
    KisCanvas2 *kisCanvas = dynamic_cast<KisCanvas2 *>(canvas());
    if (!kisCanvas) return;
    KisCanvasController *controller = dynamic_cast<KisCanvasController *>(kisCanvas->canvasController());
    if (!controller) return;

    qreal target = m_startViewAngle + pointerAngle(event->pos()) - m_startPointerAngle;
    if (event->modifiers() & Qt::ShiftModifier) {
        target = qRound(target / 15.0) * 15.0;
    }
    const qreal delta = target - kisCanvas->rotationAngle();
    if (!qFuzzyIsNull(delta)) {
        controller->rotateCanvas(delta);
    }
}

void KisToolRotateView::endPrimaryAction(KoPointerEvent *event)
{
    Q_UNUSED(event);
}

void KisToolRotateView::paint(QPainter &painter, const KoViewConverter &converter)
{
    Q_UNUSED(painter);
    Q_UNUSED(converter);
}

KisToolRotateViewFactory::KisToolRotateViewFactory()
    : KoToolFactoryBase("ImageStudioRotateViewTool")
{
    setToolTip(i18n("Rotate View Tool"));
    setSection(ToolBoxSection::Navigation);
    setActivationShapeId(KRITA_TOOL_ACTIVATION_ID);
    setPriority(3);
    setIconName(koIconNameCStr("tool_rotate_view"));
}

KisToolRotateViewFactory::~KisToolRotateViewFactory()
{
}

KoToolBase *KisToolRotateViewFactory::createTool(KoCanvasBase *canvas)
{
    return new KisToolRotateView(canvas);
}
