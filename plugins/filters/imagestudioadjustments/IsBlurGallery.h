/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef IS_BLUR_GALLERY_H
#define IS_BLUR_GALLERY_H

#include "IsPsFilters.h"

/**
 * Filter wave E: Filter > Blur Gallery (Field Blur, Iris Blur, Tilt-Shift,
 * Path Blur, Spin Blur).
 *
 * Like PS, the five menu items open one gallery: each starts with its own
 * blur on, and the others can be switched on in the Blur Tools panel and
 * combined. Pins, ellipses, focus lines and paths are edited on a large
 * view of the layer; the canvas shows the result live. Effects (Light
 * Bokeh, Bokeh Color, Light Range) and Noise panels as in PS.
 *
 * Geometry is stored relative to the canvas (positions as 0..1 of width /
 * height, sizes as a fraction of the width) so the level-of-detail preview
 * and the full-size result match; blur sizes are in image pixels.
 * The engine is IsGalleryKernels.h.
 */
class IsBlurGalleryFilter : public IsPlaneFilter
{
public:
    enum Kind { Field, Iris, TiltShift, PathBlur, Spin };
    explicit IsBlurGalleryFilter(Kind kind);
    static KoID idFor(Kind kind);
    static QList<Kind> all();

    KisFilterConfigurationSP defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const override;
    KisConfigWidget *createConfigurationWidget(QWidget *parent, const KisPaintDeviceSP dev, bool useForMasks) const override;
    bool supportsLevelOfDetail(const KisFilterConfigurationSP, int) const override { return true; }

protected:
    int border(const KisFilterConfigurationSP) const override { return 0; }
    //! pixels can come from anywhere in the image
    int borderAt(const KisFilterConfigurationSP, int) const override { return 16384; }
    QRect inputRect(const QRect &applyRect, const QRect &canvas, const KisFilterConfigurationSP config, int lod) const override;
    void run(const Planes &in, Planes &out, int border, const KisFilterConfigurationSP config) const override;

private:
    Kind m_kind;
};

#endif
