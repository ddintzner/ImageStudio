/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef KIS_TOOL_ARTBOARD_H_
#define KIS_TOOL_ARTBOARD_H_

#include <kis_tool.h>
#include <KoToolFactoryBase.h>
#include <kis_types.h>

/**
 * ImageStudio: the classic editor's Artboard Tool (under the Move Tool, V).
 * Drag on empty canvas to draw an artboard; click an artboard (or its
 * name) to select it, drag it to move it, drag its handles to resize it.
 * The selected artboard has + buttons on its four sides: click to add a
 * same-size artboard there, Alt-click to duplicate it with its layers.
 * The options bar (Size, W, H, ...) is wired in KisPaintopBox.
 */
class KisToolArtboard : public KisTool
{
    Q_OBJECT
public:
    KisToolArtboard(KoCanvasBase *canvas);
    ~KisToolArtboard() override;

    void activate(const QSet<KoShape*> &shapes) override;
    void deactivate() override;

    void beginPrimaryAction(KoPointerEvent *event) override;
    void continuePrimaryAction(KoPointerEvent *event) override;
    void endPrimaryAction(KoPointerEvent *event) override;
    void mouseMoveEvent(KoPointerEvent *event) override;
    void paint(QPainter &painter, const KoViewConverter &converter) override;

private Q_SLOTS:
    void repaintDecorations();

private:
    enum Mode { None, Draw, Move, Resize };
    enum Handle { NoHandle = -1, TopLeft, Top, TopRight, Right, BottomRight, Bottom, BottomLeft, Left };

    KisGroupLayerSP selectedArtboard() const;
    QVector<QRectF> plusButtons(const QRectF &viewRect) const;
    QPointF handlePos(const QRectF &viewRect, int handle) const;
    int handleAt(const QPointF &viewPos) const;
    void select(KisNodeSP node);
    QRect currentPreview() const;
    void addArtboardAt(int side, bool duplicate);

    Mode m_mode {None};
    int m_handle {NoHandle};
    QPointF m_start;        ///< image pixels
    QPointF m_current;      ///< image pixels
    KisGroupLayerSP m_target;
    QRect m_startRect;
    bool m_alt {false};
};

class KisToolArtboardFactory : public KoToolFactoryBase
{
public:
    KisToolArtboardFactory();
    ~KisToolArtboardFactory() override;
    KoToolBase *createTool(KoCanvasBase *canvas) override;
};

/**
 * ImageStudio: the Frame Tool (K). Drag to draw a rectangular or elliptical
 * frame; drawn over a pixel layer, the frame takes that layer in, masked by
 * the frame. Shift draws a square or circle, Alt draws from the centre.
 */
class KisToolFrame : public KisTool
{
    Q_OBJECT
    Q_PROPERTY(int frameShape READ frameShape WRITE setFrameShape)
public:
    KisToolFrame(KoCanvasBase *canvas);
    ~KisToolFrame() override;

    int frameShape() const;
    void setFrameShape(int shape);

    void beginPrimaryAction(KoPointerEvent *event) override;
    void continuePrimaryAction(KoPointerEvent *event) override;
    void endPrimaryAction(KoPointerEvent *event) override;
    void paint(QPainter &painter, const KoViewConverter &converter) override;

private:
    QRectF currentRect(bool square, bool fromCenter) const;

    bool m_dragging {false};
    QPointF m_start;
    QPointF m_current;
    QRectF m_preview;
};

class KisToolFrameFactory : public KoToolFactoryBase
{
public:
    KisToolFrameFactory();
    ~KisToolFrameFactory() override;
    KoToolBase *createTool(KoCanvasBase *canvas) override;
};

#endif
