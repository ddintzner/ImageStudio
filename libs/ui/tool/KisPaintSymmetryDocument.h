/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_PAINT_SYMMETRY_DOCUMENT_H
#define KIS_PAINT_SYMMETRY_DOCUMENT_H

#include <QString>

#include "kis_types.h"
#include "kritaui_export.h"
#include "KisPaintSymmetry.h"

/**
 * Paint symmetry as Photoshop keeps it: every symmetry is a path in the
 * document (Paths panel), one of them is active, and it can be hidden.
 * All changes are one undo step each.
 */
namespace KisPaintSymmetryDocument {

/// The symmetry that paints now (Off when none, or its path is gone)
KRITAUI_EXPORT KisPaintSymmetry active(KisImageSP image);
/// Whether the guide is hidden (Hide Symmetry)
KRITAUI_EXPORT bool isHidden(KisImageSP image);
/// Name of the active symmetry's path ("" for none)
KRITAUI_EXPORT QString activeName(KisImageSP image);
/// Whether Last Used Symmetry has something to go back to
KRITAUI_EXPORT bool hasLastUsed(KisImageSP image);

/// The symmetry a path stands for ("" path name gives Off); a path with no
/// symmetry of its own mirrors across itself, like Photoshop's Selected Path
KRITAUI_EXPORT KisPaintSymmetry forPath(KisImageSP image, const QString &pathName);

/// A new symmetry path of @p kind becomes active; returns its name
KRITAUI_EXPORT QString create(KisImageSP image, KisPaintSymmetry::Kind kind, int segments);
/// Selected Path / Make Symmetry Path: @p pathName becomes the active symmetry
KRITAUI_EXPORT void makeActive(KisImageSP image, const QString &pathName);
/// Symmetry Off / Disable Symmetry
KRITAUI_EXPORT void turnOff(KisImageSP image);
/// Last Used Symmetry
KRITAUI_EXPORT void useLast(KisImageSP image);
/// Hide Symmetry / Show Symmetry
KRITAUI_EXPORT void setHidden(KisImageSP image, bool hidden);
/// Transform Symmetry committed: store @p symmetry in the active path
KRITAUI_EXPORT void commitTransform(KisImageSP image, const KisPaintSymmetry &symmetry);

}

#endif
