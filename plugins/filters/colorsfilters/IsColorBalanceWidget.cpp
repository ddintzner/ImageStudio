/*
 * ImageStudio: Photoshop-style Color Balance settings.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "IsColorBalanceWidget.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QRadioButton>
#include <QSlider>
#include <QSpinBox>
#include <QVBoxLayout>

#include <klocalizedstring.h>

#include <KisGlobalResourcesInterface.h>
#include <filter/kis_color_transformation_configuration.h>
#include "kis_color_balance_filter.h"
#include <kis_signals_blocker.h>

namespace {
const char *const kTones[3] = {"shadows", "midtones", "highlights"};
const char *const kAxes[3] = {"cyan_red", "magenta_green", "yellow_blue"};
}

IsColorBalanceWidget::IsColorBalanceWidget(QWidget *parent)
    : KisConfigWidget(parent)
{
    QVBoxLayout *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(10);

    QGroupBox *balance = new QGroupBox(i18n("Color Balance"), this);
    QGridLayout *g = new QGridLayout(balance);
    g->setHorizontalSpacing(10);
    g->setVerticalSpacing(8);
    QHBoxLayout *levels = new QHBoxLayout();
    levels->setSpacing(6);
    levels->addWidget(new QLabel(i18n("Color Levels:"), balance));
    for (int i = 0; i < 3; ++i) {
        m_boxes[i] = new QSpinBox(balance);
        m_boxes[i]->setRange(-100, 100);
        m_boxes[i]->setButtonSymbols(QAbstractSpinBox::NoButtons);
        m_boxes[i]->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        m_boxes[i]->setFixedWidth(48);
        m_boxes[i]->setKeyboardTracking(false);
        levels->addWidget(m_boxes[i]);
    }
    levels->addStretch(1);
    g->addLayout(levels, 0, 0, 1, 3);

    const QString left[3] = {i18n("Cyan"), i18n("Magenta"), i18n("Yellow")};
    const QString right[3] = {i18n("Red"), i18n("Green"), i18n("Blue")};
    for (int i = 0; i < 3; ++i) {
        QLabel *l = new QLabel(left[i], balance);
        l->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        m_sliders[i] = new QSlider(Qt::Horizontal, balance);
        m_sliders[i]->setRange(-100, 100);
        m_sliders[i]->setMinimumWidth(220);
        g->addWidget(l, i + 1, 0);
        g->addWidget(m_sliders[i], i + 1, 1);
        g->addWidget(new QLabel(right[i], balance), i + 1, 2);

        connect(m_sliders[i], &QSlider::valueChanged, this, [this, i](int val) {
            KisSignalsBlocker b(m_boxes[i]);
            m_boxes[i]->setValue(val);
            m_values[m_tone][i] = val;
            Q_EMIT sigConfigurationItemChanged();
        });
        connect(m_boxes[i], QOverload<int>::of(&QSpinBox::valueChanged), this, [this, i](int val) {
            KisSignalsBlocker b(m_sliders[i]);
            m_sliders[i]->setValue(val);
            m_values[m_tone][i] = val;
            Q_EMIT sigConfigurationItemChanged();
        });
    }
    v->addWidget(balance);

    QGroupBox *tone = new QGroupBox(i18n("Tone Balance"), this);
    QVBoxLayout *tv = new QVBoxLayout(tone);
    QHBoxLayout *radios = new QHBoxLayout();
    QButtonGroup *grp = new QButtonGroup(this);
    const QString toneNames[3] = {i18n("Shadows"), i18n("Midtones"), i18n("Highlights")};
    for (int i = 0; i < 3; ++i) {
        m_tones[i] = new QRadioButton(toneNames[i], tone);
        grp->addButton(m_tones[i], i);
        radios->addWidget(m_tones[i]);
    }
    radios->addStretch(1);
    tv->addLayout(radios);
    m_preserve = new QCheckBox(i18n("Preserve Luminosity"), tone);
    m_preserve->setChecked(true);
    tv->addWidget(m_preserve);
    v->addWidget(tone);
    v->addStretch(1);

    m_tones[1]->setChecked(true);
    connect(grp, &QButtonGroup::idClicked, this, [this](int id) { showTone(id); });
    connect(m_preserve, SIGNAL(toggled(bool)), SIGNAL(sigConfigurationItemChanged()));
    showTone(1);
}

void IsColorBalanceWidget::showTone(int tone)
{
    m_tone = qBound(0, tone, 2);
    for (int i = 0; i < 3; ++i) {
        KisSignalsBlocker b(m_sliders[i], m_boxes[i]);
        m_sliders[i]->setValue(m_values[m_tone][i]);
        m_boxes[i]->setValue(m_values[m_tone][i]);
    }
    KisSignalsBlocker b(m_tones[m_tone]);
    m_tones[m_tone]->setChecked(true);
}

KisPropertiesConfigurationSP IsColorBalanceWidget::configuration() const
{
    KisColorTransformationConfigurationSP c = new KisColorTransformationConfiguration(KisColorBalanceFilter::id().id(), 0, KisGlobalResourcesInterface::instance());
    for (int t = 0; t < 3; ++t) {
        for (int a = 0; a < 3; ++a) {
            c->setProperty(QString("%1_%2").arg(kAxes[a]).arg(kTones[t]), m_values[t][a]);
        }
    }
    c->setProperty("preserve_luminosity", m_preserve->isChecked());
    return c;
}

void IsColorBalanceWidget::setConfiguration(const KisPropertiesConfigurationSP config)
{
    if (!config) return;
    for (int t = 0; t < 3; ++t) {
        for (int a = 0; a < 3; ++a) {
            m_values[t][a] = config->getInt(QString("%1_%2").arg(kAxes[a]).arg(kTones[t]), 0);
        }
    }
    {
        KisSignalsBlocker b(m_preserve);
        m_preserve->setChecked(config->getBool("preserve_luminosity", true));
    }
    showTone(m_tone);
}
