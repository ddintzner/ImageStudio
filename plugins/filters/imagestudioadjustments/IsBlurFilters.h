/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef IS_BLUR_FILTERS_H
#define IS_BLUR_FILTERS_H

#include "IsPsFilters.h"

/**
 * The PS blurs Krita has no match for: Average, Box Blur, Radial Blur,
 * Shape Blur, Smart Blur and Surface Blur (Filter > Blur).
 *
 * Speed notes (Dk: "make sure they are optimized"):
 *  - Box: sliding sums, constant time per pixel whatever the radius.
 *  - Shape: kernel split into row runs over prefix sums; big radii run on
 *    a reduced copy (the result is a wide blur, so detail is not lost).
 *  - Radial: 1-3 short passes of a few samples each instead of one long
 *    pass of hundreds of samples (Best = 512 samples' worth from 24).
 *  - Surface: constant-time column histograms (Perreault) above radius 6.
 *  - Smart: separable edge-aware pass, sparse taps on Low/Medium.
 *  - Average/Box/Shape/Radial run as one job split over all cores (no
 *    per-tile borders re-read); Smart/Surface use the normal tile jobs.
 *  - All radius-based ones take the low-resolution canvas preview path.
 */

class IsAverageFilter : public IsPlaneFilter
{
public:
    IsAverageFilter();
    static KoID id() { return KoID("is_average", i18n("Average")); }
    bool supportsLevelOfDetail(const KisFilterConfigurationSP, int) const override { return true; }

protected:
    int border(const KisFilterConfigurationSP) const override { return 0; }
    bool wantsSelectionMask() const override { return true; }
    void run(const Planes &in, Planes &out, int border, const KisFilterConfigurationSP config) const override;
};

class IsBoxBlurFilter : public IsPlaneFilter
{
public:
    IsBoxBlurFilter();
    static KoID id() { return KoID("is_box_blur", i18n("Box Blur")); }

    KisFilterConfigurationSP defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const override;
    KisConfigWidget *createConfigurationWidget(QWidget *parent, const KisPaintDeviceSP dev, bool useForMasks) const override;
    bool supportsLevelOfDetail(const KisFilterConfigurationSP, int) const override { return true; }
    bool supportsPartialPreview() const override { return true; }

protected:
    int border(const KisFilterConfigurationSP config) const override;
    int borderAt(const KisFilterConfigurationSP config, int lod) const override;
    void run(const Planes &in, Planes &out, int border, const KisFilterConfigurationSP config) const override;
};

class IsRadialBlurFilter : public IsPlaneFilter
{
public:
    IsRadialBlurFilter();
    static KoID id() { return KoID("is_radial_blur", i18n("Radial Blur")); }

    KisFilterConfigurationSP defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const override;
    KisConfigWidget *createConfigurationWidget(QWidget *parent, const KisPaintDeviceSP dev, bool useForMasks) const override;
    bool supportsLevelOfDetail(const KisFilterConfigurationSP, int) const override { return true; }

protected:
    int border(const KisFilterConfigurationSP) const override { return 0; }
    //! pixels can come from anywhere in the image
    int borderAt(const KisFilterConfigurationSP, int) const override { return 16384; }
    QRect inputRect(const QRect &applyRect, const QRect &canvas, const KisFilterConfigurationSP config, int lod) const override;
    void run(const Planes &in, Planes &out, int border, const KisFilterConfigurationSP config) const override;
};

class IsShapeBlurFilter : public IsPlaneFilter
{
public:
    IsShapeBlurFilter();
    static KoID id() { return KoID("is_shape_blur", i18n("Shape Blur")); }

    KisFilterConfigurationSP defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const override;
    KisConfigWidget *createConfigurationWidget(QWidget *parent, const KisPaintDeviceSP dev, bool useForMasks) const override;
    bool supportsLevelOfDetail(const KisFilterConfigurationSP, int) const override { return true; }
    bool supportsPartialPreview() const override { return true; }

protected:
    int border(const KisFilterConfigurationSP config) const override;
    int borderAt(const KisFilterConfigurationSP config, int lod) const override;
    void run(const Planes &in, Planes &out, int border, const KisFilterConfigurationSP config) const override;
};

class IsSmartBlurFilter : public IsPlaneFilter
{
public:
    IsSmartBlurFilter();
    static KoID id() { return KoID("is_smart_blur", i18n("Smart Blur")); }

    KisFilterConfigurationSP defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const override;
    KisConfigWidget *createConfigurationWidget(QWidget *parent, const KisPaintDeviceSP dev, bool useForMasks) const override;
    bool supportsLevelOfDetail(const KisFilterConfigurationSP, int) const override { return true; }

protected:
    int border(const KisFilterConfigurationSP config) const override;
    int borderAt(const KisFilterConfigurationSP config, int lod) const override;
    void run(const Planes &in, Planes &out, int border, const KisFilterConfigurationSP config) const override;
};

class IsSurfaceBlurFilter : public IsPlaneFilter
{
public:
    IsSurfaceBlurFilter();
    static KoID id() { return KoID("is_surface_blur", i18n("Surface Blur")); }

    KisFilterConfigurationSP defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const override;
    KisConfigWidget *createConfigurationWidget(QWidget *parent, const KisPaintDeviceSP dev, bool useForMasks) const override;
    bool supportsLevelOfDetail(const KisFilterConfigurationSP, int) const override { return true; }

protected:
    int border(const KisFilterConfigurationSP config) const override;
    int borderAt(const KisFilterConfigurationSP config, int lod) const override;
    void run(const Planes &in, Planes &out, int border, const KisFilterConfigurationSP config) const override;
};

#endif
