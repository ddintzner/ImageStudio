/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef IS_LIQUIFY_H
#define IS_LIQUIFY_H

#include "IsPsFilters.h"

/**
 * Filter > Liquify (Shift+Ctrl+X), PS 2019's Liquify workspace.
 *
 * The filter opens its own window (IsLiquifyDialog: tool column, large
 * view, Properties panel) instead of the filter dialog. While brushing,
 * only the screen is redrawn, from downscaled copies of the layer; OK
 * stores the mesh (IsLiquifyField, compressed) in the configuration under
 * "mesh" and the filter stroke warps the real layer once, at full size
 * and bit depth, with bicubic sampling. Apply Filter Again re-uses the
 * mesh like PS.
 */
class IsLiquifyFilter : public IsPlaneFilter
{
public:
    IsLiquifyFilter();
    static KoID id() { return KoID("is_liquify", i18n("Liquify")); }

    KisFilterConfigurationSP defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const override;
    bool supportsLevelOfDetail(const KisFilterConfigurationSP, int) const override { return true; }
    bool hasWorkspace() const override { return true; }
    //! no window to set it up in a filter mask / filter layer
    bool configurationAllowedForMask(KisFilterConfigurationSP) const override { return false; }
    KisFilterConfigurationSP runWorkspace(QWidget *parent, const WorkspaceContext &context) const override;

protected:
    int border(const KisFilterConfigurationSP) const override { return 0; }
    int borderAt(const KisFilterConfigurationSP, int) const override { return 16384; }
    QRect inputRect(const QRect &applyRect, const QRect &canvas, const KisFilterConfigurationSP config, int lod) const override;
    void run(const Planes &in, Planes &out, int border, const KisFilterConfigurationSP config) const override;
};

#endif
