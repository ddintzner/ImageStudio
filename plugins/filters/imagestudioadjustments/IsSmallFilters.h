/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef IS_SMALL_FILTERS_H
#define IS_SMALL_FILTERS_H

#include "IsPsFilters.h"

/**
 * Filter wave B: the small PS filters Krita has no match for.
 *
 *   Noise:    Despeckle
 *   Pixelate: Facet, Fragment, Mezzotint
 *   Render:   Clouds, Difference Clouds, Fibers
 *   Stylize:  Diffuse, Solarize, Tiles, Trace Contour, Wind
 *   Video:    De-Interlace, NTSC Colors
 *   Other:    Custom, HSB/HSL
 *
 * All are IsPlaneFilter tiles (one tile per core). Random ones hash the
 * absolute pixel position with a seed, so tiles join without seams and
 * the canvas preview matches the result.
 */

class IsSmallFilter : public IsPlaneFilter
{
public:
    enum Kind {
        Despeckle, Facet, Fragment, Mezzotint,
        Clouds, DifferenceClouds, Fibers,
        Diffuse, Solarize, Tiles, TraceContour, Wind,
        DeInterlace, NtscColors,
        Custom, HsbHsl
    };
    explicit IsSmallFilter(Kind kind);
    static KoID idFor(Kind kind);
    static QList<Kind> all();

    KisFilterConfigurationSP defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const override;
    KisConfigWidget *createConfigurationWidget(QWidget *parent, const KisPaintDeviceSP dev, bool useForMasks) const override;
    bool needsTransparentPixels(const KisFilterConfigurationSP config, const KoColorSpace *cs) const override;
    bool supportsLevelOfDetail(const KisFilterConfigurationSP config, int lod) const override;

protected:
    int border(const KisFilterConfigurationSP config) const override;
    QRect inputRect(const QRect &applyRect, const QRect &canvas, const KisFilterConfigurationSP config, int lod) const override;
    void run(const Planes &in, Planes &out, int border, const KisFilterConfigurationSP config) const override;

private:
    Kind m_kind;
};

#endif
