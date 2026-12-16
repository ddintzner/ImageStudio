/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef BRUSH_SETTINGS_PANEL_H
#define BRUSH_SETTINGS_PANEL_H

#include <functional>

#include <QImage>
#include <QList>
#include <QVariantMap>
#include <QVector>
#include <QWidget>

#include <KisBrushSettingsModel.h>

class QCheckBox;
class QLabel;
class QStackedWidget;
class QToolButton;
class QVBoxLayout;
class BrushTipGrid;

/**
 * The Brush Settings panel without its dock: the list of sections on the
 * left (each with its checkbox and lock), the page of the selected
 * section on the right, the stroke preview below.
 *
 * The panel edits a KisBrushSettingsModel map and reports every change
 * with modelEdited(); the dock writes it to the brush preset.
 */
class BrushSettingsPanel : public QWidget
{
    Q_OBJECT
public:
    using Section = KisBrushSettingsModel::Section;

    /// native size of a tip image, by the resource id the model keeps
    using TipSizeLookup = std::function<qreal(const QString &sampleId)>;
    /// a pattern swatch, by resource id
    using PatternImageLookup = std::function<QImage(const QString &patternId)>;

    BrushSettingsPanel(QWidget *parent = nullptr);
    ~BrushSettingsPanel() override;

    void setTipSizeLookup(const TipSizeLookup &lookup);
    void setPatternImageLookup(const PatternImageLookup &lookup);

    /// show @p model, without emitting modelEdited()
    void setModel(const QVariantMap &model);
    QVariantMap model() const;

    /// for brushes of other engines the panel shows @p reason instead
    void setAvailable(bool available, const QString &reason = QString());

    bool isSectionLocked(Section section) const;
    /// the panel menu's Reset All Locked Settings
    void unlockAllSections();

    /// where the stroke preview goes
    QVBoxLayout *previewLayout() const;

    /// the pattern picked in the Texture section
    void setPattern(const QString &patternId, const QString &name);

Q_SIGNALS:
    void modelEdited(const QVariantMap &model);
    void brushesButtonClicked();
    void newBrushRequested();
    void patternButtonClicked(QWidget *button);
    void smoothingToggled(bool enabled);

private:
    QWidget *createSectionList();
    QWidget *createTipShapePage();
    QWidget *createShapeDynamicsPage();
    QWidget *createScatteringPage();
    QWidget *createTexturePage();
    QWidget *createDualBrushPage();
    QWidget *createColorDynamicsPage();
    QWidget *createTransferPage();
    QWidget *createBrushPosePage();
    QWidget *createInfoPage(const QString &title, const QString &text);

    void selectSection(Section section);
    void refresh();

    /// change the model; @p section is switched on, as editing a page does
    void edit(Section section, const std::function<void(QVariantMap &)> &change);

    // bindings between controls and model paths ("szVr/jitter", "dualBrush/Brsh/Dmtr")
    QVariant value(const QString &path) const;
    static void setValue(QVariantMap &model, const QString &path, const QVariant &value);

    class BrushSettingsSlider *slider(Section section, const QString &label, const QString &path,
                                      int minimum, int maximum, const QString &suffix);
    QCheckBox *checkBox(Section section, const QString &label, const QString &path);
    class BrushSettingsControl *control(Section section, int choices, const QString &dynamicsPath);
    void addRefresh(const std::function<void()> &refresh);

    void pickTip(const QString &tipPath, const QVariantMap &tip);
    void useSampleSize(const QString &tipPath);

private:
    QVariantMap m_model;
    bool m_refreshing {false};

    QVector<QCheckBox*> m_sectionChecks;
    QVector<QToolButton*> m_sectionButtons;
    QVector<QToolButton*> m_sectionLocks;
    QVector<int> m_pageForSection;

    QStackedWidget *m_pages {nullptr};
    QStackedWidget *m_body {nullptr};
    QLabel *m_unavailableLabel {nullptr};
    QVBoxLayout *m_previewLayout {nullptr};
    BrushTipGrid *m_tipGrid {nullptr};
    BrushTipGrid *m_dualTipGrid {nullptr};
    QToolButton *m_patternButton {nullptr};

    QList<std::function<void()>> m_refreshers;

    TipSizeLookup m_tipSizeLookup;
    PatternImageLookup m_patternImageLookup;
};

#endif // BRUSH_SETTINGS_PANEL_H
