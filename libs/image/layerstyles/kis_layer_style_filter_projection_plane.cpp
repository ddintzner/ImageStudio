/*
 *  SPDX-FileCopyrightText: 2015 Dmitry Kazakov <dimula73@gmail.com>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "kis_layer_style_filter_projection_plane.h"

#include <KisPerfRecorder.h>
#include <KisOpenTiming.h>
#include <QElapsedTimer>
#include <QScopedPointer>
#include <QReadWriteLock>
#include <QMutex>
#include <QRegion>
#include <QThread>
#include <QWaitCondition>
#include <cmath>
#include "filter/kis_filter.h"
#include "filter/kis_filter_configuration.h"
#include "filter/kis_filter_registry.h"
#include "kis_layer_style_filter.h"
#include "kis_layer_style_filter_environment.h"
#include "kis_psd_layer_style.h"


#include "kis_painter.h"
#include "kis_multiple_projection.h"
#include "KisLayerStyleKnockoutBlower.h"
#include "kis_effect_mask.h"
#include "kis_transparency_mask.h"
#include "kis_paint_layer.h"
#include "kis_paint_device.h"
#include "kis_indirect_painting_support.h"

namespace {

/**
 * ImageStudio: what the effect's input depends on. For a layer without
 * masks it is just its pixels. With (visible) transparency masks the layer
 * projection is rewritten on every update, so the key is made from the
 * pixels of the layer and of each mask (and where the masks sit relative
 * to the layer) instead. Other kinds of masks use the projection itself
 * (it changes on every update, so nothing is kept).
 *
 * \p offset is the position that moves when the layer is moved.
 */
QVector<quint64> sourceContentKey(KisLayer *layer, KisPaintDeviceSP src, QPoint *offset)
{
    QVector<quint64> key;

    KisPaintDeviceSP original = layer->original();

    if (original && src != original && layer->hasEffectMasks()) {
        const QList<KisEffectMaskSP> masks = layer->effectMasks();
        bool onlyTransparencyMasks = true;
        Q_FOREACH (KisEffectMaskSP mask, masks) {
            if (!dynamic_cast<KisTransparencyMask*>(mask.data()) || !mask->paintDevice()) {
                onlyTransparencyMasks = false;
                break;
            }
        }

        if (onlyTransparencyMasks) {
            key << 1 << original->contentSequenceNumber();
            Q_FOREACH (KisEffectMaskSP mask, masks) {
                KisPaintDeviceSP dev = mask->paintDevice();
                const QPoint rel = dev->offset() - original->offset();
                key << dev->contentSequenceNumber()
                    << quint64(quint32(rel.x())) << quint64(quint32(rel.y()));
            }
            *offset = original->offset();
            return key;
        }
    }

    key << 0 << src->contentSequenceNumber();
    *offset = src->offset();
    return key;
}

}


namespace {
/**
 * ImageStudio: big-block rendering (see Private::cacheInFlight) is off. In
 * batch 12 it gave no gain for whole-layer updates and made partial ones
 * (a cut in a layer mask) render whole 2048 px blocks instead of the area
 * that changed. IMAGESTUDIO_FX_BLOCKS=1 turns it on for experiments.
 */
bool blocksEnabled()
{
    static const bool value = qEnvironmentVariableIntValue("IMAGESTUDIO_FX_BLOCKS") == 1;
    return value;
}
}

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
    QVector<quint64> cacheContentSeq;
    QPoint cacheOffset;
    QRegion cacheRegion; // where the projection holds the current result

    /**
     * ImageStudio: big-block rendering. An update of the whole layer comes
     * in 512 px patches, and every patch rendered all effects over itself
     * plus the effect's reach (a Size 120 shadow reads ~250 px around), so
     * the same pixels were blurred, grown and beveled three to four times
     * over. Large requests render aligned blocks instead; jobs that find
     * their block taken render another missing block meanwhile, so all
     * cores stay busy. Guarded by cacheMutex.
     */
    QWaitCondition cacheCond;
    QVector<QRect> cacheInFlight;

    /**
     * ImageStudio: the same cache for the low-resolution data (Instant
     * Preview). Each frame of a Move drag at <= 50% zoom used to render all
     * effects again at low resolution; now the stored low-res result is
     * shifted like the full-res one. The low-res data of a device has its
     * own content number, which changes when it is refreshed from full res
     * at the start of a preview stroke, so a stale result is never reused.
     * Guarded by cacheMutex / cacheLock like the full-res fields.
     */
    /**
     * ImageStudio: the stored result set aside when the key changed. Moving
     * a layer with a linked mask moves the layer and the mask one after the
     * other; an update running in between sees them apart (a different key)
     * and used to throw the whole stored result away, so the next frame
     * rendered every effect again at full size. Now the old result is kept
     * here and taken back when its key returns, minus whatever was drawn
     * over it meanwhile. Guarded by cacheMutex.
     */
    bool parkedValid = false;
    QVector<quint64> parkedContentSeq;
    QPoint parkedOffset;
    QRegion parkedRegion;

    bool lodValid = false;
    int lodLevel = 0;
    quint64 lodGeneration = 0;
    QVector<quint64> lodContentSeq;
    QPoint lodOffset;
    QRegion lodRegion;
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

    auto render = [this] (const QRect &rc, KisPaintDeviceSP source) {
        // ImageStudio: performance report (one layer style pass)
        QScopedPointer<KisPerfRecorder::Scope> perfScope;
        if (KisPerfRecorder::isEnabled()) {
            perfScope.reset(new KisPerfRecorder::Scope(
                KisPerfRecorder::LayerStyle, m_d->filter->id(),
                QString("%1 lod%2 %3x%4").arg(m_d->sourceLayer->name())
                    .arg(m_d->environment->currentLevelOfDetail())
                    .arg(rc.width()).arg(rc.height())));
        }

        QElapsedTimer timer;
        if (KisOpenTiming::enabled()) timer.start();

        if (m_d->environment->currentLevelOfDetail() == 0) {
            QMutexLocker l(&m_d->cacheMutex);
            m_d->parkedRegion -= rc;
        }

        m_d->projection.clear(rc);
        m_d->filter->processDirectly(source,
                                     &m_d->projection,
                                     &m_d->knockoutBlower,
                                     rc,
                                     m_d->style,
                                     m_d->environment.data());

        // ImageStudio: slow effect renders in the CI speed test log
        if (timer.isValid() && timer.elapsed() >= 100) {
            KisOpenTiming::printLine(QString("fx %1 %2x%3 at %4,%5 lod%6 %7 ms")
                                     .arg(m_d->filter->id())
                                     .arg(rc.width()).arg(rc.height()).arg(rc.x()).arg(rc.y())
                                     .arg(m_d->environment->currentLevelOfDetail())
                                     .arg(timer.elapsed()).toUtf8());
        }
    };

    if (!src) {
        QReadLocker readLocker(&m_d->cacheLock);
        render(rect, src);
        return rect;
    }

    // Low-resolution passes (Instant Preview): their own cached result
    const int lod = m_d->environment->currentLevelOfDetail();
    if (lod > 0) {
        while (true) {
            QPoint offset;
            const QVector<quint64> contentSeq = sourceContentKey(m_d->sourceLayer, src, &offset);

            QReadLocker readLocker(&m_d->cacheLock);

            bool needsShift = false;
            quint64 generation = 0;
            QRect todo;
            {
                QMutexLocker l(&m_d->cacheMutex);
                const bool sameContent = m_d->lodValid && m_d->lodLevel == lod &&
                    m_d->lodContentSeq == contentSeq;

                if (sameContent && m_d->lodOffset != offset &&
                    m_d->filter->isTranslationInvariant(m_d->style)) {
                    needsShift = true;
                } else {
                    if (!sameContent || m_d->lodOffset != offset) {
                        m_d->lodValid = true;
                        m_d->lodLevel = lod;
                        m_d->lodContentSeq = contentSeq;
                        m_d->lodOffset = offset;
                        m_d->lodRegion = QRegion();
                        m_d->lodGeneration++;
                    }
                    generation = m_d->lodGeneration;
                    todo = (QRegion(rect) - m_d->lodRegion).boundingRect();
                }
            }

            if (!needsShift) {
                if (!todo.isEmpty()) {
                    render(todo, src);
                    QMutexLocker l(&m_d->cacheMutex);
                    if (m_d->lodGeneration == generation) {
                        m_d->lodRegion += todo;
                    }
                }
                return rect;
            }

            readLocker.unlock();
            {
                QWriteLocker writeLocker(&m_d->cacheLock);
                QMutexLocker l(&m_d->cacheMutex);
                if (m_d->lodValid && m_d->lodLevel == lod &&
                    m_d->lodContentSeq == contentSeq && m_d->lodOffset != offset) {

                    const QPoint delta = offset - m_d->lodOffset;
                    m_d->projection.translate(delta);
                    m_d->knockoutBlower.translate(delta);
                    m_d->lodRegion.translate(delta);
                    m_d->lodOffset = offset;
                    m_d->lodGeneration++;
                }
            }
        }
    }

    /**
     * ImageStudio: render large requests in aligned blocks (see
     * Private::cacheInFlight). Only for paint layers whose effect input can
     * be rebuilt for any area right here: the layer's own pixels, or its
     * pixels with transparency masks applied. The layer projection itself
     * can't be used, because in this update it is only current around the
     * patches done so far.
     */
    auto renderInBlocks = [this, src, &render] (const QRect &todo, quint64 generation) -> bool {
        KisLayer *layer = m_d->sourceLayer;
        KisPaintDeviceSP original = layer->original();
        if (!original || !dynamic_cast<KisPaintLayer*>(layer) || layer->isAnimated()) return false;

        KisIndirectPaintingSupport *indirect = dynamic_cast<KisIndirectPaintingSupport*>(layer);
        if (indirect && indirect->hasTemporaryTarget()) return false;

        QList<KisEffectMaskSP> masks;
        if (src != original) {
            if (!layer->hasEffectMasks()) return false;
            masks = layer->effectMasks();
            Q_FOREACH (KisEffectMaskSP mask, masks) {
                if (!dynamic_cast<KisTransparencyMask*>(mask.data()) || !mask->paintDevice()) return false;
            }
        }

        const QRect limit = m_d->filter->changedRect(original->exactBounds(), m_d->style, m_d->environment.data());
        if (limit.isEmpty()) return false;

        // a patch of a big update (512 px, or cut by the layer's edges), not a brush dab
        const QRect clipped = todo & limit;
        const bool wide = todo.width() >= 400 || clipped.left() <= limit.left() || clipped.right() >= limit.right();
        const bool tall = todo.height() >= 400 || clipped.top() <= limit.top() || clipped.bottom() >= limit.bottom();
        if (clipped.isEmpty() || !wide || !tall || todo.width() * todo.height() < 128 * 128) return false;

        const int B = QThread::idealThreadCount() <= 8 ? 2048 : 1024;
        auto cellsOf = [B, &limit] (const QRect &area) {
            QVector<QRect> cells;
            const int x0 = int(std::floor(qreal(area.left()) / B)), x1 = int(std::floor(qreal(area.right()) / B));
            const int y0 = int(std::floor(qreal(area.top()) / B)), y1 = int(std::floor(qreal(area.bottom()) / B));
            for (int y = y0; y <= y1; y++) {
                for (int x = x0; x <= x1; x++) {
                    const QRect cell = QRect(x * B, y * B, B, B) & limit;
                    if (!cell.isEmpty()) cells << cell;
                }
            }
            return cells;
        };

        auto blockSource = [&] (const QRect &block) -> KisPaintDeviceSP {
            if (masks.isEmpty()) return original;
            const QRect need = m_d->filter->neededRect(block, m_d->style, m_d->environment.data());
            KisPaintDeviceSP dev = new KisPaintDevice(original->colorSpace());
            dev->prepareClone(original);
            KisPainter::copyAreaOptimized(need.topLeft(), original, dev, need);
            Q_FOREACH (KisEffectMaskSP mask, masks) {
                mask->apply(dev, need, need, KisNode::N_ABOVE_FILTHY, KisRenderPassFlag::None);
            }
            return dev;
        };

        // render one claimed block (only its missing parts) and publish it
        auto renderBlock = [&] (const QRect &block) {
            QRegion missing;
            {
                QMutexLocker l(&m_d->cacheMutex);
                missing = QRegion(block) - m_d->cacheRegion;
            }
            if (!missing.isEmpty()) {
                KisPaintDeviceSP source = blockSource(block);
                if (missing.rectCount() == 1) {
                    render(missing.boundingRect(), source);
                } else {
                    for (const QRect &rc : missing) render(rc, source);
                }
            }
            QMutexLocker l(&m_d->cacheMutex);
            if (m_d->cacheGeneration == generation) {
                m_d->cacheRegion += block;
            }
            m_d->cacheInFlight.removeAll(block);
            m_d->cacheCond.wakeAll();
        };

        // parts of todo the effect can't reach are drawn the usual way
        const QRegion outside = QRegion(todo) - limit;
        for (const QRect &rc : outside) {
            render(rc, src);
            QMutexLocker l(&m_d->cacheMutex);
            if (m_d->cacheGeneration == generation) m_d->cacheRegion += rc;
        }

        const QVector<QRect> allCells = cellsOf(limit);

        Q_FOREACH (const QRect &block, cellsOf(clipped)) {
            while (true) {
                QMutexLocker l(&m_d->cacheMutex);

                if (m_d->cacheGeneration != generation) {
                    // the pixels changed meanwhile: draw what was asked, keep nothing
                    l.unlock();
                    render(todo & block, src);
                    break;
                }
                if ((QRegion(block) - m_d->cacheRegion).isEmpty()) break;

                if (!m_d->cacheInFlight.contains(block)) {
                    m_d->cacheInFlight << block;
                    l.unlock();
                    renderBlock(block);
                    break;
                }

                // another job is on this block: help with a missing one, else wait
                QRect other;
                Q_FOREACH (const QRect &cell, allCells) {
                    if (!m_d->cacheInFlight.contains(cell) &&
                        !(QRegion(cell) - m_d->cacheRegion).isEmpty()) {
                        other = cell;
                        break;
                    }
                }
                if (!other.isEmpty()) {
                    m_d->cacheInFlight << other;
                    l.unlock();
                    renderBlock(other);
                } else {
                    m_d->cacheCond.wait(&m_d->cacheMutex);
                }
            }
        }
        return true;
    };

    /**
     * Jobs of one update never touch overlapping rects of a layer at the
     * same time (the updater keeps them apart), so rendering only needs to
     * be kept apart from shifting the stored result (cacheLock). The key
     * and the valid region are guarded by cacheMutex; a render that started
     * under an older key does not mark its rect valid.
     */
    while (true) {
        QPoint offset;
        const QVector<quint64> contentSeq = sourceContentKey(m_d->sourceLayer, src, &offset);

        QReadLocker readLocker(&m_d->cacheLock);

        bool needsShift = false;
        bool restored = false;
        quint64 generation = 0;
        QRect todo;

        {
            QMutexLocker l(&m_d->cacheMutex);

            const bool sameContent = m_d->cacheValid && m_d->cacheContentSeq == contentSeq;

            if (!sameContent && m_d->parkedValid && m_d->parkedContentSeq == contentSeq) {
                // the key went back to the one set aside: take its result back
                std::swap(m_d->cacheContentSeq, m_d->parkedContentSeq);
                std::swap(m_d->cacheOffset, m_d->parkedOffset);
                std::swap(m_d->cacheRegion, m_d->parkedRegion);
                m_d->cacheValid = true;
                m_d->cacheGeneration++;
                restored = true;
            }
        }
        if (restored) continue;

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
                    if (!sameContent && m_d->cacheValid && !m_d->cacheRegion.isEmpty()) {
                        m_d->parkedValid = true;
                        m_d->parkedContentSeq = m_d->cacheContentSeq;
                        m_d->parkedOffset = m_d->cacheOffset;
                        m_d->parkedRegion = m_d->cacheRegion;
                    }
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
            if (!todo.isEmpty() && blocksEnabled() && renderInBlocks(todo, generation)) {
                // done: every block of todo is rendered (or was by others)
            } else if (!todo.isEmpty()) {
                render(todo, src);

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
                // the data set aside moved too
                m_d->parkedRegion.translate(delta);
                m_d->parkedOffset += delta;
            }
        }
        // and look again (the pixels may have changed meanwhile)
    }
}

void KisLayerStyleFilterProjectionPlane::adoptRenderedResult(const KisLayerStyleFilterProjectionPlane &rhs)
{
    if (&rhs == this) return;

    // rhs may still be applied by a running update: copy, don't share
    QReadLocker rhsLock(&rhs.m_d->cacheLock);

    bool valid = false;
    QVector<quint64> seq;
    QPoint offset;
    QRegion region;
    {
        QMutexLocker l(&rhs.m_d->cacheMutex);
        valid = rhs.m_d->cacheValid;
        seq = rhs.m_d->cacheContentSeq;
        offset = rhs.m_d->cacheOffset;
        region = rhs.m_d->cacheRegion;
    }
    if (!valid || region.isEmpty()) return;

    QWriteLocker writeLocker(&m_d->cacheLock);
    m_d->projection.assignCopyOf(rhs.m_d->projection);
    m_d->knockoutBlower.assignCopyOf(rhs.m_d->knockoutBlower);

    QMutexLocker l(&m_d->cacheMutex);
    m_d->cacheValid = true;
    m_d->cacheContentSeq = seq;
    m_d->cacheOffset = offset;
    m_d->cacheRegion = region;
    m_d->parkedValid = false;
    m_d->parkedRegion = QRegion();
    m_d->lodValid = false;
    m_d->lodGeneration++;
    m_d->cacheGeneration++;
}

int KisLayerStyleFilterProjectionPlane::adoptRestyledResult(const KisLayerStyleFilterProjectionPlane &rhs)
{
    if (&rhs == this || !m_d->filter || !rhs.m_d->filter ||
        m_d->filter->id() != rhs.m_d->filter->id()) {

        return KisLayerStyleFilter::ReuseNo;
    }

    QPoint shift;
    const KisLayerStyleFilter::ReuseVerdict verdict =
        m_d->filter->canReuseResult(rhs.m_d->style, m_d->style, &shift);

    if (verdict != KisLayerStyleFilter::ReuseYes) return verdict;

    // restyling touches the full-resolution data only
    if (m_d->environment->currentLevelOfDetail() > 0) {
        return KisLayerStyleFilter::ReuseNo;
    }

    adoptRenderedResult(rhs);

    QWriteLocker writeLocker(&m_d->cacheLock);
    QMutexLocker l(&m_d->cacheMutex);

    if (!m_d->cacheValid || m_d->cacheRegion.isEmpty()) {
        // nothing was rendered yet: the next update renders it
        return KisLayerStyleFilter::ReuseYes;
    }

    if (!m_d->filter->restyleResult(&m_d->projection, rhs.m_d->style, m_d->style)) {
        m_d->cacheRegion = QRegion();
        m_d->cacheGeneration++;
        m_d->parkedValid = false;
        m_d->parkedRegion = QRegion();
        m_d->lodValid = false;
        m_d->lodGeneration++;
        return KisLayerStyleFilter::ReuseNo;
    }

    if (!shift.isNull()) {
        m_d->projection.translate(shift);
        m_d->cacheRegion.translate(shift);
    }
    m_d->cacheGeneration++;
    // the set-aside data and the low-res data were not restyled
    m_d->parkedValid = false;
    m_d->parkedRegion = QRegion();
    m_d->lodValid = false;
    m_d->lodGeneration++;

    return KisLayerStyleFilter::ReuseYes;
}

QString KisLayerStyleFilterProjectionPlane::styleKey() const
{
    return m_d->filter ? m_d->filter->styleKey() : QString();
}

void KisLayerStyleFilterProjectionPlane::apply(KisPainter *painter, const QRect &rect)
{
    // not while the stored result is being shifted
    QReadLocker l(&m_d->cacheLock);
    m_d->projection.apply(painter->device(), rect, m_d->environment.data());
}

KisPaintDeviceList KisLayerStyleFilterProjectionPlane::getLodCapableDevices() const
{
    KisPaintDeviceList list = m_d->projection.getLodCapableDevices();

    // ImageStudio: the Stroke's knockout has low-res data too now; a zoom
    // change must rebuild it from the full-res one like the projection
    KisPaintDeviceSP knockout = m_d->knockoutBlower.knockoutDevice();
    if (knockout) {
        list << knockout;
    }
    return list;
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
