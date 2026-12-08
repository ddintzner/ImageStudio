/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef IS_ADD_NOISE_FILTER_H
#define IS_ADD_NOISE_FILTER_H

#include <klocalizedstring.h>
#include <filter/kis_filter.h>

/**
 * Photoshop's Add Noise: every pixel gets a random offset (not a random
 * colour, like Krita's Random Noise). Amount 0.1-400 %, Uniform or
 * Gaussian distribution, Monochromatic = same offset on every channel.
 *
 * Config keys: amount (percent), distribution (0 uniform, 1 gaussian),
 * monochromatic (bool), seed (int).
 */
class IsAddNoiseFilter : public KisFilter
{
public:
    IsAddNoiseFilter();

    static inline KoID id() {
        return KoID("is_add_noise", i18n("Add Noise"));
    }

    void processImpl(KisPaintDeviceSP device,
                     const QRect &applyRect,
                     const KisFilterConfigurationSP config,
                     KoUpdater *progressUpdater) const override;

    KisFilterConfigurationSP defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const override;
    KisConfigWidget *createConfigurationWidget(QWidget *parent, const KisPaintDeviceSP dev, bool useForMasks) const override;
};

#endif
