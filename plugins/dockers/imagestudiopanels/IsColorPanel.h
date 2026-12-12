/*
 * ImageStudio: the Photoshop-style Color panel.
 *
 * Foreground and background color boxes at the left, and to their right
 * one of the panel's views, picked from the panel menu like Photoshop's:
 * Hue Cube (the default), Bright Cube, Color Wheel, or Grayscale, RGB,
 * HSB, CMYK, Lab or Web color sliders. The slider views have a color
 * ramp along the bottom (RGB Spectrum, CMYK Spectrum, Grayscale Ramp or
 * Current Colors, optionally web safe).
 *
 * This widget is plain Qt and knows nothing about the canvas: the dock
 * (IsColorDock) feeds it the current colors and applies its changes.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef IS_COLOR_PANEL_H
#define IS_COLOR_PANEL_H

#include <QColor>
#include <QList>
#include <QWidget>

class QMenu;
class QActionGroup;
class QAction;
class QStackedWidget;
class QGridLayout;
class IsColorChips;
class IsColorField;
class IsColorRamp;
class IsColorSliderTrack;
class QSpinBox;
class QLineEdit;
class QLabel;

class IsColorPanel : public QWidget
{
    Q_OBJECT
public:
    enum View { HueCube = 0, BrightCube, ColorWheel, GraySlider, RGBSliders, HSBSliders, CMYKSliders, LabSliders, WebSliders };
    enum Ramp { RGBSpectrum = 0, CMYKSpectrum, GrayscaleRamp, CurrentColors };

    explicit IsColorPanel(QWidget *parent = nullptr);

    QColor foreground() const { return m_color[0]; }
    QColor background() const { return m_color[1]; }
    bool backgroundActive() const { return m_active == 1; }

    View view() const { return m_view; }
    Ramp ramp() const { return m_ramp; }
    bool webSafeRamp() const { return m_webSafe; }

    /// The panel menu (Photoshop's flyout menu), with every view and ramp.
    QMenu *panelMenu() const { return m_menu; }

public Q_SLOTS:
    void setForeground(const QColor &c);
    void setBackground(const QColor &c);
    void setBackgroundActive(bool on);
    void setView(int view);
    void setRamp(int ramp);
    void setWebSafeRamp(bool on);

Q_SIGNALS:
    void foregroundChanged(const QColor &c);
    void backgroundChanged(const QColor &c);
    /// The user clicked the active color box: open the color picker.
    void pickerRequested(bool background);
    void settingsChanged();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    friend class IsColorChips;
    friend class IsColorField;
    friend class IsColorRamp;
    friend class IsColorSliderTrack;

    void buildMenu();
    void buildSliders();
    void rebuildSliderRows();
    void syncFromColor();
    void syncSliders();
    void updateLayout();

    // Edits from the child widgets.
    void setActiveColor(const QColor &c, bool fromHsv = false);
    void setColorAt(int which, const QColor &c);
    void setActiveHsv(qreal h, qreal s, qreal v);
    void setChannel(int row, qreal value);
    void copyHex(bool html);

public:
    // Values and colors shown by the slider rows (also used by the tracks).
    int rowCount() const;
    QString rowLabel(int row) const;
    qreal rowMax(int row) const;
    qreal rowMin(int row) const;
    qreal rowValue(int row) const;
    QColor rowColorAt(int row, qreal value) const;
    QString rowUnit(int row) const;

    qreal hue() const { return m_hue; }
    qreal sat() const { return m_sat; }
    qreal val() const { return m_val; }
    QColor activeColor() const { return m_color[m_active]; }

private:
    QColor m_color[2] {QColor(Qt::black), QColor(Qt::white)};
    int m_active = 0;
    // HSB of the active color, kept so hue and saturation survive at
    // zero saturation or black, as in Photoshop.
    qreal m_hue = 0, m_sat = 0, m_val = 0;
    View m_view = HueCube;
    Ramp m_ramp = RGBSpectrum;
    bool m_webSafe = false;
    bool m_updating = false;

    IsColorChips *m_chips;
    QStackedWidget *m_stack;
    IsColorField *m_field;
    QWidget *m_sliderPage;
    QGridLayout *m_sliderGrid;
    IsColorRamp *m_rampWidget;
    QLabel *m_webWarning;

    struct Row {
        QLabel *label;
        IsColorSliderTrack *track;
        QSpinBox *spin;
        QLineEdit *hex;
        QLabel *unit;
    };
    QList<Row> m_rows;

    QMenu *m_menu;
    QList<QAction *> m_viewActions;
    QList<QAction *> m_rampActions;
    QAction *m_webSafeAction;
};

#endif
