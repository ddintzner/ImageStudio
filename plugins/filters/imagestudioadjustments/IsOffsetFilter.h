/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef IS_OFFSET_FILTER_H
#define IS_OFFSET_FILTER_H

#include <klocalizedstring.h>
#include <filter/kis_filter.h>

/**
 * Photoshop's Filter > Other > Offset: moves the layer's pixels by
 * Horizontal / Vertical pixels inside the canvas, and fills what opens up
 * with transparency, the edge pixels, or the pixels that left on the other
 * side (Wrap Around).
 *
 * Config keys: horizontal, vertical (int pixels), undefined
 * (0 transparent, 1 repeat edge pixels, 2 wrap around), and the canvas
 * rect the dialog saw (wrap_x, wrap_y, wrap_w, wrap_h).
 */
class IsOffsetFilter : public KisFilter
{
public:
    IsOffsetFilter();

    static inline KoID id() {
        return KoID("is_offset", i18n("Offset"));
    }

    enum Undefined { Transparent = 0, RepeatEdge = 1, WrapAround = 2 };

    void processImpl(KisPaintDeviceSP device,
                     const QRect &applyRect,
                     const KisFilterConfigurationSP config,
                     KoUpdater *progressUpdater) const override;

    QRect neededRect(const QRect &rect, const KisFilterConfigurationSP config, int lod) const override;
    QRect changedRect(const QRect &rect, const KisFilterConfigurationSP config, int lod) const override;

    KisFilterConfigurationSP defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const override;
    KisConfigWidget *createConfigurationWidget(QWidget *parent, const KisPaintDeviceSP dev, bool useForMasks) const override;
};

#endif
