/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef IS_RAW_DEVELOP_FILTER_H
#define IS_RAW_DEVELOP_FILTER_H

#include "IsPsFilters.h"

/**
 * Filter > Raw Develop Filter... (Shift+Ctrl+A), our Camera Raw filter.
 *
 * It opens the workspace window (IsRawDevelopDialog, libs/ui) instead of
 * the usual filter dialog, and applies the finished settings: the whole layer is analysed once (the same analysis
 * the window's preview used) and the area is rendered with IsDevelopEngine.
 */
class IsRawDevelopFilter : public IsPlaneFilter
{
public:
    IsRawDevelopFilter();
    static KoID id() { return KoID("is_raw_develop", i18n("Raw Develop Filter")); }

    KisFilterConfigurationSP defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const override;
    bool hasWorkspace() const override { return true; }
    KisFilterConfigurationSP execWorkspace(WorkspaceContext &context) const override;

protected:
    int border(const KisFilterConfigurationSP) const override { return 0; }
    QRect inputRect(const QRect &applyRect, const QRect &canvas, const KisFilterConfigurationSP config, int lod) const override;
    void run(const Planes &in, Planes &out, int border, const KisFilterConfigurationSP config) const override;
};

#endif
