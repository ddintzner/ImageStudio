/*
 * SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_PASTEBOARD_MENU_H
#define KIS_PASTEBOARD_MENU_H

#include <QColor>
#include <QString>
#include <QStringList>

#include "kritaui_export.h"

class QMenu;
class QWidget;
class QComboBox;

/**
 * ImageStudio: the menu that opens on a right-click on the pasteboard (the
 * canvas area outside the image), as in the classic editor:
 *
 *   Hide Contextual Task Bar   (greyed: there is no task bar yet)
 *   ----
 *   Default / Black / Dark Gray / Medium Gray / Light Gray / Custom
 *   Select Custom Color...
 *
 * The choice is saved in the settings (KisConfig::pasteboardColorChoice) and
 * is the same setting as Preferences > Interface > Canvas Color.
 */
class KRITAUI_EXPORT KisPasteboardMenu
{
public:
    /// menu labels for KisConfig::pasteboardColorChoices(), same order
    static QStringList choiceLabels();

    /// Builds the menu; it deletes itself when closed.
    static QMenu *create(QWidget *parent);

    /// Saves the choice (and the custom colour when valid) and redraws all canvases.
    static void apply(const QString &choice, const QColor &customColor = QColor());

    /// Opens the colour picker for the Custom colour; true when one was picked.
    static bool selectCustomColor(QWidget *parent);
};

#endif
