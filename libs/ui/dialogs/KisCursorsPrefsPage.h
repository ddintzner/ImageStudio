/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef KIS_CURSORS_PREFS_PAGE_H
#define KIS_CURSORS_PREFS_PAGE_H

#include <QWidget>

#include "kritaui_export.h"

class QButtonGroup;
class QCheckBox;
class QLabel;
class KisColorButton;

/**
 * Preferences > Cursors, laid out like the classic editor's page:
 * Painting Cursors (Standard, Precise, Normal Brush Tip, Full Size Brush Tip,
 * Show Crosshair In Brush Tip, Show Only Crosshair While Painting), Other
 * Cursors (Standard, Precise) and the Brush Preview color. A sample cursor
 * above each group follows the choice.
 */
class KRITAUI_EXPORT KisCursorsPrefsPage : public QWidget
{
    Q_OBJECT
public:
    explicit KisCursorsPrefsPage(QWidget *parent = nullptr);

    void load(bool defaults = false);
    void apply();

private:
    void updateSamples();

    QButtonGroup *m_painting {nullptr};
    QCheckBox *m_crosshairInTip {nullptr};
    QCheckBox *m_crosshairWhilePainting {nullptr};
    QButtonGroup *m_other {nullptr};
    KisColorButton *m_previewColor {nullptr};
    QLabel *m_paintingSample {nullptr};
    QLabel *m_otherSample {nullptr};
};

#endif
