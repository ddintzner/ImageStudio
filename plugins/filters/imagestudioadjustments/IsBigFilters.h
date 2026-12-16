/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef IS_BIG_FILTERS_H
#define IS_BIG_FILTERS_H

#include "IsPsFilters.h"

/**
 * Filter wave G, part 1: the larger PS dialogs that are still plain filters.
 *
 *   Stylize > Oil Paint      brush strokes along the image's flow + lighting
 *   Blur > Lens Blur         polygon iris, blade curvature, specular
 *                            highlights, depth from transparency, noise
 *   Lens Correction          PS Custom tab: distortion, chromatic aberration,
 *                            vignette, perspective, angle, scale, edge
 *   Sharpen > Shake Reduction  straight-line camera shake: direction found
 *                            from the image (or set), Richardson-Lucy
 *                            deconvolution on a rotated copy (running sums)
 */
class IsBigFilter : public IsPlaneFilter
{
public:
    enum Kind { OilPaint, LensBlur, LensCorrection, ShakeReduction };
    explicit IsBigFilter(Kind kind);
    static KoID idFor(Kind kind);
    static QList<Kind> all();

    KisFilterConfigurationSP defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const override;
    KisConfigWidget *createConfigurationWidget(QWidget *parent, const KisPaintDeviceSP dev, bool useForMasks) const override;
    bool supportsLevelOfDetail(const KisFilterConfigurationSP, int) const override { return true; }

protected:
    int border(const KisFilterConfigurationSP config) const override;
    int borderAt(const KisFilterConfigurationSP config, int lod) const override;
    QRect inputRect(const QRect &applyRect, const QRect &canvas, const KisFilterConfigurationSP config, int lod) const override;
    void run(const Planes &in, Planes &out, int border, const KisFilterConfigurationSP config) const override;

private:
    void runOilPaint(const Planes &in, Planes &out, const KisFilterConfigurationSP config) const;
    void runLensBlur(const Planes &in, Planes &out, const KisFilterConfigurationSP config) const;
    void runLensCorrection(const Planes &in, Planes &out, const KisFilterConfigurationSP config) const;
    void runShakeReduction(const Planes &in, Planes &out, const KisFilterConfigurationSP config) const;

    Kind m_kind;
};

#endif
