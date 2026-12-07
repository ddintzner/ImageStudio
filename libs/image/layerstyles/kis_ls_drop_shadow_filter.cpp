/*
 *  SPDX-FileCopyrightText: 2014 Dmitry Kazakov <dimula73@gmail.com>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "kis_ls_drop_shadow_filter.h"

#include <KisOpenTiming.h>
#include <QElapsedTimer>

namespace {
/// ImageStudio: stage times of slow shadow/glow renders, CI speed test log only
struct StageTimer {
    QElapsedTimer total, stage;
    QByteArray line;
    StageTimer() { if (KisOpenTiming::enabled()) { total.start(); stage.start(); } }
    void mark(const char *name) {
        if (!stage.isValid()) return;
        line += QByteArray(" ") + name + "=" + QByteArray::number(stage.restart());
    }
    void finish(const QRect &rc) {
        if (!total.isValid() || total.elapsed() < 100) return;
        KisOpenTiming::printLine("fx-stages shadow/glow " + QByteArray::number(rc.width()) + "x" +
                                 QByteArray::number(rc.height()) + line + " total=" +
                                 QByteArray::number(total.elapsed()));
    }
};
}

#include <cstdlib>
#include <cstring>


#include <KoUpdater.h>
#include <resources/KoAbstractGradient.h>

#include "psd.h"

#include "kis_convolution_kernel.h"
#include "kis_convolution_painter.h"
#include "kis_gaussian_kernel.h"

#include "kis_pixel_selection.h"
#include "kis_fill_painter.h"
#include "kis_iterator_ng.h"
#include "kis_sequential_iterator.h"
#include "kis_random_accessor_ng.h"

#include "kis_psd_layer_style.h"

#include "kis_multiple_projection.h"
#include "kis_ls_utils.h"
#include "kis_layer_style_filter_environment.h"
#include "kis_cached_paint_device.h"



KisLsDropShadowFilter::KisLsDropShadowFilter(Mode mode, int instance)
    : KisLayerStyleFilter(KoID("lsdropshadow", i18n("Drop Shadow (style)")))
    , m_mode(mode)
    , m_instance(instance)
{
}

KisLsDropShadowFilter::KisLsDropShadowFilter(const KisLsDropShadowFilter &rhs)
    : KisLayerStyleFilter(rhs),
      m_mode(rhs.m_mode),
      m_instance(rhs.m_instance)
{
}

KisLayerStyleFilter *KisLsDropShadowFilter::clone() const
{
    return new KisLsDropShadowFilter(*this);
}

struct ShadowRectsData
{
    enum Direction {
        NEED_RECT,
        CHANGE_RECT
    };

    ShadowRectsData(const QRect &applyRect,
                    const psd_layer_effects_context *context,
                    const psd_layer_effects_shadow_base *shadow,
                    Direction direction)
    {
        spread_size = (shadow->spread() * shadow->size() + 50) / 100;
        blur_size = shadow->size() - spread_size;
        offset = shadow->calculateOffset(context);

        // need rect calculation in reverse order
        dstRect = applyRect;

        const int directionCoeff = direction == NEED_RECT ? -1 : 1;
        srcRect = dstRect.translated(directionCoeff * offset);

        noiseNeedRect = shadow->noise() > 0 ?
            kisGrowRect(srcRect, KisLsUtils::noiseNeedBorder) : srcRect;

        // ImageStudio: classic-editor blur width (see psBlurRadius)
        blurNeedRect = blur_size ?
            KisLsUtils::growRectFromRadius(noiseNeedRect, KisLsUtils::psBlurRadius(blur_size)) : noiseNeedRect;

        // Spread/Choke grows the shape by exactly spread_size pixels
        spreadNeedRect = spread_size ?
            kisGrowRect(blurNeedRect, spread_size + 2) : blurNeedRect;

        // dbgKrita << ppVar(dstRect);
        // dbgKrita << ppVar(srcRect);
        // dbgKrita << ppVar(noiseNeedRect);
        // dbgKrita << ppVar(blurNeedRect);
        // dbgKrita << ppVar(spreadNeedRect);
    }

    inline QRect finalNeedRect() const {
        return spreadNeedRect;
    }

    inline QRect finalChangeRect() const {
        // TODO: is it correct?
        return spreadNeedRect;
    }

    qint32 spread_size;
    qint32 blur_size;
    QPoint offset;

    QRect srcRect;
    QRect dstRect;
    QRect noiseNeedRect;
    QRect blurNeedRect;
    QRect spreadNeedRect;
};

void KisLsDropShadowFilter::applyDropShadow(KisPaintDeviceSP srcDevice,
                                            KisMultipleProjection *dst,
                                            const QRect &applyRect,
                                            const psd_layer_effects_context *context,
                                            const psd_layer_effects_shadow_base *shadow,
                                            KisResourcesInterfaceSP resourcesInterface,
                                            KisLayerStyleFilterEnvironment *env) const
{
    if (applyRect.isEmpty()) return;

    ShadowRectsData d(applyRect, context, shadow, ShadowRectsData::NEED_RECT);
    StageTimer timing;

    KisCachedSelection::Guard s1(*env->cachedSelection());
    KisSelectionSP baseSelection = s1.selection();
    KisLsUtils::selectionFromAlphaChannel(srcDevice, baseSelection, d.spreadNeedRect);

    KisPixelSelectionSP selection = baseSelection->pixelSelection();
    timing.mark("alpha");

    //selection->convertToQImage(0, QRect(0,0,300,300)).save("0_selection_initial.png");

    if (shadow->invertsSelection()) {
        selection->invert();
    }

    /**
     * Copy selection which will be erased from the original later
     */
    KisCachedSelection::Guard s2(*env->cachedSelection());
    KisPixelSelectionSP knockOutSelection;
    if (shadow->knocksOut()) {
        knockOutSelection = s2.selection()->pixelSelection();
        knockOutSelection->makeCloneFromRough(selection, selection->selectedRect());
    }
    timing.mark("knockout-copy");

    if (shadow->technique() == psd_technique_precise) {
        KisLsUtils::findEdge(selection, d.blurNeedRect, true);
    }

    /**
     * Spread and blur the selection
     */
    if (d.spread_size) {
        // ImageStudio: the classic editor grows the shape by Spread% of Size
        // (a hard dilation) and blurs only the rest. Krita blurred by the
        // spread and then thresholded at about 9% alpha, which grew the
        // shape by well under half the requested distance. Soft edges count
        // as solid from about 6% alpha, as in the classic editor's renders.
        {
            KisSequentialIterator it(selection, d.spreadNeedRect);
            while (it.nextPixel()) {
                quint8 *p = it.rawData();
                *p = quint8(qMin(255, int(*p) * 16));
            }
        }
        // the dilate kernel is fully on up to radius - 1
        KisGaussianKernel::applyDilate(selection, d.blurNeedRect, d.spread_size + 1, QBitArray(), 0, true);
    }
    timing.mark("spread");

    //selection->convertToQImage(0, QRect(0,0,300,300)).save("1_selection_spread.png");

    if (d.blur_size) {
        KisLsUtils::applyGaussianWithTransaction(selection, d.noiseNeedRect, KisLsUtils::psBlurRadius(d.blur_size));
    }
    timing.mark("blur");
    //selection->convertToQImage(0, QRect(0,0,300,300)).save("2_selection_blur.png");

    if (shadow->range() != KisLsUtils::FULL_PERCENT_RANGE) {
        KisLsUtils::adjustRange(selection, d.noiseNeedRect, shadow->range());
    }

    const psd_layer_effects_inner_glow *iglow = 0;
    if ((iglow =
         dynamic_cast<const psd_layer_effects_inner_glow *>(shadow)) &&
        iglow->source() == psd_glow_center) {

        selection->invert();
    }

    /**
     * Contour correction
     */
    KisLsUtils::applyContourCorrection(selection,
                                       d.noiseNeedRect,
                                       shadow->contourLookupTable(),
                                       shadow->antiAliased(),
                                       // ImageStudio: libpsd's extra edge
                                       // curve faded the outer 9% of every
                                       // shadow and glow to nothing; the
                                       // classic editor applies the contour
                                       // alone (Linear = unchanged)
                                       false);

    timing.mark("range+contour");
    //selection->convertToQImage(0, QRect(0,0,300,300)).save("3_selection_contour.png");

    /**
     * Noise
     */
    if (shadow->noise() > 0) {
        KisLsUtils::applyNoise(selection,
                               d.srcRect,
                               shadow->noise(),
                               context,
                               env);
    }
    //selection->convertToQImage(0, QRect(0,0,300,300)).save("4_selection_noise.png");

    if (!d.offset.isNull()) {
        selection->moveTo(selection->offset() + d.offset);
    }

    /**
     * Knock-out original outline of the device from the resulting shade
     */
    if (shadow->knocksOut()) {
        KIS_ASSERT_RECOVER_RETURN(knockOutSelection);

        QRect knockOutRect = !shadow->invertsSelection() ?
            d.srcRect : d.spreadNeedRect;

        knockOutRect &= d.dstRect;

        KisPainter gc(selection);
        gc.setCompositeOpId(COMPOSITE_ERASE);
        gc.bitBlt(knockOutRect.topLeft(), knockOutSelection, knockOutRect);
    }
    timing.mark("noise+knockout");
    //selection->convertToQImage(0, QRect(0,0,300,300)).save("5_selection_knockout.png");

    KisLsUtils::applyFinalSelection(KisMultipleProjection::defaultProjectionId(),
                                    baseSelection,
                                    srcDevice,
                                    dst,
                                    d.srcRect,
                                    d.dstRect,
                                    context,
                                    shadow,
                                    resourcesInterface,
                                    env);
    timing.mark("fill");
    timing.finish(applyRect);
}

const psd_layer_effects_shadow_base*
KisLsDropShadowFilter::getShadowStruct(KisPSDLayerStyleSP style) const
{
    const psd_layer_effects_shadow_base *config = 0;

    if (m_mode == DropShadow) {
        config = style->dropShadow(m_instance);
    } else if (m_mode == InnerShadow) {
        config = style->innerShadow(m_instance);
    } else if (m_mode == OuterGlow) {
        config = style->outerGlow();
    } else if (m_mode == InnerGlow) {
        config = style->innerGlow();
    }

    return config;
}

void KisLsDropShadowFilter::processDirectly(KisPaintDeviceSP src,
                                            KisMultipleProjection *dst,
                                            KisLayerStyleKnockoutBlower *blower,
                                            const QRect &applyRect,
                                            KisPSDLayerStyleSP style,
                                            KisLayerStyleFilterEnvironment *env) const
{
    Q_UNUSED(blower);
    KIS_ASSERT_RECOVER_RETURN(style);

    const psd_layer_effects_shadow_base *config = getShadowStruct(style);
    if (!KisLsUtils::checkEffectEnabled(config, dst)) return;

    KisLsUtils::LodWrapper<psd_layer_effects_shadow_base> w(env->currentLevelOfDetail(), config);
    applyDropShadow(src, dst, applyRect, style->context(), w.config, style->resourcesInterface(), env);
}

QRect KisLsDropShadowFilter::neededRect(const QRect &rect, KisPSDLayerStyleSP style, KisLayerStyleFilterEnvironment *env) const
{
    const psd_layer_effects_shadow_base *shadowStruct = getShadowStruct(style);
    if (!shadowStruct->effectEnabled()) return rect;

    KisLsUtils::LodWrapper<psd_layer_effects_shadow_base> w(env->currentLevelOfDetail(), shadowStruct);
    ShadowRectsData d(rect, style->context(), w.config, ShadowRectsData::NEED_RECT);
    return rect | d.finalNeedRect();
}

QRect KisLsDropShadowFilter::changedRect(const QRect &rect, KisPSDLayerStyleSP style, KisLayerStyleFilterEnvironment *env) const
{
    const psd_layer_effects_shadow_base *shadowStruct = getShadowStruct(style);
    if (!shadowStruct->effectEnabled()) return rect;

    KisLsUtils::LodWrapper<psd_layer_effects_shadow_base> w(env->currentLevelOfDetail(), shadowStruct);
    ShadowRectsData d(rect, style->context(), w.config, ShadowRectsData::CHANGE_RECT);
    return style->context()->keep_original ?
        d.finalChangeRect() : rect | d.finalChangeRect();
}

bool KisLsDropShadowFilter::isTranslationInvariant(KisPSDLayerStyleSP style) const
{
    // noise and jitter are random per canvas pixel
    const psd_layer_effects_shadow_base *config = getShadowStruct(style);
    return config && config->noise() == 0 && config->jitter() == 0;
}

QString KisLsDropShadowFilter::styleKey() const
{
    switch (m_mode) {
    case DropShadow: return QStringLiteral("DrSh");
    case InnerShadow: return QStringLiteral("IrSh");
    case OuterGlow: return QStringLiteral("OrGl");
    case InnerGlow: return QStringLiteral("IrGl");
    }
    return QString();
}

const psd_layer_effects_shadow_base*
KisLsDropShadowFilter::getShadowStructChecked(KisPSDLayerStyleSP style) const
{
    if (!style) return 0;

    if (m_mode == DropShadow) {
        return m_instance >= 0 && m_instance < style->dropShadowCount() ? style->dropShadow(m_instance) : 0;
    } else if (m_mode == InnerShadow) {
        return m_instance >= 0 && m_instance < style->innerShadowCount() ? style->innerShadow(m_instance) : 0;
    }
    return getShadowStruct(style);
}

KisLayerStyleFilter::ReuseVerdict
KisLsDropShadowFilter::canReuseResult(KisPSDLayerStyleSP oldStyle, KisPSDLayerStyleSP newStyle, QPoint *shift) const
{
    const psd_layer_effects_shadow_base *o = getShadowStructChecked(oldStyle);
    const psd_layer_effects_shadow_base *n = getShadowStructChecked(newStyle);
    if (!o || !n) return ReuseNo;

    // switched on/off: the plane is freed or filled by a render
    if (!o->effectEnabled() || !n->effectEnabled()) return ReuseNo;

    // everything that shapes the shadow/glow mask
    if (o->spread() != n->spread() ||
        o->size() != n->size() ||
        o->antiAliased() != n->antiAliased() ||
        o->noise() != n->noise() ||
        o->knocksOut() != n->knocksOut() ||
        o->invertsSelection() != n->invertsSelection() ||
        o->edgeHidden() != n->edgeHidden() ||
        o->technique() != n->technique() ||
        o->range() != n->range() ||
        o->jitter() != n->jitter() ||
        o->fillType() != psd_fill_solid_color ||
        n->fillType() != psd_fill_solid_color ||
        memcmp(o->contourLookupTable(), n->contourLookupTable(), PSD_LOOKUP_TABLE_SIZE) != 0) {

        return ReuseNo;
    }

    if (oldStyle->context()->keep_original != newStyle->context()->keep_original) {
        return ReuseNo;
    }

    const QPoint oldOffset = o->calculateOffset(oldStyle->context());
    const QPoint newOffset = n->calculateOffset(newStyle->context());

    if (oldOffset != newOffset) {
        /**
         * Only a plain Drop Shadow moves as a whole with its offset: with
         * "Layer Knocks Out Drop Shadow" the layer's own shape is cut out at
         * a fixed place, and noise is tied to the canvas.
         */
        if (m_mode != DropShadow || n->knocksOut() || n->noise() > 0 || n->jitter() > 0) {
            return ReuseNo;
        }
    }

    *shift = newOffset - oldOffset;
    return ReuseYes;
}

bool KisLsDropShadowFilter::restyleResult(KisMultipleProjection *dst, KisPSDLayerStyleSP oldStyle, KisPSDLayerStyleSP newStyle) const
{
    const psd_layer_effects_shadow_base *o = getShadowStructChecked(oldStyle);
    const psd_layer_effects_shadow_base *n = getShadowStructChecked(newStyle);
    if (!o || !n) return false;

    const quint8 opacityU8 = quint8(qRound(255.0 / 100.0 * n->opacity()));
    const KoColor newColor = n->color();
    const bool colorChanged = !(o->color() == newColor);

    return dst->restyle(KisMultipleProjection::defaultProjectionId(),
                        n->blendMode(), opacityU8,
                        colorChanged ? &newColor : 0);
}
