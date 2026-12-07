/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisHistorySnapshot.h"

#include <QHash>
#include <QMutex>
#include <QMutexLocker>
#include <QUuid>
#include <QVariant>

#include "kis_image.h"
#include "kis_node.h"
#include "kis_paint_device.h"
#include "kis_layer_utils.h"
#include "kis_simple_stroke_strategy.h"
#include "kis_stroke_job_strategy.h"

namespace KisHistorySnapshot
{
namespace
{
QMutex s_mutex;
QHash<const KisImage *, QHash<QUuid, KisPaintDeviceSP>> s_snapshots;

// the key under which a merged snapshot keeps the image's merged pixels
const QUuid s_mergedKey(QStringLiteral("{6a1c3a52-58f0-4d3e-9b55-1f0d6a0b7c11}"));

void store(KisImageSP image, const QHash<QUuid, KisPaintDeviceSP> &devices)
{
    const KisImage *key = image.data();
    {
        QMutexLocker lock(&s_mutex);
        const bool known = s_snapshots.contains(key);
        s_snapshots.insert(key, devices);
        if (known) return;
    }
    QObject::connect(image.data(), &QObject::destroyed, [key]() {
        QMutexLocker lock(&s_mutex);
        s_snapshots.remove(key);
    });
}
}

void capture(KisImageSP image)
{
    captureFrom(image, image);
}

void captureFrom(KisImageSP target, KisImageSP source, bool merged, const QUuid &onlyNode)
{
    if (!target || !source) return;

    QHash<QUuid, KisPaintDeviceSP> devices;
    if (merged) {
        devices.insert(s_mergedKey, new KisPaintDevice(*source->projection()));
    } else {
        KisLayerUtils::recursiveApplyNodes(source->root(), [&devices, onlyNode](KisNodeSP node) {
            if (!onlyNode.isNull() && node->uuid() != onlyNode) return;
            KisPaintDeviceSP device = node->paintDevice();
            if (device) {
                devices.insert(node->uuid(), new KisPaintDevice(*device));
            }
        });
    }
    store(target, devices);
}

namespace
{
/**
 * Copies the layers' pixels in one sequential job. It is not exclusive, so
 * it runs next to the background render of the composite (which only
 * writes projections, never the layers' own pixels), and it doesn't end
 * other strokes or touch the history.
 */
class CaptureSnapshotStroke : public KisSimpleStrokeStrategy
{
public:
    CaptureSnapshotStroke(KisImageWSP image)
        : KisSimpleStrokeStrategy(QLatin1String("ImageStudioHistorySnapshot")),
          m_image(image)
    {
        enableJob(JOB_INIT, true, KisStrokeJobData::SEQUENTIAL, KisStrokeJobData::NORMAL);
        setClearsRedoOnStart(false);
        setRequestsOtherStrokesToEnd(false);
        setCanForgetAboutMe(true);
    }

    void initStrokeCallback() override
    {
        KisImageSP image = m_image;
        if (image && !has(image.data())) {
            capture(image);
        }
    }

private:
    KisImageWSP m_image;
};
}

void captureAsync(KisImageSP image)
{
    if (!image || has(image.data())) return;
    KisStrokeId id = image->startStroke(new CaptureSnapshotStroke(image));
    image->endStroke(id);
}

bool has(const KisImage *image)
{
    QMutexLocker lock(&s_mutex);
    return s_snapshots.contains(image);
}

KisPaintDeviceSP sourceFor(const KisImage *image, KisNodeSP node)
{
    if (!image || !node) return KisPaintDeviceSP();
    QMutexLocker lock(&s_mutex);
    const QHash<QUuid, KisPaintDeviceSP> devices = s_snapshots.value(image);
    KisPaintDeviceSP merged = devices.value(s_mergedKey);
    return merged ? merged : devices.value(node->uuid());
}
}
