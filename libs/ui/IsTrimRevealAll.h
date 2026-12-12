/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef IS_TRIM_REVEAL_ALL_H
#define IS_TRIM_REVEAL_ALL_H

class KisViewManager;

/**
 * Photoshop's Image > Trim... and Image > Reveal All.
 *
 * Trim: Based On Transparent Pixels / Top Left Pixel Color / Bottom Right
 * Pixel Color, Trim Away Top / Bottom / Left / Right; crops the canvas to
 * what differs (the cut pixels are dropped, as in PS).
 *
 * Reveal All: grows the canvas until every layer's pixels are inside it.
 */
namespace IsTrimRevealAll
{
void trim(KisViewManager *view);
void revealAll(KisViewManager *view);
}

#endif
