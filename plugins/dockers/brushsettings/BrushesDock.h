/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef BRUSHES_DOCK_H
#define BRUSHES_DOCK_H

#include <QDockWidget>
#include <KisAbrWriter.h>
#include <QHash>
#include <QPointer>

#include <kis_mainwindow_observer.h>
#include <kis_types.h>
#include <brushengine/kis_paintop_preset.h>

#include "BrushesPanel.h"
#include "BrushStrokeRenderer.h"

class QMenu;
class QTimer;
class KisResourceModel;
class KisTagModel;
class KisViewManager;
class KisSignalCompressor;
class BrushSettingsDock;

/// dock ids of the two brush panels; they open together as tabs, as in Photoshop
extern const char *BrushSettingsDockId;
extern const char *BrushesDockId;

/**
 * Show (or hide) one of the two brush panels. When it opens and its
 * partner is closed, both open as tabs of one panel, Brush Settings first.
 */
void showBrushPanel(QDockWidget *dock, bool show);

/**
 * The Brushes panel: picks the brush preset in use from groups of stroke
 * thumbnails, and manages the groups. Groups are brush tags; the brushes
 * of an imported .abr file form a group named after the file.
 */
class BrushesDock : public QDockWidget, public KisMainwindowObserver
{
    Q_OBJECT
public:
    BrushesDock();
    ~BrushesDock() override;

    QString observerName() override { return "BrushesDock"; }
    void setViewManager(KisViewManager *viewManager) override;
    void setCanvas(KoCanvasBase *canvas) override;
    void unsetCanvas() override;

private Q_SLOTS:
    void slotRebuild();
    void slotPresetChanged(KisPaintOpPresetSP preset);
    void slotPresetSettingsChanged();
    void slotSizeEdited(int size);
    void slotBrushActivated(int resourceId);
    void slotRenderPending();
    void slotContextMenu(int group, int resourceId, const QPoint &globalPos);
    void slotBrushDropped(int resourceId, int fromGroup, int toGroup);
    void slotNewGroup();
    void slotRestoreDefaultBrushes();
    /// Edit > Define Brush Preset: the selected pixels become a brush tip
    void slotDefineBrushPreset();
    void slotNewBrush();
    void slotDeleteCurrent();
    void slotRenameBrush(int resourceId);
    void slotRenameGroup(int group);
    void slotImportBrushes();
    void slotToggleBrushSettings();
    void slotPickerTipChanged();
    /// , and . walk the brushes in panel order; Shift+, and Shift+. jump to the ends
    void stepBrush(int step);

private:
    enum ThumbMode { StrokeThumb, TipThumb };
    QImage thumbnail(const BrushesPanelItem &item, const QSize &size, ThumbMode mode);
    QString thumbnailFile(const QString &key) const;

    KisPaintOpPresetSP presetForId(int resourceId) const;
    void deleteBrush(int resourceId);
    void deleteGroup(int group);
    /// the tag name behind a tag group (Krita's own groups sit inside Extras)
    QString tagPath(const QString &groupKey) const;
    static QStringList defaultGroupUrls();
    static QStringList extrasGroupUrls();
    static QStringList defaultBrushFiles();
    QHash<QString, QString> m_tagPathForKey;
    void applyViewOptions();
    QString presetInfo(int resourceId);
    QHash<int, QString> m_infoCache;
    /// the whole group, one brush (@p resourceId), or the current brush
    void exportBrushes(int group, int resourceId = -1);
    static bool abrBrushFor(KisPaintOpPresetSP preset, KisAbrWriter::Brush *out);
    void buildMenu();
    void updateRecent();
    void saveViewState() const;
    void loadViewState();

    // the brush picker of the options bar
    void setupPicker();
    void buildPickerMenu();
    void hidePicker();
    BrushSettingsDock *settingsDock() const;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    BrushesPanel *m_panel {nullptr};
    QMenu *m_menu {nullptr};
    QPointer<BrushPresetPicker> m_picker;  ///< owned by the paintop box
    QMenu *m_pickerMenu {nullptr};
    QPointer<BrushSettingsDock> m_tipSource;
    bool m_settingTip {false};
    KisResourceModel *m_presets {nullptr};
    KisTagModel *m_tags {nullptr};
    KisSignalCompressor *m_rebuildCompressor {nullptr};
    QTimer *m_renderTimer {nullptr};

    QPointer<KisViewManager> m_viewManager;
    KisPaintOpPresetSP m_preset;
    QMetaObject::Connection m_presetConnection;
    bool m_settingSize {false};
    bool m_loadingState {false};

    QVector<QPair<QString, int>> m_recent;   ///< md5 and size, newest first

    // thumbnails by "md5|mode|width x height"
    QHash<QString, QImage> m_thumbs;
    struct Request {
        int resourceId;
        QString md5;
        QSize size;
        ThumbMode mode;
    };
    QHash<QString, Request> m_pending;
    QStringList m_pendingOrder;
    BrushStrokeRenderer m_renderer;
};

#endif // BRUSHES_DOCK_H
