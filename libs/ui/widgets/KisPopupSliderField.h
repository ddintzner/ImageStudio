/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_POPUP_SLIDER_FIELD_H
#define KIS_POPUP_SLIDER_FIELD_H

#include <QPointer>
#include <QProxyStyle>
#include <QWidget>

#include "kritaui_export.h"

class QDoubleSpinBox;
class QFrame;
class QLabel;
class QSlider;
class QToolButton;

/**
 * ImageStudio's one pop-up slider field, used by the options bar and by
 * panels (Layers Opacity and Fill): a small value box with a chevron box
 * joined to its right that opens a horizontal slider under the field, as in
 * the classic editor.
 *
 * Behavior (classic editor's "About pop-up sliders"):
 *  - click the chevron to open the slider; click outside or press Enter to
 *    close it, Esc closes it and restores the value it had when it opened
 *  - press on the chevron and drag without letting go to move the slider
 *    directly; releasing closes it
 *  - with the slider open, Up/Down change the value by 1, Shift+Up/Down by 10
 *  - in the value box, type a value and press Enter, or use Up/Down
 *    (Shift for 10)
 *  - the field's caption ("Opacity:"), set with setScrubLabel(), is a scrubby
 *    slider: drag left or right on it; Shift scrubs 10 times faster
 *
 * Sizes are in the UI spec ("Pop-up slider fields").
 */
class KRITAUI_EXPORT KisPopupSliderField : public QWidget
{
    Q_OBJECT
public:
    explicit KisPopupSliderField(QWidget *parent = nullptr);
    ~KisPopupSliderField() override;

    void setRange(qreal minimum, qreal maximum, int decimals = 0);
    void setSuffix(const QString &suffix);

    qreal value() const;
    qreal minimum() const;
    qreal maximum() const;

    /// true while the value is being changed with the popup slider or by
    /// dragging the label, so callers don't overwrite it from the model
    bool isDragging() const;

    /// makes \p label a scrubby slider for this field
    void setScrubLabel(QLabel *label);

    /// height of the value box and chevron box
    void setFieldHeight(int height);
    /// width of the value box, without the chevron
    void setFieldWidth(int width);

    /// fields the classic editor shows without a slider (the brush Angle,
    /// for one) hide the chevron but keep typing and scrubbing
    void setChevronVisible(bool visible);
    bool isChevronVisible() const;

    /// the popup frame, for previews and tests
    QWidget *popup() const;

    /**
     * ImageStudio: the look every value field and dropdown in the panels
     * shares, as in the classic editor: a fill darker than the panel and a
     * thin border lighter than it (lighter on the top and left edges).
     * A divider is drawn at \p dividerX when it is 0 or more.
     */
    static QColor fieldFillColor(const QPalette &palette);
    static void paintFieldFrame(QPainter *painter, const QRect &rect, const QPalette &palette, int dividerX = -1);
    /// the small open chevron drawn on dropdowns
    static void paintChevron(QPainter *painter, const QPoint &center, const QColor &color);

public Q_SLOTS:
    void setValue(qreal value);
    void showPopup();
    void hidePopup();

Q_SIGNALS:
    /// emitted for every change made by the user and by setValue()
    void valueChanged(qreal value);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void changeEvent(QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private Q_SLOTS:
    void slotEditValueChanged(double value);
    void slotSliderMoved(int value);

private:
    void syncSlider();
    void updateIcons();
    void stepBy(qreal units);
    void setSliderFromGlobalX(int globalX);

    QDoubleSpinBox *m_edit {nullptr};
    QToolButton *m_arrow {nullptr};
    QFrame *m_popup {nullptr};
    QSlider *m_slider {nullptr};
    QPointer<QLabel> m_label;

    bool m_scrubbing {false};
    int m_scrubLastX {0};

    // press-and-drag from the chevron
    bool m_pressOpened {false};
    bool m_pressMoved {false};
    int m_pressX {0};

    qreal m_valueAtOpen {0.0};
};

/**
 * ImageStudio: a proxy style for a non-editable QComboBox that draws it as
 * a panel field (KisPopupSliderField::paintFieldFrame) with a small
 * chevron, the way the classic editor draws its Layers panel dropdowns.
 * Install with combo->setStyle(new KisPanelComboStyle(combo)); the combo
 * keeps its own list and item delegate.
 */
class KRITAUI_EXPORT KisPanelComboStyle : public QProxyStyle
{
public:
    explicit KisPanelComboStyle(QObject *parent);

    void drawComplexControl(ComplexControl control, const QStyleOptionComplex *option,
                            QPainter *painter, const QWidget *widget = nullptr) const override;
    QRect subControlRect(ComplexControl control, const QStyleOptionComplex *option,
                         SubControl subControl, const QWidget *widget = nullptr) const override;
};

#endif // KIS_POPUP_SLIDER_FIELD_H
