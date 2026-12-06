/*
 *  SPDX-FileCopyrightText: 2015 Dmitry Kazakov <dimula73@gmail.com>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "kis_layer_style_filter_projection_plane.h"

#include <KisPerfRecorder.h>
#include <QScopedPointer>
#include <QReadWriteLock>
#include <QMutex>
#include <QRegion>
#include "filter/kis_filter.h"
#include "filter/kis_filter_configuration.h"
#include "filter/kis_filter_registry.h"
#include "kis_layer_style_filter.h"
#include "kis_layer_style_filter_environment.h"
#include "kis_psd_layer_style.h"


#include "kis_painter.h"
#include "kis_multiple_projection.h"
#include "KisLayerStyleKnockoutBlower.h"


struct KisLayerStyleFilterProjectionPlane::Private
{
    Private(KisLayer *_sourceLayer)
        : sourceLayer(_sourceLayer),
          environment(new KisLayerStyleFilterEnvironment(_sourceLayer))
    {
        KIS_SAFE_ASSERT_RECOVER_NOOP(_sourceLayer);
    }

    Private(const Private &rhs, KisLayer *_sourceLayer, KisPSDLayerStyleSP clonedStyle)
        : sourceLayer(_sourceLayer),
          filter(rhs.filter ? rhs.filter->clone() : 0),
          style(clonedStyle),
          environment(new KisLayerStyleFilterEnvironment(_sourceLayer)),
          knockoutBlower(rhs.knockoutBlower),
          projection(rhs.projection)
    {
        KIS_SAFE_ASSERT_RECOVER_NOOP(_sourceLayer);

        /**
         * A duplicated layer starts with the same pixels (its device adopts
         * the content number of the source, see KisPaintDeviceData) and the
         * same style, so the copied effects stay valid.
         */
        QMutexLocker l(&rhs.cacheMutex);
        cacheValid = rhs.cacheValid;
        cacheContentSeq = rhs.cacheContentSeq;
        cacheOffset = rhs.cacheOffset;
        cacheRegion = rhs.cacheRegion;
    }


    KisLayer *sourceLayer;

    QScopedPointer<KisLayerStyleFilter> filter;
    KisPSDLayerStyleSP style;
    QScopedPointer<KisLayerStyleFilterEnvironment> environment;
    KisLayerStyleKnockoutBlower knockoutBlower;

    KisMultipleProjection projection;

    /**
     * ImageStudio: rendered effect cache.
     *
     * The effect is a function of the source layer's pixels and the style
     * only. The style never changes for one plane (a new style makes new
     * planes), so the result stays valid while the source pixels keep the
     * same content number. Showing a layer, moving it in the stack,
     * duplicating it or undoing those then only composite the stored
     * result, as in the classic editor. A move keeps the content number and
     * only shifts the stored result (for effects that move with the layer).
     *
     * cacheLock: read = rendering into the projection or applying it,
     * write = shifting the stored result. cacheMutex guards the fields.
     */
    mutable QReadWriteLock cacheLock;
    mutable QMutex cacheMutex;
    bool cacheValid = false;
    quint64 cacheGeneration = 0;
    quint64 cacheContentSeq = 0;
    QPoint cacheOffset;
    QRegion cacheRegion; // where the projection holds the current result
};

KisLayerStyleFilterProjectionPlane::
KisLayerStyleFilterProjectionPlane(KisLayer *sourceLayer)
    : m_d(new Private(sourceLayer))
{
}

KisLayerStyleFilterProjectionPlane::KisLayerStyleFilterProjectionPlane(const KisLayerStyleFilterProjectionPlane &rhs, KisLayer *sourceLayer, KisPSDLayerStyleSP clonedStyle)
    : m_d(new Private(*rhs.m_d, sourceLayer, clonedStyle))
{
}

KisLayerStyleFilterProjectionPlane::~KisLayerStyleFilterProjectionPlane()
{
}

void KisLayerStyleFilterProjectionPlane::setStyle(KisLayerStyleFilter *filter, KisPSDLayerStyleSP style)
{
    m_d->filter.reset(filter);
    m_d->style = style;
}

QRect KisLayerStyleFilterProjectionPlane::recalculate(const QRect& rect, KisNodeSP filthyNode, KisRenderPassFlags flags)
{
    Q_UNUSED(filthyNode);
    Q_UNUSED(flags);

    if (!m_d->sourceLayer || !m_d->filter) {
        warnKrita << "KisLayerStyleFilterProjectionPlane::recalculate(): [BUG] is not initialized";
        return QRect();
    }

    KisPaintDeviceSP src = m_d->sourceLayer->projection();

    auto render = [this, src] (const QRect &rc) {
        // ImageStudio: performance report (one layer style pass)
        QScopedPointer<KisPerfRecorder::Scope> perfScope;
        if (KisPerfRecorder::isEnabled()) {
            perfScope.reset(new KisPerfRecorder::Scope(
                KisPerfRecorder::LayerStyle, m_d->filter->id(),
                QString("%1 %2x%3").arg(m_d->sourceLayer->name()).arg(rc.width()).arg(rc.height())));
        }

        m_d->projection.clear(rc);
        m_d->filter->processDirectly(src,
                                     &m_d->projection,
                                     &m_d->knockoutBlower,
                                     rc,
                                     m_d->style,
                                     m_d->environment.data());
    };

    // Low-resolution passes (Instant Preview) use separate data: no caching
    if (!src || m_d->environment->currentLevelOfDetail() > 0) {
        QReadLocker readLocker(&m_d->cacheLock);
        render(rect);
        return rect;
    }

    /**
     * Jobs of one update never touch overlapping rects of a layer at the
     * same time (the updater keeps them apart), so rendering only needs to
     * be kept apart from shifting the stored result (cacheLock). The key
     * and the valid region are guarded by cacheMutex; a render that started
     * under an older key does not mark its rect valid.
     */
    while (true) {
        const quint64 contentSeq = src->contentSequenceNumber();
        const QPoint offset = src->offset();

        QReadLocker readLocker(&m_d->cacheLock);

        bool needsShift = false;
        quint64 generation = 0;
        QRect todo;

        {
            QMutexLocker l(&m_d->cacheMutex);

            const bool sameContent = m_d->cacheValid && m_d->cacheContentSeq == contentSeq;

            if (sameContent && m_d->cacheOffset != offset &&
                m_d->filter->isTranslationInvariant(m_d->style)) {

                needsShift = true;

            } else {
                if (!sameContent || m_d->cacheOffset != offset) {
                    // new pixels (or a move the effect can't follow): what
                    // is stored stays, but none of it counts as current
                    m_d->cacheValid = true;
                    m_d->cacheContentSeq = contentSeq;
                    m_d->cacheOffset = offset;
                    m_d->cacheRegion = QRegion();
                    m_d->cacheGeneration++;
                }

                generation = m_d->cacheGeneration;
                todo = (QRegion(rect) - m_d->cacheRegion).boundingRect();
            }
        }

        if (!needsShift) {
            if (!todo.isEmpty()) {
                render(todo);

                QMutexLocker l(&m_d->cacheMutex);
                if (m_d->cacheGeneration == generation) {
                    m_d->cacheRegion += todo;
                }
            } else if (KisPerfRecorder::isEnabled()) {
                KisPerfRecorder::Scope kept(KisPerfRecorder::LayerStyle,
                                            m_d->filter->id() + QStringLiteral(" (kept)"),
                                            QString("%1 %2x%3").arg(m_d->sourceLayer->name()).arg(rect.width()).arg(rect.height()));
            }
            return rect;
        }

        readLocker.unlock();

        // the layer was moved: move the stored result with it
        {
            QWriteLocker writeLocker(&m_d->cacheLock);
            QMutexLocker l(&m_d->cacheMutex);

            if (m_d->cacheValid &&
                m_d->cacheContentSeq == contentSeq &&
                m_d->cacheOffset != offset) {

                const QPoint delta = offset - m_d->cacheOffset;
                m_d->projection.translate(delta);
                m_d->knockoutBlower.translate(delta);
                m_d->cacheRegion.translate(delta);
                m_d->cacheOffset = offset;
                m_d->cacheGeneration++;
            }
        }
        // and look again (the pixels may have changed meanwhile)
    }
}

void KisLayerStyleFilterProjectionPlane::apply(KisPainter *painter, const QRect &rect)
{
    // not while the stored result is being shifted
    QReadLocker l(&m_d->cacheLock);
    m_d->projection.apply(painter->device(), rect, m_d->environment.data());
}

KisPaintDeviceList KisLayerStyleFilterProjectionPlane::getLodCapableDevices() const
{
    return m_d->projection.getLodCapableDevices();
}

bool KisLayerStyleFilterProjectionPlane::isEmpty() const
{
    return m_d->projection.isEmpty();
}

KisLayerStyleKnockoutBlower *KisLayerStyleFilterProjectionPlane::knockoutBlower() const
{
    return &m_d->knockoutBlower;
}

KisLayerStyleFilter *KisLayerStyleFilterProjectionPlane::filter() const
{
    return m_d->filter.data();
}

KisPSDLayerStyleSP KisLayerStyleFilterProjectionPlane::style() const
{
    return m_d->style;
}

QRect KisLayerStyleFilterProjectionPlane::needRect(const QRect &rect, KisLayer::PositionToFilthy pos) const
{
    if (!m_d->sourceLayer || !m_d->filter) {
        warnKrita << "KisLayerStyleFilterProjectionPlane::needRect(): [BUG] is not initialized";
        return rect;
    }

    KIS_ASSERT_RECOVER_NOOP(pos == KisLayer::N_ABOVE_FILTHY);
    return m_d->filter->neededRect(rect, m_d->style, m_d->environment.data());
}

QRect KisLayerStyleFilterProjectionPlane::changeRect(const QRect &rect, KisLayer::PositionToFilthy pos) const
{
    if (!m_d->sourceLayer || !m_d->filter) {
        warnKrita << "KisLayerStyleFilterProjectionPlane::changeRect(): [BUG] is not initialized";
        return rect;
    }

    KIS_ASSERT_RECOVER_NOOP(pos == KisLayer::N_ABOVE_FILTHY);
    return m_d->filter->changedRect(rect, m_d->style, m_d->environment.data());
}

QRect KisLayerStyleFilterProjectionPlane::accessRect(const QRect &rect, KisLayer::PositionToFilthy pos) const
{
    return needRect(rect, pos);
}

QRect KisLayerStyleFilterProjectionPlane::needRectForOriginal(const QRect &rect) const
{
    return needRect(rect, KisLayer::N_ABOVE_FILTHY);
}

QRect KisLayerStyleFilterProjectionPlane::tightUserVisibleBounds() const
{
    KIS_SAFE_ASSERT_RECOVER_RETURN_VALUE(m_d->filter, QRect());
    KIS_SAFE_ASSERT_RECOVER_RETURN_VALUE(m_d->sourceLayer, QRect());

    return m_d->filter->changedRect(m_d->sourceLayer->exactBounds(),
                                    m_d->style,
                                    m_d->environment.data());
}

QRect KisLayerStyleFilterProjectionPlane::looseUserVisibleBounds() const
{
    KIS_SAFE_ASSERT_RECOVER_RETURN_VALUE(m_d->filter, QRect());
    KIS_SAFE_ASSERT_RECOVER_RETURN_VALUE(m_d->sourceLayer, QRect());

    return m_d->filter->changedRect(m_d->sourceLayer->extent(),
                                    m_d->style,
                                    m_d->environment.data());
}
