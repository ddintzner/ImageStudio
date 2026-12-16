/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef KIS_TOOL_ROTATE_VIEW_H_
#define KIS_TOOL_ROTATE_VIEW_H_

#include <kis_tool.h>
#include <KoToolFactoryBase.h>

/**
 * ImageStudio: the classic editor's Rotate View tool (R). Dragging turns
 * the view (not the image) around the center of the window; Shift snaps
 * to 15° steps. The options bar shows the angle and has Reset View.
 */
class KisToolRotateView : public KisTool
{
    Q_OBJECT
public:
    KisToolRotateView(KoCanvasBase *canvas);
    ~KisToolRotateView() override;

    void beginPrimaryAction(KoPointerEvent *event) override;
    void continuePrimaryAction(KoPointerEvent *event) override;
    void endPrimaryAction(KoPointerEvent *event) override;
    void paint(QPainter &painter, const KoViewConverter &converter) override;
    bool wantsAutoScroll() const override { return false; }

private:
    qreal pointerAngle(const QPointF &widgetPos) const;

    qreal m_startPointerAngle {0};
    qreal m_startViewAngle {0};
};

class KisToolRotateViewFactory : public KoToolFactoryBase
{
public:
    KisToolRotateViewFactory();
    ~KisToolRotateViewFactory() override;

    KoToolBase *createTool(KoCanvasBase *canvas) override;
};

#endif
