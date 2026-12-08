/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef IS_DISTORT_FILTERS_H
#define IS_DISTORT_FILTERS_H

#include "IsPsFilters.h"

/**
 * Filter wave C: PS Filter > Distort on one warp engine.
 *
 * Every filter only says where each output pixel comes from; the engine
 * samples there (bicubic, premultiplied, all cores) and handles PS's
 * Undefined Areas (Wrap Around / Repeat Edge Pixels). Pinch, Spherize,
 * Twirl, ZigZag and Polar Coordinates work in the ellipse / rectangle of
 * the selection (or the image), like PS.
 */
class IsDistortFilter : public IsPlaneFilter
{
public:
    enum Kind { Displace, Pinch, Polar, Ripple, Shear, Spherize, Twirl, Wave, ZigZag };
    explicit IsDistortFilter(Kind kind);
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
