/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef KIS_BRUSH_SETTINGS_MODEL_H
#define KIS_BRUSH_SETTINGS_MODEL_H

#include <functional>

#include <QByteArray>
#include <QMap>
#include <QString>
#include <QVariant>
#include <QVariantMap>

#include "KisAbrPresetTranslator.h"
#include "kritabrush_export.h"

/**
 * The settings shown by the Brush Settings panel.
 *
 * The model has the shape of a Photoshop "brushPreset" descriptor, the
 * same map KisAbrPresetTranslator reads from .abr files, so a brush looks
 * the same in the panel whether it was imported or made here. The panel
 * edits the model and KisAbrPresetTranslator turns it into the properties
 * of a "paintbrush" preset.
 *
 * Percentages are plain numbers (50 means 50%), sizes are pixels and
 * angles are degrees. Brush tips and patterns that live in Krita's
 * resources are referenced by resourceId().
 *
 * The model is saved in the preset (property ModelProperty) so that it
 * survives a round trip. For presets that don't have it, or whose
 * settings were changed elsewhere, fromProperties() rebuilds it from the
 * preset's settings.
 *
 * Only QtCore/QtGui/QtXml are used, so this can be tested without Krita.
 */
namespace KisBrushSettingsModel
{

/// the preset property that keeps the model, as JSON
BRUSH_EXPORT extern const QString ModelProperty;

/// the preset property for Protect Texture
BRUSH_EXPORT extern const QString ProtectTextureProperty;

/// Photoshop "Control" values of a dynamics ("brVr") object
enum Control {
    ControlOff = 0,
    ControlFade = 1,
    ControlPenPressure = 2,
    ControlPenTilt = 3,
    ControlStylusWheel = 4,
    ControlInitialDirection = 5,
    ControlDirection = 6,
    ControlInitialRotation = 7,
    ControlRotation = 8,
};

/// the sections of the panel, in Photoshop's order
enum Section {
    BrushTipShape = 0,
    ShapeDynamics,
    Scattering,
    Texture,
    DualBrush,
    ColorDynamics,
    Transfer,
    BrushPose,
    Noise,
    WetEdges,
    BuildUp,
    Smoothing,
    ProtectTexture,
    SectionCount
};

/// the key that turns @p section on and off ("useTipDynamics", "Wtdg", ...)
BRUSH_EXPORT QString sectionKey(Section section);

/// the model keys that belong to @p section, used for the section locks
BRUSH_EXPORT QStringList sectionKeys(Section section);

BRUSH_EXPORT bool isSectionEnabled(const QVariantMap &model, Section section);
BRUSH_EXPORT void setSectionEnabled(QVariantMap *model, Section section, bool enabled);

/// a reference to a Krita brush tip or pattern, as kept in the model
BRUSH_EXPORT QString resourceId(const QString &md5sum, const QString &filename);
BRUSH_EXPORT bool parseResourceId(const QString &id, QString *md5sum, QString *filename);

/// a dynamics ("brVr") object
BRUSH_EXPORT QVariantMap dynamics(int control = ControlOff, qreal jitter = 0.0, qreal minimum = 0.0, int fadeSteps = 25);

/// a round tip ("computedBrush")
BRUSH_EXPORT QVariantMap computedTip(qreal diameter, qreal hardness, qreal spacing = 25.0,
                                     qreal angle = 0.0, qreal roundness = 100.0);

/// a tip from an image ("sampledBrush"), @p sampleId is a resourceId()
BRUSH_EXPORT QVariantMap sampledTip(const QString &sampleId, qreal diameter, qreal spacing = 25.0,
                                    qreal angle = 0.0, qreal roundness = 100.0);

/// a new brush: Photoshop's default hard round tip, 30 px, everything off
BRUSH_EXPORT QVariantMap defaultModel();

/// make sure every key the panel shows exists, with Photoshop's defaults
BRUSH_EXPORT QVariantMap withDefaults(const QVariantMap &model);

BRUSH_EXPORT QByteArray toJson(const QVariantMap &model);
BRUSH_EXPORT QVariantMap fromJson(const QByteArray &json, bool *ok = nullptr);

/**
 * Replace the ids of tips and patterns that the resolvers find by their
 * resourceId(), so that a model read from an .abr file keeps working
 * after the import.
 */
BRUSH_EXPORT QVariantMap withResourceIds(const QVariantMap &model,
                                         const KisAbrPresetTranslator::TipResolver &tipResolver,
                                         const KisAbrPresetTranslator::PatternResolver &patternResolver);

/**
 * Translate the model into "paintbrush" preset properties, including the
 * model itself (ModelProperty).
 */
BRUSH_EXPORT KisAbrPresetTranslator::Result toProperties(const QVariantMap &model,
                                                        const KisAbrPresetTranslator::TipResolver &tipResolver,
                                                        const KisAbrPresetTranslator::PatternResolver &patternResolver);

/// true when two property values mean the same (numbers, XML, text)
BRUSH_EXPORT bool sameValue(const QString &a, const QString &b);

using PropertyGetter = std::function<QVariant(const QString &key)>;

/**
 * The model a preset was made with, if the preset still matches it:
 * the saved model is translated again and compared with the preset's
 * current settings.
 */
BRUSH_EXPORT bool savedModel(const PropertyGetter &settings,
                             const KisAbrPresetTranslator::TipResolver &tipResolver,
                             const KisAbrPresetTranslator::PatternResolver &patternResolver,
                             QVariantMap *model);

/// tip images known to the reverse translation, by resourceId()
using TipLookup = std::function<KisAbrPresetTranslator::TipInfo(const QString &md5sum, const QString &filename)>;

/**
 * Rebuild the model from the settings of a "paintbrush" preset that was
 * not made with the panel. Options that Photoshop doesn't have are left
 * out; they stay in the preset as they are, since applying a model only
 * writes the options the panel knows.
 */
BRUSH_EXPORT QVariantMap fromProperties(const PropertyGetter &settings, const TipLookup &tipLookup);

/// the model of a preset: the saved one if it still matches, otherwise rebuilt
BRUSH_EXPORT QVariantMap modelForPreset(const PropertyGetter &settings,
                                        const KisAbrPresetTranslator::TipResolver &tipResolver,
                                        const KisAbrPresetTranslator::PatternResolver &patternResolver,
                                        const TipLookup &tipLookup);

}

#endif // KIS_BRUSH_SETTINGS_MODEL_H
