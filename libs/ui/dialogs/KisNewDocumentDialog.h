/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_NEW_DOCUMENT_DIALOG_H
#define KIS_NEW_DOCUMENT_DIALOG_H

#include <QDialog>
#include <QColor>
#include <QList>
#include <QString>
#include <QStringList>

#include <functional>

#include "kritaui_export.h"

class QButtonGroup;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QTabBar;
class QToolButton;
class QWidget;
class KisDocument;

/**
 * ImageStudio's File > New dialog, laid out like the classic desktop editor:
 * a row of preset categories on top, a grid of blank document presets, and
 * a "Preset Details" column on the right with name, size, orientation,
 * resolution, color mode, background contents and advanced options.
 *
 * The dialog itself is plain Qt. createDocument() (in
 * KisNewDocumentDialog_create.cpp) turns the chosen settings into a Krita
 * document, so the layout can be previewed without the rest of the app.
 */
class KRITAUI_EXPORT KisNewDocumentDialog : public QDialog
{
    Q_OBJECT
public:
    enum Unit { Pixels, Inches, Centimeters, Millimeters, Points, Picas };
    enum ResolutionUnit { PixelsPerInch, PixelsPerCentimeter };
    enum ColorMode { Grayscale, RGBColor, CMYKColor, LabColor };
    enum BitDepth { Depth8, Depth16, Depth32 };
    enum Background { White, Black, BackgroundColor, Transparent, Custom };

    struct Preset {
        QString name;
        double width {0};
        double height {0};
        Unit unit {Pixels};
        double resolution {72};
        ColorMode mode {RGBColor};
        BitDepth depth {Depth8};
        Background background {White};
    };

    /// What the user chose; sizes already converted to pixels.
    struct Spec {
        QString name;
        int widthPx {0};
        int heightPx {0};
        double ppi {72};
        ColorMode mode {RGBColor};
        BitDepth depth {Depth8};
        QString profile;
        Background background {White};
        QColor backgroundColor {Qt::white};
    };

    explicit KisNewDocumentDialog(QWidget *parent = nullptr);
    ~KisNewDocumentDialog() override;

    /// Lists the color profiles for a mode and depth: (names, default name)
    using ProfileProvider = std::function<QPair<QStringList, QString>(ColorMode, BitDepth)>;
    void setProfileProvider(ProfileProvider provider);

    /// The color the "Background Color" choice uses (the toolbox background color)
    void setCurrentBackgroundColor(const QColor &color);

    /// Starting values, e.g. from the user's saved defaults.
    void setDefaults(const Preset &preset);

    Spec spec() const;

    static double toPixels(double value, Unit unit, double ppi);
    static double fromPixels(double px, Unit unit, double ppi);

    /// Builds the document for @p spec; null if the color space is missing.
    static KisDocument *createDocument(const Spec &spec);

Q_SIGNALS:
    /// The user asked for Krita's template and clipboard pages.
    void moreTemplatesRequested();

private Q_SLOTS:
    void slotCategoryChanged(int index);
    void slotPresetClicked(QListWidgetItem *item);
    void slotUnitChanged(int index);
    void slotResolutionUnitChanged(int index);
    void slotSizeEdited();
    void slotOrientationClicked(int id);
    void slotColorModeChanged();
    void slotBackgroundChanged(int index);
    void slotToggleAdvanced(bool open);
    void slotSavePreset();
    void slotCreate();

private:
    void buildUi();
    QList<Preset> presetsFor(int category) const;
    void fillPresetGrid();
    void applyPreset(const Preset &preset);
    void updateOrientationButtons();
    void updateProfiles();
    void updateSummary();
    double ppi() const;
    Preset currentAsPreset() const;
    void rememberRecent(const Preset &preset);
    QList<Preset> loadPresetList(const QString &key) const;
    void savePresetList(const QString &key, const QList<Preset> &presets) const;

    QTabBar *m_categories {nullptr};
    QLabel *m_gridTitle {nullptr};
    QListWidget *m_grid {nullptr};
    QLineEdit *m_name {nullptr};
    QDoubleSpinBox *m_width {nullptr};
    QDoubleSpinBox *m_height {nullptr};
    QComboBox *m_unit {nullptr};
    QButtonGroup *m_orientation {nullptr};
    QToolButton *m_portrait {nullptr};
    QToolButton *m_landscape {nullptr};
    QDoubleSpinBox *m_resolution {nullptr};
    QComboBox *m_resolutionUnit {nullptr};
    QComboBox *m_colorMode {nullptr};
    QComboBox *m_bitDepth {nullptr};
    QComboBox *m_background {nullptr};
    QToolButton *m_advancedToggle {nullptr};
    QWidget *m_advanced {nullptr};
    QComboBox *m_profile {nullptr};
    QComboBox *m_pixelAspect {nullptr};
    QLabel *m_summary {nullptr};

    QList<Preset> m_shownPresets;
    Unit m_currentUnit {Pixels};
    QColor m_toolboxBackground {Qt::white};
    QColor m_customBackground {Qt::white};
    ProfileProvider m_profileProvider;
    Preset m_defaults;
};

#endif
