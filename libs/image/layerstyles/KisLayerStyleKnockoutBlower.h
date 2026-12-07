/*
 *  SPDX-FileCopyrightText: 2019 Dmitry Kazakov <dimula73@gmail.com>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KISLAYERSTYLEKNOCKOUTBLOWER_H
#define KISLAYERSTYLEKNOCKOUTBLOWER_H

#include "kis_selection.h"
#include <QReadWriteLock>

class KisPainter;


class KRITAIMAGE_EXPORT KisLayerStyleKnockoutBlower
{
public:
    KisLayerStyleKnockoutBlower();
    KisLayerStyleKnockoutBlower(const KisLayerStyleKnockoutBlower &rhs);

    KisSelectionSP knockoutSelectionLazy();

    /**
     * ImageStudio: the same, with the selection attached to \p bounds
     * (the source layer's default bounds). The selection then keeps
     * separate low-resolution data for Instant Preview passes, like every
     * other device of the effect. With the bounds-less selection a low-res
     * pass wrote half-size shapes into the full-res knockout, which the
     * effects cache then kept (Stroke pieces at the wrong place after
     * zooming).
     */
    KisSelectionSP knockoutSelectionLazy(KisDefaultBoundsBaseSP bounds);

    /// ImageStudio: the knockout's pixel device, if there is one (for LoD syncing)
    KisPaintDeviceSP knockoutDevice() const;

    void setKnockoutSelection(KisSelectionSP selection);
    void resetKnockoutSelection();

    /// ImageStudio: take a copy of \p rhs's knockout selection
    void assignCopyOf(const KisLayerStyleKnockoutBlower &rhs);

    /// ImageStudio: move the knockout selection by \p offset (the layer was moved)
    void translate(const QPoint &offset);


    void apply(KisPainter *painter, KisPaintDeviceSP mergedStyle, const QRect &rect) const;
    bool isEmpty() const;

private:
    mutable QReadWriteLock m_lock;
    KisSelectionSP m_knockoutSelection;
};

#endif // KISLAYERSTYLEKNOCKOUTBLOWER_H
