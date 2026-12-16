/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisDabEffectsOption.h"

#include <QVector>
#include <QtMath>

#include <KoColorSpace.h>
#include <kis_fixed_paint_device.h>
#include <kis_properties_configuration.h>

namespace {

const QString DAB_EFFECTS_NOISE = "DabEffects/Noise";
const QString DAB_EFFECTS_WET_EDGES = "DabEffects/WetEdges";

// stable per-pixel noise in [0, 1)
inline float pixelNoise(int x, int y)
{
    quint32 h = quint32(x) * 0x8da6b343u ^ quint32(y) * 0xd8163841u;
    h ^= h >> 15;
    h *= 0x2c1b3c6du;
    h ^= h >> 12;
    h *= 0x297a2d39u;
    h ^= h >> 15;
    return float(h >> 8) / float(1u << 24);
}

void applyNoise(float *alpha, int width, int height, const QPoint &topLeft)
{
    for (int y = 0; y < height; y++) {
        float *row = alpha + qint64(y) * width;
        for (int x = 0; x < width; x++) {
            const float a = row[x];
            if (a <= 0.0f || a >= 1.0f) continue;

            // hard tips only get grain on their antialiased rim,
            // soft tips get it everywhere they are partially transparent
            const float n = pixelNoise(topLeft.x() + x, topLeft.y() + y) * 2.0f - 1.0f;
            row[x] = qBound(0.0f, a + n * 1.5f * qMin(a, 1.0f - a), 1.0f);
        }
    }
}

void applyWetEdges(float *alpha, int width, int height)
{
    // box blur of the alpha through a summed area table
    const int radius = qMax(1, qRound(0.12 * qMin(width, height)));
    const int stride = width + 1;
    QVector<double> sums(qint64(stride) * (height + 1), 0.0);

    for (int y = 0; y < height; y++) {
        double rowSum = 0.0;
        const float *row = alpha + qint64(y) * width;
        double *dst = sums.data() + qint64(y + 1) * stride;
        const double *above = sums.constData() + qint64(y) * stride;
        for (int x = 0; x < width; x++) {
            rowSum += row[x];
            dst[x + 1] = above[x + 1] + rowSum;
        }
    }

    const qreal area = qreal(2 * radius + 1) * (2 * radius + 1);

    for (int y = 0; y < height; y++) {
        const int y0 = qMax(0, y - radius);
        const int y1 = qMin(height, y + radius + 1);
        float *row = alpha + qint64(y) * width;

        for (int x = 0; x < width; x++) {
            const float a = row[x];
            if (a <= 0.0f) continue;

            const int x0 = qMax(0, x - radius);
            const int x1 = qMin(width, x + radius + 1);
            const double sum = sums[qint64(y1) * stride + x1] - sums[qint64(y0) * stride + x1]
                             - sums[qint64(y1) * stride + x0] + sums[qint64(y0) * stride + x0];
            // pixels outside the dab count as transparent
            const float blurred = float(sum / area);

            // the inside drops to about half, the rim keeps its density
            const float wet = qMax(1.0f - 0.55f * blurred, 0.45f + 1.2f * (a - blurred));
            row[x] = qMin(a, wet);
        }
    }
}

} // namespace

bool KisDabEffectsOptionData::read(const KisPropertiesConfiguration *setting)
{
    noise = setting->getBool(DAB_EFFECTS_NOISE, false);
    wetEdges = setting->getBool(DAB_EFFECTS_WET_EDGES, false);
    return true;
}

void KisDabEffectsOptionData::write(KisPropertiesConfiguration *setting) const
{
    setting->setProperty(DAB_EFFECTS_NOISE, noise);
    setting->setProperty(DAB_EFFECTS_WET_EDGES, wetEdges);
}

KisDabEffectsOption::KisDabEffectsOption(const KisPropertiesConfiguration *setting)
{
    m_data.read(setting);
}

void KisDabEffectsOption::applyToAlpha(float *alpha, int width, int height,
                                       const QPoint &topLeft, bool noise, bool wetEdges)
{
    if (width <= 0 || height <= 0) return;

    if (wetEdges) {
        applyWetEdges(alpha, width, height);
    }
    if (noise) {
        applyNoise(alpha, width, height, topLeft);
    }
}

void KisDabEffectsOption::apply(KisFixedPaintDeviceSP dab, const QPoint &dabTopLeft) const
{
    if (!m_data.isEnabled()) return;

    const KoColorSpace *cs = dab->colorSpace();
    const QRect rc = dab->bounds();
    const int width = rc.width();
    const int height = rc.height();
    const qint64 pixelCount = qint64(width) * height;
    if (pixelCount <= 0) return;

    const quint32 pixelSize = dab->pixelSize();
    quint8 *pixels = dab->data();

    QVector<float> alpha(pixelCount);
    for (qint64 i = 0; i < pixelCount; i++) {
        alpha[i] = float(cs->opacityF(pixels + i * pixelSize));
    }

    applyToAlpha(alpha.data(), width, height, dabTopLeft, m_data.noise, m_data.wetEdges);

    for (qint64 i = 0; i < pixelCount; i++) {
        cs->setOpacity(pixels + i * pixelSize, qreal(alpha[i]), 1);
    }
}
