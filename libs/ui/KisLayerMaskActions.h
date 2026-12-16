/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_LAYER_MASK_ACTIONS_H
#define KIS_LAYER_MASK_ACTIONS_H

#include "kritaui_export.h"
#include "kis_types.h"
#include "KisSelectionTags.h"

#include <QColor>

class KisViewManager;

/**
 * ImageStudio: the layer mask commands of the classic editor, shared by the
 * mask thumbnail's right-click menu and Layer > Layer Mask. Each one works
 * on the layer that owns the mask (the active layer, or the layer of the
 * active mask).
 */
namespace KisLayerMaskActions {

/// the active layer, or the layer whose mask is active
KRITAUI_EXPORT KisNodeSP targetLayer(KisViewManager *view);

KRITAUI_EXPORT KisNodeSP maskOf(KisNodeSP layer);

KRITAUI_EXPORT bool isEnabled(KisNodeSP layer);
KRITAUI_EXPORT void toggleEnabled(KisViewManager *view, KisNodeSP layer);

KRITAUI_EXPORT void toggleLinked(KisViewManager *view, KisNodeSP layer);

KRITAUI_EXPORT void deleteMask(KisViewManager *view, KisNodeSP layer);

/// whether Apply can bake the mask into the layer (pixel layers only)
KRITAUI_EXPORT bool canApply(KisNodeSP layer);
/// multiplies the layer's pixels by the mask, then removes the mask
KRITAUI_EXPORT void applyMask(KisViewManager *view, KisNodeSP layer);

/// Add / Subtract / Intersect Mask With Selection
KRITAUI_EXPORT void maskToSelection(KisViewManager *view, KisNodeSP layer, SelectionAction action);

KRITAUI_EXPORT void selectAndMask(KisViewManager *view, KisNodeSP layer);

/// the overlay colour and opacity (0-100) used to view the mask over the image
KRITAUI_EXPORT QColor overlayColor(KisNodeSP mask);
KRITAUI_EXPORT int overlayOpacity(KisNodeSP mask);

/// Mask Options... (Layer Mask Display Options)
KRITAUI_EXPORT void maskOptions(KisViewManager *view, KisNodeSP layer);
}

#endif
