/*
 *  LayerBox.h - part of Krita aka Krayon aka KimageShop
 *
 *  SPDX-FileCopyrightText: 2002 Patrick Julien <freak@codepimps.org>
 *  SPDX-FileCopyrightText: 2006 Gábor Lehel <illissius@gmail.com>
 *  SPDX-FileCopyrightText: 2007 Thomas Zander <zander@kde.org>
 *  SPDX-FileCopyrightText: 2007-2009 Boudewijn Rempt <boud@valdyas.org>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_LAYERBOX_H
#define KIS_LAYERBOX_H

#include <QList>
#include <QDockWidget>
#include <QPointer>

#include <kis_debug.h>

#include <KoColorSpace.h>
#include <KoDockFactoryBase.h>

#include <kis_types.h>

#include "kis_action.h"
#include "KisViewManager.h"
#include "kis_mainwindow_observer.h"
#include "kis_signal_compressor.h"
#include "kis_layer_filter_widget.h"
#include "kis_signal_auto_connection.h"
#include <QSlider>
#include <QCheckBox>
#include <kis_slider_spin_box.h>
#include <QComboBox>
#include <kis_idle_watcher.h>

#include "kritalayerdocker_export.h"

class QModelIndex;

typedef QList<QModelIndex> QModelIndexList;

class QMenu;
class QAbstractButton;
class KoCompositeOp;
class KisCanvas2;
class KisNodeModel;
class KisNodeFilterProxyModel;
class Ui_WdgLayerBox;
class KisNodeJugglerCompressed;
class KisColorLabelSelectorWidgetMenuWrapper;
class QWidgetAction;
class KisKeyframeChannel;
class KisSelectionActionsAdapter;
class KisScreenMigrationTracker;
class QLabel;
class QLineEdit;
class QToolButton;
class KisPopupSliderField;

/**
 * A widget that shows a visualization of the layer structure.
 *
 * The center of the layer box is KisNodeModel, which shows the actual layers.
 * This widget adds docking functionality and command buttons.
 *
 */
class KRITALAYERDOCKER_EXPORT LayerBox : public QDockWidget, public KisMainwindowObserver
{

    Q_OBJECT

public:

    LayerBox();
    ~LayerBox() override;
    QString observerName() override { return "LayerBox"; }
    /// reimplemented from KisMainwindowObserver
    void setViewManager(KisViewManager* kisview) override;
    void setCanvas(KoCanvasBase *canvas) override;
    void unsetCanvas() override;

protected:
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private Q_SLOTS:

    void notifyImageDeleted();

    void slotContextMenuRequested(const QPoint &pos, const QModelIndex &index);

    // From the node manager to the layerbox
    void slotSetCompositeOp(const KoCompositeOp* compositeOp);
    void slotSetOpacity(double opacity);
    void slotUpdateOpacitySlider(quint8 value);
    void slotUpdateFillField(quint8 value);
    void updateUI();
    void setCurrentNode(KisNodeSP node);
    void slotModelReset();

    // from the layerbox to the node manager
    void slotRmClicked();
    /// ImageStudio: Photoshop's question before deleting layers
    bool confirmDeleteLayers();
    /// ImageStudio: Ctrl- and Alt-clicks on the New Layer and New Group buttons
    void afterNewLayerButton(Qt::KeyboardModifiers mods);
    void slotRaiseClicked();
    void slotLowerClicked();
    void slotPropertiesClicked();
    void slotChangeCloneSourceClicked();

    void slotCompositeOpChanged(int index);
    // ImageStudio: live blending mode preview while the list is open
    void slotBlendPopupShown();
    void slotBlendPopupHidden();
    void slotBlendPreview(const KoID &op);
    void slotOpacityChanged();
    void slotOpacitySliderMoved(qreal opacity);
    void slotFillChanged();
    void slotFillSliderMoved(qreal fill);

    void slotCollapsed(const QModelIndex &index);
    void slotExpanded(const QModelIndex &index);

    void slotSelectOpaque();
    void slotNodeCollapsedChanged();

    void slotEditGlobalSelection(bool showSelections);
    void slotRenameCurrentNode();

    void slotAdjustCurrentBeforeRemoveRows(const QModelIndex &parent, int first, int last);
    void selectionChanged(const QModelIndexList &selection);
    void slotNodeManagerChangedSelection(const QList<KisNodeSP> &nodes);
    void slotColorLabelChanged(int index);
    void slotUpdateIcons();
    void toggleActiveLayerSolo();
    void updateLayerOpMenu(const QModelIndex &index, QMenu &menu);
    // ImageStudio: the right-click menu and the panel menu (≡), laid out
    // like the classic desktop editor; Krita's own items go under "More".
    void fillPhotoshopLayerMenu(QMenu *menu, bool panelMenu, const QModelIndex &index);
    // ImageStudio: the classic editor's right-click menus
    void fillLayerRowMenu(QMenu *menu, const QModelIndex &index);
    void fillThumbnailMenu(QMenu *menu);
    void fillMaskMenu(QMenu *menu);
    // ImageStudio: right-click on "Effects" or an effect under a layer
    void fillEffectsMenu(QMenu *menu, const QModelIndex &index);
    void setAllEffectsShown(bool show);
    void showGlobalLightDialog();
    void showScaleEffectsDialog();
    QAction *addBlendingOptionsAction(QMenu *menu);
    void addColorLabelActions(QMenu *menu);
    static QIcon colorLabelSwatch(const QColor &color, const QColor &textColor);
    bool isBackgroundLayer(KisNodeSP node) const;
    void layerFromBackground();
    void mergeVisible();
    void clearLayerStyle();
    void collapseAllGroups();
    void setThumbnailChoice(int size, bool hidden);
    void setThumbnailClipToDocument(bool document);
    bool eventFilter(QObject *watched, QEvent *event) override;
    QAction *addProxyAction(QMenu *menu, const QString &text, const QString &actionId);
    QAction *addPlannedAction(QMenu *menu, const QString &text);
    void showPanelOptions();

    void slotAddLayerBnClicked();
    void slotLayerOpMenuOpened();
    void slotLayerOpMenuClosed();

    void updateAvailableLabels();
    void updateLayerFiltering();

    void slotUpdateThumbnailIconSize();
    void slotSyncThumbnailIconSize();
    void slotUpdateThumbnailAspectRatio();
    void slotUpdateTreeIndentation();
    void slotUpdateLayerInfoTextStyle();
    void slotUpdateLayerInfoTextOpacity();
    void slotUpdateUseInlineLayerInfoText();
    void slotUpdateUseLayerSelectionCheckbox();

    void slotImageTimeChanged(int time);
    void slotForgetAboutSavedNodeBeforeEditSelectionMode();

    // ImageStudio: the Kind filter row and the Lock row
    void slotKindFilterChanged();
    void slotLockButtonClicked();
    /// ImageStudio: Select > Isolate Layers. Lists only the selected layers
    /// (the "Selected" filter type) and turns the filter switch on; off puts
    /// the previous filter back. The image and its thumbnails are untouched.
    void setLayersIsolated(bool on);

Q_SIGNALS:
    void imageChanged();

private:
    inline void connectActionToButton(KisViewManager* view, QAbstractButton *button, const QString &id);
    inline void addActionToMenu(QMenu *menu, const QString &id);
    // reimp from KisNodeManager
    qint32 convertOpacityToInt(qreal opacity);

    KisNodeSP findNonHidableNode(KisNodeSP startNode);

    /// ImageStudio: arranges the panel like the classic desktop editor:
    /// Kind filter row, blending mode and Opacity, Lock row and Fill, the
    /// layer list, and the bottom button bar.
    void setupPhotoshopLayout();
    void updateLockRow();
    void updateFillField();
    QToolButton *makeBarButton(const QString &icon, const QString &toolTip);
private:

    QPointer<KisCanvas2> m_canvas;
    QScopedPointer<KisSelectionActionsAdapter> m_selectionActionsAdapter;
    QMenu *m_newLayerMenu;
    QMenu *m_opLayerMenu;
    KisImageWSP m_image;
    QPointer<KisNodeModel> m_nodeModel;
    QPointer<KisNodeFilterProxyModel> m_filteringModel;
    QPointer<KisNodeManager> m_nodeManager;
    QPointer<KisColorLabelSelectorWidgetMenuWrapper> m_colorSelector;
    QPointer<QWidgetAction> m_colorSelectorAction;
    Ui_WdgLayerBox* m_wdgLayerBox;
    int m_newOpacity;
    KisNodeSP m_changedOpacityNode;

    KisAction *m_removeAction;
    KisAction *m_propertiesAction;
    KisAction *m_changeCloneSourceAction;
    KisAction *m_layerToggleSolo;
    KisAction *m_showGlobalSelectionMask;
    KisSignalCompressor m_colorLabelCompressor;
    KisSignalCompressor m_thumbnailSizeCompressor;
    KisSignalCompressor m_treeIndentationCompressor;
    KisSignalCompressor m_infoTextOpacityCompressor;
    KisSignalCompressor m_nodeOpacityCompressor;
    KisSignalCompressor m_nodeFillCompressor;
    qreal m_newFill {100.0};
    KisNodeSP m_changedFillNode;

    KisLayerFilterWidget* layerFilterWidget {nullptr};
    QSlider *thumbnailSizeSlider;
    QSlider *indentationSlider;
    QComboBox *infoTextCombobox;
    KisSliderSpinBox *infoTextOpacitySlider;
    QCheckBox *infoTextInlineChkbox;
    QCheckBox *layerSelectionCheckBox {nullptr};

    KisNodeSP m_activeNode;
    // ImageStudio: hover preview of the blending mode list
    KisNodeSP m_blendPreviewNode;
    QString m_blendPreviewOrigOp;
    bool m_blendPreviewOrigPassThrough {false};
    bool m_blendPreviewChanged {false};
    void restoreBlendPreview();
    void applyBlendMode(KisNodeSP node, const QString &opId, bool undoable);
    KisNodeWSP m_savedNodeBeforeEditSelectionMode;
    KisSignalAutoConnectionsStore m_activeNodeConnections;
    QScopedPointer<KisScreenMigrationTracker> m_screenMigrationTracker;

    // ImageStudio rows
    QComboBox *m_filterTypeCombo {nullptr};
    QLineEdit *m_nameFilterEdit {nullptr};
    QWidget *m_kindButtonsBox {nullptr};
    QComboBox *m_colorFilterCombo {nullptr};
    QList<QToolButton *> m_kindButtons;
    QToolButton *m_filterSwitch {nullptr};
    // ImageStudio: Select > Isolate Layers
    KisAction *m_isolateLayersAction {nullptr};
    QList<KisNodeWSP> m_isolatedNodes;
    int m_filterTypeBeforeIsolate {0};
    bool m_filterSwitchBeforeIsolate {true};
    int m_lastFilterType {0};
    bool m_updatingIsolation {false};
    KisNodeList isolatedNodes() const;
    /// leave isolation without touching the filter row (the user changed it)
    void dropIsolation();
    QToolButton *m_lockTransparent {nullptr};
    QToolButton *m_lockPixels {nullptr};
    QToolButton *m_lockPosition {nullptr};
    QToolButton *m_lockAll {nullptr};
    KisPopupSliderField *m_fillOpacity {nullptr};
    QToolButton *m_bnLink {nullptr};
    QToolButton *m_bnStyle {nullptr};
    QToolButton *m_bnMask {nullptr};
    QToolButton *m_bnAdjustment {nullptr};
    QToolButton *m_bnGroup {nullptr};
    QMenu *m_adjustmentMenu {nullptr};
    QMenu *m_styleMenu {nullptr};
    QMenu *m_panelMenu {nullptr};
    QMenu *m_morePanelOptions {nullptr};
};

class KRITALAYERDOCKER_EXPORT LayerBoxFactory : public KoDockFactoryBase
{

public:
    LayerBoxFactory() { }

    QString id() const override {
        return QString("KisLayerBox");
    }

    QDockWidget* createDockWidget() override {
        LayerBox * dockWidget = new LayerBox();

        dockWidget->setObjectName(id());

        return dockWidget;
    }

    DockPosition defaultDockPosition() const override {
        return DockRight;
    }

};

#endif // KIS_LAYERBOX_H

