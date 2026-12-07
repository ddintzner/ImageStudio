/*
 * ImageStudio: Photoshop-style Color Balance settings.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef IS_COLOR_BALANCE_WIDGET_H
#define IS_COLOR_BALANCE_WIDGET_H

#include <kis_config_widget.h>

class QCheckBox;
class QRadioButton;
class QSlider;
class QSpinBox;

/**
 * PS layout: "Color Levels: [ ] [ ] [ ]" over three sliders
 * (Cyan-Red, Magenta-Green, Yellow-Blue), then Tone Balance radios
 * (Shadows / Midtones / Highlights) choosing which set the sliders edit,
 * and Preserve Luminosity. Keys are Krita's color balance keys.
 */
class IsColorBalanceWidget : public KisConfigWidget
{
    Q_OBJECT
public:
    explicit IsColorBalanceWidget(QWidget *parent);

    KisPropertiesConfigurationSP configuration() const override;
    void setConfiguration(const KisPropertiesConfigurationSP config) override;

private:
    void showTone(int tone);
    void store();

    int m_values[3][3] = {{0, 0, 0}, {0, 0, 0}, {0, 0, 0}}; // [tone][axis], tone 0 shadows 1 midtones 2 highlights
    int m_tone = 1;
    QSpinBox *m_boxes[3] = {nullptr, nullptr, nullptr};
    QSlider *m_sliders[3] = {nullptr, nullptr, nullptr};
    QRadioButton *m_tones[3] = {nullptr, nullptr, nullptr};
    QCheckBox *m_preserve = nullptr;
};

#endif
