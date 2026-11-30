/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef BRUSH_STROKE_RENDERER_H
#define BRUSH_STROKE_RENDERER_H

#include <QImage>
#include <QSize>

#include <kis_types.h>
#include <brushengine/kis_paintop_preset.h>

/**
 * Paints the thumbnails of the Brushes panel with the brush itself: a
 * wavy stroke, or a single dab for the tip. The result is white paint on
 * a transparent image, so the panel draws it on its own background.
 *
 * Painting runs on the calling thread and takes a few milliseconds;
 * the panel renders a few thumbnails per event loop pass.
 */
class BrushStrokeRenderer
{
public:
    BrushStrokeRenderer();
    ~BrushStrokeRenderer();

    /// a stroke across @p size (device pixels), thicker in the middle
    QImage renderStroke(KisPaintOpPresetSP preset, const QSize &size);

    /// one dab in the middle of @p size
    QImage renderTip(KisPaintOpPresetSP preset, const QSize &size);

    /// engines whose strokes can't be painted on an empty layer
    static bool canRender(KisPaintOpPresetSP preset);

    /// a plain grey stroke, for brushes that can't be painted
    static QImage fallbackStroke(const QSize &size);

private:
    enum Mode { Stroke, Tip };
    QImage render(KisPaintOpPresetSP preset, const QSize &size, Mode mode);

    KisImageSP m_image;
    KisPaintLayerSP m_layer;
};

#endif // BRUSH_STROKE_RENDERER_H
