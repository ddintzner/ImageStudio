/*
 *  SPDX-FileCopyrightText: 2014 Dmitry Kazakov <dimula73@gmail.com>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "kis_gaussian_kernel.h"

#include "kis_global.h"
#include "kis_convolution_kernel.h"
#include <kis_convolution_painter.h>
#include <kis_transaction.h>
#include <QRect>
#include "KoColorSpace.h"
#include "kis_default_bounds.h"
#include "kis_paint_device.h"
#include <QVector>
#include <cmath>
#include <cstring>
#include "kis_iterator_ng.h"


qreal KisGaussianKernel::sigmaFromRadius(qreal radius)
{
    return 0.3 * radius + 0.3;
}

int KisGaussianKernel::kernelSizeFromRadius(qreal radius)
{
    return 6 * ceil(sigmaFromRadius(radius)) + 1;
}


Eigen::Matrix<qreal, Eigen::Dynamic, Eigen::Dynamic>
KisGaussianKernel::createHorizontalMatrix(qreal radius)
{
    int kernelSize = kernelSizeFromRadius(radius);
    Eigen::Matrix<qreal, Eigen::Dynamic, Eigen::Dynamic> matrix(1, kernelSize);

    const qreal sigma = sigmaFromRadius(radius);
    const qreal multiplicand = 1 / (sqrt(2 * M_PI * sigma * sigma));
    const qreal exponentMultiplicand = 1 / (2 * sigma * sigma);

    /**
     * The kernel size should always be odd, then the position of the
     * central pixel can be easily calculated
     */
    KIS_ASSERT_RECOVER_NOOP(kernelSize & 0x1);
    const int center = kernelSize / 2;

    for (int x = 0; x < kernelSize; x++) {
        qreal xDistance = center - x;
        matrix(0, x) = multiplicand * exp( -xDistance * xDistance * exponentMultiplicand );
    }

    return matrix;
}

Eigen::Matrix<qreal, Eigen::Dynamic, Eigen::Dynamic>
KisGaussianKernel::createVerticalMatrix(qreal radius)
{
    int kernelSize = kernelSizeFromRadius(radius);
    Eigen::Matrix<qreal, Eigen::Dynamic, Eigen::Dynamic> matrix(kernelSize, 1);

    const qreal sigma = sigmaFromRadius(radius);
    const qreal multiplicand = 1 / (sqrt(2 * M_PI * sigma * sigma));
    const qreal exponentMultiplicand = 1 / (2 * sigma * sigma);

    /**
     * The kernel size should always be odd, then the position of the
     * central pixel can be easily calculated
     */
    KIS_ASSERT_RECOVER_NOOP(kernelSize & 0x1);
    const int center = kernelSize / 2;

    for (int y = 0; y < kernelSize; y++) {
        qreal yDistance = center - y;
        matrix(y, 0) = multiplicand * exp( -yDistance * yDistance * exponentMultiplicand );
    }

    return matrix;
}

KisConvolutionKernelSP
KisGaussianKernel::createHorizontalKernel(qreal radius)
{
    Eigen::Matrix<qreal, Eigen::Dynamic, Eigen::Dynamic> matrix = createHorizontalMatrix(radius);
    return KisConvolutionKernel::fromMatrix(matrix, 0, matrix.sum());
}

KisConvolutionKernelSP
KisGaussianKernel::createVerticalKernel(qreal radius)
{
    Eigen::Matrix<qreal, Eigen::Dynamic, Eigen::Dynamic> matrix = createVerticalMatrix(radius);
    return KisConvolutionKernel::fromMatrix(matrix, 0, matrix.sum());
}

KisConvolutionKernelSP
KisGaussianKernel::createUniform2DKernel(qreal xRadius, qreal yRadius)
{
    Eigen::Matrix<qreal, Eigen::Dynamic, Eigen::Dynamic> h = createHorizontalMatrix(xRadius);
    Eigen::Matrix<qreal, Eigen::Dynamic, Eigen::Dynamic> v = createVerticalMatrix(yRadius);

    Eigen::Matrix<qreal, Eigen::Dynamic, Eigen::Dynamic> uni = v * h;
    return KisConvolutionKernel::fromMatrix(uni, 0, uni.sum());
}



// ImageStudio: fast paths for one-byte devices (layer styles)
namespace {

bool fastU8PathAllowed(KisPaintDeviceSP device)
{
    return device && device->colorSpace()->pixelSize() == 1 &&
        !(device->defaultBounds()->wrapAroundMode() && device->supportsWraproundMode());
}

/**
 * Reads \p rc into a row-major buffer. With \p clampTo valid, pixels
 * outside it repeat its nearest edge pixel (BORDER_REPEAT of the
 * convolution painter); otherwise the device is read as is.
 */
QVector<quint8> readU8(KisPaintDeviceSP device, const QRect &rc, const QRect &clampTo)
{
    QVector<quint8> buf(rc.width() * rc.height());
    const QRect a = clampTo.isValid() ? (rc & clampTo) : rc;
    if (a == rc || a.isEmpty()) {
        device->readBytes(buf.data(), rc);
        return buf;
    }

    QVector<quint8> tmp(a.width() * a.height());
    device->readBytes(tmp.data(), a);

    QVector<int> cols(rc.width());
    for (int x = 0; x < rc.width(); x++) {
        cols[x] = qBound(a.left(), rc.left() + x, a.right()) - a.left();
    }
    for (int y = 0; y < rc.height(); y++) {
        const int sy = qBound(a.top(), rc.top() + y, a.bottom()) - a.top();
        const quint8 *src = tmp.constData() + sy * a.width();
        quint8 *dst = buf.data() + y * rc.width();
        for (int x = 0; x < rc.width(); x++) {
            dst[x] = src[cols[x]];
        }
    }
    return buf;
}

// box widths (odd) of n box blurs that together approximate a Gaussian
QVector<int> boxesForGauss(qreal sigma, int n)
{
    const qreal wIdeal = std::sqrt(12.0 * sigma * sigma / n + 1.0);
    int wl = int(std::floor(wIdeal));
    if (wl % 2 == 0) wl--;
    wl = qMax(1, wl);
    const int wu = wl + 2;
    const qreal mIdeal = (12.0 * sigma * sigma - n * wl * wl - 4.0 * n * wl - 3.0 * n) / (-4.0 * wl - 4.0);
    const int m = qRound(mIdeal);

    QVector<int> sizes;
    for (int i = 0; i < n; i++) {
        sizes << (i < m ? wl : wu);
    }
    return sizes;
}

// one horizontal box pass of radius r; edges repeat (they lie in the margin)
void boxBlurH(const float *src, float *dst, int w, int h, int r)
{
    const float inv = 1.0f / float(2 * r + 1);
    const int last = w - 1;
    for (int y = 0; y < h; y++) {
        const float *s = src + qint64(y) * w;
        float *d = dst + qint64(y) * w;
        double acc = 0.0;
        for (int k = -r; k <= r; k++) {
            acc += s[qBound(0, k, last)];
        }
        for (int x = 0; x < w; x++) {
            d[x] = float(acc) * inv;
            acc += s[qMin(x + r + 1, last)] - s[qMax(x - r, 0)];
        }
    }
}

// one vertical box pass, walking rows so memory is read in order
void boxBlurV(const float *src, float *dst, int w, int h, int r)
{
    const float inv = 1.0f / float(2 * r + 1);
    const int last = h - 1;
    QVector<double> acc(w, 0.0);
    double *a = acc.data();
    for (int k = -r; k <= r; k++) {
        const float *s = src + qint64(qBound(0, k, last)) * w;
        for (int x = 0; x < w; x++) a[x] += s[x];
    }
    for (int y = 0; y < h; y++) {
        float *d = dst + qint64(y) * w;
        for (int x = 0; x < w; x++) d[x] = float(a[x]) * inv;
        const float *add = src + qint64(qMin(y + r + 1, last)) * w;
        const float *sub = src + qint64(qMax(y - r, 0)) * w;
        for (int x = 0; x < w; x++) a[x] += double(add[x]) - double(sub[x]);
    }
}

}

bool KisGaussianKernel::applyGaussianU8Fast(KisPaintDeviceSP device, const QRect &rect, qreal radius)
{
    if (!fastU8PathAllowed(device) || rect.isEmpty() || radius <= 0.0) return false;

    // small kernels: the regular path is exact and already cheap
    if (kernelSizeFromRadius(radius) < 25) return false;

    const QVector<int> boxes = boxesForGauss(sigmaFromRadius(radius), 3);
    int margin = 0;
    Q_FOREACH (int b, boxes) margin += b / 2;

    const QRect readRect = rect.adjusted(-margin, -margin, margin, margin);
    const int w = readRect.width();
    const int h = readRect.height();

    const QVector<quint8> src = readU8(device, readRect, QRect());
    QVector<float> bufA(w * h);
    QVector<float> bufB(w * h);
    for (int i = 0; i < src.size(); i++) bufA[i] = src[i];

    float *a = bufA.data();
    float *b = bufB.data();
    Q_FOREACH (int box, boxes) {
        boxBlurH(a, b, w, h, box / 2);
        std::swap(a, b);
    }
    Q_FOREACH (int box, boxes) {
        boxBlurV(a, b, w, h, box / 2);
        std::swap(a, b);
    }

    QVector<quint8> out(rect.width() * rect.height());
    for (int y = 0; y < rect.height(); y++) {
        const float *s = a + qint64(y + margin) * w + margin;
        quint8 *d = out.data() + y * rect.width();
        for (int x = 0; x < rect.width(); x++) {
            d[x] = quint8(qBound(0, int(s[x] + 0.5f), 255));
        }
    }
    device->writeBytes(out.constData(), rect);
    return true;
}

bool KisGaussianKernel::applyGaussianGray8Fast(KisPaintDeviceSP device, const QRect &rect,
                                               qreal xRadius, qreal yRadius,
                                               const QBitArray &channelFlags)
{
    if (!device || rect.isEmpty()) return false;
    if (device->defaultBounds()->wrapAroundMode() && device->supportsWraproundMode()) return false;
    if (xRadius <= 0.0 && yRadius <= 0.0) return false;

    const KoColorSpace *cs = device->colorSpace();
    const int pixelSize = cs->pixelSize();
    const bool grayAlpha = pixelSize == 2 && cs->id() == QLatin1String("GRAYA");
    if (pixelSize != 1 && !grayAlpha) return false;

    for (int i = 0; i < channelFlags.size(); i++) {
        if (!channelFlags.testBit(i)) return false;
    }

    // small kernels: the regular path is exact and already cheap
    const int kx = xRadius > 0.0 ? kernelSizeFromRadius(xRadius) : 1;
    const int ky = yRadius > 0.0 ? kernelSizeFromRadius(yRadius) : 1;
    if (qMax(kx, ky) < 25) return false;

    const QVector<int> boxesX = xRadius > 0.0 ? boxesForGauss(sigmaFromRadius(xRadius), 3) : QVector<int>();
    const QVector<int> boxesY = yRadius > 0.0 ? boxesForGauss(sigmaFromRadius(yRadius), 3) : QVector<int>();
    int marginX = 0;
    int marginY = 0;
    Q_FOREACH (int b, boxesX) marginX += b / 2;
    Q_FOREACH (int b, boxesY) marginY += b / 2;

    const QRect readRect = rect.adjusted(-marginX, -marginY, marginX, marginY);
    const int w = readRect.width();
    const int h = readRect.height();

    // BORDER_REPEAT, like the convolution painter: pixels outside the
    // image (or outside the device's content, for a free device) repeat
    // the nearest edge pixel
    QRect dataRect = rect | device->defaultBounds()->bounds();
    if (device->defaultBounds()->bounds() == KisDefaultBounds().bounds()) {
        dataRect = rect | device->exactBounds();
    }
    const QRect a = readRect & dataRect;
    if (a.isEmpty()) return false;

    QVector<float> bufA(qint64(w) * h);
    {
        /**
         * Patches of one layer are blurred at the same time and write into
         * the same device, so read the pixels as they were when the
         * filter's transaction began (like the convolution workers do),
         * not a neighbour's already blurred margin.
         */
        QVector<quint8> raw(qint64(a.width()) * a.height() * pixelSize);
        {
            KisHLineConstIteratorSP it = device->createHLineConstIteratorNG(a.x(), a.y(), a.width());
            for (int y = 0; y < a.height(); y++) {
                quint8 *dst = raw.data() + qint64(y) * a.width() * pixelSize;
                int x = 0;
                while (x < a.width()) {
                    const int n = qMin(it->nConseqPixels(), a.width() - x);
                    memcpy(dst + x * pixelSize, it->oldRawData(), size_t(n) * pixelSize);
                    x += n;
                    it->nextPixels(n);
                }
                it->nextRow();
            }
        }

        if (grayAlpha) {
            // only opaque Gray+Alpha (a converted mask) is a plain plane
            for (qint64 i = 1; i < raw.size(); i += 2) {
                if (raw[i] != 255) return false;
            }
        }

        QVector<int> cols(w);
        for (int x = 0; x < w; x++) {
            cols[x] = qBound(a.left(), readRect.left() + x, a.right()) - a.left();
        }
        for (int y = 0; y < h; y++) {
            const int sy = qBound(a.top(), readRect.top() + y, a.bottom()) - a.top();
            const quint8 *src = raw.constData() + qint64(sy) * a.width() * pixelSize;
            float *dst = bufA.data() + qint64(y) * w;
            for (int x = 0; x < w; x++) {
                dst[x] = src[cols[x] * pixelSize];
            }
        }
    }

    QVector<float> bufB(qint64(w) * h);
    float *pa = bufA.data();
    float *pb = bufB.data();
    Q_FOREACH (int box, boxesX) {
        boxBlurH(pa, pb, w, h, box / 2);
        std::swap(pa, pb);
    }
    Q_FOREACH (int box, boxesY) {
        boxBlurV(pa, pb, w, h, box / 2);
        std::swap(pa, pb);
    }

    QVector<quint8> out(qint64(rect.width()) * rect.height() * pixelSize);
    for (int y = 0; y < rect.height(); y++) {
        const float *s = pa + qint64(y + marginY) * w + marginX;
        quint8 *d = out.data() + qint64(y) * rect.width() * pixelSize;
        for (int x = 0; x < rect.width(); x++) {
            const quint8 v = quint8(qBound(0, int(s[x] + 0.5f), 255));
            if (grayAlpha) {
                d[2 * x] = v;
                d[2 * x + 1] = 255;
            } else {
                d[x] = v;
            }
        }
    }
    device->writeBytes(out.constData(), rect);
    return true;
}

void KisGaussianKernel::applyGaussian(KisPaintDeviceSP device,
                                      const QRect& rect,
                                      qreal xRadius, qreal yRadius,
                                      const QBitArray &channelFlags,
                                      KoUpdater *progressUpdater,
                                      bool createTransaction,
                                      KisConvolutionBorderOp borderOp)
{
    QPoint srcTopLeft = rect.topLeft();


    if (KisConvolutionPainter::supportsFFTW()) {
        KisConvolutionPainter painter(device, KisConvolutionPainter::FFTW);
        painter.setChannelFlags(channelFlags);
        painter.setProgress(progressUpdater);

        KisConvolutionKernelSP kernel2D = KisGaussianKernel::createUniform2DKernel(xRadius, yRadius);

        QScopedPointer<KisTransaction> transaction;
        if (createTransaction && painter.needsTransaction(kernel2D)) {
            transaction.reset(new KisTransaction(device));
        }

        painter.applyMatrix(kernel2D, device, srcTopLeft, srcTopLeft, rect.size(), borderOp);

    } else if (xRadius > 0.0 && yRadius > 0.0) {
        KisPaintDeviceSP interm = new KisPaintDevice(device->colorSpace());
        interm->prepareClone(device);

        KisConvolutionKernelSP kernelHoriz = KisGaussianKernel::createHorizontalKernel(xRadius);
        KisConvolutionKernelSP kernelVertical = KisGaussianKernel::createVerticalKernel(yRadius);

        qreal verticalCenter = qreal(kernelVertical->height()) / 2.0;

        KisConvolutionPainter horizPainter(interm);
        horizPainter.setChannelFlags(channelFlags);
        horizPainter.setProgress(progressUpdater);
        horizPainter.applyMatrix(kernelHoriz, device,
                                 srcTopLeft - QPoint(0, ceil(verticalCenter)),
                                 srcTopLeft - QPoint(0, ceil(verticalCenter)),
                                 rect.size() + QSize(0, 2 * ceil(verticalCenter)), borderOp);


        KisConvolutionPainter verticalPainter(device);
        verticalPainter.setChannelFlags(channelFlags);
        verticalPainter.setProgress(progressUpdater);
        verticalPainter.applyMatrix(kernelVertical, interm, srcTopLeft, srcTopLeft, rect.size(), borderOp);

    } else if (xRadius > 0.0) {
        KisConvolutionPainter painter(device);
        painter.setChannelFlags(channelFlags);
        painter.setProgress(progressUpdater);

        KisConvolutionKernelSP kernelHoriz = KisGaussianKernel::createHorizontalKernel(xRadius);

        QScopedPointer<KisTransaction> transaction;
        if (createTransaction && painter.needsTransaction(kernelHoriz)) {
            transaction.reset(new KisTransaction(device));
        }

        painter.applyMatrix(kernelHoriz, device, srcTopLeft, srcTopLeft, rect.size(), borderOp);

    } else if (yRadius > 0.0) {
        KisConvolutionPainter painter(device);
        painter.setChannelFlags(channelFlags);
        painter.setProgress(progressUpdater);

        KisConvolutionKernelSP kernelVertical = KisGaussianKernel::createVerticalKernel(yRadius);

        QScopedPointer<KisTransaction> transaction;
        if (createTransaction && painter.needsTransaction(kernelVertical)) {
            transaction.reset(new KisTransaction(device));
        }

        painter.applyMatrix(kernelVertical, device, srcTopLeft, srcTopLeft, rect.size(), borderOp);
    }
}

Eigen::Matrix<qreal, Eigen::Dynamic, Eigen::Dynamic>
KisGaussianKernel::createLoGMatrix(qreal radius, qreal coeff, bool zeroCentered, bool includeWrappedArea)
{
    int kernelSize = 2 * (includeWrappedArea ? 2 : 1) * std::ceil(radius) + 1;
    Eigen::Matrix<qreal, Eigen::Dynamic, Eigen::Dynamic> matrix(kernelSize, kernelSize);

    const qreal sigma = radius/* / sqrt(2)*/;
    const qreal multiplicand = -1.0 / (M_PI * pow2(pow2(sigma)));
    const qreal exponentMultiplicand = 1 / (2 * pow2(sigma));

    /**
     * The kernel size should always be odd, then the position of the
     * central pixel can be easily calculated
     */
    KIS_ASSERT_RECOVER_NOOP(kernelSize & 0x1);
    const int center = kernelSize / 2;

    for (int y = 0; y < kernelSize; y++) {
        const qreal yDistance = center - y;
        for (int x = 0; x < kernelSize; x++) {
            const qreal xDistance = center - x;
            const qreal distance = pow2(xDistance) + pow2(yDistance);
            const qreal normalizedDistance = exponentMultiplicand * distance;

            matrix(x, y) = multiplicand *
                (1.0 - normalizedDistance) *
                exp(-normalizedDistance);
        }
    }

    qreal lateral = matrix.sum() - matrix(center, center);
    matrix(center, center) = -lateral;

    qreal totalSum = 0;

    if (zeroCentered) {
        for (int y = 0; y < kernelSize; y++) {
            for (int x = 0; x < kernelSize; x++) {
                const qreal value = matrix(x, y);
                totalSum += value;
            }
        }
    }

    qreal positiveSum = 0;
    qreal sideSum = 0;
    qreal quarterSum = 0;
    totalSum = 0;

    const qreal offset = totalSum / pow2(qreal(kernelSize));

    for (int y = 0; y < kernelSize; y++) {
        for (int x = 0; x < kernelSize; x++) {
            qreal value = matrix(x, y);
            value -= offset;
            matrix(x, y) = value;

            if (value > 0) {
                positiveSum += value;
            }
            if (x > center) {
                sideSum += value;
            }
            if (x > center && y > center) {
                quarterSum += value;
            }
            totalSum += value;
        }
    }


    const qreal scale = coeff * 2.0 / positiveSum;
    matrix *= scale;
    positiveSum *= scale;
    sideSum *= scale;
    quarterSum *= scale;

    //qDebug() << ppVar(positiveSum) << ppVar(sideSum) << ppVar(quarterSum);
    Q_UNUSED(sideSum);
    Q_UNUSED(quarterSum);

    return matrix;
}

void KisGaussianKernel::applyLoG(KisPaintDeviceSP device,
                                 const QRect& rect,
                                 qreal radius, qreal coeff,
                                 const QBitArray &channelFlags,
                                 KoUpdater *progressUpdater)
{
    QPoint srcTopLeft = rect.topLeft();

    KisConvolutionPainter painter(device);
    painter.setChannelFlags(channelFlags);
    painter.setProgress(progressUpdater);

    Eigen::Matrix<qreal, Eigen::Dynamic, Eigen::Dynamic> matrix =
        createLoGMatrix(radius, coeff, false, true);
    KisConvolutionKernelSP kernel =
        KisConvolutionKernel::fromMatrix(matrix,
                                         0,
                                         0);

    painter.applyMatrix(kernel, device, srcTopLeft, srcTopLeft, rect.size(), BORDER_REPEAT);
}

void KisGaussianKernel::applyTightLoG(KisPaintDeviceSP device,
                                      const QRect& rect,
                                      qreal radius, qreal coeff,
                                      const QBitArray &channelFlags,
                                      KoUpdater *progressUpdater)
{
    QPoint srcTopLeft = rect.topLeft();

    KisConvolutionPainter painter(device);
    painter.setChannelFlags(channelFlags);
    painter.setProgress(progressUpdater);

    Eigen::Matrix<qreal, Eigen::Dynamic, Eigen::Dynamic> matrix =
        createLoGMatrix(radius, coeff, true, false);
    KisConvolutionKernelSP kernel =
        KisConvolutionKernel::fromMatrix(matrix,
                                         0,
                                         0);

    painter.applyMatrix(kernel, device, srcTopLeft, srcTopLeft, rect.size(), BORDER_REPEAT);
}

Eigen::Matrix<qreal, Eigen::Dynamic, Eigen::Dynamic> KisGaussianKernel::createDilateMatrix(qreal radius)
{
    const int kernelSize = 2 * std::ceil(radius) + 1;
    Eigen::Matrix<qreal, Eigen::Dynamic, Eigen::Dynamic> matrix(kernelSize, kernelSize);

    const qreal fadeStart = qMax(1.0, radius - 1.0);

    /**
     * The kernel size should always be odd, then the position of the
     * central pixel can be easily calculated
     */
    KIS_ASSERT_RECOVER_NOOP(kernelSize & 0x1);
    const int center = kernelSize / 2;

    for (int y = 0; y < kernelSize; y++) {
        const qreal yDistance = center - y;
        for (int x = 0; x < kernelSize; x++) {
            const qreal xDistance = center - x;

            const qreal distance = std::sqrt(pow2(xDistance) + pow2(yDistance));

            qreal value = 1.0;

            if (distance > radius + 1e-3) {
                value = 0.0;
            } else if (distance > fadeStart) {
                value = qMax(0.0, radius - distance);
            }

            matrix(x, y) = value;
        }
    }

    return matrix;
}


namespace {
/**
 * ImageStudio: the same result as convolving with createDilateMatrix()
 * (BORDER_REPEAT, clamped to 0-255), but the full-weight disk is summed
 * with per-row running sums and only the soft rim pixel by pixel, so the
 * cost grows with the radius instead of its square. Used by Stroke and
 * Drop Shadow / Glow Spread.
 */
bool applyDilateU8Fast(KisPaintDeviceSP device, const QRect &rect, qreal radius)
{
    if (!fastU8PathAllowed(device) || rect.isEmpty() || radius < 2.0) return false;

    const int c = int(std::ceil(radius));
    const qreal fadeStart = qMax(1.0, radius - 1.0);
    const qreal fullLimit = qMin(fadeStart, radius + 1e-3);

    // the rows of the full-weight disk and the soft rim
    QVector<int> halfWidth(2 * c + 1, -1);
    struct RimPixel { int dx; int dy; float w; };
    QVector<RimPixel> rim;
    for (int dy = -c; dy <= c; dy++) {
        for (int dx = -c; dx <= c; dx++) {
            const qreal d = std::sqrt(qreal(dx * dx + dy * dy));
            if (d <= fullLimit) {
                halfWidth[dy + c] = qMax(halfWidth[dy + c], std::abs(dx));
            } else if (d <= radius + 1e-3) {
                const qreal wgt = qMax(0.0, radius - d);
                if (wgt > 0.0) rim << RimPixel{dx, dy, float(wgt)};
            }
        }
    }

    QRect dataRect = rect | device->defaultBounds()->bounds();
    if (device->defaultBounds()->bounds() == KisDefaultBounds().bounds()) {
        dataRect = rect | device->exactBounds();
    }

    const QRect readRect = rect.adjusted(-c, -c, c, c);
    const int w = readRect.width();
    const QVector<quint8> src = readU8(device, readRect, dataRect);

    // running sums along each row: P[y][x] = sum of src[y][0..x-1]
    QVector<qint32> prefix((w + 1) * readRect.height());
    for (int y = 0; y < readRect.height(); y++) {
        const quint8 *s = src.constData() + y * w;
        qint32 *p = prefix.data() + y * (w + 1);
        p[0] = 0;
        for (int x = 0; x < w; x++) p[x + 1] = p[x] + s[x];
    }

    /**
     * Most pixels are decided by two square sums from a summed-area table
     * (unsigned wrap-around arithmetic stays exact for any square below
     * 16 million pixels): nothing in the kernel's bounding square gives 0,
     * and a full pixel's worth inside the full-weight square that fits the
     * disk gives 255. Only the band near the grown edge is summed exactly.
     */
    const int h = readRect.height();
    QVector<quint32> area((w + 1) * (h + 1), 0);
    for (int y = 0; y < h; y++) {
        const quint8 *srow = src.constData() + y * w;
        const quint32 *above = area.constData() + y * (w + 1);
        quint32 *cur = area.data() + (y + 1) * (w + 1);
        quint32 rowSum = 0;
        for (int x = 0; x < w; x++) {
            rowSum += srow[x];
            cur[x + 1] = above[x + 1] + rowSum;
        }
    }
    auto squareSum = [&](int cx, int cy, int half) -> quint32 {
        const int x0 = cx - half, x1 = cx + half + 1, y0 = cy - half, y1 = cy + half + 1;
        return area[y1 * (w + 1) + x1] - area[y0 * (w + 1) + x1]
             - area[y1 * (w + 1) + x0] + area[y0 * (w + 1) + x0];
    };
    const int innerHalf = int(std::floor(fullLimit / std::sqrt(2.0)));

    QVector<quint8> out(rect.width() * rect.height());
    for (int y = 0; y < rect.height(); y++) {
        const int by = y + c;
        quint8 *d = out.data() + y * rect.width();
        for (int x = 0; x < rect.width(); x++) {
            const int bx = x + c;
            if (squareSum(bx, by, c) == 0) { d[x] = 0; continue; }
            if (innerHalf >= 0 && squareSum(bx, by, innerHalf) >= 255) { d[x] = 255; continue; }
            float sum = 0.0f;
            for (int dy = -c; dy <= c; dy++) {
                const int hw = halfWidth[dy + c];
                if (hw < 0) continue;
                const qint32 *p = prefix.constData() + (by + dy) * (w + 1);
                sum += float(p[bx + hw + 1] - p[bx - hw]);
            }
            if (sum < 255.0f) {
                for (const RimPixel &r : rim) {
                    sum += r.w * src[(by + r.dy) * w + bx + r.dx];
                }
            }
            d[x] = quint8(qBound(0, qRound(sum), 255));
        }
    }
    device->writeBytes(out.constData(), rect);
    return true;
}
}

void KisGaussianKernel::applyDilate(KisPaintDeviceSP device, const QRect &rect, qreal radius, const QBitArray &channelFlags, KoUpdater *progressUpdater, bool createTransaction)
{
    KIS_SAFE_ASSERT_RECOVER_RETURN(device->colorSpace()->pixelSize() == 1);

    if (applyDilateU8Fast(device, rect, radius)) return;

    QPoint srcTopLeft = rect.topLeft();

    KisConvolutionPainter painter(device);
    painter.setChannelFlags(channelFlags);
    painter.setProgress(progressUpdater);

    Eigen::Matrix<qreal, Eigen::Dynamic, Eigen::Dynamic> matrix = createDilateMatrix(radius);
    KisConvolutionKernelSP kernel =
        KisConvolutionKernel::fromMatrix(matrix,
                                         0,
                                         1.0);

    QScopedPointer<KisTransaction> transaction;
    if (createTransaction && painter.needsTransaction(kernel)) {
        transaction.reset(new KisTransaction(device));
    }

    painter.applyMatrix(kernel, device, srcTopLeft, srcTopLeft, rect.size(), BORDER_REPEAT);
}

#include "kis_sequential_iterator.h"

void KisGaussianKernel::applyErodeU8(KisPaintDeviceSP device, const QRect &rect, qreal radius, const QBitArray &channelFlags, KoUpdater *progressUpdater, bool createTransaction)
{
    KIS_SAFE_ASSERT_RECOVER_RETURN(device->colorSpace()->pixelSize() == 1);

    {
        KisSequentialIterator dstIt(device, rect);
        while (dstIt.nextPixel()) {
            quint8 *dstPtr = dstIt.rawData();
            *dstPtr = 255 - *dstPtr;
        }
    }

    applyDilate(device, rect, radius, channelFlags, progressUpdater, createTransaction);

    {
        KisSequentialIterator dstIt(device, rect);
        while (dstIt.nextPixel()) {
            quint8 *dstPtr = dstIt.rawData();
            *dstPtr = 255 - *dstPtr;
        }
    }
}
