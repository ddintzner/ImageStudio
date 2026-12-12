/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "kis_tool_artboard.h"

#include <QPainter>
#include <QPainterPath>

#include <KoPointerEvent.h>
#include <KoIcon.h>
#include <klocalizedstring.h>
#include <kconfiggroup.h>
#include <ksharedconfig.h>

#include <KisViewManager.h>
#include <artboards/IsArtboards.h>
#include <canvas/KisArtboardDecoration.h>
#include <kis_canvas2.h>
#include <kis_cursor.h>
#include <kis_group_layer.h>
#include <kis_image.h>
#include <kis_node_manager.h>
#include <kis_paint_layer.h>

namespace {
const qreal HandleSize = 7.0;
const qreal PlusRadius = 9.0;
const qreal PlusOffset = 22.0;   ///< from the artboard edge, widget pixels
const QColor Accent(0x14, 0x73, 0xe6);

KisCanvas2 *kisCanvas(KoCanvasBase *canvas)
{
    return dynamic_cast<KisCanvas2 *>(canvas);
}

QRect normalizedRect(const QPointF &a, const QPointF &b)
{
    return QRectF(a, b).normalized().toAlignedRect();
}
}

// ---------------------------------------------------------------------------
// Artboard Tool

KisToolArtboard::KisToolArtboard(KoCanvasBase *canvas)
    : KisTool(canvas, KisCursor::arrowCursor())
{
    setObjectName("tool_artboard");
}

KisToolArtboard::~KisToolArtboard()
{
}

void KisToolArtboard::activate(const QSet<KoShape*> &shapes)
{
    KisTool::activate(shapes);
    if (KisCanvas2 *c = kisCanvas(canvas())) {
        if (c->viewManager() && c->viewManager()->nodeManager()) {
            connect(c->viewManager()->nodeManager(), SIGNAL(sigNodeActivated(KisNodeSP)),
                    this, SLOT(repaintDecorations()), Qt::UniqueConnection);
        }
        if (c->image()) {
            connect(c->image().data(), SIGNAL(sigNodeChanged(KisNodeSP)),
                    this, SLOT(repaintDecorations()), Qt::UniqueConnection);
        }
    }
    repaintDecorations();
}

void KisToolArtboard::deactivate()
{
    if (KisCanvas2 *c = kisCanvas(canvas())) {
        if (c->viewManager() && c->viewManager()->nodeManager()) {
            disconnect(c->viewManager()->nodeManager(), nullptr, this, nullptr);
        }
        if (c->image()) disconnect(c->image().data(), nullptr, this, nullptr);
    }
    m_mode = None;
    repaintDecorations();
    KisTool::deactivate();
}

void KisToolArtboard::repaintDecorations()
{
    if (canvas()) canvas()->updateCanvas(QRectF(-1e6, -1e6, 2e6, 2e6));
}

KisGroupLayerSP KisToolArtboard::selectedArtboard() const
{
    KisCanvas2 *c = kisCanvas(canvas());
    if (!c || !c->viewManager() || !c->viewManager()->nodeManager()) return KisGroupLayerSP();
    return IsArtboards::artboardOf(c->viewManager()->nodeManager()->activeNode());
}

void KisToolArtboard::select(KisNodeSP node)
{
    KisCanvas2 *c = kisCanvas(canvas());
    if (c && c->viewManager() && c->viewManager()->nodeManager() && node) {
        c->viewManager()->nodeManager()->slotNonUiActivatedNode(node);
    }
}

QVector<QRectF> KisToolArtboard::plusButtons(const QRectF &r) const
{
    // top, right, bottom, left
    const QPointF c = r.center();
    QVector<QPointF> centers = {QPointF(c.x(), r.top() - PlusOffset), QPointF(r.right() + PlusOffset, c.y()),
                                QPointF(c.x(), r.bottom() + PlusOffset), QPointF(r.left() - PlusOffset, c.y())};
    QVector<QRectF> rects;
    for (const QPointF &p : centers) {
        rects << QRectF(p.x() - PlusRadius, p.y() - PlusRadius, 2 * PlusRadius, 2 * PlusRadius);
    }
    return rects;
}

QPointF KisToolArtboard::handlePos(const QRectF &r, int handle) const
{
    const QPointF c = r.center();
    switch (handle) {
    case TopLeft: return r.topLeft();
    case Top: return QPointF(c.x(), r.top());
    case TopRight: return r.topRight();
    case Right: return QPointF(r.right(), c.y());
    case BottomRight: return r.bottomRight();
    case Bottom: return QPointF(c.x(), r.bottom());
    case BottomLeft: return r.bottomLeft();
    case Left: return QPointF(r.left(), c.y());
    }
    return QPointF();
}

int KisToolArtboard::handleAt(const QPointF &viewPos) const
{
    KisGroupLayerSP ab = selectedArtboard();
    if (!ab) return NoHandle;
    const QRectF r = pixelToView(QRectF(ab->artboardInfo().rect));
    for (int h = TopLeft; h <= Left; ++h) {
        const QPointF p = handlePos(r, h);
        if (QRectF(p.x() - HandleSize, p.y() - HandleSize, 2 * HandleSize, 2 * HandleSize).contains(viewPos)) {
            return h;
        }
    }
    return NoHandle;
}

void KisToolArtboard::mouseMoveEvent(KoPointerEvent *event)
{
    if (m_mode == None) {
        const QPointF view = pixelToView(convertToPixelCoord(event));
        const int h = handleAt(view);
        if (h == TopLeft || h == BottomRight) useCursor(Qt::SizeFDiagCursor);
        else if (h == TopRight || h == BottomLeft) useCursor(Qt::SizeBDiagCursor);
        else if (h == Top || h == Bottom) useCursor(Qt::SizeVerCursor);
        else if (h == Left || h == Right) useCursor(Qt::SizeHorCursor);
        else useCursor(KisCursor::arrowCursor());
    }
    KisTool::mouseMoveEvent(event);
}

void KisToolArtboard::addArtboardAt(int side, bool duplicate)
{
    KisCanvas2 *c = kisCanvas(canvas());
    KisGroupLayerSP ab = selectedArtboard();
    if (!c || !ab) return;
    const QRect r = ab->artboardInfo().rect;
    const int gap = IsArtboards::canvasMargin();
    const QPoint offsets[] = {QPoint(0, -(r.height() + gap)), QPoint(r.width() + gap, 0),
                              QPoint(0, r.height() + gap), QPoint(-(r.width() + gap), 0)};
    IsArtboards::duplicateArtboard(c->viewManager(), ab, offsets[qBound(0, side, 3)], duplicate);
}

void KisToolArtboard::beginPrimaryAction(KoPointerEvent *event)
{
    KisCanvas2 *c = kisCanvas(canvas());
    KisImageSP image = c ? KisImageSP(c->image()) : KisImageSP();
    if (!c || !image) {
        event->ignore();
        return;
    }

    m_start = m_current = convertToPixelCoord(event);
    m_alt = event->modifiers() & Qt::AltModifier;
    const QPointF view = pixelToView(m_start);

    // + buttons of the selected artboard
    if (KisGroupLayerSP ab = selectedArtboard()) {
        const QVector<QRectF> plus = plusButtons(pixelToView(QRectF(ab->artboardInfo().rect)));
        for (int i = 0; i < plus.size(); ++i) {
            if (plus[i].contains(view)) {
                addArtboardAt(i, m_alt);
                m_mode = None;
                return;
            }
        }
        m_handle = handleAt(view);
        if (m_handle != NoHandle) {
            m_mode = Resize;
            m_target = ab;
            m_startRect = ab->artboardInfo().rect;
            return;
        }
    }

    // a name label, or the artboard itself: select and move it
    KisGroupLayerSP hit = KisArtboardDecoration::labelAt(image, c->coordinatesConverter(), view);
    if (!hit) hit = IsArtboards::artboardAt(image, m_start);
    if (hit) {
        if (hit != selectedArtboard()) select(KisNodeSP(hit));
        m_mode = Move;
        m_target = hit;
        m_startRect = hit->artboardInfo().rect;
        useCursor(Qt::SizeAllCursor);
        return;
    }

    m_mode = Draw;
}

void KisToolArtboard::continuePrimaryAction(KoPointerEvent *event)
{
    if (m_mode == None) return;
    QPointF pos = convertToPixelCoord(event);
    if (m_mode == Draw && (event->modifiers() & Qt::ShiftModifier)) {
        const QPointF d = pos - m_start;
        const qreal side = qMax(qAbs(d.x()), qAbs(d.y()));
        pos = m_start + QPointF(d.x() < 0 ? -side : side, d.y() < 0 ? -side : side);
    }
    m_current = pos;
    repaintDecorations();
}

QRect KisToolArtboard::currentPreview() const
{
    const QPoint d = (m_current - m_start).toPoint();
    if (m_mode == Draw) return normalizedRect(m_start, m_current);
    if (m_mode == Move) return m_startRect.translated(d);
    if (m_mode == Resize) {
        QRect r = m_startRect;
        switch (m_handle) {
        case TopLeft: r.setTopLeft(r.topLeft() + d); break;
        case Top: r.setTop(r.top() + d.y()); break;
        case TopRight: r.setTopRight(r.topRight() + d); break;
        case Right: r.setRight(r.right() + d.x()); break;
        case BottomRight: r.setBottomRight(r.bottomRight() + d); break;
        case Bottom: r.setBottom(r.bottom() + d.y()); break;
        case BottomLeft: r.setBottomLeft(r.bottomLeft() + d); break;
        case Left: r.setLeft(r.left() + d.x()); break;
        }
        return r.normalized();
    }
    return QRect();
}

void KisToolArtboard::endPrimaryAction(KoPointerEvent *event)
{
    Q_UNUSED(event);
    KisCanvas2 *c = kisCanvas(canvas());
    const Mode mode = m_mode;
    const QRect preview = currentPreview();
    m_mode = None;
    useCursor(KisCursor::arrowCursor());
    if (!c || !c->viewManager()) return;
    KisViewManager *view = c->viewManager();

    if (mode == Draw) {
        if (preview.width() >= 4 && preview.height() >= 4) {
            KisImageSP image = c->image();
            IsArtboards::createArtboard(view, preview, IsArtboards::nextArtboardName(image));
        }
    } else if (mode == Move && m_target) {
        const QPoint delta = preview.topLeft() - m_startRect.topLeft();
        IsArtboards::moveArtboard(view, m_target, delta);
    } else if (mode == Resize && m_target && preview.width() >= 1 && preview.height() >= 1) {
        KisArtboardInfo info = m_target->artboardInfo();
        info.rect = preview;
        info.presetName = IsArtboards::presets().value(IsArtboards::presetIndex(preview.size())).name;
        if (IsArtboards::presetIndex(preview.size()) == 0) info.presetName.clear();
        IsArtboards::changeArtboard(view, m_target, info);
    }
    m_target = nullptr;
    repaintDecorations();
}

void KisToolArtboard::paint(QPainter &painter, const KoViewConverter &converter)
{
    Q_UNUSED(converter);
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);

    // selected artboard: blue outline, handles and + buttons
    KisGroupLayerSP ab = selectedArtboard();
    if (ab && m_mode != Move) {
        const QRectF r = pixelToView(QRectF(ab->artboardInfo().rect));
        painter.setPen(QPen(Accent, 1));
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(r);
        painter.setBrush(Qt::white);
        for (int h = TopLeft; h <= Left; ++h) {
            const QPointF p = handlePos(r, h);
            painter.drawRect(QRectF(p.x() - HandleSize / 2, p.y() - HandleSize / 2, HandleSize, HandleSize));
        }
        if (m_mode == None) {
            for (const QRectF &plus : plusButtons(r)) {
                painter.setPen(QPen(QColor(0x9a, 0x9a, 0x9a), 1));
                painter.setBrush(QColor(0x32, 0x32, 0x32));
                painter.drawEllipse(plus);
                painter.setPen(QPen(QColor(0xcf, 0xcf, 0xcf), 1.4));
                const QPointF c = plus.center();
                painter.drawLine(QPointF(c.x() - 4.5, c.y()), QPointF(c.x() + 4.5, c.y()));
                painter.drawLine(QPointF(c.x(), c.y() - 4.5), QPointF(c.x(), c.y() + 4.5));
            }
        }
    }

    // what the drag will make
    if (m_mode != None) {
        const QRect preview = currentPreview();
        if (!preview.isEmpty()) {
            painter.setPen(QPen(Accent, 1, m_mode == Draw ? Qt::DashLine : Qt::SolidLine));
            painter.setBrush(Qt::NoBrush);
            painter.drawRect(pixelToView(QRectF(preview)));
        }
    }
    painter.restore();
}

KisToolArtboardFactory::KisToolArtboardFactory()
    : KoToolFactoryBase("ImageStudioArtboardTool")
{
    setToolTip(i18n("Artboard Tool"));
    setSection(ToolBoxSection::Transform);
    setActivationShapeId(KRITA_TOOL_ACTIVATION_ID);
    setPriority(12);
    setIconName(koIconNameCStr("tool_artboard"));
}

KisToolArtboardFactory::~KisToolArtboardFactory()
{
}

KoToolBase *KisToolArtboardFactory::createTool(KoCanvasBase *canvas)
{
    return new KisToolArtboard(canvas);
}

// ---------------------------------------------------------------------------
// Frame Tool

namespace {
KConfigGroup frameConfig()
{
    return KSharedConfig::openConfig()->group("ImageStudioFrameTool");
}
}

KisToolFrame::KisToolFrame(KoCanvasBase *canvas)
    : KisTool(canvas, KisCursor::crossCursor())
{
    setObjectName("tool_frame");
}

KisToolFrame::~KisToolFrame()
{
}

int KisToolFrame::frameShape() const
{
    return frameConfig().readEntry("shape", 0) == 1 ? 1 : 0;
}

void KisToolFrame::setFrameShape(int shape)
{
    frameConfig().writeEntry("shape", shape == 1 ? 1 : 0);
}

QRectF KisToolFrame::currentRect(bool square, bool fromCenter) const
{
    QPointF d = m_current - m_start;
    if (square) {
        const qreal side = qMax(qAbs(d.x()), qAbs(d.y()));
        d = QPointF(d.x() < 0 ? -side : side, d.y() < 0 ? -side : side);
    }
    if (fromCenter) return QRectF(m_start - d, m_start + d).normalized();
    return QRectF(m_start, m_start + d).normalized();
}

void KisToolFrame::beginPrimaryAction(KoPointerEvent *event)
{
    if (!kisCanvas(canvas()) || !image()) {
        event->ignore();
        return;
    }
    m_start = m_current = convertToPixelCoord(event);
    m_dragging = true;
    m_preview = QRectF();
}

void KisToolFrame::continuePrimaryAction(KoPointerEvent *event)
{
    if (!m_dragging) return;
    const QRectF old = m_preview;
    m_current = convertToPixelCoord(event);
    m_preview = currentRect(event->modifiers() & Qt::ShiftModifier, event->modifiers() & Qt::AltModifier);
    updateCanvasPixelRect((old | m_preview).adjusted(-4, -4, 4, 4));
}

void KisToolFrame::endPrimaryAction(KoPointerEvent *event)
{
    Q_UNUSED(event);
    if (!m_dragging) return;
    m_dragging = false;
    const QRect rect = m_preview.toAlignedRect();
    updateCanvasPixelRect(m_preview.adjusted(-4, -4, 4, 4));
    m_preview = QRectF();

    KisCanvas2 *c = kisCanvas(canvas());
    if (!c || !c->viewManager() || rect.width() < 4 || rect.height() < 4) return;
    KisViewManager *view = c->viewManager();
    KisImageSP img = c->image();
    KisNodeSP active = view->nodeManager()->activeNode();

    // Drawn over a pixel layer with pixels there: the layer goes in the frame
    KisNodeSP content;
    if (active && active->inherits("KisPaintLayer") && !IsArtboards::frameOf(active) &&
        active->exactBounds().intersects(rect)) {
        content = active;
    }

    // the frame goes where the layer is, or on the artboard under it
    KisNodeSP parent;
    KisNodeSP above;
    if (content) {
        parent = content->parent();
        above = content;
    } else if (KisGroupLayerSP ab = IsArtboards::artboardAt(img, rect.center())) {
        parent = KisNodeSP(ab);
        above = (active && active->parent() == parent) ? active : parent->lastChild();
    } else {
        parent = img->root();
        above = (active && active->parent() == parent) ? active : parent->lastChild();
    }

    IsArtboards::createFrame(view, rect, frameShape() == 1 ? KisFrameInfo::Ellipse : KisFrameInfo::Rectangle,
                             IsArtboards::nextFrameName(img), content, parent, above);
}

void KisToolFrame::paint(QPainter &painter, const KoViewConverter &converter)
{
    Q_UNUSED(converter);
    if (!m_dragging || m_preview.isEmpty()) return;
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen(QColor(0x14, 0x73, 0xe6), 1));
    painter.setBrush(Qt::NoBrush);
    const QRectF r = pixelToView(m_preview);
    if (frameShape() == 1) painter.drawEllipse(r);
    else painter.drawRect(r);
    painter.restore();
}

KisToolFrameFactory::KisToolFrameFactory()
    : KoToolFactoryBase("ImageStudioFrameTool")
{
    setToolTip(i18n("Frame Tool"));
    setSection(ToolBoxSection::Transform);
    setActivationShapeId(KRITA_TOOL_ACTIVATION_ID);
    setPriority(13);
    setIconName(koIconNameCStr("tool_frame"));
}

KisToolFrameFactory::~KisToolFrameFactory()
{
}

KoToolBase *KisToolFrameFactory::createTool(KoCanvasBase *canvas)
{
    return new KisToolFrame(canvas);
}
