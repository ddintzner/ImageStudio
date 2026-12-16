/*
 *  SPDX-FileCopyrightText: 1999 Matthias Elter <me@kde.org>
 *  SPDX-FileCopyrightText: 1999 Michael Koch <koch@kde.org>
 *  SPDX-FileCopyrightText: 2003 Patrick Julien <freak@codepimps.org>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef KIS_TOOL_MOVE_H_
#define KIS_TOOL_MOVE_H_

#include <QPainterPath>
#include <KisToolPaintFactoryBase.h>
#include <kis_types.h>
#include <kis_tool.h>
#include <flake/kis_node_shape.h>
#include <kis_icon.h>
#include <QKeySequence>
#include <QWidget>
#include <QMenu>
#include <QScopedPointer>
#include <QGroupBox>
#include <QRadioButton>
#include "KisToolChangesTracker.h"
#include "kis_signal_compressor.h"
#include "kis_signal_auto_connection.h"
#include "KisAsynchronousStrokeUpdateHelper.h"

#include "kis_canvas2.h"


class KoCanvasBase;
class MoveToolOptionsWidget;
class KisDocument;

class KisToolMove : public KisTool
{
    Q_OBJECT
    Q_ENUMS(MoveToolMode);
public:
    KisToolMove(KoCanvasBase * canvas);
    ~KisToolMove() override;

    /**
     * @brief wantsAutoScroll
     * reimplemented from KoToolBase
     * there's an issue where autoscrolling with this tool never makes the
     * stroke end, so we return false here so that users don't get stuck with
     * the tool. See bug 362659
     * @return false
     */
    bool wantsAutoScroll() const override {
        return false;
    }

public Q_SLOTS:
    void activate(const QSet<KoShape*> &shapes) override;
    void deactivate() override;

public Q_SLOTS:
    void requestStrokeEnd() override;
    void requestStrokeCancellation() override;
    void requestUndoDuringStroke() override;
    void requestRedoDuringStroke() override;

protected Q_SLOTS:
    void resetCursorStyle() override;

public:
    enum MoveToolMode {
        MoveSelectedLayer,
        MoveFirstLayer,
        MoveGroup
    };

    enum MoveDirection {
        Up,
        Down,
        Left,
        Right
    };

    void beginPrimaryAction(KoPointerEvent *event) override;
    void continuePrimaryAction(KoPointerEvent *event) override;
    void endPrimaryAction(KoPointerEvent *event) override;

    void beginAlternateAction(KoPointerEvent *event, AlternateAction action) override;
    void continueAlternateAction(KoPointerEvent *event, AlternateAction action) override;
    void endAlternateAction(KoPointerEvent *event, AlternateAction action) override;

    void mouseMoveEvent(KoPointerEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

    void startAction(KoPointerEvent *event, MoveToolMode mode);
    void continueAction(KoPointerEvent *event);
    void endAction(KoPointerEvent *event);

    void paint(QPainter& gc, const KoViewConverter &converter) override;

    /// ImageStudio: right-click lists the layers with pixels under the
    /// pointer, top first, as in the classic editor; picking one selects it
    QMenu *popupActionsMenu() override;
    /// ImageStudio: Ctrl+right-click with a selection tool opens this tool's
    /// layer picker without the tool being active; the point comes from there
    Q_INVOKABLE void setLayerPickPosition(const QPointF &imagePos) { m_lastCursorPos = imagePos.toPoint(); }

    QWidget *createOptionWidget() override;
    void updateUIUnit(int newUnit);

    MoveToolMode moveToolMode() const;

    void setShowCoordinates(bool value);

public Q_SLOTS:
    void moveDiscrete(MoveDirection direction, bool big);

    void moveBySpinX(int newX);
    void moveBySpinY(int newY);

    void slotNodeChanged(const KisNodeList &nodes);
    void slotSelectionChanged();
    void commitChanges();

    void slotHandlesRectCalculated(const QRect &handlesRect);
    void slotStrokeStartedEmpty();
    void slotStrokePickedLayers(const KisNodeList &nodes);
    void slotFoundPixelsOutline(const QPainterPath &outline);

Q_SIGNALS:
    void moveToolModeChanged();
    void moveInNewPosition(QPoint);

private:
    void drag(const QPoint& newPos);
    void cancelStroke();
    QPoint applyModifiers(Qt::KeyboardModifiers modifiers, QPoint pos);

    bool startStrokeImpl(MoveToolMode mode, const QPoint *pos);

    QPoint currentOffset() const;
    void notifyGuiAfterMove(bool showFloatingMessage = true);
    bool tryEndPreviousStroke(const KisNodeList &nodes);
    void requestHandlesRectUpdate();

    /// the box around the content, translated by the current move
    QRectF currentHandlesRect() const;
    /// true if the view point lies on one of the eight box handles
    bool hitsTransformHandle(const QPointF &viewPoint) const;
    /// the handle under the view point: 0..7 clockwise from top-left, or -1
    int transformHandleAt(const QPointF &viewPoint) const;
    /// ImageStudio: the rotate zone just outside the box corners
    bool hitsRotateZone(const QPointF &viewPoint) const;
    /// the Show Transform Controls option (options bar / Tool Options)
    bool showTransformControls() const;
    /// the selected layers, with a targeted layer mask in place of its layer
    KisNodeList moveTargets() const;


private Q_SLOTS:
    void endStroke();
    void slotTrackerChangedConfig(KisToolChangesTrackerDataSP state);

    void slotMoveDiscreteLeft();
    void slotMoveDiscreteRight();
    void slotMoveDiscreteUp();
    void slotMoveDiscreteDown();
    void slotMoveDiscreteLeftMore();
    void slotMoveDiscreteRightMore();
    void slotMoveDiscreteUpMore();
    void slotMoveDiscreteDownMore();

    /// layer content changed (painting, undo, filters): fit the box again
    void slotImageUpdated();
    void slotShowTransformControlsChanged();

private:

    MoveToolOptionsWidget* m_optionsWidget {0};
    QPoint m_dragStart; ///< Point where current cursor dragging began
    QPoint m_accumulatedOffset; ///< Total offset including multiple clicks, up/down/left/right keys, etc. added together

    KisStrokeId m_strokeId;

    KisNodeList m_currentlyProcessingNodes;
    bool m_currentlyUsingSelection {false};
    /// ImageStudio: Alt held when a selection move starts moves a copy
    bool m_copyOnStart {false};
    MoveToolMode m_currentMode {MoveSelectedLayer};

    int m_resolution {0};

    QAction *m_showCoordinatesAction {0};

    QPoint m_dragPos;
    /// ImageStudio: pointer in view coordinates while dragging, for the X/Y readout
    QPointF m_dragViewPos;
    QRect m_handlesRect;
    /// outline of the pixels a selection move picked up (image pixels)
    QPainterPath m_foundPixelsOutline;

    KisToolChangesTracker m_changesTracker;

    QPoint m_lastCursorPos;
    KisSignalCompressor m_updateCursorCompressor;
    /// ImageStudio: refits the transform controls after content changes
    KisSignalCompressor m_handlesRectUpdateCompressor;
    /// ImageStudio: ends a layer move a moment after the last arrow nudge
    KisSignalCompressor m_nudgeStrokeEndCompressor;
    /// the handle the cursor is over, -1 for none
    int m_hoverHandle {-1};
    KisSignalAutoConnectionsStore m_actionConnections;
    KisSignalAutoConnectionsStore m_canvasConnections;

    KisAsynchronousStrokeUpdateHelper m_asyncUpdateHelper;

    /// the right-click layer picker and the layers it lists
    QScopedPointer<QMenu> m_layerPickMenu;
    KisNodeList m_layerPickNodes;
    /// outline of the layer under the menu's highlighted item (image pixels)
    QRect m_layerPickHoverRect;

    /// ImageStudio: gear menu "Show layer bounds on hover" (Auto-Select on)
    /// and "Show hover bounds from Layers": thin outlines, image pixels
    KisSignalCompressor m_hoverBoundsCompressor;
    QRect m_hoverBoundsRect;
    QRect m_panelHoverRect;
    void updateHoverBounds();
    void setHoverRect(QRect *target, const QRect &rect);
    /// Auto-Select: the picked layer becomes the active one, as in the
    /// classic editor (its group opens in the Layers panel when the gear
    /// menu's "Expand layer group on click" is on)
    void activateAutoSelectedNode(MoveToolMode mode, const QPoint &pos);
};


class KisToolMoveFactory : public KisToolPaintFactoryBase
{

public:
    KisToolMoveFactory()
            : KisToolPaintFactoryBase("KritaTransform/KisToolMove") {
        setToolTip(i18n("Move Tool"));
        setSection(ToolBoxSection::Transform);
        setActivationShapeId(KRITA_TOOL_ACTIVATION_ID);
        setPriority(3);
        setIconName(koIconNameCStr("krita_tool_move"));
        setShortcut(QKeySequence(Qt::Key_T));
    }

    ~KisToolMoveFactory() override {}

    KoToolBase * createTool(KoCanvasBase *canvas) override {
        return new KisToolMove(canvas);
    }

    QList<QAction *> createActionsImpl() override;
};

#endif // KIS_TOOL_MOVE_H_

