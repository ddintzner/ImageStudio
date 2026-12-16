/*
 *  kis_paintop_box.cc - part of KImageShop/Krayon/Krita
 *
 *  SPDX-FileCopyrightText: 2004 Boudewijn Rempt (boud@valdyas.org)
 *  SPDX-FileCopyrightText: 2009-2011 Sven Langkamp (sven.langkamp@gmail.com)
 *  SPDX-FileCopyrightText: 2010 Lukáš Tvrdý <lukast.dev@gmail.com>
 *  SPDX-FileCopyrightText: 2011 Silvio Heinrich <plassy@web.de>
 *  SPDX-FileCopyrightText: 2011 Srikanth Tiyyagura <srikanth.tulasiram@gmail.com>
 *  SPDX-FileCopyrightText: 2014 Mohit Goyal <mohit.bits2011@gmail.com>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <QDialog>
#include <QTimer>
#include <QFormLayout>
#include <QPushButton>
#include <QSpinBox>
#include <KSharedConfig>
#include <KConfigGroup>
#include <KisImagePaths.h>
#include "tool/KisPaintSymmetry.h"
#include "tool/KisPaintSymmetryDocument.h"
#include "canvas/KisPaintSymmetryDecoration.h"
#include "kis_paintop_box.h"
#include "artboards/IsArtboards.h"
#include "kis_group_layer.h"

#include <QHBoxLayout>
#include <QToolButton>
#include <QPixmap>
#include <QWidgetAction>
#include <QStandardItemModel>
#include <QApplication>
#include <QMenu>
#include <QTime>

#include <kis_debug.h>
#include <kis_types.h>

#include <kactioncollection.h>
#include <kacceleratormanager.h>
#include <QKeySequence>

#include <kis_icon.h>
#include <KoColorSpace.h>
#include <KoCompositeOpRegistry.h>
#include <KoToolManager.h>
#include <KSharedConfig>
#include <KisHistorySnapshot.h>
#include <KConfigGroup>
#include <KoColorSpaceRegistry.h>

#include <KoResource.h>
#include <KisDirtyStateSaver.h>
#include <KisSpinBoxI18nHelper.h>

#include <kis_paint_device.h>
#include <brushengine/kis_paintop_registry.h>
#include <brushengine/kis_paintop_preset.h>
#include <brushengine/kis_paintop_settings.h>
#include <brushengine/KisPaintOpPresetUpdateProxy.h>
#include <kis_config_widget.h>
#include <kis_image.h>
#include <kis_node.h>
#include <brushengine/kis_paintop_config_widget.h>
#include <kis_action.h>

#include "kis_canvas2.h"
#include "kis_node_manager.h"
#include "KisViewManager.h"
#include "KisLayerAlign.h"
#include "kis_canvas_resource_provider.h"
#include "KisResourceServerProvider.h"
#include "kis_favorite_resource_manager.h"
#include "kis_config.h"
#include "kis_image_config.h"

#include "KisPopupButton.h"
#include "widgets/kis_iconwidget.h"
#include "widgets/KisOptionsBarWidgets.h"
#include "tool/kis_smoothing_options.h"
#include <KoToolRegistry.h>
#include <KoToolFactoryBase.h>
#include <KoCanvasController.h>
#include <QLabel>
#include <QActionGroup>
#include <QPainter>
#include <QCheckBox>
#include <QComboBox>
#include "widgets/kis_pattern_chooser.h"
#include <QtMath>
#include "widgets/kis_tool_options_popup.h"
#include "widgets/kis_paintop_presets_editor.h"
#include "widgets/kis_paintop_presets_chooser_popup.h"
#include "widgets/kis_workspace_chooser.h"
#include "widgets/kis_paintop_list_widget.h"
#include "kis_slider_spin_box.h"
#include "KisAngleSelector.h"
#include "kis_multipliers_double_slider_spinbox.h"
#include "widgets/kis_cmb_composite.h"
#include "widgets/kis_widget_chooser.h"
#include "tool/kis_tool.h"
#include "kis_signals_blocker.h"
#include "kis_action_manager.h"
#include "KisHighlightedToolButton.h"
#include <KisGlobalResourcesInterface.h>
#include "KisResourceLoader.h"
#include "KisResourceLoaderRegistry.h"
#include "kis_acyclic_signal_connector.h"
#include "KisMainWindow.h"
#include "widgets/KisSelectionOptionsBar.h"
#include "widgets/KisMoveOptionsBar.h"
#include "widgets/KisTypeOptionsBar.h"
#include "widgets/KisToolOptionsBar.h"
#include <kis_selection.h>
#include "widgets/gradient/KisGradientChooser.h"
#include "canvas/kis_canvas_controller.h"
#include <filter/kis_filter.h>
#include <filter/kis_filter_registry.h>
#include <filter/kis_filter_configuration.h>
#include <KoCompositeOpRegistry.h>
#include <KoAbstractGradient.h>
#include <KoPattern.h>
#include <QDockWidget>
#include <QWidgetAction>
#include <QMenu>
#include <KConfigGroup>
#include <KSharedConfig>
#include "widgets/kis_selection_options.h"
#include "tool/kis_tool_rectangle_base.h"
#include <KoToolBase.h>
#include "KisShapeLayerUtils.h"
#include "widgets/KisShapeStylePopups.h"
#include "kis_node_manager.h"
#include <QApplication>
#include <QTimer>


namespace {
// ImageStudio stamp tools (plugins/tools/basictools/kis_tool_brush.h)
const QString CloneStampToolId = QStringLiteral("ImageStudioCloneStampTool");
const QString PatternStampToolId = QStringLiteral("ImageStudioPatternStampTool");
// ImageStudio retouching tools (KisToolRetouch), each with its own preset
const QString BlurToolId = QStringLiteral("ImageStudioBlurTool");
const QString SharpenToolId = QStringLiteral("ImageStudioSharpenTool");
const QString SmudgeToolId = QStringLiteral("ImageStudioSmudgeTool");
const QString DodgeToolId = QStringLiteral("ImageStudioDodgeTool");
const QString BurnToolId = QStringLiteral("ImageStudioBurnTool");
const QString SpongeToolId = QStringLiteral("ImageStudioSpongeTool");

bool isRetouchTool(const QString &id)
{
    return id == BlurToolId || id == SharpenToolId || id == SmudgeToolId
        || id == DodgeToolId || id == BurnToolId || id == SpongeToolId;
}
const QString HistoryBrushToolId = QStringLiteral("ImageStudioHistoryBrushTool");
const QString EraserToolId = QStringLiteral("ImageStudioEraserTool");
const QString PencilToolId = QStringLiteral("ImageStudioPencilTool");
const QString MixerToolId = QStringLiteral("ImageStudioMixerBrushTool");
const QString ColorReplacementToolId = QStringLiteral("ImageStudioColorReplacementTool");
const QString EraserHistoryKey = QStringLiteral("eraser:history");
const QString EraserPencilKey = QStringLiteral("eraser:pencil");
const QString EraserBlockKey = QStringLiteral("eraser:block");
const QString HistorySourceKey = QStringLiteral("ImageStudio/HistorySource");
}

KisPaintopBox::KisPaintopBox(KisViewManager *viewManager, QWidget *parent, const char *name)
    : QWidget(parent)
    , m_resourceProvider(viewManager->canvasResourceProvider())
    , m_viewManager(viewManager)
    , m_optionWidgetUpdateCompressor(100, KisSignalCompressor::FIRST_ACTIVE)
    , m_tipButtonUpdateCompressor(150, KisSignalCompressor::POSTPONE)
{
    Q_ASSERT(viewManager != 0);

    setObjectName(name);
    KisConfig cfg(true);
    m_dirtyPresetsEnabled = cfg.useDirtyPresets();
    m_eraserBrushSizeEnabled = cfg.useEraserBrushSize();
    m_eraserBrushOpacityEnabled = cfg.useEraserBrushOpacity();

    KAcceleratorManager::setNoAccel(this);

    setWindowTitle(i18n("Painter's Toolchest"));

    m_favoriteResourceManager = new KisFavoriteResourceManager(this);

    KConfigGroup grp =  KSharedConfig::openConfig()->group("krita").group("Toolbar BrushesAndStuff");
    int iconsize = grp.readEntry("IconSize", 22);
    // NOTE: buttonsize should be the same value as the one used in ktoolbar for all QToolButton
    int buttonsize = grp.readEntry("ButtonSize", 32);

    if (!cfg.toolOptionsInDocker()) {
        m_toolOptionsPopupButton = new KisPopupButton(this);
        m_toolOptionsPopupButton->setIcon(KisIconUtils::loadIcon("view-choose"));
        m_toolOptionsPopupButton->setToolTip(i18n("Tool Settings"));
        m_toolOptionsPopupButton->setFixedSize(buttonsize, buttonsize);
        m_toolOptionsPopupButton->setIconSize(QSize(iconsize, iconsize));
        m_toolOptionsPopupButton->setAutoRaise(true);
    }

    m_brushEditorPopupButton = new KisIconWidget(this);
    m_brushEditorPopupButton->setIcon(KisIconUtils::loadIcon("paintop_settings_02"));
    m_brushEditorPopupButton->setToolTip(i18n("Edit brush settings"));
    m_brushEditorPopupButton->setFixedSize(buttonsize, buttonsize);
    m_brushEditorPopupButton->setIconSize(QSize(iconsize, iconsize));
    m_brushEditorPopupButton->setAutoRaise(true);

    m_presetSelectorPopupButton = new KisIconWidget(this);
    m_presetSelectorPopupButton->setIcon(KisIconUtils::loadIcon("paintop_settings_01"));
    m_presetSelectorPopupButton->setToolTip(i18n("Choose brush preset"));
    m_presetSelectorPopupButton->setFixedSize(buttonsize, buttonsize);
    m_presetSelectorPopupButton->setIconSize(QSize(iconsize, iconsize));
    m_presetSelectorPopupButton->setAutoRaise(true);
    m_presetSelectorPopupButton->setArrowVisible(false);

    m_eraseModeButton = new KisHighlightedToolButton(this);
    m_eraseModeButton->setFixedSize(buttonsize, buttonsize);
    m_eraseModeButton->setIconSize(QSize(iconsize, iconsize));
    m_eraseModeButton->setCheckable(true);
    m_eraseModeButton->setAutoRaise(true);


    m_eraseAction = m_viewManager->actionManager()->createAction("erase_action");
    m_eraseModeButton->setDefaultAction(m_eraseAction);

    // toggling eraser preset
    m_eraserTogglePresetAction = m_viewManager->actionManager()->createAction("eraser_preset_action");

    // explicitly select eraser or brush preset
    m_eraserSelectPresetAction = m_viewManager->actionManager()->createAction("eraser_select_preset_action");
    m_brushSelectPresetAction = m_viewManager->actionManager()->createAction("brush_select_preset_action");

    m_reloadButton = new QToolButton(this);
    m_reloadButton->setFixedSize(buttonsize, buttonsize);
    m_reloadButton->setIconSize(QSize(iconsize, iconsize));
    m_reloadButton->setAutoRaise(true); // make button flat


    m_reloadAction = m_viewManager->actionManager()->createAction("reload_preset_action");
    m_reloadButton->setDefaultAction(m_reloadAction);

    m_alphaLockButton = new KisHighlightedToolButton(this);
    m_alphaLockButton->setFixedSize(buttonsize, buttonsize);
    m_alphaLockButton->setIconSize(QSize(iconsize, iconsize));
    m_alphaLockButton->setCheckable(true);
    m_alphaLockButton->setAutoRaise(true);

    KisAction* alphaLockAction = m_viewManager->actionManager()->createAction("preserve_alpha");
    m_alphaLockButton->setDefaultAction(alphaLockAction);

    // horizontal and vertical mirror toolbar buttons

    // mirror tool options for the X Mirror
    toolbarMenuXMirror = new QMenu();

    hideCanvasDecorationsX = m_viewManager->actionManager()->createAction("mirrorX-hideDecorations");
    toolbarMenuXMirror->addAction(hideCanvasDecorationsX);

    lockActionX = m_viewManager->actionManager()->createAction("mirrorX-lock");
    toolbarMenuXMirror->addAction(lockActionX);

    moveToCenterActionX = m_viewManager->actionManager()->createAction("mirrorX-moveToCenter");
    toolbarMenuXMirror->addAction(moveToCenterActionX);


    // mirror tool options for the Y Mirror
    toolbarMenuYMirror = new QMenu();

    hideCanvasDecorationsY = m_viewManager->actionManager()->createAction("mirrorY-hideDecorations");
    toolbarMenuYMirror->addAction(hideCanvasDecorationsY);


    lockActionY = m_viewManager->actionManager()->createAction("mirrorY-lock");
    toolbarMenuYMirror->addAction(lockActionY);

    moveToCenterActionY = m_viewManager->actionManager()->createAction("mirrorY-moveToCenter");
    toolbarMenuYMirror->addAction(moveToCenterActionY);

    // create horizontal and vertical mirror buttons

    m_hMirrorButton = new KisHighlightedToolButton(this);
    int menuPadding = 20;
    m_hMirrorButton->setFixedSize(buttonsize + menuPadding, buttonsize);
    m_hMirrorButton->setIconSize(QSize(iconsize, iconsize));
    m_hMirrorButton->setCheckable(true);
    m_hMirrorAction = m_viewManager->actionManager()->createAction("hmirror_action");
    m_hMirrorButton->setDefaultAction(m_hMirrorAction);
    m_hMirrorButton->setMenu(toolbarMenuXMirror);
    m_hMirrorButton->setPopupMode(QToolButton::MenuButtonPopup);
    m_hMirrorButton->setAutoRaise(true);

    m_vMirrorButton = new KisHighlightedToolButton(this);
    m_vMirrorButton->setFixedSize(buttonsize + menuPadding, buttonsize);
    m_vMirrorButton->setIconSize(QSize(iconsize, iconsize));
    m_vMirrorButton->setCheckable(true);
    m_vMirrorAction = m_viewManager->actionManager()->createAction("vmirror_action");
    m_vMirrorButton->setDefaultAction(m_vMirrorAction);
    m_vMirrorButton->setMenu(toolbarMenuYMirror);
    m_vMirrorButton->setPopupMode(QToolButton::MenuButtonPopup);
    m_vMirrorButton->setAutoRaise(true);

    QAction *wrapAroundAction = m_viewManager->actionManager()->createAction("wrap_around_mode");

    m_wrapAroundButton = new KisHighlightedToolButton(this);
    m_wrapAroundButton->setFixedSize(buttonsize, buttonsize);
    m_wrapAroundButton->setIconSize(QSize(iconsize, iconsize));
    m_wrapAroundButton->setDefaultAction(wrapAroundAction);
    m_wrapAroundButton->setCheckable(true);
    m_wrapAroundButton->setAutoRaise(true);

    // add connections for horizontal and mirror buttons
    connect(lockActionX, SIGNAL(toggled(bool)), this, SLOT(slotLockXMirrorToggle(bool)));
    connect(lockActionY, SIGNAL(toggled(bool)), this, SLOT(slotLockYMirrorToggle(bool)));

    connect(moveToCenterActionX, SIGNAL(triggered(bool)), this, SLOT(slotMoveToCenterMirrorX()));
    connect(moveToCenterActionY, SIGNAL(triggered(bool)), this, SLOT(slotMoveToCenterMirrorY()));

    connect(hideCanvasDecorationsX, SIGNAL(toggled(bool)), this, SLOT(slotHideDecorationMirrorX(bool)));
    connect(hideCanvasDecorationsY, SIGNAL(toggled(bool)), this, SLOT(slotHideDecorationMirrorY(bool)));

    const bool sliderLabels = cfg.sliderLabels();
    int sliderWidth;

    if (sliderLabels) {
        sliderWidth = 150 * logicalDpiX() / 96;
    }
    else {
        sliderWidth = 120 * logicalDpiX() / 96;
    }

    for (int i = 0; i < 5; ++i) {
        m_sliderChooser[i] = new KisWidgetChooser(i + 1);

        KisDoubleSliderSpinBox* slOpacity;
        KisDoubleSliderSpinBox* slFlow;
        KisDoubleSliderSpinBox* slSize;
        KisAngleSelector* slRotation;
        KisMultipliersDoubleSliderSpinBox* slPatternSize;

        if (sliderLabels) {
            slOpacity     = m_sliderChooser[i]->addWidget<KisDoubleSliderSpinBox>("opacity");
            slFlow        = m_sliderChooser[i]->addWidget<KisDoubleSliderSpinBox>("flow");
            slSize        = m_sliderChooser[i]->addWidget<KisDoubleSliderSpinBox>("size");
            slRotation    = m_sliderChooser[i]->addWidget<KisAngleSelector>("rotation");
            slPatternSize = m_sliderChooser[i]->addWidget<KisMultipliersDoubleSliderSpinBox>("patternsize");

            KisSpinBoxI18nHelper::setText(slOpacity,
                                          i18nc("{n} is the number value, % is the percent sign", "Opacity: {n}%"));
            KisSpinBoxI18nHelper::setText(slFlow,
                                          i18nc("{n} is the number value, % is the percent sign", "Flow: {n}%"));
            slSize->setPrefix(QString("%1 ").arg(i18n("Size:")));
            slRotation->setPrefix(QString("%1 ").arg(i18n("Rotation:")));
            slPatternSize->setPrefix(QString("%1 ").arg(i18n("Pattern Scale:")));
        }
        else {
            slOpacity     = m_sliderChooser[i]->addWidget<KisDoubleSliderSpinBox>("opacity", i18n("Opacity:"));
            slFlow        = m_sliderChooser[i]->addWidget<KisDoubleSliderSpinBox>("flow", i18n("Flow:"));
            slSize        = m_sliderChooser[i]->addWidget<KisDoubleSliderSpinBox>("size", i18n("Size:"));
            slRotation    = m_sliderChooser[i]->addWidget<KisAngleSelector>("rotation", i18n("Rotation:"));
            slPatternSize = m_sliderChooser[i]->addWidget<KisMultipliersDoubleSliderSpinBox>("patternsize", i18n("Pattern Scale:"));

            KisSpinBoxI18nHelper::setText(slOpacity, i18nc("{n} is the number value, % is the percent sign", "{n}%"));
            KisSpinBoxI18nHelper::setText(slFlow, i18nc("{n} is the number value, % is the percent sign", "{n}%"));
        }

        slOpacity->setRange(0, 100, 0);
        slOpacity->setValue(100);
        slOpacity->setSingleStep(5);
        slOpacity->setMinimumWidth(qMax(sliderWidth, slOpacity->sizeHint().width()));
        slOpacity->setFixedHeight(buttonsize);
        slOpacity->setBlockUpdateSignalOnDrag(true);

        slFlow->setRange(0, 100, 0);
        slFlow->setValue(100);
        slFlow->setSingleStep(5);
        slFlow->setMinimumWidth(qMax(sliderWidth, slFlow->sizeHint().width()));
        slFlow->setFixedHeight(buttonsize);
        slFlow->setBlockUpdateSignalOnDrag(true);

        slSize->setRange(0.01, KisImageConfig(true).maxBrushSize(), 2);
        slSize->setValue(100);

        slSize->setSingleStep(1);
        slSize->setExponentRatio(3.0);
        slSize->setSuffix(i18n(" px"));
        slSize->setMinimumWidth(qMax(sliderWidth, slSize->sizeHint().width()));
        slSize->setFixedHeight(buttonsize);
        slSize->setBlockUpdateSignalOnDrag(true);

        slRotation->setFlipOptionsMode(KisAngleSelector::FlipOptionsMode_MenuButton);
        slRotation->setRange(-360.0, 360.0);
        slRotation->setMinimumWidth(qMax(sliderWidth, slRotation->sizeHint().width()));
        slRotation->setWidgetsHeight(buttonsize);

        slPatternSize->setRange(0.0, 2.0, 2);
        slPatternSize->setValue(1.0);
        slPatternSize->addMultiplier(0.1);
        slPatternSize->addMultiplier(2);
        slPatternSize->addMultiplier(10);

        slPatternSize->setSingleStep(0.01);
        slPatternSize->setSuffix(i18n("x"));
        slPatternSize->setMinimumWidth(qMax(sliderWidth, slPatternSize->sizeHint().width()));
        slPatternSize->setFixedHeight(buttonsize);
        slPatternSize->setBlockUpdateSignalOnDrag(true);

        m_sliderChooser[i]->setMinimumWidth(qMax(sliderWidth, slPatternSize->sizeHint().width()));

        m_sliderChooser[i]->chooseWidget(cfg.toolbarSlider(i + 1));
    }

    m_cmbCompositeOp = new KisCompositeOpComboBox(KisCompositeOpComboBox::PhotoshopPaintingModes);
    m_cmbCompositeOp->setFixedHeight(buttonsize);
    m_cmbCompositeOp->connectBlendmodeActions(m_viewManager->actionManager());
    // ImageStudio: with a tool that does not paint (Move, selections, ...)
    // the blending mode keys set the active layer's mode, as in Photoshop
    m_cmbCompositeOp->setBlendmodeActionRedirect([this]() {
        if (!m_viewManager->canvasBase()) return false;
        const QString id = KoToolManager::instance()->activeToolId();
        KisTool *tool = dynamic_cast<KisTool *>(KoToolManager::instance()->toolById(m_viewManager->canvasBase(), id));
        return !tool || !(tool->flags() & KisTool::FLAG_USES_CUSTOM_PRESET);
    });
    m_cmbCompositeOp->setBlendmodeActionHandler([this](const KoID &requested) {
        KisNodeManager *nodes = m_viewManager->nodeManager();
        KisNodeSP node = nodes ? nodes->activeNode() : KisNodeSP();
        if (!node || !node->inherits("KisLayer") || !node->compositeOp()) return true; // nothing to change
        KoID op = requested;
        if (requested.id() == QLatin1String("is-next") || requested.id() == QLatin1String("is-previous")) {
            const KoID current = KoCompositeOpRegistry::instance().getKoID(node->compositeOpId());
            op = m_cmbCompositeOp->neighbourOf(current, requested.id() == QLatin1String("is-next"));
        }
        // Behind and Clear are brush-only modes in Photoshop
        if (op.id() == COMPOSITE_BEHIND || op.id() == COMPOSITE_CLEAR) return true;
        const KoCompositeOp *composite = node->colorSpace()->compositeOp(op.id());
        if (!composite || composite->id() != op.id()) return true;
        nodes->nodeCompositeOpChanged(composite);
        m_viewManager->showFloatingMessage(i18n("Layer blending mode: %1", op.name()), QIcon(), 1000,
                                           KisFloatingMessage::High, Qt::AlignLeft | Qt::TextWordWrap | Qt::AlignVCenter);
        return true;
    });

    // Workspace Button
    m_workspaceWidget = new KisPopupButton(this);
    m_workspaceWidget->setIcon(KisIconUtils::loadIcon("workspace-chooser"));
    m_workspaceWidget->setToolTip(i18n("Choose workspace"));
    m_workspaceWidget->setFixedSize(buttonsize, buttonsize);
    m_workspaceWidget->setIconSize(QSize(iconsize, iconsize));
    KisWorkspaceChooser *workspacePopup = new KisWorkspaceChooser(viewManager);
    m_workspaceWidget->setPopupWidget(workspacePopup);
    m_workspaceWidget->setAutoRaise(true);
    m_workspaceWidget->setArrowVisible(false);

    m_presetsChooserPopup = new KisPaintOpPresetsChooserPopup();
    m_presetsChooserPopup->setMinimumHeight(550);
    m_presetsChooserPopup->setMinimumWidth(450);
    m_presetSelectorPopupButton->setPopupWidget(m_presetsChooserPopup);

    QHBoxLayout* baseLayout = new QHBoxLayout(this);
    m_paintopWidget = new QWidget(this);
    baseLayout->addWidget(m_paintopWidget);
    baseLayout->setSpacing(4);
    baseLayout->setContentsMargins(0, 0, 0, 0);

    m_layout = new QHBoxLayout(m_paintopWidget);
    m_layout->setSpacing(2);
    m_layout->setContentsMargins(0, 0, 0, 0);
    buildOptionsBar(m_layout);
    if (!cfg.toolOptionsInDocker()) {
        m_layout->addWidget(m_toolOptionsPopupButton);
    }

    // Krita's extra brush buttons; the options bar shows the composite
    // combo as its Mode field, so it is not part of this group
    QWidget* compositeActions = new QWidget(this);
    QHBoxLayout* compositeLayout = new QHBoxLayout(compositeActions);
    compositeLayout->addWidget(m_eraseModeButton);
    compositeLayout->addWidget(m_alphaLockButton);

    compositeLayout->setSpacing(4);
    compositeLayout->setContentsMargins(0, 0, 0, 0);

    compositeLayout->addWidget(m_reloadButton);

    QWidgetAction * action;

    action = new QWidgetAction(this);
    viewManager->actionCollection()->addAction("composite_actions", action);
    action->setText(i18n("Brush composite"));
    action->setDefaultWidget(compositeActions);

    action = new QWidgetAction(this);
    KisActionRegistry::instance()->propertizeAction("brushslider1", action);
    viewManager->actionCollection()->addAction("brushslider1", action);
    action->setDefaultWidget(m_sliderChooser[0]);
    connect(action, SIGNAL(triggered()), m_sliderChooser[0], SLOT(showPopupWidget()));
    connect(m_viewManager->mainWindow(), SIGNAL(themeChanged()), m_sliderChooser[0], SLOT(updateThemedIcons()));

    action = new QWidgetAction(this);
    KisActionRegistry::instance()->propertizeAction("brushslider2", action);
    viewManager->actionCollection()->addAction("brushslider2", action);
    action->setDefaultWidget(m_sliderChooser[1]);
    connect(action, SIGNAL(triggered()), m_sliderChooser[1], SLOT(showPopupWidget()));
    connect(m_viewManager->mainWindow(), SIGNAL(themeChanged()), m_sliderChooser[1], SLOT(updateThemedIcons()));

    action = new QWidgetAction(this);
    KisActionRegistry::instance()->propertizeAction("brushslider3", action);
    viewManager->actionCollection()->addAction("brushslider3", action);
    action->setDefaultWidget(m_sliderChooser[2]);
    connect(action, SIGNAL(triggered()), m_sliderChooser[2], SLOT(showPopupWidget()));
    connect(m_viewManager->mainWindow(), SIGNAL(themeChanged()), m_sliderChooser[2], SLOT(updateThemedIcons()));

    action = new QWidgetAction(this);
    KisActionRegistry::instance()->propertizeAction("brushslider4", action);
    viewManager->actionCollection()->addAction("brushslider4", action);
    action->setDefaultWidget(m_sliderChooser[3]);
    connect(action, SIGNAL(triggered()), m_sliderChooser[3], SLOT(showPopupWidget()));
    connect(m_viewManager->mainWindow(), SIGNAL(themeChanged()), m_sliderChooser[3], SLOT(updateThemedIcons()));

    action = new QWidgetAction(this);
    KisActionRegistry::instance()->propertizeAction("brushslider5", action);
    viewManager->actionCollection()->addAction("brushslider5", action);
    action->setDefaultWidget(m_sliderChooser[4]);
    connect(action, SIGNAL(triggered()), m_sliderChooser[4], SLOT(showPopupWidget()));
    connect(m_viewManager->mainWindow(), SIGNAL(themeChanged()), m_sliderChooser[4], SLOT(updateThemedIcons()));

    action = new QWidgetAction(this);
    KisActionRegistry::instance()->propertizeAction("next_favorite_preset", action);
    viewManager->actionCollection()->addAction("next_favorite_preset", action);
    connect(action, SIGNAL(triggered()), this, SLOT(slotNextFavoritePreset()));

    action = new QWidgetAction(this);
    KisActionRegistry::instance()->propertizeAction("previous_favorite_preset", action);
    viewManager->actionCollection()->addAction("previous_favorite_preset", action);
    connect(action, SIGNAL(triggered()), this, SLOT(slotPreviousFavoritePreset()));

    action = new QWidgetAction(this);
    KisActionRegistry::instance()->propertizeAction("previous_preset", action);
    viewManager->actionCollection()->addAction("previous_preset", action);
    connect(action, SIGNAL(triggered()), this, SLOT(slotSwitchToPreviousPreset()));

    if (!cfg.toolOptionsInDocker()) {
        action = new QWidgetAction(this);
        KisActionRegistry::instance()->propertizeAction("show_tool_options", action);
        viewManager->actionCollection()->addAction("show_tool_options", action);
        connect(action, SIGNAL(triggered()), m_toolOptionsPopupButton, SLOT(showPopupWidget()));
    }


    action = new QWidgetAction(this);
    KisActionRegistry::instance()->propertizeAction("show_brush_presets", action);
    viewManager->actionCollection()->addAction("show_brush_presets", action);
    connect(action, SIGNAL(triggered()), m_presetSelectorPopupButton, SLOT(showPopupWidget()));
    m_presetsChooserPopup->addAction(action);
    m_showPresetsAction = action;

    QWidget* mirrorActions = new QWidget(this);
    QHBoxLayout* mirrorLayout = new QHBoxLayout(mirrorActions);
    mirrorLayout->addWidget(m_hMirrorButton);

    mirrorLayout->addWidget(m_vMirrorButton);
    mirrorLayout->addWidget(m_wrapAroundButton);
    mirrorLayout->setSpacing(4);
    mirrorLayout->setContentsMargins(0, 0, 0, 0);

    action = new QWidgetAction(this);
    KisActionRegistry::instance()->propertizeAction("mirror_actions", action);
    action->setDefaultWidget(mirrorActions);
    viewManager->actionCollection()->addAction("mirror_actions", action);

    action = new QWidgetAction(this);
    KisActionRegistry::instance()->propertizeAction(ResourceType::Workspaces, action);
    viewManager->actionCollection()->addAction(ResourceType::Workspaces, action);
    action->setDefaultWidget(m_workspaceWidget);
    connect(action, SIGNAL(triggered()), m_workspaceWidget, SLOT(showPopupWidget()));
    workspacePopup->addAction(action);

    if (!cfg.toolOptionsInDocker()) {
        m_toolOptionsPopup = new KisToolOptionsPopup();
        m_toolOptionsPopupButton->setPopupWidget(m_toolOptionsPopup);
    }


    m_savePresetWidget = new KisPresetSaveWidget(this);

    m_presetsEditor = new KisPaintOpPresetsEditor(m_resourceProvider, m_favoriteResourceManager, m_savePresetWidget, m_brushEditorPopupButton);
    m_presetsEditor->setWindowTitle(i18n("Brush Editor"));
    m_brushEditorPopupButton->setPopupWidget(m_presetsEditor);
    m_brushEditorPopupButton->setPopupWidgetDetached(cfg.paintopPopupDetached());

    connect(m_presetsEditor, SIGNAL(brushEditorShown()), SLOT(slotUpdateOptionsWidgetPopup()));
    connect(m_presetsEditor, SIGNAL(toggleDetachState(bool)), m_brushEditorPopupButton, SLOT(setPopupWidgetDetached(bool)));
    connect(m_viewManager->mainWindow(), SIGNAL(themeChanged()), m_presetsEditor, SLOT(updateThemedIcons()));

    action = new QWidgetAction(this);
    KisActionRegistry::instance()->propertizeAction("show_brush_editor", action);
    viewManager->actionCollection()->addAction("show_brush_editor", action);
    connect(action, SIGNAL(toggled(bool)), this, SLOT(togglePresetEditor()));
    m_presetsEditor->addAction(action);

    m_currCompositeOpID = KoCompositeOpRegistry::instance().getDefaultCompositeOp().id();

    slotNodeChanged(viewManager->activeNode());
    // Get all the paintops
    QList<QString> keys = KisPaintOpRegistry::instance()->keys();
    QList<KisPaintOpFactory*> factoryList;

    Q_FOREACH (const QString & paintopId, keys) {
        factoryList.append(KisPaintOpRegistry::instance()->get(paintopId));
    }
    m_presetsEditor->setPaintOpList(factoryList);

    connect(m_presetsEditor       , SIGNAL(paintopActivated(QString))          , SLOT(slotSetPaintop(QString)));
    connect(m_presetsEditor       , SIGNAL(defaultPresetClicked())             , SLOT(slotSetupDefaultPreset()));
    connect(m_presetsEditor       , SIGNAL(signalResourceSelected(KoResourceSP )), SLOT(resourceSelected(KoResourceSP )));
    connect(m_presetsEditor       , SIGNAL(reloadPresetClicked())              , SLOT(slotReloadPreset()));
    connect(m_presetsEditor       , SIGNAL(dirtyPresetToggled(bool))           , SLOT(slotDirtyPresetToggled(bool)));
    connect(m_presetsEditor       , SIGNAL(eraserBrushSizeToggled(bool))       , SLOT(slotEraserBrushSizeToggled(bool)));
    connect(m_presetsEditor       , SIGNAL(eraserBrushOpacityToggled(bool))       , SLOT(slotEraserBrushOpacityToggled(bool)));

    connect(m_presetsEditor, SIGNAL(createPresetFromScratch(QString)), this, SLOT(slotCreatePresetFromScratch(QString)));

    connect(m_presetsChooserPopup, SIGNAL(resourceSelected(KoResourceSP ))      , SLOT(resourceSelected(KoResourceSP )));
    connect(m_presetsChooserPopup, SIGNAL(resourceClicked(KoResourceSP ))      , SLOT(resourceSelected(KoResourceSP )));

    connect(m_resourceProvider   , SIGNAL(sigNodeChanged(KisNodeSP))    , SLOT(slotNodeChanged(KisNodeSP)));
    connect(m_cmbCompositeOp     , SIGNAL(currentIndexChanged(int))           , SLOT(slotSetCompositeMode(int)));
    connect(m_eraseAction          , SIGNAL(toggled(bool))                    , SLOT(slotToggleEraseMode(bool)));
    connect(m_eraserTogglePresetAction , SIGNAL(triggered(bool))                    , SLOT(slotToggleEraserPreset(bool)));

    connect(m_eraserSelectPresetAction , SIGNAL(triggered())                    , SLOT(slotSelectEraserPreset()));
    connect(m_brushSelectPresetAction , SIGNAL(triggered())                    , SLOT(slotSelectBrushPreset()));

    connect(alphaLockAction      , SIGNAL(toggled(bool))                    , SLOT(slotToggleAlphaLockMode(bool)));

    m_disablePressureAction = m_viewManager->actionManager()->createAction("disable_pressure");
    connect(m_disablePressureAction  , SIGNAL(toggled(bool))                    , SLOT(slotDisablePressureMode(bool)));
    m_disablePressureAction->setChecked(true);

    connect(m_hMirrorAction        , SIGNAL(toggled(bool))                    , SLOT(slotHorizontalMirrorChanged(bool)));
    connect(m_vMirrorAction        , SIGNAL(toggled(bool))                    , SLOT(slotVerticalMirrorChanged(bool)));
    connect(m_reloadAction         , SIGNAL(triggered())                        , SLOT(slotReloadPreset()));

    connect(m_sliderChooser[0]->getWidget<KisDoubleSliderSpinBox>("opacity")               , SIGNAL(valueChanged(qreal)), SLOT(slotSlider1Changed()));
    connect(m_sliderChooser[0]->getWidget<KisDoubleSliderSpinBox>("flow")                  , SIGNAL(valueChanged(qreal)), SLOT(slotSlider1Changed()));
    connect(m_sliderChooser[0]->getWidget<KisDoubleSliderSpinBox>("size")                  , SIGNAL(valueChanged(qreal)), SLOT(slotSlider1Changed()));
    connect(m_sliderChooser[0]->getWidget<KisAngleSelector>("rotation")                    , SIGNAL(angleChanged(qreal)), SLOT(slotSlider1Changed()));
    connect(m_sliderChooser[0]->getWidget<KisMultipliersDoubleSliderSpinBox>("patternsize"), SIGNAL(valueChanged(qreal)), SLOT(slotSlider1Changed()));
    connect(m_sliderChooser[1]->getWidget<KisDoubleSliderSpinBox>("opacity")               , SIGNAL(valueChanged(qreal)), SLOT(slotSlider2Changed()));
    connect(m_sliderChooser[1]->getWidget<KisDoubleSliderSpinBox>("flow")                  , SIGNAL(valueChanged(qreal)), SLOT(slotSlider2Changed()));
    connect(m_sliderChooser[1]->getWidget<KisDoubleSliderSpinBox>("size")                  , SIGNAL(valueChanged(qreal)), SLOT(slotSlider2Changed()));
    connect(m_sliderChooser[1]->getWidget<KisAngleSelector>("rotation")                    , SIGNAL(angleChanged(qreal)), SLOT(slotSlider2Changed()));
    connect(m_sliderChooser[1]->getWidget<KisMultipliersDoubleSliderSpinBox>("patternsize"), SIGNAL(valueChanged(qreal)), SLOT(slotSlider2Changed()));
    connect(m_sliderChooser[2]->getWidget<KisDoubleSliderSpinBox>("opacity")               , SIGNAL(valueChanged(qreal)), SLOT(slotSlider3Changed()));
    connect(m_sliderChooser[2]->getWidget<KisDoubleSliderSpinBox>("flow")                  , SIGNAL(valueChanged(qreal)), SLOT(slotSlider3Changed()));
    connect(m_sliderChooser[2]->getWidget<KisDoubleSliderSpinBox>("size")                  , SIGNAL(valueChanged(qreal)), SLOT(slotSlider3Changed()));
    connect(m_sliderChooser[2]->getWidget<KisAngleSelector>("rotation")                    , SIGNAL(angleChanged(qreal)), SLOT(slotSlider3Changed()));
    connect(m_sliderChooser[2]->getWidget<KisMultipliersDoubleSliderSpinBox>("patternsize"), SIGNAL(valueChanged(qreal)), SLOT(slotSlider3Changed()));
    connect(m_sliderChooser[3]->getWidget<KisDoubleSliderSpinBox>("opacity")               , SIGNAL(valueChanged(qreal)), SLOT(slotSlider4Changed()));
    connect(m_sliderChooser[3]->getWidget<KisDoubleSliderSpinBox>("flow")                  , SIGNAL(valueChanged(qreal)), SLOT(slotSlider4Changed()));
    connect(m_sliderChooser[3]->getWidget<KisDoubleSliderSpinBox>("size")                  , SIGNAL(valueChanged(qreal)), SLOT(slotSlider4Changed()));
    connect(m_sliderChooser[3]->getWidget<KisAngleSelector>("rotation")                    , SIGNAL(angleChanged(qreal)), SLOT(slotSlider4Changed()));
    connect(m_sliderChooser[3]->getWidget<KisMultipliersDoubleSliderSpinBox>("patternsize"), SIGNAL(valueChanged(qreal)), SLOT(slotSlider4Changed()));
    connect(m_sliderChooser[4]->getWidget<KisDoubleSliderSpinBox>("opacity")               , SIGNAL(valueChanged(qreal)), SLOT(slotSlider5Changed()));
    connect(m_sliderChooser[4]->getWidget<KisDoubleSliderSpinBox>("flow")                  , SIGNAL(valueChanged(qreal)), SLOT(slotSlider5Changed()));
    connect(m_sliderChooser[4]->getWidget<KisDoubleSliderSpinBox>("size")                  , SIGNAL(valueChanged(qreal)), SLOT(slotSlider5Changed()));
    connect(m_sliderChooser[4]->getWidget<KisAngleSelector>("rotation")                    , SIGNAL(angleChanged(qreal)), SLOT(slotSlider5Changed()));
    connect(m_sliderChooser[4]->getWidget<KisMultipliersDoubleSliderSpinBox>("patternsize"), SIGNAL(valueChanged(qreal)), SLOT(slotSlider5Changed()));

    connect(m_resourceProvider, SIGNAL(sigFGColorUsed(KoColor)), m_favoriteResourceManager, SLOT(slotAddRecentColor(KoColor)));

    connect(m_resourceProvider, SIGNAL(sigFGColorChanged(KoColor)), m_favoriteResourceManager, SLOT(slotChangeFGColorSelector(KoColor)));
    connect(m_resourceProvider, SIGNAL(sigBGColorChanged(KoColor)), m_favoriteResourceManager, SLOT(slotSetBGColor(KoColor)));

    // cold initialization
    m_favoriteResourceManager->slotChangeFGColorSelector(m_resourceProvider->fgColor());
    m_favoriteResourceManager->slotSetBGColor(m_resourceProvider->bgColor());

    connect(m_favoriteResourceManager, SIGNAL(sigSetFGColor(KoColor)), m_resourceProvider, SLOT(slotSetFGColor(KoColor)));
    connect(m_favoriteResourceManager, SIGNAL(sigSetBGColor(KoColor)), m_resourceProvider, SLOT(slotSetBGColor(KoColor)));

    connect(viewManager->mainWindow(), SIGNAL(themeChanged()), this, SLOT(slotUpdateSelectionIcon()));
    connect(m_resourceProvider->resourceManager(), SIGNAL(canvasResourceChanged(int,QVariant)),
            this, SLOT(slotCanvasResourceChanged(int,QVariant)));
    connect(m_resourceProvider->resourceManager(), SIGNAL(canvasResourceChangeAttempted(int,QVariant)),
            this, SLOT(slotCanvasResourceChangeAttempted(int,QVariant)));

    connect(&m_optionWidgetUpdateCompressor, SIGNAL(timeout()), this, SLOT(slotUpdateOptionsWidgetPopup()));
    connect(&m_tipButtonUpdateCompressor, &KisSignalCompressor::timeout, this, [this]() { updateTipButton(); });

    slotInputDeviceChanged(KoToolManager::instance()->currentInputDevice());

    m_brushSelectPresetAction->setChecked(true);

    syncOptionsBar();
}


KisPaintopBox::~KisPaintopBox()
{
    updatePresetConfig();

    // Do not delete the widget, since it is global to the application, not owned by the view
    m_presetsEditor->setPaintOpSettingsWidget(0);
    qDeleteAll(m_paintopOptionWidgets);
    delete m_favoriteResourceManager;

    delete toolbarMenuXMirror;
    delete toolbarMenuYMirror;

    for (int i = 0; i < 5; ++i)
    {
        delete m_sliderChooser[i];
    }
}

void KisPaintopBox::restoreResource(KoResourceSP resource)
{
    KisPaintOpPresetSP preset = resource.dynamicCast<KisPaintOpPreset>();

    if (preset) {
        setCurrentPaintop(preset);

        m_presetsEditor->resourceSelected(resource);
    }
}

void KisPaintopBox::newOptionWidgets(const QList<QPointer<QWidget> > &optionWidgetList)
{
    if (m_toolOptionsPopup) {
        m_toolOptionsPopup->newOptionWidgets(optionWidgetList);
    }
}

void KisPaintopBox::resourceSelected(KoResourceSP resource)
{
    // This happens if no storages were available on startup
    if (!m_optionWidget) {
        KisPaintOpPresetSP preset = resource.dynamicCast<KisPaintOpPreset>();
        setCurrentPaintop(preset);
        return;
    }

    m_presetsEditor->setCreatingBrushFromScratch(false); // show normal UI elements when we are not creating

    KisPaintOpPresetSP preset = resource.dynamicCast<KisPaintOpPreset>();

    // ImageStudio: with a stamp tool, picking a brush keeps the stamp and
    // only takes the brush's tip, as the classic editor does. A clone
    // preset picked for the Clone Stamp is used as it is.
    if (!m_stampTool.isEmpty() && preset && preset->valid()) {
        const bool isClonePreset = preset->paintOp().id() == QLatin1String("duplicate");
        if (m_stampTool == EraserBlockKey) {
            return;   // the block eraser has no brush to pick
        }
        if (!(m_stampTool == CloneStampToolId && isClonePreset)) {
            setStampToolTip(preset);
            return;
        }
    }

    if (preset && preset->valid() && preset != m_resourceProvider->currentPreset()) {
        if (!m_dirtyPresetsEnabled) {
            KisSignalsBlocker blocker(m_optionWidget);
            Q_UNUSED(blocker);

            KisPaintOpPresetResourceServer *rserver = KisResourceServerProvider::instance()->paintOpPresetServer();

            if (!rserver->reloadResource(preset)) {
                qWarning() << "failed to reload the preset.";
            }
        }

        dbgResources << "resourceSelected: preset" << preset << (preset ? QString("%1").arg(preset->valid()) : "");
        setCurrentPaintop(preset);

        m_presetsEditor->resourceSelected(resource);
    }
}

void KisPaintopBox::setCurrentPaintop(const KoID& paintop)
{
    KisPaintOpPresetSP preset = activePreset(paintop);
    setCurrentPaintop(preset);
}

void KisPaintopBox::setCurrentPaintop(KisPaintOpPresetSP preset)
{
    if (preset == m_resourceProvider->currentPreset()) {
        if (preset == m_tabletToolMap[m_currTabletToolID].preset) {
            return;
        }
    }
    Q_ASSERT(preset);
    const KoID& paintop = preset->paintOp();
    m_presetConnections.clear();

    if (m_resourceProvider->currentPreset()) {
        m_resourceProvider->setPreviousPaintOpPreset(m_resourceProvider->currentPreset());

        if (m_optionWidget) {
            m_optionWidget->hide();
        }

    }

    if (!m_paintopOptionWidgets.contains(paintop)) {
        m_paintopOptionWidgets[paintop] =
                KisPaintOpRegistry::instance()->get(paintop.id())
                ->createConfigWidget(this,
                                     KisGlobalResourcesInterface::instance(),
                                     m_viewManager->canvasResourceProvider()->resourceManager()->canvasResourcesInterface());
    }

    m_optionWidget = m_paintopOptionWidgets[paintop];

    Q_ASSERT(m_optionWidget && m_presetSelectorPopupButton);

    KisSignalsBlocker b(m_optionWidget);

    m_optionWidget->setImage(m_viewManager->image());
    m_optionWidget->setNode(m_viewManager->activeNode());

    m_presetsEditor->setPaintOpSettingsWidget(m_optionWidget);
    m_presetsEditor->readOptionSetting(preset->settings());

    m_resourceProvider->setPaintOpPreset(preset);



    /// We must connect to the **uncompressed** version of the preset
    /// update signal. That is the only way we can guarantee that
    /// the signals will not form cycles. As a consequence, we should
    /// compress this signal ourselves.
    m_optionsWidgetConnections.reset(new KisAcyclicSignalConnector());
    m_optionsWidgetConnections->connectForwardVoid(m_optionWidget, SIGNAL(sigConfigurationUpdated()), this, SLOT(slotGuiChangedCurrentPreset()));
    m_optionsWidgetConnections->connectBackwardVoid(preset->updateProxy(), SIGNAL(sigSettingsChangedUncompressed()), &m_optionWidgetUpdateCompressor, SLOT(start()));
    // the tip button follows hardness, roundness, angle and tip changes
    m_presetConnections.addConnection(preset->updateProxy(), SIGNAL(sigSettingsChangedUncompressed()), &m_tipButtonUpdateCompressor, SLOT(start()));

    m_presetConnections.addConnection(m_optionWidget, SIGNAL(sigSaveLockedConfig(KisPropertiesConfigurationSP)), this, SLOT(slotSaveLockedOptionToPreset(KisPropertiesConfigurationSP)));
    m_presetConnections.addConnection(m_optionWidget, SIGNAL(sigDropLockedConfig(KisPropertiesConfigurationSP)), this, SLOT(slotDropLockedOption(KisPropertiesConfigurationSP)));

    // ImageStudio: the tip button shows the brush tip, like the classic
    // editor, not the preset's thumbnail art
    updateTipButton();
    m_presetsEditor->setCurrentPaintOpId(paintop.id());


    //o() << "\tsetting the new preset for" << m_currTabletToolID.uniqueID << "to" << preset->name();
    m_paintOpPresetMap[m_resourceProvider->currentPreset()->paintOp()] = preset;
    m_tabletToolMap[m_currTabletToolID].preset = preset;
    m_tabletToolMap[m_currTabletToolID].paintOpID = preset->paintOp();


    if (m_presetsEditor->currentPaintOpId() != paintop.id()) {
        // Must change the paintop as the current one is not supported
        // by the new colorspace.
        dbgKrita << "current paintop " << paintop.name() << " was not set, not supported by colorspace";
    }

    m_currCompositeOpID = preset->settings()->paintOpCompositeOp();
    updateCompositeOp(m_currCompositeOpID);

    if (preset->settings()->hasPatternSettings()) {
        setMultiplierSliderValue("patternsize", preset->settings()->paintOpPatternSize());
    }

    // MyPaint brushes don't support custom blend modes, they always perform "Normal and Erase" blending.
    if (preset->paintOp().id() == "mypaintbrush") {
        setWidgetState(DISABLE_COMPOSITEOP);
        if (m_resourceProvider->currentCompositeOp() != COMPOSITE_ERASE && m_resourceProvider->currentCompositeOp() != COMPOSITE_OVER) {
            m_resourceProvider->setCurrentCompositeOp(COMPOSITE_OVER);
        }
    }
    else {
        setWidgetState(ENABLE_COMPOSITEOP);
    }
}

void KisPaintopBox::slotUpdateOptionsWidgetPopup()
{
    KisPaintOpPresetSP preset = m_resourceProvider->currentPreset();

    // This happens when we have a new brush engine for which no default preset exists yet.
    if (!preset) return;

    // the connection to the preset is maintained even when the editor
    // is hidden, so skip the updates
    if (!m_presetsEditor->isVisible()) return;

    KIS_SAFE_ASSERT_RECOVER_RETURN(preset);
    KIS_SAFE_ASSERT_RECOVER_RETURN(m_optionWidget);

    m_presetsEditor->readOptionSetting(preset->settings());
    m_presetsEditor->resourceSelected(preset);
    m_presetsEditor->updateViewSettings();

    // the m_viewManager->image() is set earlier, but the reference will be missing when the stamp button is pressed
    // need to later do some research on how and when we should be using weak shared pointers (WSP) that creates this situation
    m_optionWidget->setImage(m_viewManager->image());
}

void KisPaintopBox::togglePresetEditor()
{
    if (m_brushEditorPopupButton->isPopupWidgetVisible()) {
        m_brushEditorPopupButton->hidePopupWidget();
    } else {
        m_brushEditorPopupButton->showPopupWidget();
    }
}

KisPaintOpPresetSP KisPaintopBox::defaultPreset(const KoID& paintOp)
{
    QString path = ":/presets/" + paintOp.id() + ".kpp";

    if (paintOp.id() == "mypaintbrush") {
        path = ":/presets/" + paintOp.id() + ".myb";
    }

    dbgResources << "Getting default presets from qrc resources" << path;

    KisPaintOpPresetSP preset(new KisPaintOpPreset(path));

    if (!preset->load(KisGlobalResourcesInterface::instance())) {
        bool success = false;

        QFile file(path);

        if (file.open(QIODevice::ReadOnly))
        {
            // this is needed specifically for MyPaint brushes
            QVector<KisResourceLoaderBase*> loaders = KisResourceLoaderRegistry::instance()->resourceTypeLoaders(ResourceType::PaintOpPresets);
            for (int i = 0; i < loaders.count(); i++) {
                file.seek(0); // to ensure that one loader reading bytes won't interfere with another
                KoResourceSP resource = loaders[i]->load(paintOp.id(), file, KisGlobalResourcesInterface::instance());
                if (resource) {
                    preset = resource.dynamicCast<KisPaintOpPreset>();
                    success = !preset.isNull();
                    if (success) {
                        break;
                    }
                }
            }
            file.close();
        }

        if (!success) {
            preset = KisPaintOpRegistry::instance()->defaultPreset(paintOp, KisGlobalResourcesInterface::instance());
        }
    }

    Q_ASSERT(preset);
    Q_ASSERT(preset->valid());

    return preset;
}

KisPaintOpPresetSP KisPaintopBox::activePreset(const KoID& paintOp)
{
    if (m_paintOpPresetMap[paintOp] == 0) {
        m_paintOpPresetMap[paintOp] = defaultPreset(paintOp);
    }

    return m_paintOpPresetMap[paintOp];
}

void KisPaintopBox::updateCompositeOp(QString compositeOpID)
{
    if (!m_optionWidget) return;
    KisSignalsBlocker blocker(m_optionWidget);

    KisNodeSP node = m_resourceProvider->currentNode();

    if (node && node->paintDevice()) {
        if (!node->paintDevice()->compositionSourceColorSpace()->hasCompositeOp(compositeOpID)) {
            compositeOpID = KoCompositeOpRegistry::instance().getDefaultCompositeOp().id();
        }
    }

    {
        std::vector<QSignalBlocker> b1;
        b1.emplace_back(m_cmbCompositeOp);
        b1.emplace_back(m_eraseModeButton);
        for (auto *action : m_eraseModeButton->actions()) {
            b1.emplace_back(action);
        }

        m_cmbCompositeOp->selectCompositeOp(KoID(compositeOpID));
        m_eraseModeButton->setChecked(compositeOpID == COMPOSITE_ERASE || m_resourceProvider->eraserMode());
    }
    m_currCompositeOpID = compositeOpID;
}

void KisPaintopBox::setWidgetState(int flags)
{
    if (flags & (ENABLE_COMPOSITEOP | DISABLE_COMPOSITEOP)) {
        m_cmbCompositeOp->setEnabled(flags & ENABLE_COMPOSITEOP);
    }
}

void KisPaintopBox::setSliderValue(const QString& sliderID, qreal value)
{
    for (int i = 0; i < 5; ++i) {
        KisDoubleSliderSpinBox* slider = m_sliderChooser[i]->getWidget<KisDoubleSliderSpinBox>(sliderID);
        KisSignalsBlocker b(slider);

        if (sliderID == "opacity" || sliderID == "flow") { // opacity and flows UI stored at 0-100%
            slider->setValue(value*100);
        } else {
            slider->setValue(value); // brush size
        }


    }
}

void KisPaintopBox::setMultiplierSliderValue(const QString& sliderID, qreal value)
{
    for (int i = 0; i < 5; ++i) {
        KisMultipliersDoubleSliderSpinBox* slider = m_sliderChooser[i]->getWidget<KisMultipliersDoubleSliderSpinBox>(sliderID);
        if (!slider) continue;
        KisSignalsBlocker b(slider);

        slider->setValue(value); // brush pattern size
    }
}

void KisPaintopBox::setAngleSliderValue(const QString& sliderID, qreal value)
{
    for (int i = 0; i < 5; ++i) {
        KisAngleSelector* slider = m_sliderChooser[i]->getWidget<KisAngleSelector>(sliderID);
        if (!slider) continue;
        KisSignalsBlocker b(slider);

        slider->setAngle(value);
    }
}

void KisPaintopBox::slotSetPaintop(const QString& paintOpId)
{
    if (KisPaintOpRegistry::instance()->get(paintOpId) != 0) {
        KoID id(paintOpId, KisPaintOpRegistry::instance()->get(paintOpId)->name());
        //qDebug() << "slotsetpaintop" << id;
        setCurrentPaintop(id);
    }
}

void KisPaintopBox::slotInputDeviceChanged(const KoInputDevice& inputDevice)
{
    TabletToolMap::iterator toolData = m_tabletToolMap.find(inputDevice);

    //qDebug() << "slotInputDeviceChanged()" << inputDevice.device() << inputDevice.uniqueTabletId();

    m_eraserTogglePresetAction->setChecked(inputDevice.pointer() == KoInputDevice::Pointer::Eraser);
    m_eraserSelectPresetAction->setChecked(inputDevice.pointer() == KoInputDevice::Pointer::Eraser);
    m_brushSelectPresetAction->setChecked(inputDevice.pointer() == KoInputDevice::Pointer::Pen);

    m_currTabletToolID = TabletToolID(inputDevice);

    if (toolData == m_tabletToolMap.end()) {
        KisConfig cfg(true);
        KisPaintOpPresetResourceServer *rserver = KisResourceServerProvider::instance()->paintOpPresetServer();
        KisPaintOpPresetSP preset;

        findDefaultPresets();

        if (inputDevice.pointer() == KoInputDevice::Pointer::Eraser) {
            preset = rserver->resource("", "", cfg.readEntry<QString>(QString("LastEraser_%1").arg(inputDevice.uniqueTabletId()), m_eraserName));
        }
        else {
            preset = rserver->resource("", "", cfg.readEntry<QString>(QString("LastPreset_%1").arg(inputDevice.uniqueTabletId()), m_defaultPresetName));
//            if (preset)
//                qDebug() << "found stored preset " << preset->name() << "for" << inputDevice.uniqueTabletId();
//            else
//                qDebug() << "no preset found for" << inputDevice.uniqueTabletId();
        }
        if (!preset) {
            preset = rserver->resource("", "", m_defaultPresetName);
        }
        if (preset) {
//            qDebug() << "inputdevicechanged 1" << preset;
            setCurrentPaintop(preset);
        }
    }
    else {
        if (toolData->preset) {
            //qDebug() << "inputdevicechanged 2" << toolData->preset;
            setCurrentPaintop(toolData->preset);
        }
        else {
            //qDebug() << "inputdevicechanged 3" << toolData->paintOpID;
            setCurrentPaintop(toolData->paintOpID);
        }
    }
}

void KisPaintopBox::slotToggleEraserPreset(bool usingEraser)
{
    KoInputDevice::InputDevice dev = KoInputDevice::InputDevice::Unknown;
    KoInputDevice::Pointer ptr = usingEraser ? KoInputDevice::Pointer::Eraser : KoInputDevice::Pointer::Pen;
    qint64 id = -1;
    const KoInputDevice inputDevice(dev, ptr, id);
    slotInputDeviceChanged(inputDevice);
}

void KisPaintopBox::slotSelectEraserPreset()
{
    // automatically select freehand brush tool for these select actions
    KoToolManager::instance()->switchToolRequested("KritaShape/KisToolBrush");

    KoInputDevice::InputDevice dev = KoInputDevice::InputDevice::Unknown;
    KoInputDevice::Pointer ptr = KoInputDevice::Pointer::Eraser;
    qint64 id = -1;
    const KoInputDevice inputDevice(dev, ptr, id);
    slotInputDeviceChanged(inputDevice);
}


void KisPaintopBox::slotSelectBrushPreset()
{
    // automatically select freehand brush tool for these select actions
    KoToolManager::instance()->switchToolRequested("KritaShape/KisToolBrush");

    KoInputDevice::InputDevice dev = KoInputDevice::InputDevice::Unknown;
    KoInputDevice::Pointer ptr = KoInputDevice::Pointer::Pen;
    qint64 id = -1;
    const KoInputDevice inputDevice(dev, ptr, id);
    slotInputDeviceChanged(inputDevice);
}


void KisPaintopBox::slotCreatePresetFromScratch(QString paintop)
{
    //First try to select an available default preset for that engine. If it doesn't exist, then
    //manually set the engine to use a new preset.
    KoID id(paintop, KisPaintOpRegistry::instance()->get(paintop)->name());
    KisPaintOpPresetSP preset = defaultPreset(id);

    slotSetPaintop(paintop);  // change the paintop settings area and update the UI

    if (!preset) {
        m_presetsEditor->setCreatingBrushFromScratch(true); // disable UI elements while creating from scratch
        preset = m_resourceProvider->currentPreset();
    } else {
        m_presetsEditor->readOptionSetting(preset->settings());
        m_resourceProvider->setPaintOpPreset(preset);
    }
    m_presetsEditor->resourceSelected(preset);  // this helps update the UI on the brush editor
}

void KisPaintopBox::slotCanvasResourceChangeAttempted(int key, const QVariant &value)
{
    Q_UNUSED(value);

    if (key == KoCanvasResource::ForegroundColor) {
        slotUnsetEraseMode();
    }
}

void KisPaintopBox::slotCanvasResourceChanged(int key, const QVariant &value)
{
    if (m_viewManager) {
        sender()->blockSignals(true);
        KisPaintOpPresetSP preset = m_viewManager->canvasResourceProvider()->resourceManager()->resource(KoCanvasResource::CurrentPaintOpPreset).value<KisPaintOpPresetSP>();
        if (preset && m_resourceProvider->currentPreset()->name() != preset->name()) {
            QString compositeOp = preset->settings()->getString("CompositeOp");
            updateCompositeOp(compositeOp);
            resourceSelected(preset);
        }

        if (key == KoCanvasResource::CurrentPaintOpPreset) {
            /**
             * Update currently selected preset in both the popup widgets
             */
            if (m_presetsChooserPopup) {
                m_presetsChooserPopup->canvasResourceChanged(preset);
            }
            m_presetsEditor->currentPresetChanged(preset);
        }

        if (key == KoCanvasResource::CurrentCompositeOp) {
            if (m_resourceProvider->currentCompositeOp() != m_currCompositeOpID) {
                updateCompositeOp(m_resourceProvider->currentCompositeOp());
            }
        }

        if (key == KoCanvasResource::Size) {
            setSliderValue("size", m_resourceProvider->size());
        }

        if (key == KoCanvasResource::BrushRotation) {
            setAngleSliderValue("rotation", m_resourceProvider->brushRotation());
        }

        if (key == KoCanvasResource::PatternSize) {
            setMultiplierSliderValue("patternsize", m_resourceProvider->patternSize());
        }

        if (key == KoCanvasResource::Opacity) {
            setSliderValue("opacity", m_resourceProvider->opacity());
        }

        if (key == KoCanvasResource::Flow) {
            setSliderValue("flow", m_resourceProvider->flow());
        }

        if (key == KoCanvasResource::EraserMode) {
            m_eraseAction->setChecked(value.toBool());
        }

        if (key == KoCanvasResource::DisablePressure) {
            m_disablePressureAction->setChecked(value.toBool());
        }

        if (key == KoCanvasResource::MirrorHorizontal) {
            m_hMirrorAction->setChecked(value.toBool());
        }

        if (key == KoCanvasResource::MirrorVertical) {
            m_vMirrorAction->setChecked(value.toBool());
        }

        sender()->blockSignals(false);
        syncOptionsBar();
    }
}

void KisPaintopBox::slotSetupDefaultPreset()
{
    KisPaintOpPresetSP preset = defaultPreset(m_resourceProvider->currentPreset()->paintOp());

    m_presetsEditor->readOptionSetting(preset->settings());
    m_resourceProvider->setPaintOpPreset(preset);

    // tell the brush editor that the resource has changed
    // so it can update everything
    m_presetsEditor->resourceSelected(preset);
}

void KisPaintopBox::slotNodeChanged(const KisNodeSP node)
{
    KisNodeSP previousNode(m_currentNode);
    if (previousNode && previousNode->paintDevice())
        disconnect(previousNode->paintDevice().data(), SIGNAL(colorSpaceChanged(const KoColorSpace*)), this, SLOT(slotColorSpaceChanged(const KoColorSpace*)));

    // Reconnect colorspace change of node
    if (node && node->paintDevice()) {
        connect(node->paintDevice().data(), SIGNAL(colorSpaceChanged(const KoColorSpace*)), this, SLOT(slotColorSpaceChanged(const KoColorSpace*)));
        m_resourceProvider->setCurrentCompositeOp(m_currCompositeOpID);
        m_currentNode = node;
        slotColorSpaceChanged(node->paintDevice()->colorSpace());
    }

    if (m_optionWidget) {
        m_optionWidget->setNode(node);
    }
}

void KisPaintopBox::slotColorSpaceChanged(const KoColorSpace* colorSpace)
{
    KisNodeSP node(m_currentNode);
    const KoColorSpace *compositionSpace = colorSpace;
    if (node && node->paintDevice()) {
        // Currently, composition source is enough to determine the available blending mode,
        // because either destination is the same (paint layers), or composition happens
        // in source space (masks).
        compositionSpace = node->paintDevice()->compositionSourceColorSpace();
    }
    m_cmbCompositeOp->validate(compositionSpace);
}

void KisPaintopBox::slotToggleEraseMode(bool checked)
{
    const bool oldEraserMode = m_resourceProvider->eraserMode();
    m_resourceProvider->setEraserMode(checked);

    // Switching to or from the Eraser tool: the per-tool brush memory owns
    // size and opacity there, so Krita's per-preset eraser swap stays out.
    if (KoToolManager::instance()->activeToolId() == QLatin1String("ImageStudioEraserTool")
            || m_memoryToolId == QLatin1String("ImageStudioEraserTool")) {
        return;
    }

    if (oldEraserMode != checked && m_eraserBrushSizeEnabled) {
        const qreal currentSize = m_resourceProvider->size();

        KisPaintOpSettingsSP settings = m_resourceProvider->currentPreset()->settings();

        // remember brush size. set the eraser size to the normal brush size if not set
        if (checked) {
            settings->setSavedBrushSize(currentSize);
            if (qFuzzyIsNull(settings->savedEraserSize())) {
                settings->setSavedEraserSize(currentSize);
            }
        } else {
            settings->setSavedEraserSize(currentSize);
            if (qFuzzyIsNull(settings->savedBrushSize())) {
                settings->setSavedBrushSize(currentSize);
            }
        }

        //update value in UI (this is the main place the value is 'stored' in memory)
        qreal newSize = checked ? settings->savedEraserSize() : settings->savedBrushSize();
        m_resourceProvider->setSize(newSize);
    }
    if (oldEraserMode != checked && m_eraserBrushOpacityEnabled) {
        const qreal currentOpacity = m_resourceProvider->opacity();

        KisPaintOpSettingsSP settings = m_resourceProvider->currentPreset()->settings();

        // remember brush opacity. set the eraser opacity to the normal brush opacity if not set
        if (checked) {
            settings->setSavedBrushOpacity(currentOpacity);
            if (qFuzzyIsNull(settings->savedEraserOpacity())) {
                settings->setSavedEraserOpacity(currentOpacity);
            }
        } else {
            settings->setSavedEraserOpacity(currentOpacity);
            if (qFuzzyIsNull(settings->savedBrushOpacity())) {
                settings->setSavedBrushOpacity(currentOpacity);
            }
        }

        //update value in UI (this is the main place the value is 'stored' in memory)
        qreal newOpacity = checked ? settings->savedEraserOpacity() : settings->savedBrushOpacity();
        m_resourceProvider->setOpacity(newOpacity);
    }
}

void KisPaintopBox::slotSetCompositeMode(int index)
{
    Q_UNUSED(index);
    QString compositeOp = m_cmbCompositeOp->selectedCompositeOp().id();
    m_resourceProvider->setCurrentCompositeOp(compositeOp);
}

void KisPaintopBox::slotHorizontalMirrorChanged(bool value)
{
    m_resourceProvider->setMirrorHorizontal(value);
}

void KisPaintopBox::slotVerticalMirrorChanged(bool value)
{
    m_resourceProvider->setMirrorVertical(value);
}

void KisPaintopBox::sliderChanged(int n)
{
    if (!m_optionWidget) // widget will not exist if the are no documents open
        return;


    KisSignalsBlocker blocker(m_optionWidget);

    // flow and opacity are shown as 0-100% on the UI, but their data is actually 0-1. Convert those two values
    // back for further work
    qreal opacity     = m_sliderChooser[n]->getWidget<KisDoubleSliderSpinBox>("opacity")->value()/100;
    qreal flow        = m_sliderChooser[n]->getWidget<KisDoubleSliderSpinBox>("flow")->value()/100;
    qreal size        = m_sliderChooser[n]->getWidget<KisDoubleSliderSpinBox>("size")->value();
    qreal rotation    = m_sliderChooser[n]->getWidget<KisAngleSelector>("rotation")->angle();
    qreal patternsize = m_sliderChooser[n]->getWidget<KisMultipliersDoubleSliderSpinBox>("patternsize")->value();


    setSliderValue("opacity", opacity);
    setSliderValue("flow"   , flow);
    setSliderValue("size"   , size);
    setAngleSliderValue("rotation", rotation);
    setMultiplierSliderValue("patternsize", patternsize);

    if (m_presetsEnabled) {
        // IMPORTANT: set the PaintOp size before setting the other properties
        //            it won't work the other way
        // TODO: why?!

        m_resourceProvider->setSize(size);
        m_resourceProvider->setBrushRotation(rotation);
        m_resourceProvider->setPatternSize(patternsize);
        m_resourceProvider->setOpacity(opacity);
        m_resourceProvider->setFlow(flow);


        KisLockedPropertiesProxySP propertiesProxy = KisLockedPropertiesServer::instance()->createLockedPropertiesProxy(m_resourceProvider->currentPreset()->settings());
        propertiesProxy->setProperty("FlowValue", flow);
        propertiesProxy->setProperty("Texture/Pattern/Scale", patternsize);
        m_presetsEditor->readOptionSetting(m_resourceProvider->currentPreset()->settings());
    } else {
        m_resourceProvider->setOpacity(opacity);
    }

    m_presetsEditor->resourceSelected(m_resourceProvider->currentPreset());
}

void KisPaintopBox::slotSlider1Changed()
{
    sliderChanged(0);
}

void KisPaintopBox::slotSlider2Changed()
{
    sliderChanged(1);
}

void KisPaintopBox::slotSlider3Changed()
{
    sliderChanged(2);
}

void KisPaintopBox::slotSlider4Changed()
{
    sliderChanged(3);
}

void KisPaintopBox::slotSlider5Changed()
{
    sliderChanged(4);
}

void KisPaintopBox::slotToolChanged(KoCanvasController* canvas)
{
    Q_UNUSED(canvas);

    if (!m_viewManager->canvasBase()) return;

    QString  id   = KoToolManager::instance()->activeToolId();
    KisTool* tool = dynamic_cast<KisTool*>(KoToolManager::instance()->toolById(m_viewManager->canvasBase(), id));

    // remember the brush of the painting tool we are leaving before the
    // stamp tools or the next tool change anything
    if (m_memoryToolId != id) {
        // a tool painting with a special brush (Eraser in Block mode, ...)
        // keeps the values it had with its own brush
        if (isToolMemoryTool(m_memoryToolId) && m_stampTool.isEmpty()) {
            saveToolMemory(m_memoryToolId);
        }
        m_memoryToolId = isToolMemoryTool(id) ? id : QString();
    }

    leaveToolOptionsBar();
    applyStampTool(id);
    updateSelectionOptionsBar();
    enterToolOptionsBar(id);

    if (!m_memoryToolId.isEmpty() && m_stampTool.isEmpty()) {
        restoreToolMemory(m_memoryToolId);
    }
    syncToolOptions(id);
    enforceOwnBarHidesPainting();

    setSliderValue("opacity", m_resourceProvider->opacity());

    if (tool) {
        int flags = tool->flags();

        if (flags & KisTool::FLAG_USES_CUSTOM_PRESET) {
            if (!m_resourceProvider->currentPreset()) return;

            // block updates of avoid some over updating of the option widget
            m_blockUpdate = true;

            setSliderValue("size", m_resourceProvider->size());
            setAngleSliderValue("rotation", m_resourceProvider->brushRotation());

            {
                setSliderValue("flow", m_resourceProvider->currentPreset()->settings()->paintOpFlow());
            }

            {
                setMultiplierSliderValue("patternsize", m_resourceProvider->currentPreset()->settings()->paintOpPatternSize());
            }

            // MyPaint brushes don't support custom blend modes, they always perform "Normal and Erase" blending.
            if (m_resourceProvider->currentPreset()->paintOp().id() == "mypaintbrush") {
                if (m_resourceProvider->currentCompositeOp() != COMPOSITE_ERASE && m_resourceProvider->currentCompositeOp() != COMPOSITE_OVER) {
                    updateCompositeOp(COMPOSITE_OVER);
                }
            } else {
                updateCompositeOp(m_resourceProvider->currentPreset()->settings()->paintOpCompositeOp());
            }

            m_blockUpdate = false;

            m_presetsEnabled = true;
        } else {
            m_presetsEnabled = false;
        }
    }
}

namespace {
const char MarqueeStyleKey[] = "ImageStudioMarqueeStyle_";
const char AutoSelectGroupKey[] = "ImageStudioMoveAutoSelectGroup";

KisSelectionOptionsBar::Mode barMode(SelectionAction action)
{
    switch (action) {
    case SELECTION_ADD: return KisSelectionOptionsBar::Add;
    case SELECTION_SUBTRACT: return KisSelectionOptionsBar::Subtract;
    case SELECTION_INTERSECT: return KisSelectionOptionsBar::Intersect;
    default: return KisSelectionOptionsBar::New;
    }
}

SelectionAction toolAction(int mode)
{
    switch (mode) {
    case KisSelectionOptionsBar::Add: return SELECTION_ADD;
    case KisSelectionOptionsBar::Subtract: return SELECTION_SUBTRACT;
    case KisSelectionOptionsBar::Intersect: return SELECTION_INTERSECT;
    default: return SELECTION_REPLACE;
    }
}

void applyMarqueeStyle(KisToolRectangleBase *tool, int style, qreal width, qreal height)
{
    if (!tool) return;
    if (style == KisSelectionOptionsBar::FixedRatio && width > 0 && height > 0) {
        tool->constraintsChanged(true, false, false, float(width / height), 0, 0);
    } else if (style == KisSelectionOptionsBar::FixedSize && width > 0 && height > 0) {
        tool->constraintsChanged(false, true, true, 1.0f, float(width), float(height));
    } else {
        tool->constraintsChanged(false, false, false, 1.0f, 0, 0);
    }
}
}

void KisPaintopBox::enforceOwnBarHidesPainting()
{
    if (!m_obSelectionShown) return;
    // whatever a sync on the way showed again goes back into hiding, and
    // is remembered so it returns with the painting controls
    auto hide = [this](QWidget *w) {
        if (!w || w->isHidden()) return;
        w->hide();
        if (!m_obHiddenForSelection.contains(w)) m_obHiddenForSelection << w;
    };
    for (const QPointer<QWidget> &w : qAsConst(m_obPaintingWidgets)) hide(w);
    for (QWidget *w : qAsConst(m_obBrushOnly)) hide(w);
    for (QWidget *w : {static_cast<QWidget *>(m_obCloneGroup), static_cast<QWidget *>(m_obPatternGroup)}) hide(w);
    KisOptionsBar::makeListsDropDown(this);
}

void KisPaintopBox::updateSelectionOptionsBar()
{
    if (!m_obSelection || !m_viewManager->canvasBase()) return;
    // a tool held on a key (Move while Ctrl is down) keeps the bar as it is
    if (KoToolManager::instance()->isTemporarySwitch()) return;

    const QString id = KoToolManager::instance()->activeToolId();
    const bool selectionTool = id.startsWith(QLatin1String("KisToolSelect"));
    const bool moveTool = id == QLatin1String("KritaTransform/KisToolMove");
    const bool typeTool = id == QLatin1String("SvgTextTool");
    // a tool with its own bar in place of the painting controls
    const bool ownBar = selectionTool || moveTool || typeTool;

    for (const QMetaObject::Connection &c : qAsConst(m_obSelectionConnections)) {
        disconnect(c);
    }
    m_obSelectionConnections.clear();

    if (ownBar && !m_obSelectionShown) {
        m_obHiddenForSelection.clear();
        for (const QPointer<QWidget> &w : qAsConst(m_obPaintingWidgets)) {
            if (w && !w->isHidden()) m_obHiddenForSelection << w;
        }
    }
    if (ownBar) {
        for (const QPointer<QWidget> &w : qAsConst(m_obPaintingWidgets)) {
            if (w) w->hide();
        }
        m_obSelection->setVisible(selectionTool);
        if (m_obMove) m_obMove->setVisible(moveTool);
        if (m_obType) m_obType->setVisible(typeTool);
    } else if (m_obSelectionShown) {
        m_obSelection->hide();
        if (m_obMove) m_obMove->hide();
        if (m_obType) m_obType->hide();
        for (const QPointer<QWidget> &w : qAsConst(m_obHiddenForSelection)) {
            if (w) w->show();
        }
        m_obHiddenForSelection.clear();
        m_obSelectionShown = false;
        syncStampOptions();
    }
    m_obSelectionShown = ownBar;
    if (moveTool) {
        connectMoveOptionsBar(id);
        return;
    }
    if (!selectionTool) return;

    KoToolBase *tool = KoToolManager::instance()->toolById(m_viewManager->canvasBase(), id);
    if (!tool) return;

    const bool isRect = id == QLatin1String("KisToolSelectRectangular");
    const bool isEllipse = id == QLatin1String("KisToolSelectElliptical");
    const bool isLine = id == QLatin1String("KisToolSelectSingleRow") ||
                        id == QLatin1String("KisToolSelectSingleColumn");
    m_obSelection->setStyleVisible(isRect || isEllipse);
    m_obSelection->setAntiAliasAvailable(!isRect && !isLine);
    const bool isWand = id == QLatin1String("KisToolSelectContiguous");
    m_obSelection->setWandVisible(isWand);
    const bool isQuick = id == QLatin1String("KisToolSelectQuick");
    const bool isObject = id == QLatin1String("KisToolSelectObject");
    m_obSelection->setQuickVisible(isQuick);
    m_obSelection->setObjectVisible(isObject);

    // the tool keeps its settings in its option widget (Tool Options panel)
    KisSelectionOptions *options = nullptr;
    Q_FOREACH (const QPointer<QWidget> &w, tool->optionWidgets()) {
        if (!w) continue;
        options = qobject_cast<KisSelectionOptions *>(w.data());
        if (!options) options = w->findChild<KisSelectionOptions *>();
        if (options) break;
    }

    if (options) {
        m_obSelection->setMode(barMode(options->action()));
        m_obSelection->setFeather(options->featherSelection());
        if (!isRect && !isLine) m_obSelection->setAntiAlias(options->antiAliasSelection());

        m_obSelectionConnections
            << connect(m_obSelection, &KisSelectionOptionsBar::modeChanged, options,
                       [options](int mode) { options->setAction(toolAction(mode)); })
            << connect(m_obSelection, &KisSelectionOptionsBar::featherChanged, options,
                       [options](int px) { options->setFeatherSelection(px); })
            << connect(m_obSelection, &KisSelectionOptionsBar::antiAliasChanged, options,
                       [options](bool on) { options->setAntiAliasSelection(on); })
            // keys (and the Tool Options panel) change the mode too
            << connect(options, &KisSelectionOptions::actionChanged, m_obSelection,
                       [this](SelectionAction action) { m_obSelection->setMode(barMode(action)); })
            << connect(options, &KisSelectionOptions::featherSelectionChanged, m_obSelection,
                       [this](int px) { m_obSelection->setFeather(px); });
    }

    if (isWand) {
        // Magic Wand: Sample Size, Tolerance and Contiguous live on the tool,
        // Sample All Layers on its selection options
        QPointer<KoToolBase> guard(tool);
        const bool allLayers = options && options->referenceLayers() == KisSelectionOptions::AllLayers;
        m_obSelection->setWandOptions(tool->property("wandSampleSize").toInt(),
                                      tool->property("wandTolerance").toInt(),
                                      tool->property("wandContiguous").toBool(),
                                      allLayers);
        m_obSelectionConnections
            << connect(m_obSelection, &KisSelectionOptionsBar::sampleSizeChanged, this,
                       [guard](int size) { if (guard) guard->setProperty("wandSampleSize", size); })
            << connect(m_obSelection, &KisSelectionOptionsBar::toleranceChanged, this,
                       [guard](int tolerance) { if (guard) guard->setProperty("wandTolerance", tolerance); })
            << connect(m_obSelection, &KisSelectionOptionsBar::contiguousChanged, this,
                       [guard](bool on) { if (guard) guard->setProperty("wandContiguous", on); });
        if (options) {
            m_obSelectionConnections
                << connect(m_obSelection, &KisSelectionOptionsBar::sampleAllLayersChanged, options,
                           [options](bool on) {
                               options->setReferenceLayers(on ? KisSelectionOptions::AllLayers
                                                              : KisSelectionOptions::CurrentLayer);
                           });
        }
    }

    if (isQuick || isObject) {
        // Quick Selection / Object Selection: their settings live on the
        // tool (by Qt property, the tools are in a plugin), Sample All
        // Layers on the selection options
        QPointer<KoToolBase> guard(tool);
        const bool allLayers = options && options->referenceLayers() == KisSelectionOptions::AllLayers;
        auto set = [guard](const char *name, const QVariant &value) {
            if (guard) guard->setProperty(name, value);
        };
        if (isQuick) {
            m_obSelection->setQuickOptions(tool->property("quickBrushSize").toReal(),
                                           tool->property("quickHardness").toInt(),
                                           tool->property("quickSpacing").toInt(),
                                           tool->property("quickSizeControl").toInt(),
                                           allLayers,
                                           tool->property("autoEnhance").toBool());
            m_obSelectionConnections
                << connect(m_obSelection, &KisSelectionOptionsBar::brushSizeChanged, this,
                           [set](qreal px) { set("quickBrushSize", px); })
                << connect(m_obSelection, &KisSelectionOptionsBar::brushSettingsChanged, this,
                           [set](int hardness, int spacing, int sizeControl) {
                               set("quickHardness", hardness);
                               set("quickSpacing", spacing);
                               set("quickSizeControl", sizeControl);
                           })
                << connect(tool, SIGNAL(brushSizeChangedByKey(qreal)),
                           m_obSelection, SLOT(setQuickBrushSize(qreal)));
        } else {
            m_obSelection->setObjectOptions(tool->property("objectMode").toInt(),
                                            allLayers,
                                            tool->property("autoEnhance").toBool(),
                                            tool->property("objectSubtract").toBool());
            m_obSelectionConnections
                << connect(m_obSelection, &KisSelectionOptionsBar::objectModeChanged, this,
                           [set](int mode) { set("objectMode", mode); })
                << connect(m_obSelection, &KisSelectionOptionsBar::objectSubtractChanged, this,
                           [set](bool on) { set("objectSubtract", on); });
        }
        m_obSelectionConnections
            << connect(m_obSelection, &KisSelectionOptionsBar::autoEnhanceChanged, this,
                       [set](bool on) { set("autoEnhance", on); });
        if (options) {
            m_obSelectionConnections
                << connect(m_obSelection, &KisSelectionOptionsBar::sampleAllLayersChanged, options,
                           [options](bool on) {
                               options->setReferenceLayers(on ? KisSelectionOptions::AllLayers
                                                              : KisSelectionOptions::CurrentLayer);
                           });
        }
    }

    KisToolRectangleBase *marquee = dynamic_cast<KisToolRectangleBase *>(tool);
    if (marquee && (isRect || isEllipse)) {
        KisConfig cfg(true);
        const QString key = QLatin1String(MarqueeStyleKey) + id;
        const int style = cfg.readEntry(key, int(KisSelectionOptionsBar::Normal));
        const qreal width = cfg.readEntry(key + QLatin1String("_W"), 1.0);
        const qreal height = cfg.readEntry(key + QLatin1String("_H"), 1.0);
        m_obSelection->setStyle(KisSelectionOptionsBar::Style(style), width, height);
        applyMarqueeStyle(marquee, style, width, height);

        QPointer<KisToolRectangleBase> guard(marquee);
        m_obSelectionConnections
            << connect(m_obSelection, &KisSelectionOptionsBar::styleChanged, this,
                       [guard, key](int style, qreal width, qreal height) {
                           KisConfig cfg(false);
                           cfg.writeEntry(key, style);
                           cfg.writeEntry(key + QLatin1String("_W"), width);
                           cfg.writeEntry(key + QLatin1String("_H"), height);
                           applyMarqueeStyle(guard, style, width, height);
                       });
    }
}

void KisPaintopBox::connectMoveOptionsBar(const QString &toolId)
{
    if (!m_obMove) return;
    KoToolBase *tool = KoToolManager::instance()->toolById(m_viewManager->canvasBase(), toolId);
    if (!tool) return;

    // The Move tool lives in a plugin, so its option widget is reached by
    // name and its settings by Qt property (moveMode, showTransformControls).
    QWidget *options = nullptr;
    Q_FOREACH (const QPointer<QWidget> &w, tool->optionWidgets()) {
        if (!w) continue;
        if (w->objectName() == QLatin1String("ImageStudioMoveToolOptions")) {
            options = w;
        } else {
            options = w->findChild<QWidget *>(QStringLiteral("ImageStudioMoveToolOptions"));
        }
        if (options) break;
    }
    if (!options) return;

    {
        KisConfig cfg(true);
        m_obMove->setGroupTarget(cfg.readEntry(QString::fromLatin1(AutoSelectGroupKey), false));
    }
    m_obMove->setMoveMode(options->property("moveMode").toInt());
    m_obMove->setShowTransformControls(options->property("showTransformControls").toBool());

    QPointer<QWidget> guard(options);
    m_obSelectionConnections
        << connect(m_obMove, &KisMoveOptionsBar::moveModeChanged, options, [this, guard](int mode) {
               KisConfig cfg(false);
               cfg.writeEntry(QString::fromLatin1(AutoSelectGroupKey), m_obMove->groupTarget());
               if (guard) guard->setProperty("moveMode", mode);
           })
        << connect(m_obMove, &KisMoveOptionsBar::showTransformControlsChanged, options, [guard](bool on) {
               if (guard) guard->setProperty("showTransformControls", on);
           })
        // the Tool Options panel changes them too
        << connect(options, SIGNAL(moveModeChanged(int)), m_obMove, SLOT(setMoveMode(int)))
        << connect(options, SIGNAL(showTransformControlsChanged(bool)), m_obMove, SLOT(setShowTransformControls(bool)));
}

void KisPaintopBox::slotPreviousFavoritePreset()
{
    if (!m_favoriteResourceManager) return;

    QVector<QString> presets = m_favoriteResourceManager->favoritePresetNamesList();
    for (int i=0; i < presets.size(); ++i) {
        if (m_resourceProvider->currentPreset() &&
                m_resourceProvider->currentPreset()->name() == presets[i]) {
            if (i > 0) {
                m_favoriteResourceManager->slotChangeActivePaintop(i - 1);
            } else {
                m_favoriteResourceManager->slotChangeActivePaintop(m_favoriteResourceManager->numFavoritePresets() - 1);
            }
            //floating message should have least 2 lines, otherwise
            //preset thumbnail will be too small to distinguish
            //(because size of image on floating message depends on amount of lines in msg)
            m_viewManager->showFloatingMessage(
                        i18n("%1\nselected",
                             m_resourceProvider->currentPreset()->name()),
                        QIcon(QPixmap::fromImage(m_resourceProvider->currentPreset()->image())));

            return;
        }
    }
}

void KisPaintopBox::slotNextFavoritePreset()
{
    if (!m_favoriteResourceManager) return;

    QVector<QString> presets = m_favoriteResourceManager->favoritePresetNamesList();
    for(int i = 0; i < presets.size(); ++i) {
        if (m_resourceProvider->currentPreset()->name() == presets[i]) {
            if (i < m_favoriteResourceManager->numFavoritePresets() - 1) {
                m_favoriteResourceManager->slotChangeActivePaintop(i + 1);
            } else {
                m_favoriteResourceManager->slotChangeActivePaintop(0);
            }
            m_viewManager->showFloatingMessage(
                        i18n("%1\nselected",
                             m_resourceProvider->currentPreset()->name()),
                        QIcon(QPixmap::fromImage(m_resourceProvider->currentPreset()->image())));

            return;
        }
    }
}

void KisPaintopBox::slotSwitchToPreviousPreset()
{
    if (m_resourceProvider->previousPreset()) {
        setCurrentPaintop(m_resourceProvider->previousPreset());
        m_viewManager->showFloatingMessage(
                    i18n("%1\nselected",
                         m_resourceProvider->currentPreset()->name()),
                    QIcon(QPixmap::fromImage(m_resourceProvider->currentPreset()->image())));
    }
}

void KisPaintopBox::slotUnsetEraseMode()
{
    m_eraseAction->setChecked(false);
}

void KisPaintopBox::slotToggleAlphaLockMode(bool checked)
{
    if (checked) {
        m_alphaLockButton->actions()[0]->setIcon(KisIconUtils::loadIcon("bar-transparency-locked"));
    } else {
        m_alphaLockButton->actions()[0]->setIcon(KisIconUtils::loadIcon("bar-transparency-unlocked"));
    }
    m_resourceProvider->setGlobalAlphaLock(checked);
}

void KisPaintopBox::slotDisablePressureMode(bool checked)
{
    if (checked) {
        m_disablePressureAction->setIcon(KisIconUtils::loadIcon("transform_icons_penPressure"));
    } else {
        m_disablePressureAction->setIcon(KisIconUtils::loadIcon("transform_icons_penPressure_locked"));
    }

    m_resourceProvider->setDisablePressure(checked);
}

void KisPaintopBox::slotReloadPreset()
{
    KisSignalsBlocker blocker(m_optionWidget);

    KisPaintOpPresetResourceServer *rserver = KisResourceServerProvider::instance()->paintOpPresetServer();
    QSharedPointer<KisPaintOpPreset> preset = m_resourceProvider->currentPreset();

    // Presets that just have been created cannot be reloaded.
    if (preset && preset->resourceId() > -1) {
        const bool result = rserver->reloadResource(preset);
        KIS_SAFE_ASSERT_RECOVER_NOOP(result && "couldn't reload preset");
    }
}
void KisPaintopBox::slotGuiChangedCurrentPreset() // Called only when UI is changed and not when preset is changed
{
    KisPaintOpPresetSP preset = m_resourceProvider->currentPreset();

    {
        /**
         * Here we postpone all the settings updates events until the entire writing
         * operation will be finished. As soon as it is finished, the updates will be
         * emitted happily (if there were any).
         */

        KisPaintOpPreset::UpdatedPostponer postponer(preset);

        // clear all the properties before dumping the stuff into the preset,
        // some of the options add the values incrementally
        // (e.g. KisPaintOpUtils::RequiredBrushFilesListTag), therefore they
        // may add up if we pass the same preset multiple times
        preset->settings()->resetSettings();

        m_presetsEditor->writeOptionSetting(const_cast<KisPaintOpSettings*>(preset->settings().data()));
    }

    // we should also update the preset strip to update the status of the "dirty" mark
    m_presetsEditor->resourceSelected(m_resourceProvider->currentPreset());

    // TODO!!!!!!!!
    //m_presetsPopup->updateViewSettings();
}
void KisPaintopBox::slotSaveLockedOptionToPreset(KisPropertiesConfigurationSP p)
{
    KisPaintOpPresetSP preset = m_resourceProvider->currentPreset();
    KisPaintOpPreset::UpdatedPostponer postponer(preset);


    QMapIterator<QString, QVariant> i(p->getProperties());
    while (i.hasNext()) {
        i.next();

        preset->settings()->setProperty(i.key(), QVariant(i.value()));
        if (preset->settings()->hasProperty(i.key() + "_previous")) {
            preset->settings()->removeProperty(i.key() + "_previous");
        }

    }

    /// explicitly mark the preset as dirty since the properties
    /// might have the same values (updated before)
    preset->setDirty(true);
}

void KisPaintopBox::slotDropLockedOption(KisPropertiesConfigurationSP p)
{
    KisSignalsBlocker blocker(m_optionWidget);
    KisPaintOpPresetSP preset = m_resourceProvider->currentPreset();

    {
        KisPaintOpPreset::UpdatedPostponer postponer(preset);
        KisDirtyStateSaver<KisPaintOpPresetSP> dirtySaver(preset);

        QMapIterator<QString, QVariant> i(p->getProperties());
        while (i.hasNext()) {
            i.next();
            if (preset->settings()->hasProperty(i.key() + "_previous")) {
                preset->settings()->setProperty(i.key(), preset->settings()->getProperty(i.key() + "_previous"));
                preset->settings()->removeProperty(i.key() + "_previous");
            }

        }
    }
}
void KisPaintopBox::slotDirtyPresetToggled(bool value)
{
    if (!value) {
        slotReloadPreset();
        m_presetsEditor->resourceSelected(m_resourceProvider->currentPreset());
        m_presetsEditor->updateViewSettings();
    }
    m_dirtyPresetsEnabled = value;
    KisConfig cfg(false);
    cfg.setUseDirtyPresets(m_dirtyPresetsEnabled);
}

void KisPaintopBox::slotEraserBrushSizeToggled(bool value)
{
    m_eraserBrushSizeEnabled = value;
    KisConfig cfg(false);
    cfg.setUseEraserBrushSize(m_eraserBrushSizeEnabled);
}

void KisPaintopBox::slotEraserBrushOpacityToggled(bool value)
{
    m_eraserBrushOpacityEnabled = value;
    KisConfig cfg(false);
    cfg.setUseEraserBrushOpacity(m_eraserBrushOpacityEnabled);
}

void KisPaintopBox::slotUpdateSelectionIcon()
{
    KisConfig cfg(true);
    if (!cfg.toolOptionsInDocker() && m_toolOptionsPopupButton) {
        m_toolOptionsPopupButton->setIcon(KisIconUtils::loadIcon("configure"));
    }

    m_presetSelectorPopupButton->setIcon(KisIconUtils::loadIcon("paintop_settings_01"));
    m_brushEditorPopupButton->setIcon(KisIconUtils::loadIcon("paintop_settings_02"));
    m_workspaceWidget->setIcon(KisIconUtils::loadIcon("workspace-chooser"));

    if (m_disablePressureAction->isChecked()) {
        m_disablePressureAction->setIcon(KisIconUtils::loadIcon("transform_icons_penPressure"));
    } else {
        m_disablePressureAction->setIcon(KisIconUtils::loadIcon("transform_icons_penPressure_locked"));
    }
}

void KisPaintopBox::slotLockXMirrorToggle(bool toggleLock) {
    m_resourceProvider->setMirrorHorizontalLock(toggleLock);
}

void KisPaintopBox::slotLockYMirrorToggle(bool toggleLock) {
    m_resourceProvider->setMirrorVerticalLock(toggleLock);
}

void KisPaintopBox::slotHideDecorationMirrorX(bool toggled) {
    m_resourceProvider->setMirrorHorizontalHideDecorations(toggled);
}

void KisPaintopBox::slotHideDecorationMirrorY(bool toggled) {
    m_resourceProvider->setMirrorVerticalHideDecorations(toggled);
}

void KisPaintopBox::slotMoveToCenterMirrorX() {
    m_resourceProvider->mirrorHorizontalMoveCanvasToCenter();
}

void KisPaintopBox::slotMoveToCenterMirrorY() {
    m_resourceProvider->mirrorVerticalMoveCanvasToCenter();
}

void KisPaintopBox::findDefaultPresets()
{
    m_eraserName = "a) Eraser Circle";
    m_defaultPresetName = "b) Basic-5 Size Opacity";
}

void KisPaintopBox::updatePresetConfig()
{
    KisConfig cfg(false);
    QMapIterator<TabletToolID, TabletToolData> iter(m_tabletToolMap);
    while (iter.hasNext()) {
        iter.next();
        if ((iter.key().pointer) == KoInputDevice::Pointer::Eraser) {
            cfg.writeEntry(QString("LastEraser_%1").arg(iter.key().uniqueTabletId),
                           iter.value().preset->name());
        }
        else {
            cfg.writeEntry(QString("LastPreset_%1").arg(iter.key().uniqueTabletId),
                           iter.value().preset->name());
        }
    }
}



// ---------------------------------------------------------------------------
// ImageStudio options bar for painting tools, in the classic editor's order:
// Home | tool preset | brush preset (tip and size) | Brush Settings |
// Mode | Opacity, pressure for opacity | Flow, airbrush | Smoothing, options |
// angle | pressure for size | symmetry

namespace {
const QString SmoothingPercentKey = QStringLiteral("ImageStudioSmoothingPercent");
const QString PressureOpacityKey = QStringLiteral("PressureOpacity");
const QString PressureSizeKey = QStringLiteral("PressureSize");
// the clone engine's options (plugins/paintops/defaultpaintops/duplicate)
const QString CloneResetSourceKey = QStringLiteral("Duplicateop/ResetSourcePoint");
const QString CloneFromAllLayersKey = QStringLiteral("Duplicateop/CloneFromProjection");
const QString CloneMoveSourceKey = QStringLiteral("Duplicateop/MoveSourcePoint");
// the pixel brush's color source (plugins/paintops/libpaintop)
const QString ColorSourceKey = QStringLiteral("ColorSource/Type");
}

void KisPaintopBox::buildOptionsBar(QHBoxLayout *layout)
{
    auto separator = [this, layout]() {
        layout->addSpacing(4);
        QWidget *sep = KisOptionsBar::makeSeparator(this);
        layout->addWidget(sep);
        layout->addSpacing(4);
        return sep;
    };

    m_obHome = KisOptionsBar::makeButton(this, KisIconUtils::loadIcon("optionsbar_home"), i18n("Home"), true);
    connect(m_obHome, &QToolButton::toggled, this, [this](bool on) {
        if (m_viewManager->mainWindow()) m_viewManager->mainWindow()->showWelcomeScreen(on);
    });
    connect(m_viewManager, &KisViewManager::viewChanged, this, [this]() {
        KisSignalsBlocker b(m_obHome);
        m_obHome->setChecked(false);
    });
    layout->addWidget(m_obHome);
    separator();

    m_obToolPreset = KisOptionsBar::makeButton(this, KisIconUtils::loadIcon("krita_tool_freehand"), i18n("Click to open the Tool Preset picker"));
    m_obToolPreset->setFixedWidth(KisOptionsBar::ControlHeight + 20);
    m_obToolPreset->setPopupMode(QToolButton::InstantPopup);
    {
        QMenu *menu = new QMenu(m_obToolPreset);
        QAction *a = menu->addAction(i18n("Tool presets are not available yet"));
        a->setEnabled(false);
        m_obToolPreset->setMenu(menu);
    }
    connect(KoToolManager::instance(), &KoToolManager::changedTool, this, [this]() {
        KoToolFactoryBase *factory = KoToolRegistry::instance()->value(KoToolManager::instance()->activeToolId());
        if (factory) m_obToolPreset->setIcon(KisIconUtils::loadIcon(factory->iconName()));
    });
    layout->addWidget(m_obToolPreset);
    layout->addSpacing(4);

    // ImageStudio: the selection tools' bar sits right after the tool preset
    // picker and replaces everything after it while a selection tool is on
    const int paintingStart = layout->count();
    m_obSelection = new KisSelectionOptionsBar(this);
    connect(m_obSelection, &KisSelectionOptionsBar::selectAndMaskRequested, this, [this]() {
        if (QAction *a = m_viewManager->actionManager()->actionByName("is_planned_select_and_mask")) a->trigger();
    });
    m_obSelection->hide();
    layout->addWidget(m_obSelection);
    // the Move tool's bar, in the same place
    m_obMove = new KisMoveOptionsBar(this);
    m_obMove->hide();
    m_obMove->setAlignToCanvas(KisLayerAlign::alignToCanvas());
    connect(m_obMove, &KisMoveOptionsBar::alignRequested, this, [this](int edge) {
        if (KisLayerAlign *a = m_viewManager->layerAlign()) a->align(edge);
    });
    connect(m_obMove, &KisMoveOptionsBar::distributeRequested, this, [this](int edge) {
        if (KisLayerAlign *a = m_viewManager->layerAlign()) a->distribute(edge);
    });
    connect(m_obMove, &KisMoveOptionsBar::distributeSpacingRequested, this, [this](bool horizontal) {
        if (KisLayerAlign *a = m_viewManager->layerAlign()) a->distributeSpacing(horizontal);
    });
    connect(m_obMove, &KisMoveOptionsBar::alignToCanvasChanged, this, [](bool canvas) {
        KisLayerAlign::setAlignToCanvas(canvas);
    });
    {
        // the gear menu's settings; the Move tool reads the same keys
        const char *keys[3] = {"ImageStudioMoveHoverBounds", "ImageStudioMoveExpandGroup", "ImageStudioMovePanelHoverBounds"};
        KisConfig cfg(true);
        for (int i = 0; i < 3; ++i) m_obMove->setGearOption(i, cfg.readEntry(keys[i], true));
        connect(m_obMove, &KisMoveOptionsBar::gearOptionChanged, this, [keys](int option, bool on) {
            if (option < 0 || option > 2) return;
            KisConfig cfg(false);
            cfg.writeEntry(keys[option], on);
        });
    }
    layout->addWidget(m_obMove);
    // the Type tool's bar, in the same place
    m_obType = new KisTypeOptionsBar(this);
    m_obType->setViewManager(m_viewManager);
    m_obType->hide();
    layout->addWidget(m_obType, 1);

    m_presetSelectorPopupButton->setFixedSize(KisOptionsBar::BrushTipWidth, KisOptionsBar::BrushTipHeight);
    m_presetSelectorPopupButton->setOptionsBarBrushSize(m_resourceProvider->size());
    m_presetSelectorPopupButton->setToolTip(i18n("Click to open the Brush Preset picker"));
    layout->addWidget(m_presetSelectorPopupButton);

    m_brushEditorPopupButton->setIcon(KisIconUtils::loadIcon("optionsbar_brush_settings"));
    m_brushEditorPopupButton->setIconSize(QSize(KisOptionsBar::IconSize, KisOptionsBar::IconSize));
    m_brushEditorPopupButton->setFixedSize(KisOptionsBar::ControlHeight + 6, KisOptionsBar::ControlHeight + 6);
    m_brushEditorPopupButton->setToolTip(i18n("Toggle the Brush Settings panel"));
    layout->addWidget(m_brushEditorPopupButton);
    separator();

    // the anchors mark where Mode and Opacity go back to after a tool's own
    // bar borrowed them (Gradient, Paint Bucket, shapes)
    m_obModeAnchor = new QWidget(this);
    m_obModeAnchor->hide();
    layout->addWidget(m_obModeAnchor);
    m_obModeLabel = new QLabel(i18n("Mode:"), this);
    layout->addWidget(m_obModeLabel);
    m_cmbCompositeOp->setFixedHeight(KisOptionsBar::ControlHeight - 2);
    m_cmbCompositeOp->setMinimumWidth(150);
    m_cmbCompositeOp->setToolTip(i18n("Painting Mode"));
    layout->addWidget(m_cmbCompositeOp);
    // the Eraser's Mode is the kind of eraser, not a blending mode
    m_obEraserMode = new QComboBox(this);
    m_obEraserMode->addItem(i18n("Brush"));
    m_obEraserMode->addItem(i18n("Pencil"));
    m_obEraserMode->addItem(i18n("Block"));
    m_obEraserMode->setFixedHeight(KisOptionsBar::ControlHeight - 2);
    m_obEraserMode->setMinimumWidth(90);
    m_obEraserMode->setToolTip(i18n("Erasing Mode"));
    connect(m_obEraserMode, qOverload<int>(&QComboBox::activated), this, [this](int index) {
        KisConfig cfg(false);
        cfg.writeEntry("ImageStudioEraserMode", index);
        refreshStampTool();
    });
    layout->addWidget(m_obEraserMode);
    m_obEraserMode->hide();
    separator();

    m_obOpacityAnchor = new QWidget(this);
    m_obOpacityAnchor->hide();
    layout->addWidget(m_obOpacityAnchor);
    m_obOpacity = new KisOptionsBarField(i18n("Opacity:"), QStringLiteral("%"), this);
    m_obOpacity->setRange(0, 100);
    m_obOpacity->setToolTip(i18n("Set opacity for stroke"));
    m_obOpacity->onValueChanged = [this](qreal v) { m_resourceProvider->setOpacity(v / 100.0); };
    layout->addWidget(m_obOpacity);
    m_obPressureOpacity = KisOptionsBar::makeButton(this, KisIconUtils::loadIcon("optionsbar_pressure_opacity"),
                                                    i18n("Always use Pressure for Opacity. When off, Brush Preset controls pressure"), true);
    connect(m_obPressureOpacity, &QToolButton::toggled, this, [this](bool on) { setPresetOption(PressureOpacityKey, on); });
    layout->addWidget(m_obPressureOpacity);
    separator();

    m_obFlow = new KisOptionsBarField(i18n("Flow:"), QStringLiteral("%"), this);
    m_obFlow->setRange(1, 100);
    m_obFlow->setToolTip(i18n("Set flow rate for stroke"));
    m_obFlow->onValueChanged = [this](qreal v) { m_resourceProvider->setFlow(v / 100.0); };
    layout->addWidget(m_obFlow);
    m_obAirbrush = KisOptionsBar::makeButton(this, KisIconUtils::loadIcon("optionsbar_airbrush"),
                                             i18n("Enable airbrush-style build-up effects"), true);
    connect(m_obAirbrush, &QToolButton::toggled, this, [this](bool on) { setPresetOption(AIRBRUSH_ENABLED, on); });
    layout->addWidget(m_obAirbrush);
    separator();

    // Clone Stamp: Aligned | Sample
    {
        m_obCloneGroup = new QWidget(this);
        QHBoxLayout *l = new QHBoxLayout(m_obCloneGroup);
        l->setContentsMargins(0, 0, 0, 0);
        l->setSpacing(layout->spacing());
        QToolButton *cloneSource = KisOptionsBar::makeButton(m_obCloneGroup,
            KisIconUtils::loadIcon("optionsbar_clone_source"), i18n("Toggle the Clone Source panel"));
        cloneSource->setEnabled(false);   // the panel is not built yet
        l->addWidget(cloneSource);
        l->addSpacing(4);
        l->addWidget(KisOptionsBar::makeSeparator(m_obCloneGroup));
        l->addSpacing(4);
        m_obCloneAligned = new QCheckBox(i18n("Aligned"), m_obCloneGroup);
        m_obCloneAligned->setToolTip(i18n("Keep the source moving with each stroke; when off, every stroke starts from the source point"));
        connect(m_obCloneAligned, &QCheckBox::toggled, this, [this](bool on) {
            setPresetOption(CloneMoveSourceKey, true);
            setPresetOption(CloneResetSourceKey, !on);
        });
        l->addWidget(m_obCloneAligned);
        l->addSpacing(4);
        l->addWidget(KisOptionsBar::makeSeparator(m_obCloneGroup));
        l->addSpacing(4);
        l->addWidget(new QLabel(i18n("Sample:"), m_obCloneGroup));
        m_obCloneSample = new QComboBox(m_obCloneGroup);
        m_obCloneSample->addItem(i18n("Current Layer"));
        m_obCloneSample->addItem(i18n("Current & Below"));
        m_obCloneSample->addItem(i18n("All Layers"));
        if (QStandardItemModel *model = qobject_cast<QStandardItemModel *>(m_obCloneSample->model())) {
            model->item(1)->setEnabled(false);   // not built yet
        }
        m_obCloneSample->setFixedHeight(KisOptionsBar::ControlHeight - 2);
        m_obCloneSample->setMinimumWidth(120);
        connect(m_obCloneSample, qOverload<int>(&QComboBox::activated), this, [this](int index) {
            setPresetOption(CloneFromAllLayersKey, index == 2);
        });
        l->addWidget(m_obCloneSample);
        QToolButton *ignoreAdjustments = KisOptionsBar::makeButton(m_obCloneGroup,
            KisIconUtils::loadIcon("optionsbar_ignore_adjustments"), i18n("Ignore adjustment layers when cloning"), true);
        ignoreAdjustments->setEnabled(false);   // not built yet
        l->addWidget(ignoreAdjustments);
        layout->addWidget(m_obCloneGroup);
        m_obCloneGroup->hide();
    }

    // Pattern Stamp: pattern picker | Aligned
    {
        m_obPatternGroup = new QWidget(this);
        QHBoxLayout *l = new QHBoxLayout(m_obPatternGroup);
        l->setContentsMargins(0, 0, 0, 0);
        l->setSpacing(layout->spacing());
        m_obPattern = new QToolButton(m_obPatternGroup);
        m_obPattern->setAutoRaise(true);
        m_obPattern->setToolTip(i18n("Pattern picker"));
        m_obPattern->setPopupMode(QToolButton::InstantPopup);
        m_obPattern->setIconSize(QSize(KisOptionsBar::ControlHeight - 6, KisOptionsBar::ControlHeight - 6));
        m_obPattern->setFixedHeight(KisOptionsBar::ControlHeight + 2);
        {
            QMenu *menu = new QMenu(m_obPattern);
            KisPatternChooser *chooser = new KisPatternChooser(menu);
            chooser->setMinimumSize(360, 300);
            QWidgetAction *wa = new QWidgetAction(menu);
            wa->setDefaultWidget(chooser);
            menu->addAction(wa);
            connect(chooser, &KisPatternChooser::resourceSelected, this, [this, menu](KoResourceSP pattern) {
                m_resourceProvider->slotPatternActivated(pattern);
                menu->hide();
            });
            connect(menu, &QMenu::aboutToShow, this, [this, chooser]() {
                KoPatternSP pattern = m_resourceProvider->currentPattern();
                if (pattern) chooser->setCurrentPattern(pattern);
            });
            m_obPattern->setMenu(menu);
        }
        auto updatePatternIcon = [this](KoPatternSP pattern) {
            if (!pattern) return;
            const int side = KisOptionsBar::ControlHeight - 6;
            QPixmap tile = QPixmap::fromImage(pattern->pattern());
            QPixmap pix(side, side);
            pix.fill(Qt::transparent);
            QPainter p(&pix);
            if (!tile.isNull()) p.drawTiledPixmap(pix.rect(), tile);
            p.setPen(QColor(0, 0, 0, 160));
            p.drawRect(pix.rect().adjusted(0, 0, -1, -1));
            p.end();
            m_obPattern->setIcon(QIcon(pix));
        };
        connect(m_resourceProvider, &KisCanvasResourceProvider::sigPatternChanged, this, updatePatternIcon);
        updatePatternIcon(m_resourceProvider->currentPattern());
        l->addWidget(m_obPattern);
        l->addSpacing(4);
        m_obPatternAligned = new QCheckBox(i18n("Aligned"), m_obPatternGroup);
        m_obPatternAligned->setToolTip(i18n("Keep the pattern lined up with the image from stroke to stroke"));
        connect(m_obPatternAligned, &QCheckBox::toggled, this, [this](bool on) {
            KisPaintOpPresetSP preset = m_resourceProvider->currentPreset();
            if (!preset || !preset->settings()) return;
            preset->settings()->setProperty(ColorSourceKey, on ? QStringLiteral("lockedpattern") : QStringLiteral("pattern"));
            m_presetsEditor->readOptionSetting(preset->settings());
            m_presetsEditor->resourceSelected(preset);
        });
        l->addWidget(m_obPatternAligned);
        QCheckBox *impressionist = new QCheckBox(i18n("Impressionist"), m_obPatternGroup);
        impressionist->setToolTip(i18n("Paint the pattern with daubs that suggest it"));
        impressionist->setEnabled(false);   // not built yet
        l->addWidget(impressionist);
        layout->addWidget(m_obPatternGroup);
        m_obPatternGroup->hide();
    }

    // Pencil: Auto Erase
    {
        m_obPencilGroup = new QWidget(this);
        QHBoxLayout *l = new QHBoxLayout(m_obPencilGroup);
        l->setContentsMargins(0, 0, 0, 0);
        m_obAutoErase = new QCheckBox(i18n("Auto Erase"), m_obPencilGroup);
        m_obAutoErase->setToolTip(i18n("A stroke that starts on the foreground color paints with the background color"));
        connect(m_obAutoErase, &QCheckBox::toggled, this, [](bool on) {
            KisConfig cfg(false);
            cfg.writeEntry("ImageStudioPencilAutoErase", on);
        });
        l->addWidget(m_obAutoErase);
        layout->addWidget(m_obPencilGroup);
        m_obPencilGroup->hide();
    }

    // History Brush and Erase to History: the source state
    {
        m_obHistoryGroup = new QWidget(this);
        QHBoxLayout *l = new QHBoxLayout(m_obHistoryGroup);
        l->setContentsMargins(0, 0, 0, 0);
        QToolButton *setSource = new QToolButton(m_obHistoryGroup);
        setSource->setText(i18n("Set Source to Current State"));
        setSource->setToolTip(i18n("Paint back to the image as it is now, instead of as it was when it was opened"));
        setSource->setAutoRaise(true);
        connect(setSource, &QToolButton::clicked, this, &KisPaintopBox::setHistorySourceToCurrentState);
        l->addWidget(setSource);
        layout->addWidget(m_obHistoryGroup);
        m_obHistoryGroup->hide();
    }

    m_obSmoothing = new KisOptionsBarField(i18n("Smoothing:"), QStringLiteral("%"), this);
    m_obSmoothing->setToolTip(i18n("Set smoothing for stroke\nUse higher values to reduce the shakiness of brush strokes"));
    m_obSmoothing->setRange(0, 100);
    m_obSmoothing->onValueChanged = [this](qreal v) { setSmoothingPercent(v); };
    layout->addWidget(m_obSmoothing);
    m_obBrushOnly << m_obSmoothing;
    {
        m_obEraserGroup = new QWidget(this);
        QHBoxLayout *l = new QHBoxLayout(m_obEraserGroup);
        l->setContentsMargins(0, 0, 0, 0);
        m_obEraseToHistory = new QCheckBox(i18n("Erase to History"), m_obEraserGroup);
        m_obEraseToHistory->setToolTip(i18n("Paint the layer back to the history source instead of erasing to transparency"));
        connect(m_obEraseToHistory, &QCheckBox::toggled, this, [this](bool on) {
            KisConfig cfg(false);
            cfg.writeEntry("ImageStudioEraseToHistory", on);
            refreshStampTool();
        });
        l->addWidget(m_obEraseToHistory);
        layout->addWidget(m_obEraserGroup);
        m_obEraserGroup->hide();
    }
    {
        QToolButton *gear = KisOptionsBar::makeButton(this, KisIconUtils::loadIcon("optionsbar_settings"), i18n("Set additional smoothing options"));
        gear->setPopupMode(QToolButton::InstantPopup);
        QMenu *menu = new QMenu(gear);
        connect(menu, &QMenu::aboutToShow, this, [this, menu]() {
            menu->clear();
            KisConfig cfg(true);
            auto toggle = [menu](const QString &text, bool on, std::function<void(bool)> fn) {
                QAction *a = menu->addAction(text);
                a->setCheckable(true);
                a->setChecked(on);
                QObject::connect(a, &QAction::toggled, menu, fn);
            };
            const bool pulled = cfg.lineSmoothingType() == KisSmoothingOptions::STABILIZER && cfg.lineSmoothingUseDelayDistance();
            toggle(i18n("Pulled String Mode"), pulled, [this](bool on) {
                KisConfig c(false);
                c.setLineSmoothingUseDelayDistance(on);
                c.setLineSmoothingType(on ? KisSmoothingOptions::STABILIZER : KisSmoothingOptions::WEIGHTED_SMOOTHING);
                KisSmoothingOptions::reloadAllFromConfig();
            });
            toggle(i18n("Stroke Catch-up"), cfg.readEntry<bool>("ImageStudioStrokeCatchUp", true), [](bool on) {
                KisConfig c(false);
                c.writeEntry<bool>("ImageStudioStrokeCatchUp", on);
            });
            toggle(i18n("Catch-up on Stroke End"), cfg.lineSmoothingFinishStabilizedCurve(), [](bool on) {
                KisConfig c(false);
                c.setLineSmoothingFinishStabilizedCurve(on);
                KisSmoothingOptions::reloadAllFromConfig();
            });
            toggle(i18n("Adjust for Zoom"), cfg.lineSmoothingScalableDistance(), [](bool on) {
                KisConfig c(false);
                c.setLineSmoothingScalableDistance(on);
                KisSmoothingOptions::reloadAllFromConfig();
            });
        });
        gear->setMenu(menu);
        layout->addWidget(gear);
        m_obBrushOnly << gear;
    }
    m_obBrushOnly << separator();

    QLabel *angleIcon = new QLabel(this);
    angleIcon->setPixmap(KisIconUtils::loadIcon("optionsbar_angle").pixmap(KisOptionsBar::IconSize, KisOptionsBar::IconSize));
    angleIcon->setToolTip(i18n("Set the brush angle"));
    layout->addWidget(angleIcon);
    m_obAngle = new KisOptionsBarField(QString(), QStringLiteral("°"), this);
    m_obAngle->setToolTip(i18n("Set the brush angle"));
    m_obAngle->setRange(-180, 180);
    // the classic editor gives Angle no pop-up slider; its icon scrubs it
    m_obAngle->setChevronVisible(false);
    m_obAngle->setScrubLabel(angleIcon);
    m_obAngle->onValueChanged = [this](qreal v) { m_resourceProvider->setBrushRotation(v < 0 ? v + 360.0 : v); };
    layout->addWidget(m_obAngle);
    m_obBrushOnly << angleIcon << m_obAngle;
    separator();

    m_obPressureSize = KisOptionsBar::makeButton(this, KisIconUtils::loadIcon("optionsbar_pressure_size"),
                                                 i18n("Always use Pressure for Size. When off, Brush Preset controls pressure"), true);
    connect(m_obPressureSize, &QToolButton::toggled, this, [this](bool on) { setPresetOption(PressureSizeKey, on); });
    layout->addWidget(m_obPressureSize);
    m_obBrushOnly << separator();

    m_obSymmetry = KisOptionsBar::makeButton(this, KisIconUtils::loadIcon("optionsbar_symmetry"), i18n("Set symmetry options for Painting"));
    m_obSymmetry->setPopupMode(QToolButton::InstantPopup);
    {
        // Photoshop's butterfly menu: every symmetry is a path in the document
        QMenu *menu = new QMenu(m_obSymmetry);
        connect(menu, &QMenu::aboutToShow, this, [this, menu]() {
            menu->clear();
            using Sym = KisPaintSymmetry;
            KisImageSP image = m_viewManager ? KisImageSP(m_viewManager->image()) : KisImageSP();
            const Sym active = image ? KisPaintSymmetryDocument::active(image) : Sym();
            const bool hidden = image && KisPaintSymmetryDocument::isHidden(image);
            const QString selectedPath = image ? KisImagePathsNotifier::instance()->activePath(image.data()) : QString();
            KisPaintSymmetryDecoration *deco = symmetryDecoration();

            auto item = [this, menu](const QString &text, bool enabled, std::function<void()> fn) {
                QAction *a = menu->addAction(text);
                a->setEnabled(enabled);
                connect(a, &QAction::triggered, this, fn);
                return a;
            };

            item(i18n("Symmetry Off"), image && active.isOn(), [this]() {
                if (KisImageSP img = m_viewManager->image()) KisPaintSymmetryDocument::turnOff(img);
            });
            item(i18n("Last Used Symmetry"), image && KisPaintSymmetryDocument::hasLastUsed(image), [this]() {
                if (KisImageSP img = m_viewManager->image()) KisPaintSymmetryDocument::useLast(img);
            });
            menu->addSeparator();

            for (Sym::Kind kind : {Sym::Vertical, Sym::Horizontal, Sym::DualAxis, Sym::Diagonal, Sym::Wavy,
                                   Sym::Circle, Sym::Spiral, Sym::ParallelLines, Sym::Radial, Sym::Mandala}) {
                const bool asks = kind == Sym::Radial || kind == Sym::Mandala;
                QString text;
                switch (kind) {
                case Sym::Vertical: text = i18n("Vertical"); break;
                case Sym::Horizontal: text = i18n("Horizontal"); break;
                case Sym::DualAxis: text = i18n("Dual Axis"); break;
                case Sym::Diagonal: text = i18n("Diagonal"); break;
                case Sym::Wavy: text = i18n("Wavy"); break;
                case Sym::Circle: text = i18n("Circle"); break;
                case Sym::Spiral: text = i18n("Spiral"); break;
                case Sym::ParallelLines: text = i18n("Parallel Lines"); break;
                case Sym::Radial: text = i18n("Radial..."); break;
                default: text = i18n("Mandala..."); break;
                }
                QAction *a = item(text, bool(image), [this, kind, asks]() { chooseSymmetry(kind, asks); });
                a->setIcon(KisIconUtils::loadIcon(Sym::iconName(kind)));
                a->setCheckable(true);
                a->setChecked(active.kind() == kind);
            }
            menu->addSeparator();

            item(i18n("Selected Path"), image && !selectedPath.isEmpty(), [this, selectedPath]() {
                if (KisImageSP img = m_viewManager->image()) KisPaintSymmetryDocument::makeActive(img, selectedPath);
            });
            item(i18n("Transform Symmetry"), active.isOn() && deco && !deco->isTransforming(), [this]() {
                if (KisPaintSymmetryDecoration *d = symmetryDecoration()) d->beginTransform();
            });
            item(hidden ? i18n("Show Symmetry") : i18n("Hide Symmetry"), active.isOn(), [this, hidden]() {
                if (KisImageSP img = m_viewManager->image()) KisPaintSymmetryDocument::setHidden(img, !hidden);
            });
        });
        m_obSymmetry->setMenu(menu);
    }
    layout->addWidget(m_obSymmetry);
    m_obBrushOnly << m_obSymmetry;

    // Commit / Cancel while Transform Symmetry runs, at the right end like Free Transform
    m_obSymmetryCancel = KisOptionsBar::makeButton(this, KisIconUtils::loadIcon("dialog-cancel"), i18n("Cancel transform (Esc)"));
    m_obSymmetryCommit = KisOptionsBar::makeButton(this, KisIconUtils::loadIcon("dialog-ok"), i18n("Commit transform (Enter)"));
    for (QToolButton *b : {m_obSymmetryCancel, m_obSymmetryCommit}) {
        b->setVisible(false);
        layout->addWidget(b);
    }
    connect(m_obSymmetryCancel, &QToolButton::clicked, this, [this]() {
        if (KisImageSP img = m_viewManager->image())
            Q_EMIT KisImagePathsNotifier::instance()->symmetryTransformEndRequested(img.data(), false);
    });
    connect(m_obSymmetryCommit, &QToolButton::clicked, this, [this]() {
        if (KisImageSP img = m_viewManager->image())
            Q_EMIT KisImagePathsNotifier::instance()->symmetryTransformEndRequested(img.data(), true);
    });
    connect(KisImagePathsNotifier::instance(), &KisImagePathsNotifier::symmetryTransformChanged, this,
            [this](KisImage *image, bool transforming) {
        KisImageSP current = m_viewManager ? KisImageSP(m_viewManager->image()) : KisImageSP();
        if (!current || current.data() != image) return;
        m_obSymmetryCancel->setVisible(transforming);
        m_obSymmetryCommit->setVisible(transforming);
    });
    connect(KisImagePathsNotifier::instance(), &KisImagePathsNotifier::symmetryChanged, this,
            [this](KisImage *image) {
        KisImageSP current = m_viewManager ? KisImageSP(m_viewManager->image()) : KisImageSP();
        if (current && current.data() == image) syncSymmetryButton();
    });

    // the field and the stroke engine must agree from the start: a fresh
    // config shows 10% but the engine would still run Krita's own default
    KisConfig cfg(true);
    const qreal smoothing = cfg.readEntry(SmoothingPercentKey, 10.0);
    m_obSmoothing->setValue(smoothing);
    setSmoothingPercent(smoothing);

    for (int i = paintingStart + 3; i < layout->count(); ++i) {
        if (QWidget *w = layout->itemAt(i)->widget()) {
            m_obPaintingWidgets << w;
        }
    }
    KisOptionsBar::makeListsDropDown(this);
}

void KisPaintopBox::syncOptionsBar()
{
    if (!m_obOpacity) return;
    syncSymmetryButton();
    m_presetSelectorPopupButton->setOptionsBarBrushSize(m_resourceProvider->size());
    m_obOpacity->setValue(m_resourceProvider->opacity() * 100.0);
    m_obFlow->setValue(m_resourceProvider->flow() * 100.0);
    qreal angle = fmod(m_resourceProvider->brushRotation(), 360.0);
    if (angle > 180.0) angle -= 360.0;
    m_obAngle->setValue(angle);

    KisPaintOpPresetSP preset = m_resourceProvider->currentPreset();
    const bool hasPreset = preset && preset->settings();
    for (QToolButton *b : {m_obPressureOpacity, m_obPressureSize, m_obAirbrush}) {
        b->setEnabled(hasPreset);
    }
    if (hasPreset) {
        KisSignalsBlocker b1(m_obPressureOpacity, m_obPressureSize, m_obAirbrush);
        KisPaintOpSettingsSP settings = preset->settings();
        m_obPressureOpacity->setChecked(settings->getBool(PressureOpacityKey, false));
        m_obPressureSize->setChecked(settings->getBool(PressureSizeKey, false));
        m_obAirbrush->setChecked(settings->getBool(AIRBRUSH_ENABLED, false));
    }
    syncStampOptions();
}

// ---------------------------------------------------------------------------
// ImageStudio Clone Stamp and Pattern Stamp tools

QString KisPaintopBox::stampKeyFor(const QString &toolId)
{
    if (toolId == CloneStampToolId || toolId == PatternStampToolId || toolId == HistoryBrushToolId
        || isRetouchTool(toolId)) {
        return toolId;
    }
    if (toolId == EraserToolId) {
        KisConfig cfg(true);
        if (cfg.readEntry("ImageStudioEraseToHistory", false)) return EraserHistoryKey;
        const int mode = cfg.readEntry("ImageStudioEraserMode", 0);
        if (mode == 1) return EraserPencilKey;
        if (mode == 2) return EraserBlockKey;
    }
    return QString();
}

bool KisPaintopBox::isStampPreset(KisPaintOpPresetSP preset) const
{
    if (!preset) return false;
    for (const KisPaintOpPresetSP &retouch : m_retouchPresets) {
        if (preset == retouch) return true;
    }
    return preset == m_patternStampPreset || preset == m_historyPreset
        || preset == m_eraserPencilPreset || preset == m_eraserBlockPreset;
}

void KisPaintopBox::refreshStampTool()
{
    const QString id = KoToolManager::instance()->activeToolId();
    if (id == EraserToolId) {
        // Erase to History paints the snapshot back; the other modes erase
        m_resourceProvider->setEraserMode(stampKeyFor(id) != EraserHistoryKey);
    }
    applyStampTool(id);
    if (m_stampTool.isEmpty() && !m_memoryToolId.isEmpty()) {
        restoreToolMemory(m_memoryToolId);
    }
    syncToolOptions(id);
}

KisPaintOpPresetSP KisPaintopBox::stampPreset(const QString &toolId)
{
    if (toolId == HistoryBrushToolId || toolId == EraserHistoryKey) {
        if (!m_historyPreset) {
            const KoID clone(QStringLiteral("duplicate"));
            if (!KisPaintOpRegistry::instance()->get(clone.id())) return KisPaintOpPresetSP();
            m_historyPreset = defaultPreset(clone);
            m_historyPreset->setName(i18n("History Brush"));
            m_historyPreset->settings()->setProperty(HistorySourceKey, true);
            m_historyPreset->settings()->setProperty(CloneFromAllLayersKey, false);
        }
        return m_historyPreset;
    }
    if (toolId == EraserPencilKey || toolId == EraserBlockKey) {
        KisPaintOpPresetSP &preset = toolId == EraserPencilKey ? m_eraserPencilPreset : m_eraserBlockPreset;
        if (!preset) {
            const KoID pixel(QStringLiteral("paintbrush"));
            if (!KisPaintOpRegistry::instance()->get(pixel.id())) return KisPaintOpPresetSP();
            preset = defaultPreset(pixel);
            const bool block = toolId == EraserBlockKey;
            preset->setName(block ? i18n("Block Eraser") : i18n("Pencil Eraser"));
            const qreal size = qMax(1.0, m_toolMemory.value(EraserToolId).size > 0 ? m_toolMemory.value(EraserToolId).size : 13.0);
            // hard and aliased, like the classic Pencil; Block is a square
            preset->settings()->setProperty(QStringLiteral("brush_definition"), QString(
                "<Brush useAutoSpacing=\"0\" angle=\"0\" spacing=\"0.1\" density=\"1\" BrushVersion=\"2\" "
                "type=\"auto_brush\" randomness=\"0\" autoSpacingCoeff=\"1\"> <MaskGenerator spikes=\"2\" "
                "hfade=\"1\" ratio=\"1\" diameter=\"%1\" id=\"default\" type=\"%2\" antialiasEdges=\"0\" vfade=\"1\"/> </Brush>")
                .arg(block ? 16.0 : size).arg(block ? QStringLiteral("rect") : QStringLiteral("circle")));
            preset->settings()->setProperty(QStringLiteral("PressureSize"), false);
            preset->settings()->setProperty(QStringLiteral("OpacityUseCurve"), false);
        }
        return preset;
    }
    if (toolId == CloneStampToolId) {
        const KoID clone(QStringLiteral("duplicate"));
        if (!KisPaintOpRegistry::instance()->get(clone.id())) return KisPaintOpPresetSP();
        return activePreset(clone);
    }
    if (isRetouchTool(toolId)) {
        return retouchPreset(toolId);
    }
    if (toolId == PatternStampToolId) {
        if (!m_patternStampPreset) {
            const KoID pixel(QStringLiteral("paintbrush"));
            if (!KisPaintOpRegistry::instance()->get(pixel.id())) return KisPaintOpPresetSP();
            m_patternStampPreset = defaultPreset(pixel);
            m_patternStampPreset->setName(i18n("Pattern Stamp"));
            m_patternStampPreset->settings()->setProperty(ColorSourceKey, QStringLiteral("lockedpattern"));
        }
        return m_patternStampPreset;
    }
    return KisPaintOpPresetSP();
}

void KisPaintopBox::setPresetPicker(QWidget *picker)
{
    if (!picker) return;
    // the button owns its popup: the old chooser is deleted with its frame
    m_presetSelectorPopupButton->setPopupWidget(picker);
    if (m_showPresetsAction) {
        // the shortcut also closes the picker again while it is open
        picker->addAction(m_showPresetsAction);
    }
}

void KisPaintopBox::hidePresetPicker()
{
    m_presetSelectorPopupButton->hidePopupWidget();
}

void KisPaintopBox::setPresetTipRenderer(const PresetTipRenderer &renderer)
{
    m_presetTipRenderer = renderer;
    updateTipButton();
}

void KisPaintopBox::updateTipButton()
{
    if (!m_presetSelectorPopupButton) return;
    KisPaintOpPresetSP preset = m_resourceProvider ? m_resourceProvider->currentPreset() : KisPaintOpPresetSP();
    QImage tip;
    if (preset && m_presetTipRenderer) {
        const qreal dpr = m_presetSelectorPopupButton->devicePixelRatioF();
        tip = m_presetTipRenderer(preset, QSize(qRound(26 * dpr), qRound(20 * dpr)));
        tip.setDevicePixelRatio(dpr);
    }
    // a null image paints a soft round dot
    m_presetSelectorPopupButton->setThumbnail(tip);
}

void KisPaintopBox::showPresetPickerAt(const QPoint &globalPos)
{
    m_presetSelectorPopupButton->showPopupWidgetAt(globalPos);
}

void KisPaintopBox::applyStampTool(const QString &toolId)
{
    const QString newStamp = stampKeyFor(toolId);
    const bool isStamp = !newStamp.isEmpty();
    if (newStamp == m_stampTool) return;

    if (m_stampTool.isEmpty()) {
        m_presetBeforeStamp = m_resourceProvider->currentPreset();
    }
    m_stampTool = newStamp;

    if (isStamp) {
        KisPaintOpPresetSP preset = stampPreset(toolId);
        if (preset) {
            setCurrentPaintop(preset);
        }
    } else if (m_presetBeforeStamp) {
        // the pattern stamp's brush must not become the pixel engine's
        // remembered preset for the Brush tool
        for (auto it = m_paintOpPresetMap.begin(); it != m_paintOpPresetMap.end();) {
            if (isStampPreset(it.value())) {
                it = m_paintOpPresetMap.erase(it);
            } else {
                ++it;
            }
        }
        KisPaintOpPresetSP previous = m_presetBeforeStamp;
        m_presetBeforeStamp.clear();
        setCurrentPaintop(previous);
    }
    syncOptionsBar();
}

void KisPaintopBox::setStampToolTip(KisPaintOpPresetSP source)
{
    KisPaintOpPresetSP stamp = m_resourceProvider->currentPreset();
    if (!source || !stamp || !stamp->settings() || !source->settings()) return;
    const QString tip = source->settings()->getString(QStringLiteral("brush_definition"));
    if (tip.isEmpty()) {
        m_viewManager->showFloatingMessage(i18n("This brush has no tip the stamp tools can use"), QIcon());
        return;
    }
    stamp->settings()->setProperty(QStringLiteral("brush_definition"), tip);
    stamp->settings()->setPaintOpSize(source->settings()->paintOpSize());
    m_presetsEditor->readOptionSetting(stamp->settings());
    m_presetsEditor->resourceSelected(stamp);
    syncOptionsBar();
}

void KisPaintopBox::syncStampOptions()
{
    if (!m_obCloneGroup) return;
    // a tool with its own bar keeps the painting controls hidden
    if (m_obActiveToolBar || m_obSelectionShown) return;
    const bool clone = m_stampTool == CloneStampToolId;
    const bool pattern = m_stampTool == PatternStampToolId;
    m_obCloneGroup->setVisible(clone);
    m_obPatternGroup->setVisible(pattern);
    for (QWidget *w : m_obBrushOnly) {
        w->setVisible(!clone && !pattern);
    }

    KisPaintOpPresetSP preset = m_resourceProvider->currentPreset();
    if (!preset || !preset->settings()) return;
    KisPaintOpSettingsSP settings = preset->settings();
    if (clone) {
        KisSignalsBlocker b(m_obCloneAligned, m_obCloneSample);
        m_obCloneAligned->setChecked(!settings->getBool(CloneResetSourceKey, false));
        m_obCloneSample->setCurrentIndex(settings->getBool(CloneFromAllLayersKey, false) ? 2 : 0);
    }
    if (pattern) {
        KisSignalsBlocker b(m_obPatternAligned);
        m_obPatternAligned->setChecked(settings->getString(ColorSourceKey) != QLatin1String("pattern"));
    }
}

void KisPaintopBox::setPresetOption(const QString &property, bool on)
{
    KisPaintOpPresetSP preset = m_resourceProvider->currentPreset();
    if (!preset || !preset->settings()) return;
    preset->settings()->setProperty(property, on);
    m_presetsEditor->readOptionSetting(preset->settings());
    m_presetsEditor->resourceSelected(preset);
}

void KisPaintopBox::setSmoothingPercent(qreal percent)
{
    // 0% paints the raw stroke; higher values average more of the stroke.
    // The window grows with the square of the percentage so the low end
    // stays close to the pen like the classic editor's: 10% is 3 px,
    // 50% is 75 px, 100% is 300 px. A wide window makes the stroke trail
    // the cursor, which reads as lag.
    const qreal window = 300.0 * (percent / 100.0) * (percent / 100.0);
    KisConfig cfg(false);
    cfg.writeEntry(SmoothingPercentKey, percent);
    if (percent <= 0) {
        cfg.setLineSmoothingType(KisSmoothingOptions::NO_SMOOTHING);
    } else {
        if (!(cfg.lineSmoothingType() == KisSmoothingOptions::STABILIZER && cfg.lineSmoothingUseDelayDistance())) {
            cfg.setLineSmoothingType(KisSmoothingOptions::WEIGHTED_SMOOTHING);
        }
        cfg.setLineSmoothingDistanceMin(window);
        cfg.setLineSmoothingDistanceMax(window);
        cfg.setLineSmoothingDelayDistance(qMax(5.0, percent));
    }
    KisSmoothingOptions::reloadAllFromConfig();
}


KisPaintSymmetryDecoration *KisPaintopBox::symmetryDecoration() const
{
    if (!m_viewManager || !m_viewManager->canvasBase()) return nullptr;
    KisCanvasDecorationSP deco = m_viewManager->canvasBase()->decoration(KisPaintSymmetryDecoration::Id);
    return qobject_cast<KisPaintSymmetryDecoration *>(deco.data());
}

void KisPaintopBox::syncSymmetryButton()
{
    if (!m_obSymmetry) return;
    KisImageSP image = m_viewManager ? KisImageSP(m_viewManager->image()) : KisImageSP();
    const bool on = image && KisPaintSymmetryDocument::active(image).isOn();
    // the butterfly stays pressed while a symmetry paints, like Photoshop's
    m_obSymmetry->setCheckable(true);
    m_obSymmetry->setChecked(on);
}

void KisPaintopBox::chooseSymmetry(KisPaintSymmetry::Kind kind, bool askSegments)
{
    KisImageSP image = m_viewManager ? KisImageSP(m_viewManager->image()) : KisImageSP();
    if (!image) return;

    int segments = 5;
    if (askSegments) {
        KisConfig cfg(true);
        const bool mandala = kind == KisPaintSymmetry::Mandala;
        const QString key = mandala ? QStringLiteral("ImageStudioMandalaSegments") : QStringLiteral("ImageStudioRadialSegments");
        KConfigGroup group = KSharedConfig::openConfig()->group(QStringLiteral("ImageStudioSymmetry"));

        QDialog dlg(this);
        dlg.setWindowTitle(mandala ? i18n("Mandala Symmetry") : i18n("Radial Symmetry"));
        QHBoxLayout *row = new QHBoxLayout(&dlg);
        QFormLayout *form = new QFormLayout;
        QSpinBox *count = new QSpinBox(&dlg);
        count->setRange(2, mandala ? 10 : 12);
        count->setValue(group.readEntry(key, mandala ? 8 : 5));
        form->addRow(i18n("Segment Count:"), count);
        row->addLayout(form);
        QVBoxLayout *buttons = new QVBoxLayout;
        QPushButton *ok = new QPushButton(i18n("OK"), &dlg);
        QPushButton *cancel = new QPushButton(i18n("Cancel"), &dlg);
        ok->setDefault(true);
        connect(ok, &QPushButton::clicked, &dlg, &QDialog::accept);
        connect(cancel, &QPushButton::clicked, &dlg, &QDialog::reject);
        buttons->addWidget(ok);
        buttons->addWidget(cancel);
        buttons->addStretch();
        row->addLayout(buttons);
        row->setSizeConstraint(QLayout::SetFixedSize);
        count->selectAll();
        if (dlg.exec() != QDialog::Accepted) return;
        segments = count->value();
        group.writeEntry(key, segments);
    }

    // Krita's own mirror axes would paint a second set of copies
    if (m_hMirrorAction) m_hMirrorAction->setChecked(false);
    if (m_vMirrorAction) m_vMirrorAction->setChecked(false);

    KisPaintSymmetryDocument::create(image, kind, segments);
    // like Photoshop, a new symmetry opens in Transform Symmetry so it can be placed
    if (KisPaintSymmetryDecoration *deco = symmetryDecoration()) {
        QTimer::singleShot(0, deco, [deco]() { deco->beginTransform(); });
    }
}

bool KisPaintopBox::isToolMemoryTool(const QString &toolId)
{
    static const QStringList tools = {
        QStringLiteral("KritaShape/KisToolBrush"),
        QStringLiteral("ImageStudioEraserTool"),
        QStringLiteral("ImageStudioPencilTool"),
        QStringLiteral("ImageStudioHistoryBrushTool"),
        QStringLiteral("ImageStudioMixerBrushTool"),
        QStringLiteral("ImageStudioColorReplacementTool"),
        QStringLiteral("ImageStudioBackgroundEraserTool"),
    };
    return tools.contains(toolId);
}

void KisPaintopBox::saveToolMemory(const QString &toolId)
{
    KisPaintOpPresetSP preset = m_resourceProvider->currentPreset();
    if (!preset) return;

    ToolBrushMemory m;
    m.preset = preset;
    m.presetName = preset->name();
    m.size = m_resourceProvider->size();
    m.opacity = m_resourceProvider->opacity();
    m.flow = m_resourceProvider->flow();
    m.compositeOp = m_resourceProvider->currentCompositeOp();
    KisConfig readCfg(true);
    m.smoothing = readCfg.readEntry(SmoothingPercentKey, 10.0);
    m_toolMemory[toolId] = m;

    KConfigGroup group = KSharedConfig::openConfig()->group(QStringLiteral("ImageStudioToolBrushes"));
    const QString prefix = toolId + QLatin1Char('/');
    group.writeEntry(prefix + QStringLiteral("preset"), m.presetName);
    group.writeEntry(prefix + QStringLiteral("size"), m.size);
    group.writeEntry(prefix + QStringLiteral("opacity"), m.opacity);
    group.writeEntry(prefix + QStringLiteral("flow"), m.flow);
    group.writeEntry(prefix + QStringLiteral("smoothing"), m.smoothing);
    group.writeEntry(prefix + QStringLiteral("mode"), m.compositeOp);
}

bool KisPaintopBox::restoreToolMemory(const QString &toolId)
{
    auto it = m_toolMemory.find(toolId);
    if (it == m_toolMemory.end()) {
        // first use this session: read what the tool had last time
        KConfigGroup group = KSharedConfig::openConfig()->group(QStringLiteral("ImageStudioToolBrushes"));
        const QString prefix = toolId + QLatin1Char('/');
        const QString name = group.readEntry(prefix + QStringLiteral("preset"), QString());
        KisPaintOpPresetResourceServer *rserver = KisResourceServerProvider::instance()->paintOpPresetServer();
        KisConfig readCfg(true);
        ToolBrushMemory m;
        m.smoothing = readCfg.readEntry(SmoothingPercentKey, 10.0);

        if (!name.isEmpty()) {
            m.preset = rserver->resource("", "", name);
            if (!m.preset) return false;
            m.presetName = name;
            m.size = group.readEntry(prefix + QStringLiteral("size"), m.preset->settings() ? m.preset->settings()->paintOpSize() : 10.0);
            m.opacity = group.readEntry(prefix + QStringLiteral("opacity"), 1.0);
            m.flow = group.readEntry(prefix + QStringLiteral("flow"), 1.0);
            m.smoothing = group.readEntry(prefix + QStringLiteral("smoothing"), m.smoothing);
            m.compositeOp = group.readEntry(prefix + QStringLiteral("mode"), QString());
        } else if (toolId == QLatin1String("ImageStudioEraserTool")) {
            // a fresh Eraser starts as a hard round brush at full opacity
            // and flow, like the classic editor's, not as a copy of the Brush
            findDefaultPresets();
            m.preset = rserver->resource("", "", m_eraserName);
            if (!m.preset) return false;
            m.presetName = m.preset->name();
            m.size = m.preset->settings() ? m.preset->settings()->paintOpSize() : 0.0;
        } else if (toolId == PencilToolId || toolId == MixerToolId || toolId == ColorReplacementToolId) {
            // a fresh Pencil starts hard and aliased, a fresh Mixer Brush
            // with a wet paint brush, a fresh Color Replacement in Color mode
            const QString start = toolId == PencilToolId ? QStringLiteral("u) Pixel Art")
                                : toolId == MixerToolId ? QStringLiteral("Wet Paint")
                                : QStringLiteral("Hard Round");
            m.preset = rserver->resource("", "", start);
            if (!m.preset) m.preset = m_resourceProvider->currentPreset();
            if (!m.preset) return false;
            m.presetName = m.preset->name();
            m.size = m.preset->settings() ? m.preset->settings()->paintOpSize() : 0.0;
            if (toolId == ColorReplacementToolId) m.compositeOp = COMPOSITE_COLOR;
        } else {
            // never used: start from the current brush and remember it
            return false;
        }
        it = m_toolMemory.insert(toolId, m);
    }

    const ToolBrushMemory m = it.value();
    if (!m.preset) return false;

    m_restoringToolMemory = true;
    if (m_resourceProvider->currentPreset() != m.preset) {
        setCurrentPaintop(m.preset);
    }
    if (m.size > 0) {
        m_resourceProvider->setSize(m.size);
    }
    m_resourceProvider->setOpacity(m.opacity);
    m_resourceProvider->setFlow(m.flow);
    if (!m.compositeOp.isEmpty()) {
        updateCompositeOp(m.compositeOp);
    }
    if (m_obSmoothing) {
        m_obSmoothing->setValue(m.smoothing);
    }
    setSmoothingPercent(m.smoothing);
    m_restoringToolMemory = false;

    syncOptionsBar();
    return true;
}

// ---------------------------------------------------------------------------
// ImageStudio: the options bars of every other tool (KisToolOptionsBar)

namespace {
QString barForTool(const QString &id)
{
    static const QHash<QString, QString> table = {
        {DodgeToolId, "dodge"}, {BurnToolId, "burn"}, {SpongeToolId, "sponge"},
        {BlurToolId, "blur"}, {SharpenToolId, "sharpen"}, {SmudgeToolId, "smudge"},
        {"KritaShape/KisToolSmartPatch", "spothealing"},
        {"KisToolCrop", "crop"},
        {"KritaSelected/KisToolColorSampler", "eyedropper"},
        {"KritaShape/KisToolMeasure", "ruler"},
        {"KritaFill/KisToolGradient", "gradient"},
        {"KritaFill/KisToolFill", "fill"},
        {"KisToolEncloseAndFill", "fillextra"},
        {"KritaShape/KisToolLazyBrush", "fillextra"},
        {"KisToolPath", "pen"},
        {"KisToolPencil", "freeformpen"},
        {"PathAddAnchorTool", "anchor"}, {"PathDeleteAnchorTool", "anchor"}, {"PathConvertPointTool", "anchor"},
        {"InteractionTool", "pathselect"}, {"PathTool", "pathselect"},
        {"KritaShape/KisToolRectangle", "rectangle"},
        {"KritaShape/KisToolEllipse", "ellipse"},
        {"ImageStudioPolygonTool", "polygon"},
        {"ImageStudioCustomShapeTool", "custom"},
        {"KisToolPolygon", "extra"},
        {"KritaShape/KisToolLine", "line"},
        {"PanTool", "hand"},
        {"ZoomTool", "zoom"},
        {"ImageStudioRotateViewTool", "rotateview"},
        {"ImageStudioArtboardTool", "artboard"},
        {"ImageStudioFrameTool", "frame"},
        {"KisToolSelectMagnetic", "magnetic"},
        {"KisAssistantTool", "extra"}, {"ToolReferenceImages", "extra"}, {"KritaShape/KisToolKnife", "extra"},
        {"KarbonCalligraphyTool", "extra"}, {"KisToolPolyline", "extra"},
    };
    return table.value(id);
}

/// the shape tools' bars (Shape / Path / Pixels list, Fill, Stroke, W/H)
bool isShapeBar(const QString &barId)
{
    return barId == "rectangle" || barId == "ellipse" || barId == "polygon" || barId == "line" || barId == "custom";
}

/// the custom shape as the picker button's picture
QImage customShapeSwatch(const QString &id, const QSize &size)
{
    QImage img(size, QImage::Format_ARGB32_Premultiplied);
    img.fill(QColor(0x3a, 0x3a, 0x3a));
    QPainter p(&img);
    const int side = qMin(size.width(), size.height()) - 2;
    const QPixmap pm = KisShapeLayerUtils::customShapeIcon(id).pixmap(side, side);
    p.drawPixmap((size.width() - side) / 2, (size.height() - side) / 2, pm);
    p.end();
    return img;
}

/// bars that follow the painting bar's tool preset, brush tip and Brush Settings
bool isBrushBar(const QString &barId)
{
    return barId == "dodge" || barId == "burn" || barId == "sponge" || barId == "blur"
        || barId == "sharpen" || barId == "smudge" || barId == "spothealing";
}

KConfigGroup retouchConfig()
{
    return KSharedConfig::openConfig()->group(QStringLiteral("ImageStudioRetouch"));
}

QVariant retouchDefault(const QString &key)
{
    static const QHash<QString, QVariant> defaults = {
        {"range", 1}, {"exposure", 50.0}, {"protectTones", true}, {"mode", 0}, {"flow", 50.0},
        {"vibrance", true}, {"strength", 50.0}, {"protectDetail", true}, {"fingerPainting", false},
        {"sampleAllLayers", false}, {"airbrush", false}, {"pressureSize", false},
    };
    return defaults.value(key);
}

QVariant retouchValue(const QString &barId, const QString &key)
{
    const QVariant def = retouchDefault(key);
    const QString entry = barId + QLatin1Char('/') + key;
    KConfigGroup cfg = retouchConfig();
    if (!cfg.hasKey(entry)) return def;
    if (def.userType() == QMetaType::Bool) return cfg.readEntry(entry, def.toBool());
    if (def.userType() == QMetaType::Int) return cfg.readEntry(entry, def.toInt());
    return cfg.readEntry(entry, def.toDouble());
}

const QStringList RetouchKeys = {"range", "exposure", "protectTones", "mode", "flow", "vibrance", "strength",
                                 "protectDetail", "fingerPainting", "sampleAllLayers", "airbrush",
                                 "pressureSize"};

/// the Blur, Sharpen and Smudge Mode list, in the bar's order
QString retouchCompositeOp(int mode)
{
    switch (mode) {
    case 1: return COMPOSITE_DARKEN;
    case 2: return COMPOSITE_LIGHTEN;
    case 3: return COMPOSITE_HUE;
    case 4: return COMPOSITE_SATURATION;
    case 5: return COMPOSITE_COLOR;
    case 6: return COMPOSITE_LUMINIZE;
    default: return COMPOSITE_OVER;
    }
}

void setFilter(KisPaintOpSettingsSP settings, const QString &filterId, const QVariantHash &values)
{
    KisFilterSP filter = KisFilterRegistry::instance()->value(filterId);
    if (!filter) return;
    KisFilterConfigurationSP config = filter->defaultConfiguration(KisGlobalResourcesInterface::instance());
    for (auto it = values.begin(); it != values.end(); ++it) {
        config->setProperty(it.key(), it.value());
    }
    settings->setProperty(QStringLiteral("Filter/id"), filterId);
    settings->setProperty(QStringLiteral("Filter/configuration"), config->toXML());
}

QVariant toolBarOption(QObject *tool, const QString &key)
{
    QVariant result;
    if (tool) {
        QMetaObject::invokeMethod(tool, "barOption", Q_RETURN_ARG(QVariant, result), Q_ARG(QString, key));
    }
    return result;
}

void setToolBarOption(QObject *tool, const QString &key, const QVariant &value)
{
    if (tool) {
        QMetaObject::invokeMethod(tool, "setBarOption", Q_ARG(QString, key), Q_ARG(QVariant, value));
    }
}

KConfigGroup barConfig()
{
    return KSharedConfig::openConfig()->group(QStringLiteral("ImageStudioOptionsBars"));
}
}

KisToolOptionsBar *KisPaintopBox::toolOptionsBar(const QString &barId)
{
    if (KisToolOptionsBar *bar = m_obToolBars.value(barId)) return bar;
    KisToolOptionsBar *bar = KisToolOptionsBar::create(barId, this);
    if (!bar) return nullptr;
    bar->hide();
    // the retouching bars follow Brush Settings, the magnetic fields the
    // selection bar, the rest take the painting controls' place
    QWidget *after = isBrushBar(barId) ? static_cast<QWidget *>(m_brushEditorPopupButton)
                   : barId == "magnetic" ? static_cast<QWidget *>(m_obSelection)
                   : static_cast<QWidget *>(m_obMove);
    m_layout->insertWidget(m_layout->indexOf(after) + 1, bar, barId == "magnetic" ? 0 : 1);
    m_obToolBars.insert(barId, bar);

    // pickers the bar leaves to its owner
    if (QToolButton *b = bar->button("gradient")) {
        QMenu *menu = b->menu();
        KisGradientChooser *chooser = new KisGradientChooser(menu);
        chooser->setMinimumSize(360, 300);
        QWidgetAction *wa = new QWidgetAction(menu);
        wa->setDefaultWidget(chooser);
        menu->addAction(wa);
        connect(chooser, &KisGradientChooser::resourceSelected, this, [this](KoResourceSP gradient) {
            m_resourceProvider->slotGradientActivated(gradient);
        });
        connect(menu, &QMenu::aboutToShow, this, [this, chooser]() {
            if (KoAbstractGradientSP g = m_resourceProvider->currentGradient()) chooser->setCurrentResource(g);
        });
        auto update = [bar](KoAbstractGradientSP g) {
            if (g) bar->setSwatch("gradient", g->generatePreview(126, 16));
        };
        connect(m_resourceProvider, &KisCanvasResourceProvider::sigGradientChanged, bar, update);
        update(m_resourceProvider->currentGradient());
    }
    if (QToolButton *b = bar->button("pattern")) {
        QMenu *menu = b->menu();
        KisPatternChooser *chooser = new KisPatternChooser(menu);
        chooser->setMinimumSize(360, 300);
        QWidgetAction *wa = new QWidgetAction(menu);
        wa->setDefaultWidget(chooser);
        menu->addAction(wa);
        connect(chooser, &KisPatternChooser::resourceSelected, this, [this, menu](KoResourceSP pattern) {
            m_resourceProvider->slotPatternActivated(pattern);
            menu->hide();
        });
        auto update = [bar](KoPatternSP p) {
            if (p) bar->setSwatch("pattern", p->pattern());
        };
        connect(m_resourceProvider, &KisCanvasResourceProvider::sigPatternChanged, bar, update);
        update(m_resourceProvider->currentPattern());
    }

    // what is not built yet stays greyed, in every bar that shows it
    for (const QString &key : {"protectTones", "vibrance", "transparency", "deleteCropped", "contentAware",
                               "straighten", "measurementScale", "makeMask", "pathSettings", "alignEdges", "scrollAll",
                               "resizeWindows", "zoomAll", "scrubby", "rotateAll", "pressureWidth",
                               "constrainDragging", "selectFrom", "cropSettings"}) {
        if (bar->hasOption(key)) bar->setOptionEnabled(key, false);
    }
    if (barId == "blur" || barId == "sharpen" || barId == "smudge" || barId == "spothealing") {
        bar->setOptionEnabled("sampleAllLayers", false);
    }
    if (barId == "spothealing") {
        bar->setOptionEnabled("angle", false);
        bar->setOptionEnabled("pressureSize", false);
    }
    if (barId == "scrubby" || bar->hasOption("scrubby")) bar->setOption("scrubby", false);
    if (barId == "eyedropper") {
        for (int i : {1, 3, 4}) bar->setItemEnabled("sample", i, false);
    }
    if (barId == "crop") {
        for (int i = 2; i < 6; ++i) bar->setItemEnabled("overlay", i, false);
        bar->setItemEnabled("overlayShow", 1, false);
    }
    if (barId == "pen" || barId == "freeformpen" || barId == "pathselect" || isShapeBar(barId)) {
        setupShapeBarPopups(bar);
    }
    if (barId == "freeformpen") {
        for (const QString &key : {"toolMode", "makeSelection", "magnetic", "makeShape"}) bar->setOptionEnabled(key, false);
        bar->setOptionVisible("shapeGroup", false);
        for (const QString &key : {"pathOperations", "pathAlignment", "pathArrangement"}) bar->setOptionEnabled(key, false);
    }
    if (barId == "pathselect") {
        // the path selection tools don't edit shape components yet
        for (const QString &key : {"pathOperations", "pathAlignment", "pathArrangement"}) bar->setOptionEnabled(key, false);
    }
    if (isShapeBar(barId)) {
        // still to come: anti-alias choice, fixed / proportional sizes,
        // From Center as a setting (Alt works), arrowheads
        bar->setOptionEnabled("antiAlias", false);
        if (bar->hasOption("constraint")) {
            bar->setItemEnabled("constraint", 2, false);
            bar->setItemEnabled("constraint", 3, false);
        }
        for (const QString &key : {"fromCenter", "arrowStart", "arrowEnd"}) {
            if (bar->hasOption(key)) bar->setOptionEnabled(key, false);
        }
    }
    return bar;
}

void KisPaintopBox::lendModeControls(KisToolOptionsBar *bar)
{
    QWidget *slot = bar ? bar->modeSlot() : nullptr;
    if (!slot || m_obModeLent) return;
    QHBoxLayout *l = static_cast<QHBoxLayout *>(slot->layout());
    if (l->count() == 0) {
        // label and list, a rule, then Opacity, as in the painting bar
        QWidget *mode = new QWidget(slot);
        QHBoxLayout *ml = new QHBoxLayout(mode);
        ml->setContentsMargins(0, 0, 0, 0);
        ml->setSpacing(l->spacing());
        mode->setObjectName("modeHolder");
        l->addWidget(mode);
        l->addSpacing(4);
        l->addWidget(KisOptionsBar::makeSeparator(slot));
        l->addSpacing(4);
        QWidget *opacity = new QWidget(slot);
        QHBoxLayout *ol = new QHBoxLayout(opacity);
        ol->setContentsMargins(0, 0, 0, 0);
        opacity->setObjectName("opacityHolder");
        l->addWidget(opacity);
    }
    QWidget *mode = slot->findChild<QWidget *>("modeHolder");
    QWidget *opacity = slot->findChild<QWidget *>("opacityHolder");
    mode->layout()->addWidget(m_obModeLabel);
    mode->layout()->addWidget(m_cmbCompositeOp);
    opacity->layout()->addWidget(m_obOpacity);
    for (QWidget *w : {static_cast<QWidget *>(m_obModeLabel), static_cast<QWidget *>(m_cmbCompositeOp),
                       static_cast<QWidget *>(m_obOpacity)}) {
        w->show();
    }
    m_obModeLent = true;
}

void KisPaintopBox::takeBackModeControls()
{
    if (!m_obModeLent) return;
    m_layout->insertWidget(m_layout->indexOf(m_obModeAnchor) + 1, m_obModeLabel);
    m_layout->insertWidget(m_layout->indexOf(m_obModeAnchor) + 2, m_cmbCompositeOp);
    m_layout->insertWidget(m_layout->indexOf(m_obOpacityAnchor) + 1, m_obOpacity);
    m_obModeLent = false;
}

void KisPaintopBox::leaveToolOptionsBar()
{
    if (KoToolManager::instance()->isTemporarySwitch()) return;
    if (!m_obActiveToolBar) return;

    for (const QMetaObject::Connection &c : qAsConst(m_obToolBarConnections)) {
        disconnect(c);
    }
    m_obToolBarConnections.clear();

    takeBackModeControls();
    if (m_obShapeRefresh) m_obShapeRefresh->stop();
    m_obShapeBar = nullptr;
    m_obActiveToolBar->hide();
    const bool magnetic = m_obActiveToolBar->barId() == "magnetic";
    m_obActiveToolBar = nullptr;
    if (!magnetic) {
        for (const QPointer<QWidget> &w : qAsConst(m_obHiddenForToolBar)) {
            if (w) w->show();
        }
    }
    m_obHiddenForToolBar.clear();
}

void KisPaintopBox::enterToolOptionsBar(const QString &toolId)
{
    if (KoToolManager::instance()->isTemporarySwitch()) return;
    if (!m_viewManager->canvasBase()) return;
    const QString barId = barForTool(toolId);
    if (barId.isEmpty()) return;
    KisToolOptionsBar *bar = toolOptionsBar(barId);
    if (!bar) return;

    if (barId != "magnetic") {
        // hide the painting controls; the retouching tools keep the brush tip
        const bool brushBar = isBrushBar(barId);
        for (const QPointer<QWidget> &w : qAsConst(m_obPaintingWidgets)) {
            if (!w || w->isHidden()) continue;
            if (brushBar && (w == m_presetSelectorPopupButton || w == m_brushEditorPopupButton)) continue;
            w->hide();
            m_obHiddenForToolBar << w;
        }
        // the stamp groups are not in the painting list
        for (QWidget *w : {m_obCloneGroup, m_obPatternGroup}) {
            if (w && !w->isHidden()) {
                w->hide();
                m_obHiddenForToolBar << w;
            }
        }
    }
    m_obActiveToolBar = bar;
    lendModeControls(bar);
    bar->show();
    // the bar's lists drop down below their box, as in the classic editor
    KisOptionsBar::makeListsDropDown(bar);
    connectToolOptionsBar(toolId, bar);
}

void KisPaintopBox::applyRetouchSettings(const QString &toolId)
{
    KisPaintOpPresetSP preset = m_retouchPresets.value(toolId);
    if (!preset || !preset->settings()) return;
    KisPaintOpSettingsSP settings = preset->settings();
    const QString bar = barForTool(toolId);
    auto v = [bar](const QString &key) { return retouchValue(bar, key); };

    if (bar == "dodge" || bar == "burn") {
        setFilter(settings, bar, {{"type", v("range").toInt()}, {"exposure", v("exposure").toReal() / 100.0}});
    } else if (bar == "sponge") {
        const int amount = qRound(v("flow").toReal()) * (v("mode").toInt() == 0 ? -1 : 1);
        setFilter(settings, "hsvadjustment", {{"h", 0}, {"s", amount}, {"v", 0}, {"type", 1},
                                              {"colorize", false}, {"compatibilityMode", false}});
    } else if (bar == "blur") {
        setFilter(settings, "gaussian blur", {{"horizRadius", 3.0}, {"vertRadius", 3.0}, {"lockAspect", true}});
    } else if (bar == "sharpen") {
        setFilter(settings, "unsharp", {{"halfSize", 2.0}, {"amount", 0.6}, {"threshold", 0},
                                        {"lightnessOnly", v("protectDetail").toBool()}});
    } else if (bar == "smudge") {
        settings->setProperty(QStringLiteral("SmudgeRateValue"), v("strength").toReal() / 100.0);
        const bool finger = v("fingerPainting").toBool();
        settings->setProperty(QStringLiteral("PressureColorRate"), finger);
        settings->setProperty(QStringLiteral("ColorRateValue"), finger ? 0.5 : 0.0);
    }
    if (bar == "blur" || bar == "sharpen" || bar == "smudge") {
        settings->setPaintOpCompositeOp(retouchCompositeOp(v("mode").toInt()));
    } else {
        settings->setPaintOpCompositeOp(COMPOSITE_OVER);
    }
    settings->setProperty(AIRBRUSH_ENABLED, v("airbrush").toBool());
    settings->setProperty(QStringLiteral("PressureSize"), v("pressureSize").toBool());

    if (preset == m_resourceProvider->currentPreset()) {
        m_presetsEditor->readOptionSetting(settings);
        m_presetsEditor->resourceSelected(preset);
    }
}

void KisPaintopBox::applyRetouchResources(const QString &toolId)
{
    const QString bar = barForTool(toolId);
    // Strength is how much of the blurred or sharpened result goes in
    const bool strengthIsOpacity = bar == "blur" || bar == "sharpen";
    m_resourceProvider->setOpacity(strengthIsOpacity ? retouchValue(bar, "strength").toReal() / 100.0 : 1.0);
    m_resourceProvider->setFlow(1.0);
    if (KisPaintOpPresetSP preset = m_retouchPresets.value(toolId)) {
        updateCompositeOp(preset->settings()->paintOpCompositeOp());
    }
}

KisPaintOpPresetSP KisPaintopBox::retouchPreset(const QString &toolId)
{
    if (KisPaintOpPresetSP preset = m_retouchPresets.value(toolId)) return preset;
    const KoID engine(toolId == SmudgeToolId ? QStringLiteral("colorsmudge") : QStringLiteral("filter"));
    if (!KisPaintOpRegistry::instance()->get(engine.id())) return KisPaintOpPresetSP();
    KisPaintOpPresetSP preset = defaultPreset(engine);
    if (!preset || !preset->settings()) return KisPaintOpPresetSP();
    if (KoToolFactoryBase *factory = KoToolRegistry::instance()->value(toolId)) {
        preset->setName(factory->toolTip());
    }
    preset->settings()->setPaintOpSize(40);
    preset->settings()->setPaintOpOpacity(1.0);
    m_retouchPresets.insert(toolId, preset);
    applyRetouchSettings(toolId);
    return preset;
}

void KisPaintopBox::applyCropPreset(KisToolOptionsBar *bar, QObject *tool)
{
    if (!tool) return;
    const int preset = bar->option("ratioPreset").toInt();
    const int w = bar->option("cropWidth").toInt();
    const int h = bar->option("cropHeight").toInt();
    const bool pixels = preset == 1 || preset >= 8;
    bar->setOptionVisible("resolution", preset == 1 || preset >= 9);
    tool->setProperty("lockRatio", false);
    tool->setProperty("lockWidth", false);
    tool->setProperty("lockHeight", false);
    if (pixels) {
        if (w > 0) {
            tool->setProperty("cropWidth", w);
            tool->setProperty("lockWidth", true);
        }
        if (h > 0) {
            tool->setProperty("cropHeight", h);
            tool->setProperty("lockHeight", true);
        }
    } else if (w > 0 && h > 0) {
        tool->setProperty("ratio", qreal(w) / qreal(h));
        tool->setProperty("lockRatio", true);
    }
    KConfigGroup cfg = barConfig();
    cfg.writeEntry("cropPreset", preset);
    cfg.writeEntry("cropWidth", w);
    cfg.writeEntry("cropHeight", h);
}

void KisPaintopBox::connectToolOptionsBar(const QString &toolId, KisToolOptionsBar *bar)
{
    KoToolBase *toolBase = KoToolManager::instance()->toolById(m_viewManager->canvasBase(), toolId);
    QPointer<QObject> tool(toolBase);
    const QString barId = bar->barId();
    auto on = [this, bar](std::function<void(const QString &, const QVariant &)> fn) {
        m_obToolBarConnections << connect(bar, &KisToolOptionsBar::optionChanged, this, fn);
    };
    auto onAction = [this, bar](std::function<void(const QString &)> fn) {
        m_obToolBarConnections << connect(bar, &KisToolOptionsBar::actionTriggered, this, fn);
    };
    auto triggerAction = [this](const char *name) {
        if (QAction *a = m_viewManager->actionManager()->actionByName(QString::fromLatin1(name))) a->trigger();
    };

    if (isRetouchTool(toolId)) {
        for (const QString &key : RetouchKeys) {
            if (bar->hasOption(key)) bar->setOption(key, retouchValue(barId, key));
        }
        // the angle is the brush's own, shared with the painting bar
        qreal angle = fmod(m_resourceProvider->brushRotation(), 360.0);
        if (angle > 180.0) angle -= 360.0;
        bar->setOption("angle", angle);
        applyRetouchResources(toolId);
        on([this, toolId, barId](const QString &key, const QVariant &value) {
            if (key == "angle") {
                const qreal a = value.toReal();
                m_resourceProvider->setBrushRotation(a < 0 ? a + 360.0 : a);
                return;
            }
            retouchConfig().writeEntry(barId + QLatin1Char('/') + key, value);
            applyRetouchSettings(toolId);
            applyRetouchResources(toolId);
        });
        return;
    }

    if (barId == "crop") {
        KConfigGroup cfg = barConfig();
        bar->setOption("ratioPreset", cfg.readEntry("cropPreset", 0));
        bar->setOption("cropWidth", cfg.readEntry("cropWidth", 0));
        bar->setOption("cropHeight", cfg.readEntry("cropHeight", 0));
        const int decoration = tool ? tool->property("decoration").toInt() : 1;
        bar->setOption("overlay", decoration == 2 ? 1 : 0);
        bar->setOption("overlayShow", decoration == 0 ? 2 : 0);
        bar->setOptionVisible("cancel", true);
        bar->setOptionVisible("commit", true);
        applyCropPreset(bar, tool);
        on([this, bar, tool](const QString &key, const QVariant &value) {
            if (key == "ratioPreset") {
                static const QList<QSize> sizes = {{0, 0}, {0, 0}, {0, 0}, {1, 1}, {4, 5}, {5, 7}, {2, 3}, {16, 9},
                                                   {0, 0}, {1200, 1500}, {2550, 3300}, {1024, 768},
                                                   {1280, 800}, {1366, 768}};
                static const QList<int> resolutions = {0, 300, 0, 0, 0, 0, 0, 0, 0, 300, 300, 92, 113, 135};
                const int i = value.toInt();
                QSize size = sizes.value(i);
                if ((i == 2 || i == 8) && m_viewManager->image()) {
                    size = m_viewManager->image()->bounds().size();
                }
                if (i != 1) {
                    bar->setOption("cropWidth", size.width());
                    bar->setOption("cropHeight", size.height());
                }
                if (resolutions.value(i) > 0) bar->setOption("resolution", resolutions.value(i));
            } else if (key == "overlay" || key == "overlayShow") {
                const bool never = bar->option("overlayShow").toInt() == 2;
                if (tool) tool->setProperty("decoration", never ? 0 : (bar->option("overlay").toInt() == 1 ? 2 : 1));
                return;
            }
            applyCropPreset(bar, tool);
        });
        onAction([this, bar, tool](const QString &key) {
            if (key == "swap" || key == "cycleOrientation") {
                const QVariant w = bar->option("cropWidth");
                bar->setOption("cropWidth", bar->option("cropHeight"));
                bar->setOption("cropHeight", w);
                applyCropPreset(bar, tool);
            } else if (key == "clear") {
                bar->setOption("ratioPreset", 0);
                bar->setOption("cropWidth", 0);
                bar->setOption("cropHeight", 0);
                applyCropPreset(bar, tool);
            } else if (key == "cycleOverlay") {
                bar->setOption("overlay", bar->option("overlay").toInt() == 0 ? 1 : 0);
                if (tool) tool->setProperty("decoration", bar->option("overlay").toInt() == 1 ? 2 : 1);
            } else if (key == "commit") {
                if (tool) QMetaObject::invokeMethod(tool, "crop");
            } else if (key == "cancel") {
                if (tool) QMetaObject::invokeMethod(tool, "requestStrokeCancellation");
            }
        });
        return;
    }

    if (barId == "pen" || isShapeBar(barId)) {
        connectShapeBar(toolId, bar, tool);
        return;
    }

    if (barId == "eyedropper" || barId == "gradient" || barId == "fill") {
        // these tools answer barOption / setBarOption themselves
        for (const QString &key : {"sampleSize", "sample", "shape", "reverse", "dither", "source", "tolerance",
                                   "antiAlias", "contiguous", "allLayers", "toolMode", "autoAddDelete"}) {
            if (!bar->hasOption(key)) continue;
            const QVariant v = toolBarOption(tool, key);
            if (v.isValid()) bar->setOption(key, v);
        }
        if (barId == "eyedropper") {
            KisConfig cfg(true);
            bar->setOption("samplingRing", cfg.colorSamplerPreviewStyle() != KisConfig::ColorSamplerPreviewStyle::None);
        }
        if (barId == "fill") bar->setOptionEnabled("pattern", bar->option("source").toInt() == 1);
        on([bar, tool](const QString &key, const QVariant &value) {
            if (key == "samplingRing") {
                KisConfig cfg(false);
                cfg.setColorSamplerPreviewStyle(value.toBool() ? KisConfig::ColorSamplerPreviewStyle::Circle
                                                               : KisConfig::ColorSamplerPreviewStyle::None);
                return;
            }
            setToolBarOption(tool, key, value);
            if (key == "source") bar->setOptionEnabled("pattern", value.toInt() == 1);
        });
        onAction([this, bar, triggerAction](const QString &key) {
            if (key == "gradient" || key == "pattern") {
                if (QToolButton *b = bar->button(key)) b->showMenu();
            } else if (key == "makeSelection") {
                triggerAction("is_path_to_selection");
            }
        });
        return;
    }

    if (barId == "ruler") {
        auto show = [bar](const QPointF &a, const QPointF &b) {
            const QPointF d = b - a;
            const bool empty = a == b;
            auto num = [empty](qreal v) { return empty ? QString() : QString::number(v, 'f', 1); };
            bar->setOption("x", num(a.x()));
            bar->setOption("y", num(a.y()));
            bar->setOption("w", num(d.x()));
            bar->setOption("h", num(d.y()));
            bar->setOption("a", empty ? QString() : QString::number(qRadiansToDegrees(std::atan2(-d.y(), d.x())), 'f', 1) + QStringLiteral("°"));
            bar->setOption("l1", num(std::hypot(d.x(), d.y())));
            bar->setOption("l2", QString());
            bar->setProperty("lineStart", a);
            bar->setProperty("lineEnd", b);
        };
        show(QPointF(), QPointF());
        if (tool) {
            // the measure tool lives in a plugin: reach its signal by name
            m_obToolBarConnections << connect(tool, SIGNAL(sigLineChanged(QPointF,QPointF)),
                                              bar, SLOT(setLine(QPointF,QPointF)));
        }
        m_obToolBarConnections << connect(bar, &KisToolOptionsBar::lineChanged, bar, show);
        onAction([this, bar, tool, show](const QString &key) {
            if (key == "clear") {
                if (tool) QMetaObject::invokeMethod(tool, "clearLine");
                show(QPointF(), QPointF());
            } else if (key == "straightenLayer") {
                const QPointF a = bar->property("lineStart").toPointF();
                const QPointF b = bar->property("lineEnd").toPointF();
                KisImageSP image = m_viewManager->image();
                KisNodeSP node = m_viewManager->activeNode();
                if (!image || !node || a == b) return;
                // level the line, or make it upright if it is closer to that
                qreal angle = qRadiansToDegrees(std::atan2(-(b.y() - a.y()), b.x() - a.x()));
                while (angle > 45.0) angle -= 90.0;
                while (angle < -45.0) angle += 90.0;
                image->rotateNode(node, qDegreesToRadians(angle), m_viewManager->selection());
                if (tool) QMetaObject::invokeMethod(tool, "clearLine");
                show(QPointF(), QPointF());
            }
        });
        return;
    }

    if (barId == "hand" || barId == "zoom") {
        if (barId == "zoom" && tool) {
            const QVariant zoomIn = tool->property("imageStudioZoomIn");
            bar->setOption("zoomOut", zoomIn.isValid() && !zoomIn.toBool() ? 1 : 0);
        }
        on([tool](const QString &key, const QVariant &value) {
            if (key == "zoomOut" && tool) tool->setProperty("imageStudioZoomIn", value.toInt() == 0);
        });
        onAction([this, triggerAction](const QString &key) {
            if (key == "zoom100") {
                triggerAction("zoom_to_100pct");
            } else if (key == "fitScreen") {
                triggerAction("zoom_to_fit");
            } else if (key == "fillScreen") {
                // fill the window: fit the side that leaves no empty band
                KisCanvas2 *canvas = m_viewManager->canvasBase();
                KisImageSP image = m_viewManager->image();
                if (!canvas || !image || !canvas->canvasWidget()) return;
                const QSizeF view = canvas->canvasWidget()->size();
                const QSizeF img = image->bounds().size();
                const bool imageWider = img.width() / img.height() > view.width() / view.height();
                triggerAction(imageWider ? "zoom_to_fit_height" : "zoom_to_fit_width");
            }
        });
        return;
    }

    if (barId == "artboard") {
        KisViewManager *vm = m_viewManager;
        if (QComboBox *sizeCombo = qobject_cast<QComboBox *>(bar->control("size"))) {
            if (sizeCombo->count() != IsArtboards::presets().size()) {
                QSignalBlocker blocker(sizeCombo);
                sizeCombo->clear();
                Q_FOREACH (const IsArtboards::Preset &p, IsArtboards::presets()) sizeCombo->addItem(p.name);
            }
        }
        auto current = [vm]() {
            return vm && vm->nodeManager() ? IsArtboards::artboardOf(vm->nodeManager()->activeNode())
                                           : KisGroupLayerSP();
        };
        auto sync = [bar, current]() {
            KisGroupLayerSP ab = current();
            for (const char *key : {"size", "width", "height", "swap", "portrait", "landscape"}) {
                bar->setOptionEnabled(QString::fromLatin1(key), bool(ab));
            }
            if (!ab) return;
            const QRect r = ab->artboardInfo().rect;
            bar->setOption("width", r.width());
            bar->setOption("height", r.height());
            bar->setOption("size", IsArtboards::presetIndex(r.size()));
        };
        sync();
        if (vm->nodeManager()) {
            m_obToolBarConnections << connect(vm->nodeManager(), &KisNodeManager::sigNodeActivated, bar, sync);
        }
        if (vm->image()) {
            m_obToolBarConnections << connect(vm->image().data(), &KisImage::sigNodeChanged, bar, sync);
        }
        bar->setOption("autoNest", IsArtboards::autoNestLayers());
        bar->setOption("autoSize", IsArtboards::autoSizeCanvas());
        {
            const KisArtboardInfo::BackgroundType bg = IsArtboards::newArtboardBackground();
            bar->setOption("newBackground", bg == KisArtboardInfo::Black ? 1 : bg == KisArtboardInfo::Transparent ? 2 : 0);
        }
        auto resize = [vm](KisGroupLayerSP ab, const QSize &size, const QString &presetName) {
            if (!ab || size.isEmpty()) return;
            KisArtboardInfo info = ab->artboardInfo();
            info.rect.setSize(size);
            info.presetName = presetName;
            IsArtboards::changeArtboard(vm, ab, info);
        };
        auto presetNameFor = [](const QSize &size) {
            const int i = IsArtboards::presetIndex(size);
            return i > 0 ? IsArtboards::presets().value(i).name : QString();
        };
        on([current, resize, presetNameFor](const QString &key, const QVariant &value) {
            if (key == "autoNest") { IsArtboards::setAutoNestLayers(value.toBool()); return; }
            if (key == "autoSize") { IsArtboards::setAutoSizeCanvas(value.toBool()); return; }
            if (key == "keepRelative") return;
            if (key == "newBackground") {
                const int i = value.toInt();
                IsArtboards::setNewArtboardBackground(i == 1 ? KisArtboardInfo::Black
                                                      : i == 2 ? KisArtboardInfo::Transparent : KisArtboardInfo::White);
                return;
            }
            KisGroupLayerSP ab = current();
            if (!ab) return;
            QSize size = ab->artboardInfo().rect.size();
            if (key == "size") {
                const IsArtboards::Preset p = IsArtboards::presets().value(value.toInt());
                if (p.width <= 0) return;
                resize(ab, QSize(p.width, p.height), p.name);
                return;
            }
            if (key == "width") size.setWidth(qMax(1, value.toInt()));
            else if (key == "height") size.setHeight(qMax(1, value.toInt()));
            else return;
            resize(ab, size, presetNameFor(size));
        });
        onAction([vm, current, resize, presetNameFor, triggerAction](const QString &key) {
            KisGroupLayerSP ab = current();
            if (key == "addArtboard") {
                if (ab) {
                    const QRect r = ab->artboardInfo().rect;
                    IsArtboards::duplicateArtboard(vm, ab, QPoint(r.width() + IsArtboards::canvasMargin(), 0), false);
                } else {
                    triggerAction("is_new_artboard");
                }
                return;
            }
            if (!ab) return;
            const QSize size = ab->artboardInfo().rect.size();
            QSize wanted = size;
            if (key == "swap") wanted = size.transposed();
            else if (key == "portrait" && size.width() > size.height()) wanted = size.transposed();
            else if (key == "landscape" && size.height() > size.width()) wanted = size.transposed();
            if (wanted != size) resize(ab, wanted, presetNameFor(wanted));
        });
        return;
    }

    if (barId == "frame") {
        bar->setOption("frameShape", tool ? tool->property("frameShape").toInt() : 0);
        on([tool](const QString &key, const QVariant &value) {
            if (key == "frameShape" && tool) tool->setProperty("frameShape", value.toInt());
        });
        return;
    }

    if (barId == "rotateview") {
        KisCanvas2 *canvas = m_viewManager->canvasBase();
        auto sync = [bar, canvas]() {
            if (!canvas) return;
            qreal angle = canvas->rotationAngle();
            while (angle > 180.0) angle -= 360.0;
            while (angle <= -180.0) angle += 360.0;
            bar->setOption("rotation", angle);
        };
        sync();
        if (canvas) m_obToolBarConnections << connect(canvas, &KisCanvas2::sigCanvasStateChanged, bar, sync);
        on([canvas](const QString &key, const QVariant &value) {
            if (key != "rotation" || !canvas) return;
            KisCanvasController *controller = dynamic_cast<KisCanvasController *>(canvas->canvasController());
            if (controller) controller->rotateCanvas(value.toReal() - canvas->rotationAngle());
        });
        onAction([triggerAction](const QString &key) {
            if (key == "resetView") triggerAction("reset_canvas_rotation");
        });
        return;
    }

    if (barId == "magnetic") {
        KConfigGroup cfg = barConfig();
        const int width = cfg.readEntry("magneticWidth", 10);
        const int contrast = cfg.readEntry("magneticContrast", 10);
        const int frequency = cfg.readEntry("magneticFrequency", 57);
        bar->setOption("width", width);
        bar->setOption("contrast", contrast);
        bar->setOption("frequency", frequency);
        auto apply = [tool](int w, int c, int f) {
            if (!tool) return;
            QMetaObject::invokeMethod(tool, "slotSetSearchRadius", Q_ARG(int, w));
            QMetaObject::invokeMethod(tool, "slotSetThreshold", Q_ARG(int, qRound(c * 2.55)));
            // a higher frequency puts anchor points closer together
            QMetaObject::invokeMethod(tool, "slotSetAnchorGap", Q_ARG(int, qMax(5, qRound(70.0 * (1.0 - f / 100.0)))));
        };
        apply(width, contrast, frequency);
        on([bar, apply](const QString &, const QVariant &) {
            KConfigGroup cfg = barConfig();
            const int w = bar->option("width").toInt();
            const int c = bar->option("contrast").toInt();
            const int f = bar->option("frequency").toInt();
            cfg.writeEntry("magneticWidth", w);
            cfg.writeEntry("magneticContrast", c);
            cfg.writeEntry("magneticFrequency", f);
            apply(w, c, f);
        });
        return;
    }

    if (barId == "extra") {
        onAction([this](const QString &key) {
            if (key != "toolOptions") return;
            if (KisMainWindow *mw = m_viewManager->mainWindow()) {
                if (QDockWidget *dock = mw->dockWidget(QStringLiteral("sharedtooldocker"))) {
                    dock->show();
                    dock->raise();
                }
            }
        });
        return;
    }
}

void KisPaintopBox::syncToolOptions(const QString &toolId)
{
    if (!m_obEraserMode) return;
    // Move, the selection tools and Type have their own bar: the brush
    // controls stay hidden (they used to come back here: Normal, ...)
    if (m_obSelectionShown) return;
    const bool eraser = toolId == EraserToolId;
    KisConfig cfg(true);

    m_cmbCompositeOp->setVisible(!eraser);
    m_obEraserMode->setVisible(eraser);
    m_obEraserGroup->setVisible(eraser);
    m_obPencilGroup->setVisible(toolId == PencilToolId);
    m_obHistoryGroup->setVisible(toolId == HistoryBrushToolId || m_stampTool == EraserHistoryKey);
    if (eraser) {
        KisSignalsBlocker b(m_obEraserMode, m_obEraseToHistory);
        const bool history = cfg.readEntry("ImageStudioEraseToHistory", false);
        m_obEraserMode->setCurrentIndex(qBound(0, cfg.readEntry("ImageStudioEraserMode", 0), 2));
        m_obEraserMode->setEnabled(!history);
        m_obEraseToHistory->setChecked(history);
    }
    if (toolId == PencilToolId) {
        KisSignalsBlocker b(m_obAutoErase);
        m_obAutoErase->setChecked(cfg.readEntry("ImageStudioPencilAutoErase", false));
    }
}

void KisPaintopBox::setHistorySourceToCurrentState()
{
    KisImageSP image = m_viewManager->image();
    if (!image) return;
    image->barrierLock(true);
    KisHistorySnapshot::capture(image);
    image->unlock();
    m_viewManager->showFloatingMessage(i18n("The History Brush now paints back to the image as it is now"), QIcon());
}

int KisPaintopBox::copyTextureToOtherTools()
{
    KisPaintOpPresetSP current = m_resourceProvider->currentPreset();
    if (!current || !current->settings()) return 0;
    if (!m_memoryToolId.isEmpty() && m_stampTool.isEmpty()) {
        saveToolMemory(m_memoryToolId);
    }

    // the texture keys of the pixel engine
    QMap<QString, QVariant> texture;
    const KisPropertiesConfigurationSP settings = current->settings();
    Q_FOREACH (const QString &key, settings->getPropertiesKeys()) {
        if (key.startsWith(QLatin1String("Texture/")) || key == QLatin1String("PressureTexture/Strength/")
                || key.startsWith(QLatin1String("Texture/Strength/"))) {
            texture.insert(key, settings->getProperty(key));
        }
    }
    if (texture.isEmpty()) return 0;

    int count = 0;
    for (auto it = m_toolMemory.begin(); it != m_toolMemory.end(); ++it) {
        if (it.key() == m_memoryToolId) continue;
        KisPaintOpPresetSP preset = it.value().preset;
        if (!preset || preset == current || !preset->settings()) continue;
        if (preset->paintOp().id() != current->paintOp().id()) continue;
        for (auto t = texture.constBegin(); t != texture.constEnd(); ++t) {
            preset->settings()->setProperty(t.key(), t.value());
        }
        preset->setDirty(true);
        count++;
    }
    return count;
}

// ---------------------------------------------------------------------------
// ImageStudio: the shape tools' and the Pen's Shape controls

void KisPaintopBox::setupShapeBarPopups(KisToolOptionsBar *bar)
{
    using namespace KisShapeLayerUtils;
    auto addPopup = [](QToolButton *b, QWidget *popup) {
        QMenu *menu = b->menu();
        QWidgetAction *wa = new QWidgetAction(menu);
        popup->setParent(menu);
        wa->setDefaultWidget(popup);
        menu->addAction(wa);
    };
    if (QToolButton *b = bar->button("fill")) {
        KisShapeFillPopup *popup = new KisShapeFillPopup(i18n("Color Picker (Fill Color)"));
        addPopup(b, popup);
        connect(b->menu(), &QMenu::aboutToShow, popup, [this, popup]() {
            const Style s = currentShapeStyle();
            popup->setCurrent(s.fillNone, s.fill);
        });
        connect(popup, &KisShapeFillPopup::picked, this, [this, bar, b](bool none, const QColor &c) {
            Style s = currentShapeStyle();
            s.fillNone = none;
            s.fill = c;
            applyToSelection(m_viewManager, s, FieldFill);
            b->menu()->hide();
            syncShapeBar(bar);
        });
    }
    if (QToolButton *b = bar->button("stroke")) {
        KisShapeFillPopup *popup = new KisShapeFillPopup(i18n("Color Picker (Stroke Color)"));
        addPopup(b, popup);
        connect(b->menu(), &QMenu::aboutToShow, popup, [this, popup]() {
            const Style s = currentShapeStyle();
            popup->setCurrent(s.strokeNone, s.stroke);
        });
        connect(popup, &KisShapeFillPopup::picked, this, [this, bar, b](bool none, const QColor &c) {
            Style s = currentShapeStyle();
            s.strokeNone = none;
            s.stroke = c;
            applyToSelection(m_viewManager, s, FieldStroke);
            b->menu()->hide();
            syncShapeBar(bar);
        });
    }
    if (QToolButton *b = bar->button("strokeType")) {
        KisShapeStrokePopup *popup = new KisShapeStrokePopup();
        addPopup(b, popup);
        connect(b->menu(), &QMenu::aboutToShow, popup, [this, popup]() {
            const Style s = currentShapeStyle();
            popup->setCurrent(s.strokeType, s.strokeAlign, s.cap, s.join, s.dash, s.gap);
        });
        connect(popup, &KisShapeStrokePopup::changed, this,
                [this, bar](int type, int align, int cap, int join, qreal dash, qreal gap) {
            Style s = currentShapeStyle();
            s.strokeType = type;
            s.strokeAlign = align;
            s.cap = cap;
            s.join = join;
            s.dash = dash;
            s.gap = gap;
            applyToSelection(m_viewManager, s, FieldStrokeType | FieldStrokeOptions);
            syncShapeBar(bar);
        });
    }
    if (QToolButton *b = bar->button("customShape")) {
        KisCustomShapePopup *popup = new KisCustomShapePopup();
        addPopup(b, popup);
        connect(b->menu(), &QMenu::aboutToShow, popup, [popup]() {
            popup->rebuild();
            popup->setCurrent(currentCustomShape());
        });
        connect(popup, &KisCustomShapePopup::picked, this, [bar, b](const QString &id) {
            setCurrentCustomShape(id);
            bar->setSwatch("customShape", customShapeSwatch(id, b->iconSize()));
            b->menu()->hide();
        });
        bar->setSwatch("customShape", customShapeSwatch(currentCustomShape(), b->iconSize()));
    }
}

KisShapeLayerUtils::Style KisPaintopBox::currentShapeStyle() const
{
    const KisNodeList layers = KisShapeLayerUtils::selectedShapeLayers(m_viewManager);
    return layers.isEmpty() ? KisShapeLayerUtils::nextStyle(m_viewManager)
                            : KisShapeLayerUtils::styleOf(layers.first());
}

void KisPaintopBox::syncShapeBar(KisToolOptionsBar *bar)
{
    using namespace KisShapeLayerUtils;
    if (!bar || !bar->hasOption("shapeGroup")) return;
    const Style s = currentShapeStyle();
    if (QToolButton *b = bar->button("fill")) {
        bar->setSwatch("fill", KisShapeFillPopup::swatchImage(s.fillNone, s.fill, b->iconSize()));
    }
    if (QToolButton *b = bar->button("stroke")) {
        bar->setSwatch("stroke", KisShapeFillPopup::swatchImage(s.strokeNone, s.stroke, b->iconSize()));
    }
    if (QToolButton *b = bar->button("strokeType")) {
        bar->setSwatch("strokeType", KisShapeStrokePopup::strokeTypeImage(s.strokeType, b->iconSize(),
                                                                           b->palette().color(QPalette::ButtonText)));
    }
    // a field being typed in keeps its text
    QWidget *focus = QApplication::focusWidget();
    auto editing = [bar, focus](const QString &key) {
        QWidget *w = bar->control(key);
        return focus && w && (w == focus || w->isAncestorOf(focus));
    };
    if (!editing("strokeWidth")) bar->setOption("strokeWidth", s.strokeWidth);
    const KisNodeList layers = selectedShapeLayers(m_viewManager);
    QRectF r;
    for (KisNodeSP node : layers) r |= bounds(node);
    if (!editing("shapeW")) bar->setOption("shapeW", qRound(r.width()));
    if (!editing("shapeH")) bar->setOption("shapeH", qRound(r.height()));
    bar->setOptionEnabled("shapeW", !layers.isEmpty());
    bar->setOptionEnabled("shapeH", !layers.isEmpty());
    bar->setOptionEnabled("linkWH", !layers.isEmpty());
    bar->setOption("pathOperation", pathOperation() + 1);
    const bool canEditLayer = !layers.isEmpty();
    bar->setOptionEnabled("pathAlignment", canEditLayer);
    bar->setOptionEnabled("pathArrangement", canEditLayer);
}

void KisPaintopBox::connectShapeBar(const QString &toolId, KisToolOptionsBar *bar, QPointer<QObject> tool)
{
    using namespace KisShapeLayerUtils;
    const QString barId = bar->barId();
    const bool pen = barId == "pen";

    auto showMode = [bar, pen](int mode) {
        bar->setOptionVisible("shapeGroup", mode == ShapeMode);
        bar->setOptionVisible("pathGroup", mode == PathMode);
        if (!pen) bar->setOptionVisible("pixelsGroup", mode == PixelsMode);
        bar->setOptionEnabled("pathOperations", mode != PixelsMode);
    };
    const int mode = pen ? toolBarOption(tool, "toolMode").toInt() : drawMode(toolId);
    bar->setOption("toolMode", mode);
    showMode(mode);
    if (pen) {
        const QVariant v = toolBarOption(tool, "autoAddDelete");
        if (v.isValid()) bar->setOption("autoAddDelete", v);
    }
    bar->setOption("linkWH", KSharedConfig::openConfig()->group("ImageStudioShapeLayers").readEntry("linkWH", false));

    // tool-specific fields
    KConfigGroup cfg = barConfig();
    if (barId == "rectangle") {
        const int radius = cfg.readEntry("rectangleRadius", 0);
        bar->setOption("radius", radius);
        if (tool) QMetaObject::invokeMethod(tool, "roundCornersChanged", Q_ARG(int, radius), Q_ARG(int, radius));
    }
    if (barId == "line") bar->setOption("weight", m_resourceProvider->size());
    if (barId == "polygon") {
        for (const QString &key : {"sides", "starShape", "smoothCorners"}) {
            const QVariant v = toolBarOption(tool, key);
            if (v.isValid()) bar->setOption(key, v);
        }
    }

    syncShapeBar(bar);
    // follow the selected layers and edits made elsewhere (Properties, undo);
    // leaveToolOptionsBar stops it
    if (!m_obShapeRefresh) {
        m_obShapeRefresh = new QTimer(this);
        m_obShapeRefresh->setInterval(400);
        connect(m_obShapeRefresh, &QTimer::timeout, this, [this]() {
            if (m_obShapeBar && m_obShapeBar->isVisible()) syncShapeBar(m_obShapeBar);
        });
    }
    m_obShapeBar = bar;
    m_obShapeRefresh->start();

    m_obToolBarConnections << connect(bar, &KisToolOptionsBar::optionChanged, this,
        [this, bar, tool, toolId, pen, showMode](const QString &key, const QVariant &value) {
        if (key == "toolMode") {
            if (pen) setToolBarOption(tool, key, value);
            else setDrawMode(toolId, value.toInt());
            showMode(value.toInt());
        } else if (key == "autoAddDelete") {
            setToolBarOption(tool, key, value);
        } else if (key == "strokeWidth") {
            Style s = currentShapeStyle();
            s.strokeWidth = value.toReal();
            applyToSelection(m_viewManager, s, FieldStrokeWidth);
        } else if (key == "shapeW" || key == "shapeH") {
            const KisNodeList layers = selectedShapeLayers(m_viewManager);
            QRectF r;
            for (KisNodeSP node : layers) r |= bounds(node);
            if (r.isEmpty()) return;
            QSizeF size = r.size();
            const qreal v = qMax<qreal>(1.0, value.toReal());
            const bool link = bar->option("linkWH").toBool();
            if (key == "shapeW") {
                if (link) size.setHeight(size.height() * v / size.width());
                size.setWidth(v);
            } else {
                if (link) size.setWidth(size.width() * v / size.height());
                size.setHeight(v);
            }
            setBounds(m_viewManager, QRectF(r.topLeft(), size));
        } else if (key == "linkWH") {
            KSharedConfig::openConfig()->group("ImageStudioShapeLayers").writeEntry("linkWH", value.toBool());
        } else if (key == "pathOperation") {
            setPathOperation(value.toInt() - 1);
        } else if (key == "alignTo") {
            barConfig().writeEntry("shapeAlignTo", value.toInt());
        } else if (key == "radius") {
            barConfig().writeEntry("rectangleRadius", value.toInt());
            if (tool) QMetaObject::invokeMethod(tool, "roundCornersChanged", Q_ARG(int, value.toInt()), Q_ARG(int, value.toInt()));
        } else if (key == "weight") {
            m_resourceProvider->setSize(value.toReal());
        } else if (key == "constraint") {
            const bool square = value.toInt() == 1;
            if (tool) QMetaObject::invokeMethod(tool, "constraintsChanged", Q_ARG(bool, square), Q_ARG(bool, false),
                                                Q_ARG(bool, false), Q_ARG(float, 1.0f), Q_ARG(float, 0.0f), Q_ARG(float, 0.0f));
        } else if (key == "sides" || key == "starShape" || key == "smoothCorners") {
            setToolBarOption(tool, key, value);
        }
    });

    m_obToolBarConnections << connect(bar, &KisToolOptionsBar::actionTriggered, this, [this, bar](const QString &key) {
        auto trigger = [this](const char *name) {
            if (QAction *a = m_viewManager->actionManager()->actionByName(QString::fromLatin1(name))) a->trigger();
        };
        static const QStringList align = {"alignLeft", "alignHCenter", "alignRight", "alignTop", "alignVCenter",
                                          "alignBottom", "distributeWidth", "distributeHeight"};
        static const QStringList arrange = {"toFront", "forward", "backward", "toBack"};
        if (key == "fill" || key == "stroke" || key == "strokeType" || key == "customShape") {
            if (QToolButton *b = bar->button(key)) b->showMenu();
        } else if (key == "makeSelection") {
            trigger("is_path_to_selection");
        } else if (key == "makeShape") {
            if (!makeShapeFromActivePath(m_viewManager)) {
                m_viewManager->showFloatingMessage(i18n("Draw or select a path first"), QIcon());
            }
        } else if (key == "mergeComponents") {
            mergeComponents(m_viewManager);
        } else if (align.contains(key)) {
            alignShapeLayers(m_viewManager, align.indexOf(key), bar->option("alignTo").toInt() == 1);
        } else if (arrange.contains(key)) {
            arrangeShapes(m_viewManager, arrange.indexOf(key));
        }
    });
}
