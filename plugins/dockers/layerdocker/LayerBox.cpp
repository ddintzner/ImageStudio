/*
 *  LayerBox.cc - part of Krita aka Krayon aka KimageShop
 *
 *  SPDX-FileCopyrightText: 2002 Patrick Julien <freak@codepimps.org>
 *  SPDX-FileCopyrightText: 2006 Gábor Lehel <illissius@gmail.com>
 *  SPDX-FileCopyrightText: 2007 Thomas Zander <zander@kde.org>
 *  SPDX-FileCopyrightText: 2007 Boudewijn Rempt <boud@valdyas.org>
 *  SPDX-FileCopyrightText: 2011 José Luis Vergara <pentalis@gmail.com>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <KisPositionLock.h>
#include "KisTypeLayerUtils.h"
#include "LayerBox.h"
#include <artboards/IsArtboards.h>
#include <kis_group_layer.h>

#include <KisLayerMaskActions.h>
#include <KisEmbeddedObjectActions.h>

#include <KisImageStudioAdjustments.h>
#include <QFrame>
#include <QDockWidget>
#include <QMainWindow>
#include "LayerPanelOptionsDialog.h"
#include "kis_node_view_color_scheme.h"
#include <generator/kis_generator_registry.h>
#include <filter/kis_filter_registry.h>

#include <QApplication>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QStylePainter>
#include <QStyleOptionToolButton>
#include <QToolButton>
#include <QLayout>
#include <QMouseEvent>
#include <QPainter>
#include <QPoint>
#include <QRect>
#include <QString>
#include <QToolTip>
#include <QWidget>
#include <QComboBox>
#include <QStandardItemModel>
#include <QSignalBlocker>
#include <QCheckBox>
#include <QVBoxLayout>
#include <QPixmap>
#include <QBitmap>
#include <QList>
#include <QMenu>
#include <QWidgetAction>
#include <QProxyStyle>
#include <QStyleFactory>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <tuple>

#include <kis_debug.h>
#include <klocalizedstring.h>

#include <KisScreenMigrationTracker.h>

#include <kis_icon.h>
#include <KoColorSpace.h>
#include <KoCompositeOpRegistry.h>
#include <KisDocument.h>
#include <kis_time_span.h>

#include <kis_types.h>
#include <kis_image.h>
#include <kis_paint_device.h>
#include <kis_layer.h>
#include <kis_group_layer.h>
#include <commands/kis_node_property_list_command.h>
#include <kis_layer_properties_icons.h>
#include <kis_mask.h>
#include <kis_node.h>
#include <kis_base_node.h>
#include <kis_composite_ops_model.h>
#include <kis_keyframe_channel.h>
#include <kis_image_animation_interface.h>
#include <KoProperties.h>

#include <kis_action.h>
#include "kis_action_manager.h"
#include "widgets/kis_cmb_composite.h"
#include "kis_slider_spin_box.h"
#include "KisViewManager.h"
#include "kis_node_manager.h"
#include "kis_node_model.h"
#include <kis_clipboard.h>

#include "canvas/kis_canvas2.h"
#include "kis_dummies_facade_base.h"
#include "kis_shape_controller.h"
#include "kis_selection_mask.h"
#include "kis_config.h"
#include "KisView.h"
#include "krita_utils.h"
#include "kis_color_label_selector_widget.h"
#include "kis_signals_blocker.h"
#include "kis_color_filter_combo.h"
#include "kis_node_filter_proxy_model.h"
#include <KisSpinBoxI18nHelper.h>

#include "kis_selection.h"
#include "kis_processing_applicator.h"
#include "KisLayerStyleChangeStroke.h"
#include "commands/kis_set_global_selection_command.h"
#include "KisSelectionActionsAdapter.h"
#include "KisIdleTasksManager.h"

#include "kis_layer_utils.h"
#include "KisLayerEffectsList.h"
#include "kis_psd_layer_style.h"
#include "commands_new/kis_set_layer_style_command.h"
#include <QTimer>
#include <QActionGroup>
#include <functional>
#include "kis_layer_properties_icons.h"
#include <KisMainWindow.h>
#include "KisDeleteGroupQuestion.h"
#include <kis_coordinates_converter.h>
#include <KoCanvasController.h>
#include <kconfiggroup.h>
#include <ksharedconfig.h>
#include <QMessageBox>
#include <QColorDialog>
#include <KisShapeLayerUtils.h>
#include "kis_selection_manager.h"
#include <KisSelectionTags.h>
#include "kis_paint_layer.h"

#include "ui_WdgLayerBox.h"
#include "NodeView.h"
#include "SyncButtonAndAction.h"
#include "widgets/KisPopupSliderField.h"
#include "KisMenuStyleDontCloseOnAlt.h"
#include "kis_simple_stroke_strategy.h"
#include <KisAngleSelector.h>
#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QSpinBox>
#include <QUuid>

// ImageStudio panel metrics. The bottom bar matches the Channels panel's
// (20px icons on 32x30 buttons, margins 6/5/8/5). The header rows use the
// same 20px icons on narrower 26px buttons so the Kind row still fits the
// panel's default width.
static constexpr int BAR_ICON = 20;
static constexpr int BAR_BUTTON_W = 26;
static constexpr int BAR_BUTTON_H = 26;
// ImageStudio: header field height, and the classic editor's header row
// spacing (Dec 6 2026, measured at Dk's 150% display, then given a little
// more room at Dk's request): rows are 30px, fields sit 6px below a row's
// top rule and 3px above the next; the Kind row starts 9px under the tabs.
// Recorded in the UI spec, Layers section.
static constexpr int FIELD_HEIGHT = 21;
static constexpr int HEADER_ROW_TOP = 6;
static constexpr int HEADER_ROW_BOTTOM = 3;
static constexpr int FILTER_ROW_TOP = 9;
static constexpr int HEADER_SIDE = 8;
// ImageStudio: the filter type list, in the classic editor's order
enum LayerFilterType {
    FILTER_KIND = 0,
    FILTER_NAME,
    FILTER_EFFECT,
    FILTER_MODE,
    FILTER_ATTRIBUTE,
    FILTER_COLOR,
    FILTER_EMBEDDED,
    FILTER_SELECTED,
    FILTER_ARTBOARD,
    FILTER_GROUP
};
static constexpr int LOCK_ICON = 20;
static constexpr int LOCK_BUTTON = 26;
static constexpr int LOCK_STEP = 28;
static constexpr int BOTTOM_ICON = 20;
static constexpr int BOTTOM_BUTTON_W = 32;
static constexpr int BOTTOM_BUTTON_H = 30;

namespace {
/**
 * A Lock row toggle. When on it sits in the same flat dark box as the
 * toolbox's active tool (#383838 on the default dark theme).
 */
class LockToggleButton : public QToolButton
{
public:
    using QToolButton::QToolButton;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QStylePainter sp(this);
        QStyleOptionToolButton opt;
        initStyleOption(&opt);
        if (isChecked()) {
            const QColor window = qApp->palette().color(QPalette::Window);
            const QColor active = window.lightness() < 128 ? window.darker(127) : window.darker(125);
            sp.setRenderHint(QPainter::Antialiasing, true);
            sp.setPen(Qt::NoPen);
            sp.setBrush(active);
            sp.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 3, 3);
            opt.state &= ~(QStyle::State_On | QStyle::State_Sunken | QStyle::State_Raised);
        }
        // a greyed lock (e.g. transparent/image pixels on an Embedded
        // Object) must read as clearly off, like the classic editor; the
        // style's generated disabled icon is barely dimmer on dark themes
        if (!isEnabled()) sp.setOpacity(0.35);
        sp.drawComplexControl(QStyle::CC_ToolButton, opt);
    }
};

const char NODE_MIME[] = "application/x-krita-node-internal-pointer";
} // namespace
static constexpr int PANEL_FONT_PX = 10;

class LayerBoxStyle : public QProxyStyle
{
public:
    LayerBoxStyle(QStyle *baseStyle = 0) : QProxyStyle(baseStyle) {}

    void drawPrimitive(PrimitiveElement element,
                       const QStyleOption *option,
                       QPainter *painter,
                       const QWidget *widget) const override
    {
        if (element == QStyle::PE_IndicatorItemViewItemDrop)
        {
            QColor color(widget->palette().color(QPalette::Highlight).lighter());

            if (option->rect.height() == 0) {
                QBrush brush(color);

                QRect r(option->rect);
                r.setTop(r.top() - 2);
                r.setBottom(r.bottom() + 2);

                painter->fillRect(r, brush);
            } else {
                color.setAlpha(200);
                QBrush brush(color);
                painter->fillRect(option->rect, brush);
            }
        }
        else
        {
            QProxyStyle::drawPrimitive(element, option, painter, widget);
        }
    }
};

inline void LayerBox::connectActionToButton(KisViewManager* viewManager, QAbstractButton *button, const QString &id)
{
    if (!viewManager || !button) return;

    KisAction *action = viewManager->actionManager()->actionByName(id);

    if (!action) return;

    connect(button, SIGNAL(clicked()), action, SLOT(trigger()));
    connect(action, SIGNAL(sigEnableSlaves(bool)), button, SLOT(setEnabled(bool)));
    connect(viewManager->mainWindowAsQWidget(), SIGNAL(themeChanged()), this, SLOT(slotUpdateIcons()));
}

inline void LayerBox::addActionToMenu(QMenu *menu, const QString &id)
{
    if (m_canvas) {
        menu->addAction(m_canvas->viewManager()->actionManager()->actionByName(id));
    }
}

qint32 LayerBox::convertOpacityToInt(qreal opacity)
{
    /**
     * Scales opacity from the range 0...100
     * to the integer range 0...255
     */

    return qMin(255, int(opacity * 2.55 + 0.5));
}

LayerBox::LayerBox()
    : QDockWidget(i18n("Layers"))
    , m_canvas(0)
    , m_wdgLayerBox(new Ui_WdgLayerBox)
    , m_colorLabelCompressor(500, KisSignalCompressor::FIRST_INACTIVE)
    , m_thumbnailSizeCompressor(100, KisSignalCompressor::FIRST_INACTIVE)
    , m_treeIndentationCompressor(100, KisSignalCompressor::FIRST_INACTIVE)
    , m_infoTextOpacityCompressor(100, KisSignalCompressor::FIRST_INACTIVE)
    , m_nodeOpacityCompressor(200, KisSignalCompressor::FIRST_INACTIVE)
    , m_nodeFillCompressor(200, KisSignalCompressor::FIRST_INACTIVE)
{
    KisConfig cfg(false);

    QWidget* mainWidget = new QWidget(this);
    setWidget(mainWidget);

    m_wdgLayerBox->setupUi(mainWidget);

    QStyle *newStyle = QStyleFactory::create(m_wdgLayerBox->listLayers->style()->objectName());
    // proxy style steals the ownership of the style and deletes it later
    LayerBoxStyle *proxyStyle = new LayerBoxStyle(newStyle);

    proxyStyle->setParent(m_wdgLayerBox->listLayers);
    m_wdgLayerBox->listLayers->setStyle(proxyStyle);

    // ImageStudio: double-click on a layer's fx badge or effects stack
    connect(m_wdgLayerBox->listLayers, &NodeView::sigOpenLayerStyle, this, [this]() {
        if (KisAction *style = m_canvas ? m_canvas->viewManager()->actionManager()->actionByName("layer_style") : nullptr) {
            style->trigger();
        }
    });
    // ImageStudio: double-click on a thumbnail or a layer mask
    connect(m_wdgLayerBox->listLayers, &NodeView::sigThumbnailDoubleClicked, this, [this]() {
        KisNodeSP node = m_nodeManager ? m_nodeManager->activeNode() : KisNodeSP();
        if (node && node->inherits("KisEmbeddedObjectLayer") && m_canvas) {
            // ImageStudio: double-clicking an Embedded Object's thumbnail
            // edits its contents, as in the classic editor
            KisEmbeddedObjectActions::editContents(m_canvas->viewManager(), node);
            return;
        }
        if (KisTypeLayerUtils::isTypeLayer(node) && m_canvas) {
            // ImageStudio: double-clicking a type layer's "T" edits its text
            // with all of it highlighted, as in the classic editor
            KisTypeLayerUtils::editAllText(m_canvas->viewManager(), node);
            return;
        }
        if (KisShapeLayerUtils::isShapeLayer(node) && m_canvas) {
            // ImageStudio: double-clicking a shape layer's thumbnail picks
            // its fill colour, as in the classic editor
            KisShapeLayerUtils::Style style = KisShapeLayerUtils::styleOf(node);
            const QColor c = QColorDialog::getColor(style.fillNone ? QColor(Qt::black) : style.fill, this,
                                                    i18n("Color Picker (Solid Color)"));
            if (c.isValid()) {
                style.fillNone = false;
                style.fill = c;
                KisShapeLayerUtils::applyToSelection(m_canvas->viewManager(), style, KisShapeLayerUtils::FieldFill);
            }
            return;
        }
        const bool adjustment = node && (node->inherits("KisAdjustmentLayer") || node->inherits("KisGeneratorLayer"));
        if (KisAction *a = m_canvas ? m_canvas->viewManager()->actionManager()->actionByName(adjustment ? "layer_properties" : "layer_style") : nullptr) {
            a->trigger();
        }
    });
    connect(m_wdgLayerBox->listLayers, &NodeView::sigMaskClicked, this, [this](int modifiers) {
        const Qt::KeyboardModifiers mods(modifiers);
        KisNodeSP layer = m_nodeManager ? m_nodeManager->activeNode() : KisNodeSP();
        while (layer && !layer->inherits("KisLayer")) layer = layer->parent();
        KisNodeSP mask = KisNodeModel::inlineMaskOf(layer);
        if (!mask || !m_canvas || !m_image) return;
        if (mods & Qt::ControlModifier) {
            const bool shift = mods & Qt::ShiftModifier;
            const bool alt = mods & Qt::AltModifier;
            m_canvas->viewManager()->selectionManager()->selectOpaqueOnNode(mask,
                shift && alt ? SELECTION_INTERSECT : alt ? SELECTION_SUBTRACT : shift ? SELECTION_ADD : SELECTION_REPLACE);
        } else if (mods == Qt::ShiftModifier) {
            KisLayerPropertiesIcons::setNodePropertyAutoUndo(mask, KisLayerPropertiesIcons::visible, !mask->visible(), m_image);
        } else if (mods == Qt::AltModifier) {
            // view the mask on its own (Alt-click again to go back)
            m_nodeManager->slotNonUiActivatedNode(mask);
            if (KisAction *isolate = m_canvas->viewManager()->actionManager()->actionByName("isolate_active_layer")) {
                isolate->toggle();
            }
        }
    });
    connect(m_wdgLayerBox->listLayers, &NodeView::sigFitLayerToScreen, this, [this]() {
        KisNodeSP node = m_nodeManager ? m_nodeManager->activeNode() : KisNodeSP();
        if (!node || !m_canvas || !m_canvas->canvasController()) return;
        QRect bounds = node->exactBounds();
        if (bounds.isEmpty() && m_image) bounds = m_image->bounds();
        if (bounds.isEmpty()) return;
        const QRectF widgetRect = m_canvas->coordinatesConverter()->imageToWidget(QRectF(bounds));
        m_canvas->canvasController()->zoomTo(widgetRect.toAlignedRect());
    });
    connect(m_wdgLayerBox->listLayers, &NodeView::sigToggleClipping, this, [this]() {
        if (KisAction *clip = m_canvas ? m_canvas->viewManager()->actionManager()->actionByName("toggle_layer_inherit_alpha") : nullptr) {
            clip->trigger();
        }
    });
    connect(m_wdgLayerBox->listLayers, &NodeView::sigOpenProperties, this, [this]() {
        if (!m_canvas || !m_canvas->viewManager()->mainWindow()) return;
        if (QDockWidget *dock = m_canvas->viewManager()->mainWindow()->findChild<QDockWidget *>(QStringLiteral("ImageStudioPropertiesDocker"))) {
            if (!dock->isVisible()) dock->show();
            dock->raise();
        }
    });
    connect(m_wdgLayerBox->listLayers,
            SIGNAL(contextMenuRequested(QPoint,QModelIndex)),
            this, SLOT(slotContextMenuRequested(QPoint,QModelIndex)));
    // ImageStudio: the Move tool outlines the layer whose row is under the
    // pointer ("Show hover bounds from Layers")
    connect(m_wdgLayerBox->listLayers, &NodeView::sigHoveredIndexChanged, this, [this](const QModelIndex &index) {
        if (!m_nodeManager) return;
        KisNodeSP node = (index.isValid() && m_filteringModel) ? m_filteringModel->nodeFromIndex(index) : KisNodeSP();
        m_nodeManager->setLayersPanelHoverNode(node);
    });
    connect(m_wdgLayerBox->listLayers,
            SIGNAL(collapsed(QModelIndex)), SLOT(slotCollapsed(QModelIndex)));
    connect(m_wdgLayerBox->listLayers,
            SIGNAL(expanded(QModelIndex)), SLOT(slotExpanded(QModelIndex)));
    connect(m_wdgLayerBox->listLayers,
            SIGNAL(selectionChanged(QModelIndexList)), SLOT(selectionChanged(QModelIndexList)));

    setupPhotoshopLayout();
    slotUpdateIcons();

    m_wdgLayerBox->bnAdd->setIconSize(QSize(BAR_ICON, BAR_ICON));
    m_wdgLayerBox->bnDelete->setIconSize(QSize(BAR_ICON, BAR_ICON));
    m_wdgLayerBox->bnRaise->setIconSize(QSize(22, 22));
    m_wdgLayerBox->bnLower->setIconSize(QSize(22, 22));
    m_wdgLayerBox->bnProperties->setIconSize(QSize(22, 22));
    m_wdgLayerBox->bnDuplicate->setIconSize(QSize(22, 22));

    m_wdgLayerBox->bnLower->setEnabled(false);
    m_wdgLayerBox->bnRaise->setEnabled(false);

    // ImageStudio: "Opacity:" is a label outside the value box, as in the
    // classic editor; the box's arrow opens a slider and dragging the label
    // changes the value
    m_wdgLayerBox->doubleOpacity->setRange(0, 100, 0);
    m_wdgLayerBox->doubleOpacity->setSuffix(i18nc("percent sign after a number", "%"));
    m_wdgLayerBox->doubleOpacity->setScrubLabel(m_wdgLayerBox->opacityLabel);

    connect(m_wdgLayerBox->doubleOpacity, SIGNAL(valueChanged(qreal)), SLOT(slotOpacitySliderMoved(qreal)));
    connect(&m_nodeOpacityCompressor, SIGNAL(timeout()), SLOT(slotOpacityChanged()));

    connect(m_wdgLayerBox->cmbComposite, SIGNAL(activated(int)), SLOT(slotCompositeOpChanged(int)));
    connect(m_wdgLayerBox->cmbComposite, SIGNAL(sigPopupShown()), SLOT(slotBlendPopupShown()));
    connect(m_wdgLayerBox->cmbComposite, SIGNAL(sigPopupHidden()), SLOT(slotBlendPopupHidden()));
    connect(m_wdgLayerBox->cmbComposite, SIGNAL(sigPreviewCompositeOp(KoID)), SLOT(slotBlendPreview(KoID)));

    // ImageStudio: like the classic editor, the New Layer button only makes
    // a new layer (Alt-click also opens its properties). Other layer types
    // are in the Layer menu. The menu is still filled for the docker's
    // own layer-type list but is not attached to the button.
    m_newLayerMenu = new QMenu(this);

    m_opLayerMenu = new QMenu(this);
    m_wdgLayerBox->bnProperties->setMenu(m_opLayerMenu);
    m_wdgLayerBox->bnProperties->setPopupMode(QToolButton::MenuButtonPopup);

    m_nodeModel = new KisNodeModel(this, 2);
    m_filteringModel = new KisNodeFilterProxyModel(this);
    m_filteringModel->setNodeModel(m_nodeModel);

    /**
     * Connect model updateUI() to enable/disable controls.
     * Note: nodeActivated() is connected separately in setImage(), because
     *       it needs particular order of calls: first the connection to the
     *       node manager should be called, then updateUI()
     */
    connect(m_nodeModel, SIGNAL(rowsInserted(QModelIndex,int,int)), SLOT(updateUI()));
    connect(m_nodeModel, SIGNAL(rowsRemoved(QModelIndex,int,int)), SLOT(updateUI()));
    connect(m_nodeModel, SIGNAL(rowsMoved(QModelIndex,int,int,QModelIndex,int)), SLOT(updateUI()));
    connect(m_nodeModel, SIGNAL(dataChanged(QModelIndex,QModelIndex)), SLOT(updateUI()));
    connect(m_nodeModel, SIGNAL(modelReset()), SLOT(slotModelReset()));

    connect(m_nodeModel, SIGNAL(rowsInserted(QModelIndex,int,int)), SLOT(slotForgetAboutSavedNodeBeforeEditSelectionMode()));
    connect(m_nodeModel, SIGNAL(rowsRemoved(QModelIndex,int,int)), SLOT(slotForgetAboutSavedNodeBeforeEditSelectionMode()));
    connect(m_nodeModel, SIGNAL(rowsMoved(QModelIndex,int,int,QModelIndex,int)), SLOT(slotForgetAboutSavedNodeBeforeEditSelectionMode()));
    connect(m_nodeModel, SIGNAL(modelReset()), SLOT(slotForgetAboutSavedNodeBeforeEditSelectionMode()));

    // we should update expanded state of the nodes on adding the nodes
    connect(m_nodeModel, SIGNAL(rowsInserted(QModelIndex,int,int)), SLOT(slotNodeCollapsedChanged()));
    connect(m_nodeModel, SIGNAL(modelReset()), SLOT(slotNodeCollapsedChanged()));

    m_showGlobalSelectionMask = new KisAction(i18n("&Show Global Selection Mask"), this);
    m_showGlobalSelectionMask->setObjectName("show-global-selection-mask");
    m_showGlobalSelectionMask->setActivationFlags(KisAction::ACTIVE_IMAGE);
    m_showGlobalSelectionMask->setToolTip(i18nc("@info:tooltip", "Shows global selection as a usual selection mask in <b>Layers</b> docker"));
    m_showGlobalSelectionMask->setCheckable(true);
    connect(m_showGlobalSelectionMask, SIGNAL(triggered(bool)), SLOT(slotEditGlobalSelection(bool)));

    m_showGlobalSelectionMask->setChecked(cfg.showGlobalSelection());

    m_colorSelector = new KisColorLabelSelectorWidgetMenuWrapper(this);
    MouseClickIgnore* mouseEater = new MouseClickIgnore(this);
    m_colorSelector->installEventFilter(mouseEater);
    connect(m_colorSelector->colorLabelSelector(), SIGNAL(currentIndexChanged(int)), SLOT(slotColorLabelChanged(int)));
    m_colorSelectorAction = new QWidgetAction(this);
    m_colorSelectorAction->setDefaultWidget(m_colorSelector);

    connect(m_nodeModel, SIGNAL(dataChanged(QModelIndex,QModelIndex)),
            &m_colorLabelCompressor, SLOT(start()));

    m_wdgLayerBox->listLayers->setModel(m_filteringModel);
    // this connection should be done *after* the setModel() call to
    // happen later than the internal selection model
    connect(m_filteringModel.data(), &KisNodeFilterProxyModel::sigBeforeBeginRemoveRows,
            this, &LayerBox::slotAdjustCurrentBeforeRemoveRows);


    //LayerFilter Menu
    QMenu *layerFilterMenu = new QMenu(this);
    m_wdgLayerBox->bnLayerFilters->setMenu(layerFilterMenu);
    m_wdgLayerBox->bnLayerFilters->setPopupMode(QToolButton::InstantPopup);

    const QIcon filterIcon = KisIconUtils::loadIcon("view-filter");
    m_wdgLayerBox->bnLayerFilters->setIcon(filterIcon);
    m_wdgLayerBox->bnLayerFilters->setAutoRaise(true);
    QPixmap filterEnabledPixmap = filterIcon.pixmap(64,64);
    const QBitmap filterEnabledBitmask = filterEnabledPixmap.mask();
    filterEnabledPixmap.fill(palette().color(QPalette::Highlight));
    filterEnabledPixmap.setMask(filterEnabledBitmask);
    const QIcon filterEnabledIcon = QIcon(filterEnabledPixmap);

    layerFilterWidget = new KisLayerFilterWidget(this);
    connect(layerFilterWidget, SIGNAL(filteringOptionsChanged()), this, SLOT(updateLayerFiltering()));
    connect(layerFilterWidget, &KisLayerFilterWidget::filteringOptionsChanged, [this, filterIcon, filterEnabledIcon](){
        if (layerFilterWidget->isCurrentlyFiltering()) {
            m_wdgLayerBox->bnLayerFilters->setIcon(filterEnabledIcon);
        } else {
            m_wdgLayerBox->bnLayerFilters->setIcon(filterIcon);
        }

        auto activeColors = layerFilterWidget->getActiveColors();
        m_wdgLayerBox->bnLayerFilters->setSelectedColors(QList(activeColors.begin(), activeColors.end()));
        m_wdgLayerBox->bnLayerFilters->setTextFilter(layerFilterWidget->hasTextFilter());
    });

    QWidgetAction *layerFilterMenuAction = new QWidgetAction(this);
    layerFilterMenuAction->setDefaultWidget(layerFilterWidget);
    layerFilterMenu->addAction(layerFilterMenuAction);


    KisMenuStyleDontCloseOnAlt *menuStyle = new KisMenuStyleDontCloseOnAlt(layerFilterMenu->style());
    menuStyle->setParent(layerFilterMenu);
    layerFilterMenu->setStyle(menuStyle);

    setEnabled(false);

    connect(&m_colorLabelCompressor, SIGNAL(timeout()), SLOT(updateAvailableLabels()));


    // set up the configure menu for changing thumbnail size
    QMenu* configureMenu = new QMenu(this);
    configureMenu->setContentsMargins(6, 6, 6, 6);
    configureMenu->addSection(i18n("Thumbnail Size"));

    // ImageStudio: the ≡ button opens the classic panel menu; Krita's own
    // panel settings live in its "More Panel Options" submenu.
    configureMenu->setTitle(i18n("More Panel Options"));
    m_morePanelOptions = configureMenu;
    m_panelMenu = new QMenu(this);
    connect(m_panelMenu, &QMenu::aboutToShow, this, [this]() {
        m_panelMenu->clear();
        fillPhotoshopLayerMenu(m_panelMenu, true, m_wdgLayerBox->listLayers->currentIndex());
    });
    m_wdgLayerBox->configureLayerDockerToolbar->setMenu(m_panelMenu);
    // the dock's tab strip can show this menu at its right end
    setProperty("imagestudioPanelMenu", QVariant::fromValue<QObject *>(m_panelMenu));
    m_wdgLayerBox->configureLayerDockerToolbar->setIconSize(QSize(16, 16));
    m_wdgLayerBox->configureLayerDockerToolbar->setPopupMode(QToolButton::InstantPopup);
    m_wdgLayerBox->configureLayerDockerToolbar->setAutoRaise(true);


    // add horizontal slider
    thumbnailSizeSlider = new QSlider(this);
    thumbnailSizeSlider->setOrientation(Qt::Horizontal);
    thumbnailSizeSlider->setRange(16, 48);

    thumbnailSizeSlider->setValue(cfg.layerThumbnailSize(false)); // grab this from the kritarc

    thumbnailSizeSlider->setMinimumHeight(20);
    thumbnailSizeSlider->setMinimumWidth(40);
    thumbnailSizeSlider->setTickInterval(5);
    m_nodeModel->setPreferredThumnalSize(KisNodeViewColorScheme::instance()->thumbnailWidth() * m_wdgLayerBox->listLayers->devicePixelRatioF());

    QWidgetAction *sliderAction= new QWidgetAction(this);
    sliderAction->setDefaultWidget(thumbnailSizeSlider);
    configureMenu->addAction(sliderAction);


    connect(thumbnailSizeSlider, SIGNAL(valueChanged(int)), &m_thumbnailSizeCompressor, SLOT(start()));
    connect(&m_thumbnailSizeCompressor, SIGNAL(timeout()), SLOT(slotUpdateThumbnailIconSize()));

    configureMenu->addSection(i18nc("@item:inmenu Layers Docker settings, slider", "Tree Indentation"));

    // add horizontal slider
    indentationSlider = new QSlider(Qt::Horizontal, this);
    indentationSlider->setRange(20, 100);
    indentationSlider->setMinimumSize(40, 20);
    indentationSlider->setSingleStep(5);
    indentationSlider->setPageStep(20);
    indentationSlider->setValue(cfg.layerTreeIndentation());


    sliderAction= new QWidgetAction(this);
    sliderAction->setDefaultWidget(indentationSlider);
    configureMenu->addAction(sliderAction);

    // NOTE: if KisConfig would just compress its file sync events, we wouldn't need
    // this extra compressor that juggles between slow UI and disk thrashing
    connect(indentationSlider, SIGNAL(valueChanged(int)), &m_treeIndentationCompressor, SLOT(start()));
    connect(&m_treeIndentationCompressor, SIGNAL(timeout()), SLOT(slotUpdateTreeIndentation()));


    // Layer info-text settings:
    // blending info-text style combobox
    configureMenu->addSection(i18nc("@item:inmenu Layers Docker settings, combobox", "Blending Info Style"));
    infoTextCombobox = new QComboBox(this);
    infoTextCombobox->setToolTip(i18nc("@item:tooltip", "None: Show nothing.\n"
                                                        "Simple: Show changed opacities or blending modes.\n"
                                                        "Balanced: Show both opacity and blending mode if either are changed.\n"
                                                        "Detailed: Show both opacity and blending mode even if unchanged."));
    infoTextCombobox->insertItems(0, QStringList ({
        i18nc("@item:inlistbox Layer Docker blending info style", "None"),
        i18nc("@item:inlistbox Layer Docker blending info style", "Simple"),
        i18nc("@item:inlistbox Layer Docker blending info style", "Balanced"),
        i18nc("@item:inlistbox Layer Docker blending info style", "Detailed"),
    }));
    infoTextCombobox->setCurrentIndex((int)cfg.layerInfoTextStyle());

    QWidgetAction *cmbboxAction = new QWidgetAction(this);
    cmbboxAction->setDefaultWidget(infoTextCombobox);
    configureMenu->addAction(cmbboxAction);
    connect(infoTextCombobox, SIGNAL(currentIndexChanged(int)), SLOT(slotUpdateLayerInfoTextStyle()));

    // info-text opacity slider
    infoTextOpacitySlider = new KisSliderSpinBox(this);
    KisSpinBoxI18nHelper::setText(infoTextOpacitySlider,
                                  i18nc("{n} is the number value, % is the percent sign", "Opacity: {n}%"));
    infoTextOpacitySlider->setToolTip(i18nc("@item:tooltip", "Blending info text opacity"));
    // 55% is the opacity of nonvisible layer text
    infoTextOpacitySlider->setRange(55, 100);
    infoTextOpacitySlider->setMinimumSize(40, 20);
    infoTextOpacitySlider->setSingleStep(5);
    infoTextOpacitySlider->setPageStep(15);
    infoTextOpacitySlider->setValue(cfg.layerInfoTextOpacity());
    if (infoTextCombobox->currentIndex() == 0) {
        infoTextOpacitySlider->setDisabled(true);
    }

    sliderAction= new QWidgetAction(this);
    sliderAction->setDefaultWidget(infoTextOpacitySlider);
    configureMenu->addAction(sliderAction);
    connect(infoTextOpacitySlider, SIGNAL(valueChanged(int)), &m_infoTextOpacityCompressor, SLOT(start()));
    connect(&m_infoTextOpacityCompressor, SIGNAL(timeout()), SLOT(slotUpdateLayerInfoTextOpacity()));

    // info-text inline checkbox
    infoTextInlineChkbox = new QCheckBox(i18nc("@item:inmenu Layers Docker settings, checkbox", "Inline"), this);
    infoTextInlineChkbox->setChecked(cfg.useInlineLayerInfoText());
    infoTextInlineChkbox->setToolTip(i18nc("@item:tooltip", "If enabled, show blending info beside layer names.\n"
                                                            "If disabled, show below layer names (when enough space)."));
    if (infoTextCombobox->currentIndex() == 0) {
        infoTextInlineChkbox->setDisabled(true);
    }

    QWidgetAction *chkboxAction = new QWidgetAction(this);
    chkboxAction->setDefaultWidget(infoTextInlineChkbox);
    configureMenu->addAction(chkboxAction);
    connect(infoTextInlineChkbox, SIGNAL(stateChanged(int)), SLOT(slotUpdateUseInlineLayerInfoText()));

    layerSelectionCheckBox = new QCheckBox(
        i18nc("@item:inmenu Layers Docker settings, checkbox", "Checkbox for Selecting Layers"), this);
    layerSelectionCheckBox->setToolTip(i18nc("@item:tooltip", "Show checkbox to select/unselect layers."));
    layerSelectionCheckBox->setChecked(cfg.useLayerSelectionCheckbox());

    QWidgetAction *layerSelectionAction = new QWidgetAction(this);
    layerSelectionAction->setDefaultWidget(layerSelectionCheckBox);
    configureMenu->addAction(layerSelectionAction);
    connect(layerSelectionCheckBox, SIGNAL(stateChanged(int)), SLOT(slotUpdateUseLayerSelectionCheckbox()));

    m_screenMigrationTracker.reset(new KisScreenMigrationTracker(m_wdgLayerBox->listLayers));
    connect(m_screenMigrationTracker.data(), &KisScreenMigrationTracker::sigScreenOrResolutionChanged,
            this, &LayerBox::slotSyncThumbnailIconSize);
}

LayerBox::~LayerBox()
{
    delete m_wdgLayerBox;
}


void expandNodesRecursively(KisNodeSP root, QPointer<KisNodeFilterProxyModel> filteringModel, NodeView *nodeView)
{
    if (!root) return;
    if (filteringModel.isNull()) return;
    if (!nodeView) return;

    nodeView->blockSignals(true);

    KisNodeSP node = root->firstChild();
    while (node) {
        QModelIndex idx = filteringModel->indexFromNode(node);
        if (idx.isValid()) {
            nodeView->setExpanded(idx, !node->collapsed());
        }
        if (!node->collapsed() && node->childCount() > 0) {
            expandNodesRecursively(node, filteringModel, nodeView);
        }
        node = node->nextSibling();
    }
    nodeView->blockSignals(false);
}

void LayerBox::slotAddLayerBnClicked()
{
    if (m_canvas) {
        // ImageStudio: always a new pixel layer above the active one, even
        // with several layers selected (Krita grouped them instead)
        KisActionManager *actions = m_canvas->viewManager()->actionManager();
        const Qt::KeyboardModifiers mods = QApplication::keyboardModifiers();
        // Alt-click opens the New Layer dialog, as in the classic editor
        if ((mods & Qt::AltModifier) && !(mods & Qt::ControlModifier)) {
            if (KisAction *dlg = actions->actionByName("is_new_layer")) {
                dlg->trigger();
                return;
            }
        }
        if (KisAction *action = actions->actionByName("add_new_paint_layer")) {
            action->trigger();
        }
        afterNewLayerButton(mods);
    }
}

void LayerBox::afterNewLayerButton(Qt::KeyboardModifiers mods)
{
    if (!m_canvas || !m_nodeManager) return;
    // Ctrl-click: the new layer goes below the active one
    if (mods & Qt::ControlModifier) {
        m_nodeManager->lowerNode();
    }
    // Alt-click: name and set up the new layer straight away, as the
    // classic editor's New Layer dialog does
    if (mods & Qt::AltModifier) {
        if (KisAction *props = m_canvas->viewManager()->actionManager()->actionByName("layer_properties")) {
            props->trigger();
        }
    }
}

void LayerBox::setViewManager(KisViewManager* kisview)
{
    m_nodeManager = kisview->nodeManager();

    // ImageStudio: F7 shows or hides the Layers panel, as in the classic editor
    if (KisAction *toggle = kisview->actionManager()->createAction("is_toggle_layers_panel")) {
        connect(toggle, &QAction::triggered, this, [this]() {
            if (isVisible() && !visibleRegion().isEmpty()) {
                hide();
            } else {
                show();
                raise();
            }
        });
    }

    if (m_nodeManager) {
        connect(m_nodeManager, SIGNAL(sigNodeActivated(KisNodeSP)), SLOT(slotForgetAboutSavedNodeBeforeEditSelectionMode()));
    }

    // ImageStudio: Select > Isolate Layers filters this panel to the
    // selected layers; Krita's canvas isolation stays for Alt-click on a mask
    m_isolateLayersAction = kisview->actionManager()->createAction("is_isolate_layers");
    if (m_isolateLayersAction) {
        connect(m_isolateLayersAction, SIGNAL(toggled(bool)), this, SLOT(setLayersIsolated(bool)));
    }

    kisview->actionManager()->
            addAction(m_showGlobalSelectionMask->objectName(),
                      m_showGlobalSelectionMask);

    connect(m_wdgLayerBox->bnAdd, SIGNAL(clicked()), this, SLOT(slotAddLayerBnClicked()));

    connectActionToButton(kisview, m_wdgLayerBox->bnDuplicate, "duplicatelayer");

    KisActionManager *actionManager = kisview->actionManager();

    KisAction *action = actionManager->createAction("RenameCurrentLayer");
    Q_ASSERT(action);
    connect(action, SIGNAL(triggered()), this, SLOT(slotRenameCurrentNode()));

    m_propertiesAction = actionManager->createAction("layer_properties");
    Q_ASSERT(m_propertiesAction);
    new SyncButtonAndAction(m_propertiesAction, m_wdgLayerBox->bnProperties, this);
    connect(m_propertiesAction, SIGNAL(triggered()), this, SLOT(slotPropertiesClicked()));

    connect(m_opLayerMenu, SIGNAL(aboutToShow()), this, SLOT(slotLayerOpMenuOpened()));

    // It's necessary to clear the layer operations menu when it closes, else
    // the color selector can't be shared with the right-click context menu
    connect(m_opLayerMenu, SIGNAL(aboutToHide()), this, SLOT(slotLayerOpMenuClosed()));

    m_removeAction = actionManager->createAction("remove_layer");
    Q_ASSERT(m_removeAction);
    new SyncButtonAndAction(m_removeAction, m_wdgLayerBox->bnDelete, this);
    connect(m_removeAction, SIGNAL(triggered()), this, SLOT(slotRmClicked()));

    action = actionManager->createAction("move_layer_up");
    Q_ASSERT(action);
    new SyncButtonAndAction(action, m_wdgLayerBox->bnRaise, this);
    connect(action, SIGNAL(triggered()), this, SLOT(slotRaiseClicked()));

    action = actionManager->createAction("move_layer_down");
    Q_ASSERT(action);
    new SyncButtonAndAction(action, m_wdgLayerBox->bnLower, this);
    connect(action, SIGNAL(triggered()), this, SLOT(slotLowerClicked()));

    m_changeCloneSourceAction = actionManager->createAction("set-copy-from");
    Q_ASSERT(m_changeCloneSourceAction);
    connect(m_changeCloneSourceAction, &KisAction::triggered,
            this, &LayerBox::slotChangeCloneSourceClicked);

    m_layerToggleSolo = actionManager->createAction("toggle_layer_soloing");
    connect(m_layerToggleSolo, SIGNAL(triggered(bool)), this, SLOT(toggleActiveLayerSolo()));

    // ImageStudio bottom bar
    connectActionToButton(kisview, m_bnMask, "add_new_transparency_mask");
    if (KisAction *group = actionManager->actionByName("add_new_group_layer")) {
        // ImageStudio: Ctrl-click adds the group below the active layer,
        // Alt-click names it straight away, as in the classic editor
        connect(m_bnGroup, &QAbstractButton::clicked, this, [this, group]() {
            const Qt::KeyboardModifiers mods = QApplication::keyboardModifiers();
            group->trigger();
            afterNewLayerButton(mods);
        });
        connect(group, SIGNAL(sigEnableSlaves(bool)), m_bnGroup, SLOT(setEnabled(bool)));
    }

    // fx: each entry opens Layer Style on that effect and switches it on.
    // The numbers are the rows of the Layer Style dialog's effect list.
    m_styleMenu->clear();
    KisAction *styleAction = actionManager->actionByName("layer_style");
    if (styleAction) {
        connect(styleAction, SIGNAL(sigEnableSlaves(bool)), m_bnStyle, SLOT(setEnabled(bool)));
    }
    const QList<QPair<QString, int>> effects = {
        {i18n("Blending Options..."), 0},
        {QString(), -1},
        {i18n("Bevel && Emboss..."), 6},
        {i18n("Stroke..."), 13},
        {i18n("Inner Shadow..."), 3},
        {i18n("Inner Glow..."), 5},
        {i18n("Satin..."), 9},
        {i18n("Color Overlay..."), 10},
        {i18n("Gradient Overlay..."), 11},
        {i18n("Pattern Overlay..."), 12},
        {i18n("Outer Glow..."), 4},
        {i18n("Drop Shadow..."), 2},
    };
    for (const auto &e : effects) {
        if (e.second < 0) {
            m_styleMenu->addSeparator();
            continue;
        }
        const int row = e.second;
        QAction *a = m_styleMenu->addAction(e.first);
        connect(a, &QAction::triggered, this, [styleAction, row]() {
            if (!styleAction) return;
            KisConfig cfg(false);
            cfg.writeEntry("KisDlgLayerStyle::current", row);
            cfg.writeEntry("KisDlgLayerStyle::enableOnOpen", row > 0);
            styleAction->trigger();
        });
    }

    // fill and adjustment layers, grouped like the classic desktop editor.
    // Entries Krita has no engine for yet stay greyed out.
    m_adjustmentMenu->clear();
    struct Entry { QString text; QString id; bool fill; };
    QList<QList<Entry>> groups = {
        {{i18n("Solid Color..."), "color", true},
         {i18n("Gradient..."), "gradient", true},
         {i18n("Pattern..."), "pattern", true}},
    };
    // Photoshop's adjustments, in its order (shared with Layer > New
    // Adjustment Layer and the Adjustments panel)
    Q_FOREACH (const KisImageStudioAdjustments::Entry &a, KisImageStudioAdjustments::entries()) {
        while (groups.size() <= a.group + 1) groups.append(QList<Entry>());
        groups[a.group + 1].append({a.filterId == QLatin1String("invert") ? a.title : a.title + QStringLiteral("..."), a.filterId, false});
    }
    QPointer<KisNodeManager> nodeManager = m_nodeManager;
    for (int g = 0; g < groups.size(); ++g) {
        if (g > 0) m_adjustmentMenu->addSeparator();
        for (const Entry &e : groups[g]) {
            QAction *a = m_adjustmentMenu->addAction(e.text);
            const bool available = !e.id.isEmpty()
                && (e.fill ? bool(KisGeneratorRegistry::instance()->value(e.id))
                           : bool(KisFilterRegistry::instance()->value(e.id)));
            if (!available) {
                a->setEnabled(false);
                a->setToolTip(i18n("Not available yet"));
                continue;
            }
            const QString id = e.id;
            const bool fill = e.fill;
            connect(a, &QAction::triggered, this, [nodeManager, id, fill]() {
                if (!nodeManager) return;
                if (fill) nodeManager->createFillLayer(id);
                else nodeManager->createAdjustmentLayer(id);
            });
        }
    }
    if (KisAction *a = actionManager->actionByName("add_new_adjustment_layer")) {
        connect(a, SIGNAL(sigEnableSlaves(bool)), m_bnAdjustment, SLOT(setEnabled(bool)));
    }
}

void LayerBox::setCanvas(KoCanvasBase *canvas)
{
    if (m_canvas == canvas)
        return;

    setEnabled(canvas != 0);

    if (m_canvas) {
        m_canvas->disconnectCanvasObserver(this);
        m_nodeModel->setIdleTaskManager(0);
        m_nodeModel->setDummiesFacade(0, 0, 0, 0, 0);
        m_selectionActionsAdapter.reset();

        if (m_image) {
            KisImageAnimationInterface *animation = m_image->animationInterface();
            animation->disconnect(this);
        }

        disconnect(m_image, 0, this, 0);
        disconnect(m_nodeManager, 0, this, 0);
        disconnect(m_nodeModel, 0, m_nodeManager, 0);
        m_nodeManager->slotSetSelectedNodes(KisNodeList());
    }

    // ImageStudio: isolation belongs to the document it was started in
    if (m_isolateLayersAction && m_isolateLayersAction->isChecked()) {
        m_isolateLayersAction->setChecked(false);
    }

    m_canvas = dynamic_cast<KisCanvas2*>(canvas);

    if (m_canvas) {
        m_image = m_canvas->image();
        Q_EMIT imageChanged();

        KisDocument* doc = static_cast<KisDocument*>(m_canvas->imageView()->document());
        KisShapeController *kritaShapeController =
                dynamic_cast<KisShapeController*>(doc->shapeController());
        KisDummiesFacadeBase *kritaDummiesFacade =
                static_cast<KisDummiesFacadeBase*>(kritaShapeController);


        m_selectionActionsAdapter.reset(new KisSelectionActionsAdapter(m_canvas->viewManager()->selectionManager()));
        m_nodeModel->setDummiesFacade(kritaDummiesFacade,
                                      m_image,
                                      kritaShapeController,
                                      m_selectionActionsAdapter.data(),
                                      m_nodeManager);

        if (isVisible()) {
            m_nodeModel->setIdleTaskManager(m_canvas->viewManager()->idleTasksManager());
        }

        connect(m_image, SIGNAL(sigAboutToBeDeleted()), SLOT(notifyImageDeleted()));
        // ImageStudio: thumbnails take the document's shape
        connect(m_image, SIGNAL(sigSizeChanged(QPointF,QPointF)), SLOT(slotUpdateThumbnailAspectRatio()));
        slotUpdateThumbnailAspectRatio();
        connect(m_image, SIGNAL(sigNodeCollapsedChanged()), SLOT(slotNodeCollapsedChanged()));

        // cold start
        if (m_nodeManager) {
            setCurrentNode(m_nodeManager->activeNode());
            // Connection KisNodeManager -> LayerBox
            connect(m_nodeManager, SIGNAL(sigUiNeedChangeActiveNode(KisNodeSP)),
                    this, SLOT(setCurrentNode(KisNodeSP)));

            connect(m_nodeManager,
                    SIGNAL(sigUiNeedChangeSelectedNodes(QList<KisNodeSP>)),
                    SLOT(slotNodeManagerChangedSelection(QList<KisNodeSP>)));
        }
        else {
            setCurrentNode(m_canvas->imageView()->currentNode());
        }

        // Connection LayerBox -> KisNodeManager (isolate layer)
        connect(m_nodeModel, SIGNAL(toggleIsolateActiveNode()),
                m_nodeManager, SLOT(toggleIsolateActiveNode()));

        KisImageAnimationInterface *animation = m_image->animationInterface();
        connect(animation, &KisImageAnimationInterface::sigUiTimeChanged, this, &LayerBox::slotImageTimeChanged);

        expandNodesRecursively(m_image->rootLayer(), m_filteringModel, m_wdgLayerBox->listLayers);
        m_wdgLayerBox->listLayers->scrollTo(m_wdgLayerBox->listLayers->currentIndex());
        updateAvailableLabels();

        addActionToMenu(m_newLayerMenu, "add_new_paint_layer");
        addActionToMenu(m_newLayerMenu, "add_new_group_layer");
        addActionToMenu(m_newLayerMenu, "add_new_clone_layer");
        addActionToMenu(m_newLayerMenu, "add_new_shape_layer");
        addActionToMenu(m_newLayerMenu, "add_new_adjustment_layer");
        addActionToMenu(m_newLayerMenu, "add_new_fill_layer");
        addActionToMenu(m_newLayerMenu, "add_new_file_layer");
        m_newLayerMenu->addSeparator();
        addActionToMenu(m_newLayerMenu, "add_new_transparency_mask");
        addActionToMenu(m_newLayerMenu, "add_new_filter_mask");
        addActionToMenu(m_newLayerMenu, "add_new_fast_color_overlay_mask");
        addActionToMenu(m_newLayerMenu, "add_new_colorize_mask");
        addActionToMenu(m_newLayerMenu, "add_new_transform_mask");
        addActionToMenu(m_newLayerMenu, "add_new_selection_mask");
    }
}


void LayerBox::unsetCanvas()
{
    setEnabled(false);
    if (m_canvas) {
        m_newLayerMenu->clear();
    }

    m_filteringModel->unsetDummiesFacade();
    disconnect(m_image, 0, this, 0);
    disconnect(m_nodeManager, 0, this, 0);
    disconnect(m_nodeModel, 0, m_nodeManager, 0);
    m_nodeManager->slotSetSelectedNodes(KisNodeList());

    m_canvas = 0;
}

void LayerBox::showEvent(QShowEvent *event)
{
    QDockWidget::showEvent(event);

    if (m_canvas) {
        m_nodeModel->setIdleTaskManager(m_canvas->viewManager()->idleTasksManager());
    }
}

void LayerBox::hideEvent(QHideEvent *event)
{
    QDockWidget::hideEvent(event);
    m_nodeModel->setIdleTaskManager(0);
}

void LayerBox::notifyImageDeleted()
{
    setCanvas(0);
}

void LayerBox::updateUI()
{
    if (!m_canvas) return;
    if (!m_nodeManager) return;

    KisNodeSP activeNode = m_nodeManager->activeNode();
    // ImageStudio: while a layer's mask is being edited, the blending mode
    // and Opacity still show and change the layer, as in the classic editor
    if (KisNodeModel::isInlineMask(activeNode)) {
        activeNode = activeNode->parent();
    }

    if (activeNode != m_activeNode) {
        m_activeNodeConnections.clear();
        m_activeNode = activeNode;

        if (activeNode) {
            KisPaintDeviceSP parentLayerDevice = activeNode->parent() ? activeNode->parent()->original() : 0;
            if (parentLayerDevice) {
                // update blending modes availability
                m_activeNodeConnections.addConnection(
                     parentLayerDevice, SIGNAL(colorSpaceChanged(const KoColorSpace*)),
                     this, SLOT(updateUI()));
            }

            m_activeNodeConnections.addConnection(
                    activeNode, SIGNAL(opacityChanged(quint8)),
                    this, SLOT(slotUpdateOpacitySlider(quint8)));
            m_activeNodeConnections.addConnection(
                    activeNode, SIGNAL(fillOpacityChanged(quint8)),
                    this, SLOT(slotUpdateFillField(quint8)));
        }
    }

    m_wdgLayerBox->bnRaise->setEnabled(activeNode && activeNode->isEditable(false) && (activeNode->nextSibling()
                                                                                       || (activeNode->parent() && activeNode->parent() != m_image->root())));
    m_wdgLayerBox->bnLower->setEnabled(activeNode && activeNode->isEditable(false) && (activeNode->prevSibling()
                                                                                       || (activeNode->parent() && activeNode->parent() != m_image->root())));

    m_wdgLayerBox->doubleOpacity->setEnabled(activeNode && activeNode->isEditable(false));

    m_wdgLayerBox->cmbComposite->setEnabled(activeNode && activeNode->isEditable(false));

    if (activeNode) {
        if (activeNode->inherits("KisColorizeMask") || activeNode->inherits("KisLayer")) {

            m_wdgLayerBox->doubleOpacity->setEnabled(true);

            if (!m_wdgLayerBox->doubleOpacity->isDragging()) {
                slotSetOpacity(activeNode->opacity() * 100.0 / 255);
            }

            const KisGroupLayer *group = qobject_cast<const KisGroupLayer*>(activeNode.data());
            const KoCompositeOp* compositeOp = activeNode->compositeOp();
            // ImageStudio: while the list is open the layer shows the mode
            // under the pointer; don't move the list's current row to it
            if (m_blendPreviewNode) {
                // nothing
            } else if (compositeOp) {
                /// the composite op works in the color space of the parent layer,
                /// not the active one.
                KisCompositeOpComboBox *cmb = m_wdgLayerBox->cmbComposite;
                cmb->setPassThroughShown(group != nullptr);
                cmb->validate(compositeOp->colorSpace());
                if (group && group->passThroughMode()) {
                    // groups: Pass Through is the first entry of the list,
                    // as in the classic editor
                    cmb->blockSignals(true);
                    cmb->selectCompositeOp(KoID(COMPOSITE_PASS_THROUGH, i18n("Pass Through")));
                    cmb->blockSignals(false);
                } else {
                    slotSetCompositeOp(compositeOp);
                }
                cmb->setEnabled(activeNode->isEditable(false));
            } else {
                m_wdgLayerBox->cmbComposite->setEnabled(false);
            }
        } else if (activeNode->inherits("KisMask")) {
            m_wdgLayerBox->cmbComposite->setEnabled(false);
            m_wdgLayerBox->doubleOpacity->setEnabled(false);
        }
    }

    updateLockRow();
    updateFillField();
}


/**
 * This method is called *only* when non-GUI code requested the
 * change of the current node
 */
void LayerBox::setCurrentNode(KisNodeSP node)
{
    /**
     * setCanvas() calls to node managed and layer box are coming out-of-sync,
     * so it might happen that setCurrentNode() call will arrive with a node
     * from a different image. We should check that and ignore such calls.
     *
     * TODO: make bootstrapping of layers-related structures a bit more
     * straight-forward. We need to have a single source of truth for the
     * "active layer", and all the initialization should happen in one
     * direction without cycles.
     */
    if (node && m_image && node->graphListener() != m_image.data()) {
        return;
    }

    // ImageStudio: a layer made while layers are isolated (new layer, paste,
    // duplicate) joins them, so it stays listed
    if (node && !m_isolatedNodes.isEmpty()) {
        KisNodeSP layer = (node->inherits("KisMask") && node->parent()) ? node->parent() : node;
        bool inside = false;
        for (KisNodeSP n = layer; n && !inside; n = n->parent()) {
            inside = m_isolatedNodes.contains(KisNodeWSP(n));
        }
        if (!inside) {
            m_isolatedNodes << KisNodeWSP(layer);
            updateLayerFiltering();
        }
    }

    m_filteringModel->setActiveNode(node);

    QModelIndex index = node ? m_filteringModel->indexFromNode(node) : QModelIndex();
    m_filteringModel->setData(index, true, KisNodeModel::ActiveRole);
    updateUI();
}

void LayerBox::slotModelReset()
{
    if(m_nodeModel->hasDummiesFacade()) {
        QItemSelection selection;
        Q_FOREACH (const KisNodeSP node, m_nodeManager->selectedNodes()) {
            const QModelIndex &idx = m_filteringModel->indexFromNode(node);
            if(idx.isValid()){
                QItemSelectionRange selectionRange(idx);
                selection << selectionRange;
            }
        }

        m_wdgLayerBox->listLayers->selectionModel()->select(selection, QItemSelectionModel::ClearAndSelect);
    }

    updateUI();
}

void LayerBox::slotSetCompositeOp(const KoCompositeOp* compositeOp)
{
    KoID opId = KoCompositeOpRegistry::instance().getKoID(compositeOp->id());

    m_wdgLayerBox->cmbComposite->blockSignals(true);
    m_wdgLayerBox->cmbComposite->selectCompositeOp(opId);
    m_wdgLayerBox->cmbComposite->blockSignals(false);
}

// range: 0-100
void LayerBox::slotSetOpacity(double opacity)
{
    Q_ASSERT(opacity >= 0 && opacity <= 100);
    m_wdgLayerBox->doubleOpacity->blockSignals(true);
    m_wdgLayerBox->doubleOpacity->setValue(opacity);
    m_wdgLayerBox->doubleOpacity->blockSignals(false);
}

void LayerBox::slotUpdateOpacitySlider(quint8 value) {
    double percentage = value * 100.0 / 255.0;

    m_wdgLayerBox->doubleOpacity->blockSignals(true);
    m_wdgLayerBox->doubleOpacity->setValue(percentage);
    m_wdgLayerBox->doubleOpacity->blockSignals(false);
}

void LayerBox::slotContextMenuRequested(const QPoint &pos, const QModelIndex &index)
{
    KisNodeList nodes = m_nodeManager->selectedNodes();
    KisNodeSP activeNode = m_nodeManager->activeNode();
    if (nodes.isEmpty() || !activeNode) return;

    if (m_canvas) {
        QMenu menu;
        if (m_wdgLayerBox->listLayers->effectsRowAt(pos, index) >= 0) {
            fillEffectsMenu(&menu, index);
        } else if (m_wdgLayerBox->listLayers->isMaskThumbnailAt(pos, index) &&
            index.data(KisNodeModel::InlineMaskLinkedRole).isValid()) {
            fillMaskMenu(&menu);
        } else if (m_wdgLayerBox->listLayers->isThumbnailAt(pos, index)) {
            fillThumbnailMenu(&menu);
        } else {
            fillPhotoshopLayerMenu(&menu, false, index);
        }
        menu.exec(pos);
    }
}

namespace {
// ImageStudio: layer style changes made by the Effects menu's commands
typedef QVector<QPair<KisLayerSP, KisPSDLayerStyleSP>> LayerStyleChanges;

// shows styles on the canvas without an undo step (dialog previews)
struct EffectsPreviewStroke : public KisSimpleStrokeStrategy
{
    EffectsPreviewStroke(const LayerStyleChanges &changes)
        : KisSimpleStrokeStrategy(QLatin1String("ImageStudioEffectsPreview")),
          m_changes(changes)
    {
        setClearsRedoOnStart(false);
        enableJob(JOB_INIT, true);
    }

    void initStrokeCallback() override {
        for (const auto &c : m_changes) {
            KisSetLayerStyleCommand::updateLayerStyle(c.first, c.second);
        }
    }

private:
    LayerStyleChanges m_changes;
};

void previewLayerStyles(KisImageSP image, const LayerStyleChanges &changes)
{
    if (!image || changes.isEmpty()) return;
    KisStrokeId id = image->startStroke(new EffectsPreviewStroke(changes));
    image->endStroke(id);
}

// one undo step; \p oldStyles and \p newStyles name the same layers
void commitLayerStyles(KisImageSP image, const LayerStyleChanges &oldStyles,
                       const LayerStyleChanges &newStyles, const KUndo2MagicString &text)
{
    if (!image || newStyles.isEmpty()) return;
    KUndo2Command *parent = new KUndo2Command(text);
    for (int i = 0; i < newStyles.size(); ++i) {
        new KisSetLayerStyleCommand(newStyles[i].first, oldStyles[i].second, newStyles[i].second, parent);
    }
    KisProcessingApplicator::runSingleCommandStrokeInOneRedraw(image, parent);
}

KisPSDLayerStyleSP cloneStyle(KisPSDLayerStyleSP style)
{
    KisPSDLayerStyleSP copy = style->clone().dynamicCast<KisPSDLayerStyle>();
    // a new id, or a saved file may take it for the old style
    if (copy) copy->setUuid(QUuid::createUuid());
    return copy;
}

bool hasEffects(KisLayerSP layer)
{
    return layer && layer->layerStyle() && !KisLayerEffectsList::entries(layer->layerStyle()).isEmpty();
}

QVector<KisLayerSP> layersWithEffects(KisImageSP image)
{
    QVector<KisLayerSP> result;
    if (!image) return result;
    KisLayerUtils::recursiveApplyNodes(image->root(), [&result](KisNodeSP node) {
        KisLayerSP layer = qobject_cast<KisLayer*>(node.data());
        if (layer && !node->isFakeNode() && hasEffects(layer)) {
            result << layer;
        }
    });
    return result;
}

// the dialogs' OK / Cancel / Preview column, as in the classic editor
QCheckBox *addDialogButtons(QDialog *dlg, QHBoxLayout *outer)
{
    QVBoxLayout *column = new QVBoxLayout();
    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                                     Qt::Vertical, dlg);
    QObject::connect(buttons, &QDialogButtonBox::accepted, dlg, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, dlg, &QDialog::reject);
    QCheckBox *preview = new QCheckBox(i18n("Preview"), dlg);
    preview->setChecked(true);
    column->addWidget(buttons);
    column->addWidget(preview);
    column->addStretch(1);
    outer->addLayout(column);
    return preview;
}
} // namespace

void LayerBox::fillEffectsMenu(QMenu *menu, const QModelIndex &index)
{
    // ImageStudio: the classic editor's menu for the effects under a layer.
    // Items that don't apply are greyed out, never hidden.
    KisNodeSP activeNode = m_nodeManager ? m_nodeManager->activeNode() : KisNodeSP();
    KisLayerSP layer = qobject_cast<KisLayer*>(activeNode.data());
    const bool layerHasEffects = hasEffects(layer);
    KisAction *styleAction = m_canvas ? m_canvas->viewManager()->actionManager()->actionByName("layer_style") : nullptr;
    const bool canEditStyle = styleAction && styleAction->isEnabled() && layer;

    auto addCommand = [this, menu](const QString &text, std::function<void ()> f, bool enabled = true) {
        QAction *a = menu->addAction(text);
        a->setEnabled(enabled);
        connect(a, &QAction::triggered, this, f);
        return a;
    };

    {
        const QPersistentModelIndex row(index.siblingAtColumn(0));
        QAbstractItemModel *model = const_cast<QAbstractItemModel*>(index.model());
        const bool on = index.data(KisNodeModel::LayerEffectsEnabledRole).toBool();
        addCommand(on ? i18n("Disable Layer Effects") : i18n("Enable Layer Effects"), [model, row, on]() {
            if (model && row.isValid()) {
                model->setData(row, !on, KisNodeModel::LayerEffectsEnabledRole);
            }
        }, layerHasEffects && model);
    }
    menu->addSeparator();
    addBlendingOptionsAction(menu);
    menu->addSeparator();

    // each one opens Layer Style on that effect and switches it on; the
    // numbers are the rows of the Layer Style dialog's effect list
    const QList<QPair<QString, int>> effects = {
        {i18n("Bevel && Emboss..."), 6},
        {i18n("Stroke..."), 13},
        {i18n("Inner Shadow..."), 3},
        {i18n("Inner Glow..."), 5},
        {i18n("Satin..."), 9},
        {i18n("Color Overlay..."), 10},
        {i18n("Gradient Overlay..."), 11},
        {i18n("Pattern Overlay..."), 12},
        {i18n("Outer Glow..."), 4},
        {i18n("Drop Shadow..."), 2},
    };
    for (const auto &e : effects) {
        const int page = e.second;
        addCommand(e.first, [styleAction, page]() {
            if (!styleAction) return;
            KisConfig cfg(false);
            cfg.writeEntry("KisDlgLayerStyle::current", page);
            cfg.writeEntry("KisDlgLayerStyle::enableOnOpen", true);
            styleAction->trigger();
        }, canEditStyle);
    }
    menu->addSeparator();

    addProxyAction(menu, i18n("Copy Layer Style"), "copy_layer_style");
    {
        QAction *a = addProxyAction(menu, i18n("Paste Layer Style"), "paste_layer_style");
        a->setEnabled(a->isEnabled() && KisClipboard::instance()->hasLayerStyles());
    }
    addCommand(i18n("Clear Layer Style"), [this]() { clearLayerStyle(); }, layerHasEffects);
    menu->addSeparator();

    addCommand(i18n("Global Light..."), [this]() { showGlobalLightDialog(); }, bool(m_image));
    // effects as layers of their own: no engine for it yet
    addPlannedAction(menu, i18n("Create Layer"));
    {
        const QVector<KisLayerSP> all = layersWithEffects(m_image);
        bool anyShown = false;
        Q_FOREACH (KisLayerSP l, all) {
            anyShown |= l->layerStyle()->isEnabled();
        }
        addCommand(anyShown || all.isEmpty() ? i18n("Hide All Effects") : i18n("Show All Effects"),
                   [this, anyShown]() { setAllEffectsShown(!anyShown); }, !all.isEmpty());
    }
    addCommand(i18n("Scale Effects..."), [this]() { showScaleEffectsDialog(); }, layerHasEffects);
}

void LayerBox::setAllEffectsShown(bool show)
{
    LayerStyleChanges oldStyles, newStyles;
    Q_FOREACH (KisLayerSP layer, layersWithEffects(m_image)) {
        if (layer->layerStyle()->isEnabled() == show) continue;
        KisPSDLayerStyleSP style = cloneStyle(layer->layerStyle());
        if (!style) continue;
        style->setEnabled(show);
        oldStyles << qMakePair(layer, layer->layerStyle());
        newStyles << qMakePair(layer, style);
    }
    commitLayerStyles(m_image, oldStyles, newStyles,
                      show ? kundo2_i18n("Show All Effects") : kundo2_i18n("Hide All Effects"));
}

void LayerBox::showGlobalLightDialog()
{
    KisImageSP image = m_image;
    if (!image) return;

    // the light the document's effects use now: the active layer's first,
    // then any other layer's, else the classic defaults
    int angle = 120;
    int altitude = 30;
    {
        KisLayerSP active = qobject_cast<KisLayer*>(m_nodeManager ? m_nodeManager->activeNode().data() : nullptr);
        bool found = active && KisLayerEffectsList::globalLight(active->layerStyle(), &angle, &altitude);
        if (!found) {
            Q_FOREACH (KisLayerSP layer, layersWithEffects(image)) {
                if (KisLayerEffectsList::globalLight(layer->layerStyle(), &angle, &altitude)) break;
            }
        }
    }

    LayerStyleChanges originals;
    KisLayerUtils::recursiveApplyNodes(image->root(), [&originals](KisNodeSP node) {
        KisLayerSP layer = qobject_cast<KisLayer*>(node.data());
        if (layer && !node->isFakeNode() && layer->layerStyle()) {
            originals << qMakePair(layer, layer->layerStyle());
        }
    });

    QDialog dlg(this);
    dlg.setWindowTitle(i18n("Global Light"));
    QHBoxLayout *outer = new QHBoxLayout(&dlg);
    QGroupBox *box = new QGroupBox(i18n("Global Light"), &dlg);
    QGridLayout *grid = new QGridLayout(box);
    KisAngleSelector *angleField = new KisAngleSelector(box);
    angleField->setFlipOptionsMode(KisAngleSelector::FlipOptionsMode_NoFlipOptions);
    angleField->setRange(-180, 180);
    angleField->setDecimals(0);
    angleField->setAngle(angle);
    QSpinBox *altitudeField = new QSpinBox(box);
    altitudeField->setRange(0, 90);
    altitudeField->setSuffix(QStringLiteral("°"));
    altitudeField->setValue(altitude);
    grid->addWidget(new QLabel(i18n("Angle:"), box), 0, 0, Qt::AlignRight);
    grid->addWidget(angleField, 0, 1);
    grid->addWidget(new QLabel(i18n("Altitude:"), box), 1, 0, Qt::AlignRight);
    grid->addWidget(altitudeField, 1, 1, Qt::AlignLeft);
    outer->addWidget(box, 1);
    QCheckBox *preview = addDialogButtons(&dlg, outer);

    auto makeStyles = [&]() {
        LayerStyleChanges result;
        for (const auto &o : originals) {
            KisPSDLayerStyleSP style = cloneStyle(o.second);
            if (style && KisLayerEffectsList::setGlobalLight(style, qRound(angleField->angle()), altitudeField->value())) {
                result << qMakePair(o.first, style);
            }
        }
        return result;
    };
    auto originalsOf = [&](const LayerStyleChanges &changes) {
        LayerStyleChanges result;
        for (const auto &c : changes) {
            KisPSDLayerStyleSP old;
            for (const auto &o : originals) {
                if (o.first == c.first) old = o.second;
            }
            result << qMakePair(c.first, old);
        }
        return result;
    };

    bool previewed = false;
    QTimer compressor;
    compressor.setSingleShot(true);
    compressor.setInterval(60);
    connect(&compressor, &QTimer::timeout, &dlg, [&]() {
        if (preview->isChecked()) {
            previewLayerStyles(image, makeStyles());
            previewed = true;
        } else if (previewed) {
            previewLayerStyles(image, originals);
            previewed = false;
        }
    });
    auto schedule = [&compressor]() { compressor.start(); };
    connect(angleField, &KisAngleSelector::angleChanged, &dlg, schedule);
    connect(altitudeField, QOverload<int>::of(&QSpinBox::valueChanged), &dlg, schedule);
    connect(preview, &QCheckBox::toggled, &dlg, schedule);

    const bool accepted = dlg.exec() == QDialog::Accepted;
    compressor.stop();
    if (accepted) {
        const LayerStyleChanges newStyles = makeStyles();
        commitLayerStyles(image, originalsOf(newStyles), newStyles, kundo2_i18n("Global Light"));
    } else if (previewed) {
        previewLayerStyles(image, originals);
    }
}

void LayerBox::showScaleEffectsDialog()
{
    KisImageSP image = m_image;
    KisLayerSP layer = qobject_cast<KisLayer*>(m_nodeManager ? m_nodeManager->activeNode().data() : nullptr);
    if (!image || !hasEffects(layer)) return;
    const KisPSDLayerStyleSP original = layer->layerStyle();

    QDialog dlg(this);
    dlg.setWindowTitle(i18n("Scale Layer Effects"));
    QHBoxLayout *outer = new QHBoxLayout(&dlg);
    QHBoxLayout *row = new QHBoxLayout();
    KisPopupSliderField *scale = new KisPopupSliderField(&dlg);
    scale->setRange(1, 1000);
    scale->setValue(100);
    row->addWidget(new QLabel(i18n("Scale:"), &dlg));
    row->addWidget(scale);
    row->addWidget(new QLabel(i18n("%"), &dlg));
    row->addStretch(1);
    QVBoxLayout *left = new QVBoxLayout();
    left->addLayout(row);
    left->addStretch(1);
    outer->addLayout(left, 1);
    QCheckBox *preview = addDialogButtons(&dlg, outer);

    auto scaled = [&]() {
        KisPSDLayerStyleSP style = cloneStyle(original);
        if (style) KisLayerEffectsList::scaleEffects(style, scale->value() / 100.0);
        return style;
    };

    bool previewed = false;
    QTimer compressor;
    compressor.setSingleShot(true);
    compressor.setInterval(60);
    connect(&compressor, &QTimer::timeout, &dlg, [&]() {
        if (preview->isChecked()) {
            if (KisPSDLayerStyleSP style = scaled()) {
                previewLayerStyles(image, {qMakePair(layer, style)});
                previewed = true;
            }
        } else if (previewed) {
            previewLayerStyles(image, {qMakePair(layer, original)});
            previewed = false;
        }
    });
    auto schedule = [&compressor]() { compressor.start(); };
    connect(scale, &KisPopupSliderField::valueChanged, &dlg, schedule);
    connect(preview, &QCheckBox::toggled, &dlg, schedule);

    const bool accepted = dlg.exec() == QDialog::Accepted;
    compressor.stop();
    if (accepted && !qFuzzyCompare(scale->value(), 100.0)) {
        if (KisPSDLayerStyleSP style = scaled()) {
            commitLayerStyles(image, {qMakePair(layer, original)}, {qMakePair(layer, style)},
                              kundo2_i18n("Scale Effects"));
            return;
        }
    }
    if (previewed) {
        previewLayerStyles(image, {qMakePair(layer, original)});
    }
}

void LayerBox::fillMaskMenu(QMenu *menu)
{
    // ImageStudio: the layer mask's right-click menu, as in the classic editor
    KisViewManager *view = m_canvas ? m_canvas->viewManager() : nullptr;
    KisNodeSP layer = KisLayerMaskActions::targetLayer(view);
    if (!view || !KisLayerMaskActions::maskOf(layer)) return;

    auto add = [this, menu](const QString &text, std::function<void ()> f, bool enabled = true) {
        QAction *a = menu->addAction(text);
        a->setEnabled(enabled);
        connect(a, &QAction::triggered, this, f);
        return a;
    };

    add(KisLayerMaskActions::isEnabled(layer) ? i18n("Disable Layer Mask") : i18n("Enable Layer Mask"),
        [view, layer]() { KisLayerMaskActions::toggleEnabled(view, layer); });
    menu->addSeparator();
    add(i18n("Delete Layer Mask"), [view, layer]() { KisLayerMaskActions::deleteMask(view, layer); });
    add(i18n("Apply Layer Mask"), [view, layer]() { KisLayerMaskActions::applyMask(view, layer); },
        KisLayerMaskActions::canApply(layer));
    menu->addSeparator();
    add(i18n("Add Mask To Selection"),
        [view, layer]() { KisLayerMaskActions::maskToSelection(view, layer, SELECTION_ADD); });
    add(i18n("Subtract Mask From Selection"),
        [view, layer]() { KisLayerMaskActions::maskToSelection(view, layer, SELECTION_SUBTRACT); });
    add(i18n("Intersect Mask With Selection"),
        [view, layer]() { KisLayerMaskActions::maskToSelection(view, layer, SELECTION_INTERSECT); });
    menu->addSeparator();
    add(i18n("Select and Mask..."), [view, layer]() { KisLayerMaskActions::selectAndMask(view, layer); });
    menu->addSeparator();
    add(i18n("Mask Options..."), [view, layer]() { KisLayerMaskActions::maskOptions(view, layer); });
}

QAction *LayerBox::addProxyAction(QMenu *menu, const QString &text, const QString &actionId)
{
    KisAction *source = m_canvas ? m_canvas->viewManager()->actionManager()->actionByName(actionId) : nullptr;
    // an empty text takes the command's own (e.g. "Quick Export as JPG")
    QAction *a = menu->addAction(!text.isEmpty() || !source ? text : source->text().remove(QLatin1Char('&')));
    if (!source) {
        a->setEnabled(false);
        return a;
    }
    a->setEnabled(source->isEnabled());
    // show the command's shortcut without making the menu entry own it
    a->setShortcut(source->shortcut());
    a->setShortcutContext(Qt::WidgetShortcut);
    connect(a, &QAction::triggered, source, &QAction::trigger);
    return a;
}

QAction *LayerBox::addPlannedAction(QMenu *menu, const QString &text)
{
    QAction *a = menu->addAction(text);
    a->setEnabled(false);
    a->setToolTip(i18n("Not available yet"));
    return a;
}

QAction *LayerBox::addBlendingOptionsAction(QMenu *menu)
{
    KisNodeSP activeNode = m_nodeManager ? m_nodeManager->activeNode() : KisNodeSP();
    KisLayerSP layer = dynamic_cast<KisLayer*>(activeNode.data());
    KisAction *style = m_canvas ? m_canvas->viewManager()->actionManager()->actionByName("layer_style") : nullptr;
    QAction *a = menu->addAction(i18n("Blending Options..."));
    a->setEnabled(style && style->isEnabled() && layer);
    connect(a, &QAction::triggered, this, [style]() {
        if (!style) return;
        KisConfig cfg(false);
        cfg.writeEntry("KisDlgLayerStyle::current", 0);
        cfg.writeEntry("KisDlgLayerStyle::enableOnOpen", false);
        style->trigger();
    });
    return a;
}

void LayerBox::addColorLabelActions(QMenu *menu)
{
    KisNodeSP activeNode = m_nodeManager ? m_nodeManager->activeNode() : KisNodeSP();
    // the classic editor's twelve entries and swatches; the numbers are label ids
    const QVector<QColor> labelColors = KisNodeViewColorScheme::instance()->allColorLabels();
    const int current = activeNode ? activeNode->colorLabelIndex() : -1;
    // the menu is light (IsPopupStyle); its swatches are the one place a
    // light menu shows icons, as in the classic editor
    menu->setProperty("isMenuIcons", true);
    const QColor text = Qt::black;
    for (const auto &c : KisNodeViewColorScheme::classicColorLabels()) {
        QAction *a = menu->addAction(c.first);
        a->setCheckable(true);
        a->setChecked(c.second == current);
        a->setIcon(colorLabelSwatch(c.second > 0 && c.second < labelColors.size()
                                    ? labelColors[c.second] : QColor(), text));
        a->setIconVisibleInMenu(true);
        const int label = c.second;
        connect(a, &QAction::triggered, this, [this, label]() { slotColorLabelChanged(label); });
        if (c.second == 0) menu->addSeparator();
    }
}

QIcon LayerBox::colorLabelSwatch(const QColor &color, const QColor &textColor)
{
    // a 12px chip with a darker edge; No Color is a box with a cross
    const qreal dpr = qApp->devicePixelRatio();
    QPixmap chip(QSize(12, 12) * dpr);
    chip.setDevicePixelRatio(dpr);
    chip.fill(Qt::transparent);
    QPainter p(&chip);
    if (color.isValid() && color.alpha() > 0) {
        p.fillRect(QRectF(0, 0, 12, 12), color);
        p.setPen(QPen(color.darker(140), 0));
        p.drawRect(QRectF(0.5, 0.5, 11, 11));
    } else {
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(QPen(textColor, 1));
        p.drawRect(QRectF(0.5, 0.5, 11, 11));
        p.drawLine(QPointF(3, 3), QPointF(9, 9));
        p.drawLine(QPointF(9, 3), QPointF(3, 9));
    }
    return QIcon(chip);
}

bool LayerBox::isBackgroundLayer(KisNodeSP node) const
{
    // the bottom layer of the document named "Background", shown in italic
    return node && m_image && node->parent() == m_image->root() &&
        !node->prevSibling() && node->inherits("KisPaintLayer") &&
        node->name() == i18n("Background");
}

void LayerBox::layerFromBackground()
{
    KisNodeSP node = m_nodeManager ? m_nodeManager->activeNode() : KisNodeSP();
    if (!isBackgroundLayer(node) || !m_image) return;
    // like the classic editor: it becomes "Layer 0", unlocked, and its
    // properties open so it can be named
    if (node->userLocked()) {
        KisLayerPropertiesIcons::setNodePropertyAutoUndo(node, KisLayerPropertiesIcons::locked, false, m_image);
    }
    m_nodeManager->setNodeName(node, i18n("Layer 0"));
    if (KisAction *props = m_canvas->viewManager()->actionManager()->actionByName("layer_properties")) {
        props->trigger();
    }
    updateLockRow();
}

void LayerBox::mergeVisible()
{
    if (!m_image) return;
    KisNodeList visible;
    for (KisNodeSP child = m_image->root()->firstChild(); child; child = child->nextSibling()) {
        if (child->inherits("KisLayer") && child->visible() && !child->isFakeNode()) {
            visible << child;
        }
    }
    if (visible.size() < 2) return;
    KisLayerUtils::mergeMultipleLayers(m_image, visible, visible.last());
}

void LayerBox::clearLayerStyle()
{
    KisNodeSP node = m_nodeManager ? m_nodeManager->activeNode() : KisNodeSP();
    KisLayerSP layer = dynamic_cast<KisLayer*>(node.data());
    if (!layer || !layer->layerStyle() || !m_image) return;
    KisPSDLayerStyleSP empty(new KisPSDLayerStyle());
    KisLayerStyleChangeStroke::run(m_image, layer, layer->layerStyle(), empty);
}

void LayerBox::collapseAllGroups()
{
    NodeView *view = m_wdgLayerBox->listLayers;
    std::function<void (const QModelIndex &)> collapse = [&](const QModelIndex &parent) {
        const int rows = m_filteringModel->rowCount(parent);
        for (int r = 0; r < rows; ++r) {
            const QModelIndex child = m_filteringModel->index(r, 0, parent);
            if (m_filteringModel->hasChildren(child)) {
                collapse(child);
                view->setExpanded(child, false); // collapsed() stores it on the group
            }
        }
    };
    collapse(QModelIndex());
}

void LayerBox::setThumbnailChoice(int size, bool hidden)
{
    KisConfig cfg(false);
    cfg.writeEntry("ImageStudioLayerThumbnailsHidden", hidden);
    if (!hidden) {
        thumbnailSizeSlider->setValue(size);
    }
    slotUpdateThumbnailIconSize();
}

void LayerBox::setThumbnailClipToDocument(bool document)
{
    KisConfig cfg(false);
    cfg.writeEntry("ImageStudioLayerThumbnailClipToDocument", document);
    // the thumbnail cache sees the change and remakes every thumbnail
    slotUpdateThumbnailIconSize();
}

void LayerBox::fillThumbnailMenu(QMenu *menu)
{
    KisNodeSP activeNode = m_nodeManager ? m_nodeManager->activeNode() : KisNodeSP();

    const bool adjustment = activeNode && activeNode->inherits("KisAdjustmentLayer");

    addBlendingOptionsAction(menu);
    {
        // opens Properties on the adjustment's settings (layerProperties)
        QAction *a = addProxyAction(menu, i18n("Edit Adjustment..."), "layer_properties");
        a->setEnabled(a->isEnabled() && activeNode &&
                      (adjustment || activeNode->inherits("KisGeneratorLayer")));
    }
    menu->addSeparator();
    // like PS: an adjustment covers the whole canvas, so Select Pixels on
    // its icon selects all; its transparency has nothing to add or subtract
    addProxyAction(menu, i18n("Select Pixels"), adjustment ? "select_all" : "selectopaque");
    menu->addSeparator();
    QAction *addT = addProxyAction(menu, i18n("Add Transparency Mask"), "selectopaque_add");
    QAction *subT = addProxyAction(menu, i18n("Subtract Transparency Mask"), "selectopaque_subtract");
    QAction *intT = addProxyAction(menu, i18n("Intersect Transparency Mask"), "selectopaque_intersect");
    if (adjustment) {
        Q_FOREACH (QAction *a, QList<QAction *>({addT, subT, intT})) a->setEnabled(false);
    }
    menu->addSeparator();

    KisConfig cfg(true);
    const bool hidden = cfg.readEntry("ImageStudioLayerThumbnailsHidden", false);
    const int size = KisNodeViewColorScheme::instance()->thumbnailSize();
    QActionGroup *sizes = new QActionGroup(menu);
    auto sizeAction = [&](const QString &text, int px, bool none) {
        QAction *a = menu->addAction(text);
        a->setCheckable(true);
        a->setActionGroup(sizes);
        const bool small = size <= (LayerPanelOptionsDialog::SmallThumbnail + LayerPanelOptionsDialog::MediumThumbnail) / 2;
        const bool large = size > (LayerPanelOptionsDialog::MediumThumbnail + LayerPanelOptionsDialog::LargeThumbnail) / 2;
        const int current = small ? LayerPanelOptionsDialog::SmallThumbnail
                          : large ? LayerPanelOptionsDialog::LargeThumbnail
                                  : LayerPanelOptionsDialog::MediumThumbnail;
        a->setChecked(none ? hidden : (!hidden && px == current));
        connect(a, &QAction::triggered, this, [this, px, none]() { setThumbnailChoice(px, none); });
    };
    sizeAction(i18n("No Thumbnails"), 0, true);
    sizeAction(i18n("Small Thumbnails"), LayerPanelOptionsDialog::SmallThumbnail, false);
    sizeAction(i18n("Medium Thumbnails"), LayerPanelOptionsDialog::MediumThumbnail, false);
    sizeAction(i18n("Large Thumbnails"), LayerPanelOptionsDialog::LargeThumbnail, false);
    menu->addSeparator();

    const bool toDocument = cfg.readEntry("ImageStudioLayerThumbnailClipToDocument", true);
    QActionGroup *clip = new QActionGroup(menu);
    QAction *layerBounds = menu->addAction(i18n("Clip Thumbnails to Layer Bounds"));
    QAction *documentBounds = menu->addAction(i18n("Clip Thumbnails to Document Bounds"));
    Q_FOREACH (QAction *a, QList<QAction *>({layerBounds, documentBounds})) {
        a->setCheckable(true);
        a->setActionGroup(clip);
    }
    layerBounds->setChecked(!toDocument);
    documentBounds->setChecked(toDocument);
    connect(layerBounds, &QAction::triggered, this, [this]() { setThumbnailClipToDocument(false); });
    connect(documentBounds, &QAction::triggered, this, [this]() { setThumbnailClipToDocument(true); });
    menu->addSeparator();

    addColorLabelActions(menu->addMenu(i18n("Color")));
}

void LayerBox::fillLayerRowMenu(QMenu *menu, const QModelIndex &index)
{
    KisNodeSP activeNode = m_nodeManager ? m_nodeManager->activeNode() : KisNodeSP();
    KisLayerSP layer = dynamic_cast<KisLayer*>(activeNode.data());

    auto addCommand = [this, menu](const QString &text, std::function<void ()> f, bool enabled = true) {
        QAction *a = menu->addAction(text);
        a->setEnabled(enabled);
        connect(a, &QAction::triggered, this, f);
        return a;
    };
    auto mergeVisibleAction = [&]() {
        QAction *a = addCommand(i18n("Merge Visible"), [this]() { mergeVisible(); }, bool(m_image));
        a->setShortcut(QKeySequence(Qt::SHIFT | Qt::CTRL | Qt::Key_E));
        a->setShortcutContext(Qt::WidgetShortcut);
    };

    if (isBackgroundLayer(activeNode)) {
        // the classic editor's short menu for the Background layer
        addCommand(i18n("Layer from Background..."), [this]() { layerFromBackground(); });
        menu->addSeparator();
        addProxyAction(menu, i18n("New Layer..."), "is_new_layer");
        addProxyAction(menu, i18n("New Group..."), "add_new_group_layer");
        addProxyAction(menu, i18n("Duplicate Layer..."), "duplicatelayer");
        addCommand(i18n("Delete Layer"), [this]() { slotRmClicked(); });
        menu->addSeparator();
        addProxyAction(menu, QString(), "is_layer_quick_export");
        addProxyAction(menu, i18n("Export As..."), "is_layer_export_as");
        menu->addSeparator();
        addCommand(i18n("Collapse All Groups"), [this]() { collapseAllGroups(); });
        menu->addSeparator();
        addProxyAction(menu, i18n("New Artboard..."), "is_new_artboard");
        addProxyAction(menu, i18n("Artboard from Layers..."), "is_artboard_from_layers");
        menu->addSeparator();
        mergeVisibleAction();
        addProxyAction(menu, i18n("Flatten Image"), "flatten_image");
        menu->addSeparator();
        addProxyAction(menu, i18n("Convert to Embedded Object"), "is_convert_to_embedded_object");
        addPlannedAction(menu, i18n("Mask All Objects"));
        return;
    }

    // ImageStudio: the classic editor's layer right-click menu, in its order
    // (Dk, Dec 11 2026). Commands that do not exist yet stay greyed out.
    addProxyAction(menu, i18n("New Layer..."), "is_new_layer");
    addProxyAction(menu, i18n("New Group..."), "add_new_group_layer");
    addProxyAction(menu, i18n("Duplicate Layer..."), "duplicatelayer");
    addCommand(i18n("Delete Layer"), [this]() { slotRmClicked(); }, bool(activeNode));
    menu->addSeparator();
    addProxyAction(menu, QString(), "is_layer_quick_export");
    addProxyAction(menu, i18n("Export As..."), "is_layer_export_as");
    menu->addSeparator();
    addProxyAction(menu, i18n("Merge Down"), "merge_layer");
    mergeVisibleAction();
    addProxyAction(menu, i18n("Flatten Image"), "flatten_image");
    menu->addSeparator();
    addProxyAction(menu, i18n("Lock Layers..."), "toggle_layer_lock");
    addProxyAction(menu, i18n("Rename Layer..."), "RenameCurrentLayer");
    addProxyAction(menu, activeNode && !activeNode->visible() ? i18n("Show Layers") : i18n("Hide Layers"),
                   "toggle_layer_visibility");
    menu->addSeparator();
    addBlendingOptionsAction(menu);
    addPlannedAction(menu, i18n("Harmonize"));
    menu->addSeparator();
    addProxyAction(menu, i18n("New Group from Layers..."), "create_quick_group");
    addCommand(i18n("Collapse All Groups"), [this]() { collapseAllGroups(); });
    addProxyAction(menu, i18n("Frame from Layers..."), "is_frame_from_layers");
    menu->addSeparator();
    addProxyAction(menu, i18n("New Artboard..."), "is_new_artboard");
    addProxyAction(menu, i18n("Artboard from Layers..."), "is_artboard_from_layers");
    menu->addSeparator();
    addProxyAction(menu, i18n("Convert to Embedded Object"), "is_convert_to_embedded_object");
    if (activeNode && activeNode->inherits("KisEmbeddedObjectLayer")) {
        // the classic editor's extra rows for a smart object
        addProxyAction(menu, i18n("New Embedded Object via Copy"), "is_new_embedded_via_copy");
        addProxyAction(menu, i18n("Edit Contents"), "is_edit_embedded_contents");
        addProxyAction(menu, i18n("Export Contents..."), "is_export_embedded_contents");
        addProxyAction(menu, i18n("Replace Contents..."), "is_replace_embedded_contents");
        addPlannedAction(menu, i18n("Relink to File..."));
        addPlannedAction(menu, i18n("Convert to Linked..."));
        addPlannedAction(menu, i18n("Reset Transform"));
        addProxyAction(menu, i18n("Convert to Layers"), "is_embedded_convert_to_layers");
    }
    addPlannedAction(menu, i18n("Mask All Objects"));
    menu->addSeparator();
    {
        // the layer's mask, switched off and on like the classic editor
        KisNodeSP mask = KisNodeModel::inlineMaskOf(activeNode);
        const bool maskOn = mask && mask->visible();
        addCommand(maskOn || !mask ? i18n("Disable Layer Mask") : i18n("Enable Layer Mask"),
                   [this, mask]() {
            if (mask && m_image) {
                KisLayerPropertiesIcons::setNodePropertyAutoUndo(mask, KisLayerPropertiesIcons::visible, !mask->visible(), m_image);
            }
        }, bool(mask));
    }
    // Krita's "inherit alpha" clips a layer to the one below it
    addProxyAction(menu, i18n("Create Clipping Mask"), "toggle_layer_inherit_alpha");
    menu->addSeparator();
    addCommand(i18n("Clear Layer Style"), [this]() { clearLayerStyle(); },
               layer && layer->layerStyle() && !KisLayerEffectsList::entries(layer->layerStyle()).isEmpty());
    menu->addSeparator();
    addProxyAction(menu, i18n("Copy CSS"), "is_copy_css");
    addProxyAction(menu, i18n("Copy SVG"), "is_copy_svg");
    menu->addSeparator();
    addColorLabelActions(menu->addMenu(i18n("Color")));
    Q_UNUSED(index);
}

bool LayerBox::eventFilter(QObject *watched, QEvent *event)
{
    // ImageStudio: layers dropped on the bottom bar's New Layer, Delete and
    // Group buttons (the dragged layers are the selected ones)
    QToolButton *button = qobject_cast<QToolButton *>(watched);
    const bool target = button && (button == m_bnGroup || button == m_wdgLayerBox->bnAdd ||
                                   button == m_wdgLayerBox->bnDelete);
    if (target && (event->type() == QEvent::DragEnter || event->type() == QEvent::DragMove)) {
        QDropEvent *e = static_cast<QDropEvent *>(event);
        if (e->mimeData() && e->mimeData()->hasFormat(QLatin1String(NODE_MIME)) && button->isEnabled()) {
            // a copy, so the layers panel does not also move the layers
            e->setDropAction(Qt::CopyAction);
            e->accept();
            button->setDown(true);
            return true;
        }
    } else if (target && event->type() == QEvent::DragLeave) {
        button->setDown(false);
        return true;
    } else if (target && event->type() == QEvent::Drop) {
        QDropEvent *e = static_cast<QDropEvent *>(event);
        button->setDown(false);
        if (!e->mimeData() || !e->mimeData()->hasFormat(QLatin1String(NODE_MIME)) || !m_canvas) return false;
        e->setDropAction(Qt::CopyAction);
        e->accept();
        KisActionManager *actions = m_canvas->viewManager()->actionManager();
        // run after the drag has finished
        QTimer::singleShot(0, this, [this, button, actions]() {
            if (button == m_wdgLayerBox->bnDelete) {
                // dragging to the trash never asks
                if (m_canvas) m_nodeManager->removeNode();
            } else if (KisAction *a = actions->actionByName(button == m_bnGroup ? "create_quick_group" : "duplicatelayer")) {
                a->trigger();
            }
        });
        return true;
    }
    return QDockWidget::eventFilter(watched, event);
}

void LayerBox::fillPhotoshopLayerMenu(QMenu *menu, bool panelMenu, const QModelIndex &index)
{
    if (!panelMenu) {
        fillLayerRowMenu(menu, index);
        return;
    }

    KisNodeSP activeNode = m_nodeManager ? m_nodeManager->activeNode() : KisNodeSP();
    KisLayerSP layer = dynamic_cast<KisLayer*>(activeNode.data());

    addProxyAction(menu, i18n("New Layer..."), "is_new_layer");
    addProxyAction(menu, i18n("New Group..."), "add_new_group_layer");
    addProxyAction(menu, i18n("Duplicate Layer..."), "duplicatelayer");
    {
        QAction *a = menu->addAction(i18n("Delete Layer"));
        a->setEnabled(bool(activeNode));
        connect(a, &QAction::triggered, this, &LayerBox::slotRmClicked);
    }
    menu->addSeparator();
    addProxyAction(menu, QString(), "is_layer_quick_export");
    addProxyAction(menu, i18n("Export As..."), "is_layer_export_as");
    menu->addSeparator();
    addProxyAction(menu, i18n("Merge Down"), "merge_layer");
    addPlannedAction(menu, i18n("Merge Visible"));
    addProxyAction(menu, i18n("Flatten Image"), "flatten_image");
    menu->addSeparator();
    addProxyAction(menu, i18n("Lock Layers..."), "toggle_layer_lock");
    addProxyAction(menu, i18n("Rename Layer..."), "RenameCurrentLayer");
    addProxyAction(menu, activeNode && !activeNode->visible() ? i18n("Show Layers") : i18n("Hide Layers"),
                   "toggle_layer_visibility");
    menu->addSeparator();
    addBlendingOptionsAction(menu);
    if (panelMenu) {
        addPlannedAction(menu, i18n("Harmonize"));
    }
    menu->addSeparator();
    addProxyAction(menu, i18n("New Group from Layers..."), "create_quick_group");
    addProxyAction(menu, i18n("Frame from Layers..."), "is_frame_from_layers");
    menu->addSeparator();
    addProxyAction(menu, i18n("New Artboard..."), "is_new_artboard");
    addProxyAction(menu, i18n("Artboard from Layers..."), "is_artboard_from_layers");
    menu->addSeparator();
    addProxyAction(menu, i18n("Convert to Embedded Object"), "is_convert_to_embedded_object");
    addPlannedAction(menu, i18n("Mask All Objects"));
    menu->addSeparator();
    // Krita's "inherit alpha" clips a layer to the one below it
    addProxyAction(menu, i18n("Create Clipping Mask"), "toggle_layer_inherit_alpha");
    menu->addSeparator();

    if (panelMenu) {
        addProxyAction(menu, i18n("Copy CSS"), "is_copy_css");
        addProxyAction(menu, i18n("Copy SVG"), "is_copy_svg");
        menu->addSeparator();
        QMenu *filterOptions = menu->addMenu(i18n("Filter Options"));
        addPlannedAction(filterOptions, i18n("Not available yet"));
        QMenu *animation = menu->addMenu(i18n("Animation Options"));
        for (const QString &t : {i18n("Automatic"), i18n("Always Show"), i18n("Never Show")}) {
            addPlannedAction(animation, t);
        }
        QAction *options = menu->addAction(i18n("Panel Options..."));
        connect(options, &QAction::triggered, this, &LayerBox::showPanelOptions);
        if (m_morePanelOptions) {
            menu->addMenu(m_morePanelOptions);
        }
        menu->addSeparator();
        QDockWidget *dock = nullptr;
        for (QWidget *w = parentWidget(); w && !dock; w = w->parentWidget()) {
            dock = qobject_cast<QDockWidget *>(w);
        }
        QAction *close = menu->addAction(i18n("Close"));
        QAction *closeGroup = menu->addAction(i18n("Close Tab Group"));
        close->setEnabled(dock);
        closeGroup->setEnabled(dock);
        connect(close, &QAction::triggered, this, [dock]() { if (dock) dock->close(); });
        connect(closeGroup, &QAction::triggered, this, [dock]() {
            if (!dock) return;
            if (QMainWindow *mw = qobject_cast<QMainWindow *>(dock->parentWidget())) {
                Q_FOREACH (QDockWidget *other, mw->tabifiedDockWidgets(dock)) {
                    other->close();
                }
            }
            dock->close();
        });
    } else {
        addProxyAction(menu, i18n("Copy Layer Style"), "copy_layer_style");
        if (KisClipboard::instance()->hasLayerStyles()) {
            addProxyAction(menu, i18n("Paste Layer Style"), "paste_layer_style");
        }
        addPlannedAction(menu, i18n("Clear Layer Style"));
        menu->addSeparator();

        addColorLabelActions(menu->addMenu(i18n("Color")));

        // everything else Krita offers on a layer stays one level down
        menu->addSeparator();
        QMenu *more = menu->addMenu(i18n("More"));
        updateLayerOpMenu(index, *more);
    }
}

void LayerBox::showPanelOptions()
{
    LayerPanelOptionsDialog dlg(this);
    dlg.setThumbnailSize(KisConfig(true).layerThumbnailSize(false));
    if (dlg.exec() == QDialog::Accepted) {
        // the thumbnail slider in "More Panel Options" applies and stores it
        thumbnailSizeSlider->setValue(dlg.thumbnailSize());
        slotUpdateThumbnailIconSize();
    }
}

void LayerBox::slotRmClicked()
{
    if (!m_canvas) return;
    const bool alt = QApplication::keyboardModifiers() & Qt::AltModifier;
    // ImageStudio: a group with layers in it asks whether its layers go too
    // (Group Only keeps them, moved up out of the group)
    const KisNodeList selected = m_nodeManager->selectedNodes();
    if (!alt && selected.size() == 1 && selected.first()->inherits("KisGroupLayer")) {
        KisNodeSP group = selected.first();
        bool hasLayers = false;
        for (KisNodeSP child = group->firstChild(); child && !hasLayers; child = child->nextSibling()) {
            hasLayers = child->inherits("KisLayer");
        }
        if (hasLayers) {
            switch (KisDeleteGroupQuestion::ask(this, group->name())) {
            case KisDeleteGroupQuestion::GroupAndContents:
                m_nodeManager->removeNode();
                break;
            case KisDeleteGroupQuestion::GroupOnly:
                if (m_nodeManager->activeNode() != group) m_nodeManager->slotNonUiActivatedNode(group);
                m_nodeManager->quickUngroup();
                break;
            case KisDeleteGroupQuestion::Cancel:
                break;
            }
            return;
        }
    }
    // ImageStudio: the trash button and Delete Layer ask first, as in the
    // classic editor; Alt-click deletes straight away
    if (!alt && !confirmDeleteLayers()) {
        return;
    }
    m_nodeManager->removeNode();
}

bool LayerBox::confirmDeleteLayers()
{
    KConfigGroup cfg = KSharedConfig::openConfig()->group("ImageStudio");
    if (cfg.readEntry("DontAskDeleteLayer", false)) return true;
    const KisNodeList nodes = m_nodeManager->selectedNodes();
    if (nodes.isEmpty()) return true;
    const QString text = nodes.size() == 1
        ? (nodes.first()->inherits("KisGroupLayer")
           ? i18n("Delete the group \"%1\"?", nodes.first()->name())
           : i18n("Delete the layer \"%1\"?", nodes.first()->name()))
        : i18n("Delete the selected layers?");
    QMessageBox box(QMessageBox::NoIcon, i18nc("@title:window", "ImageStudio"), text,
                    QMessageBox::Yes | QMessageBox::No, this);
    box.setDefaultButton(QMessageBox::Yes);
    QCheckBox *dontAsk = new QCheckBox(i18n("Don't show again"), &box);
    box.setCheckBox(dontAsk);
    const bool yes = box.exec() == QMessageBox::Yes;
    if (yes && dontAsk->isChecked()) {
        cfg.writeEntry("DontAskDeleteLayer", true);
    }
    return yes;
}

void LayerBox::slotRaiseClicked()
{
    if (!m_canvas) return;
    m_nodeManager->raiseNode();
}

void LayerBox::slotLowerClicked()
{
    if (!m_canvas) return;
    m_nodeManager->lowerNode();
}

void LayerBox::slotPropertiesClicked()
{
    if (!m_canvas) return;
    if (KisNodeSP active = m_nodeManager->activeNode()) {
        m_nodeManager->nodeProperties(active);
    }
}

void LayerBox::slotLayerOpMenuOpened()
{
    if (!m_canvas) return;
    updateLayerOpMenu(m_wdgLayerBox->listLayers->currentIndex(), *m_opLayerMenu);
}

void LayerBox::slotLayerOpMenuClosed()
{
    if (!m_canvas) return;
    m_opLayerMenu->clear();
}

void LayerBox::slotChangeCloneSourceClicked()
{
    if (!m_canvas) return;
    m_nodeManager->changeCloneSource();
}

void LayerBox::slotCompositeOpChanged(int index)
{
    Q_UNUSED(index);
    if (!m_canvas) return;

    // read the pick first: putting the previewed mode back refreshes the list
    const QString compositeOp = m_wdgLayerBox->cmbComposite->selectedCompositeOp().id();
    restoreBlendPreview();

    applyBlendMode(m_nodeManager->activeNode(), compositeOp, true);
}

void LayerBox::applyBlendMode(KisNodeSP node, const QString &opId, bool undoable)
{
    if (!node) return;
    KisGroupLayer *group = qobject_cast<KisGroupLayer*>(node.data());

    if (!undoable) {
        // the hover preview: change the layer directly, no undo step
        if (opId == COMPOSITE_PASS_THROUGH) {
            if (group) group->setPassThroughMode(true);
        } else {
            if (group) group->setPassThroughMode(false);
            node->setCompositeOpId(opId);
        }
        node->setDirty();
        return;
    }

    const bool isPassThrough = group && group->passThroughMode();
    if (opId == COMPOSITE_PASS_THROUGH || isPassThrough) {
        if (!group) return;
        const bool wantPassThrough = opId == COMPOSITE_PASS_THROUGH;
        if (wantPassThrough != isPassThrough) {
            KisBaseNode::PropertyList props = node->sectionModelProperties();
            KisLayerPropertiesIcons::setNodeProperty(&props, KisLayerPropertiesIcons::passThrough, wantPassThrough);
            KisNodePropertyListCommand::setNodePropertiesAutoUndo(node, m_image, props);
        }
        if (wantPassThrough) return;
    }

    const KoColorSpace *cs = node->compositeOp() ? node->compositeOp()->colorSpace()
                                                 : m_nodeManager->activeColorSpace();
    const KoCompositeOp *op = cs ? cs->compositeOp(opId) : nullptr;
    if (op) {
        m_nodeManager->setNodeCompositeOp(node, op);
    }
}

void LayerBox::slotBlendPopupShown()
{
    restoreBlendPreview();
    KisNodeSP node = m_nodeManager ? m_nodeManager->activeNode() : KisNodeSP();
    if (!node || !node->inherits("KisLayer") || !node->isEditable(false)) return;

    m_blendPreviewNode = node;
    m_blendPreviewOrigOp = node->compositeOpId();
    KisGroupLayer *group = qobject_cast<KisGroupLayer*>(node.data());
    m_blendPreviewOrigPassThrough = group && group->passThroughMode();
    m_blendPreviewChanged = false;
}

void LayerBox::slotBlendPopupHidden()
{
    // a click on a mode emits activated() right after the list closes;
    // that path puts the original back itself before applying the pick.
    // Anything else (Esc, clicking away) just puts the original back.
    QTimer::singleShot(0, this, [this]() { restoreBlendPreview(); });
}

void LayerBox::slotBlendPreview(const KoID &op)
{
    if (!m_blendPreviewNode) return;
    applyBlendMode(m_blendPreviewNode, op.id(), false);
    m_blendPreviewChanged = true;
}

void LayerBox::restoreBlendPreview()
{
    if (!m_blendPreviewNode) return;
    KisNodeSP node = m_blendPreviewNode;
    m_blendPreviewNode = nullptr;

    if (m_blendPreviewChanged) {
        KisGroupLayer *group = qobject_cast<KisGroupLayer*>(node.data());
        if (group) group->setPassThroughMode(m_blendPreviewOrigPassThrough);
        node->setCompositeOpId(m_blendPreviewOrigOp);
        node->setDirty();
    }
    m_blendPreviewChanged = false;
    updateUI();
}

void LayerBox::slotOpacityChanged()
{
    if (!m_canvas) return;
    m_nodeManager->setNodeOpacity(m_changedOpacityNode, convertOpacityToInt(m_newOpacity));
}

void LayerBox::slotFillChanged()
{
    if (!m_canvas || !m_changedFillNode) return;
    m_nodeManager->setNodeFillOpacity(m_changedFillNode, convertOpacityToInt(m_newFill));
}

void LayerBox::slotFillSliderMoved(qreal fill)
{
    m_newFill = fill;
    m_changedFillNode = m_activeNode;
    m_nodeFillCompressor.start();
}

void LayerBox::slotUpdateFillField(quint8 value)
{
    if (!m_fillOpacity || m_fillOpacity->isDragging()) return;
    const QSignalBlocker blocker(m_fillOpacity);
    m_fillOpacity->setValue(value * 100.0 / 255.0);
}

void LayerBox::updateFillField()
{
    if (!m_fillOpacity) return;
    KisNodeSP node = m_activeNode;
    // as in the classic editor: any layer (groups and adjustment, type and
    // shape layers too), but not the Background and not when nothing is
    // selected
    const bool enabled = node && node->inherits("KisLayer") && !isBackgroundLayer(node)
        && node->isEditable(false);
    m_fillOpacity->setEnabled(enabled);
    slotUpdateFillField(node && node->inherits("KisLayer") ? node->fillOpacity() : OPACITY_OPAQUE_U8);
}

void LayerBox::slotOpacitySliderMoved(qreal opacity)
{
    m_newOpacity = opacity;
    m_changedOpacityNode = m_activeNode;
    m_nodeOpacityCompressor.start();
}

void LayerBox::slotCollapsed(const QModelIndex &index)
{
    KisNodeSP node = m_filteringModel->nodeFromIndex(index);
    if (node) {
        node->setCollapsed(true);
    }
}

void LayerBox::slotExpanded(const QModelIndex &index)
{
    KisNodeSP node = m_filteringModel->nodeFromIndex(index);
    if (node) {
        node->setCollapsed(false);
    }
}

void LayerBox::slotSelectOpaque()
{
    if (!m_canvas) return;
    QAction *action = m_canvas->viewManager()->actionManager()->actionByName("selectopaque");
    if (action) {
        action->trigger();
    }
}

void LayerBox::slotNodeCollapsedChanged()
{
    if (m_nodeModel->hasDummiesFacade()) {
        expandNodesRecursively(m_image->rootLayer(), m_filteringModel, m_wdgLayerBox->listLayers);
    }
}

inline bool isSelectionMask(KisNodeSP node)
{
    return dynamic_cast<KisSelectionMask*>(node.data());
}

KisNodeSP LayerBox::findNonHidableNode(KisNodeSP startNode)
{
    if (KisNodeManager::isNodeHidden(startNode, true) &&
            startNode->parent() &&
            !startNode->parent()->parent()) {


        KisNodeSP node = startNode->prevSibling();
        while (node && KisNodeManager::isNodeHidden(node, true)) {
            node = node->prevSibling();
        }

        if (!node) {
            node = startNode->nextSibling();
            while (node && KisNodeManager::isNodeHidden(node, true)) {
                node = node->nextSibling();
            }
        }

        if (!node) {
            node = m_image->root()->lastChild();
            while (node && KisNodeManager::isNodeHidden(node, true)) {
                node = node->prevSibling();
            }
        }

        KIS_ASSERT_RECOVER_NOOP(node && "cannot activate any node!");
        startNode = node;
    }

    return startNode;
}

void LayerBox::slotEditGlobalSelection(bool showSelections)
{
    KisNodeSP lastActiveNode = m_nodeManager->activeNode();
    KisNodeSP activateNode = lastActiveNode;
    KisSelectionMaskSP globalSelectionMask;

    if (!showSelections) {
        activateNode =
            m_savedNodeBeforeEditSelectionMode ?
                KisNodeSP(m_savedNodeBeforeEditSelectionMode) :
                findNonHidableNode(activateNode);
    }

    m_nodeModel->setShowGlobalSelection(showSelections);

    globalSelectionMask = m_image->rootLayer()->selectionMask();

    // try to find deactivated, but visible masks
    if (!globalSelectionMask) {
        KoProperties properties;
        properties.setProperty("visible", true);
        QList<KisNodeSP> masks = m_image->rootLayer()->childNodes(QStringList("KisSelectionMask"), properties);
        if (!masks.isEmpty()) {
            globalSelectionMask = dynamic_cast<KisSelectionMask*>(masks.first().data());
        }
    }

    // try to find at least any selection mask
    if (!globalSelectionMask) {
        KoProperties properties;
        QList<KisNodeSP> masks = m_image->rootLayer()->childNodes(QStringList("KisSelectionMask"), properties);
        if (!masks.isEmpty()) {
            globalSelectionMask = dynamic_cast<KisSelectionMask*>(masks.first().data());
        }
    }

    if (globalSelectionMask) {
        if (showSelections) {
            activateNode = globalSelectionMask;
        }
    }

    if (activateNode != lastActiveNode) {
        m_nodeManager->slotNonUiActivatedNode(activateNode);
    } else if (lastActiveNode) {
        setCurrentNode(lastActiveNode);
    }

    if (showSelections && !globalSelectionMask) {
        KisProcessingApplicator applicator(m_image, 0,
                                           KisProcessingApplicator::NONE,
                                           KisImageSignalVector(),
                                           kundo2_i18n("Quick Selection Mask"));

        applicator.applyCommand(
            new KisLayerUtils::KeepNodesSelectedCommand(
                m_nodeManager->selectedNodes(), KisNodeList(),
                lastActiveNode, 0, m_image, false),
            KisStrokeJobData::SEQUENTIAL, KisStrokeJobData::EXCLUSIVE);
        applicator.applyCommand(new KisSetEmptyGlobalSelectionCommand(m_image),
                                KisStrokeJobData::SEQUENTIAL,
                                KisStrokeJobData::EXCLUSIVE);
        applicator.applyCommand(new KisLayerUtils::SelectGlobalSelectionMask(m_image),
                                KisStrokeJobData::SEQUENTIAL,
                                KisStrokeJobData::EXCLUSIVE);

        applicator.end();
    } else if (!showSelections &&
               globalSelectionMask &&
               globalSelectionMask->selection()->selectedRect().isEmpty()) {

        KisProcessingApplicator applicator(m_image, 0,
                                           KisProcessingApplicator::NONE,
                                           KisImageSignalVector(),
                                           kundo2_i18n("Cancel Quick Selection Mask"));
        applicator.applyCommand(new KisSetGlobalSelectionCommand(m_image, 0), KisStrokeJobData::SEQUENTIAL, KisStrokeJobData::EXCLUSIVE);
        applicator.end();
    }

    if (showSelections) {
        m_savedNodeBeforeEditSelectionMode = lastActiveNode;
    }
}

void LayerBox::selectionChanged(const QModelIndexList &selection)
{
    if (!m_nodeManager) return;

    /**
     * When the user clears the extended selection by clicking on the
     * empty area of the docker, the selection should be reset on to
     * the active layer, which might be even unselected(!).
     */
    if (selection.isEmpty() && m_nodeManager->activeNode()) {
        QModelIndex selectedIndex =
                m_filteringModel->indexFromNode(m_nodeManager->activeNode());

        m_wdgLayerBox->listLayers->selectionModel()->
                setCurrentIndex(selectedIndex, QItemSelectionModel::ClearAndSelect);
        return;
    }

    QList<KisNodeSP> selectedNodes;
    Q_FOREACH (const QModelIndex &idx, selection) {
        // Precaution because node manager doesn't like duplicates in that list.
        // NodeView Selection behavior is SelectRows, although currently only column 0 allows selections.
        if (idx.column() != 0) {
            continue;
        }
        selectedNodes << m_filteringModel->nodeFromIndex(idx);
    }

    m_nodeManager->slotSetSelectedNodes(selectedNodes);
    updateUI();
}

void LayerBox::slotAdjustCurrentBeforeRemoveRows(const QModelIndex &parent, int start, int end)
{
    /**
     * Qt has changed its behavior when deleting an item. Previously
     * the selection priority was on the next item in the list, and
     * now it has changed to the previous item. Here we just adjust
     * the selected item after the node removal.
     *
     * This method is called right before the Qt's beginRemoveRows()
     * is called, that is we make sure that Qt will never have to
     * adjust the position of the removed cursor.
     *
     * See bug: https://bugs.kde.org/show_bug.cgi?id=345601
     */

    QModelIndex currentIndex = m_wdgLayerBox->listLayers->currentIndex();
    QAbstractItemModel *model = m_filteringModel;

    if (currentIndex.isValid() && parent == currentIndex.parent()
            && currentIndex.row() >= start && currentIndex.row() <= end) {
        QModelIndex old = currentIndex;

        if (model && end < model->rowCount(parent) - 1) // there are rows left below the change
            currentIndex = model->index(end + 1, old.column(), parent);
        else if (model && start > 0) // there are rows left above the change
            currentIndex = model->index(start - 1, old.column(), parent);
        else // there are no rows left in the table
            currentIndex = QModelIndex();

        if (currentIndex.isValid() && currentIndex != old) {
            m_wdgLayerBox->listLayers->setCurrentIndex(currentIndex);
        }
    }
}

void LayerBox::slotNodeManagerChangedSelection(const KisNodeList &nodes)
{
    if (!m_nodeManager) return;

    QModelIndexList newSelection;
    Q_FOREACH(KisNodeSP node, nodes) {
        newSelection << m_filteringModel->indexFromNode(node);
    }

    QItemSelectionModel *model = m_wdgLayerBox->listLayers->selectionModel();

    if (KritaUtils::compareListsUnordered(newSelection, model->selectedRows())) {
        return;
    }

    QItemSelection selection;
    Q_FOREACH(const QModelIndex &idx, newSelection) {
        selection.select(idx, idx);
    }

    model->select(selection, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
}

void LayerBox::slotRenameCurrentNode()
{
    m_wdgLayerBox->listLayers->edit(m_wdgLayerBox->listLayers->currentIndex());
}

void LayerBox::slotColorLabelChanged(int label)
{
    KisNodeList selectedNodes = m_nodeManager->selectedNodes();

    Q_FOREACH(KisNodeSP selectedNode, selectedNodes) {
        //Always apply label to selected nodes..
        selectedNode->setColorLabelIndex(label);

        //Apply label only to unlabelled children..
        KisNodeList children = selectedNode->childNodes(QStringList(), KoProperties());

        auto applyLabelFunc =
                [label](KisNodeSP child) {
            if (child->colorLabelIndex() == 0) {
                child->setColorLabelIndex(label);
            }
        };

        Q_FOREACH(KisNodeSP child, children) {
            KisLayerUtils::recursiveApplyNodes(child, applyLabelFunc);
        }
    }
}

void LayerBox::updateAvailableLabels()
{
    if (!m_image) return;
    layerFilterWidget->updateColorLabels(m_image->root());
}

void LayerBox::updateLayerFiltering()
{
    if (!layerFilterWidget || !m_filteringModel) return;
    const bool filtering = !m_filterSwitch || m_filterSwitch->isChecked();
    QSet<int> labels;
    if (filtering && m_filterTypeCombo && m_colorFilterCombo && m_filterTypeCombo->currentIndex() == FILTER_COLOR) {
        labels.insert(m_colorFilterCombo->currentData().toInt());
    }
    m_filteringModel->setAcceptedLabels(labels);

    QString text;
    int kinds = 0;
    if (filtering && m_filterTypeCombo) {
        if (m_filterTypeCombo->currentIndex() == FILTER_NAME && m_nameFilterEdit && !m_nameFilterEdit->text().isEmpty()) {
            text = m_nameFilterEdit->text();
        } else if (m_filterTypeCombo->currentIndex() == FILTER_KIND) {
            for (int i = 0; i < m_kindButtons.size(); ++i) {
                if (m_kindButtons[i]->isChecked()) {
                    kinds |= m_kindButtons[i]->property("nodeKind").toInt();
                }
            }
        }
    }
    m_filteringModel->setTextFilter(filtering ? text : QString());
    m_filteringModel->setAcceptedKinds(kinds);
    KisNodeList isolated = filtering && m_filterTypeCombo && m_filterTypeCombo->currentIndex() == FILTER_SELECTED
            ? isolatedNodes() : KisNodeList();
    // ImageStudio: the Artboard filter lists the selected artboard's layers
    if (filtering && m_filterTypeCombo && m_filterTypeCombo->currentIndex() == FILTER_ARTBOARD && m_nodeManager) {
        if (KisGroupLayerSP artboard = IsArtboards::artboardOf(m_nodeManager->activeNode())) {
            isolated << KisNodeSP(artboard);
        }
    }
    m_filteringModel->setIsolatedNodes(isolated);

    // the switch's dot turns red while a filter is narrowing the list
    if (m_filterSwitch) {
        const bool narrowing = !labels.isEmpty() || !text.isEmpty() || kinds || !isolated.isEmpty();
        const QString icon = !m_filterSwitch->isChecked() ? QStringLiteral("layer_filter_switch_off")
                : narrowing ? QStringLiteral("layer_filter_switch_active")
                            : QStringLiteral("layer_filter_switch");
        if (m_filterSwitch->property("imagestudioIcon").toString() != icon) {
            m_filterSwitch->setProperty("imagestudioIcon", icon);
            m_filterSwitch->setIcon(KisIconUtils::loadIcon(icon));
        }
    }
}

KisNodeList LayerBox::isolatedNodes() const
{
    KisNodeList nodes;
    Q_FOREACH (const KisNodeWSP &node, m_isolatedNodes) {
        if (node) nodes << KisNodeSP(node);
    }
    return nodes;
}

void LayerBox::dropIsolation()
{
    m_isolatedNodes.clear();
    if (m_isolateLayersAction && m_isolateLayersAction->isChecked()) {
        QSignalBlocker b(m_isolateLayersAction);
        m_isolateLayersAction->setChecked(false);
    }
}

void LayerBox::setLayersIsolated(bool on)
{
    if (!m_filterTypeCombo || !m_filterSwitch) return;

    if (on) {
        KisNodeList nodes = m_nodeManager ? m_nodeManager->selectedNodes() : KisNodeList();
        if (nodes.isEmpty() && m_nodeManager && m_nodeManager->activeNode()) {
            nodes << m_nodeManager->activeNode();
        }
        if (nodes.isEmpty() || !m_canvas) {
            dropIsolation();
            return;
        }
        m_isolatedNodes.clear();
        Q_FOREACH (KisNodeSP node, nodes) {
            // a layer mask stands for its layer
            if (node->inherits("KisMask") && node->parent()) node = node->parent();
            if (!m_isolatedNodes.contains(KisNodeWSP(node))) m_isolatedNodes << KisNodeWSP(node);
        }
        m_updatingIsolation = true;
        if (m_filterTypeCombo->currentIndex() != FILTER_SELECTED) {
            m_filterTypeBeforeIsolate = m_filterTypeCombo->currentIndex();
            m_filterSwitchBeforeIsolate = m_filterSwitch->isChecked();
        }
        m_filterTypeCombo->setCurrentIndex(FILTER_SELECTED);
        m_filterSwitch->setChecked(true);
        m_updatingIsolation = false;
    } else {
        m_isolatedNodes.clear();
        m_updatingIsolation = true;
        if (m_filterTypeCombo->currentIndex() == FILTER_SELECTED) {
            m_filterTypeCombo->setCurrentIndex(m_filterTypeBeforeIsolate);
            m_filterSwitch->setChecked(m_filterSwitchBeforeIsolate);
        }
        m_updatingIsolation = false;
    }
    slotKindFilterChanged();

    if (on && m_nodeManager && m_nodeManager->activeNode()) {
        const QModelIndex index = m_filteringModel->indexFromNode(m_nodeManager->activeNode());
        if (index.isValid()) m_wdgLayerBox->listLayers->scrollTo(index);
    }
}

void LayerBox::slotKindFilterChanged()
{
    const int type = m_filterTypeCombo->currentIndex();
    if (!m_updatingIsolation) {
        const bool selectedOn = type == FILTER_SELECTED && m_filterSwitch->isChecked();
        const bool isolating = m_isolateLayersAction && m_isolateLayersAction->isChecked();
        if (selectedOn && !isolating && m_isolateLayersAction) {
            // picking "Selected" from the list is the same as Isolate Layers
            m_filterTypeBeforeIsolate = m_lastFilterType;
            m_filterSwitchBeforeIsolate = true;
            m_isolateLayersAction->setChecked(true); // runs setLayersIsolated()
            return;
        }
        if (!selectedOn && isolating) {
            // another type, or the switch turned off: isolation ends and
            // the filter row stays as the user set it
            dropIsolation();
        }
    }
    if (type != FILTER_SELECTED) m_lastFilterType = type;
    m_kindButtonsBox->setVisible(type == FILTER_KIND);
    m_nameFilterEdit->setVisible(type == FILTER_NAME);
    m_colorFilterCombo->setVisible(type == FILTER_COLOR);
    // the switch greys out the type list and its controls, as in the classic editor
    const bool on = m_filterSwitch->isChecked();
    m_filterTypeCombo->setEnabled(on);
    m_kindButtonsBox->setEnabled(on);
    m_nameFilterEdit->setEnabled(on);
    m_colorFilterCombo->setEnabled(on);
    updateLayerFiltering();
}

QToolButton *LayerBox::makeBarButton(const QString &icon, const QString &toolTip)
{
    QToolButton *b = new QToolButton(this);
    b->setAutoRaise(true);
    b->setIconSize(QSize(BAR_ICON, BAR_ICON));
    b->setFixedSize(BAR_BUTTON_W, BAR_BUTTON_H);
    b->setToolTip(toolTip);
    b->setProperty("imagestudioIcon", icon);
    b->setIcon(KisIconUtils::loadIcon(icon));
    return b;
}

void LayerBox::setupPhotoshopLayout()
{
    Ui_WdgLayerBox *ui = m_wdgLayerBox;
    QWidget *main = ui->listLayers->parentWidget();
    // drop the designer layout first; its widgets are placed again below
    delete main->layout();

    // ---- Kind filter row -------------------------------------------------
    m_filterTypeCombo = new QComboBox(this);
    {
        // The classic editor's full list, in its order. Color labels are
        // filtered from "Color" (no separate funnel button); Select > Isolate
        // Layers shows itself as "Selected". Types without an engine yet are
        // listed greyed out.
        const QList<QPair<QString, bool>> types = {
            {i18nc("layer filter type", "Kind"), true},
            {i18nc("layer filter type", "Name"), true},
            {i18nc("layer filter type", "Effect"), false},
            {i18nc("layer filter type", "Mode"), false},
            {i18nc("layer filter type", "Attribute"), false},
            {i18nc("layer filter type", "Color"), true},
            {i18nc("layer filter type", "Embedded Object"), false},
            {i18nc("layer filter type", "Selected"), true},
            {i18nc("layer filter type", "Artboard"), true},
            {i18nc("layer filter type", "Group"), false},
        };
        for (const auto &t : types) {
            m_filterTypeCombo->addItem(KisIconUtils::loadIcon("layer_filter_search"), t.first);
            if (!t.second) {
                if (QStandardItemModel *model = qobject_cast<QStandardItemModel *>(m_filterTypeCombo->model())) {
                    QStandardItem *item = model->item(m_filterTypeCombo->count() - 1);
                    item->setEnabled(false);
                    item->setToolTip(i18n("Not available yet"));
                }
            }
        }
    }
    m_filterTypeCombo->setToolTip(i18n("Filter layers by type"));
    m_filterTypeCombo->setSizeAdjustPolicy(QComboBox::AdjustToContents);

    m_kindButtonsBox = new QWidget(this);
    QHBoxLayout *kindLayout = new QHBoxLayout(m_kindButtonsBox);
    kindLayout->setContentsMargins(0, 0, 0, 0);
    kindLayout->setSpacing(0);
    const QList<std::tuple<QString, QString, int>> kinds = {
        {"layer_filter_pixel", i18n("Filter for pixel layers"), KisNodeFilterProxyModel::PixelKind},
        {"layer_filter_adjustment", i18n("Filter for adjustment layers"), KisNodeFilterProxyModel::AdjustmentKind},
        {"layer_filter_type", i18n("Filter for type layers"), KisNodeFilterProxyModel::TypeKind},
        {"layer_filter_shape", i18n("Filter for shape layers"), KisNodeFilterProxyModel::ShapeKind},
        {"layer_filter_embedded", i18n("Filter for embedded objects"), KisNodeFilterProxyModel::EmbeddedKind},
    };
    for (const auto &k : kinds) {
        QToolButton *b = makeBarButton(std::get<0>(k), std::get<1>(k));
        b->setCheckable(true);
        b->setProperty("nodeKind", std::get<2>(k));
        connect(b, SIGNAL(toggled(bool)), SLOT(slotKindFilterChanged()));
        // no taller than the fields, so the row keeps the classic height
        b->setFixedHeight(FIELD_HEIGHT);
        kindLayout->addWidget(b);
        m_kindButtons << b;
    }

    m_nameFilterEdit = new QLineEdit(this);
    m_nameFilterEdit->setPlaceholderText(i18n("Layer name"));
    m_nameFilterEdit->setClearButtonEnabled(true);
    m_nameFilterEdit->setToolTip(i18n("Filter by layer name"));
    m_nameFilterEdit->hide();
    connect(m_nameFilterEdit, SIGNAL(textChanged(QString)), SLOT(slotKindFilterChanged()));

    m_colorFilterCombo = new QComboBox(this);
    m_colorFilterCombo->setToolTip(i18n("Filter by color label"));
    m_colorFilterCombo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    {
        // the classic editor's colors and order; item data = color label id
        const QVector<QColor> colors = KisNodeViewColorScheme::instance()->allColorLabels();
        // grey reads on the dark field and on the light drop-down list
        const QColor text(0x80, 0x80, 0x80);
        for (const auto &c : KisNodeViewColorScheme::classicColorLabels(true)) {
            m_colorFilterCombo->addItem(colorLabelSwatch(c.second > 0 && c.second < colors.size()
                                                         ? colors[c.second] : QColor(), text),
                                        c.first, c.second);
        }
    }
    m_colorFilterCombo->hide();
    connect(m_colorFilterCombo, SIGNAL(currentIndexChanged(int)), SLOT(slotKindFilterChanged()));

    // ImageStudio: the on/off switch at the end of the filter controls, like
    // the classic editor; off greys out the type list and its buttons
    m_filterSwitch = makeBarButton("layer_filter_switch", i18n("Turn layer filtering on or off"));
    m_filterSwitch->setCheckable(true);
    m_filterSwitch->setFixedHeight(FIELD_HEIGHT);
    m_filterSwitch->setChecked(true);
    connect(m_filterSwitch, &QToolButton::toggled, this, [this](bool on) {
        // the icon itself is set in updateLayerFiltering()
        m_filterSwitch->setToolTip(on ? i18n("Turn layer filtering off") : i18n("Turn layer filtering on"));
    });
    connect(m_filterSwitch, SIGNAL(toggled(bool)), SLOT(slotKindFilterChanged()));
    connect(m_filterTypeCombo, SIGNAL(currentIndexChanged(int)), SLOT(slotKindFilterChanged()));

    QHBoxLayout *filterRow = new QHBoxLayout();
    filterRow->setContentsMargins(HEADER_SIDE, FILTER_ROW_TOP, HEADER_SIDE, HEADER_ROW_BOTTOM);
    filterRow->setSpacing(0);
    filterRow->addWidget(m_filterTypeCombo);
    filterRow->addSpacing(8);
    filterRow->addWidget(m_kindButtonsBox);
    filterRow->addWidget(m_nameFilterEdit, 4);
    filterRow->addWidget(m_colorFilterCombo);
    filterRow->addSpacing(4);
    filterRow->addWidget(m_filterSwitch);
    filterRow->addStretch(1);
    // ImageStudio: nothing else on this row, like the classic editor. Krita's
    // color label funnel is replaced by the "Color" type above, and the panel
    // menu is the one at the right of the tab strip (imagestudioPanelMenu).
    ui->bnLayerFilters->hide();
    ui->configureLayerDockerToolbar->hide();

    // ---- blending mode and Opacity ---------------------------------------
    QHBoxLayout *blendRow = new QHBoxLayout();
    blendRow->setContentsMargins(HEADER_SIDE, HEADER_ROW_TOP, HEADER_SIDE, HEADER_ROW_BOTTOM);
    blendRow->setSpacing(0);
    // compact fields like the classic editor; they don't grow with the panel
    ui->cmbComposite->setMaximumWidth(130);
    blendRow->addWidget(ui->cmbComposite, 3);
    blendRow->addSpacing(10);
    ui->opacityLabel->setText(i18n("Opacity:"));
    ui->cmbComposite->setToolTip(i18n("Set blending mode for selected layer"));
    ui->doubleOpacity->setToolTip(i18n("Set the master opacity for the layer"));
    blendRow->addWidget(ui->opacityLabel);
    blendRow->addSpacing(5);
    blendRow->addWidget(ui->doubleOpacity);
    blendRow->addStretch(1);

    // ---- Lock row and Fill -------------------------------------------------
    QHBoxLayout *lockRow = new QHBoxLayout();
    lockRow->setContentsMargins(HEADER_SIDE, HEADER_ROW_TOP, HEADER_SIDE, HEADER_ROW_BOTTOM);
    lockRow->setSpacing(0);
    lockRow->addWidget(new QLabel(i18n("Lock:"), this));
    lockRow->addSpacing(6);
    auto makeLockButton = [this](const QString &icon, const QString &toolTip) {
        QToolButton *b = new LockToggleButton(this);
        b->setAutoRaise(true);
        b->setIconSize(QSize(LOCK_ICON, LOCK_ICON));
        b->setFixedSize(LOCK_BUTTON, FIELD_HEIGHT);
        b->setToolTip(toolTip);
        b->setProperty("imagestudioIcon", icon);
        b->setIcon(KisIconUtils::loadIcon(icon));
        return b;
    };
    m_lockTransparent = makeLockButton("layer_lock_transparent", i18n("Lock transparent pixels"));
    m_lockPixels = makeLockButton("layer_lock_pixels", i18n("Lock image pixels"));
    m_lockPosition = makeLockButton("layer_lock_position", i18n("Lock position"));
    m_lockAll = makeLockButton("layer_lock_all", i18n("Lock all attributes"));
    lockRow->setSpacing(LOCK_STEP - LOCK_BUTTON);
    Q_FOREACH (QToolButton *b, QList<QToolButton *>({m_lockTransparent, m_lockPixels, m_lockPosition, m_lockAll})) {
        b->setCheckable(true);
        connect(b, SIGNAL(clicked()), SLOT(slotLockButtonClicked()));
        lockRow->addWidget(b);
    }
    // image pixel and position locks need engine support; they stay greyed
    // out until it is built (see updateLockRow)
    lockRow->addSpacing(18);
    QLabel *fillLabel = new QLabel(i18n("Fill:"), this);
    lockRow->addWidget(fillLabel);
    lockRow->addSpacing(3);
    m_fillOpacity = new KisPopupSliderField(this);
    m_fillOpacity->setRange(0, 100, 0);
    m_fillOpacity->setSuffix(i18nc("percent sign after a number", "%"));
    m_fillOpacity->setValue(100);
    m_fillOpacity->setScrubLabel(fillLabel);
    m_fillOpacity->setToolTip(i18n("Set the interior opacity for the layer"));
    // Fill fades the layer's own pixels but not its layer effects; it is
    // greyed out only on the Background and when no layer is selected
    // (see updateFillField)
    m_fillOpacity->setEnabled(false);
    connect(m_fillOpacity, SIGNAL(valueChanged(qreal)), SLOT(slotFillSliderMoved(qreal)));
    connect(&m_nodeFillCompressor, SIGNAL(timeout()), SLOT(slotFillChanged()));
    lockRow->addWidget(m_fillOpacity);
    lockRow->addStretch(1);

    // ---- bottom bar ------------------------------------------------------
    m_bnLink = makeBarButton("layer_link", i18n("Link layers"));
    m_bnLink->setEnabled(false);
    m_bnStyle = makeBarButton("layer_fx", i18n("Add a layer style"));
    m_styleMenu = new QMenu(this);
    m_bnStyle->setMenu(m_styleMenu);
    m_bnStyle->setPopupMode(QToolButton::InstantPopup);
    m_bnMask = makeBarButton("layer_mask", i18n("Add a mask"));
    m_bnAdjustment = makeBarButton("layer_adjustment", i18n("Create new fill or adjustment layer"));
    m_adjustmentMenu = new QMenu(this);
    m_bnAdjustment->setMenu(m_adjustmentMenu);
    m_bnAdjustment->setPopupMode(QToolButton::InstantPopup);
    m_bnGroup = makeBarButton("layer_group", i18n("Create a new group"));
    ui->bnAdd->setToolTip(i18n("Create a new layer"));
    ui->bnDelete->setToolTip(i18n("Delete layer"));

    QHBoxLayout *bottomBar = new QHBoxLayout();
    bottomBar->setContentsMargins(6, 5, 8, 5);
    bottomBar->setSpacing(0);
    bottomBar->addStretch(1);
    // ImageStudio: 20px icons on 32x30 buttons, the same as the Channels
    // panel; fx and the adjustment button carry a small dropdown mark in
    // their icons
    Q_FOREACH (QToolButton *b, QList<QToolButton *>({m_bnLink, m_bnStyle, m_bnMask, m_bnAdjustment, m_bnGroup,
                                                    ui->bnAdd, ui->bnDelete})) {
        b->setMinimumSize(BOTTOM_BUTTON_W, BOTTOM_BUTTON_H);
        b->setMaximumSize(BOTTOM_BUTTON_W, BOTTOM_BUTTON_H);
        b->setIconSize(QSize(BOTTOM_ICON, BOTTOM_ICON));
        b->setAutoRaise(true);
        b->setStyleSheet(QStringLiteral("QToolButton::menu-indicator { image: none; width: 0px; }"));
        bottomBar->addWidget(b);
    }
    // dragging layers onto New Layer duplicates them, onto the trash deletes
    // them and onto the folder groups them, as in the classic editor
    Q_FOREACH (QToolButton *b, QList<QToolButton *>({m_bnGroup, ui->bnAdd, ui->bnDelete})) {
        b->setAcceptDrops(true);
        b->installEventFilter(this);
    }
    // Krita's duplicate, raise, lower and properties buttons are not part of
    // this layout; their commands stay in the menus, the right-click menu
    // and on their shortcuts (Ctrl+J, Ctrl+[ and Ctrl+], double-click).
    Q_FOREACH (QToolButton *b, QList<QToolButton *>({ui->bnDuplicate, ui->bnRaise, ui->bnLower, ui->bnProperties})) {
        b->hide();
    }

    // ---- assemble ----------------------------------------------------------
    // taller fields, like the classic editor's header rows
    Q_FOREACH (QComboBox *w, QList<QComboBox *>({m_filterTypeCombo, m_colorFilterCombo, ui->cmbComposite})) {
        w->setMinimumHeight(FIELD_HEIGHT);
        w->setMaximumHeight(FIELD_HEIGHT);
        // the same dark fill, light border and chevron as Opacity and Fill
        w->setStyle(new KisPanelComboStyle(w));
    }
    ui->doubleOpacity->setFieldHeight(FIELD_HEIGHT);
    m_fillOpacity->setFieldHeight(FIELD_HEIGHT);
    {
        QFont f = main->font();
        f.setPixelSize(PANEL_FONT_PX);
        main->setFont(f);
    }
    QVBoxLayout *v = new QVBoxLayout(main);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);
    // thin dark rules between the header rows and above the bottom bar,
    // like the classic desktop editor
    auto rule = [this]() {
        QFrame *f = new QFrame(this);
        f->setFixedHeight(1);
        f->setAutoFillBackground(true);
        QPalette pal = f->palette();
        pal.setColor(QPalette::Window, palette().color(QPalette::Window).darker(135));
        f->setPalette(pal);
        return f;
    };
    v->addLayout(filterRow);
    v->addWidget(rule());
    v->addLayout(blendRow);
    v->addWidget(rule());
    v->addLayout(lockRow);
    v->addWidget(rule());
    v->addWidget(ui->listLayers, 1);
    v->addWidget(rule());
    v->addLayout(bottomBar);
}

void LayerBox::updateLockRow()
{
    if (!m_lockAll) return;
    KisNodeSP node = m_activeNode;
    const bool isPaintLayer = node && node->inherits("KisPaintLayer");
    const bool locked = node && node->userLocked();
    const bool alphaLocked = isPaintLayer && KisLayerPropertiesIcons::nodeProperty(node, KisLayerPropertiesIcons::alphaLocked, false).toBool();

    KisSignalsBlocker b(m_lockTransparent, m_lockAll, m_lockPosition);
    m_lockTransparent->setEnabled(isPaintLayer && !locked);
    m_lockTransparent->setChecked(alphaLocked || locked);
    m_lockAll->setEnabled(bool(node));
    m_lockAll->setChecked(locked);
    m_lockPixels->setEnabled(false);
    // ImageStudio: Lock position (any layer; Lock all implies it)
    const bool isLayer = node && node->inherits("KisLayer");
    m_lockPosition->setEnabled(isLayer && !locked);
    m_lockPosition->setChecked(isLayer && (locked || KisPositionLock::isLocked(node)));
}

void LayerBox::slotLockButtonClicked()
{
    QToolButton *b = qobject_cast<QToolButton *>(sender());
    KisNodeSP node = m_activeNode;
    if (!b || !node || !m_image) return;

    if (b == m_lockAll) {
        KisLayerPropertiesIcons::setNodePropertyAutoUndo(node, KisLayerPropertiesIcons::locked, b->isChecked(), m_image);
    } else if (b == m_lockPosition && node->inherits("KisLayer")) {
        KisPositionLock::setLocked(node, b->isChecked());
    } else if (b == m_lockTransparent && node->inherits("KisPaintLayer")) {
        KisLayerPropertiesIcons::setNodePropertyAutoUndo(node, KisLayerPropertiesIcons::alphaLocked, b->isChecked(), m_image);
    }
    updateLockRow();
}

void LayerBox::slotImageTimeChanged(int time)
{
    Q_UNUSED(time);
    updateUI();
}

void LayerBox::updateLayerOpMenu(const QModelIndex &index, QMenu &menu) {

    KisNodeList nodes = m_nodeManager->selectedNodes();
    KisNodeSP activeNode = m_nodeManager->activeNode();
    const bool singleNode = nodes.size() == 1;

    if (index.isValid()) {
        menu.addAction(m_propertiesAction);

        KisLayerSP singleLayer = dynamic_cast<KisLayer*>(activeNode.data());

        if (singleLayer) {
            addActionToMenu(&menu, "layer_style");

            if (singleLayer->layerStyle()) {
                addActionToMenu(&menu, "copy_layer_style");
            }

            if (KisClipboard::instance()->hasLayerStyles()) {
                addActionToMenu(&menu, "paste_layer_style");
            }
        }

        Q_FOREACH(KisNodeSP node, nodes) {
            if (node && node->inherits("KisCloneLayer")) {
                menu.addAction(m_changeCloneSourceAction);
                break;
            }
        }

        {
            KisSignalsBlocker b(m_colorSelector->colorLabelSelector());
            m_colorSelector->colorLabelSelector()->setCurrentIndex(singleNode ? activeNode->colorLabelIndex() : -1);
        }

        menu.addAction(m_colorSelectorAction);

        menu.addSeparator();

        addActionToMenu(&menu, "cut_layer_clipboard");
        addActionToMenu(&menu, "copy_layer_clipboard");
        addActionToMenu(&menu, "paste_layer_from_clipboard");
        menu.addAction(m_removeAction);
        addActionToMenu(&menu, "duplicatelayer");
        addActionToMenu(&menu, "merge_layer");
        addActionToMenu(&menu, "new_from_visible");

        if (singleNode) {
            addActionToMenu(&menu, "flatten_image");
            addActionToMenu(&menu, "flatten_layer");
        }

        menu.addSeparator();
        QMenu *selectMenu = menu.addMenu(i18n("&Select"));
        addActionToMenu(selectMenu, "select_all_layers");
        addActionToMenu(selectMenu, "select_visible_layers");
        addActionToMenu(selectMenu, "select_invisible_layers");
        addActionToMenu(selectMenu, "select_locked_layers");
        addActionToMenu(selectMenu, "select_unlocked_layers");
        QMenu *groupMenu = menu.addMenu(i18nc("A group of layers", "&Group"));
        addActionToMenu(groupMenu, "create_quick_group");
        addActionToMenu(groupMenu, "create_quick_clipping_group");
        addActionToMenu(groupMenu, "quick_ungroup");
        QMenu *locksMenu = menu.addMenu(i18n("&Toggle Locks && Visibility"));
        addActionToMenu(locksMenu, "toggle_layer_visibility");
        addActionToMenu(locksMenu, "toggle_layer_lock");
        addActionToMenu(locksMenu, "toggle_layer_inherit_alpha");
        addActionToMenu(locksMenu, "toggle_layer_alpha_lock");

        if (singleNode) {
            QMenu *addLayerMenu = menu.addMenu(i18n("&Add"));
            addActionToMenu(addLayerMenu, "add_new_transparency_mask");
            addActionToMenu(addLayerMenu, "add_new_filter_mask");
            addActionToMenu(addLayerMenu, "add_new_fast_color_overlay_mask");
            addActionToMenu(addLayerMenu, "add_new_colorize_mask");
            addActionToMenu(addLayerMenu, "add_new_transform_mask");
            addActionToMenu(addLayerMenu, "add_new_selection_mask");
            addLayerMenu->addSeparator();
            addActionToMenu(addLayerMenu, "add_new_clone_layer");

            QMenu *convertToMenu = menu.addMenu(i18n("&Convert"));
            addActionToMenu(convertToMenu, "convert_to_paint_layer");
            addActionToMenu(convertToMenu, "convert_to_transparency_mask");
            addActionToMenu(convertToMenu, "convert_to_filter_mask");
            addActionToMenu(convertToMenu, "convert_to_selection_mask");
            addActionToMenu(convertToMenu, "convert_to_file_layer");
            addActionToMenu(convertToMenu, "convert_group_to_animated");
            addActionToMenu(convertToMenu, "layercolorspaceconversion");

            QMenu *splitAlphaMenu = menu.addMenu(i18n("S&plit Alpha"));
            addActionToMenu(splitAlphaMenu, "split_alpha_into_mask");
            addActionToMenu(splitAlphaMenu, "split_alpha_write");
            addActionToMenu(splitAlphaMenu, "split_alpha_save_merged");
        } else {
            QMenu *addLayerMenu = menu.addMenu(i18n("&Add"));
            addActionToMenu(addLayerMenu, "add_new_clone_layer");
        }

        menu.addSeparator();

        addActionToMenu(&menu, "pin_to_timeline");


        if (singleNode) {
            KisNodeSP node = m_filteringModel->nodeFromIndex(index);
            if (node && !node->inherits("KisTransformMask")) {
                addActionToMenu(&menu, "is_isolate_layers");
            }

            addActionToMenu(&menu, "selectopaque");

        }
    }
}

void LayerBox::slotForgetAboutSavedNodeBeforeEditSelectionMode()
{
    m_savedNodeBeforeEditSelectionMode = 0;
}

void LayerBox::slotUpdateIcons() {
    m_wdgLayerBox->bnAdd->setIcon(KisIconUtils::loadIcon("layer_new"));
    m_wdgLayerBox->bnRaise->setIcon(KisIconUtils::loadIcon("arrowup"));
    m_wdgLayerBox->bnDelete->setIcon(KisIconUtils::loadIcon("layer_delete"));
    m_wdgLayerBox->bnLower->setIcon(KisIconUtils::loadIcon("arrowdown"));
    m_wdgLayerBox->bnProperties->setIcon(KisIconUtils::loadIcon("properties"));
    m_wdgLayerBox->bnDuplicate->setIcon(KisIconUtils::loadIcon("duplicatelayer"));
    m_wdgLayerBox->configureLayerDockerToolbar->setIcon(KisIconUtils::loadIcon("view-choose"));
    // ImageStudio rows: icons follow the theme too
    Q_FOREACH (QToolButton *b, findChildren<QToolButton *>()) {
        const QString icon = b->property("imagestudioIcon").toString();
        if (!icon.isEmpty()) {
            b->setIcon(KisIconUtils::loadIcon(icon));
        }
    }
    if (m_filterTypeCombo) {
        for (int i = 0; i < m_filterTypeCombo->count(); ++i) {
            m_filterTypeCombo->setItemIcon(i, KisIconUtils::loadIcon("layer_filter_search"));
        }
    }

    // call child function about needing to update icons
    m_wdgLayerBox->listLayers->slotUpdateIcons();
}

void LayerBox::toggleActiveLayerSolo() {
    NodeView* view = m_wdgLayerBox->listLayers;
    if (!view)
        return;

    KisNodeSP node = m_nodeManager->activeNode();
    if (!node)
        return;

    QModelIndex index = m_filteringModel->indexFromNode(node);
    if (!index.isValid())
        return;

    view->toggleSolo(index);
}

void LayerBox::slotUpdateThumbnailIconSize()
{
    {
        KisConfig cfg(false);
        cfg.setLayerThumbnailSize(thumbnailSizeSlider->value());
    }
    KisNodeViewColorScheme::reloadThumbnailSettings();

    m_nodeModel->setPreferredThumnalSize(KisNodeViewColorScheme::instance()->thumbnailWidth() * m_wdgLayerBox->listLayers->devicePixelRatioF());
    m_wdgLayerBox->listLayers->slotConfigurationChanged();
}

void LayerBox::slotUpdateThumbnailAspectRatio()
{
    if (!m_image || m_image->height() <= 0) return;

    const qreal aspectRatio = qreal(m_image->width()) / m_image->height();
    if (qFuzzyCompare(aspectRatio, KisNodeViewColorScheme::thumbnailAspectRatio())) return;

    KisNodeViewColorScheme::setThumbnailAspectRatio(aspectRatio);
    m_nodeModel->setPreferredThumnalSize(KisNodeViewColorScheme::instance()->thumbnailWidth() * m_wdgLayerBox->listLayers->devicePixelRatioF());
    m_wdgLayerBox->listLayers->slotConfigurationChanged();
    m_wdgLayerBox->listLayers->viewport()->update();
}

void LayerBox::slotSyncThumbnailIconSize()
{
    m_nodeModel->setPreferredThumnalSize(KisNodeViewColorScheme::instance()->thumbnailWidth() * m_wdgLayerBox->listLayers->devicePixelRatioF());
}

void LayerBox::slotUpdateTreeIndentation()
{
    KisConfig cfg(false);
    if (indentationSlider->value() == cfg.layerTreeIndentation()) {
        return;
    }
    cfg.setLayerTreeIndentation(indentationSlider->value());
    m_wdgLayerBox->listLayers->slotConfigurationChanged();
}

void LayerBox::slotUpdateLayerInfoTextStyle()
{
    KisConfig cfg(false);
    if (infoTextCombobox->currentIndex() == cfg.layerInfoTextStyle()) {
        return;
    }
    cfg.setLayerInfoTextStyle((KisConfig::LayerInfoTextStyle)infoTextCombobox->currentIndex());
    m_wdgLayerBox->listLayers->slotConfigurationChanged();
    m_wdgLayerBox->listLayers->viewport()->update();
    if (infoTextCombobox->currentIndex() == 0) {
        infoTextOpacitySlider->setDisabled(true);
        infoTextInlineChkbox->setDisabled(true);
    }
    else {
        infoTextOpacitySlider->setDisabled(false);
        infoTextInlineChkbox->setDisabled(false);
    }
}

void LayerBox::slotUpdateLayerInfoTextOpacity()
{
    KisConfig cfg(false);
    if (infoTextOpacitySlider->value() == cfg.layerInfoTextOpacity()) {
        return;
    }
    cfg.setLayerInfoTextOpacity(infoTextOpacitySlider->value());
    m_wdgLayerBox->listLayers->slotConfigurationChanged();
    m_wdgLayerBox->listLayers->viewport()->update();
}

void LayerBox::slotUpdateUseInlineLayerInfoText()
{
    KisConfig cfg(false);
    if (infoTextInlineChkbox->isChecked() == cfg.useInlineLayerInfoText()) {
        return;
    }
    cfg.setUseInlineLayerInfoText(infoTextInlineChkbox->isChecked());
    m_wdgLayerBox->listLayers->slotConfigurationChanged();
    m_wdgLayerBox->listLayers->viewport()->update();
}


void LayerBox::slotUpdateUseLayerSelectionCheckbox()
{
    KisConfig cfg(false);
    if (layerSelectionCheckBox->isChecked() == cfg.useLayerSelectionCheckbox()) {
        return;
    }
    cfg.setUseLayerSelectionCheckbox(layerSelectionCheckBox->isChecked());
    m_wdgLayerBox->listLayers->slotConfigurationChanged();
    m_wdgLayerBox->listLayers->viewport()->update();
}

#include "moc_LayerBox.cpp"

