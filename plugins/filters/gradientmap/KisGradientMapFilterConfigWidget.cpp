/*
 * This file is part of the KDE project
 *
 * SPDX-FileCopyrightText: 2016 Spencer Brown <sbrown655@gmail.com>
 * SPDX-FileCopyrightText: 2020 Deif Lou <ginoba@gmail.com>
 * 
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <filter/kis_filter_configuration.h>
#include <KisGlobalResourcesInterface.h>
#include <KisViewManager.h>
#include "kis_canvas_resource_provider.h"
#include <kis_signals_blocker.h>

#include "KisGradientMapFilterConfigWidget.h"
#include <QCheckBox>
#include <QGroupBox>
#include <QVBoxLayout>
#include <QGridLayout>
#include <klocalizedstring.h>
#include <kis_signals_blocker.h>
#include "KisGradientMapFilterConfiguration.h"


KisGradientMapFilterConfigWidget::KisGradientMapFilterConfigWidget(QWidget *parent, Qt::WindowFlags f)
    : KisConfigWidget(parent, f)
{
    m_ui.setupUi(this);

    m_gradientChangedCompressor = new KisSignalCompressor(50, KisSignalCompressor::FIRST_ACTIVE);
    
    m_ui.widgetGradientEditor->setContentsMargins(10, 10, 10, 10);
    m_ui.widgetGradientEditor->loadUISettings();
    
    connect(m_ui.widgetGradientEditor, SIGNAL(sigGradientChanged()), m_gradientChangedCompressor, SLOT(start()));
    connect(m_gradientChangedCompressor, SIGNAL(timeout()), this, SIGNAL(sigConfigurationItemChanged()));
    connect(m_ui.comboBoxColorMode, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &KisConfigWidget::sigConfigurationItemChanged);
    connect(m_ui.widgetDither, SIGNAL(sigConfigurationItemChanged()), this, SIGNAL(sigConfigurationItemChanged()));

    // ImageStudio: Photoshop's Gradient Map - "Gradient Used for Grayscale
    // Mapping" (compact gradient bar with the preset list in a pop-up), then
    // "Gradient Options": Dither, Reverse. Krita's Color Mode tab is hidden.
    m_ui.tabWidget->hide();
    QGroupBox *gradientBox = new QGroupBox(i18n("Gradient Used for Grayscale Mapping"), this);
    QVBoxLayout *gv = new QVBoxLayout(gradientBox);
    m_ui.widgetGradientEditor->setParent(gradientBox);
    m_ui.widgetGradientEditor->setContentsMargins(0, 0, 0, 0);
    m_ui.widgetGradientEditor->setCompactMode(true);
    m_ui.widgetGradientEditor->setUseGradientPresetChooserPopUp(true);
    m_ui.widgetGradientEditor->setConvertGradientButtonVisible(false);
    m_ui.widgetGradientEditor->setUpdateGradientButtonVisible(false);
    gv->addWidget(m_ui.widgetGradientEditor);
    QGroupBox *optionsBox = new QGroupBox(i18n("Gradient Options"), this);
    QVBoxLayout *ov = new QVBoxLayout(optionsBox);
    m_dither = new QCheckBox(i18n("Dither"), optionsBox);
    m_reverse = new QCheckBox(i18n("Reverse"), optionsBox);
    ov->addWidget(m_dither);
    ov->addWidget(m_reverse);
    if (QGridLayout *top = qobject_cast<QGridLayout *>(layout())) {
        const int row = top->rowCount();
        top->addWidget(gradientBox, row, 0, 1, -1);
        top->addWidget(optionsBox, row + 1, 0, 1, -1);
        top->setRowStretch(row + 2, 1);
    }
    connect(m_dither, &QCheckBox::toggled, this, [this](bool on) {
        m_ui.comboBoxColorMode->setCurrentIndex(on ? KisGradientMapFilterConfiguration::ColorMode_Dither
                                                   : KisGradientMapFilterConfiguration::ColorMode_Blend);
    });
    connect(m_reverse, SIGNAL(toggled(bool)), this, SIGNAL(sigConfigurationItemChanged()));
}

KisGradientMapFilterConfigWidget::~KisGradientMapFilterConfigWidget()
{
    m_ui.widgetGradientEditor->saveUISettings();
}

KisPropertiesConfigurationSP KisGradientMapFilterConfigWidget::configuration() const
{
    KisGradientMapFilterConfiguration *config = new KisGradientMapFilterConfiguration(KisGlobalResourcesInterface::instance());
    
    KoAbstractGradientSP gradient = m_ui.widgetGradientEditor->gradient();

    KIS_SAFE_ASSERT_RECOVER_NOOP(canvasResourcesInterface());
    if (gradient && canvasResourcesInterface()) {
        gradient->bakeVariableColors(canvasResourcesInterface());
    }
    config->setGradient(gradient);

    config->setColorMode(m_ui.comboBoxColorMode->currentIndex());
    m_ui.widgetDither->configuration(*config, "dither/");
    config->setProperty("is_reverse", m_reverse && m_reverse->isChecked());

    return config;
}

void KisGradientMapFilterConfigWidget::setConfiguration(const KisPropertiesConfigurationSP config)
{
    const KisGradientMapFilterConfiguration *filterConfig =
        dynamic_cast<const KisGradientMapFilterConfiguration*>(config.data());
    Q_ASSERT(filterConfig);

    {
        KisSignalsBlocker signalsBlocker(this);

        KoAbstractGradientSP fallbackGradient = nullptr;

        KIS_SAFE_ASSERT_RECOVER_NOOP(canvasResourcesInterface());
        if (canvasResourcesInterface()) {
            KoAbstractGradientSP currentGradient =
                    canvasResourcesInterface()->resource(KoCanvasResource::CurrentGradient).value<KoAbstractGradientSP>();
            if (currentGradient) {
                fallbackGradient = currentGradient->clone().dynamicCast<KoAbstractGradient>();
            }
        }
        KisSignalsBlocker b(m_ui.widgetGradientEditor);
        m_ui.widgetGradientEditor->setGradient(filterConfig->gradient(fallbackGradient));
        m_ui.comboBoxColorMode->setCurrentIndex(filterConfig->colorMode());
        m_ui.widgetDither->setConfiguration(*filterConfig, "dither/");
        KisSignalsBlocker b2(m_dither, m_reverse);
        m_dither->setChecked(filterConfig->colorMode() == KisGradientMapFilterConfiguration::ColorMode_Dither);
        m_reverse->setChecked(filterConfig->getBool("is_reverse", false));
    }

    Q_EMIT sigConfigurationItemChanged();
}

void KisGradientMapFilterConfigWidget::setView(KisViewManager *view)
{
    KoCanvasResourcesInterfaceSP canvasResources = view ? view->canvasResourceProvider()->resourceManager()->canvasResourcesInterface() : nullptr;
    setCanvasResourcesInterface(canvasResources);
}

void KisGradientMapFilterConfigWidget::setCanvasResourcesInterface(KoCanvasResourcesInterfaceSP canvasResourcesInterface)
{
    m_ui.widgetGradientEditor->setCanvasResourcesInterface(canvasResourcesInterface);
    KisConfigWidget::setCanvasResourcesInterface(canvasResourcesInterface);
}
