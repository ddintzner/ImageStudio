/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef BRUSH_SETTINGS_WIDGETS_H
#define BRUSH_SETTINGS_WIDGETS_H

#include <QIcon>
#include <QListView>
#include <QPointer>
#include <QVariantMap>
#include <QWidget>

class QComboBox;
class QLabel;
class QSlider;
class QSpinBox;
class QStandardItemModel;
class KisResourceModel;
class QPainter;

/**
 * The small line icons of the brush panels, drawn in code so they follow
 * the theme's text color: our own drawings, after the panel's layout.
 */
namespace BrushPanelIcons
{
enum Kind {
    ToggleSettings, ///< a brush over a slider: opens Brush Settings
    NewGroup,       ///< a folder
    NewItem,        ///< a plus in a square
    Delete,         ///< a bin
    Search,         ///< a magnifier
    Folder,         ///< a filled folder, for group rows
    BrushTool,      ///< the tool badge of a brush
    EraserTool,
    SmudgeTool,
    Gear,           ///< a cog: the menu of the brush picker
};
void paint(QPainter *painter, Kind kind, const QRectF &rect, const QColor &color);
QIcon icon(Kind kind, const QColor &color, int size = 14);
}

/**
 * A setting of the Brush Settings panel: the name and the value on one
 * line, the slider below, as in the panel's other implementations.
 */
class BrushSettingsSlider : public QWidget
{
    Q_OBJECT
public:
    BrushSettingsSlider(const QString &label, int minimum, int maximum, const QString &suffix, QWidget *parent = nullptr);

    int value() const;
    void setValue(int value);
    void setRange(int minimum, int maximum);

    /// a slider that grows faster at the high end (sizes up to 5000 px)
    void setExponential(bool exponential);

Q_SIGNALS:
    void valueChanged(int value);

private:
    int sliderToValue(int position) const;
    int valueToSlider(int value) const;

private:
    QLabel *m_label;
    QSpinBox *m_spinBox;
    QSlider *m_slider;
    bool m_exponential {false};
    bool m_blocked {false};
};

/**
 * "Control:" with Off, Fade, Pen Pressure, Pen Tilt, Stylus Wheel and the
 * other choices a setting offers, plus the number of steps for Fade.
 */
class BrushSettingsControl : public QWidget
{
    Q_OBJECT
public:
    enum Choices {
        Basic,      ///< Off, Fade, Pen Pressure, Pen Tilt, Stylus Wheel
        WithRotation,  ///< ... and Rotation
        Angle,      ///< ... Rotation, Initial Direction, Direction
    };

    BrushSettingsControl(Choices choices, QWidget *parent = nullptr);

    int control() const;
    int fadeSteps() const;
    void setControl(int control, int fadeSteps);

Q_SIGNALS:
    void controlChanged(int control, int fadeSteps);

private:
    void emitChanged();

private:
    QComboBox *m_combo;
    QSpinBox *m_steps;
    bool m_blocked {false};
};

/**
 * The angle and roundness of the tip: drag the arrow to turn the tip,
 * drag the two dots to make it flatter.
 */
class BrushTipAngleWidget : public QWidget
{
    Q_OBJECT
public:
    BrushTipAngleWidget(QWidget *parent = nullptr);

    void setAngle(qreal degrees);
    void setRoundness(qreal percent);

    QSize sizeHint() const override;

Q_SIGNALS:
    void angleChanged(qreal degrees);
    void roundnessChanged(qreal percent);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    QPointF center() const;
    qreal radius() const;
    QPointF handle(int side) const;
    void updateFromMouse(const QPointF &pos);

private:
    qreal m_angle {0.0};
    qreal m_roundness {100.0};
    enum Drag { None, Angle, Roundness } m_drag {None};
};

/**
 * The tips to choose from: round tips first, then every brush tip in the
 * resources. Each item holds a tip of the settings model.
 */
class BrushTipGrid : public QListView
{
    Q_OBJECT
public:
    enum Roles {
        TipRole = Qt::UserRole + 100,
    };

    BrushTipGrid(QWidget *parent = nullptr);
    ~BrushTipGrid() override;

    /// select the item that shows @p tip, without emitting tipActivated()
    void selectTip(const QVariantMap &tip);

Q_SIGNALS:
    /// a tip from the grid, with the size the grid shows for it
    void tipActivated(const QVariantMap &tip);

private Q_SLOTS:
    void reload();
    void slotClicked(const QModelIndex &index);

private:
    QStandardItemModel *m_model;
    QPointer<KisResourceModel> m_brushes;
};

#endif // BRUSH_SETTINGS_WIDGETS_H
