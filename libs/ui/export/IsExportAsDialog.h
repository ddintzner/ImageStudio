/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef IS_EXPORT_AS_DIALOG_H
#define IS_EXPORT_AS_DIALOG_H

#include <QDialog>
#include <QHash>
#include <QImage>
#include <QPointer>
#include <QVector>

#include <functional>

#include "IsExportCore.h"
#include "kritaui_export.h"

class QButtonGroup;
class QCheckBox;
class QComboBox;
class QGridLayout;
class QLabel;
class QListWidget;
class QPushButton;
class QRadioButton;
class QSlider;
class QSpinBox;
class QTimer;
class QToolButton;
class QVBoxLayout;
class IsExportPreview;

/// One thing Export As writes: the document, a layer, a group (later: an artboard)
struct KRITAUI_EXPORT IsExportAsset {
    QString name;
    QSize size;          ///< native pixel size (layer content bounds or canvas)
    QImage thumbnail;    ///< any size, drawn fitted on a checkerboard
};

/**
 * File > Export > Export As... and the Layers panel's Export As...: the
 * classic editor's export window. Assets on the left (each with its own
 * settings; changes apply to all selected rows) and the Scale All list
 * under them, the encoded result in the middle with its file size, and
 * File Settings, Image Size, Canvas Size, Metadata and Color Space on the
 * right. Export All writes every asset at every scale.
 *
 * Plain Qt: pixels come from the Renderer the caller gives, so the window
 * knows nothing about layers.
 */
class KRITAUI_EXPORT IsExportAsDialog : public QDialog
{
    Q_OBJECT
public:
    /// The asset's pixels at @p size, resampled with @p resample
    /// (IsExport::Resample), in sRGB or the document's own profile.
    using Renderer = std::function<QImage(int asset, const QSize &size, int resample, bool srgb)>;
    /// SVG for an asset (vectors for shape and type layers); may be empty,
    /// then a raster SVG is written
    using SvgRenderer = std::function<QByteArray(int asset, const IsExport::Settings &settings)>;

    IsExportAsDialog(const QVector<IsExportAsset> &assets, Renderer renderer,
                     SvgRenderer svgRenderer = SvgRenderer(), QWidget *parent = nullptr);
    ~IsExportAsDialog() override;

    /// Format, quality, metadata and colour choices to start from (sizes are per asset)
    void setStartSettings(const IsExport::Settings &settings);
    /// The settings of the asset shown last, to remember for next time
    IsExport::Settings lastSettings() const;

    void setScales(const QVector<IsExport::Scale> &scales);
    QVector<IsExport::Scale> scales() const;

    /// Text written with "Copyright and Contact Info" (Author, Copyright, ...)
    void setMetadata(const QMap<QString, QString> &text);
    void setDirectory(const QString &dir);
    QString directory() const;

    /// Files written by the last Export All
    QStringList writtenFiles() const;

    /// Select rows (for previews and tests)
    void selectAssets(const QList<int> &rows);
    void setZoomIndex(int index);

public Q_SLOTS:
    void exportAll();

private Q_SLOTS:
    void slotSelectionChanged();
    void slotUpdatePreview();

private:
    QWidget *buildLeft();
    QWidget *buildRight();
    QWidget *section(const QString &title, QWidget *body);
    void addScaleRow(const IsExport::Scale &scale);
    void rebuildScaleRows();
    void showSettings(const IsExport::Settings &s);
    void applyToSelected(const std::function<void(IsExport::Settings &, const IsExportAsset &)> &change);
    void refreshAssetRow(int row);
    QList<int> selectedRows() const;
    QImage rendered(int asset, const IsExport::Settings &s);
    QByteArray fileBytes(int asset, const IsExport::Settings &s, QImage *canvasImage);
    void schedulePreview();

    QVector<IsExportAsset> m_assets;
    QVector<IsExport::Settings> m_settings;
    QVector<IsExport::Scale> m_scales;
    Renderer m_renderer;
    SvgRenderer m_svgRenderer;
    QMap<QString, QString> m_metadata;
    QString m_directory;
    QStringList m_written;
    int m_current {0};
    bool m_updating {false};
    QHash<QString, QImage> m_renderCache;

    QListWidget *m_list {nullptr};
    QVBoxLayout *m_scaleRows {nullptr};
    IsExportPreview *m_preview {nullptr};
    QComboBox *m_zoom {nullptr};
    QLabel *m_sizeInfo {nullptr};
    QToolButton *m_handTool {nullptr};
    QToolButton *m_zoomTool {nullptr};

    QComboBox *m_format {nullptr};
    QCheckBox *m_transparency {nullptr};
    QCheckBox *m_smallerFile {nullptr};
    QWidget *m_qualityRow {nullptr};
    QSlider *m_quality {nullptr};
    QLabel *m_qualityValue {nullptr};
    QSpinBox *m_width {nullptr};
    QSpinBox *m_height {nullptr};
    QComboBox *m_scale {nullptr};
    QComboBox *m_resample {nullptr};
    QSpinBox *m_canvasWidth {nullptr};
    QSpinBox *m_canvasHeight {nullptr};
    QRadioButton *m_metaNone {nullptr};
    QRadioButton *m_metaCopyright {nullptr};
    QCheckBox *m_srgb {nullptr};
    QCheckBox *m_embed {nullptr};
    QPushButton *m_exportButton {nullptr};
    QTimer *m_previewTimer {nullptr};
};

#endif
