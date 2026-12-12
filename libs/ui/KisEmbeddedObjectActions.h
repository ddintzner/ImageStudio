/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_EMBEDDED_OBJECT_ACTIONS_H
#define KIS_EMBEDDED_OBJECT_ACTIONS_H

#include "kritaui_export.h"
#include "kis_types.h"

#include <QString>

class KisViewManager;
class KisEmbeddedObjectLayer;

/**
 * ImageStudio: Layer > Embedded Objects commands (the classic editor's
 * Layer > Smart Objects menu). Each command works on the active layer, or
 * for Convert on every selected layer.
 */
namespace KisEmbeddedObjectActions {

/// the active layer if it is an Embedded Object
KRITAUI_EXPORT KisEmbeddedObjectLayer *activeObject(KisViewManager *view);

/// whether Convert to Embedded Object can run on the current selection
KRITAUI_EXPORT bool canConvert(KisViewManager *view);

/// bundles the selected layers into one Embedded Object (one undo step)
KRITAUI_EXPORT void convertToEmbeddedObject(KisViewManager *view);

/// independent copy with its own contents, placed above the original
KRITAUI_EXPORT void newObjectViaCopy(KisViewManager *view);

/// opens the contents as their own document tab
KRITAUI_EXPORT void editContents(KisViewManager *view, KisNodeSP node = KisNodeSP());

/// writes the contents file somewhere else
KRITAUI_EXPORT void exportContents(KisViewManager *view);

/// swaps the contents of this object (and its shared copies) for another file
KRITAUI_EXPORT void replaceContents(KisViewManager *view);

/// unpacks the contents into a group at the object's place (one undo step)
KRITAUI_EXPORT void convertToLayers(KisViewManager *view);

/// turns the object into a normal pixel layer (one undo step)
KRITAUI_EXPORT void rasterize(KisViewManager *view);

/**
 * The classic "not directly editable" alert, shown when a painting tool is
 * used on an Embedded Object. \p toolName is e.g. "brush tool".
 * Returns true when \p node is an Embedded Object (and the alert was shown).
 */
KRITAUI_EXPORT bool warnNotDirectlyEditable(KisNodeSP node, const QString &toolName);
}

#endif
