/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_HISTORY_SNAPSHOT_H
#define KIS_HISTORY_SNAPSHOT_H

#include <kritaimage_export.h>
#include "kis_types.h"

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
/// whether the image has a snapshot
KRITAIMAGE_EXPORT bool has(const KisImage *image);
/// the node's pixels in the snapshot; null when the node did not exist then
KRITAIMAGE_EXPORT KisPaintDeviceSP sourceFor(const KisImage *image, KisNodeSP node);
}

#endif
