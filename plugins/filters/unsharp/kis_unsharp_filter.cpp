/*
 * This file is part of Krita
 *
 * SPDX-FileCopyrightText: 2006 Cyrille Berger <cberger@cberger.net>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "kis_unsharp_filter.h"
#include <QBitArray>

#include <kis_mask_generator.h>
#include <kis_convolution_kernel.h>
#include <kis_convolution_painter.h>
#include <kis_gaussian_kernel.h>
#include <filter/kis_filter_category_ids.h>
#include <filter/kis_filter_configuration.h>
#include <kis_processing_information.h>
#include <KoProgressUpdater.h>
#include <KoUpdater.h>
#include <KoConvolutionOp.h>
#include <kis_paint_device.h>
#include "kis_lod_transform.h"

#include "kis_wdg_unsharp.h"
#include "ui_wdgunsharp.h"
#include "KoColorSpaceTraits.h"
#include <KisSequentialIteratorProgress.h>


KisUnsharpFilter::KisUnsharpFilter() : KisFilter(id(), FiltersCategoryEnhanceId, i18n("&Unsharp Mask..."))
{
    setSupportsPainting(true);
    setSupportsAdjustmentLayers(true);
    setSupportsThreading(true);

    /**
     * Officially Unsharp Mask doesn't support LoD, because it
     * generates subtle artifacts when the unsharp radius is smaller
     * than current zoom level. But LoD devices can still appear when
     * the filter is used in Adjustment Layer. So the actual LoD is
     * still counted on.
     */
    setSupportsLevelOfDetail(false);
    setColorSpaceIndependence(FULLY_INDEPENDENT);
}

KisConfigWidget * KisUnsharpFilter::createConfigurationWidget(QWidget* parent, const KisPaintDeviceSP, bool) const
{
    return new KisWdgUnsharp(parent);
}

KisFilterConfigurationSP KisUnsharpFilter::defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const
{
    KisFilterConfigurationSP config = factoryConfiguration(resourcesInterface);
    config->setProperty("halfSize", 1);
    config->setProperty("amount", 0.5);
    config->setProperty("threshold", 0);
    config->setProperty("lightnessOnly", false);  // ImageStudio: PS sharpens every channel
    return config;
}

void KisUnsharpFilter::processImpl(KisPaintDeviceSP device,
                                   const QRect& applyRect,
                                   const KisFilterConfigurationSP config,
                                   KoUpdater* progressUpdater
                                   ) const
{

    QPointer<KoUpdater> filterUpdater = 0;
    QPointer<KoUpdater> convolutionUpdater = 0;
    QScopedPointer<KoProgressUpdater> updater;

    if (progressUpdater) {
        updater.reset(new KoProgressUpdater(progressUpdater));
        updater->start(100, i18n("Unsharp Mask"));
        // Two sub-sub tasks that each go from 0 to 100.
        convolutionUpdater = updater->startSubtask();
        filterUpdater = updater->startSubtask();
    }

    KIS_SAFE_ASSERT_RECOVER_RETURN(config);

    QVariant value;

    KisLodTransformScalar t(device);

    const qreal halfSize = t.scale(config->getProperty("halfSize", value) ? value.toDouble() : 1.0);
    const qreal amount = (config->getProperty("amount", value)) ? value.toDouble() : 0.5;
    const uint threshold = (config->getProperty("threshold", value)) ? value.toUInt() : 0;
    const uint lightnessOnly = (config->getProperty("lightnessOnly", value)) ? value.toBool() : true;

    QBitArray channelFlags = config->channelFlags();
    KisGaussianKernel::applyGaussian(device, applyRect,
                                     halfSize, halfSize,
                                     channelFlags,
                                     convolutionUpdater);

    qreal weights[2];
    qreal factor = 128;

    weights[0] = factor * (1. + amount);
    weights[1] = -factor * amount;

    if (lightnessOnly) {
        processLightnessOnly(device, applyRect, threshold, weights, factor, channelFlags, filterUpdater);
    } else {
        processRaw(device, applyRect, threshold, weights, factor, channelFlags, filterUpdater);
    }
}

void KisUnsharpFilter::processRaw(KisPaintDeviceSP device,
                                  const QRect &rect,
                                  quint8 threshold,
                                  qreal weights[2],
                                  qreal factor,
                                  const QBitArray &channelFlags,
                                  KoUpdater *progressUpdater) const
{
    const KoColorSpace *cs = device->colorSpace();
    const int pixelSize = cs->pixelSize();
    KoConvolutionOp * convolutionOp = cs->convolutionOp();

    quint8 *colors[2];
    colors[0] = new quint8[pixelSize];
    colors[1] = new quint8[pixelSize];

    KisSequentialIteratorProgress dstIt(device, rect, progressUpdater);

    while (dstIt.nextPixel()) {
        quint8 diff = 0;
        if (threshold == 1) {
            if (memcmp(dstIt.oldRawData(), dstIt.rawDataConst(), cs->pixelSize()) == 0) {
                diff = 1;
            }
        }
        else {
            diff = cs->difference(dstIt.oldRawData(), dstIt.rawDataConst());
        }

        if (diff >= threshold) {
            memcpy(colors[0], dstIt.oldRawData(), pixelSize);
            memcpy(colors[1], dstIt.rawDataConst(), pixelSize);
            convolutionOp->convolveColors(colors, weights, dstIt.rawData(), factor, 0, 2, channelFlags);
        } else {
            memcpy(dstIt.rawData(), dstIt.oldRawData(), pixelSize);
        }
    }

    delete[] colors[0];
    delete[] colors[1];
}

void KisUnsharpFilter::processLightnessOnly(KisPaintDeviceSP device,
                                            const QRect &rect,
                                            quint8 threshold,
                                            qreal weights[2],
                                            qreal factor,
                                            const QBitArray & /*channelFlags*/,
                                            KoUpdater *progressUpdater) const
{
    const KoColorSpace *cs = device->colorSpace();
    const int pixelSize = cs->pixelSize();

    const int posL = 0;
    const int posAlpha = 3;

    const qreal factorInv = 1.0 / factor;

    /**
     * ImageStudio: convert whole runs of pixels to Lab at once. The old
     * code converted every pixel on its own (three color-transform calls
     * per pixel), which made Unsharp Mask several times slower than a
     * blur of the same size.
     */
    QVector<quint16> labOld;
    QVector<quint16> labBlurred;
    QVector<quint8> keepOld;

    KisSequentialIteratorProgress dstIt(device, rect, progressUpdater);

    int numConseqPixels = dstIt.nConseqPixels();
    while (dstIt.nextPixels(numConseqPixels)) {
        numConseqPixels = dstIt.nConseqPixels();

        const quint8 *oldPtr = dstIt.oldRawData();
        quint8 *dstPtr = dstIt.rawData();

        if (labOld.size() < numConseqPixels * 4) {
            labOld.resize(numConseqPixels * 4);
            labBlurred.resize(numConseqPixels * 4);
            keepOld.resize(numConseqPixels);
        }

        cs->toLabA16(oldPtr, reinterpret_cast<quint8*>(labOld.data()), numConseqPixels);
        cs->toLabA16(dstPtr, reinterpret_cast<quint8*>(labBlurred.data()), numConseqPixels);

        bool anyKept = false;
        for (int i = 0; i < numConseqPixels; i++) {
            const bool keep = threshold > 0 &&
                cs->differenceA(oldPtr + i * pixelSize, dstPtr + i * pixelSize) < threshold;
            keepOld[i] = keep;
            anyKept |= keep;
            if (keep) continue;

            quint16 *src = labOld.data() + 4 * i;
            const quint16 *blurred = labBlurred.data() + 4 * i;

            qint32 valueL = (src[posL] * weights[0] + blurred[posL] * weights[1]) * factorInv;
            src[posL] = CLAMP(valueL,
                              KoColorSpaceMathsTraits<quint16>::min,
                              KoColorSpaceMathsTraits<quint16>::max);

            qint32 valueAlpha = (src[posAlpha] * weights[0] + blurred[posAlpha] * weights[1]) * factorInv;
            src[posAlpha] = CLAMP(valueAlpha,
                                  KoColorSpaceMathsTraits<quint16>::min,
                                  KoColorSpaceMathsTraits<quint16>::max);
        }

        cs->fromLabA16(reinterpret_cast<const quint8*>(labOld.data()), dstPtr, numConseqPixels);

        if (anyKept) {
            // pixels under the threshold keep their exact old bytes
            for (int i = 0; i < numConseqPixels; i++) {
                if (keepOld[i]) {
                    memcpy(dstPtr + i * pixelSize, oldPtr + i * pixelSize, pixelSize);
                }
            }
        }
    }
}

bool KisUnsharpFilter::supportsLevelOfDetail(const KisFilterConfigurationSP config, int lod) const
{
    /**
     * ImageStudio: allow the fast low-resolution preview when the radius
     * still covers at least two pixels at that resolution. The artifacts
     * mentioned in the constructor only show up for tiny radii.
     */
    if (!config) return false;
    QVariant value;
    const qreal halfSize = config->getProperty("halfSize", value) ? value.toDouble() : 1.0;
    return KisLodTransformScalar(lod).scale(halfSize) >= 2.0;
}

QRect KisUnsharpFilter::neededRect(const QRect & rect, const KisFilterConfigurationSP config, int lod) const
{
    KisLodTransformScalar t(lod);

    QVariant value;
    const qreal halfSize = t.scale(config->getProperty("halfSize", value) ? value.toDouble() : 1.0);

    return rect.adjusted(-halfSize * 2, -halfSize * 2, halfSize * 2, halfSize * 2);
}

QRect KisUnsharpFilter::changedRect(const QRect & rect, const KisFilterConfigurationSP config, int lod) const
{
    KisLodTransformScalar t(lod);

    QVariant value;
    const qreal halfSize = t.scale(config->getProperty("halfSize", value) ? value.toDouble() : 1.0);

    return rect.adjusted( -halfSize, -halfSize, halfSize, halfSize);
}
