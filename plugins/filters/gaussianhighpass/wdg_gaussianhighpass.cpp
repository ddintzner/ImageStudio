/*
 * This file is part of Krita
 *
 * SPDX-FileCopyrightText: 2019 Miguel Lopez <reptillia39@live.com>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "wdg_gaussianhighpass.h"
#include <QLayout>

#include <filter/kis_filter.h>
#include <filter/kis_filter_configuration.h>
#include <kis_processing_information.h>
#include <KisGlobalResourcesInterface.h>

#include "ui_wdggaussianhighpass.h"
#include <klocalizedstring.h>
#include <widgets/IsPsValueField.h>

KisWdgGaussianHighPass::KisWdgGaussianHighPass(QWidget * parent) : KisConfigWidget(parent)
{
    m_widget = new Ui_WdgGaussianHighPass();
    m_widget->setupUi(this);
    widget()->doubleblurAmount->setRange(0.0, 250.0, 2);
    widget()->doubleblurAmount->setSingleStep(1.00);
    connect(widget()->doubleblurAmount, SIGNAL(valueChanged(double)), SIGNAL(sigConfigurationItemChanged()));

    // ImageStudio: PS layout, Radius ___ Pixels with a slider under it
    widget()->textLabel1->hide();
    widget()->doubleblurAmount->hide();
    m_radius = new IsPsValueField(i18n("Radius:"), i18n("Pixels"), 0.1, 1000.0, 1, 3.0, this);
    m_radius->setValue(10.0);
    widget()->formLayout->addRow(m_radius);
    connect(m_radius, &IsPsValueField::valueChanged, this, &KisConfigWidget::sigConfigurationItemChanged);
}

KisWdgGaussianHighPass::~KisWdgGaussianHighPass()
{
    delete m_widget;
}

void KisWdgGaussianHighPass::setConfiguration(const KisPropertiesConfigurationSP config)
{
    QVariant value;
    widget()->doubleblurAmount->setValue((config->getProperty("blurAmount", value)) ? value.toDouble() : 1.0);
    m_radius->setValue((config->getProperty("blurAmount", value)) ? value.toDouble() : 10.0);
}

KisPropertiesConfigurationSP KisWdgGaussianHighPass::configuration() const
{
    KisFilterConfigurationSP config = new KisFilterConfiguration("gaussianhighpass", 1, KisGlobalResourcesInterface::instance());
    config->setProperty("blurAmount", m_radius->value());
    return config;
}


