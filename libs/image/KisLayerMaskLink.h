/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_LAYER_MASK_LINK_H
#define KIS_LAYER_MASK_LINK_H

#include "kritaimage_export.h"
#include "kis_types.h"

class KUndo2Command;

/**
 * ImageStudio: the link between a layer and its layer mask, as in the
 * classic editor. A layer's mask is its first transparency mask. While the
 * two are linked (the default), moving or transforming either one moves
 * both; once unlinked, only the targeted one moves.
 *
 * The flag lives on the layer as the node property "imagestudio-mask-unlinked".
 */
namespace KisLayerMaskLink {

KRITAIMAGE_EXPORT extern const char *const propertyName;

/// on the mask: the colour (QColor) and opacity (int, 0-100) of the overlay
/// used to view the mask over the image (Mask Options...)
KRITAIMAGE_EXPORT extern const char *const overlayColorProperty;
KRITAIMAGE_EXPORT extern const char *const overlayOpacityProperty;

/// the layer's mask shown on its row: its first transparency mask
KRITAIMAGE_EXPORT KisNodeSP maskOf(KisNodeSP layer);

/// true if \p node is the mask of its parent layer
KRITAIMAGE_EXPORT bool isLayerMask(KisNodeSP node);

KRITAIMAGE_EXPORT bool isLinked(KisNodeSP layer);

/// an undoable command that links or unlinks the layer and its mask
KRITAIMAGE_EXPORT KUndo2Command *createSetLinkedCommand(KisNodeSP layer, bool linked);

/// links or unlinks in a stroke of its own (undoable)
KRITAIMAGE_EXPORT void setLinked(KisImageSP image, KisNodeSP layer, bool linked);

/**
 * The nodes a Move or Transform targets: the selected layers, where the
 * active node is a layer mask its layer is replaced by that mask (the mask
 * has no row of its own, so it is never among the selected layers)
 */
KRITAIMAGE_EXPORT KisNodeList resolveTargets(const KisNodeList &selected, KisNodeSP active);

/**
 * The nodes a move or transform should start from: a linked mask is
 * replaced by its layer, so that both move (duplicates are dropped)
 */
KRITAIMAGE_EXPORT KisNodeList mapRootsForTransform(const KisNodeList &roots);

/**
 * True if \p node is an unlinked layer mask that is not itself one of the
 * \p roots, so a move or transform of its layer leaves it in place
 */
KRITAIMAGE_EXPORT bool isUnlinkedMaskToSkip(KisNodeSP node, const KisNodeList &roots);

/**
 * Which part of a layer is edited, as in the classic editor: each layer
 * remembers whether its mask thumbnail or its image thumbnail was clicked
 * last. While the mask is targeted, activating the layer (clicking its row,
 * picking it again) activates the mask instead. Kept for the session only.
 */
KRITAIMAGE_EXPORT bool isMaskTargeted(KisNodeSP layer);
KRITAIMAGE_EXPORT void setMaskTargeted(KisNodeSP layer, bool targeted);

/**
 * The node to activate for \p node: the layer's mask when the layer has a
 * mask and the mask is targeted, else \p node itself
 */
KRITAIMAGE_EXPORT KisNodeSP editTargetFor(KisNodeSP node);
}

#endif
