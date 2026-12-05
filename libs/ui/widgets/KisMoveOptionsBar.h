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

/**
 * ImageStudio: the options bar for the Move tool, laid out like the
 * classic editor's:
 *
 *   [ ] Auto-Select: [Layer v] | [x] Show Transform Controls
 *
 * Plain Qt so a harness can preview it. KisPaintopBox shows it in place of
 * the painting controls while the Move tool is active and wires it to the
 * tool's option widget by property name.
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

public Q_SLOTS:
    /// sets the Auto-Select box and its target from the tool's mode
    void setMoveMode(int mode);
    void setShowTransformControls(bool on);

Q_SIGNALS:
    void moveModeChanged(int mode);
    void showTransformControlsChanged(bool on);

private:
    QCheckBox *m_autoSelect;
    QComboBox *m_target;
    QCheckBox *m_transformControls;
};

#endif
