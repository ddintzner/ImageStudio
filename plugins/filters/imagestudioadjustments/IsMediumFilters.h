/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef IS_MEDIUM_FILTERS_H
#define IS_MEDIUM_FILTERS_H

#include "IsPsFilters.h"

/**
 * Filter wave D: the medium-size PS filters.
 *
 *   Pixelate: Crystallize, Pointillize     (one jittered-cell engine)
 *   Render:   Lens Flare, Lighting Effects (light picked on a thumbnail)
 *   Stylize:  Extrude
 *   Sharpen:  Smart Sharpen
 *   Noise:    Reduce Noise
 *   3D:       Generate Bump Map
 */
class IsMediumFilter : public IsPlaneFilter
{
public:
    enum Kind { Crystallize, Pointillize, LensFlare, LightingEffects, Extrude, SmartSharpen, ReduceNoise, BumpMap };
    explicit IsMediumFilter(Kind kind);
    static KoID idFor(Kind kind);
    static QList<Kind> all();

    KisFilterConfigurationSP defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const override;
    KisConfigWidget *createConfigurationWidget(QWidget *parent, const KisPaintDeviceSP dev, bool useForMasks) const override;
    bool supportsLevelOfDetail(const KisFilterConfigurationSP config, int lod) const override;

protected:
    int border(const KisFilterConfigurationSP config) const override;
    int borderAt(const KisFilterConfigurationSP config, int lod) const override;
    QRect inputRect(const QRect &applyRect, const QRect &canvas, const KisFilterConfigurationSP config, int lod) const override;
    void run(const Planes &in, Planes &out, int border, const KisFilterConfigurationSP config) const override;

private:
    void runCells(const Planes &in, Planes &out, const KisFilterConfigurationSP config) const;
    void runFlare(const Planes &in, Planes &out, const KisFilterConfigurationSP config) const;
    void runLighting(const Planes &in, Planes &out, int b, const KisFilterConfigurationSP config) const;
    void runExtrude(const Planes &in, Planes &out, const KisFilterConfigurationSP config) const;
    void runSmartSharpen(const Planes &in, Planes &out, int b, const KisFilterConfigurationSP config) const;
    void runReduceNoise(const Planes &in, Planes &out, int b, const KisFilterConfigurationSP config) const;
    void runBumpMap(const Planes &in, Planes &out, int b, const KisFilterConfigurationSP config) const;

    Kind m_kind;
};

#endif
