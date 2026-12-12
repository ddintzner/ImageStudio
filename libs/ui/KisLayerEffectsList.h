/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_LAYER_EFFECTS_LIST_H
#define KIS_LAYER_EFFECTS_LIST_H

#include <QString>
#include <QVector>

#include "kritaui_export.h"
#include <QSharedPointer>

class KisPSDLayerStyle;
typedef QSharedPointer<KisPSDLayerStyle> KisPSDLayerStyleSP;

/**
 * ImageStudio: the effects of a layer style as the Layers panel lists them
 * under a layer, in the classic editor's order. Every effect that is part of
 * the style is listed (effectPresent()), switched on or off (effectEnabled()).
 * Effects that can be added more than once give one entry per copy.
 */
struct KRITAUI_EXPORT KisLayerEffectEntry {
    QString key;   ///< "type:copy", e.g. "stroke:0"
    QString name;  ///< shown in the panel, e.g. "Inner Shadow"
    bool enabled {false};
};

namespace KisLayerEffectsList
{
KRITAUI_EXPORT QVector<KisLayerEffectEntry> entries(KisPSDLayerStyleSP style);

/// switches the effect named by \p key on or off in \p style; false if there is none
KRITAUI_EXPORT bool setEnabled(KisPSDLayerStyleSP style, const QString &key, bool enabled);

/// scales the sizes, distances and spreads of every effect in \p style (Scale Effects)
KRITAUI_EXPORT void scaleEffects(KisPSDLayerStyleSP style, qreal scale);

/// the angle and altitude of the first effect in \p style that uses the
/// global light (Drop Shadow, Inner Shadow, Bevel & Emboss); false if none
KRITAUI_EXPORT bool globalLight(KisPSDLayerStyleSP style, int *angle, int *altitude);

/// gives every effect in \p style that uses the global light this light;
/// false if no effect uses it
KRITAUI_EXPORT bool setGlobalLight(KisPSDLayerStyleSP style, int angle, int altitude);
}

#endif // KIS_LAYER_EFFECTS_LIST_H
