/*
 * SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

#ifndef KO_TOOLBOX_LOOK_P_H
#define KO_TOOLBOX_LOOK_P_H

#include <QColor>
#include <QPalette>

/**
 * Toolbox shades, worked out from the theme's window color so they follow
 * theme changes. On the default dark theme (#474747 window) they give the
 * classic desktop editor's toolbar: a #535353 body, a #424242 title strip
 * and a #383838 box behind the active tool.
 */
namespace KoToolBoxLook
{
inline bool isDark(const QPalette &themePalette)
{
    return themePalette.color(QPalette::Window).lightness() < 128;
}

/// toolbox body, a little lighter than the panels around it
inline QColor base(const QPalette &themePalette)
{
    const QColor window = themePalette.color(QPalette::Window);
    return isDark(themePalette) ? window.lighter(117) : window;
}

/// title strip and grip bars
inline QColor header(const QPalette &themePalette)
{
    return themePalette.color(QPalette::Window).darker(108);
}

/// box behind the active tool and the line under the title strip
inline QColor active(const QPalette &themePalette)
{
    const QColor window = themePalette.color(QPalette::Window);
    return isDark(themePalette) ? window.darker(127) : window.darker(125);
}
}

#endif // KO_TOOLBOX_LOOK_P_H
