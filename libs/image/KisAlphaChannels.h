/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_ALPHA_CHANNELS_H
#define KIS_ALPHA_CHANNELS_H

#include <QList>
#include <QString>

#include "kis_types.h"
#include "kis_selection_mask.h"
#include "kritaimage_export.h"

/**
 * Document alpha channels (saved selections), like the classic desktop
 * editor's Channels panel.
 *
 * An alpha channel is an inactive selection mask that is a direct child of
 * the root layer. The active one there is the global selection, so the two
 * never mix. Root-level selection masks are hidden from the Layers panel,
 * and .kra saves them as ordinary nodes, so alpha channels need no storage
 * of their own; PSD import/export maps them to the image data's extra
 * channels with their names in resource blocks 1006/1045.
 */
namespace KisAlphaChannels {

/// The image's alpha channels in panel order (bottom of the root's stack first)
KRITAIMAGE_EXPORT QList<KisSelectionMaskSP> channels(KisImageSP image);

/// Is @p node one of the image's alpha channels?
KRITAIMAGE_EXPORT bool isAlphaChannel(KisNodeSP node);

/// A unique "Alpha N" name for a new channel
KRITAIMAGE_EXPORT QString nextName(KisImageSP image);

/// A new alpha channel holding a copy of @p selection (not yet added to the image).
/// Add it with KisImageLayerAddCommand under image->root(), above image->root()->lastChild().
KRITAIMAGE_EXPORT KisSelectionMaskSP create(KisImageSP image, const QString &name,
                                            KisPixelSelectionSP selection);
}

#endif
