/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef KIS_GUIDES_GRID_PREFS_PAGE_H
#define KIS_GUIDES_GRID_PREFS_PAGE_H

#include <QWidget>
#include <QColor>

#include "kritaui_export.h"

class QComboBox;
class QSpinBox;
class KisColorButton;

/**
 * Preferences > Guides & Grid, laid out like Photoshop's
 * "Guides, Grid & Slices" page: a Color preset menu with a custom swatch and a
 * Style menu for guides, a Color for smart guides, and Color, Style,
 * Gridline Every and Subdivisions for the grid. Guide and grid appearance is
 * an application preference; apply() pushes it to every open document.
 */
class KRITAUI_EXPORT KisGuidesGridPrefsPage : public QWidget
{
    Q_OBJECT
public:
    explicit KisGuidesGridPrefsPage(QWidget *parent = nullptr);

    void load(bool defaults = false);
    void apply();

    struct Preset {
        QString name;
        QColor color;
    };
    static QList<Preset> guidePresets();

private:
    struct ColorRow {
        QComboBox *preset {nullptr};
        KisColorButton *swatch {nullptr};
    };

    ColorRow makeColorRow(QWidget *parent);
    static void setRowColor(const ColorRow &row, const QColor &color);
    static QColor rowColor(const ColorRow &row);

    ColorRow m_guides;
    QComboBox *m_guidesStyle {nullptr};
    ColorRow m_smartGuides;
    ColorRow m_grid;
    QComboBox *m_gridStyle {nullptr};
    QSpinBox *m_gridEvery {nullptr};
    QSpinBox *m_gridSubdivisions {nullptr};
};

#endif
