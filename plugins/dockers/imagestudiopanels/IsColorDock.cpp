/*
 * ImageStudio: dock for the Photoshop-style Color panel.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "IsColorDock.h"

#include <QMenu>
#include <QVariant>

#include <kconfiggroup.h>
#include <klocalizedstring.h>
#include <ksharedconfig.h>

#include <KisViewManager.h>
#include <KisDlgInternalColorSelector.h>
#include <KoColor.h>
#include <kis_canvas_resource_provider.h>
#include <kis_display_color_converter.h>
#include <KisLayerMaskEditing.h>

#include "IsColorPanel.h"
#include "IsPanelCommon.h"

IsColorDock::IsColorDock()
    : QDockWidget(i18n("Color"))
{
    setObjectName("ImageStudioColorDocker");
    setWindowIcon(IsPanel::icon("colorchips", this));
    m_panel = new IsColorPanel(this);
    setWidget(m_panel);
    // The tab strip's menu button shows the panel menu.
    QObject *panelMenu = m_panel->panelMenu();
    setProperty("imagestudioPanelMenu", QVariant::fromValue<QObject *>(panelMenu));

    KConfigGroup cfg = KSharedConfig::openConfig()->group("ImageStudioColorPanel");
    m_panel->setView(cfg.readEntry("view", int(IsColorPanel::HueCube)));
    m_panel->setRamp(cfg.readEntry("ramp", int(IsColorPanel::RGBSpectrum)));
    m_panel->setWebSafeRamp(cfg.readEntry("webSafeRamp", false));

    connect(m_panel, &IsColorPanel::foregroundChanged, this, &IsColorDock::slotFgFromPanel);
    connect(m_panel, &IsColorPanel::backgroundChanged, this, &IsColorDock::slotBgFromPanel);
    connect(m_panel, &IsColorPanel::pickerRequested, this, &IsColorDock::slotOpenPicker);
    connect(m_panel, &IsColorPanel::settingsChanged, this, &IsColorDock::slotSaveSettings);
}

void IsColorDock::slotSaveSettings()
{
    if (m_maskView) return;
    KConfigGroup cfg = KSharedConfig::openConfig()->group("ImageStudioColorPanel");
    cfg.writeEntry("view", int(m_panel->view()));
    cfg.writeEntry("ramp", int(m_panel->ramp()));
    cfg.writeEntry("webSafeRamp", m_panel->webSafeRamp());
}

void IsColorDock::setViewManager(KisViewManager *kisview)
{
    m_view = kisview;
    KisCanvasResourceProvider *res = m_view->canvasResourceProvider();
    connect(res, &KisCanvasResourceProvider::sigFGColorChanged, this, &IsColorDock::slotFgFromCanvas);
    connect(res, &KisCanvasResourceProvider::sigBGColorChanged, this, &IsColorDock::slotBgFromCanvas);
    slotFgFromCanvas(res->fgColor());
    slotBgFromCanvas(res->bgColor());
    if (KisLayerMaskEditing::GreySwatches *grey = m_view->greySwatches()) {
        connect(grey, &KisLayerMaskEditing::GreySwatches::sigActiveChanged, this, &IsColorDock::slotMaskTargeted);
        slotMaskTargeted(grey->active());
    }
}

void IsColorDock::slotMaskTargeted(bool on)
{
    if (on == m_maskView) return;
    if (on) {
        m_viewBeforeMask = int(m_panel->view());
        m_maskView = true;
        m_panel->setView(IsColorPanel::GraySlider);
    } else {
        m_panel->setView(m_viewBeforeMask);
        m_maskView = false;
    }
}

void IsColorDock::setCanvas(KoCanvasBase *canvas)
{
    setEnabled(canvas != nullptr);
    m_canvas = qobject_cast<KisCanvas2 *>(canvas);
    if (m_view) {
        // Colors shown through the new canvas's display profile.
        slotFgFromCanvas(m_view->canvasResourceProvider()->fgColor());
        slotBgFromCanvas(m_view->canvasResourceProvider()->bgColor());
    }
}

void IsColorDock::unsetCanvas()
{
    m_canvas = nullptr;
    setEnabled(false);
}

QColor IsColorDock::toQColor(const KoColor &c) const
{
    if (m_canvas) return m_canvas->displayColorConverter()->toQColor(c);
    return c.toQColor();
}

KoColor IsColorDock::fromQColor(const QColor &c) const
{
    if (m_canvas) return m_canvas->displayColorConverter()->approximateFromRenderedQColor(c);
    KoColor k;
    k.fromQColor(c);
    return k;
}

void IsColorDock::slotFgFromCanvas(const KoColor &c)
{
    if (m_updating) return;
    m_updating = true;
    m_panel->setForeground(toQColor(c));
    m_updating = false;
}

void IsColorDock::slotBgFromCanvas(const KoColor &c)
{
    if (m_updating) return;
    m_updating = true;
    m_panel->setBackground(toQColor(c));
    m_updating = false;
}

void IsColorDock::slotFgFromPanel(const QColor &c)
{
    if (m_updating || !m_view) return;
    m_updating = true;
    m_view->canvasResourceProvider()->slotSetFGColor(fromQColor(c));
    m_updating = false;
}

void IsColorDock::slotBgFromPanel(const QColor &c)
{
    if (m_updating || !m_view) return;
    m_updating = true;
    m_view->canvasResourceProvider()->slotSetBGColor(fromQColor(c));
    m_updating = false;
}

void IsColorDock::slotOpenPicker(bool background)
{
    if (!m_view) return;
    KisCanvasResourceProvider *res = m_view->canvasResourceProvider();
    const KoColor current = background ? res->bgColor() : res->fgColor();
    KisDlgInternalColorSelector::Config config;
    config.modal = true;
    const KoColorDisplayRendererInterface *renderer = m_canvas
        ? m_canvas->displayColorConverter()->displayRendererInterface()
        : KoDumbColorDisplayRenderer::instance();
    KisDlgInternalColorSelector dialog(this, current, config,
        background ? i18n("Color Picker (Background Color)") : i18n("Color Picker (Foreground Color)"), renderer);
    if (dialog.exec() == QDialog::Accepted) {
        const KoColor chosen = dialog.getCurrentColor();
        if (background) res->slotSetBGColor(chosen);
        else res->slotSetFGColor(chosen);
    }
}
