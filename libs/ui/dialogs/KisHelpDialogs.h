/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_HELP_DIALOGS_H
#define KIS_HELP_DIALOGS_H

class QMenu;
class QWidget;

/**
 * ImageStudio: the windows behind the Photoshop-style Help menu that are
 * not in Krita: What's New, GPU Compatibility and About Plugins.
 */
namespace KisHelpDialogs
{
    /// Help > What's New...: the release notes bundled with this build.
    void showWhatsNew(QWidget *parent);

    /// Help > GPU Compatibility...: graphics processor, driver, backend and
    /// whether GPU canvas acceleration is on.
    void showGpuCompatibility(QWidget *parent);

    /// Help > About Plugins: fills @p menu with one item per installed
    /// Python plugin; each opens a small box about that plugin.
    void populateAboutPluginsMenu(QMenu *menu, QWidget *dialogParent);
}

#endif // KIS_HELP_DIALOGS_H
