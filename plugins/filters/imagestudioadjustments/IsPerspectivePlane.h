/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef IS_PERSPECTIVE_PLANE_H
#define IS_PERSPECTIVE_PLANE_H

#include "IsPsFilters.h"

/**
 * Filter > Perspective Plane (Ctrl+Alt+V), ImageStudio's take on
 * Photoshop's Vanishing Point.
 *
 * Opens its own window (IsPerspectivePlaneWorkspace in the .cpp) with
 * PS's tools: Edit Plane (V), Create Plane (C), Marquee (M), Stamp (S),
 * Brush (B), Transform (T), Eyedropper (I), Measure (R), Hand (H),
 * Zoom (Z). Edits are made on a scaled copy in the window; OK hands the
 * recorded edits (IsPerspectiveEngine.h) to this filter, which replays
 * them on the layer at full size as one undo step. Planes and
 * measurements are kept with the document (.kra annotation).
 */
class IsPerspectivePlaneFilter : public IsPlaneFilter
{
public:
    IsPerspectivePlaneFilter();
    static KoID id();

    KisFilterConfigurationSP defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const override;
    bool hasWorkspace() const override { return true; }
    KisFilterConfigurationSP execWorkspace(WorkspaceContext &context) const override;

protected:
    int border(const KisFilterConfigurationSP) const override { return 0; }
    //! edits read and write anywhere on the image
    int borderAt(const KisFilterConfigurationSP, int) const override { return 16384; }
    QRect inputRect(const QRect &applyRect, const QRect &canvas, const KisFilterConfigurationSP config, int lod) const override;
    void run(const Planes &in, Planes &out, int border, const KisFilterConfigurationSP config) const override;
};

#endif
