/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef IS_FILTER_GALLERY_H
#define IS_FILTER_GALLERY_H

#include "IsPsFilters.h"

/**
 * Filter wave F: Filter > Filter Gallery.
 *
 * As in PS: the 47 effects (IsGalleryEffects) in six folders with
 * thumbnails, the chosen effect's settings, and a stack of effect layers
 * applied bottom to top (new / delete / hide). The stack is stored in the
 * config as "stack" = "id:v1,v2,...:visible|..." (bottom first).
 */
class IsFilterGalleryFilter : public IsPlaneFilter
{
public:
    IsFilterGalleryFilter();
    static KoID id() { return KoID("is_filter_gallery", i18n("Filter Gallery")); }

    KisFilterConfigurationSP defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const override;
    KisConfigWidget *createConfigurationWidget(QWidget *parent, const KisPaintDeviceSP dev, bool useForMasks) const override;

protected:
    int border(const KisFilterConfigurationSP config) const override;
    void run(const Planes &in, Planes &out, int border, const KisFilterConfigurationSP config) const override;
};

#endif
