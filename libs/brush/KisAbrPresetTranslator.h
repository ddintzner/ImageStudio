/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef KIS_ABR_PRESET_TRANSLATOR_H
#define KIS_ABR_PRESET_TRANSLATOR_H

#include <functional>

#include <QDomDocument>
#include <QImage>
#include <QMap>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QVariantMap>

#include "kritabrush_export.h"

/**
 * Translates one Photoshop brush preset (a "brushPreset" object from the
 * `desc` section of an .abr file) into the settings of a Krita
 * "paintbrush" (pixel engine) preset.
 *
 * Mapping, Photoshop panel -> Krita option:
 *
 *  Brush Tip Shape   -> brush_definition (abr_brush tip, or auto_brush for
 *                       computed round tips), angle, spacing, Ratio for the
 *                       roundness of sampled tips, Mirror for tip flips
 *  Shape Dynamics    -> Size, Rotation, Ratio, Mirror sensors
 *  Scattering        -> Scatter (+ spacing for Count)
 *  Texture           -> Texture/Pattern + Texture strength (depth) sensors
 *  Dual Brush        -> Masking brush
 *  Color Dynamics    -> Mix (foreground/background), Hue, Saturation, Value
 *  Transfer          -> Opacity and Flow sensors
 *  Build-up          -> Airbrush
 *
 * Photoshop "Control" settings become sensors: Fade -> Fade,
 * Pen Pressure -> Pressure, Pen Tilt -> Tilt elevation (Tilt direction for
 * the angle), Stylus Wheel -> Tangential pressure, Direction -> Drawing angle,
 * Initial Direction -> locked Drawing angle, Rotation -> Rotation.
 * Jitter becomes a Fuzzy Dab (or Fuzzy Stroke) sensor whose curve covers
 * the jitter range, and "Minimum" settings set the low end of the curves.
 *
 * Features without a Krita equivalent are listed in Result::notes.
 *
 * Only QtCore/QtGui/QtXml are used here, so the translation can be tested
 * without a running Krita.
 */
class BRUSH_EXPORT KisAbrPresetTranslator
{
public:
    /// a brush tip from the `samp` section, as registered in Krita
    struct TipInfo {
        bool valid {false};
        QString filename;  ///< resource filename of the KisAbrBrush
        QString md5sum;
        QSize size;        ///< native size of the tip image
        QImage image;      ///< used for the preset thumbnail
    };

    /// a pattern from the `patt` section
    struct PatternInfo {
        bool valid {false};
        QString name;
        QString filename;  ///< resource filename of the pattern
        QString md5sum;    ///< hex md5 of the file data
        QByteArray data;   ///< the pattern as a file (PNG), embedded in the preset
    };

    using TipResolver = std::function<TipInfo(const QString &sampleId)>;
    using PatternResolver = std::function<PatternInfo(const QString &patternId, const QString &patternName)>;

    struct Result {
        bool valid {false};
        QString name;
        QMap<QString, QString> properties;
        QStringList notes;         ///< Photoshop features that could not be mapped
        QImage thumbnail;
    };

    static Result translate(const QVariantMap &brushPreset,
                            const TipResolver &tipResolver,
                            const PatternResolver &patternResolver);

    /// the preset as the XML that KisPaintOpPreset::fromXML() reads
    static QDomDocument toPresetXml(const Result &result);

    /// Krita composite op for a Photoshop blend mode key ("Mltp", ...)
    static QString compositeOpForBlendMode(const QString &mode);
};

#endif // KIS_ABR_PRESET_TRANSLATOR_H
