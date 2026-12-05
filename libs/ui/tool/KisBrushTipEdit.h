/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef KIS_BRUSH_TIP_EDIT_H
#define KIS_BRUSH_TIP_EDIT_H

#include <QString>

#include "kritaui_export.h"
#include <kis_types.h>

/**
 * Small edits of a brush's tip that the classic editor makes from the
 * keyboard and the canvas (Shift+[ and Shift+], Alt+right-drag), outside the
 * Brush Settings panel. They work on the preset's own "brush_definition", so
 * the Brush Settings panel and the brush picker pick the change up from the
 * preset as with any other edit.
 *
 * Hardness only exists for round ("computed") tips, as in the classic
 * editor: a tip made from an image has no hardness.
 */
namespace KisBrushTipEdit
{
/// hardness of a round tip, 0..1, or -1 when the tip has none
KRITAUI_EXPORT qreal hardness(KisPaintOpSettingsSP settings);

/// sets the hardness of a round tip; false when the tip has none
KRITAUI_EXPORT bool setHardness(KisPaintOpSettingsSP settings, qreal hardness);

/// the same, on a brush definition XML; returns an empty string when the
/// definition is not a round tip
KRITAUI_EXPORT QString withHardness(const QString &brushDefinition, qreal hardness);
KRITAUI_EXPORT qreal hardnessOf(const QString &brushDefinition);

/// next 25% step up or down from @p hardness (Shift+] and Shift+[)
KRITAUI_EXPORT qreal steppedHardness(qreal hardness, bool up);
}

#endif
