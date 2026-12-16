/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "BrushSettingsDock.h"

#include <QBuffer>
#include <QInputDialog>
#include <QMenu>
#include <kis_paintop_box.h>
#include <KisViewManager.h>
#include <QVBoxLayout>
#include <QWidgetAction>

#include <klocalizedstring.h>

#include <KoCanvasBase.h>
#include <KoPattern.h>
#include <KoToolManager.h>
#include <KoToolBase.h>
#include <KisGlobalResourcesInterface.h>
#include <KisResourceTypes.h>
#include <KisResourceUserOperations.h>
#include <KisViewManager.h>
#include <KisMainWindow.h>
#include <kis_canvas2.h>
#include <kis_action.h>
#include <kis_action_manager.h>
#include <kis_brush.h>
#include <kis_canvas_resource_provider.h>
#include <kis_config.h>
#include <kis_signal_compressor.h>
#include <kis_smoothing_options.h>
#include <brushengine/kis_paintop_settings.h>
#include <brushengine/KisPaintOpPresetUpdateProxy.h>
#include <widgets/kis_pattern_chooser.h>
#include <widgets/kis_preset_live_preview_view.h>

#include "BrushSettingsPanel.h"
#include "BrushesDock.h"

namespace M = KisBrushSettingsModel;

namespace
{

const QString PixelEngine = "paintbrush";

QString brushTypeForFilename(const QString &filename)
{
    const QString lower = filename.toLower();
    if (lower.endsWith(".png")) return "png_brush";
    if (lower.endsWith(".svg")) return "svg_brush";
    if (lower.endsWith(".gbr") || lower.endsWith(".gih")) return "gbr_brush";
    return "abr_brush";
}

KisBrushSP findBrush(const QString &sampleId)
{
    QString md5;
    QString filename;
    if (!M::parseResourceId(sampleId, &md5, &filename)) return KisBrushSP();
    auto source = KisGlobalResourcesInterface::instance()->source<KisBrush>(ResourceType::Brushes);
    return source.bestMatch(md5, filename, QString());
}

KoPatternSP findPattern(const QString &patternId, const QString &name)
{
    QString md5;
    QString filename;
    if (!M::parseResourceId(patternId, &md5, &filename)) return KoPatternSP();
    auto source = KisGlobalResourcesInterface::instance()->source<KoPattern>(ResourceType::Patterns);
    return source.bestMatch(md5, filename, name);
}

}

BrushSettingsDock::BrushSettingsDock()
    : QDockWidget(i18n("Brush Settings"))
{
    m_panel = new BrushSettingsPanel(this);
    setWidget(m_panel);

    m_preview = new KisPresetLivePreviewView(m_panel);
    m_preview->setMinimumHeight(64);
    m_panel->previewLayout()->addWidget(m_preview);

    m_panel->setTipSizeLookup([](const QString &sampleId) {
        const KisBrushSP brush = findBrush(sampleId);
        return brush ? qreal(qMax(brush->width(), brush->height())) : 0.0;
    });
    m_panel->setPatternImageLookup([](const QString &patternId) {
        const KoPatternSP pattern = findPattern(patternId, QString());
        return pattern ? pattern->pattern().scaled(48, 48, Qt::KeepAspectRatio, Qt::SmoothTransformation) : QImage();
    });

    m_applyCompressor = new KisSignalCompressor(40, KisSignalCompressor::FIRST_ACTIVE, this);
    connect(m_applyCompressor, SIGNAL(timeout()), this, SLOT(slotApplyModel()));

    connect(m_panel, &BrushSettingsPanel::modelEdited, this, &BrushSettingsDock::slotModelEdited);
    connect(m_panel, &BrushSettingsPanel::brushesButtonClicked, this, &BrushSettingsDock::slotBrushesButtonClicked);
    connect(m_panel, &BrushSettingsPanel::newBrushRequested, this, &BrushSettingsDock::slotNewBrush);
    connect(m_panel, &BrushSettingsPanel::patternButtonClicked, this, &BrushSettingsDock::slotPickPattern);
    connect(m_panel, &BrushSettingsPanel::smoothingToggled, this, &BrushSettingsDock::slotSmoothingToggled);

    m_panel->setAvailable(false, i18n("Open an image to edit the brush."));

    // the panel menu, as in the classic editor's Brush Settings panel
    QMenu *menu = new QMenu(this);
    menu->addAction(i18n("Clear Brush Controls"), this, [this]() {
        if (!m_hasModel) return;
        QVariantMap model = m_panel->model();
        for (int s = M::ShapeDynamics; s <= M::BuildUp; s++) {
            const QString key = M::sectionKey(M::Section(s));
            if (!key.isEmpty()) model[key] = false;
        }
        m_panel->setModel(model);
        applyModel(model);
    });
    menu->addAction(i18n("Reset All Locked Settings"), this, [this]() { m_panel->unlockAllSections(); });
    menu->addAction(i18n("Copy Texture To Other Tools"), this, [this]() {
        if (!m_viewManager || !m_viewManager->paintOpBox()) return;
        const int count = m_viewManager->paintOpBox()->copyTextureToOtherTools();
        m_viewManager->showFloatingMessage(count > 0 ? i18np("Texture copied to 1 other tool", "Texture copied to %1 other tools", count)
                                                     : i18n("No other painting tool has its own brush yet"), QIcon());
    });
    menu->addSeparator();
    menu->addAction(i18n("New Brush Preset..."), this, &BrushSettingsDock::slotNewBrush);
    setProperty("imagestudioPanelMenu", QVariant::fromValue<QObject *>(menu));
}

BrushSettingsDock::~BrushSettingsDock()
{
    disconnect(m_presetConnection);
}

void BrushSettingsDock::setViewManager(KisViewManager *viewManager)
{
    m_viewManager = viewManager;
    if (!viewManager) return;

    // Window > Brush Settings, and F5 in the shortcut scheme
    m_toggleAction = viewManager->actionManager()->createAction("toggle_brush_settings");
    m_toggleAction->setCheckable(true);
    m_toggleAction->setChecked(isVisible());
    connect(m_toggleAction, &QAction::toggled, this, [this](bool on) {
        // opens with the Brushes panel as its neighbouring tab
        showBrushPanel(this, on);
    });
    connect(toggleViewAction(), &QAction::triggered, this, [this](bool on) {
        if (on) showBrushPanel(this, true);
    });
    connect(this, &QDockWidget::visibilityChanged, m_toggleAction, [this](bool) {
        const QSignalBlocker blocker(m_toggleAction);
        m_toggleAction->setChecked(!isHidden());
    });

    KisCanvasResourceProvider *provider = viewManager->canvasResourceProvider();
    m_preview->setup(provider->resourceManager());
    connect(provider, &KisCanvasResourceProvider::sigPaintOpPresetChanged,
            this, &BrushSettingsDock::slotPresetChanged);

    slotPresetChanged(provider->currentPreset());
}

void BrushSettingsDock::setCanvas(KoCanvasBase *canvas)
{
    setEnabled(canvas != nullptr);
}

void BrushSettingsDock::unsetCanvas()
{
    setEnabled(false);
}

KisAbrPresetTranslator::TipResolver BrushSettingsDock::tipResolver() const
{
    return [](const QString &sampleId) {
        KisAbrPresetTranslator::TipInfo info;
        const KisBrushSP brush = findBrush(sampleId);
        if (!brush) return info;
        info.valid = true;
        info.filename = brush->filename();
        info.md5sum = brush->md5Sum();
        info.brushType = brushTypeForFilename(info.filename);
        info.size = QSize(brush->width(), brush->height());
        info.image = brush->brushTipImage();
        return info;
    };
}

KisAbrPresetTranslator::PatternResolver BrushSettingsDock::patternResolver() const
{
    return [](const QString &patternId, const QString &name) {
        KisAbrPresetTranslator::PatternInfo info;
        const KoPatternSP pattern = findPattern(patternId, name);
        if (!pattern) return info;

        QBuffer buffer(&info.data);
        buffer.open(QIODevice::WriteOnly);
        if (!pattern->saveToDevice(&buffer)) return info;

        info.valid = true;
        info.name = pattern->name();
        info.filename = pattern->filename();
        info.md5sum = pattern->md5Sum();
        return info;
    };
}

KisBrushSettingsModel::TipLookup BrushSettingsDock::tipLookup() const
{
    const KisAbrPresetTranslator::TipResolver resolver = tipResolver();
    return [resolver](const QString &md5sum, const QString &filename) {
        return resolver(M::resourceId(md5sum, filename));
    };
}

void BrushSettingsDock::slotPresetChanged(KisPaintOpPresetSP preset)
{
    if (preset == m_preset) return;

    // a change still waiting belongs to the old preset
    if (m_applyCompressor->isActive()) {
        m_applyCompressor->stop();
        slotApplyModel();
    }

    disconnect(m_presetConnection);
    m_preset = preset;
    m_appliedProperties.clear();

    if (m_preset && m_preset->updateProxy()) {
        m_presetConnection = connect(m_preset->updateProxy(), &KisPaintOpPresetUpdateProxy::sigSettingsChanged,
                                     this, &BrushSettingsDock::slotPresetSettingsChanged);
    }

    loadPreset(true);
}

void BrushSettingsDock::slotPresetSettingsChanged()
{
    if (m_applying || !m_preset || !m_preset->settings()) return;

    // the notification of our own change arrives later: nothing to reload
    // while the preset still has what the panel wrote
    if (!m_appliedProperties.isEmpty()) {
        const KisPaintOpSettingsSP settings = m_preset->settings();
        bool unchanged = true;
        for (auto it = m_appliedProperties.constBegin(); it != m_appliedProperties.constEnd() && unchanged; ++it) {
            unchanged = settings->hasProperty(it.key()) &&
                        M::sameValue(it.value(), settings->getProperty(it.key()).toString());
        }
        if (unchanged) return;
    }

    loadPreset(false);
}

void BrushSettingsDock::loadPreset(bool keepLockedSections)
{
    if (!m_preset || !m_preset->settings()) {
        m_panel->setAvailable(false, i18n("Pick a brush to edit its settings."));
        m_hasModel = false;
        Q_EMIT tipChanged();
        return;
    }

    if (m_preset->paintOp().id() != PixelEngine) {
        m_panel->setAvailable(false, i18n("The Brush Settings panel works with brushes of the pixel brush engine. "
                                          "\"%1\" uses the %2 engine; edit it in the brush editor.",
                                          m_preset->name(), m_preset->paintOp().name()));
        m_hasModel = false;
        Q_EMIT tipChanged();
        return;
    }

    const KisPaintOpSettingsSP settings = m_preset->settings();
    auto getter = [settings](const QString &key) {
        return settings->hasProperty(key) ? settings->getProperty(key) : QVariant();
    };

    QVariantMap model = M::modelForPreset(getter, tipResolver(), patternResolver(), tipLookup());
    bool changed = false;

    if (keepLockedSections && m_hasModel) {
        // locked sections keep their settings when another brush is picked
        for (int s = 0; s < M::SectionCount; s++) {
            const M::Section section = M::Section(s);
            if (!m_panel->isSectionLocked(section)) continue;
            Q_FOREACH (const QString &key, M::sectionKeys(section)) {
                if (m_model.contains(key)) {
                    model[key] = m_model.value(key);
                    changed = true;
                }
            }
        }

        // Protect Texture: the texture of the last brush stays
        if (m_model.value("protectTexture").toBool() && m_model.value("useTexture").toBool() &&
            model.value("useTexture").toBool()) {
            model["Txtr"] = m_model.value("Txtr");
            model["textureScale"] = m_model.value("textureScale");
            model["protectTexture"] = true;
            changed = true;
        }
    }

    m_model = model;
    m_hasModel = true;
    m_panel->setAvailable(true);
    m_panel->setModel(model);

    if (changed) {
        applyModel(model);
    }

    m_preview->setCurrentPreset(m_preset);
    m_preview->requestUpdateStroke();
    Q_EMIT tipChanged();
}

void BrushSettingsDock::slotModelEdited(const QVariantMap &model)
{
    m_pendingModel = model;
    m_applyCompressor->start();
}

void BrushSettingsDock::slotApplyModel()
{
    if (m_pendingModel.isEmpty()) return;
    const QVariantMap model = m_pendingModel;
    m_pendingModel.clear();
    applyModel(model);
}

void BrushSettingsDock::applyModel(const QVariantMap &model)
{
    if (!m_preset || !m_preset->settings() || m_preset->paintOp().id() != PixelEngine) return;

    const KisAbrPresetTranslator::Result result = M::toProperties(model, tipResolver(), patternResolver());
    if (!result.valid) return;

    m_applying = true;
    {
        KisPaintOpPreset::UpdatedPostponer postponer(m_preset);
        KisPaintOpSettingsSP settings = m_preset->settings();
        for (auto it = result.properties.constBegin(); it != result.properties.constEnd(); ++it) {
            settings->setProperty(it.key(), it.value());
        }
    }
    m_applying = false;

    m_appliedProperties = result.properties;
    m_model = model;
    m_preview->setCurrentPreset(m_preset);
    m_preview->requestUpdateStroke();
}

QVariantMap BrushSettingsDock::currentTip() const
{
    if (!m_hasModel) return QVariantMap();
    const QVariantMap model = m_pendingModel.isEmpty() ? m_model : m_pendingModel;
    return model.value("Brsh").toMap();
}

void BrushSettingsDock::setTipValue(const QString &key, qreal value)
{
    if (!m_hasModel) return;
    QVariantMap model = m_pendingModel.isEmpty() ? m_model : m_pendingModel;
    QVariantMap tip = model.value("Brsh").toMap();
    if (!tip.contains(key) && key != QLatin1String("Hrdn")) return;
    if (key == QLatin1String("Hrdn") && tip.value("_class").toString() != QLatin1String("computedBrush")) return;
    tip[key] = value;
    model["Brsh"] = tip;
    m_panel->setModel(model);
    slotModelEdited(model);
}

void BrushSettingsDock::slotBrushesButtonClicked()
{
    if (!m_viewManager || !m_viewManager->mainWindow()) return;
    QDockWidget *brushes = m_viewManager->mainWindow()->dockWidget(BrushesDockId);
    if (!brushes) return;
    showBrushPanel(brushes, !brushes->isVisible() || brushes->visibleRegion().isEmpty());
}

void BrushSettingsDock::slotNewBrush()
{
    if (!m_preset || !m_viewManager) return;

    // write what is still waiting first
    if (m_applyCompressor->isActive()) {
        m_applyCompressor->stop();
        slotApplyModel();
    }

    bool ok = false;
    const QString name = QInputDialog::getText(this, i18n("New Brush Preset"), i18n("Name:"),
                                               QLineEdit::Normal, m_preset->name(), &ok);
    if (!ok || name.trimmed().isEmpty()) return;

    KisPaintOpPresetSP preset = m_preset->clone().dynamicCast<KisPaintOpPreset>();
    preset->setName(name.trimmed());
    preset->setFilename(name.trimmed() + preset->defaultFileExtension());
    preset->setResourceId(-1);
    preset->setDirty(false);

    if (KisResourceUserOperations::addResourceWithUserInput(this, preset)) {
        m_viewManager->canvasResourceProvider()->setPaintOpPreset(preset);
    }
}

void BrushSettingsDock::slotPickPattern(QWidget *button)
{
    QMenu menu(this);
    KisPatternChooser *chooser = new KisPatternChooser(&menu);
    chooser->setMinimumSize(260, 220);

    const KoPatternSP current = findPattern(m_panel->model().value("Txtr").toMap().value("Idnt").toString(), QString());
    if (current) {
        chooser->setCurrentPattern(current);
    }

    QWidgetAction *action = new QWidgetAction(&menu);
    action->setDefaultWidget(chooser);
    menu.addAction(action);

    connect(chooser, &KisPatternChooser::resourceSelected, &menu, [this, &menu](KoResourceSP resource) {
        if (resource) {
            m_panel->setPattern(M::resourceId(resource->md5Sum(), resource->filename()), resource->name());
        }
        menu.close();
    });

    menu.exec(button->mapToGlobal(QPoint(0, button->height())));
}

void BrushSettingsDock::slotSmoothingToggled(bool enabled)
{
    // Smoothing is a setting of the brush tool: weighted smoothing when on
    const int type = enabled ? int(KisSmoothingOptions::WEIGHTED_SMOOTHING) : int(KisSmoothingOptions::NO_SMOOTHING);

    KisConfig cfg(false);
    cfg.setLineSmoothingType(type);

    if (m_viewManager && m_viewManager->canvasBase()) {
        KoToolBase *tool = KoToolManager::instance()->toolById(m_viewManager->canvasBase(),
                                                               KoToolManager::instance()->activeToolId());
        if (tool && tool->metaObject()->indexOfProperty("smoothingType") >= 0) {
            tool->setProperty("smoothingType", type);
        }
    }
}
