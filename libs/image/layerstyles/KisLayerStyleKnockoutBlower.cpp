/*
 *  SPDX-FileCopyrightText: 2019 Dmitry Kazakov <dimula73@gmail.com>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisLayerStyleKnockoutBlower.h"

#include "kis_painter.h"
#include "KoCompositeOpRegistry.h"
#include "kis_default_bounds.h"
#include "KisImageResolutionProxy.h"


KisLayerStyleKnockoutBlower::KisLayerStyleKnockoutBlower()
{
}

KisLayerStyleKnockoutBlower::KisLayerStyleKnockoutBlower(const KisLayerStyleKnockoutBlower &rhs)
    : m_knockoutSelection(rhs.m_knockoutSelection ? new KisSelection(*rhs.m_knockoutSelection) : nullptr)
{
}

KisSelectionSP KisLayerStyleKnockoutBlower::knockoutSelectionLazy()
{
    {
        QReadLocker l(&m_lock);
        if (m_knockoutSelection) {
            return m_knockoutSelection;
        }
    }

    {
        QWriteLocker l(&m_lock);
        if (m_knockoutSelection) {
            return m_knockoutSelection;
        } else {
            m_knockoutSelection = new KisSelection(new KisSelectionEmptyBounds(),
                                                   KisImageResolutionProxy::identity());
            return m_knockoutSelection;
        }
    }
}

KisSelectionSP KisLayerStyleKnockoutBlower::knockoutSelectionLazy(KisDefaultBoundsBaseSP bounds)
{
    if (!bounds) return knockoutSelectionLazy();

    {
        QReadLocker l(&m_lock);
        if (m_knockoutSelection &&
            m_knockoutSelection->pixelSelection()->defaultBounds() == bounds) {
            return m_knockoutSelection;
        }
    }

    QWriteLocker l(&m_lock);
    if (!m_knockoutSelection) {
        m_knockoutSelection = new KisSelection(bounds, KisImageResolutionProxy::identity());
    } else if (m_knockoutSelection->pixelSelection()->defaultBounds() != bounds) {
        // made before (or copied from a selection made) without the bounds;
        // other jobs may still read the old one, so swap in a copy
        KisSelectionSP copy = new KisSelection(*m_knockoutSelection);
        copy->setDefaultBounds(bounds);
        m_knockoutSelection = copy;
    }
    return m_knockoutSelection;
}

KisPaintDeviceSP KisLayerStyleKnockoutBlower::knockoutDevice() const
{
    QReadLocker l(&m_lock);
    return m_knockoutSelection ? KisPaintDeviceSP(m_knockoutSelection->pixelSelection()) : KisPaintDeviceSP();
}

void KisLayerStyleKnockoutBlower::setKnockoutSelection(KisSelectionSP selection)
{
    QWriteLocker l(&m_lock);
    m_knockoutSelection = selection;
}

void KisLayerStyleKnockoutBlower::resetKnockoutSelection()
{
    QWriteLocker l(&m_lock);
    m_knockoutSelection = 0;
}

void KisLayerStyleKnockoutBlower::assignCopyOf(const KisLayerStyleKnockoutBlower &rhs)
{
    if (&rhs == this) return;

    KisSelectionSP copy;
    {
        QReadLocker l(&rhs.m_lock);
        if (rhs.m_knockoutSelection) {
            copy = new KisSelection(*rhs.m_knockoutSelection);
        }
    }

    QWriteLocker l(&m_lock);
    m_knockoutSelection = copy;
}

void KisLayerStyleKnockoutBlower::translate(const QPoint &offset)
{
    QWriteLocker l(&m_lock);
    if (m_knockoutSelection) {
        m_knockoutSelection->setX(m_knockoutSelection->x() + offset.x());
        m_knockoutSelection->setY(m_knockoutSelection->y() + offset.y());
    }
}

void KisLayerStyleKnockoutBlower::apply(KisPainter *painter, KisPaintDeviceSP mergedStyle, const QRect &rect) const
{
    QReadLocker l(&m_lock);

    KIS_SAFE_ASSERT_RECOVER_NOOP(m_knockoutSelection);

    painter->setOpacityToUnit();
    painter->setChannelFlags(QBitArray());
    painter->setCompositeOpId(COMPOSITE_COPY);
    painter->setSelection(m_knockoutSelection);
    painter->bitBlt(rect.topLeft(), mergedStyle, rect);
    painter->setSelection(0);
}

bool KisLayerStyleKnockoutBlower::isEmpty() const
{
    QReadLocker l(&m_lock);
    return !m_knockoutSelection;
}
