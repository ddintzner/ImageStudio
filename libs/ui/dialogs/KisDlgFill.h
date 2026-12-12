/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_DLG_FILL_H
#define KIS_DLG_FILL_H

#include <QDialog>

#include <KoColor.h>
#include <KoResource.h>

#include "kritaui_export.h"

class KisViewManager;
class KisCompositeOpComboBox;
class QCheckBox;
class QComboBox;
class QLabel;
class QSpinBox;
class QToolButton;
class KoColorSpace;

/**
 * Edit > Fill (Shift+F5, Shift+Backspace), laid out like the classic
 * desktop editor's Fill dialog: Contents (what to fill with), Blending
 * (Mode, Opacity, Preserve Transparency), OK/Cancel on the right.
 *
 * Fills the selection, or the whole layer when nothing is selected.
 * The last choices are remembered between uses.
 */
class KRITAUI_EXPORT KisDlgFill : public QDialog
{
    Q_OBJECT
public:
    enum Contents {
        ForegroundColor = 0,
        BackgroundColor,
        CustomColor,
        ContentAware,   // not available yet, shown greyed
        Pattern,
        History,        // not available yet, shown greyed
        Black,
        Gray50,
        White
    };

    struct Options {
        Contents contents {ForegroundColor};
        KoColor color;              // for CustomColor
        KoResourceSP pattern;       // for Pattern
        QString compositeOp;
        int opacity {100};          // percent
        bool preserveTransparency {false};
    };

    KisDlgFill(const KoColor &initialCustomColor, const KoColorSpace *layerSpace,
               const QImage &patternPreview, QWidget *parent = nullptr);

    Options options() const;

    /// Opens the dialog for @p view and fills on OK
    static void run(KisViewManager *view);

private:
    void contentsChanged();
    void choosePattern();
    void pickCustomColor();
    void saveSettings() const;
    void setPatternPreview(const QImage &image);

private:
    QComboBox *m_contents;
    QLabel *m_patternLabel;
    QToolButton *m_patternButton;
    KisCompositeOpComboBox *m_mode;
    QSpinBox *m_opacity;
    QCheckBox *m_preserve;
    KoColor m_customColor;
    KoResourceSP m_pattern;
    int m_lastContents {ForegroundColor};
};

#endif
