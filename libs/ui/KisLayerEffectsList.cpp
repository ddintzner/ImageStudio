/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisLayerEffectsList.h"

#include <functional>

#include <klocalizedstring.h>

#include <psd.h>
#include "kis_psd_layer_style.h"

namespace {
struct EffectType {
    QString id;
    QString name;
    std::function<int (KisPSDLayerStyle *)> count;
    std::function<psd_layer_effects_shadow_base *(KisPSDLayerStyle *, int)> at;
};

#define IS_SINGLE(id, label, getter) \
    EffectType{QStringLiteral(id), label, \
        [](KisPSDLayerStyle *) { return 1; }, \
        [](KisPSDLayerStyle *s, int) -> psd_layer_effects_shadow_base * { return s->getter(); }}
#define IS_MULTI(id, label, getter) \
    EffectType{QStringLiteral(id), label, \
        [](KisPSDLayerStyle *s) { return s->getter##Count(); }, \
        [](KisPSDLayerStyle *s, int i) -> psd_layer_effects_shadow_base * { return s->getter(i); }}

// the classic editor's order, top to bottom
QVector<EffectType> effectTypes()
{
    return {
        IS_SINGLE("bevelAndEmboss", i18n("Bevel & Emboss"), bevelAndEmboss),
        IS_MULTI("stroke", i18n("Stroke"), stroke),
        IS_MULTI("innerShadow", i18n("Inner Shadow"), innerShadow),
        IS_SINGLE("innerGlow", i18n("Inner Glow"), innerGlow),
        IS_SINGLE("satin", i18n("Satin"), satin),
        IS_MULTI("colorOverlay", i18n("Color Overlay"), colorOverlay),
        IS_MULTI("gradientOverlay", i18n("Gradient Overlay"), gradientOverlay),
        IS_SINGLE("patternOverlay", i18n("Pattern Overlay"), patternOverlay),
        IS_SINGLE("outerGlow", i18n("Outer Glow"), outerGlow),
        IS_MULTI("dropShadow", i18n("Drop Shadow"), dropShadow),
    };
}
#undef IS_SINGLE
#undef IS_MULTI
} // namespace

QVector<KisLayerEffectEntry> KisLayerEffectsList::entries(KisPSDLayerStyleSP style)
{
    QVector<KisLayerEffectEntry> result;
    if (!style) return result;

    Q_FOREACH (const EffectType &type, effectTypes()) {
        const int n = type.count(style.data());
        for (int i = 0; i < n; ++i) {
            psd_layer_effects_shadow_base *effect = type.at(style.data(), i);
            if (!effect || !effect->effectPresent()) continue;
            result.append({type.id + QLatin1Char(':') + QString::number(i), type.name, effect->effectEnabled()});
        }
    }
    return result;
}

bool KisLayerEffectsList::setEnabled(KisPSDLayerStyleSP style, const QString &key, bool enabled)
{
    if (!style) return false;
    const QString id = key.section(QLatin1Char(':'), 0, 0);
    const int index = key.section(QLatin1Char(':'), 1, 1).toInt();

    Q_FOREACH (const EffectType &type, effectTypes()) {
        if (type.id != id) continue;
        if (index < 0 || index >= type.count(style.data())) return false;
        psd_layer_effects_shadow_base *effect = type.at(style.data(), index);
        if (!effect) return false;
        // keep it in the list when it is switched off
        effect->setEffectPresent(true);
        effect->setEffectEnabled(enabled);
        return true;
    }
    return false;
}
