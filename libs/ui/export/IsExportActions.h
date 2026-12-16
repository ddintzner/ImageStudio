/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef IS_EXPORT_ACTIONS_H
#define IS_EXPORT_ACTIONS_H

#include <QString>
#include <kis_types.h>

#include "IsExportCore.h"
#include "kritaui_export.h"

class KisActionManager;
class KisViewManager;

/**
 * The classic editor's export commands:
 *
 *   File > Export > Quick Export as PNG   (is_quick_export, Shift+Ctrl+')
 *   File > Export > Export As...          (is_export_as, Alt+Shift+Ctrl+')
 *   File > Export > Export Preferences... (is_export_preferences)
 *   File > Export > Save for Web (Legacy)... (is_save_for_web, Alt+Shift+Ctrl+S)
 *   Layer > Quick Export as PNG / Export As... (is_layer_quick_export,
 *       is_layer_export_as: the selected layers, one file each)
 *   Layer > Copy CSS / Copy SVG           (is_copy_css, is_copy_svg)
 *
 * The Layers panel's menus reach the same actions.
 */
namespace IsExportActions
{
/// Creates the actions above for @p view (called from KisNodeManager::setup)
KRITAUI_EXPORT void setup(KisViewManager *view, KisActionManager *actionManager);

/// "Quick Export as PNG" with the format chosen in Preferences > Export
KRITAUI_EXPORT QString quickExportText();

/// Preferences > Export: what Quick Export uses
struct KRITAUI_EXPORT QuickExportPrefs {
    IsExport::Settings settings;   ///< format, transparency, smaller file, quality, metadata, sRGB
    bool assetsFolder {false};     ///< false = ask where to export each time
};
KRITAUI_EXPORT QuickExportPrefs quickExportPrefs();
KRITAUI_EXPORT void setQuickExportPrefs(const QuickExportPrefs &prefs);

KRITAUI_EXPORT void quickExport(KisViewManager *view, bool selectedLayers);
KRITAUI_EXPORT void exportAs(KisViewManager *view, bool selectedLayers);
KRITAUI_EXPORT void saveForWeb(KisViewManager *view);
KRITAUI_EXPORT void copyCss(KisViewManager *view);
KRITAUI_EXPORT void copySvg(KisViewManager *view);

/// The CSS Copy CSS writes for @p nodes (exposed for tests)
KRITAUI_EXPORT QString cssFor(KisImageSP image, const KisNodeList &nodes);
}

#endif
