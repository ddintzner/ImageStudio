/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef IS_ADAPTIVE_WIDE_ANGLE_H
#define IS_ADAPTIVE_WIDE_ANGLE_H

#include "IsPsFilters.h"

/**
 * Filter > Adaptive Wide Angle (Alt+Shift+Ctrl+A), like PS.
 *
 * Opens its own window: Constraint (C), Polygon Constraint (Y), Move (M),
 * Hand (H), Zoom (Z); Correction (Fisheye, Perspective, Full Spherical,
 * Auto; Panorama needs stitching data and stays greyed), Scale, Focal
 * Length, Crop Factor; Preview / Show Constraints / Show Mesh; a detail
 * loupe; Load / Save Constraints. The math is IsWideAngleEngine.h; the
 * settings (with the constraints) are the filter configuration, so OK
 * renders the same mesh at full size and Ctrl+F repeats it.
 */
class IsAdaptiveWideAngleFilter : public IsPlaneFilter
{
public:
    IsAdaptiveWideAngleFilter();
    static KoID id();

    KisFilterConfigurationSP defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const override;
    bool hasWorkspace() const override { return true; }
    KisFilterConfigurationSP execWorkspace(WorkspaceContext &context) const override;

protected:
    int border(const KisFilterConfigurationSP) const override { return 0; }
    int borderAt(const KisFilterConfigurationSP, int) const override { return 16384; }
    QRect inputRect(const QRect &applyRect, const QRect &canvas, const KisFilterConfigurationSP config, int lod) const override;
    void run(const Planes &in, Planes &out, int border, const KisFilterConfigurationSP config) const override;
};

#endif
