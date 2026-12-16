/*
 *  SPDX-FileCopyrightText: 2015 Dmitry Kazakov <dimula73@gmail.com>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef __KIS_LS_UTILS_H
#define __KIS_LS_UTILS_H

#include "kis_types.h"
#include "kritaimage_export.h"

#include "kis_lod_transform.h"
#include <KoPattern.h>
#include <resources/KoAbstractGradient.h>
#include "psd.h"

struct psd_layer_effects_context;
class psd_layer_effects_shadow_base;
struct psd_layer_effects_overlay_base;
class KisLayerStyleFilterEnvironment;

class KisMultipleProjection;
class KisCachedSelection;


namespace KisLsUtils
{

    QRect growSelectionUniform(KisPixelSelectionSP selection, int growSize, const QRect &applyRect);

    /**
     * ImageStudio: for every pixel of a w x h mask (row-major, nonzero =
     * inside the set), the largest radius r in [-1, maxRadius] such that the
     * disk of radius r around the pixel lies inside the set; -1 for pixels
     * outside it. The disk is the one KisGrowSelectionFilter and
     * KisShrinkSelectionFilter use (computeBorder), so a binary erosion by r
     * keeps exactly the pixels with result >= r. Pixels beyond the mask
     * count as inside when \p outsideInSet is true. Cost: about
     * min(result, maxRadius) steps per pixel instead of one shrink pass per
     * radius.
     */
    KRITAIMAGE_EXPORT void inscribedDiskRadii(const quint8 *mask, int w, int h,
                                              bool outsideInSet, int maxRadius,
                                              qint16 *result);

    /**
     * ImageStudio: Bevel & Emboss's shape ramp in one go. Same as painting,
     * for i = 0..size-1, the selection grown by (initialSize - i - 1) with
     * selectedness (i + 1) / size (or (size - i - 1) / size when \p invert)
     * into \p dst with COMPOSITE_COPY, the way the classic code did with one
     * grow/shrink pass per step. Exact for hard-edged shapes; soft
     * (antialiased or feathered) edges are interpolated between the
     * radii where the shape is fully in and fully out.
     */
    void paintBevelRamp(KisPixelSelectionSP src, KisPixelSelectionSP dst,
                        const QRect &applyRect, int size, int initialSize, bool invert);

    KRITAIMAGE_EXPORT void selectionFromAlphaChannel(KisPaintDeviceSP srcDevice,
                                                        KisSelectionSP dstSelection,
                                                        const QRect &srcRect);

    void findEdge(KisPixelSelectionSP selection, const QRect &applyRect, const bool edgeHidden);
    QRect growRectFromRadius(const QRect &rc, qreal radius);

    /**
     * ImageStudio: the Gaussian radius that gives the softness of a classic
     * editor's Size/Choke/Spread blur of \p size pixels. Measured against
     * shadows rendered by the classic editor: its edge blur is a Gaussian
     * with sigma = 0.42 * size, while KisGaussianKernel uses
     * sigma = 0.3 * radius + 0.3, so passing the size directly made every
     * shadow and glow about 30% shorter and fainter.
     */
    qreal psBlurRadius(qreal size);

    /// ImageStudio: a copy of a stop gradient resampled with the classic
    /// editor's Method (Perceptual / Linear / Smooth); Classic returns it as is
    KoAbstractGradientSP gradientWithMethod(KoAbstractGradientSP gradient, psd_gradient_method method);
    void applyGaussianWithTransaction(KisPixelSelectionSP selection,
                                      const QRect &applyRect,
                                      qreal radius);

    static const int FULL_PERCENT_RANGE = 100;
    void adjustRange(KisPixelSelectionSP selection, const QRect &applyRect, const int range);

    void applyContourCorrection(KisPixelSelectionSP selection,
                                const QRect &applyRect,
                                const quint8 *lookup_table,
                                bool antiAliased,
                                bool edgeHidden);

    extern const int noiseNeedBorder;

    void applyNoise(KisPixelSelectionSP selection,
                    const QRect &applyRect,
                    int noise,
                    const psd_layer_effects_context *context,
                    KisLayerStyleFilterEnvironment *env);

    void knockOutSelection(KisPixelSelectionSP selection,
                           KisPixelSelectionSP knockOutSelection,
                           const QRect &srcRect,
                           const QRect &dstRect,
                           const QRect &totalNeedRect,
                           const bool knockOutInverted);

    void fillPattern(KisPaintDeviceSP fillDevice,
                     const QRect &applyRect,
                     KisLayerStyleFilterEnvironment *env,
                     int scale,
                     KoPatternSP pattern,
                     int horizontalPhase,
                     int verticalPhase,
                     bool alignWithLayer);

    void fillOverlayDevice(KisPaintDeviceSP fillDevice,
                           const QRect &applyRect,
                           const psd_layer_effects_overlay_base *config,
                           KisResourcesInterfaceSP resourcesInterface,
                           KisLayerStyleFilterEnvironment *env);

    void applyFinalSelection(const QString &projectionId,
                             KisSelectionSP baseSelection,
                             KisPaintDeviceSP srcDevice,
                             KisMultipleProjection *dst,
                             const QRect &srcRect,
                             const QRect &dstRect,
                             const psd_layer_effects_context *context,
                             const psd_layer_effects_shadow_base *config, KisResourcesInterfaceSP resourcesInterface,
                             const KisLayerStyleFilterEnvironment *env);

    bool checkEffectEnabled(const psd_layer_effects_shadow_base *config, KisMultipleProjection *dst);

    template<class ConfigStruct>
    struct LodWrapper
    {
        LodWrapper(int lod,
                   const ConfigStruct *srcStruct)

            {
                if (lod > 0) {
                    storage.reset(new ConfigStruct(*srcStruct));

                    const qreal lodScale = KisLodTransform::lodToScale(lod);
                    storage->scaleLinearSizes(lodScale);

                    config = storage.data();
                } else {
                    config = srcStruct;
                }
            }

        const ConfigStruct *config;

    private:
        QScopedPointer<ConfigStruct> storage;
    };

}

#endif /* __KIS_LS_UTILS_H */
