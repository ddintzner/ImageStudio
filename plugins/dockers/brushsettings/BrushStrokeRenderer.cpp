/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "BrushStrokeRenderer.h"

#include <QPainter>
#include <QPainterPath>
#include <QtMath>

#include <KoColor.h>
#include <KoColorSpaceRegistry.h>
#include <KoCompositeOpRegistry.h>

#include <kis_image.h>
#include <kis_paint_layer.h>
#include <kis_paint_device.h>
#include <kis_painter.h>
#include <kis_distance_information.h>
#include <kis_random_source.h>
#include <brushengine/kis_paint_information.h>
#include <brushengine/kis_paintop_settings.h>
#include <brushengine/KisPerStrokeRandomSource.h>
#include <brushengine/kis_paintop.h>
#include <KisRunnableStrokeJobData.h>
#include <KisRunnableStrokeJobsInterface.h>

namespace
{

/// the largest thumbnail the panel asks for, in device pixels
const QSize MaximumSize(1200, 300);

/// the wave the stroke follows, for t in 0..1, inside @p rect
QPointF wavePoint(qreal t, const QRectF &rect)
{
    const qreal x = rect.left() + t * rect.width();
    const qreal y = rect.center().y() - qSin(t * 2.0 * M_PI) * rect.height() * 0.5;
    return QPointF(x, y);
}

/**
 * The pixel brush engine renders its dabs in a queue and only writes them
 * to the layer when the stroke asks it to (during painting on the canvas,
 * the freehand stroke does that every few milliseconds). Without this,
 * strokes of the pixel brush, which most brushes use, come out empty.
 * The painter's own job runner is synchronous, so each pass runs at once.
 */
void flushDabs(KisPainter &painter)
{
    KisPaintOp *paintOp = painter.paintOp();
    if (!paintOp) return;

    // more than enough for any stroke; it guards against an engine that
    // keeps reporting work it never finishes
    for (int pass = 0; pass < 256; pass++) {
        QVector<KisRunnableStrokeJobData *> jobs;
        const std::pair<int, bool> result = paintOp->doAsynchronousUpdate(jobs);
        const bool moreDabs = result.second;
        if (!jobs.isEmpty()) {
            painter.runnableStrokeJobsInterface()->addRunnableJobs(jobs);
        }
        if (jobs.isEmpty() && !moreDabs) break;
    }
}

/// pen pressure along the stroke: light at both ends, full in the middle
qreal wavePressure(qreal t)
{
    return qBound(0.08, qPow(qSin(t * M_PI), 0.7), 1.0);
}

}

BrushStrokeRenderer::BrushStrokeRenderer()
{
}

BrushStrokeRenderer::~BrushStrokeRenderer()
{
}

bool BrushStrokeRenderer::canRender(KisPaintOpPresetSP preset)
{
    if (!preset || !preset->settings()) return false;
    // these need paint underneath, an animation clock or a source to clone
    static const QStringList skip {
        "colorsmudge", "deformbrush", "filter", "duplicate", "experimentbrush", "mypaintbrush",
    };
    return !skip.contains(preset->paintOp().id());
}

QImage BrushStrokeRenderer::fallbackStroke(const QSize &size)
{
    QImage image(size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);

    const QRectF rect(size.width() * 0.05, size.height() * 0.3, size.width() * 0.9, size.height() * 0.4);
    QPainterPath path;
    path.moveTo(wavePoint(0.0, rect));
    for (int i = 1; i <= 64; i++) {
        path.lineTo(wavePoint(i / 64.0, rect));
    }
    p.setPen(QPen(QColor(255, 255, 255, 170), qMax(2.0, size.height() * 0.16), Qt::SolidLine, Qt::RoundCap));
    p.drawPath(path);
    return image;
}

QImage BrushStrokeRenderer::renderStroke(KisPaintOpPresetSP preset, const QSize &size)
{
    return render(preset, size, Stroke);
}

QImage BrushStrokeRenderer::renderTip(KisPaintOpPresetSP preset, const QSize &size)
{
    return render(preset, size, Tip);
}

QImage BrushStrokeRenderer::render(KisPaintOpPresetSP preset, const QSize &requested, Mode mode)
{
    const QSize size = requested.boundedTo(MaximumSize);
    if (size.isEmpty()) return QImage();
    if (!canRender(preset)) {
        return mode == Stroke ? fallbackStroke(size) : QImage();
    }

    const KoColorSpace *cs = KoColorSpaceRegistry::instance()->rgb8();
    if (!m_image) {
        m_image = new KisImage(nullptr, MaximumSize.width(), MaximumSize.height(), cs, "brush thumbnails");
        m_layer = new KisPaintLayer(m_image, "stroke", OPACITY_OPAQUE_U8, cs);
    }
    KisPaintDeviceSP device = m_layer->paintDevice();
    device->clear();

    // a copy, so the size change never reaches the brush in use
    KisPaintOpPresetSP proxy = preset->clone().dynamicCast<KisPaintOpPreset>();
    KisPaintOpSettingsSP settings = proxy->settings();

    const qreal maxDiameter = mode == Stroke ? size.height() * 0.5 : qMin(size.width(), size.height()) * 0.86;
    const qreal diameter = qBound(1.5, settings->paintOpSize(), qMax(1.5, maxDiameter));
    settings->setPaintOpSize(diameter);

    // keep large textures from turning into a single flat patch
    const qreal textureScale = settings->getDouble("Texture/Pattern/Scale", 1.0);
    if (settings->getBool("Texture/Pattern/Enabled", false) && textureScale > 1.0) {
        settings->setProperty("Texture/Pattern/Scale", qMax(0.25, textureScale * diameter / qMax(1.0, preset->settings()->paintOpSize())));
    }
    proxy->setSettings(settings);

    KisPainter painter(device);
    painter.setPaintColor(KoColor(Qt::white, cs));
    painter.setBackgroundColor(KoColor(Qt::black, cs));
    painter.setCompositeOpId(COMPOSITE_OVER);
    painter.setOpacityF(qBound(0.05, settings->paintOpOpacity(), 1.0));
    painter.setPaintOpPreset(proxy, m_layer, m_image);

    // the same random numbers for every render of a brush
    KisRandomSourceSP random = new KisRandomSource(4321);
    KisPerStrokeRandomSourceSP strokeRandom = new KisPerStrokeRandomSource();

    auto info = [&](const QPointF &pos, qreal pressure, qreal time) {
        KisPaintInformation pi(pos, pressure, 0.0, 0.0, 0.0, 0.0, 1.0, time, 0.0);
        pi.setRandomSource(random);
        pi.setPerStrokeRandomSource(strokeRandom);
        return pi;
    };

    KisDistanceInformation distance;
    if (mode == Tip) {
        const QPointF center(size.width() / 2.0, size.height() / 2.0);
        painter.paintAt(info(center, 1.0, 0.0), &distance);
        flushDabs(painter);
    } else {
        const qreal margin = qMax(diameter * 0.6, size.width() * 0.04);
        const QRectF rect(margin, size.height() * 0.5 - (size.height() - diameter) * 0.3,
                          size.width() - 2.0 * margin, (size.height() - diameter) * 0.6);
        const int steps = qBound(24, int(rect.width() / 4.0), 160);
        KisPaintInformation previous = info(wavePoint(0.0, rect), wavePressure(0.0), 0.0);
        for (int i = 1; i <= steps; i++) {
            const qreal t = qreal(i) / steps;
            KisPaintInformation next = info(wavePoint(t, rect), wavePressure(t), t * 600.0);
            painter.paintLine(previous, next, &distance);
            previous = next;
            // keep the dab queue short on long strokes
            if (i % 16 == 0) flushDabs(painter);
        }
        flushDabs(painter);
    }

    return device->convertToQImage(nullptr, 0, 0, size.width(), size.height());
}
