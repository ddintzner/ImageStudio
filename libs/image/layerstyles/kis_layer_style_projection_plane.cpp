/*
 *  SPDX-FileCopyrightText: 2015 Dmitry Kazakov <dimula73@gmail.com>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "kis_layer_style_projection_plane.h"

#include "kis_global.h"
#include "kis_layer_style_filter_projection_plane.h"
#include "kis_layer_style_filter.h"
#include "psd.h"
#include <QByteArray>
#include "kis_layer_projection_plane.h"
#include "KisStrokeLayerStyleFilterProjectionPlane.h"
#include "kis_psd_layer_style.h"

#include "kis_ls_drop_shadow_filter.h"
#include "kis_ls_satin_filter.h"
#include "kis_ls_overlay_filter.h"
#include "kis_ls_stroke_filter.h"
#include "kis_ls_bevel_emboss_filter.h"
#include "kis_projection_leaf.h"
#include "kis_cached_paint_device.h"
#include "kis_painter.h"
#include "kis_ls_utils.h"
#include "KisLayerStyleKnockoutBlower.h"
#include "krita_utils.h"
#include "kis_asl_layer_style_serializer.h"
#include <QDomDocument>
#include <QHash>
#include <QSet>
#include <QTextStream>

struct Q_DECL_HIDDEN KisLayerStyleProjectionPlane::Private
{
    KisLayerProjectionPlaneWSP sourceProjectionPlane;

    QVector<KisLayerStyleFilterProjectionPlaneSP> stylesBefore;
    QVector<KisLayerStyleFilterProjectionPlaneSP> stylesAfter;
    QVector<KisLayerStyleFilterProjectionPlaneSP> stylesOverlay;
    // ImageStudio: one plane per Stroke copy, bottom copy first
    QVector<KisStrokeLayerStyleFilterProjectionPlaneSP> strokeStyles;

    KisCachedPaintDevice cachedPaintDevice;
    KisCachedSelection cachedSelection;
    KisLayer *sourceLayer = 0;


    KisPSDLayerStyleSP style;

    /**
     * ImageStudio: rendered effects that the current style no longer has
     * (turned off with their eye, or deleted), with the settings they were
     * rendered with. Turning an effect back on takes its old render instead
     * of drawing it again. A few at most: each holds a layer-sized result.
     */
    struct Retired {
        KisLayerStyleFilterProjectionPlaneSP plane;
        QString key;        // effect kind
        QString keySig;     // settings of all effects of that kind
        QString commonSig;  // settings shared by all effects
    };
    QList<Retired> retired;
    static const int maxRetired = 4;

    bool canHaveChildNodes = false;
    bool dependsOnLowerNodes = false;

    void initSourcePlane(KisLayer *sourceLayer) {
        KIS_SAFE_ASSERT_RECOVER_RETURN(sourceLayer);
        sourceProjectionPlane = sourceLayer->internalProjectionPlane();
        canHaveChildNodes = sourceLayer->projectionLeaf()->canHaveChildLayers();
        dependsOnLowerNodes = sourceLayer->projectionLeaf()->dependsOnLowerNodes();
        this->sourceLayer = sourceLayer;
    }

    QVector<KisLayerStyleFilterProjectionPlaneSP> allStyles() const {
        QVector<KisLayerStyleFilterProjectionPlaneSP> result;
        result << stylesBefore;
        result << stylesOverlay;
        Q_FOREACH (KisStrokeLayerStyleFilterProjectionPlaneSP plane, strokeStyles) {
            result << plane;
        }
        result << stylesAfter;
        return result;
    }

    bool hasOverlayStyles() const {
        Q_FOREACH (KisLayerStyleFilterProjectionPlaneSP plane, stylesOverlay) {
            if (!plane->isEmpty()) return true;
        }

        return false;
    }

    bool hasKnockoutStyles() const {
        Q_FOREACH (KisLayerStyleFilterProjectionPlaneSP plane, stylesBefore) {
            if (!plane->knockoutBlower()->isEmpty()) return true;
        }

        Q_FOREACH (KisLayerStyleFilterProjectionPlaneSP plane, stylesAfter) {
            if (!plane->knockoutBlower()->isEmpty()) return true;
        }

        Q_FOREACH (KisStrokeLayerStyleFilterProjectionPlaneSP plane, strokeStyles) {
            if (!plane->knockoutBlower()->isEmpty()) return true;
        }

        return false;
    }

    void applyComplexPlane(KisPainter *painter,
                           KisLayerStyleFilterProjectionPlaneSP plane,
                           const QRect &rect,
                           KisPaintDeviceSP originalClone);
};

KisLayerStyleProjectionPlane::KisLayerStyleProjectionPlane(KisLayer *sourceLayer)
    : m_d(new Private)
{
    KisPSDLayerStyleSP style = sourceLayer->layerStyle();

    KIS_ASSERT_RECOVER(style) {
        style = toQShared(new KisPSDLayerStyle());
    }

    init(sourceLayer, style);
}

KisLayerStyleProjectionPlane::KisLayerStyleProjectionPlane(const KisLayerStyleProjectionPlane &rhs, KisLayer *sourceLayer, KisPSDLayerStyleSP clonedStyle)
    : m_d(new Private)
{
    m_d->initSourcePlane(sourceLayer);
    m_d->style = clonedStyle;

    KIS_SAFE_ASSERT_RECOVER(m_d->style) {
        m_d->style = toQShared(new KisPSDLayerStyle());
    }

    Q_FOREACH (KisLayerStyleFilterProjectionPlaneSP plane, rhs.m_d->stylesBefore) {
        m_d->stylesBefore << toQShared(new KisLayerStyleFilterProjectionPlane(*plane, sourceLayer, m_d->style));
    }

    Q_FOREACH (KisLayerStyleFilterProjectionPlaneSP plane, rhs.m_d->stylesAfter) {
        m_d->stylesAfter << toQShared(new KisLayerStyleFilterProjectionPlane(*plane, sourceLayer, m_d->style));
    }

    Q_FOREACH (KisLayerStyleFilterProjectionPlaneSP plane, rhs.m_d->stylesOverlay) {
        m_d->stylesOverlay << toQShared(new KisLayerStyleFilterProjectionPlane(*plane, sourceLayer, m_d->style));
    }

    Q_FOREACH (KisStrokeLayerStyleFilterProjectionPlaneSP plane, rhs.m_d->strokeStyles) {
        m_d->strokeStyles << toQShared(new KisStrokeLayerStyleFilterProjectionPlane(*plane, sourceLayer, m_d->style));
    }
}

// for testing purposes only!
KisLayerStyleProjectionPlane::KisLayerStyleProjectionPlane(KisLayer *sourceLayer, KisPSDLayerStyleSP layerStyle)
    : m_d(new Private)
{
    init(sourceLayer, layerStyle);
}

void KisLayerStyleProjectionPlane::init(KisLayer *sourceLayer, KisPSDLayerStyleSP style)
{
    KIS_SAFE_ASSERT_RECOVER_RETURN(sourceLayer);
    m_d->initSourcePlane(sourceLayer);
    m_d->style = style;

    /**
     * ImageStudio: Drop Shadow, Inner Shadow, Stroke, Color Overlay and
     * Gradient Overlay can have several copies. Copy 0 is the top row in the
     * Layer Style dialog and is drawn above the others, so the planes of each
     * effect are added from the last copy to the first.
     */
    auto addPlane = [sourceLayer, style] (QVector<KisLayerStyleFilterProjectionPlaneSP> &planes,
                                          KisLayerStyleFilter *filter) {
        KisLayerStyleFilterProjectionPlane *plane =
            new KisLayerStyleFilterProjectionPlane(sourceLayer);
        plane->setStyle(filter, style);
        planes << toQShared(plane);
    };

    for (int i = style->dropShadowCount() - 1; i >= 0; i--) {
        addPlane(m_d->stylesBefore, new KisLsDropShadowFilter(KisLsDropShadowFilter::DropShadow, i));
    }

    addPlane(m_d->stylesAfter, new KisLsDropShadowFilter(KisLsDropShadowFilter::OuterGlow));

    for (int i = style->strokeCount() - 1; i >= 0; i--) {
        KisStrokeLayerStyleFilterProjectionPlane *stroke =
            new KisStrokeLayerStyleFilterProjectionPlane(sourceLayer);
        stroke->setStyle(new KisLsStrokeFilter(i), style);
        m_d->strokeStyles << toQShared(stroke);
    }

    addPlane(m_d->stylesAfter, new KisLsBevelEmbossFilter());

    addPlane(m_d->stylesOverlay, new KisLsOverlayFilter(KisLsOverlayFilter::Pattern));

    for (int i = style->gradientOverlayCount() - 1; i >= 0; i--) {
        addPlane(m_d->stylesOverlay, new KisLsOverlayFilter(KisLsOverlayFilter::Gradient, i));
    }

    for (int i = style->colorOverlayCount() - 1; i >= 0; i--) {
        addPlane(m_d->stylesOverlay, new KisLsOverlayFilter(KisLsOverlayFilter::Color, i));
    }

    addPlane(m_d->stylesOverlay, new KisLsSatinFilter());

    addPlane(m_d->stylesOverlay, new KisLsDropShadowFilter(KisLsDropShadowFilter::InnerGlow));

    for (int i = style->innerShadowCount() - 1; i >= 0; i--) {
        addPlane(m_d->stylesOverlay, new KisLsDropShadowFilter(KisLsDropShadowFilter::InnerShadow, i));
    }
}

KisLayerStyleProjectionPlane::~KisLayerStyleProjectionPlane()
{
}

KisAbstractProjectionPlaneSP KisLayerStyleProjectionPlane::factoryObject(KisLayer *sourceLayer)
{
    Q_ASSERT(sourceLayer);
    return toQShared(new KisLayerStyleProjectionPlane(sourceLayer));
}

QRect KisLayerStyleProjectionPlane::recalculate(const QRect& rect, KisNodeSP filthyNode, KisRenderPassFlags flags)
{
    KisAbstractProjectionPlaneSP sourcePlane = m_d->sourceProjectionPlane.toStrongRef();
    QRect result = rect;

    if (m_d->style->isEnabled()) {
        result = sourcePlane->recalculate(stylesNeedRect(rect), filthyNode, flags);

        Q_FOREACH (const KisAbstractProjectionPlaneSP plane, m_d->allStyles()) {
            plane->recalculate(rect, filthyNode, flags);
        }
    } else {
        result = sourcePlane->recalculate(rect, filthyNode, flags);
    }

    return result;
}

void KisLayerStyleProjectionPlane::Private::applyComplexPlane(KisPainter *painter,
                                                              KisLayerStyleFilterProjectionPlaneSP plane,
                                                              const QRect &rect,
                                                              KisPaintDeviceSP originalClone)
{
    if (plane->isEmpty()) return;

    if (!plane->knockoutBlower()->isEmpty()) {
        KisCachedPaintDevice::Guard d1(originalClone, cachedPaintDevice);
        KisPaintDeviceSP mergedStyle = d1.device();
        mergedStyle->makeCloneFromRough(originalClone, rect);

        KisPainter overlayPainter(mergedStyle);
        plane->apply(&overlayPainter, rect);
        plane->knockoutBlower()->apply(painter, mergedStyle, rect);

    } else {
        plane->apply(painter, rect);
    }
}

void KisLayerStyleProjectionPlane::apply(KisPainter *painter, const QRect &rect)
{
    KisLayerProjectionPlaneSP sourcePlane = m_d->sourceProjectionPlane.toStrongRef();

    if (m_d->style->isEnabled()) {
        if (m_d->hasOverlayStyles() || m_d->hasKnockoutStyles()) {
            KisCachedPaintDevice::Guard d1(painter->device(), m_d->cachedPaintDevice);
            KisPaintDeviceSP originalClone = d1.device();
            originalClone->makeCloneFromRough(painter->device(), rect);

            Q_FOREACH (const KisLayerStyleFilterProjectionPlaneSP plane, m_d->stylesBefore) {
                m_d->applyComplexPlane(painter, plane, rect, originalClone);
            }

            // ImageStudio: the top Stroke copy decides the threshold
            KritaUtils::ThresholdMode sourceThresholdMode = KritaUtils::ThresholdNone;
            for (int i = m_d->strokeStyles.size() - 1; i >= 0; i--) {
                if (!m_d->strokeStyles[i]->isEmpty()) {
                    sourceThresholdMode = m_d->strokeStyles[i]->sourcePlaneOpacityThresholdRequirement();
                    break;
                }
            }

            if (m_d->hasOverlayStyles()) {
                KisCachedSelection::Guard s1(m_d->cachedSelection);
                KisSelectionSP knockoutSelection = s1.selection();
                KisLsUtils::selectionFromAlphaChannel(m_d->sourceLayer->projection(), knockoutSelection, rect);

                KisCachedPaintDevice::Guard d2(painter->device(), m_d->cachedPaintDevice);
                KisPaintDeviceSP sourceProjection = d2.device();
                sourceProjection->makeCloneFromRough(painter->device(), rect);

                {
                    KisPainter overlayPainter(sourceProjection);
                    sourcePlane->applyMaxOutAlpha(&overlayPainter, rect, KritaUtils::ThresholdMaxOut);

                    Q_FOREACH (const KisAbstractProjectionPlaneSP plane, m_d->stylesOverlay) {
                        plane->apply(&overlayPainter, rect);
                    }
                }

                KritaUtils::thresholdOpacityAlpha8(knockoutSelection->pixelSelection(), rect, sourceThresholdMode);

                KisLayerStyleKnockoutBlower blower;
                blower.setKnockoutSelection(knockoutSelection);
                blower.apply(painter, sourceProjection, rect);

                blower.resetKnockoutSelection();
            } else {
                sourcePlane->applyMaxOutAlpha(painter, rect, sourceThresholdMode);
            }

            Q_FOREACH (KisStrokeLayerStyleFilterProjectionPlaneSP plane, m_d->strokeStyles) {
                if (!plane->isEmpty()) {
                    m_d->applyComplexPlane(painter, plane, rect, originalClone);
                }
            }

            Q_FOREACH (KisLayerStyleFilterProjectionPlaneSP plane, m_d->stylesAfter) {
                m_d->applyComplexPlane(painter, plane, rect, originalClone);
            }
        } else {
            Q_FOREACH (const KisAbstractProjectionPlaneSP plane, m_d->stylesBefore) {
                plane->apply(painter, rect);
            }

            sourcePlane->apply(painter, rect);

            Q_FOREACH (const KisAbstractProjectionPlaneSP plane, m_d->stylesAfter) {
                plane->apply(painter, rect);
            }
        }
    } else {
        sourcePlane->apply(painter, rect);
    }
}

KisPaintDeviceList KisLayerStyleProjectionPlane::getLodCapableDevices() const
{
    KisPaintDeviceList list;
    KisAbstractProjectionPlaneSP sourcePlane = m_d->sourceProjectionPlane.toStrongRef();

    if (m_d->style->isEnabled()) {
        Q_FOREACH (const KisAbstractProjectionPlaneSP plane, m_d->allStyles()) {
            list << plane->getLodCapableDevices();
        }

        list << sourcePlane->getLodCapableDevices();
    } else {
        list << sourcePlane->getLodCapableDevices();
    }

    return list;
}

QRect KisLayerStyleProjectionPlane::needRect(const QRect &rect, KisLayer::PositionToFilthy pos) const
{
    /**
     * Need rect should also be adjust for the layers that generate their 'original'
     * based on the contents of the underlying layers like KisAdjustmentLayer
     *
     * \see bug 390299
     */

    QRect needRect = rect;

    const bool adjustmentAboveDirty = m_d->dependsOnLowerNodes &&
        (pos & KisLayer::N_FILTHY || pos & KisLayer::N_ABOVE_FILTHY);

    if (m_d->style->isEnabled() && adjustmentAboveDirty) {
        needRect |= stylesNeedRect(rect);
    }

    KisAbstractProjectionPlaneSP sourcePlane = m_d->sourceProjectionPlane.toStrongRef();
    needRect = sourcePlane->needRect(needRect, pos);

    return needRect;
}

QRect KisLayerStyleProjectionPlane::changeRect(const QRect &rect, KisLayer::PositionToFilthy pos) const
{
    KisAbstractProjectionPlaneSP sourcePlane = m_d->sourceProjectionPlane.toStrongRef();
    QRect layerChangeRect = sourcePlane->changeRect(rect, pos);
    QRect changeRect = layerChangeRect;

    if (m_d->style->isEnabled() && !layerChangeRect.isEmpty()) {
        Q_FOREACH (const KisAbstractProjectionPlaneSP plane, m_d->allStyles()) {
            changeRect |= plane->changeRect(layerChangeRect, KisLayer::N_ABOVE_FILTHY);
        }
    }

    return changeRect;
}

QRect KisLayerStyleProjectionPlane::accessRect(const QRect &rect, KisLayer::PositionToFilthy pos) const
{
    KisAbstractProjectionPlaneSP sourcePlane = m_d->sourceProjectionPlane.toStrongRef();
    QRect accessRect = sourcePlane->accessRect(rect, pos);

    if (m_d->style->isEnabled()) {
        Q_FOREACH (const KisAbstractProjectionPlaneSP plane, m_d->allStyles()) {
            accessRect |= plane->accessRect(rect, KisLayer::N_ABOVE_FILTHY);
        }
    }

    return accessRect;
}

QRect KisLayerStyleProjectionPlane::needRectForOriginal(const QRect &rect) const
{
    /**
     * Need rect should also be adjust for the layers that generate their 'original'
     * based on the contents of the child layers like KisGroupLayer
     *
     * \see bug 366419
     */

    QRect needRect = rect;

    if (m_d->style->isEnabled()) {
        needRect |= stylesNeedRect(needRect);
    }

    KisAbstractProjectionPlaneSP sourcePlane = m_d->sourceProjectionPlane.toStrongRef();
    needRect = sourcePlane->needRectForOriginal(needRect);

    return needRect;
}

QRect KisLayerStyleProjectionPlane::tightUserVisibleBounds() const
{
    KisAbstractProjectionPlaneSP sourcePlane = m_d->sourceProjectionPlane.toStrongRef();
    QRect rect = sourcePlane->tightUserVisibleBounds();

    Q_FOREACH (const KisAbstractProjectionPlaneSP plane, m_d->allStyles()) {
        rect |= plane->tightUserVisibleBounds();
    }

    return rect;
}

QRect KisLayerStyleProjectionPlane::looseUserVisibleBounds() const
{
    KisAbstractProjectionPlaneSP sourcePlane = m_d->sourceProjectionPlane.toStrongRef();
    QRect rect = sourcePlane->looseUserVisibleBounds();

    Q_FOREACH (const KisAbstractProjectionPlaneSP plane, m_d->allStyles()) {
        rect |= plane->looseUserVisibleBounds();
    }

    return rect;
}

QRect KisLayerStyleProjectionPlane::stylesNeedRect(const QRect &rect) const
{
    QRect needRect = rect;

    Q_FOREACH (const KisAbstractProjectionPlaneSP plane, m_d->allStyles()) {
        needRect |= plane->needRect(rect, KisLayer::N_ABOVE_FILTHY);
    }

    return needRect;
}

namespace {

/**
 * ImageStudio: the style's XML split by effect ("DrSh", "FrFX", ...; the
 * "...Multi" lists count as their effect). Everything that isn't an effect
 * (patterns, scale, keep-original) goes under "". The master switch and the
 * style's name/id are left out: they don't change how an effect renders.
 */
QHash<QString, QString> effectSignatures(KisPSDLayerStyleSP style)
{
    QHash<QString, QString> result;
    if (!style) return result;

    static const QHash<QString, QString> multiKeys = {
        {"dropShadowMulti", "DrSh"}, {"innerShadowMulti", "IrSh"},
        {"solidFillMulti", "SoFi"}, {"gradientFillMulti", "GrFl"},
        {"frameFXMulti", "FrFX"}
    };
    static const QStringList effectKeys = {
        "DrSh", "IrSh", "OrGl", "IrGl", "ebbl", "ChFX", "SoFi", "GrFl", "patternFill", "FrFX"
    };

    KisAslLayerStyleSerializer serializer;
    serializer.setStyles(QVector<KisPSDLayerStyleSP>() << style);
    QDomDocument doc = serializer.formXmlDocument(true);

    QDomElement lefx;
    QList<QDomElement> stack;
    stack << doc.documentElement();
    while (!stack.isEmpty()) {
        QDomElement e = stack.takeLast();
        if (e.attribute("key") == "Lefx") {
            lefx = e;
            break;
        }
        for (QDomElement c = e.firstChildElement(); !c.isNull(); c = c.nextSiblingElement()) {
            stack << c;
        }
    }

    if (!lefx.isNull()) {
        for (QDomElement c = lefx.firstChildElement(); !c.isNull(); c = c.nextSiblingElement()) {
            QString key = c.attribute("key");
            if (key == "masterFXSwitch") continue;
            if (multiKeys.contains(key)) key = multiKeys.value(key);
            QString text;
            QTextStream stream(&text);
            c.save(stream, 0);
            result[effectKeys.contains(key) ? key : QString()] += text;
        }
        lefx.parentNode().removeChild(lefx);
    }

    // the rest: patterns, document mode... without the name and id
    stack.clear();
    stack << doc.documentElement();
    QList<QDomElement> drop;
    while (!stack.isEmpty()) {
        QDomElement e = stack.takeLast();
        const QString key = e.attribute("key");
        if (key == "Nm  " || key == "Idnt") {
            drop << e;
            continue;
        }
        for (QDomElement c = e.firstChildElement(); !c.isNull(); c = c.nextSiblingElement()) {
            stack << c;
        }
    }
    Q_FOREACH (QDomElement e, drop) {
        e.parentNode().removeChild(e);
    }

    // the serializer writes every contour as Linear: add the real tables
    auto lut = [] (const quint8 *table) {
        return QString::fromLatin1(QByteArray(reinterpret_cast<const char*>(table), PSD_LOOKUP_TABLE_SIZE).toHex());
    };
    if (style->satin()) {
        result["ChFX"] += "|contour:" + lut(style->satin()->contourLookupTable());
    }
    if (style->bevelAndEmboss()) {
        result["ebbl"] += "|contour:" + lut(style->bevelAndEmboss()->contourLookupTable());
        result["ebbl"] += "|gloss:" + lut(style->bevelAndEmboss()->glossContourLookupTable());
    }

    result[QString()] += doc.toString(0);
    result[QString()] += style->context()->keep_original ? "|keep" : "|nokeep";
    return result;
}

}

void KisLayerStyleProjectionPlane::adoptUnchangedEffects(const KisLayerStyleProjectionPlane &oldPlane)
{
    if (&oldPlane == this || !m_d->style) return;

    const QHash<QString, QString> oldSigs = effectSignatures(oldPlane.m_d->style);
    const QHash<QString, QString> newSigs = effectSignatures(m_d->style);

    const bool sameCommon = oldPlane.m_d->style &&
        oldSigs.value(QString()) == newSigs.value(QString());

    // the n-th plane of an effect in the old style <-> the n-th in the new
    QHash<QString, QList<KisLayerStyleFilterProjectionPlaneSP>> oldByKey;
    Q_FOREACH (KisLayerStyleFilterProjectionPlaneSP plane, oldPlane.m_d->allStyles()) {
        oldByKey[plane->styleKey()] << plane;
    }

    QSet<const KisLayerStyleFilterProjectionPlane*> taken;
    QVector<KisLayerStyleFilterProjectionPlaneSP> notAdopted;

    QHash<QString, int> used;
    Q_FOREACH (KisLayerStyleFilterProjectionPlaneSP plane, m_d->allStyles()) {
        const QString key = plane->styleKey();
        const int index = used[key]++;
        if (key.isEmpty()) continue;

        const QList<KisLayerStyleFilterProjectionPlaneSP> &candidates = oldByKey[key];
        if (!sameCommon || index >= candidates.size()) {
            notAdopted << plane;
            continue;
        }

        /**
         * Shadows and glows compare their settings themselves: a new
         * opacity, color, blend mode (or distance/angle of a plain Drop
         * Shadow) keeps the rendered mask, so dragging those sliders in the
         * Layer Style dialog doesn't blur the whole layer again. They also
         * see Contour changes, which the style XML leaves out.
         */
        const int verdict = plane->adoptRestyledResult(*candidates[index]);
        if (verdict == KisLayerStyleFilter::ReuseYes) {
            taken << candidates[index].data();
            continue;
        }
        if (verdict != KisLayerStyleFilter::ReuseUnknown || oldSigs.value(key) != newSigs.value(key)) {
            notAdopted << plane;
            continue;
        }
        plane->adoptRenderedResult(*candidates[index]);
        taken << candidates[index].data();
    }

    // ImageStudio: an effect turned back on takes the render it had before
    QList<Private::Retired> pool = oldPlane.m_d->retired;
    Q_FOREACH (KisLayerStyleFilterProjectionPlaneSP plane, notAdopted) {
        const QString key = plane->styleKey();
        for (int i = 0; i < pool.size(); i++) {
            const Private::Retired &r = pool[i];
            if (r.key == key &&
                r.keySig == newSigs.value(key) &&
                r.commonSig == newSigs.value(QString())) {

                plane->adoptRenderedResult(*r.plane);
                pool.removeAt(i);
                break;
            }
        }
    }

    // what the old style rendered and this one doesn't use is kept aside
    QList<Private::Retired> retired;
    if (oldPlane.m_d->style) {
        Q_FOREACH (KisLayerStyleFilterProjectionPlaneSP plane, oldPlane.m_d->allStyles()) {
            const QString key = plane->styleKey();
            if (key.isEmpty() || taken.contains(plane.data()) || plane->isEmpty()) continue;
            retired << Private::Retired{plane, key, oldSigs.value(key), oldSigs.value(QString())};
        }
    }
    retired << pool;
    while (retired.size() > Private::maxRetired) retired.removeLast();
    m_d->retired = retired;
}
