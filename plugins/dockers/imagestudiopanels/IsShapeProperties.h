/*
 * ImageStudio: the shape layer sections of the Properties panel (Live
 * Shape Properties), as in the classic editor: fill, stroke, stroke
 * width and type, stroke Align / Caps / Corners, corner radius for
 * rectangles and the path operations.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef IS_SHAPE_PROPERTIES_H
#define IS_SHAPE_PROPERTIES_H

#include <QObject>
#include <QPointer>

class KisViewManager;
class QComboBox;
class QDoubleSpinBox;
class QToolButton;
class QWidget;

class IsShapeProperties : public QObject
{
    Q_OBJECT
public:
    IsShapeProperties(KisViewManager *view, QObject *parent = nullptr);

    QWidget *appearanceBody();
    /// null when the layer has no live rectangle
    QWidget *cornersBody();
    QWidget *pathOperationsBody();

public Q_SLOTS:
    void refresh();

private:
    void applyStyleFields(int fields);

    QPointer<KisViewManager> m_view;
    QToolButton *m_fill {nullptr};
    QToolButton *m_stroke {nullptr};
    QDoubleSpinBox *m_width {nullptr};
    QToolButton *m_strokeType {nullptr};
    QComboBox *m_align {nullptr};
    QComboBox *m_caps {nullptr};
    QComboBox *m_corners {nullptr};
    QDoubleSpinBox *m_radius {nullptr};
    bool m_updating {false};
};

#endif
