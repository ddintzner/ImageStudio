/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KISPERFREPORT_H
#define KISPERFREPORT_H

#include "kritaui_export.h"

#include <QString>

class QWidget;

/**
 * ImageStudio: Help > Save Performance Report.
 *
 * Writes everything KisPerfRecorder holds to one JSON file (system, GPU and
 * renderer, Instant Preview and other speed settings, open documents with
 * their size and layer counts, per-operation totals, every recorded event)
 * plus a plain-text summary next to it that names the slowest moments.
 */
class KRITAUI_EXPORT KisPerfReport
{
public:
    /// The Help menu entry: asks to switch recording on, or asks where to save
    static void saveInteractive(QWidget *parent);

    /// Writes the report; the summary goes to "<name>-summary.txt" beside it
    static bool write(const QString &jsonPath, QString *summaryPath, QString *errorMessage);

    /// The plain-text summary on its own
    static QString summaryText();
};

#endif
