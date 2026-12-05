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

namespace KisHistorySnapshot
{
namespace
{
QMutex s_mutex;
QHash<const KisImage *, QHash<QUuid, KisPaintDeviceSP>> s_snapshots;
}

void capture(KisImageSP image)
{
    if (!image) return;

    QHash<QUuid, KisPaintDeviceSP> devices;
    KisLayerUtils::recursiveApplyNodes(image->root(), [&devices](KisNodeSP node) {
        KisPaintDeviceSP device = node->paintDevice();
        if (device) {
            devices.insert(node->uuid(), new KisPaintDevice(*device));
        }
    });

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

bool has(const KisImage *image)
{
    QMutexLocker lock(&s_mutex);
    return s_snapshots.contains(image);
}

KisPaintDeviceSP sourceFor(const KisImage *image, KisNodeSP node)
{
    if (!image || !node) return KisPaintDeviceSP();
    QMutexLocker lock(&s_mutex);
    return s_snapshots.value(image).value(node->uuid());
}
}
