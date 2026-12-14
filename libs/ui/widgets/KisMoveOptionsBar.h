/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef KIS_MOVE_OPTIONS_BAR_H
#define KIS_MOVE_OPTIONS_BAR_H

#include <QWidget>
#include <kritaui_export.h>

class QCheckBox;
class QComboBox;
class QToolButton;
class QAction;

/**
 * ImageStudio: the options bar for the Move tool, laid out like the
 * classic editor's:
 *
 *   [ ] Auto-Select: [Layer v] | [x] Show Transform Controls |
 *   align left/center/right, distribute vertically |
 *   align top/middle/bottom, distribute horizontally | ... | gear
 *
 * "..." opens the Align and Distribute pop-up (all twelve align and
 * distribute buttons, Distribute Spacing, Align To); the gear holds the
 * hover/click settings (see GearOption). Plain Qt so a harness
 * can preview it. KisPaintopBox shows it in place of the painting controls
 * while the Move tool is active, wires it to the tool's option widget by
 * property name and the align buttons to KisLayerAlign.
 */
class KRITAUI_EXPORT KisMoveOptionsBar : public QWidget
{
    Q_OBJECT
public:
    /// the Move tool's modes (KisToolMove::MoveToolMode)
    enum MoveMode { CurrentLayer = 0, LayerUnderCursor = 1, GroupUnderCursor = 2 };

    explicit KisMoveOptionsBar(QWidget *parent = nullptr);

    int moveMode() const;
    /// the Auto-Select target list (Group or Layer), kept while it is off
    bool groupTarget() const;
    void setGroupTarget(bool group);

    /// Align To in the ... pop-up: false = selection (or the layers), true = canvas
    void setAlignToCanvas(bool canvas);

    /// gear menu: 0 Show layer bounds on hover, 1 Expand layer group on
    /// click, 2 Show hover bounds from Layers
    enum GearOption { HoverBounds = 0, ExpandGroup = 1, PanelHoverBounds = 2 };
    void setGearOption(int option, bool on);

public Q_SLOTS:
    /// sets the Auto-Select box and its target from the tool's mode
    void setMoveMode(int mode);
    void setShowTransformControls(bool on);

Q_SIGNALS:
    void moveModeChanged(int mode);
    void showTransformControlsChanged(bool on);
    /// KisLayerAlign::Edge: 0 left, 1 horizontal centers, 2 right, 3 top, 4 vertical centers, 5 bottom
    void alignRequested(int edge);
    void distributeRequested(int edge);
    void distributeSpacingRequested(bool horizontal);
    void alignToCanvasChanged(bool canvas);
    void gearOptionChanged(int option, bool on);

private:
    QCheckBox *m_autoSelect;
    QComboBox *m_target;
    QCheckBox *m_transformControls;
    QComboBox *m_alignTo {nullptr};
    QAction *m_gearOptions[3] {nullptr, nullptr, nullptr};
};

#endif
