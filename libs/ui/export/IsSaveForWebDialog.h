/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef IS_SAVE_FOR_WEB_DIALOG_H
#define IS_SAVE_FOR_WEB_DIALOG_H

#include <QDialog>
#include <QFutureWatcher>
#include <QImage>
#include <QMap>
#include <QPointer>
#include <QVector>

#include <functional>

#include "IsSaveForWebCore.h"
#include "kritaui_export.h"

class QButtonGroup;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QMenu;
class QPushButton;
class QStackedWidget;
class QTabBar;
class QTimer;
class QToolButton;
class IsSfwView;
class IsSfwColorTable;
class IsSfwSwatchField;
class IsSfwPercentField;

/**
 * File > Export > Save for Web (Legacy)... (Alt+Shift+Ctrl+S): the classic
 * web-optimizing window. Tools on the left (Hand, Slice Select, Zoom,
 * Eyedropper, eyedropper colour, slice visibility), the Original /
 * Optimized / 2-Up / 4-Up views with each view's size and download time,
 * the zoom box and colour readout under them; Preset, format settings,
 * Color Table, Image Size and Animation on the right. Save... writes the
 * selected view (an animated GIF when the document has frames).
 *
 * Plain Qt: the document comes in as frames, and the Resizer gives frames
 * at another size, so the window knows nothing about layers.
 */
class KRITAUI_EXPORT IsSaveForWebDialog : public QDialog
{
    Q_OBJECT
public:
    /// The document's frames at @p size, resampled with @p resample
    /// (IsSfw::Resample), in sRGB or (@p srgb false) the document's own
    /// profile. Called from a worker thread.
    using Resizer = std::function<QVector<IsSfw::Frame>(const QSize &size, int resample, bool srgb)>;
    /// Asks for a colour (the app's Color Picker); returns invalid when cancelled
    using ColorPicker = std::function<QColor(const QColor &start, const QString &title, QWidget *parent)>;

    struct Source {
        QString documentName;           ///< "poster.psd": the Original view's label and the file name
        QVector<IsSfw::Frame> frames;   ///< at the document size, sRGB; more than one = animation
        Resizer resizer;                ///< may be empty: Qt scaling is used then
        QMap<QString, QString> metadata;
        QColor eyedropperColor {Qt::black};
    };

    explicit IsSaveForWebDialog(const Source &source, QWidget *parent = nullptr);
    ~IsSaveForWebDialog() override;

    void setColorPicker(ColorPicker picker);

    /// The Optimized view's settings to start from, and what Done / Save remember
    void setSettings(const IsSfw::Settings &settings);
    IsSfw::Settings settings() const;

    /// Presets saved with Save Settings... (name -> Settings::toString())
    void setUserPresets(const QMap<QString, QString> &presets);
    QMap<QString, QString> userPresets() const;

    /// 0 = Forever, 1 = Once, n = n plays
    void setLoops(int loops);
    int loops() const;

    void setDirectory(const QString &dir);
    QString directory() const;
    QString savedFile() const { return m_savedFile; }

    /// Download speed of the size info, in Kbps
    void setConnectionSpeed(double kbps);
    double connectionSpeed() const { return m_kbps; }

    /// Browser used by Preview... (empty = the system default)
    void setBrowser(const QString &path);
    QString browser() const { return m_browser; }

    /// 0 Original, 1 Optimized, 2 2-Up, 3 4-Up
    void setViewTab(int tab);
    int viewTab() const;

    /// for previews and tests: zoom in percent (0 = fit)
    void setZoomPercent(double percent);
    /// for previews and tests: select a 4-Up pane (1..3)
    void selectPane(int pane);
    /// for previews and tests: true while any view is still optimizing
    bool isBusy() const;

Q_SIGNALS:
    /// "Learn More" in the tip bar
    void learnMoreRequested();

protected:
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

private Q_SLOTS:
    void slotSettingsEdited();
    void slotFormatChanged();
    void slotPresetChosen(int index);
    void slotOptimizeNow();
    void slotTabChanged(int tab);
    void slotPaneSelected(int pane);
    void slotHover(int pane, const QPoint &imagePos);
    void slotSampled(const QColor &color);
    void slotZoomEdited();
    void slotSizeEdited(int which);
    void slotSave();
    void slotDone();
    void slotPreviewInBrowser();
    void slotAnimationStep(int how);
    void slotPlayTick();

private:
    void buildUi();
    QWidget *buildToolColumn();
    QWidget *buildTipBar();
    QWidget *buildSettingsPanel();
    QWidget *buildBottomBar();

    void showSettings(const IsSfw::Settings &s);
    IsSfw::Settings readSettings() const;
    void updateVisibility();
    void updatePresetLabel();
    void updatePaneInfo(int pane);
    void updateColorTable();
    void updateAnimationControls();
    void updateZoomBox();
    void startOptimize(int pane);
    void startResize();
    void repopulateViews();
    void optimizeToFileSize();
    void saveSettingsAs();
    void deleteSettings();
    void editColorTable(int action);
    void colorTableMenu(QMenu *menu);
    QColor pickColor(const QColor &start, const QString &title);
    IsSfw::Result resultFor(int pane) const;
    QVector<IsSfw::Frame> currentFrames() const;

    Source m_source;
    ColorPicker m_colorPicker;
    QVector<IsSfw::Frame> m_frames;        ///< at the output size
    QSize m_outputSize;
    int m_resample {IsSfw::Bicubic};
    bool m_framesSrgb {true};
    int m_resizeGeneration {0};
    QFutureWatcher<QVector<IsSfw::Frame>> *m_resizeWatcher {nullptr};

    // panes 1..3 are optimized views; 0 is the original
    IsSfw::Settings m_paneSettings[4];
    IsSfw::Result m_paneResults[4];
    int m_paneGeneration[4] {0, 0, 0, 0};
    QFutureWatcher<IsSfw::Result> *m_watchers[4] {nullptr, nullptr, nullptr, nullptr};
    bool m_paneDirty[4] {false, false, false, false};
    int m_currentPane {1};

    QMap<QString, QString> m_userPresets;
    int m_loops {0};
    double m_kbps {256};
    QString m_browser;
    QString m_directory;
    QString m_savedFile;
    int m_frameIndex {0};
    bool m_updatingUi {false};
    bool m_browserDither {false};

    // left / centre
    QButtonGroup *m_tools {nullptr};
    QToolButton *m_eyedropperSwatch {nullptr};
    QToolButton *m_sliceToggle {nullptr};
    QTabBar *m_tabs {nullptr};
    IsSfwView *m_view {nullptr};
    QToolButton *m_zoomOut {nullptr};
    QToolButton *m_zoomIn {nullptr};
    QComboBox *m_zoomBox {nullptr};
    QLabel *m_readout[6] {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr};

    // right
    QComboBox *m_preset {nullptr};
    QComboBox *m_format {nullptr};
    QComboBox *m_reduction {nullptr};
    QComboBox *m_colors {nullptr};
    QComboBox *m_dither {nullptr};
    IsSfwPercentField *m_ditherAmount {nullptr};
    QCheckBox *m_transparency {nullptr};
    IsSfwSwatchField *m_matte {nullptr};
    QComboBox *m_transDither {nullptr};
    IsSfwPercentField *m_transAmount {nullptr};
    QCheckBox *m_interlaced {nullptr};
    IsSfwPercentField *m_webSnap {nullptr};
    IsSfwPercentField *m_lossy {nullptr};
    QComboBox *m_jpegLevel {nullptr};
    IsSfwPercentField *m_quality {nullptr};
    QCheckBox *m_progressive {nullptr};
    IsSfwPercentField *m_blur {nullptr};
    QCheckBox *m_optimized {nullptr};
    QCheckBox *m_embedProfile {nullptr};
    QLabel *m_labels[10] {};
    QCheckBox *m_srgb {nullptr};
    QComboBox *m_previewMode {nullptr};
    QComboBox *m_metadata {nullptr};
    IsSfwColorTable *m_table {nullptr};
    QLabel *m_tableCount {nullptr};
    QToolButton *m_tableButtons[5] {};
    QLineEdit *m_width {nullptr};
    QLineEdit *m_height {nullptr};
    QToolButton *m_linkSize {nullptr};
    QLineEdit *m_percent {nullptr};
    QComboBox *m_resampleBox {nullptr};
    QComboBox *m_looping {nullptr};
    QLabel *m_frameLabel {nullptr};
    QToolButton *m_animButtons[5] {};
    QLabel *m_loopingLabel {nullptr};

    QTimer *m_optimizeTimer {nullptr};
    QTimer *m_playTimer {nullptr};
    std::function<void()> m_repaintSwatch;
};

#endif
