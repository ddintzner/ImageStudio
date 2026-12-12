/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_SELECT_AND_MASK_H
#define KIS_SELECT_AND_MASK_H

#include "kritaui_export.h"
#include "kis_types.h"

class KisViewManager;

namespace KisSelectAndMask {
/// Select > Select and Mask (Ctrl+Alt+R): opens the workspace for the active
/// layer and its selection, then writes the result to the chosen output
KRITAUI_EXPORT void run(KisViewManager *view);

/// ImageStudio: Select and Mask on a layer mask (its right-click menu):
/// starts from the mask, and Output To: Layer Mask writes the result back
/// into that mask instead of adding a new one
KRITAUI_EXPORT void run(KisViewManager *view, KisNodeSP fromMask);
}

#endif
