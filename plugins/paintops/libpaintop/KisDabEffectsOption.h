/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KISDABEFFECTSOPTION_H
#define KISDABEFFECTSOPTION_H

#include <QPoint>

#include <kis_types.h>

#include "kritapaintop_export.h"

class KisPropertiesConfiguration;

/**
 * Per-dab effects of the Brush Settings panel that change the shape of
 * the dab mask:
 *
 *  - Noise adds grain to the partially transparent parts of the tip.
 *    The grain is fixed to canvas pixels, so it does not average out
 *    when dabs overlap.
 *
 *  - Wet Edges makes the inside of the dab lighter and keeps its rim,
 *    so strokes look like watercolor. Strokes are painted in Wash mode
 *    when it is on, so the dabs don't build up inside the stroke.
 *
 * Both are off in presets that don't set them.
 */
struct PAINTOP_EXPORT KisDabEffectsOptionData
{
    bool noise {false};
    bool wetEdges {false};

    bool isEnabled() const { return noise || wetEdges; }

    bool read(const KisPropertiesConfiguration *setting);
    void write(KisPropertiesConfiguration *setting) const;

    bool operator==(const KisDabEffectsOptionData &rhs) const {
        return noise == rhs.noise && wetEdges == rhs.wetEdges;
    }
};

class PAINTOP_EXPORT KisDabEffectsOption
{
public:
    KisDabEffectsOption(const KisPropertiesConfiguration *setting);

    bool isEnabled() const { return m_data.isEnabled(); }

    /// @p dabTopLeft is the position of the dab on the canvas
    void apply(KisFixedPaintDeviceSP dab, const QPoint &dabTopLeft) const;

    /// the effects on a plain alpha plane, 0..1 per pixel (used by the tests)
    static void applyToAlpha(float *alpha, int width, int height,
                             const QPoint &topLeft, bool noise, bool wetEdges);

private:
    KisDabEffectsOptionData m_data;
};

#endif // KISDABEFFECTSOPTION_H
