/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef POPUP_SLIDER_FIELD_H
#define POPUP_SLIDER_FIELD_H

#include <QPointer>
#include <QWidget>

class QDoubleSpinBox;
class QFrame;
class QLabel;
class QSlider;
class QToolButton;

/**
 * ImageStudio: a percentage field laid out like the classic editor's
 * Opacity and Fill fields: a small value box with its own arrow button
 * that opens a slider in a popup under the field. The field's caption
 * ("Opacity:") is a separate label; when set with setScrubLabel(),
 * dragging left or right on it changes the value.
 */
class PopupSliderField : public QWidget
{
    Q_OBJECT
public:
    explicit PopupSliderField(QWidget *parent = nullptr);
    ~PopupSliderField() override;

    void setRange(qreal minimum, qreal maximum, int decimals = 0);
    void setSuffix(const QString &suffix);

    qreal value() const;

    /// true while the value is being changed with the popup slider or by
    /// dragging the label, so callers don't overwrite it from the model
    bool isDragging() const;

    /// makes \p label a scrubby slider for this field
    void setScrubLabel(QLabel *label);

    /// height of the value box and arrow button
    void setFieldHeight(int height);

public Q_SLOTS:
    void setValue(qreal value);
    void showPopup();

Q_SIGNALS:
    void valueChanged(qreal value);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void changeEvent(QEvent *event) override;

private Q_SLOTS:
    void slotEditValueChanged(double value);
    void slotSliderMoved(int value);

private:
    void syncSlider();
    void updateIcons();

    QDoubleSpinBox *m_edit {nullptr};
    QToolButton *m_arrow {nullptr};
    QFrame *m_popup {nullptr};
    QSlider *m_slider {nullptr};
    QPointer<QLabel> m_label;

    bool m_scrubbing {false};
    int m_scrubStartX {0};
    qreal m_scrubStartValue {0.0};
};

#endif // POPUP_SLIDER_FIELD_H
