/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef KIS_PS_PREFERENCES_PAGES_H
#define KIS_PS_PREFERENCES_PAGES_H

#include <QDialog>
#include <QPointer>
#include <QString>
#include <QWidget>

#include "kritaui_export.h"

class QBoxLayout;
class QCheckBox;
class QComboBox;
class QGroupBox;
class QLabel;
class QLayout;
class QPushButton;
class QSlider;
class QSpinBox;
class QTableWidget;
class QVBoxLayout;
class KisColorButton;
class GeneralTab;
class PerformanceTab;
class DisplaySettingsTab;
class ColorSettingsTab;

/**
 * Building blocks for ImageStudio's Photoshop-style Preferences dialog.
 *
 * The dialog keeps Krita's settings widgets (GeneralTab, DisplaySettingsTab,
 * PerformanceTab, ...) as the single source of truth for loading and saving:
 * their widgets are moved onto pages laid out like Photoshop's, or stay hidden
 * and are driven by the new Photoshop-style controls. Settings that are not
 * built yet are shown greyed out, never hidden, so the page layout stays fixed.
 */
namespace KisPsPrefs
{
/// A page body: a frameless scroll area whose content gets a vertical layout.
QWidget *createPage(QVBoxLayout **layout);

/// A group box with Photoshop's look. With ownSetting = true a small
/// "ImageStudio" tag marks settings Photoshop does not have.
QGroupBox *group(const QString &title, bool ownSetting = false, QVBoxLayout **layout = nullptr);

/// A greyed-out control for a Photoshop setting that is not built yet.
QCheckBox *plannedCheck(const QString &text);
QComboBox *plannedCombo(const QStringList &items);

/// "Label:  widget" row, label right-aligned to a fixed width like Photoshop.
QLayout *row(const QString &label, QWidget *field, int labelWidth = 170, QWidget *extra = nullptr);

/// Move an existing Krita settings widget into a new layout, keeping it
/// hidden if Krita hid it.
void adopt(QWidget *widget, QBoxLayout *into);

/// The small blue "ImageStudio" tag.
QLabel *ownTag();

/// Info icon + text, like Photoshop's (i) notes.
QWidget *infoNote(const QString &text);

/// Text shown in the page's Description box when the pointer is over a widget.
void setDescription(QWidget *widget, const QString &title, const QString &text);
}

/**
 * Preferences > Performance, laid out like Photoshop: Memory Usage, Graphics
 * Processor Settings, History & Cache (with the three cache presets),
 * Multithreaded Compositing and a Description box.
 *
 * Memory, threads and the Instant Preview overrides are stored by
 * PerformanceTab; history states by GeneralTab; the GPU switch by
 * DisplaySettingsTab. Cache Levels, Cache Tile Size and Instant Preview are
 * stored here.
 */
class KisPsPerformancePage : public QWidget
{
    Q_OBJECT
public:
    KisPsPerformancePage(PerformanceTab *performance, DisplaySettingsTab *display, GeneralTab *general, QWidget *parent = nullptr);

    void load(bool requestDefault);
    void save();

    /// The Advanced Graphics Processor Settings dialog (owned by this page).
    QDialog *advancedDialog() const;

    static int tileSizeForIndex(int index);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private Q_SLOTS:
    void slotMemoryPercentChanged();
    void slotMemorySliderMoved(int value);
    void slotMemoryMbEdited(int value);
    void slotApplyPreset(int preset);
    void slotTileSizeChanged();
    void slotMultithreadedToggled(bool on);
    void slotThreadsChanged(int value);

private:
    void updateMemoryWidgets();
    void updateCacheLevelChoices();
    void buildAdvancedDialog();

    PerformanceTab *m_performance;
    DisplaySettingsTab *m_display;
    GeneralTab *m_general;

    QSpinBox *m_memoryMb {nullptr};
    QLabel *m_memoryPercent {nullptr};
    QSlider *m_memorySlider {nullptr};
    QCheckBox *m_useGpu {nullptr};
    QComboBox *m_cacheLevels {nullptr};
    QComboBox *m_tileSize {nullptr};
    QCheckBox *m_instantPreview {nullptr};
    QCheckBox *m_multithreaded {nullptr};
    QLabel *m_descriptionTitle {nullptr};
    QLabel *m_descriptionText {nullptr};
    QDialog *m_advanced {nullptr};
    bool m_updating {false};
};

/**
 * Preferences > Scratch Disks: Photoshop's drive table. ImageStudio uses one
 * scratch drive for now, so the Active boxes act as a choice of one. Stored
 * through PerformanceTab's swap file location and size limit.
 */
class KisPsScratchDisksPage : public QWidget
{
    Q_OBJECT
public:
    KisPsScratchDisksPage(PerformanceTab *performance, QWidget *parent = nullptr);

    void load(bool requestDefault);
    /// Writes the chosen drive into PerformanceTab's swap location field;
    /// PerformanceTab::save() stores it.
    void save();

    /// The folder ImageStudio uses on a drive: the default temp folder on
    /// the startup drive, "<drive>/ImageStudio Scratch" on other drives.
    static QString scratchFolderForDrive(const QString &root, bool startupDrive);

private Q_SLOTS:
    void slotItemChanged();
    void slotMove(int delta);

private:
    void fillDrives(const QString &currentFolder);
    int activeRow() const;

    PerformanceTab *m_performance;
    QTableWidget *m_table {nullptr};
    bool m_filling {false};
    QString m_customFolder;
};

/**
 * Preferences > Transparency & Gamut. Checkerboard settings are stored by
 * DisplaySettingsTab; the gamut warning color in the default soft-proofing
 * settings.
 */
class KisPsTransparencyPage : public QWidget
{
    Q_OBJECT
public:
    KisPsTransparencyPage(DisplaySettingsTab *display, QWidget *parent = nullptr);

    void load(bool requestDefault);
    void save();

private Q_SLOTS:
    void slotGridSizeChanged(int index);
    void slotGridColorsChanged(int index);
    void slotSwatchesChanged();

private:
    void syncFromDisplay();

    DisplaySettingsTab *m_display;
    QComboBox *m_gridSize {nullptr};
    QComboBox *m_gridColors {nullptr};
    QLabel *m_preview {nullptr};
    KisColorButton *m_gamutColor {nullptr};
    bool m_updating {false};
};

/**
 * Edit > Color Settings... (Shift+Ctrl+K), as in Photoshop: Krita's Color
 * Management settings in their own dialog instead of a Preferences page.
 */
class KRITAUI_EXPORT KisDlgColorSettings : public QDialog
{
    Q_OBJECT
public:
    explicit KisDlgColorSettings(QWidget *parent = nullptr);
    ~KisDlgColorSettings() override;

private Q_SLOTS:
    void slotAccepted();

private:
    ColorSettingsTab *m_colorSettings {nullptr};
};

#endif
