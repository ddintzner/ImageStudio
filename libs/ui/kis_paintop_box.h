/*
 *  kis_paintop_box.h - part of KImageShop/Krayon/Krita
 *
 *  SPDX-FileCopyrightText: 2004-2008 Boudewijn Rempt (boud@valdyas.org)
 *  SPDX-FileCopyrightText: 2011 Silvio Heinrich <plassy@web.de>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef KIS_PAINTOP_BOX_H_
#define KIS_PAINTOP_BOX_H_

#include <QMap>
#include <QWidget>
#include <QPointer>
#include <QList>
#include <QImage>
#include <functional>

#include <KoResource.h>
#include <KoID.h>
#include <KoInputDevice.h>

#include <kis_types.h>
#include <brushengine/kis_paintop_settings.h>
#include <brushengine/kis_locked_properties_proxy.h>
#include <brushengine/kis_locked_properties_server.h>
#include <brushengine/kis_locked_properties.h>
#include "kritaui_export.h"
#include "tool/KisPaintSymmetry.h"
#include "kis_signal_auto_connection.h"
#include "kis_signal_compressor.h"
#include "KisShapeLayerUtils.h"

class QMenu;
class QTimer;
class QAction;
class QToolButton;
class QString;
class QHBoxLayout;
class QCheckBox;
class QComboBox;

class KoColorSpace;
class KoCanvasController;

class KisViewManager;
class KisPaintSymmetryDecoration;
class KisSelectionOptionsBar;
class KisMoveOptionsBar;
class KisTypeOptionsBar;
class KisToolOptionsBar;
class KisCanvasResourceProvider;
class KisPopupButton;
class KisIconWidget;
class KisOptionsBarField;
class QLabel;
class KisToolOptionsPopup;
class KisPaintOpPresetsEditor;
class KisPaintOpPresetsChooserPopup;
class KisPaintOpConfigWidget;
class KisCompositeOpComboBox;
class KisWidgetChooser;
class KisFavoriteResourceManager;
class KisAction;
class KisPresetSaveWidget;
class KisAcyclicSignalConnector;

/**
 * This widget presents all paintops that a user can paint with.
 * Paintops represent real-world tools or the well-known Shop
 * computer equivalents that do nothing but change color.
 *
 * To incorporate the dirty preset functionality and locked settings
 * the following slots are added
 *  void slotReloadPreset();
    void slotGuiChangedCurrentPreset();
    void slotSaveLockedOptionToPreset(KisPropertiesConfigurationSP p);
    void slotDropLockedOption(KisPropertiesConfigurationSP p);
    void slotDirtyPresetToggled(bool);
    Every time a value is changed in a preset, the preset is made dirty through the onChange() function.
    For Locked Settings however, a changed Locked Setting will not cause a preset to become dirty. That is
    because it borrows its values from the KisLockedPropertiesServer.
    Hence the dirty state of the Preset is kept consistent before and after a writeConfiguration operation in  most cases.
 * XXX: When we have a lot of paintops, replace the listbox
 * with a table, and for every category a combobox.
 *
 * XXX: instead of text, use pretty pictures.
 */
class KRITAUI_EXPORT KisPaintopBox : public QWidget
{
    Q_OBJECT

    enum {
        ENABLE_PRESETS      = 0x0001,
        DISABLE_PRESETS     = 0x0002,
        ENABLE_COMPOSITEOP  = 0x0004,
        DISABLE_COMPOSITEOP = 0x0008,
        ENABLE_OPACITY      = 0x0010,
        DISABLE_OPACITY     = 0x0020,
        ENABLE_FLOW         = 0x0040,
        DISABLE_FLOW        = 0x0080,
        ENABLE_SIZE         = 0x0100,
        DISABLE_SIZE        = 0x0200,
        ENABLE_PATTERNSIZE  = 0x0400,
        DISABLE_PATTERNSIZE = 0x0800,
        ENABLE_ALL          = 0x5555,
        DISABLE_ALL         = 0xAAAA
    };

public:

    KisPaintopBox(KisViewManager* view, QWidget* parent, const char* name);
    ~KisPaintopBox() override;

    void restoreResource(KoResourceSP resource);
    /**
     * Update the option widgets to the argument ones, removing the currently set widgets.
     */
    void newOptionWidgets(const QList<QPointer<QWidget> > & optionWidgetList);

    KisFavoriteResourceManager *favoriteResourcesManager() { return m_favoriteResourceManager; }

    /**
     * ImageStudio: put @p picker in place of the preset chooser that the
     * brush tip of the options bar opens. The Brushes panel plugin gives its
     * Photoshop-style picker here; the paintop box takes ownership.
     */
    void setPresetPicker(QWidget *picker);
    /// close the picker of the options bar
    void hidePresetPicker();
    /// ImageStudio: right-click in the canvas with a painting tool opens the
    /// brush picker at the pointer
    void showPresetPickerAt(const QPoint &globalPos);
    /// Brush Settings > Copy Texture To Other Tools: the texture of the
    /// current brush goes to the brushes the other painting tools keep;
    /// returns how many tools got it
    int copyTextureToOtherTools();

    /**
     * ImageStudio: paints a preset's brush tip (one dab) for the options
     * bar's tip button, like the classic editor's brush picker button.
     * The Brushes panel plugin gives its renderer here. Without one the
     * button shows a plain soft dot, never the preset's thumbnail art.
     */
    using PresetTipRenderer = std::function<QImage(KisPaintOpPresetSP preset, const QSize &devicePixels)>;
    void setPresetTipRenderer(const PresetTipRenderer &renderer);

public Q_SLOTS:

    void slotColorSpaceChanged(const KoColorSpace* colorSpace);
    void slotInputDeviceChanged(const KoInputDevice & inputDevice);
    void slotToggleEraserPreset(bool usingEraser);
    void slotSelectEraserPreset();
    void slotSelectBrushPreset();
    void slotCanvasResourceChangeAttempted(int key, const QVariant &value);
    void slotCanvasResourceChanged(int key, const QVariant& v);
    void resourceSelected(KoResourceSP resource);

    /// This should take care of creating a new brush preset from scratch
    /// It will either load the default brush preset for the engine,
    /// or create a new empty preset if a default preset does not exist
    void slotCreatePresetFromScratch(QString paintop);

private:

    void setCurrentPaintop(const KoID& paintop);
    void setCurrentPaintop(KisPaintOpPresetSP preset);

    KisPaintOpPresetSP defaultPreset(const KoID& paintOp);
    KisPaintOpPresetSP activePreset(const KoID& paintOp);
    void updateCompositeOp(QString compositeOpID);
    void setWidgetState(int flags);
    void setSliderValue(const QString& sliderID, qreal value);
    void setMultiplierSliderValue(const QString& sliderID, qreal value);
    void setAngleSliderValue(const QString& sliderID, qreal value);
    void sliderChanged(int n);
    void findDefaultPresets();

private Q_SLOTS:

    void slotSetupDefaultPreset();
    void slotNodeChanged(const KisNodeSP node);
    void slotToggleEraseMode(bool checked);
    void slotSetCompositeMode(int index);
    void slotSetPaintop(const QString& paintOpId);
    void slotHorizontalMirrorChanged(bool value);
    void slotVerticalMirrorChanged(bool value);
    void slotSlider1Changed();
    void slotSlider2Changed();
    void slotSlider3Changed();
    void slotSlider4Changed();
    void slotSlider5Changed();
    void slotToolChanged(KoCanvasController* canvas);
    void slotPreviousFavoritePreset();
    void slotNextFavoritePreset();
    void slotSwitchToPreviousPreset();
    void slotUnsetEraseMode();
    void slotToggleAlphaLockMode(bool);
    void slotDisablePressureMode(bool);

    void slotReloadPreset();
    void slotGuiChangedCurrentPreset();
    void slotSaveLockedOptionToPreset(KisPropertiesConfigurationSP p);
    void slotDropLockedOption(KisPropertiesConfigurationSP p);
    void slotDirtyPresetToggled(bool);
    void slotEraserBrushSizeToggled(bool);
    void slotEraserBrushOpacityToggled(bool);
    void slotUpdateSelectionIcon();

    void slotLockXMirrorToggle(bool);
    void slotLockYMirrorToggle(bool);
    void slotMoveToCenterMirrorX();
    void slotMoveToCenterMirrorY();
    void slotHideDecorationMirrorX(bool);
    void slotHideDecorationMirrorY(bool);

    void slotUpdateOptionsWidgetPopup();

    /// ImageStudio: the brush options bar, laid out like the classic editor's
    void buildOptionsBar(QHBoxLayout *layout);
    /// Photoshop-style paint symmetry (butterfly menu)
    KisPaintSymmetryDecoration *symmetryDecoration() const;
    void syncSymmetryButton();
    void chooseSymmetry(KisPaintSymmetry::Kind kind, bool askSegments);
    void syncOptionsBar();
    /// ImageStudio: show the selection tools' bar instead of the painting
    /// controls while a selection tool is active, wired to that tool
    /// keeps the brush controls hidden while a tool shows its own bar
    void enforceOwnBarHidesPainting();
    void updateSelectionOptionsBar();
    /// ImageStudio: wire the Move tool's bar (Auto-Select, Show Transform Controls)
    void connectMoveOptionsBar(const QString &toolId);
    /// ImageStudio: the bars of every other tool (KisToolOptionsBar). Leave
    /// runs before the selection bar's update, enter after it.
    void leaveToolOptionsBar();
    void enterToolOptionsBar(const QString &toolId);
    void connectToolOptionsBar(const QString &toolId, KisToolOptionsBar *bar);
    KisToolOptionsBar *toolOptionsBar(const QString &barId);
    void lendModeControls(KisToolOptionsBar *bar);
    void takeBackModeControls();
    /// the retouching tools' presets and their settings
    KisPaintOpPresetSP retouchPreset(const QString &toolId);
    void applyRetouchSettings(const QString &toolId);
    void applyRetouchResources(const QString &toolId);
    void applyCropPreset(KisToolOptionsBar *bar, QObject *tool);
    /// ImageStudio shape layers: Fill / Stroke / Stroke Options / Custom
    /// Shape pop-ups, the bar's values and its connections
    void setupShapeBarPopups(KisToolOptionsBar *bar);
    void syncShapeBar(KisToolOptionsBar *bar);
    void connectShapeBar(const QString &toolId, KisToolOptionsBar *bar, QPointer<QObject> tool);
    KisShapeLayerUtils::Style currentShapeStyle() const;
    void setPresetOption(const QString &property, bool on);
    void setSmoothingPercent(qreal percent);

    /// ImageStudio: the Clone Stamp and Pattern Stamp tools paint with
    /// their own presets, and the previous brush comes back afterwards
    void applyStampTool(const QString &toolId);
    KisPaintOpPresetSP stampPreset(const QString &toolId);
    /// the special brush a tool paints with ("" for the tool's own brush):
    /// the stamp tools, the History Brush and the Eraser's Pencil, Block
    /// and Erase to History modes
    static QString stampKeyFor(const QString &toolId);
    bool isStampPreset(KisPaintOpPresetSP preset) const;
    void refreshStampTool();
    void syncToolOptions(const QString &toolId);
    void setHistorySourceToCurrentState();
    void setStampToolTip(KisPaintOpPresetSP source);
    void syncStampOptions();

    void togglePresetEditor();
    void updatePresetConfig();

private:
    KisCanvasResourceProvider*          m_resourceProvider {0};
    QHBoxLayout*                        m_layout {0};
    QWidget*                            m_paintopWidget {0};
    KisPaintOpConfigWidget*             m_optionWidget {0};
    KisPopupButton*                     m_toolOptionsPopupButton {0};

    KisPresetSaveWidget*                m_savePresetWidget {0};
    KisIconWidget*                      m_brushEditorPopupButton {0};
    KisIconWidget*                      m_presetSelectorPopupButton {0};
    KisCompositeOpComboBox*             m_cmbCompositeOp {0};
    QToolButton*                        m_eraseModeButton {0};
    QToolButton*                        m_alphaLockButton {0};
    QToolButton*                        m_hMirrorButton {0};
    QToolButton*                        m_vMirrorButton {0};
    QToolButton*                        m_wrapAroundButton {0};
    KisToolOptionsPopup*                m_toolOptionsPopup {0};
    KisPaintOpPresetsEditor*            m_presetsEditor {0};
    QPointer<KisPaintOpPresetsChooserPopup> m_presetsChooserPopup;
    QAction *m_showPresetsAction {nullptr};
    KisViewManager*                     m_viewManager {0};
    KisPopupButton*                     m_workspaceWidget {0};
    KisWidgetChooser*                   m_sliderChooser[5];
    QMap<KoID, KisPaintOpConfigWidget*> m_paintopOptionWidgets;
    KisFavoriteResourceManager*         m_favoriteResourceManager {0};
    QToolButton*                        m_reloadButton {0};
    KisAction*                          m_eraseAction {0};
    KisAction*                          m_eraserTogglePresetAction {0};
    KisAction*                          m_eraserSelectPresetAction {0};
    KisAction*                          m_brushSelectPresetAction {0};
    KisAction*                          m_reloadAction {0};
    KisAction*                          m_disablePressureAction {0};

    QString    m_currCompositeOpID;
    KisNodeWSP m_currentNode;

    QMenu*     toolbarMenuXMirror{nullptr};
    QMenu*     toolbarMenuYMirror{nullptr};

    QToolButton*        m_obHome {0};
    QToolButton*        m_obToolPreset {0};
    KisOptionsBarField* m_obOpacity {0};
    KisOptionsBarField* m_obFlow {0};
    KisOptionsBarField* m_obSmoothing {0};
    KisOptionsBarField* m_obAngle {0};
    QToolButton*        m_obPressureOpacity {0};
    QToolButton*        m_obAirbrush {0};
    QToolButton*        m_obPressureSize {0};
    QToolButton*        m_obSymmetry {0};
    QToolButton*        m_obSymmetryCancel {0};
    QToolButton*        m_obSymmetryCommit {0};
    QWidget*            m_obCloneGroup {0};
    QWidget*            m_obPatternGroup {0};
    QCheckBox*          m_obCloneAligned {0};
    QComboBox*          m_obCloneSample {0};
    QToolButton*        m_obPattern {0};
    QCheckBox*          m_obPatternAligned {0};
    QList<QWidget*>     m_obBrushOnly;
    KisSelectionOptionsBar* m_obSelection {0};
    KisMoveOptionsBar*  m_obMove {0};
    KisTypeOptionsBar*  m_obType {0};
    QList<QPointer<QWidget>> m_obPaintingWidgets;
    QList<QPointer<QWidget>> m_obHiddenForSelection;
    bool                m_obSelectionShown {false};
    QList<QMetaObject::Connection> m_obSelectionConnections;
    QHash<QString, KisToolOptionsBar*> m_obToolBars;
    KisToolOptionsBar*  m_obActiveToolBar {0};
    QList<QPointer<QWidget>> m_obHiddenForToolBar;
    QList<QMetaObject::Connection> m_obToolBarConnections;
    QTimer *m_obShapeRefresh {nullptr};
    QPointer<KisToolOptionsBar> m_obShapeBar;
    QWidget*            m_obModeAnchor {0};
    QWidget*            m_obOpacityAnchor {0};
    QLabel*             m_obModeLabel {0};
    bool                m_obModeLent {false};
    QHash<QString, KisPaintOpPresetSP> m_retouchPresets;
    QString             m_stampTool;
    KisPaintOpPresetSP  m_presetBeforeStamp;

    // ImageStudio: like the classic editor, each painting tool (Brush,
    // Eraser, Pencil, ...) keeps its own brush, size, mode, opacity, flow
    // and smoothing. Kept in memory and in the ImageStudioToolBrushes group.
    struct ToolBrushMemory {
        KisPaintOpPresetSP preset;
        QString presetName;
        qreal size {0.0};
        qreal opacity {1.0};
        qreal flow {1.0};
        qreal smoothing {10.0};
        QString compositeOp;
    };
    QHash<QString, ToolBrushMemory> m_toolMemory;
    QString m_memoryToolId;
    bool m_restoringToolMemory {false};
    static bool isToolMemoryTool(const QString &toolId);
    void saveToolMemory(const QString &toolId);
    bool restoreToolMemory(const QString &toolId);
    KisPaintOpPresetSP  m_patternStampPreset;
    KisPaintOpPresetSP  m_historyPreset;
    KisPaintOpPresetSP  m_eraserPencilPreset;
    KisPaintOpPresetSP  m_eraserBlockPreset;
    QComboBox*          m_obEraserMode {0};
    QWidget*            m_obEraserGroup {0};
    QCheckBox*          m_obEraseToHistory {0};
    QWidget*            m_obPencilGroup {0};
    QCheckBox*          m_obAutoErase {0};
    QWidget*            m_obHistoryGroup {0};
    KisAction* m_hMirrorAction {0};
    KisAction* m_vMirrorAction {0};

    KisAction* hideCanvasDecorationsX {0};
    KisAction* lockActionX {0};
    KisAction* moveToCenterActionX {0};
    KisAction* hideCanvasDecorationsY {0};
    KisAction* lockActionY {0};
    KisAction* moveToCenterActionY {0};


    struct TabletToolID {
        TabletToolID(const KoInputDevice& dev) {
            // Only the eraser is special, and we don't look at Cursor
            pointer = KoInputDevice::Pointer::Pen;
            if (dev.pointer() == KoInputDevice::Pointer::Eraser) {
                pointer = KoInputDevice::Pointer::Eraser;
            }
            uniqueTabletId = dev.uniqueTabletId();
        }

        bool operator == (const TabletToolID& id) const {
            return pointer == id.pointer;
        }

        bool operator < (const TabletToolID& id) const {
            return pointer < id.pointer;
        }

        KoInputDevice::Pointer pointer;
        qint64 uniqueTabletId;
    };

    struct TabletToolData {
        KoID               paintOpID;
        KisPaintOpPresetSP preset;
    };

    typedef QMap<TabletToolID, TabletToolData> TabletToolMap;
    typedef QMap<KoID, KisPaintOpPresetSP>     PaintOpPresetMap;

    TabletToolMap    m_tabletToolMap;
    PaintOpPresetMap m_paintOpPresetMap;
    TabletToolID     m_currTabletToolID {KoInputDevice::invalid()};
    bool             m_presetsEnabled {true};
    bool             m_blockUpdate {false};
    bool             m_dirtyPresetsEnabled {false};
    bool             m_eraserBrushSizeEnabled {false};
    bool             m_eraserBrushOpacityEnabled {false};

    KisSignalAutoConnectionsStore m_presetConnections;
    QScopedPointer<KisAcyclicSignalConnector> m_optionsWidgetConnections;
    KisSignalCompressor m_optionWidgetUpdateCompressor;
    /// redraws the tip button after the brush's settings changed
    KisSignalCompressor m_tipButtonUpdateCompressor;
    PresetTipRenderer m_presetTipRenderer;
    void updateTipButton();

    QString m_eraserName;
    QString m_defaultPresetName;
};

#endif //KIS_PAINTOP_BOX_H_
