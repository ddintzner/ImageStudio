/*
 *  SPDX-FileCopyrightText: 1999 Matthias Elter <me@kde.org>
 *  SPDX-FileCopyrightText: 1999 Michael Koch <koch@kde.org>
 *  SPDX-FileCopyrightText: 2002 Patrick Julien <freak@codepimps.org>
 *  SPDX-FileCopyrightText: 2004 Boudewijn Rempt <boud@valdyas.org>
 *  SPDX-FileCopyrightText: 2016 Michael Abrahams <miabraha@gmail.com>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <KisPositionLock.h>
#include "kis_tool_move.h"

#include <KisLayerMaskLink.h>

#include <QPoint>


#include "kis_cursor.h"
#include "KisClassicCursors.h"
#include "kis_selection.h"
#include <KoToolManager.h>
#include <QPen>
#include "kis_canvas2.h"
#include "kis_image.h"

#include "kis_tool_utils.h"
#include "kis_paint_layer.h"
#include "strokes/move_stroke_strategy.h"
#include "kis_tool_movetooloptionswidget.h"
#include "strokes/move_selection_stroke_strategy.h"
#include "kis_resources_snapshot.h"
#include "kis_action_registry.h"
#include "krita_utils.h"

#include <KisViewManager.h>
#include <KisDocument.h>

#include "kis_node_manager.h"
#include "kis_config.h"
#include "kis_selection_manager.h"
#include "kis_signals_blocker.h"
#include "KisAnimAutoKey.h"
#include <boost/operators.hpp>
#include "KisMoveBoundsCalculationJob.h"
#include <KisOptimizedBrushOutline.h>
#include "kis_group_layer.h"
#include "kis_layer.h"
#include "kis_paint_device.h"
#include <KoColor.h>
#include <QMenu>

namespace {
/// visible layers (not groups or adjustment layers) with a pixel at
/// @p point, top of the stack first
// gear menu settings, shared with the options bar (KisPaintopBox)
const char MoveHoverBoundsKey[] = "ImageStudioMoveHoverBounds";
const char MoveExpandGroupKey[] = "ImageStudioMoveExpandGroup";
const char MovePanelHoverBoundsKey[] = "ImageStudioMovePanelHoverBounds";

void collectLayersAt(KisNodeSP parent, const QPoint &point, KisNodeList &found)
{
    for (KisNodeSP node = parent->lastChild(); node; node = node->prevSibling()) {
        KisLayer *layer = qobject_cast<KisLayer*>(node.data());
        if (!layer || !layer->visible()) continue;

        if (qobject_cast<KisGroupLayer*>(layer)) {
            collectLayersAt(node, point, found);
            continue;
        }
        // adjustment and fill layers have no pixels of their own to pick
        if (layer->inherits("KisAdjustmentLayer") || layer->inherits("KisGeneratorLayer")) continue;

        KisPaintDeviceSP device = layer->projection();
        if (!device) continue;
        KoColor color(device->colorSpace());
        device->pixel(point.x(), point.y(), &color);
        if (color.opacityU8() != OPACITY_TRANSPARENT_U8) {
            found << node;
        }
    }
}
}


struct KisToolMoveState : KisToolChangesTrackerData, boost::equality_comparable<KisToolMoveState>
{
    KisToolMoveState(QPoint _accumulatedOffset) : accumulatedOffset(_accumulatedOffset) {}
    KisToolChangesTrackerData* clone() const override { return new KisToolMoveState(*this); }

    bool operator ==(const KisToolMoveState &rhs) {
        return accumulatedOffset == rhs.accumulatedOffset;
    }

    QPoint accumulatedOffset;
};


KisToolMove::KisToolMove(KoCanvasBase *canvas)
    : KisTool(canvas, KisClassicCursors::move())
    , m_updateCursorCompressor(100, KisSignalCompressor::FIRST_ACTIVE)
    , m_handlesRectUpdateCompressor(250, KisSignalCompressor::POSTPONE)
    , m_nudgeStrokeEndCompressor(500, KisSignalCompressor::POSTPONE)
    , m_hoverBoundsCompressor(40, KisSignalCompressor::FIRST_ACTIVE)
{
    connect(&m_hoverBoundsCompressor, &KisSignalCompressor::timeout, this, [this]() { updateHoverBounds(); });
    setObjectName("tool_move");

    m_showCoordinatesAction = action("movetool-show-coordinates");
    m_showCoordinatesAction = action("movetool-show-coordinates");
    connect(&m_updateCursorCompressor, SIGNAL(timeout()), this, SLOT(resetCursorStyle()));
    connect(&m_handlesRectUpdateCompressor, &KisSignalCompressor::timeout, this, [this]() {
        if (!isActive() || m_strokeId) return;
        requestHandlesRectUpdate();
    });
    // ImageStudio: a burst of arrow-key nudges is one history step; the
    // move is committed once the keys rest, so the layer's thumbnail and
    // the full-resolution pixels follow (see endAction)
    connect(&m_nudgeStrokeEndCompressor, &KisSignalCompressor::timeout, this, [this]() {
        if (!isActive() || !m_strokeId || mode() == KisTool::PAINT_MODE) return;
        if (m_currentlyUsingSelection) return;
        endStroke();
    });

    m_optionsWidget = new MoveToolOptionsWidget(nullptr, currentImage()->xRes(), toolId());

    // See https://bugs.kde.org/show_bug.cgi?id=316896
    QWidget *specialSpacer = new QWidget(m_optionsWidget);
    specialSpacer->setObjectName("SpecialSpacer");
    specialSpacer->setFixedSize(0, 0);
    m_optionsWidget->layout()->addWidget(specialSpacer);

    m_optionsWidget->setFixedHeight(m_optionsWidget->sizeHint().height());

    m_showCoordinatesAction->setChecked(m_optionsWidget->showCoordinates());

    m_optionsWidget->slotSetTranslate(m_handlesRect.topLeft() + currentOffset());

    connect(this, SIGNAL(moveInNewPosition(QPoint)), m_optionsWidget, SLOT(slotSetTranslate(QPoint)), Qt::UniqueConnection);
}

KisToolMove::~KisToolMove()
{
    m_layerPickMenu.reset();
    endStroke();
    delete m_optionsWidget;
}

void KisToolMove::resetCursorStyle()
{
    if (!isActive()) return;
    // while dragging: the plain arrow (see startAction)
    if (mode() == KisTool::PAINT_MODE) {
        useCursor(KisClassicCursors::arrow());
        return;
    }
    // over a transform handle the resize cursor stays (see mouseMoveEvent)
    if (m_hoverHandle >= 0 && mode() == KisTool::HOVER_MODE) return;

    bool canMove = true;

    if (m_strokeId && m_currentlyUsingSelection) {
        /// noop; whatever the cursor position, we always show move
        /// cursor, because we don't use 'layer under cursor' mode
        /// for moving selections
    } else if (m_strokeId && !m_currentlyUsingSelection) {
        /// we cannot pick layer's pixel data while the stroke is running,
        /// because it may run in lodN mode; therefore, we delegate this
        /// work to the stroke itself
        if (m_currentMode != MoveSelectedLayer &&
            (m_handlesRect.isEmpty() ||
             !m_handlesRect.translated(currentOffset()).contains(m_lastCursorPos))) {

            image()->addJob(m_strokeId, new MoveStrokeStrategy::PickLayerData(m_lastCursorPos));
            return;
        }
    } else {
        KisResourcesSnapshotSP resources =
            new KisResourcesSnapshot(this->image(), currentNode(), canvas()->resourceManager());
        KisSelectionSP selection = resources->activeSelection();

        KisPaintLayerSP paintLayer =
            dynamic_cast<KisPaintLayer*>(this->currentNode().data());

        const bool canUseSelectionMode =
                paintLayer && selection &&
                !selection->selectedRect().isEmpty() &&
                !selection->selectedExactRect().isEmpty();

        if (canUseSelectionMode) {
            canMove = (m_currentMode == MoveSelectedLayer ? paintLayer->isEditable(false) : true);
        } else {
            // ImageStudio: the classic editor never shows a no-entry
            // cursor for empty space (Auto-Select over nothing, the edge
            // of the box, the pasteboard): only a locked active layer,
            // with Auto-Select off, gets it.
            if (moveToolMode() == MoveSelectedLayer) {
                KisNodeSP node = currentNode();
                canMove = node && node->isEditable(false);
            }
        }
    }

    if (canMove) {
        KisTool::resetCursorStyle();
    } else {
       useCursor(Qt::ForbiddenCursor);
    }
}

bool KisToolMove::startStrokeImpl(MoveToolMode mode, const QPoint *pos)
{
    KisNodeSP node;
    KisImageSP image = this->image();

    KisResourcesSnapshotSP resources =
        new KisResourcesSnapshot(image, currentNode(), canvas()->resourceManager());
    KisSelectionSP selection = resources->activeSelection();

    KisPaintLayerSP paintLayer =
        dynamic_cast<KisPaintLayer*>(this->currentNode().data());



    const bool canUseSelectionMode =
            paintLayer && selection &&
            !selection->selectedRect().isEmpty() &&
            !selection->selectedExactRect().isEmpty();

    if (pos) {
        // finish a floating selection move by clicking outside image
        // bounds; a layer moves from anywhere, the pasteboard included,
        // as in the classic editor (its content may hang off the canvas)
        if (m_strokeId && m_currentlyUsingSelection && !image->bounds().contains(*pos)) {
            endStroke();
            return false;
        }

        // restart stroke when the mode has changed or the user tried to
        // pick another layer in "layer under cursor" mode.
        if (m_strokeId &&
                (m_currentMode != mode ||
                 m_currentlyUsingSelection != canUseSelectionMode ||
                 (!m_currentlyUsingSelection &&
                  mode != MoveSelectedLayer &&
                  !m_handlesRect.translated(currentOffset()).contains(*pos)))) {

            endStroke();
        }
    }

    if (m_strokeId) return true;

    // ImageStudio: Lock position, like the classic editor: moving the
    // targeted layer (or its selected pixels) is refused with an alert
    if ((canUseSelectionMode || mode == MoveSelectedLayer) &&
            KisPositionLock::anyLocked(canUseSelectionMode ? KisNodeList({currentNode()}) : moveTargets())) {
        KisPositionLock::warnLocked(i18n("move tool"));
        return false;
    }

    if (canUseSelectionMode && !nodeEditable(false)) {
        // if there is a selection, it would only use the current layer anyway
        // if the current layer is not editable, don't continue
        return false;
    }

    KisNodeList nodes;

    KisStrokeStrategy *strategy;

    bool isMoveSelection = false;
    if (canUseSelectionMode) {
        KIS_SAFE_ASSERT_RECOVER_RETURN_VALUE(selection, false);

        MoveSelectionStrokeStrategy *moveStrategy =
            new MoveSelectionStrokeStrategy(paintLayer,
                                            selection,
                                            image.data(),
                                            image.data());

        connect(moveStrategy,
                SIGNAL(sigHandlesRectCalculated(const QRect&)),
                SLOT(slotHandlesRectCalculated(const QRect&)));
        connect(moveStrategy,
                SIGNAL(sigStrokeStartedEmpty()),
                SLOT(slotStrokeStartedEmpty()));
        connect(moveStrategy,
                SIGNAL(sigFoundPixelsOutline(QPainterPath)),
                SLOT(slotFoundPixelsOutline(QPainterPath)));

        moveStrategy->setKeepOriginal(m_copyOnStart);

        strategy = moveStrategy;
        isMoveSelection = true;
        nodes = {paintLayer};

    } else {
        KisNodeSelectionRecipe nodeSelection =
            pos ?
                KisNodeSelectionRecipe(
                        moveTargets(),
                        (KisNodeSelectionRecipe::SelectionMode)mode,
                        *pos) :
                KisNodeSelectionRecipe(moveTargets());


        MoveStrokeStrategy *moveStrategy =
            new MoveStrokeStrategy(nodeSelection, image.data(), image.data());
        connect(moveStrategy,
                SIGNAL(sigHandlesRectCalculated(const QRect&)),
                SLOT(slotHandlesRectCalculated(const QRect&)));
        connect(moveStrategy,
                SIGNAL(sigStrokeStartedEmpty()),
                SLOT(slotStrokeStartedEmpty()));
        connect(moveStrategy,
                SIGNAL(sigLayersPicked(const KisNodeList&)),
                SLOT(slotStrokePickedLayers(const KisNodeList&)));

        strategy = moveStrategy;
        nodes = nodeSelection.selectedNodes;
    }

    {
        KConfigGroup group = KSharedConfig::openConfig()->group(toolId());
        const bool forceLodMode = group.readEntry("forceLodMode", false);
        strategy->setForceLodModeIfPossible(forceLodMode);
    }

    // disable outline feedback until the stroke calculates
    // correct bounding rect
    m_handlesRect = QRect();
    m_foundPixelsOutline = QPainterPath();
    m_strokeId = image->startStroke(strategy);
    m_currentlyProcessingNodes = nodes;
    m_currentlyUsingSelection = isMoveSelection;
    m_currentMode = mode;
    m_accumulatedOffset = QPoint();

    if (!isMoveSelection) {
        m_asyncUpdateHelper.startUpdateStream(image.data(), m_strokeId);
    }

    KIS_SAFE_ASSERT_RECOVER(m_changesTracker.isEmpty()) {
        m_changesTracker.reset();
    }
    commitChanges();

    return true;
}

QPoint KisToolMove::currentOffset() const
{
    return m_accumulatedOffset + m_dragPos - m_dragStart;
}

void KisToolMove::notifyGuiAfterMove(bool showFloatingMessage)
{
    if (!m_optionsWidget) return;
    if (m_handlesRect.isEmpty()) return;

    const QPoint currentTopLeft = m_handlesRect.topLeft() + currentOffset();

    KisSignalsBlocker b(m_optionsWidget);
    Q_EMIT moveInNewPosition(currentTopLeft);

    const bool showCoordinates = m_optionsWidget->showCoordinates();

    if (showCoordinates && showFloatingMessage) {
        KisCanvas2 *kisCanvas = static_cast<KisCanvas2*>(canvas());
        kisCanvas->viewManager()->
            showFloatingMessage(
                i18nc("floating message in move tool",
                      "X: %1 px, Y: %2 px",
                      QLocale().toString(currentTopLeft.x()),
                      QLocale().toString(currentTopLeft.y())),
                QIcon(), 1000, KisFloatingMessage::High);
    }
}

bool KisToolMove::tryEndPreviousStroke(const KisNodeList &nodes)
{
    if (!m_strokeId) return false;

    bool strokeEnded = false;

    if (!KritaUtils::compareListsUnordered(nodes, m_currentlyProcessingNodes)) {
        endStroke();
        strokeEnded = true;
    }

    return strokeEnded;
}

void KisToolMove::commitChanges()
{
    KIS_SAFE_ASSERT_RECOVER_RETURN(m_strokeId);

    QSharedPointer<KisToolMoveState> newState(new KisToolMoveState(m_accumulatedOffset));
    KisToolMoveState *lastState = dynamic_cast<KisToolMoveState*>(m_changesTracker.lastState().data());
    if (lastState && *lastState == *newState) return;

    m_changesTracker.commitConfig(newState);
}

void KisToolMove::slotHandlesRectCalculated(const QRect &handlesRect)
{
    m_handlesRect = handlesRect;
    notifyGuiAfterMove(false);
    // the transform controls box moved or changed size
    if (KisCanvas2 *kisCanvas = qobject_cast<KisCanvas2*>(canvas())) {
        kisCanvas->updateCanvas();
    }
}

void KisToolMove::slotFoundPixelsOutline(const QPainterPath &outline)
{
    m_foundPixelsOutline = outline;
    if (KisCanvas2 *kisCanvas = qobject_cast<KisCanvas2*>(canvas())) {
        kisCanvas->updateCanvas();
    }
}

void KisToolMove::slotStrokeStartedEmpty()
{
    /**
     * Notify that move-selection stroke ended unexpectedly
     */
    if (m_currentlyUsingSelection) {
        KisCanvas2 *kisCanvas = static_cast<KisCanvas2*>(canvas());
        kisCanvas->viewManager()->
            showFloatingMessage(
                i18nc("floating message in move tool",
                      "Selected area has no pixels"),
                QIcon(), 1000, KisFloatingMessage::High);
    }

    /**
     * Since the choice of nodes for the operation happens in the
     * stroke itself, it may happen that there are no nodes at all.
     * In such a case, we should just cancel already started stroke.
     */
    cancelStroke();
}

void KisToolMove::slotStrokePickedLayers(const KisNodeList &nodes)
{
    // ImageStudio: Auto-Select picked a position-locked layer
    if (KisPositionLock::anyLocked(nodes)) {
        KisPositionLock::warnLocked(i18n("move tool"));
    }
    // nothing under the pointer still shows the move cursor, as in the
    // classic editor (no no-entry sign over empty space)
    if (mode() == KisTool::PAINT_MODE) {
        useCursor(KisClassicCursors::arrow());
    } else if (m_hoverHandle < 0) {
        KisTool::resetCursorStyle();
    }
}

void KisToolMove::moveDiscrete(MoveDirection direction, bool big)
{
    if (mode() == KisTool::PAINT_MODE) return;  // Don't interact with dragging
    if (!currentNode()) return;
    if (!image()) return;
    if (!currentNode()->isEditable(false)) return; // ImageStudio: hidden layers move too, locked ones do not

    if (startStrokeImpl(MoveSelectedLayer, nullptr)) {
        setMode(KisTool::PAINT_MODE);
    }

    // Larger movement if "shift" key is pressed.
    qreal scale = big ? (m_optionsWidget ? m_optionsWidget->moveScale() : 10.0) : 1.0;
    qreal moveStep = (m_optionsWidget ? m_optionsWidget->moveStep() : 1.0) * scale;

    const QPoint offset =
        direction == Up   ? QPoint( 0, -moveStep) :
        direction == Down ? QPoint( 0,  moveStep) :
        direction == Left ? QPoint(-moveStep,  0) :
        QPoint( moveStep,  0) ;

    m_accumulatedOffset += offset;
    image()->addJob(m_strokeId, new MoveStrokeStrategy::Data(m_accumulatedOffset));

    notifyGuiAfterMove();
    commitChanges();
    setMode(KisTool::HOVER_MODE);

    if (!m_currentlyUsingSelection) {
        m_nudgeStrokeEndCompressor.start();
    }
}

void KisToolMove::activate(const QSet<KoShape*> &shapes)
{
    KisTool::activate(shapes);

    m_actionConnections.addConnection(action("movetool-move-up"), SIGNAL(triggered(bool)),
                                      this, SLOT(slotMoveDiscreteUp()));
    m_actionConnections.addConnection(action("movetool-move-down"), SIGNAL(triggered(bool)),
                                      this, SLOT(slotMoveDiscreteDown()));
    m_actionConnections.addConnection(action("movetool-move-left"), SIGNAL(triggered(bool)),
                                      this, SLOT(slotMoveDiscreteLeft()));
    m_actionConnections.addConnection(action("movetool-move-right"), SIGNAL(triggered(bool)),
                                      this, SLOT(slotMoveDiscreteRight()));

    m_actionConnections.addConnection(action("movetool-move-up-more"), SIGNAL(triggered(bool)),
                                      this, SLOT(slotMoveDiscreteUpMore()));
    m_actionConnections.addConnection(action("movetool-move-down-more"), SIGNAL(triggered(bool)),
                                      this, SLOT(slotMoveDiscreteDownMore()));
    m_actionConnections.addConnection(action("movetool-move-left-more"), SIGNAL(triggered(bool)),
                                      this, SLOT(slotMoveDiscreteLeftMore()));
    m_actionConnections.addConnection(action("movetool-move-right-more"), SIGNAL(triggered(bool)),
                                      this, SLOT(slotMoveDiscreteRightMore()));

    m_canvasConnections.addUniqueConnection(qobject_cast<KisCanvas2*>(canvas())->viewManager()->nodeManager(), SIGNAL(sigUiNeedChangeSelectedNodes(KisNodeList)), this, SLOT(slotNodeChanged(KisNodeList)));
    m_canvasConnections.addUniqueConnection(qobject_cast<KisCanvas2*>(canvas())->viewManager()->selectionManager(), SIGNAL(currentSelectionChanged()), this, SLOT(slotSelectionChanged()));
    // ImageStudio: outline the layer whose Layers panel row is under the pointer
    m_canvasConnections.addConnection(qobject_cast<KisCanvas2*>(canvas())->viewManager()->nodeManager(),
                                      &KisNodeManager::sigLayersPanelHoverNodeChanged, this, [this](KisNodeSP node) {
        KisConfig cfg(true);
        const bool on = cfg.readEntry(MovePanelHoverBoundsKey, true);
        setHoverRect(&m_panelHoverRect, (on && node && mode() != KisTool::PAINT_MODE) ? node->exactBounds() : QRect());
    });
    // ImageStudio: the transform controls follow the layer's content as it
    // is painted on, filtered, undone...
    if (KisImageSP image = this->image()) {
        m_canvasConnections.addUniqueConnection(image.data(), SIGNAL(sigImageUpdated(QRect)), this, SLOT(slotImageUpdated()));
    }
    connect(m_optionsWidget, SIGNAL(showTransformControlsChanged(bool)), this, SLOT(slotShowTransformControlsChanged()), Qt::UniqueConnection);

    connect(m_showCoordinatesAction, SIGNAL(triggered(bool)), m_optionsWidget, SLOT(setShowCoordinates(bool)), Qt::UniqueConnection);
    connect(m_optionsWidget, SIGNAL(showCoordinatesChanged(bool)), m_showCoordinatesAction, SLOT(setChecked(bool)), Qt::UniqueConnection);
    connect(m_optionsWidget, SIGNAL(sigSetTranslateX(int)), SLOT(moveBySpinX(int)), Qt::UniqueConnection);
    connect(m_optionsWidget, SIGNAL(sigSetTranslateY(int)), SLOT(moveBySpinY(int)), Qt::UniqueConnection);
    connect(m_optionsWidget, SIGNAL(sigRequestCommitOffsetChanges()), this, SLOT(commitChanges()), Qt::UniqueConnection);

    connect(&m_changesTracker,
            SIGNAL(sigConfigChanged(KisToolChangesTrackerDataSP)),
            SLOT(slotTrackerChangedConfig(KisToolChangesTrackerDataSP)));


    slotNodeChanged(moveTargets());
}



void KisToolMove::paint(QPainter& gc, const KoViewConverter &converter)
{
    Q_UNUSED(converter);

    // Marching ants follow the moved pixels, as in the classic editor. The
    // real selection stays hidden until the move is committed, so the ants
    // are drawn here, offset by the drag.
    if (m_strokeId && m_currentlyUsingSelection && !m_foundPixelsOutline.isEmpty()) {
        paintSelectionAnts(&gc, pixelToView(m_foundPixelsOutline.translated(currentOffset())));
    }

    // ImageStudio: X/Y readout above-right of the pointer while dragging,
    // like the classic editor's Move tool ("->| : 33 px" / "down : 210 px").
    // The values are this drag's offset from where the button went down,
    // in image pixels; the arrows show the direction (left/up flip them).
    if (m_strokeId && mode() == KisTool::PAINT_MODE) {
        const QPoint d = m_dragPos - m_dragStart;
        QList<QPair<QString, QString>> rows;
        // the arrows point the way the layer went; the numbers are distances
        rows << qMakePair(measureTagGlyphDX(d.x() < 0) + QStringLiteral(":"), QString("%1 px").arg(qAbs(d.x())));
        rows << qMakePair(measureTagGlyphDY(d.y() < 0) + QStringLiteral(":"), QString("%1 px").arg(qAbs(d.y())));
        paintMeasureTag(&gc, m_dragViewPos, rows, MeasureTagAboveRight);
    }

    // ImageStudio: hover outlines (gear menu options), thin blue like the
    // classic editor's; not while dragging
    if (mode() != KisTool::PAINT_MODE) {
        for (const QRect &r : {m_hoverBoundsRect, m_panelHoverRect}) {
            if (r.isEmpty()) continue;
            gc.save();
            gc.setRenderHint(QPainter::Antialiasing, false);
            QPen pen(QColor(85, 142, 240));
            pen.setCosmetic(true);
            pen.setWidthF(decorationThickness());
            gc.setPen(pen);
            gc.setBrush(Qt::NoBrush);
            gc.drawRect(pixelToView(QRectF(r)));
            gc.restore();
        }
    }

    // The layer under the right-click menu's highlighted item
    if (!m_layerPickHoverRect.isEmpty()) {
        gc.save();
        gc.setRenderHint(QPainter::Antialiasing, false);
        QPen pen(QColor(85, 142, 240));
        pen.setCosmetic(true);
        pen.setWidthF(decorationThickness());
        gc.setPen(pen);
        gc.setBrush(Qt::NoBrush);
        gc.drawRect(pixelToView(QRectF(m_layerPickHoverRect)));
        gc.restore();
    }

    // Transform controls: a box around the content with eight handles,
    // drawn like the Free Transform box.
    const QRectF box = showTransformControls() ? currentHandlesRect() : QRectF();
    if (!box.isEmpty()) {
        const QRectF viewBox = pixelToView(box);
        QPolygonF quad;
        quad << viewBox.topLeft() << viewBox.topRight()
             << viewBox.bottomRight() << viewBox.bottomLeft();
        QVector<QPointF> handles;
        const qreal xs[] = {viewBox.left(), viewBox.center().x(), viewBox.right()};
        const qreal ys[] = {viewBox.top(), viewBox.center().y(), viewBox.bottom()};
        for (int i = 0; i < 3; ++i) {
            for (int j = 0; j < 3; ++j) {
                if (i == 1 && j == 1) continue;
                handles << QPointF(xs[i], ys[j]);
            }
        }
        paintClassicTransformBox(gc, quad, handles);
    }
}

QMenu *KisToolMove::popupActionsMenu()
{
    KisImageSP image = this->image();
    KisCanvas2 *kisCanvas = qobject_cast<KisCanvas2*>(canvas());
    if (!image || !kisCanvas || mode() == KisTool::PAINT_MODE) return nullptr;

    if (!m_layerPickMenu) {
        m_layerPickMenu.reset(new QMenu());
        QMenu *menu = m_layerPickMenu.data();
        connect(menu, &QMenu::triggered, this, [this](QAction *action) {
            const int index = action->data().toInt();
            if (index < 0 || index >= m_layerPickNodes.size()) return;
            KisCanvas2 *kisCanvas = qobject_cast<KisCanvas2*>(canvas());
            if (!kisCanvas) return;
            // selecting the layer refits the transform controls to it
            kisCanvas->viewManager()->nodeManager()->slotNonUiActivatedNode(m_layerPickNodes[index]);
        });
        // the highlighted item's layer gets a thin outline on the canvas
        connect(menu, &QMenu::hovered, this, [this](QAction *action) {
            const int index = action->data().toInt();
            m_layerPickHoverRect = (index >= 0 && index < m_layerPickNodes.size())
                ? m_layerPickNodes[index]->exactBounds() : QRect();
            if (KisCanvas2 *kisCanvas = qobject_cast<KisCanvas2*>(canvas())) kisCanvas->updateCanvas();
        });
        connect(menu, &QMenu::aboutToHide, this, [this]() {
            m_layerPickHoverRect = QRect();
            if (KisCanvas2 *kisCanvas = qobject_cast<KisCanvas2*>(canvas())) kisCanvas->updateCanvas();
        });
    }

    m_layerPickNodes.clear();
    if (image->bounds().contains(m_lastCursorPos)) {
        collectLayersAt(image->root(), m_lastCursorPos, m_layerPickNodes);
    }

    // the menu is cleared after each use, so it is filled every time
    QMenu *menu = m_layerPickMenu.data();
    menu->clear();
    for (int i = 0; i < m_layerPickNodes.size(); ++i) {
        QAction *a = menu->addAction(m_layerPickNodes[i]->name());
        a->setData(i);
    }
    if (m_layerPickNodes.isEmpty()) {
        QAction *none = menu->addAction(i18nc("move tool right-click menu", "No layers under the pointer"));
        none->setEnabled(false);
        none->setData(-1);
    }
    menu->addSeparator();
    // filtering the Layers panel to the selected layers is not built yet
    QAction *isolate = menu->addAction(i18nc("move tool right-click menu", "Isolate Layers"));
    isolate->setData(-1);
    isolate->setEnabled(false);

    return menu;
}

QRectF KisToolMove::currentHandlesRect() const
{
    if (m_handlesRect.isEmpty()) return QRectF();
    return QRectF(m_handlesRect.translated(currentOffset()));
}

bool KisToolMove::hitsTransformHandle(const QPointF &viewPoint) const
{
    return transformHandleAt(viewPoint) >= 0;
}

int KisToolMove::transformHandleAt(const QPointF &viewPoint) const
{
    if (!showTransformControls()) return -1;
    const QRectF box = currentHandlesRect();
    if (box.isEmpty()) return -1;

    const QRectF viewBox = pixelToView(box);
    const qreal grab = 6.0 * decorationThickness();
    // clockwise from the top-left corner
    const QPointF handles[8] = {
        viewBox.topLeft(), QPointF(viewBox.center().x(), viewBox.top()),
        viewBox.topRight(), QPointF(viewBox.right(), viewBox.center().y()),
        viewBox.bottomRight(), QPointF(viewBox.center().x(), viewBox.bottom()),
        viewBox.bottomLeft(), QPointF(viewBox.left(), viewBox.center().y())};
    for (int i = 0; i < 8; ++i) {
        if (qAbs(viewPoint.x() - handles[i].x()) <= grab &&
            qAbs(viewPoint.y() - handles[i].y()) <= grab) {
            return i;
        }
    }

    // ImageStudio: anywhere along an edge scales that side, as in the
    // classic editor, not only its middle handle
    const qreal edge = 4.0 * decorationThickness();
    const bool withinX = viewPoint.x() >= viewBox.left() && viewPoint.x() <= viewBox.right();
    const bool withinY = viewPoint.y() >= viewBox.top() && viewPoint.y() <= viewBox.bottom();
    if (withinX && qAbs(viewPoint.y() - viewBox.top()) <= edge) return 1;
    if (withinY && qAbs(viewPoint.x() - viewBox.right()) <= edge) return 3;
    if (withinX && qAbs(viewPoint.y() - viewBox.bottom()) <= edge) return 5;
    if (withinY && qAbs(viewPoint.x() - viewBox.left()) <= edge) return 7;
    return -1;
}

bool KisToolMove::hitsRotateZone(const QPointF &viewPoint) const
{
    // ImageStudio: just outside the box, as in the classic editor, the
    // pointer turns into the rotate arrow
    if (!showTransformControls()) return false;
    const QRectF box = currentHandlesRect();
    if (box.isEmpty()) return false;

    const QRectF viewBox = pixelToView(box);
    if (viewBox.contains(viewPoint)) return false;

    // A band all around the box, not only at the corners: the classic
    // editor rotates up to about 43 logical px out from an edge (measured
    // at 150% display scale); farther out the pointer moves the layer.
    const qreal reach = 48.0;
    return viewBox.adjusted(-reach, -reach, reach, reach).contains(viewPoint);
}

void KisToolMove::setHoverRect(QRect *target, const QRect &rect)
{
    if (*target == rect) return;
    *target = rect;
    if (KisCanvas2 *kisCanvas = qobject_cast<KisCanvas2*>(canvas())) kisCanvas->updateCanvas();
}

void KisToolMove::updateHoverBounds()
{
    if (!isActive() || mode() != KisTool::HOVER_MODE || moveToolMode() == MoveSelectedLayer) {
        setHoverRect(&m_hoverBoundsRect, QRect());
        return;
    }
    KisConfig cfg(true);
    if (!cfg.readEntry(MoveHoverBoundsKey, true) || !image() || !image()->bounds().contains(m_lastCursorPos)) {
        setHoverRect(&m_hoverBoundsRect, QRect());
        return;
    }
    // the layer (or group) a click here would pick
    KisNodeSelectionRecipe recipe(moveTargets(), (KisNodeSelectionRecipe::SelectionMode)moveToolMode(), m_lastCursorPos);
    const KisNodeList picked = recipe.selectNodesToProcess();
    setHoverRect(&m_hoverBoundsRect, picked.isEmpty() ? QRect() : picked.first()->exactBounds());
}

void KisToolMove::activateAutoSelectedNode(MoveToolMode mode, const QPoint &pos)
{
    KisCanvas2 *kisCanvas = qobject_cast<KisCanvas2*>(canvas());
    if (!kisCanvas || !image() || !image()->bounds().contains(pos)) return;
    // a selection moves the active layer's pixels, whatever is under it
    if (KisSelectionSP selection = kisCanvas->viewManager()->selection()) {
        if (!selection->selectedExactRect().isEmpty()) return;
    }
    KisNodeSelectionRecipe recipe(moveTargets(), (KisNodeSelectionRecipe::SelectionMode)mode, pos);
    const KisNodeList picked = recipe.selectNodesToProcess();
    if (picked.isEmpty()) return;
    KisNodeSP node = picked.first();
    if (node == currentNode()) return;

    KisConfig cfg(true);
    if (cfg.readEntry(MoveExpandGroupKey, true)) {
        for (KisNodeSP p = node->parent(); p; p = p->parent()) {
            if (dynamic_cast<KisGroupLayer*>(p.data()) && p->collapsed()) p->setCollapsed(false);
        }
    }
    kisCanvas->viewManager()->nodeManager()->slotNonUiActivatedNode(node);
}

bool KisToolMove::showTransformControls() const
{
    return !m_optionsWidget || m_optionsWidget->showTransformControls();
}

void KisToolMove::slotImageUpdated()
{
    // our own move stroke reports its box itself
    if (m_strokeId || !showTransformControls()) return;
    m_handlesRectUpdateCompressor.start();
}

void KisToolMove::slotShowTransformControlsChanged()
{
    if (showTransformControls() && !m_strokeId) {
        requestHandlesRectUpdate();
    }
    if (KisCanvas2 *kisCanvas = qobject_cast<KisCanvas2*>(canvas())) {
        kisCanvas->updateCanvas();
    }
}

void KisToolMove::deactivate()
{
    m_hoverHandle = -1;
    m_hoverBoundsCompressor.stop();
    m_hoverBoundsRect = QRect();
    m_panelHoverRect = QRect();
    m_handlesRectUpdateCompressor.stop();
    m_nudgeStrokeEndCompressor.stop();
    m_actionConnections.clear();
    m_canvasConnections.clear();

    disconnect(m_showCoordinatesAction, 0, this, 0);
    disconnect(m_optionsWidget, 0, this, 0);

    endStroke();
    KisTool::deactivate();
}

void KisToolMove::requestStrokeEnd()
{
    endStroke();
}

void KisToolMove::requestStrokeCancellation()
{
    cancelStroke();
}

void KisToolMove::requestUndoDuringStroke()
{
    if (!m_strokeId) return;

    if (!m_changesTracker.canUndo()) {
        cancelStroke();
    } else {
        m_changesTracker.requestUndo();
    }
}

void KisToolMove::requestRedoDuringStroke()
{
    if (!m_strokeId) return;

    if (m_changesTracker.canRedo()) {
        m_changesTracker.requestRedo();
    }
}

void KisToolMove::beginPrimaryAction(KoPointerEvent *event)
{
    // A handle of the box enters Free Transform on what is being moved,
    // as in the classic editor. The toolbox keeps Move highlighted, and
    // Enter or Esc comes back here.
    // The press is handed to Free Transform and replayed there as soon as
    // its box is ready, so this same drag scales or rotates (the rest of
    // the drag goes to the new tool, which is now the active one).
    const QPointF pressView = canvas()->viewConverter()->documentToView(event->point);
    if (hitsTransformHandle(pressView) || hitsRotateZone(pressView)) {
        endStroke();
        m_hoverHandle = -1;
        KisTool::setPendingTransformGrab(event->point, event->modifiers());
        KoToolManager::instance()->switchToolRequested("KisToolTransform");
        return;
    }

    startAction(event, moveToolMode());
}

void KisToolMove::continuePrimaryAction(KoPointerEvent *event)
{
    continueAction(event);
}

void KisToolMove::endPrimaryAction(KoPointerEvent *event)
{
    endAction(event);
}

void KisToolMove::beginAlternateAction(KoPointerEvent *event, AlternateAction action)
{
    // Ctrl+Right click toggles between moving current layer and moving layer w/ content
    if (action == SampleFgNode || action == SampleBgImage) {
        MoveToolMode mode = moveToolMode();

        if (mode == MoveSelectedLayer) {
            mode = MoveFirstLayer;
        } else if (mode == MoveFirstLayer) {
            mode = MoveSelectedLayer;
        }

        startAction(event, mode);
    } else {
        startAction(event, MoveGroup);
    }
}

void KisToolMove::continueAlternateAction(KoPointerEvent *event, AlternateAction action)
{
    Q_UNUSED(action);
    continueAction(event);
}

void KisToolMove::endAlternateAction(KoPointerEvent *event, AlternateAction action)
{
    Q_UNUSED(action);
    endAction(event);
}

void KisToolMove::mouseMoveEvent(KoPointerEvent *event)
{
    m_lastCursorPos = convertToPixelCoord(event).toPoint();
    KisTool::mouseMoveEvent(event);

    if (mode() == KisTool::HOVER_MODE && moveToolMode() != MoveSelectedLayer) {
        m_hoverBoundsCompressor.start();
    } else if (!m_hoverBoundsRect.isEmpty()) {
        setHoverRect(&m_hoverBoundsRect, QRect());
    }

    // Resize cursors over the box handles and the rotate cursor just
    // outside its corners, as in the classic editor
    if (mode() == KisTool::HOVER_MODE) {
        const QPointF viewPoint = canvas()->viewConverter()->documentToView(event->point);
        int handle = transformHandleAt(viewPoint);
        const bool rotateZone = handle < 0 && hitsRotateZone(viewPoint);
        if (rotateZone) handle = 100; // any value that is not a handle
        const QRectF viewBox = pixelToView(currentHandlesRect());
        if (handle >= 0) {
            QCursor c;
            if (rotateZone) {
                const QPointF dir = viewPoint - viewBox.center();
                c = KisClassicCursors::rotate(kisRadiansToDegrees(std::atan2(dir.y(), dir.x())));
            } else {
                // clockwise from the top-left corner
                const QPointF handles[8] = {
                    viewBox.topLeft(), QPointF(viewBox.center().x(), viewBox.top()),
                    viewBox.topRight(), QPointF(viewBox.right(), viewBox.center().y()),
                    viewBox.bottomRight(), QPointF(viewBox.center().x(), viewBox.bottom()),
                    viewBox.bottomLeft(), QPointF(viewBox.left(), viewBox.center().y())};
                const QPointF dir = handles[handle] - viewBox.center();
                c = KisClassicCursors::scale(kisRadiansToDegrees(std::atan2(dir.y(), dir.x())));
            }
            m_hoverHandle = handle;
            useCursor(c);
        } else if (m_hoverHandle >= 0) {
            m_hoverHandle = -1;
            resetCursorStyle();
        }
        if (handle >= 0) return;
    }

    if (moveToolMode() != MoveSelectedLayer ||
            (m_strokeId && m_currentMode != MoveSelectedLayer)) {

        m_updateCursorCompressor.start();
    }
}

void KisToolMove::keyPressEvent(QKeyEvent *event)
{
    // ImageStudio: Ctrl+arrow nudges like an arrow (Ctrl+Shift+arrow: 10 px),
    // so the keys work while Ctrl holds the Move tool from another tool.
    const int key = event->key();
    if (event->modifiers().testFlag(Qt::ControlModifier) &&
        (key == Qt::Key_Left || key == Qt::Key_Right || key == Qt::Key_Up || key == Qt::Key_Down)) {
        const bool big = event->modifiers().testFlag(Qt::ShiftModifier);
        moveDiscrete(key == Qt::Key_Left ? MoveDirection::Left :
                     key == Qt::Key_Right ? MoveDirection::Right :
                     key == Qt::Key_Up ? MoveDirection::Up : MoveDirection::Down, big);
        event->accept();
        return;
    }
    KisTool::keyPressEvent(event);
}

void KisToolMove::startAction(KoPointerEvent *event, MoveToolMode mode)
{
    // ImageStudio: Alt-drag on a selection moves a copy of its pixels, as in
    // the classic editor (also Ctrl+Alt-drag from a selection tool). A copy
    // needs a fresh stroke.
    m_copyOnStart = event->modifiers().testFlag(Qt::AltModifier);
    if (m_copyOnStart && m_strokeId && m_currentlyUsingSelection) {
        endStroke();
    }

    QPoint pos = convertToPixelCoordAndSnap(event).toPoint();
    m_dragStart = pos;
    m_dragPos = pos;
    m_dragViewPos = pixelToView(convertToPixelCoord(event));

    setHoverRect(&m_hoverBoundsRect, QRect());
    setHoverRect(&m_panelHoverRect, QRect());
    if (mode != MoveSelectedLayer && !m_strokeId) {
        activateAutoSelectedNode(mode, convertToPixelCoord(event).toPoint());
    }

    if (startStrokeImpl(mode, &pos)) {
        setMode(KisTool::PAINT_MODE);
        // the classic editor drops the move badge while the button is
        // down: a plain arrow, so it does not cover the readout
        m_hoverHandle = -1;
        useCursor(KisClassicCursors::arrow());

        if (m_currentlyUsingSelection) {
            KisImageSP image = currentImage();
            image->addJob(m_strokeId,
                          new MoveSelectionStrokeStrategy::ShowSelectionData(false));
        }

    } else {
        event->ignore();
        m_dragPos = QPoint();
        m_dragStart = QPoint();
    }
    qobject_cast<KisCanvas2*>(canvas())->updateCanvas();
}

void KisToolMove::continueAction(KoPointerEvent *event)
{
    CHECK_MODE_SANITY_OR_RETURN(KisTool::PAINT_MODE);

    if (!m_strokeId) return;

    QPoint pos = convertToPixelCoordAndSnap(event).toPoint();
    pos = applyModifiers(event->modifiers(), pos);
    m_dragPos = pos;
    m_dragViewPos = pixelToView(convertToPixelCoord(event));

    drag(pos);
    notifyGuiAfterMove();

    qobject_cast<KisCanvas2*>(canvas())->updateCanvas();
}

void KisToolMove::endAction(KoPointerEvent *event)
{
    CHECK_MODE_SANITY_OR_RETURN(KisTool::PAINT_MODE);
    setMode(KisTool::HOVER_MODE);
    // back to the hover cursor (move badge, or a handle's cursor)
    resetCursorStyle();
    if (!m_strokeId) return;

    QPoint pos = convertToPixelCoordAndSnap(event).toPoint();
    pos = applyModifiers(event->modifiers(), pos);
    drag(pos);

    m_accumulatedOffset += pos - m_dragStart;
    m_dragStart = QPoint();
    m_dragPos = QPoint();
    commitChanges();

    // ImageStudio: moving a layer ends with the drag, as in the classic
    // editor (one history step per drag). Krita kept the stroke open for
    // the next drag; with Instant Preview that left the full-resolution
    // layer unmoved, so its thumbnail and anything reading it stayed at
    // the old place until another tool or layer was picked. A selection
    // move stays open: its pixels float until the move is committed.
    if (!m_currentlyUsingSelection) {
        m_nudgeStrokeEndCompressor.stop();
        endStroke();
    }

    // The selection itself stays hidden until the move is committed; until
    // then paint() draws its ants at the moved position.

    notifyGuiAfterMove();

    qobject_cast<KisCanvas2*>(canvas())->updateCanvas();
}

void KisToolMove::drag(const QPoint& newPos)
{
    KisImageSP image = currentImage();

    QPoint offset = m_accumulatedOffset + newPos - m_dragStart;

    image->addJob(m_strokeId,
                  new MoveStrokeStrategy::Data(offset));
}

void KisToolMove::endStroke()
{
    if (!m_strokeId) return;

    if (m_asyncUpdateHelper.isActive()) {
        m_asyncUpdateHelper.endUpdateStream();
    }

    KisImageSP image = currentImage();
    image->endStroke(m_strokeId);
    m_strokeId.clear();
    // the box stays where the content went until it is measured again
    if (!m_handlesRect.isEmpty()) {
        m_handlesRect.translate(m_accumulatedOffset);
    }
    m_handlesRectUpdateCompressor.start();
    m_changesTracker.reset();
    m_currentlyProcessingNodes.clear();
    m_currentlyUsingSelection = false;
    m_currentMode = MoveSelectedLayer;
    m_accumulatedOffset = QPoint();
    m_foundPixelsOutline = QPainterPath();
    qobject_cast<KisCanvas2*>(canvas())->updateCanvas();
}

void KisToolMove::slotTrackerChangedConfig(KisToolChangesTrackerDataSP state)
{
    KIS_SAFE_ASSERT_RECOVER_RETURN(m_strokeId);

    KisToolMoveState *newState = dynamic_cast<KisToolMoveState*>(state.data());
    KIS_SAFE_ASSERT_RECOVER_RETURN(newState);

    if (mode() == KisTool::PAINT_MODE) return;  // Don't interact with dragging
    m_accumulatedOffset = newState->accumulatedOffset;
    image()->addJob(m_strokeId, new MoveStrokeStrategy::Data(m_accumulatedOffset));
    notifyGuiAfterMove();
}

void KisToolMove::slotMoveDiscreteLeft()
{
    moveDiscrete(MoveDirection::Left, false);
}

void KisToolMove::slotMoveDiscreteRight()
{
    moveDiscrete(MoveDirection::Right, false);
}

void KisToolMove::slotMoveDiscreteUp()
{
    moveDiscrete(MoveDirection::Up, false);
}

void KisToolMove::slotMoveDiscreteDown()
{
    moveDiscrete(MoveDirection::Down, false);
}

void KisToolMove::slotMoveDiscreteLeftMore()
{
    moveDiscrete(MoveDirection::Left, true);
}

void KisToolMove::slotMoveDiscreteRightMore()
{
    moveDiscrete(MoveDirection::Right, true);
}

void KisToolMove::slotMoveDiscreteUpMore()
{
    moveDiscrete(MoveDirection::Up, true);
}

void KisToolMove::slotMoveDiscreteDownMore()
{
    moveDiscrete(MoveDirection::Down, true);
}

void KisToolMove::cancelStroke()
{
    if (!m_strokeId) return;

    if (m_asyncUpdateHelper.isActive()) {
        m_asyncUpdateHelper.cancelUpdateStream();
    }

    KisImageSP image = currentImage();
    image->cancelStroke(m_strokeId);
    m_strokeId.clear();
    m_changesTracker.reset();
    m_currentlyProcessingNodes.clear();
    m_currentlyUsingSelection = false;
    m_currentMode = MoveSelectedLayer;
    m_accumulatedOffset = QPoint();
    m_foundPixelsOutline = QPainterPath();
    notifyGuiAfterMove();
    qobject_cast<KisCanvas2*>(canvas())->updateCanvas();
}

QWidget* KisToolMove::createOptionWidget()
{
    return m_optionsWidget;
}

KisToolMove::MoveToolMode KisToolMove::moveToolMode() const
{
    if (m_optionsWidget)
        return m_optionsWidget->mode();
    return MoveSelectedLayer;
}

QPoint KisToolMove::applyModifiers(Qt::KeyboardModifiers modifiers, QPoint pos)
{
    QPoint move = pos - m_dragStart;

    // Snap to axis
    if (modifiers & Qt::ShiftModifier) {
        move = snapToClosestAxis(move);
    }

    // "Precision mode" - scale down movement by 1/5
    // (ImageStudio: not for selections, where Alt moves a copy)
    if ((modifiers & Qt::AltModifier) && !m_currentlyUsingSelection) {
        const qreal SCALE_FACTOR = .2;
        move = SCALE_FACTOR * move;
    }

    return m_dragStart + move;
}

void KisToolMove::moveBySpinX(int newX)
{
    if (mode() == KisTool::PAINT_MODE ||    // Don't interact with dragging
            !currentNode()->isEditable(false) || // hidden layers move too, locked ones do not
            m_handlesRect.isEmpty()) {
        return;
    }

    // starting a new stroke resets m_handlesRect and it gets updated asynchronously,
    // but in this case no change is expected
    int handlesRectX = m_handlesRect.x();

    if (startStrokeImpl(MoveSelectedLayer, nullptr)) {
        setMode(KisTool::PAINT_MODE);
    }

    m_accumulatedOffset.rx() =  newX - handlesRectX;

    image()->addJob(m_strokeId, new MoveStrokeStrategy::Data(m_accumulatedOffset));

    notifyGuiAfterMove(false);
    setMode(KisTool::HOVER_MODE);
}

void KisToolMove::moveBySpinY(int newY)
{
    if (mode() == KisTool::PAINT_MODE ||    // Don't interact with dragging
            !currentNode()->isEditable(false) || // hidden layers move too, locked ones do not
            m_handlesRect.isEmpty()) {
        return;
    }

    // starting a new stroke resets m_handlesRect and it gets updated asynchronously,
    // but in this case no change is expected
    int handlesRectY = m_handlesRect.y();

    if (startStrokeImpl(MoveSelectedLayer, nullptr)) {
        setMode(KisTool::PAINT_MODE);
    }

    m_accumulatedOffset.ry() =  newY - handlesRectY;

    image()->addJob(m_strokeId, new MoveStrokeStrategy::Data(m_accumulatedOffset));

    notifyGuiAfterMove(false);
    setMode(KisTool::HOVER_MODE);
}

void KisToolMove::requestHandlesRectUpdate()
{
    KisResourcesSnapshotSP resources =
        new KisResourcesSnapshot(image(), currentNode(), canvas()->resourceManager());
    KisSelectionSP selection = resources->activeSelection();

    KisMoveBoundsCalculationJob *job = new KisMoveBoundsCalculationJob(moveTargets(),
                                                                       selection, this);
    connect(job,
            SIGNAL(sigCalculationFinished(const QRect&)),
            SLOT(slotHandlesRectCalculated(const QRect &)));

    KisImageSP image = this->image();
    image->addSpontaneousJob(job);

    notifyGuiAfterMove(false);
}

void KisToolMove::slotNodeChanged(const KisNodeList &nodes)
{
    if (m_strokeId && !tryEndPreviousStroke(nodes)) {
        return;
    }
    requestHandlesRectUpdate();
}

void KisToolMove::slotSelectionChanged()
{
    if (m_strokeId) return;
    requestHandlesRectUpdate();
}

QList<QAction *> KisToolMoveFactory::createActionsImpl()
{
    KisActionRegistry *actionRegistry = KisActionRegistry::instance();
    QList<QAction *> actions = KisToolPaintFactoryBase::createActionsImpl();

    actions << actionRegistry->makeQAction("movetool-move-up", this);
    actions << actionRegistry->makeQAction("movetool-move-down", this);
    actions << actionRegistry->makeQAction("movetool-move-left", this);
    actions << actionRegistry->makeQAction("movetool-move-right", this);
    actions << actionRegistry->makeQAction("movetool-move-up-more", this);
    actions << actionRegistry->makeQAction("movetool-move-down-more", this);
    actions << actionRegistry->makeQAction("movetool-move-left-more", this);
    actions << actionRegistry->makeQAction("movetool-move-right-more", this);
    actions << actionRegistry->makeQAction("movetool-show-coordinates", this);

    return actions;

}

KisNodeList KisToolMove::moveTargets() const
{
    // ImageStudio: a targeted layer mask moves on its own when unlinked
    // from its layer (MoveStrokeStrategy moves a linked one with its layer)
    return KisLayerMaskLink::resolveTargets(this->selectedNodes(), currentNode());
}
