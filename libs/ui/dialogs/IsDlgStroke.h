/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef IS_DLG_STROKE_H
#define IS_DLG_STROKE_H

class KisViewManager;

/**
 * Photoshop's Edit > Stroke... for pixel layers:
 *
 *   Stroke:   Width [1 px]  Color [swatch]
 *   Location: o Inside  o Center  o Outside
 *   Blending: Mode, Opacity %, Preserve Transparency
 *
 * The stroke is built from the selection's own pixels (grown and/or
 * shrunk by the width, with round corners), then painted with the same
 * fill code as Edit > Fill, so Mode, Opacity and Preserve Transparency
 * behave the same.
 */
namespace IsDlgStroke
{
//! false when this isn't a case for the PS dialog (no selection, or the
//! layer isn't a pixel layer); the caller falls back to Krita's dialog
bool run(KisViewManager *view);
}

#endif
