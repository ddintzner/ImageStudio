/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef KIS_IMAGESTUDIO_CURSORS_H
#define KIS_IMAGESTUDIO_CURSORS_H

#include <QColor>

#include "kritaui_export.h"

/**
 * The classic editor's cursor preferences (Preferences > Cursors), read by
 * the painting tools instead of Krita's cursor and outline styles.
 *
 * Painting cursors: Standard (the tool's icon), Precise (a crosshair),
 * Normal Brush Tip (the outline at the tip's half-opacity edge) or Full Size
 * Brush Tip (the whole area the tip touches), with Show Crosshair In Brush Tip
 * and Show Only Crosshair While Painting. Other cursors: Standard or Precise.
 * Caps Lock switches a painting cursor to Precise (and Precise back to the
 * brush tip) while it is on.
 */
namespace KisImageStudioCursors
{
enum PaintingCursor {
    Standard = 0,
    Precise,
    NormalBrushTip,
    FullSizeBrushTip
};

KRITAUI_EXPORT PaintingCursor paintingCursor();
KRITAUI_EXPORT void setPaintingCursor(PaintingCursor cursor);

KRITAUI_EXPORT bool crosshairInBrushTip();
KRITAUI_EXPORT void setCrosshairInBrushTip(bool on);

KRITAUI_EXPORT bool onlyCrosshairWhilePainting();
KRITAUI_EXPORT void setOnlyCrosshairWhilePainting(bool on);

KRITAUI_EXPORT bool otherCursorsPrecise();
KRITAUI_EXPORT void setOtherCursorsPrecise(bool on);

/// the color of the brush tip while Alt+right-drag sizes it
KRITAUI_EXPORT QColor brushPreviewColor();
KRITAUI_EXPORT void setBrushPreviewColor(const QColor &color);

/// Caps Lock is on (read from the system where it can be, else tracked from key presses)
KRITAUI_EXPORT bool capsLockOn();
/// called on every Caps Lock key press, for systems where the state can't be read
KRITAUI_EXPORT void capsLockPressed();

/// the painting cursor in use now: the preference with Caps Lock applied
KRITAUI_EXPORT PaintingCursor effectivePaintingCursor();
/// the same for other tools: true when they show the crosshair
KRITAUI_EXPORT bool effectiveOtherCursorsPrecise();
}

#endif
