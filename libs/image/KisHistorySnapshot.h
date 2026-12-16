/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_HISTORY_SNAPSHOT_H
#define KIS_HISTORY_SNAPSHOT_H

#include <kritaimage_export.h>
#include "kis_types.h"
#include <QUuid>

/**
 * ImageStudio: the source state of the History Brush and the Eraser's
 * Erase to History, like the classic editor's history snapshot. It holds a
 * copy of every layer's pixels (copy-on-write tiles, so it costs little
 * until the layer changes), taken when the document opens or when the user
 * sets the source to the current state.
 */
namespace KisHistorySnapshot
{
/// takes a new snapshot of all layers; call with the image idle (barrier lock)
KRITAIMAGE_EXPORT void capture(KisImageSP image);
/**
 * ImageStudio: takes the snapshot from inside the image's own queue, without
 * waiting on the GUI thread. Used when a document opens: the layers' pixels
 * are final then, while the composite may still be rendering in the
 * background (a barrier lock here kept the window frozen until every layer
 * and effect had rendered, 8 s in the speed test). Strokes queued after it
 * (the user's first brush stroke) run after the snapshot.
 */
KRITAIMAGE_EXPORT void captureAsync(KisImageSP image);
/**
 * makes the pixels of \p source (a snapshot copy of \p target, whose nodes
 * keep the same ids) the History Brush source of \p target. With
 * \p merged, every layer paints from the merged image of \p source; with
 * \p onlyNode set, only that layer has a source. Call with \p source idle.
 */
KRITAIMAGE_EXPORT void captureFrom(KisImageSP target, KisImageSP source, bool merged = false, const QUuid &onlyNode = QUuid());
/// whether the image has a snapshot
KRITAIMAGE_EXPORT bool has(const KisImage *image);
/// the node's pixels in the snapshot; null when the node did not exist then
KRITAIMAGE_EXPORT KisPaintDeviceSP sourceFor(const KisImage *image, KisNodeSP node);
}

#endif
