/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef IS_PS_VALUE_FIELD_H
#define IS_PS_VALUE_FIELD_H

#include <QWidget>
#include "kritaui_export.h"

class QLabel;
class QDoubleSpinBox;
class QSlider;

/**
 * The number row used by Photoshop's filter dialogs:
 *
 *     Radius: [ 1.0 ] Pixels
 *     ----------^---------------
 *
 * a label, a plain number field (no arrows), a unit word, and a slider
 * under them. Large ranges use an exponent so small values stay easy to
 * reach, like PS's Radius sliders.
 */
class KRITAUI_EXPORT IsPsValueField : public QWidget
{
    Q_OBJECT
public:
    IsPsValueField(const QString &label, const QString &unit,
                   double min, double max, int decimals,
                   double exponent = 1.0, QWidget *parent = nullptr);

    double value() const;
    void setValue(double v);
    void setRange(double min, double max);

    //! width of the label column, to line several fields up
    void setLabelWidth(int w);
    QLabel *label() const;
    //! hide the slider (PS has none on a few fields, e.g. Offset)
    void setSliderVisible(bool visible);

Q_SIGNALS:
    void valueChanged(double value);

private:
    int toSlider(double v) const;
    double fromSlider(int s) const;

    QLabel *m_label;
    QDoubleSpinBox *m_spin;
    QLabel *m_unit;
    QSlider *m_slider;
    double m_min;
    double m_max;
    double m_exponent;
    bool m_syncing = false;
};

#endif
