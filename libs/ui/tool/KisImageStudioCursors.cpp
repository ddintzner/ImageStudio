/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "KisImageStudioCursors.h"

#include <kis_config.h>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace KisImageStudioCursors
{
namespace
{
const char *PaintingKey = "ImageStudioPaintingCursor";
const char *CrosshairInTipKey = "ImageStudioCrosshairInBrushTip";
const char *CrosshairWhilePaintingKey = "ImageStudioOnlyCrosshairWhilePainting";
const char *OtherPreciseKey = "ImageStudioOtherCursorsPrecise";
const char *PreviewColorKey = "ImageStudioBrushPreviewColor";

bool s_capsLockToggled = false;
}

PaintingCursor paintingCursor()
{
    const int value = KisConfig(true).readEntry<int>(PaintingKey, int(NormalBrushTip));
    return value >= Standard && value <= FullSizeBrushTip ? PaintingCursor(value) : NormalBrushTip;
}

void setPaintingCursor(PaintingCursor cursor)
{
    KisConfig(false).writeEntry<int>(PaintingKey, int(cursor));
}

bool crosshairInBrushTip()
{
    return KisConfig(true).readEntry<bool>(CrosshairInTipKey, false);
}

void setCrosshairInBrushTip(bool on)
{
    KisConfig(false).writeEntry<bool>(CrosshairInTipKey, on);
}

bool onlyCrosshairWhilePainting()
{
    return KisConfig(true).readEntry<bool>(CrosshairWhilePaintingKey, false);
}

void setOnlyCrosshairWhilePainting(bool on)
{
    KisConfig(false).writeEntry<bool>(CrosshairWhilePaintingKey, on);
}

bool otherCursorsPrecise()
{
    return KisConfig(true).readEntry<bool>(OtherPreciseKey, false);
}

void setOtherCursorsPrecise(bool on)
{
    KisConfig(false).writeEntry<bool>(OtherPreciseKey, on);
}

QColor brushPreviewColor()
{
    const QColor color(KisConfig(true).readEntry<QString>(PreviewColorKey, QStringLiteral("#ff0000")));
    return color.isValid() ? color : QColor(255, 0, 0);
}

void setBrushPreviewColor(const QColor &color)
{
    KisConfig(false).writeEntry<QString>(PreviewColorKey, color.name());
}

bool capsLockOn()
{
#ifdef Q_OS_WIN
    return (GetKeyState(VK_CAPITAL) & 0x0001) != 0;
#else
    return s_capsLockToggled;
#endif
}

void capsLockPressed()
{
    s_capsLockToggled = !s_capsLockToggled;
}

PaintingCursor effectivePaintingCursor()
{
    const PaintingCursor cursor = paintingCursor();
    if (!capsLockOn()) return cursor;
    // Caps Lock: brush tips and Standard become Precise; Precise shows the tip
    return cursor == Precise ? NormalBrushTip : Precise;
}

bool effectiveOtherCursorsPrecise()
{
    return otherCursorsPrecise() != capsLockOn();
}
}
