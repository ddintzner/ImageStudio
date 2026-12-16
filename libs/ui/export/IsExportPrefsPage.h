/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef IS_EXPORT_PREFS_PAGE_H
#define IS_EXPORT_PREFS_PAGE_H

#include <QWidget>

#include "kritaui_export.h"

class QCheckBox;
class QComboBox;
class QRadioButton;
class QSpinBox;
class QWidget;

/**
 * Preferences > Export > Quick Export: the format and options Quick Export
 * uses, and where its files go.
 */
class KRITAUI_EXPORT IsExportPrefsPage : public QWidget
{
public:
    explicit IsExportPrefsPage(QWidget *parent = nullptr);

    void load(bool defaults = false);
    void save();

private:
    void updateVisibility();

    QComboBox *m_format {nullptr};
    QCheckBox *m_transparency {nullptr};
    QCheckBox *m_smallerFile {nullptr};
    QWidget *m_qualityRow {nullptr};
    QSpinBox *m_quality {nullptr};
    QRadioButton *m_ask {nullptr};
    QRadioButton *m_assets {nullptr};
    QComboBox *m_metadata {nullptr};
    QCheckBox *m_srgb {nullptr};
};

#endif
