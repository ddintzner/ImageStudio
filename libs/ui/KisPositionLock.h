/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_POSITION_LOCK_H
#define KIS_POSITION_LOCK_H

#include <QString>
#include "kritaui_export.h"
#include "kis_types.h"

/**
 * ImageStudio: the classic editor's "Lock position" (Layers panel lock row).
 * A position-locked layer can still be painted on, but the Move tool,
 * nudging, Free Transform and the Properties X/Y/W/H/angle fields leave it
 * where it is. Stored as a node property, saved in .kra.
 */
namespace KisPositionLock
{
/// node property (and .kra attribute) name
KRITAUI_EXPORT extern const char *propertyName;

/// true when \p node itself has Lock position on
KRITAUI_EXPORT bool isLocked(const KisNode *node);
inline bool isLocked(KisNodeSP node) { return isLocked(node.data()); }
/// true when any of \p nodes has Lock position on
KRITAUI_EXPORT bool anyLocked(const KisNodeList &nodes);
/// switches the lock on \p node and marks the image modified
KRITAUI_EXPORT void setLocked(KisNodeSP node, bool locked);

/**
 * The classic alert "Could not use the <tool> because the layer is
 * locked.", shown after the current event (OK only).
 */
KRITAUI_EXPORT void warnLocked(const QString &what);
}

#endif // KIS_POSITION_LOCK_H
