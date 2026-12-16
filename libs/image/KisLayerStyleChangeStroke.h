/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KISLAYERSTYLECHANGESTROKE_H
#define KISLAYERSTYLECHANGESTROKE_H

#include "kritaimage_export.h"
#include "kis_types.h"
#include <QSharedPointer>

class KisPSDLayerStyle;
typedef QSharedPointer<KisPSDLayerStyle> KisPSDLayerStyleSP;

/**
 * ImageStudio: changes a layer's style (effects) as a stroke that shows the
 * result at screen resolution first.
 *
 * When Instant Preview can work (zoomed out), the image renders the new
 * effects at the low-res level of detail first (a fraction of the work), so
 * the canvas changes almost at once; the full-resolution pass follows in the
 * background and replaces it in one go. Without Instant Preview it behaves
 * like KisProcessingApplicator::runSingleCommandStrokeInOneRedraw() with a
 * KisSetLayerStyleCommand. Undo/redo get one "Change Layer Style" step.
 */
namespace KisLayerStyleChangeStroke
{
KRITAIMAGE_EXPORT void run(KisImageSP image, KisLayerSP layer,
                           KisPSDLayerStyleSP oldStyle, KisPSDLayerStyleSP newStyle);
}

#endif // KISLAYERSTYLECHANGESTROKE_H
