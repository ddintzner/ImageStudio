/*
    SPDX-FileCopyrightText: 2012 Dan Leinir Turthra Jensen <admin@leinir.dk>

    SPDX-License-Identifier: GPL-2.0-or-later
*/


#ifndef KIS_TOOL_MOVETOOLOPTIONSWIDGET_H
#define KIS_TOOL_MOVETOOLOPTIONSWIDGET_H

#include "ui_wdgmovetool.h"
#include <kconfiggroup.h>
#include "kis_tool_move.h"

class MoveToolOptionsWidget : public QWidget, public Ui::WdgMoveTool
{
    Q_OBJECT
    // ImageStudio: the options bar (libs/ui, which cannot link this plugin)
    // reads and sets these by name: the move mode (Auto-Select) and
    // whether the transform controls box is drawn
    Q_PROPERTY(int moveMode READ moveMode WRITE setMoveMode NOTIFY moveModeChanged)
    Q_PROPERTY(bool showTransformControls READ showTransformControls WRITE setShowTransformControls NOTIFY showTransformControlsChanged)
public:
    MoveToolOptionsWidget(QWidget *parent, int resolution, QString toolId);
    int moveStep();
    double moveScale();
    KisToolMove::MoveToolMode mode();
    bool showCoordinates() const;
    bool showTransformControls() const;
    int moveMode() const { return int(m_moveToolMode); }

public Q_SLOTS:
    void setShowCoordinates(bool value);
    void setShowTransformControls(bool value);
    void setMoveMode(int mode);

    void slotSetTranslate(QPoint newPos);

private Q_SLOTS:
    void on_spinMoveStep_valueChanged(double UIMoveStep);

    void on_spinMoveScale_valueChanged(double UIMoveScale);

    void on_cmbUnit_currentIndexChanged(int newUnit);

    void on_radioSelectedLayer_toggled(bool checked);

    void on_radioFirstLayer_toggled(bool checked);

    void on_radioGroup_toggled(bool checked);

    void on_chkShowCoordinates_toggled(bool checked);

    void on_chkShowTransformControls_toggled(bool checked);

    void on_translateXBox_valueChanged(int arg1);

    void on_translateYBox_valueChanged(int arg1);

Q_SIGNALS:
    void showCoordinatesChanged(bool value);
    void showTransformControlsChanged(bool value);
    void moveModeChanged(int mode);

    void sigSetTranslateX(int value);
    void sigSetTranslateY(int value);

    void sigRequestCommitOffsetChanges();

private:
    void updateUIUnit(int newUnit);
    void setMoveToolMode(KisToolMove::MoveToolMode newMode);
    int m_resolution;
    int m_moveStep;
    int m_moveStepUnit;
    qreal m_moveScale;
    KisToolMove::MoveToolMode m_moveToolMode;
    bool m_showCoordinates;
    bool m_showTransformControls {true};

    int m_TranslateX;
    int m_TranslateY;

    KConfigGroup m_configGroup;
};

#endif // KIS_TOOL_MOVETOOLOPTIONSWIDGET_H
