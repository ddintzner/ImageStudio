/*
 *  SPDX-FileCopyrightText: 2014 Dmitry Kazakov <dimula73@gmail.com>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef __KIS_GAUSSIAN_KERNEL_H
#define __KIS_GAUSSIAN_KERNEL_H

#include "kritaimage_export.h"
#include "kis_types.h"
#include "kis_convolution_painter.h"

#include <Eigen/Core>

class QRect;

class KRITAIMAGE_EXPORT KisGaussianKernel
{
public:
    static Eigen::Matrix<qreal, Eigen::Dynamic, Eigen::Dynamic>
        createHorizontalMatrix(qreal radius);

    static Eigen::Matrix<qreal, Eigen::Dynamic, Eigen::Dynamic>
        createVerticalMatrix(qreal radius);

    static KisConvolutionKernelSP
        createHorizontalKernel(qreal radius);

    static KisConvolutionKernelSP
        createVerticalKernel(qreal radius);

    static KisConvolutionKernelSP
        createUniform2DKernel(qreal xRadius, qreal yRadius);

    static qreal sigmaFromRadius(qreal radius);
    static int kernelSizeFromRadius(qreal radius);

    static void applyGaussian(KisPaintDeviceSP device,
                              const QRect& rect,
                              qreal xRadius, qreal yRadius,
                              const QBitArray &channelFlags,
                              KoUpdater *updater,
                              bool createTransaction = false,
                              KisConvolutionBorderOp borderOp = BORDER_REPEAT);

    static Eigen::Matrix<qreal, Eigen::Dynamic, Eigen::Dynamic> createLoGMatrix(qreal radius, qreal coeff, bool zeroCentered, bool includeWrappedArea);

    static void applyLoG(KisPaintDeviceSP device,
                         const QRect& rect,
                         qreal radius,
                         qreal coeff,
                         const QBitArray &channelFlags,
                         KoUpdater *progressUpdater);

    static void applyTightLoG(KisPaintDeviceSP device,
                              const QRect& rect,
                              qreal radius, qreal coeff,
                              const QBitArray &channelFlags,
                              KoUpdater *progressUpdater);


    /**
     * ImageStudio: Gaussian blur of a one-byte device (selections, the
     * masks layer styles work on) as three box blurs, whose cost doesn't
     * grow with the radius. A Drop Shadow of Size 120 is a 307 px kernel;
     * the FFT/convolution path took most of a 30 s re-render of a photo's
     * effects. The result matches a true Gaussian to within a few levels.
     * Reads outside \p rect like BORDER_IGNORE. Returns false (doing
     * nothing) when the device can't take the fast path; the caller then
     * uses applyGaussian().
     */
    static bool applyGaussianU8Fast(KisPaintDeviceSP device, const QRect &rect, qreal radius);

    /**
     * ImageStudio: Filter > Blur > Gaussian Blur on a layer mask, a
     * selection or a grayscale image. The mask reaches the filter as an
     * opaque Gray+Alpha 8-bit copy; the FFT path built a 2D kernel (about
     * 300 x 300 for radius 165) and transformed every patch of the layer
     * with it, which took seconds. Three box blurs per axis cost the same
     * for any radius. Handles one-byte devices and Gray+Alpha 8-bit
     * devices that are fully opaque in the area read; edges like
     * BORDER_REPEAT. Returns false (doing nothing) otherwise, or for small
     * kernels where the regular path is exact and already cheap.
     */
    static bool applyGaussianGray8Fast(KisPaintDeviceSP device, const QRect &rect,
                                       qreal xRadius, qreal yRadius,
                                       const QBitArray &channelFlags);

    static Eigen::Matrix<qreal, Eigen::Dynamic, Eigen::Dynamic> createDilateMatrix(qreal radius);

    static void applyDilate(KisPaintDeviceSP device,
                            const QRect& rect,
                            qreal radius,
                            const QBitArray &channelFlags,
                            KoUpdater *progressUpdater,
                            bool createTransaction = false);

    static void applyErodeU8(KisPaintDeviceSP device,
                             const QRect& rect,
                             qreal radius,
                             const QBitArray &channelFlags,
                             KoUpdater *progressUpdater,
                             bool createTransaction = false);
};

#endif /* __KIS_GAUSSIAN_KERNEL_H */
