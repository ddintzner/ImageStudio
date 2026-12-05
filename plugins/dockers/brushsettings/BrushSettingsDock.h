/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef BRUSH_SETTINGS_DOCK_H
#define BRUSH_SETTINGS_DOCK_H

#include <QDockWidget>
#include <QPointer>
#include <QVariantMap>

#include <kis_mainwindow_observer.h>
#include <kis_types.h>
#include <KisAbrPresetTranslator.h>
#include <KisBrushSettingsModel.h>
#include <brushengine/kis_paintop_preset.h>

class KisAction;
class KisViewManager;
class KisPresetLivePreviewView;
class KisSignalCompressor;
class BrushSettingsPanel;

/**
 * Connects the Brush Settings panel to the brush preset in use: shows
 * the preset in the panel, and writes the panel's changes back.
 */
class BrushSettingsDock : public QDockWidget, public KisMainwindowObserver
{
    Q_OBJECT
public:
    BrushSettingsDock();
    ~BrushSettingsDock() override;

    QString observerName() override { return "BrushSettingsDock"; }
    void setViewManager(KisViewManager *viewManager) override;
    void setCanvas(KoCanvasBase *canvas) override;
    void unsetCanvas() override;

    /**
     * The tip of the brush in use: the "Brsh" object of its model, with
     * "Dmtr", "Angl", "Rndn" and, for round tips, "Hrdn". Empty when the
     * brush is not a pixel brush. Used by the brush picker of the options bar.
     */
    QVariantMap currentTip() const;
    /// change one value of the tip, as the Brush Tip Shape section does
    void setTipValue(const QString &key, qreal value);

Q_SIGNALS:
    /// the tip of the brush in use changed, or another brush was picked
    void tipChanged();

private Q_SLOTS:
    void slotPresetChanged(KisPaintOpPresetSP preset);
    void slotPresetSettingsChanged();
    void slotModelEdited(const QVariantMap &model);
    void slotApplyModel();
    void slotBrushesButtonClicked();
    void slotNewBrush();
    void slotPickPattern(QWidget *button);
    void slotSmoothingToggled(bool enabled);

private:
    void loadPreset(bool keepLockedSections);
    void applyModel(const QVariantMap &model);

    KisAbrPresetTranslator::TipResolver tipResolver() const;
    KisAbrPresetTranslator::PatternResolver patternResolver() const;
    KisBrushSettingsModel::TipLookup tipLookup() const;

private:
    BrushSettingsPanel *m_panel {nullptr};
    KisPresetLivePreviewView *m_preview {nullptr};
    KisSignalCompressor *m_applyCompressor {nullptr};

    QPointer<KisViewManager> m_viewManager;
    QPointer<KisAction> m_toggleAction;
    KisPaintOpPresetSP m_preset;
    QMetaObject::Connection m_presetConnection;

    QVariantMap m_model;            ///< the model of m_preset
    QVariantMap m_pendingModel;     ///< edited, not written yet
    QMap<QString, QString> m_appliedProperties;  ///< what the panel last wrote
    bool m_hasModel {false};
    bool m_applying {false};
};

#endif // BRUSH_SETTINGS_DOCK_H
