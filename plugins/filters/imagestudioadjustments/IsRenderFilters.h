/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef IS_RENDER_FILTERS_H
#define IS_RENDER_FILTERS_H

#include "IsPsFilters.h"

/**
 * Filter wave G, part 2: Filter > Render > Flame, Picture Frame, Tree.
 *
 * Each draws seeded vector art over the layer. The scene is built from the
 * settings and the canvas size alone, so every tile (and the level-of-detail
 * preview) draws the same picture clipped to its own area.
 *
 * Flame follows a path drawn in its dialog (PS takes the selected work
 * path; ImageStudio paths are not reachable from filters yet).
 */
class IsRenderFilter : public IsPlaneFilter
{
public:
    enum Kind { Flame, PictureFrame, Tree };
    explicit IsRenderFilter(Kind kind);
    static KoID idFor(Kind kind);
    static QList<Kind> all();

    KisFilterConfigurationSP defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const override;
    KisConfigWidget *createConfigurationWidget(QWidget *parent, const KisPaintDeviceSP dev, bool useForMasks) const override;
    bool supportsLevelOfDetail(const KisFilterConfigurationSP, int) const override { return true; }

protected:
    int border(const KisFilterConfigurationSP) const override { return 0; }
    void run(const Planes &in, Planes &out, int border, const KisFilterConfigurationSP config) const override;

private:
    Kind m_kind;
};

#endif
