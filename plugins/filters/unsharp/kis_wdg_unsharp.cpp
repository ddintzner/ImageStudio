/*
 * This file is part of Krita
 *
 * SPDX-FileCopyrightText: 2006 Cyrille Berger <cberger@cberger.net>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "kis_wdg_unsharp.h"
#include <QLayout>

#include <filter/kis_filter.h>
#include <filter/kis_filter_configuration.h>
#include <kis_processing_information.h>
#include <KisGlobalResourcesInterface.h>

#include "ui_wdgunsharp.h"
#include <klocalizedstring.h>
#include <widgets/IsPsValueField.h>

KisWdgUnsharp::KisWdgUnsharp(QWidget * parent) : KisConfigWidget(parent)
{
    m_widget = new Ui_WdgUnsharp();
    m_widget->setupUi(this);

    widget()->doubleHalfSize->setRange(0.0, 99.99, 2);
    widget()->doubleHalfSize->setSingleStep(1.0);
    widget()->doubleAmount->setRange(0.0, 99.99, 2);
    widget()->doubleAmount->setSingleStep(0.2);

    connect(widget()->doubleHalfSize, SIGNAL(valueChanged(double)), SIGNAL(sigConfigurationItemChanged()));
    connect(widget()->doubleAmount, SIGNAL(valueChanged(double)), SIGNAL(sigConfigurationItemChanged()));
    connect(widget()->intThreshold, SIGNAL(valueChanged(int)), SIGNAL(sigConfigurationItemChanged()));
    connect(widget()->chkLightnessOnly, SIGNAL(stateChanged(int)), SIGNAL(sigConfigurationItemChanged()));

    // ImageStudio: PS layout. Amount %, Radius Pixels, Threshold levels,
    // each with a slider under it; sharpening works on every channel.
    Q_FOREACH (QWidget *w, findChildren<QWidget *>(Qt::FindDirectChildrenOnly)) w->hide();
    m_amount = new IsPsValueField(i18n("Amount:"), i18n("%"), 1, 500, 0, 1.0, this);
    m_radius = new IsPsValueField(i18n("Radius:"), i18n("Pixels"), 0.1, 1000.0, 1, 3.0, this);
    m_threshold = new IsPsValueField(i18n("Threshold:"), i18n("levels"), 0, 255, 0, 1.0, this);
    for (IsPsValueField *f : {m_amount, m_radius, m_threshold}) {
        f->setLabelWidth(64);
        widget()->formLayout->addRow(f);
        connect(f, &IsPsValueField::valueChanged, this, &KisConfigWidget::sigConfigurationItemChanged);
    }
}

KisWdgUnsharp::~KisWdgUnsharp()
{
    delete m_widget;
}

void KisWdgUnsharp::setConfiguration(const KisPropertiesConfigurationSP config)
{
    QVariant value;
    widget()->doubleHalfSize->setValue((config->getProperty("halfSize", value)) ? value.toDouble() : 1.0);
    widget()->doubleAmount->setValue((config->getProperty("amount", value)) ? value.toDouble() : 0.0);
    widget()->intThreshold->setValue((config->getProperty("threshold", value)) ? value.toUInt() : 2);
    widget()->chkLightnessOnly->setChecked((config->getProperty("lightnessOnly", value)) ? value.toBool() : true);
    m_amount->setValue(((config->getProperty("amount", value)) ? value.toDouble() : 0.5) * 100.0);
    m_radius->setValue((config->getProperty("halfSize", value)) ? value.toDouble() : 1.0);
    m_threshold->setValue((config->getProperty("threshold", value)) ? value.toUInt() : 0);
}

KisPropertiesConfigurationSP KisWdgUnsharp::configuration() const
{
    KisFilterConfigurationSP config = new KisFilterConfiguration("unsharp", 1, KisGlobalResourcesInterface::instance());
    config->setProperty("halfSize", m_radius->value());
    config->setProperty("amount", m_amount->value() / 100.0);
    config->setProperty("threshold", int(m_threshold->value()));
    config->setProperty("lightnessOnly", false);  // PS sharpens each channel
    return config;
}


