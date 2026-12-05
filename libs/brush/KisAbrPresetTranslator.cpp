/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "KisAbrPresetTranslator.h"

#include "KisAbrDescriptorReader.h"

#include <QPainter>
#include <QPointF>
#include <QVector>
#include <QtMath>

#include <algorithm>
#include <optional>

namespace D = KisAbrDescriptor;

namespace
{

// Photoshop "Control" values (bVTy) of a brVr dynamics object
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

const char *controlName(int control)
{
    switch (control) {
    case ControlFade: return "Fade";
    case ControlPenPressure: return "Pen Pressure";
    case ControlPenTilt: return "Pen Tilt";
    case ControlStylusWheel: return "Stylus Wheel";
    case ControlInitialDirection: return "Initial Direction";
    case ControlDirection: return "Direction";
    case ControlInitialRotation: return "Initial Rotation";
    case ControlRotation: return "Rotation";
    default: return "Off";
    }
}

struct Dynamics {
    int control {ControlOff};
    int steps {25};
    qreal jitter {0.0};    ///< 0..1 (scatter can go up to 10)
    qreal minimum {0.0};   ///< 0..1

    bool isActive() const { return control != ControlOff || jitter > 0.0; }
};

Dynamics readDynamics(const QVariantMap &preset, const QString &key)
{
    Dynamics d;
    const QVariantMap obj = D::object(preset, key);
    if (obj.isEmpty()) return d;

    d.control = int(D::number(obj, "bVTy", 0));
    d.steps = qMax(1, int(D::number(obj, "fStp", 25)));
    d.jitter = qMax(0.0, D::fraction(obj, "jitter", 0.0));
    d.minimum = qBound(0.0, D::fraction(obj, "Mnm ", 0.0), 1.0);
    return d;
}

struct Sensor {
    QString id;
    QVector<QPointF> curve;
    QMap<QString, QString> attributes;
};

QString curveString(const QVector<QPointF> &points)
{
    QString result;
    Q_FOREACH (const QPointF &pt, points) {
        result += QString::number(qBound(0.0, pt.x(), 1.0)) + ","
                + QString::number(qBound(0.0, pt.y(), 1.0)) + ";";
    }
    return result;
}

QString sensorsXml(const QList<Sensor> &sensors)
{
    QDomDocument doc("params");
    QDomElement root = doc.createElement("params");
    doc.appendChild(root);

    auto writeSensor = [&doc](const Sensor &sensor, QDomElement &e) {
        e.setAttribute("id", sensor.id);
        for (auto it = sensor.attributes.constBegin(); it != sensor.attributes.constEnd(); ++it) {
            e.setAttribute(it.key(), it.value());
        }
        QDomElement curve = doc.createElement("curve");
        curve.appendChild(doc.createTextNode(curveString(sensor.curve)));
        e.appendChild(curve);
    };

    if (sensors.size() == 1) {
        writeSensor(sensors.first(), root);
    } else {
        root.setAttribute("id", "sensorslist");
        Q_FOREACH (const Sensor &sensor, sensors) {
            QDomElement child = doc.createElement("ChildSensor");
            writeSensor(sensor, child);
            root.appendChild(child);
        }
    }
    return doc.toString();
}

QString boolString(bool value)
{
    return value ? "true" : "false";
}

QString num(qreal value)
{
    return QString::number(value, 'g', 10);
}

class Writer
{
public:
    Writer(QMap<QString, QString> *properties, const QString &prefix = QString())
        : m_props(properties), m_prefix(prefix) {}

    void set(const QString &key, const QString &value) { (*m_props)[m_prefix + key] = value; }
    void set(const QString &key, bool value) { set(key, boolString(value)); }
    void set(const QString &key, qreal value) { set(key, num(value)); }
    void set(const QString &key, int value) { set(key, QString::number(value)); }
    void set(const QString &key, const char *value) { set(key, QString::fromLatin1(value)); }

    /**
     * Write a curve option the way KisKritaSensorPack::write() does.
     * With no sensors the option keeps a constant value (UseCurve=false).
     */
    void curveOption(const QString &id, bool checked, qreal value, const QList<Sensor> &sensors)
    {
        QList<Sensor> effective = sensors;
        if (effective.isEmpty()) {
            effective << Sensor{"pressure", {{0, 0}, {1, 1}}, {}};
        }

        set("Pressure" + id, checked);
        set(id + "Sensor", sensorsXml(effective));
        set(id + "UseCurve", !sensors.isEmpty());
        set(id + "UseSameCurve", false);
        set(id + "Value", value);
        set(id + "curveMode", 0);
        set(id + "commonCurve", "0,0;1,1;");
    }

private:
    QMap<QString, QString> *m_props;
    QString m_prefix;
};

enum class OptionKind {
    SizeLike,   ///< multiplicative options: size, opacity, flow, ratio...
    Angle,      ///< rotation: additive, in half-turns
};

/// The sensor for a Photoshop "Control" setting
std::optional<Sensor> controlSensor(const Dynamics &d, qreal minimum, OptionKind kind, const QString &what, QStringList *notes)
{
    const QVector<QPointF> rising {{0.0, minimum}, {1.0, 1.0}};

    switch (d.control) {
    case ControlOff:
        return std::nullopt;
    case ControlFade: {
        Sensor s {"fade", {}, {{"length", QString::number(d.steps)}, {"periodic", "0"}}};
        s.curve = kind == OptionKind::Angle ? QVector<QPointF>{{0.0, 0.5}, {1.0, 1.0}}
                                            : QVector<QPointF>{{0.0, 1.0}, {1.0, minimum}};
        return s;
    }
    case ControlPenPressure:
        return Sensor{"pressure", kind == OptionKind::Angle ? QVector<QPointF>{{0, 0}, {1, 1}} : rising, {}};
    case ControlPenTilt:
        if (kind == OptionKind::Angle) {
            return Sensor{"ascension", {{0, 0}, {1, 1}}, {}};
        }
        return Sensor{"declination", rising, {}};
    case ControlStylusWheel:
        return Sensor{"tangentialpressure", kind == OptionKind::Angle ? QVector<QPointF>{{0, 0}, {1, 1}} : rising, {}};
    case ControlInitialDirection:
    case ControlDirection:
        if (kind == OptionKind::Angle) {
            return Sensor{"drawingangle", {{0, 0}, {1, 1}},
                          {{"fanCornersEnabled", "0"}, {"fanCornersStep", "30"}, {"angleOffset", "0"},
                           {"lockedAngleMode", d.control == ControlInitialDirection ? "1" : "0"}}};
        }
        break;
    case ControlInitialRotation:
    case ControlRotation:
        if (kind == OptionKind::Angle) {
            if (d.control == ControlInitialRotation) {
                notes->append(QString("%1: \"Initial Rotation\" follows the pen rotation all along the stroke").arg(what));
            }
            return Sensor{"rotation", {{0, 0}, {1, 1}}, {}};
        }
        break;
    default:
        break;
    }

    notes->append(QString("%1: control \"%2\" is not supported").arg(what, controlName(d.control)));
    return std::nullopt;
}

/// a random sensor for a size-like jitter: the value drops by up to @p jitter
Sensor sizeJitterSensor(qreal jitter, qreal floor, bool perDab)
{
    const qreal low = qMax(1.0 - qMin(jitter, 1.0), floor);
    return Sensor{perDab ? "fuzzy" : "fuzzystroke", {{0.0, low}, {1.0, 1.0}}, {}};
}

/// a random sensor centred around zero, for additive options (angle, hue)
Sensor symmetricJitterSensor(qreal jitter, bool perDab, qreal shift = 0.0)
{
    const qreal j = qMin(jitter, 1.0);
    return Sensor{perDab ? "fuzzy" : "fuzzystroke",
                  {{0.0, qBound(0.0, 0.5 - j / 2 + shift, 1.0)}, {1.0, qBound(0.0, 0.5 + j / 2 + shift, 1.0)}}, {}};
}

QList<Sensor> sizeLikeSensors(const Dynamics &d, qreal minimum, bool jitterHonorsMinimum, const QString &what, QStringList *notes, bool perDab = true)
{
    QList<Sensor> sensors;
    if (std::optional<Sensor> s = controlSensor(d, minimum, OptionKind::SizeLike, what, notes)) {
        sensors << *s;
    }
    if (d.jitter > 0.0) {
        sensors << sizeJitterSensor(d.jitter, jitterHonorsMinimum ? minimum : 0.0, perDab);
    }
    return sensors;
}

struct TipResult {
    QString definition;      ///< brush_definition XML
    qreal diameter {0};
    qreal roundness {1.0};   ///< still to apply through the Ratio option
    bool flipX {false};
    bool flipY {false};
    QImage image;
};

QString autoBrushDefinition(qreal diameter, qreal roundness, qreal hardness, qreal angleRad, qreal spacing)
{
    QDomDocument doc;
    QDomElement brush = doc.createElement("Brush");
    brush.setAttribute("type", "auto_brush");
    brush.setAttribute("BrushVersion", "2");
    brush.setAttribute("angle", num(angleRad));
    brush.setAttribute("spacing", num(spacing));
    brush.setAttribute("useAutoSpacing", "0");
    brush.setAttribute("autoSpacingCoeff", "1");
    brush.setAttribute("density", "1");
    brush.setAttribute("randomness", "0");

    QDomElement gen = doc.createElement("MaskGenerator");
    gen.setAttribute("type", "circle");
    gen.setAttribute("id", "default");
    gen.setAttribute("diameter", num(qMax(1.0, diameter)));
    gen.setAttribute("ratio", num(qBound(0.01, roundness, 1.0)));
    // Krita's fade is the solid share of the radius: the same idea as hardness
    gen.setAttribute("hfade", num(qBound(0.0, hardness, 1.0)));
    gen.setAttribute("vfade", num(qBound(0.0, hardness, 1.0)));
    gen.setAttribute("spikes", "2");
    gen.setAttribute("antialiasEdges", "1");
    brush.appendChild(gen);
    doc.appendChild(brush);
    return doc.toString();
}

QImage autoBrushImage(qreal diameter, qreal roundness, qreal hardness)
{
    const int size = qBound(8, int(qCeil(diameter)), 200);
    QImage image(size, size, QImage::Format_RGB32);
    image.fill(Qt::white);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    QRadialGradient g(QPointF(size / 2.0, size / 2.0), size / 2.0);
    g.setColorAt(0.0, Qt::black);
    g.setColorAt(qBound(0.0, hardness, 0.99), Qt::black);
    g.setColorAt(1.0, Qt::white);
    p.setPen(Qt::NoPen);
    p.setBrush(g);
    p.translate(size / 2.0, size / 2.0);
    p.scale(1.0, qBound(0.05, roundness, 1.0));
    p.drawEllipse(QPointF(0, 0), size / 2.0, size / 2.0);
    return image;
}

/**
 * Translate a "Brsh" tip object (computedBrush, sampledBrush, or the
 * bristle/erodible tips that Krita cannot reproduce).
 */
TipResult translateTip(const QVariantMap &tip, qreal spacing, const KisAbrPresetTranslator::TipResolver &tipResolver, const QString &what, QStringList *notes)
{
    TipResult r;
    const QString cls = tip.value("_class").toString();

    r.diameter = qMax(1.0, D::number(tip, "Dmtr", 25.0));
    const qreal angle = D::number(tip, "Angl", 0.0);
    const qreal angleRad = qDegreesToRadians(angle);
    r.roundness = qBound(0.01, D::fraction(tip, "Rndn", 1.0), 1.0);
    r.flipX = D::boolean(tip, "flipX");
    r.flipY = D::boolean(tip, "flipY");

    if (cls == "sampledBrush") {
        const QString sampleId = D::string(tip, "sampledData");
        const KisAbrPresetTranslator::TipInfo info = tipResolver ? tipResolver(sampleId) : KisAbrPresetTranslator::TipInfo();

        if (info.valid) {
            const qreal nativeSize = qMax(1, qMax(info.size.width(), info.size.height()));

            QDomDocument doc;
            QDomElement brush = doc.createElement("Brush");
            brush.setAttribute("type", info.brushType.isEmpty() ? QString("abr_brush") : info.brushType);
            brush.setAttribute("BrushVersion", "2");
            brush.setAttribute("filename", info.filename);
            brush.setAttribute("name", info.filename);
            brush.setAttribute("md5sum", info.md5sum);
            brush.setAttribute("spacing", num(spacing));
            brush.setAttribute("useAutoSpacing", "0");
            brush.setAttribute("autoSpacingCoeff", "1");
            brush.setAttribute("angle", num(angleRad));
            brush.setAttribute("scale", num(r.diameter / nativeSize));
            brush.setAttribute("brushApplication", "0"); // alpha mask
            doc.appendChild(brush);

            r.definition = doc.toString();
            r.image = info.image;
            return r;
        }

        notes->append(QString("%1: brush tip image \"%2\" is missing from the file, a round tip is used").arg(what, sampleId));
        r.definition = autoBrushDefinition(r.diameter, r.roundness, 1.0, angleRad, spacing);
        r.image = autoBrushImage(r.diameter, r.roundness, 1.0);
        r.roundness = 1.0;
        return r;
    }

    qreal hardness = 1.0;
    if (cls == "computedBrush") {
        hardness = D::fraction(tip, "Hrdn", 1.0);
    } else if (cls == "dBrush") {
        notes->append(QString("%1: bristle tip is shown as a round tip (bristle tips need Krita's Bristle engine)").arg(what));
        hardness = 0.8;
        r.roundness = 1.0;
    } else if (cls == "dTips") {
        notes->append(QString("%1: erodible/airbrush tip is shown as a round tip").arg(what));
        const int tipsType = int(D::number(tip, "dtipsType", 0));
        hardness = tipsType == 5 ? 0.0 : 1.0;
        r.roundness = 1.0;
    } else {
        notes->append(QString("%1: unknown brush tip type \"%2\", a round tip is used").arg(what, cls));
    }

    r.definition = autoBrushDefinition(r.diameter, r.roundness, hardness, angleRad, spacing);
    r.image = autoBrushImage(r.diameter, r.roundness, hardness);
    r.roundness = 1.0;  // already part of the auto brush
    return r;
}

/// spacing of a tip object, as a fraction of the diameter
qreal tipSpacing(const QVariantMap &tip, const QString &what, QStringList *notes)
{
    qreal spacing = D::fraction(tip, "Spcn", 0.25);
    if (!D::boolean(tip, "Intr", true)) {
        notes->append(QString("%1: spacing is off in Photoshop (dabs follow the pen speed); 25% spacing is used").arg(what));
        spacing = 0.25;
    }
    return spacing;
}

QImage makeThumbnail(const QImage &tip)
{
    const int size = 200;
    QImage thumb(size, size, QImage::Format_ARGB32);
    thumb.fill(Qt::white);
    if (!tip.isNull()) {
        QImage scaled = tip.scaled(size - 20, size - 20, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        QPainter p(&thumb);
        p.drawImage((size - scaled.width()) / 2, (size - scaled.height()) / 2, scaled);
    }
    return thumb;
}

int texturingModeForBlendMode(const QString &key, bool *supported)
{
    const QString mode = KisAbrPresetTranslator::canonicalBlendMode(key);
    *supported = true;
    if (mode == "Mltp") return 0;          // MULTIPLY
    if (mode == "Sbtr") return 1;          // SUBTRACT
    if (mode == "Drkn") return 4;          // DARKEN
    if (mode == "Ovrl") return 5;          // OVERLAY
    if (mode == "CDdg") return 6;          // COLOR_DODGE
    if (mode == "CBrn") return 7;          // COLOR_BURN
    if (mode == "linearDodge") return 8;   // LINEAR_DODGE
    if (mode == "lbrn") return 9;          // LINEAR_BURN
    if (mode == "hMix") return 10;         // HARD_MIX_PHOTOSHOP
    if (mode == "hght") return 14;         // HEIGHT_PHOTOSHOP
    if (mode == "lHgt") return 15;         // LINEAR_HEIGHT_PHOTOSHOP
    *supported = false;
    return 0;
}

QString maskingOpForBlendMode(const QString &key, bool *supported)
{
    const QString mode = KisAbrPresetTranslator::canonicalBlendMode(key);
    *supported = true;
    if (mode == "Mltp") return "multiply";
    if (mode == "Drkn") return "darken";
    if (mode == "Ovrl") return "overlay";
    if (mode == "CDdg") return "dodge";
    if (mode == "CBrn") return "burn";
    if (mode == "lbrn") return "linear_burn";
    if (mode == "linearDodge") return "linear_dodge";
    if (mode == "hMix") return "hard_mix_photoshop";
    if (mode == "Sbtr") return "subtract";
    // Photoshop's Dual Brush Height and Linear Height: compared with a
    // Photoshop stroke (Gouache G Round Grain, 2026-12), Multiply gives the
    // same soft, grainy edge. The texture's height formulas at full
    // strength cut a hard, aliased edge instead.
    if (mode == "hght" || mode == "lHgt") return "multiply";
    *supported = false;
    return "multiply";
}

} // namespace

QString KisAbrPresetTranslator::compositeOpForBlendMode(const QString &mode)
{
    static const QMap<QString, QString> modes {
        {"Nrml", "normal"}, {"Dslv", "dissolve"}, {"Bhnd", "behind"}, {"Clar", "clear"},
        {"Drkn", "darken"}, {"Mltp", "multiply"}, {"CBrn", "burn"}, {"linearBurn", "linear_burn"},
        {"darkerColor", "darker color"}, {"Lghn", "lighten"}, {"Scrn", "screen"}, {"CDdg", "dodge"},
        {"linearDodge", "linear_dodge"}, {"lighterColor", "lighter color"}, {"Ovrl", "overlay"},
        {"SftL", "soft_light"}, {"HrdL", "hard_light"}, {"vividLight", "vivid_light"},
        {"linearLight", "linear light"}, {"pinLight", "pin_light"}, {"hardMix", "hard_mix_photoshop"},
        {"Dfrn", "diff"}, {"Xclu", "exclusion"}, {"Sbtr", "subtract"}, {"divide", "divide"},
        {"H   ", "hue"}, {"Strt", "saturation"}, {"Clr ", "color"}, {"Lmns", "luminize"},
        // the short keys Photoshop writes in brush presets
        {"lbrn", "linear_burn"}, {"hMix", "hard_mix_photoshop"},
    };
    return modes.value(mode, "normal");
}

KisAbrPresetTranslator::Result KisAbrPresetTranslator::translate(const QVariantMap &preset,
                                                                 const TipResolver &tipResolver,
                                                                 const PatternResolver &patternResolver)
{
    Result result;
    result.name = D::string(preset, "Nm  ");
    if (result.name.isEmpty()) {
        result.name = "Imported brush";
    }

    const QVariantMap tip = D::object(preset, "Brsh");
    if (tip.isEmpty()) {
        result.notes << "the preset has no brush tip";
        return result;
    }

    QStringList &notes = result.notes;
    Writer w(&result.properties);

    const QVariantMap toolOptions = D::object(preset, "toolOptions");
    const bool hasToolOptions = !toolOptions.isEmpty();
    if (hasToolOptions && toolOptions.value("_class").toString() != "PbTl") {
        notes << QString("made for the \"%1\" tool, imported as a regular brush").arg(toolOptions.value("_class").toString());
    }

    // ---- Brush Tip Shape + Scattering (spacing / count) ----------------

    const bool useScatter = D::boolean(preset, "useScatter");
    const qreal spacing = tipSpacing(tip, "Brush Tip Shape", &notes);

    const TipResult mainTip = translateTip(tip, spacing, tipResolver, "Brush Tip Shape", &notes);

    w.set("brush_definition", mainTip.definition);
    const QString toolMode = hasToolOptions ? D::string(toolOptions, "Md  ", "Nrml") : QString("Nrml");
    if (compositeOpForBlendMode(toolMode) == "normal" && toolMode != "Nrml") {
        notes << QString("brush mode \"%1\" is shown as Normal").arg(toolMode);
    }
    w.set("CompositeOp", compositeOpForBlendMode(toolMode));
    w.set("EraserMode", false);
    w.set("PaintOpAction", 2);
    w.set("ColorSource/Type", "plain");

    // ---- Shape Dynamics -------------------------------------------------

    const bool useTipDynamics = D::boolean(preset, "useTipDynamics");
    const bool pressureOverridesSize = hasToolOptions && D::boolean(toolOptions, "usePressureOverridesSize");
    const bool pressureOverridesOpacity = hasToolOptions && D::boolean(toolOptions, "usePressureOverridesOpacity");

    {   // Size
        QList<Sensor> sensors;
        const qreal minimum = useTipDynamics ? D::fraction(preset, "minimumDiameter", 0.0) : 0.0;
        if (useTipDynamics) {
            Dynamics size = readDynamics(preset, "szVr");
            sensors = sizeLikeSensors(size, minimum, true, "Size", &notes);
        }
        if (pressureOverridesSize && std::none_of(sensors.begin(), sensors.end(), [](const Sensor &s) { return s.id == "pressure"; })) {
            sensors.prepend(Sensor{"pressure", {{0.0, minimum}, {1.0, 1.0}}, {}});
        }
        w.curveOption("Size", !sensors.isEmpty(), 1.0, sensors);
    }

    {   // Angle
        QList<Sensor> sensors;
        if (useTipDynamics) {
            const Dynamics angle = readDynamics(preset, "angleDynamics");
            if (std::optional<Sensor> s = controlSensor(angle, 0.0, OptionKind::Angle, "Angle", &notes)) {
                sensors << *s;
            }
            if (angle.jitter > 0.0) {
                sensors << symmetricJitterSensor(angle.jitter, true);
            }
        }
        w.curveOption("Rotation", !sensors.isEmpty(), 1.0, sensors);
    }

    {   // Roundness
        QList<Sensor> sensors;
        if (useTipDynamics) {
            const Dynamics roundness = readDynamics(preset, "roundnessDynamics");
            const qreal minimum = D::fraction(preset, "minimumRoundness", 0.0);
            sensors = sizeLikeSensors(roundness, minimum, true, "Roundness", &notes);
        }
        const bool hasStaticRoundness = mainTip.roundness < 0.999;
        w.curveOption("Ratio", hasStaticRoundness || !sensors.isEmpty(), mainTip.roundness, sensors);
    }

    {   // Flips: the fixed flips of the tip, plus the flip jitter
        const bool jitterX = useTipDynamics && D::boolean(preset, "flipX");
        const bool jitterY = useTipDynamics && D::boolean(preset, "flipY");
        QList<Sensor> sensors;
        if (jitterX || jitterY) {
            sensors << Sensor{"fuzzy", {{0, 0}, {1, 1}}, {}};
        }
        w.curveOption("Mirror", jitterX || jitterY, 1.0, sensors);
        w.set("HorizontalMirrorEnabled", jitterX);
        w.set("VerticalMirrorEnabled", jitterY);
        w.set("MirrorIndependentAxes", jitterX && jitterY);
        w.set("MirrorFixedHorizontal", mainTip.flipX);
        w.set("MirrorFixedVertical", mainTip.flipY);
    }

    if (useTipDynamics) {
        if (D::boolean(preset, "brushProjection")) {
            notes << "Shape Dynamics: Brush Projection is not supported";
        }
    }

    // ---- Scattering -------------------------------------------------------

    {
        QList<Sensor> sensors;
        qreal amount = 0.0;
        bool bothAxes = true;
        if (useScatter) {
            const Dynamics scatter = readDynamics(preset, "scatterDynamics");
            // Photoshop goes to 1000%, Krita to 500% of a wider offset range
            amount = qBound(0.0, scatter.jitter * 0.5, 5.0);
            if (std::optional<Sensor> s = controlSensor(scatter, 0.0, OptionKind::SizeLike, "Scattering", &notes)) {
                sensors << *s;
            }
            bothAxes = D::boolean(preset, "bothAxes");
        }
        w.curveOption("Scatter", useScatter && amount > 0.0, amount, sensors);
        w.set("Scattering/AxisX", bothAxes);
        w.set("Scattering/AxisY", true);
    }

    {   // Count and Count Jitter
        const int count = useScatter ? qBound(1, qRound(D::number(preset, "Cnt ", 1.0)), 16) : 1;
        QList<Sensor> sensors;
        if (count > 1) {
            const Dynamics countDynamics = readDynamics(preset, "countDynamics");
            sensors = sizeLikeSensors(countDynamics, countDynamics.minimum, false, "Count", &notes);
        }
        w.curveOption("Count", count > 1, 1.0, sensors);
        w.set("Count/count", count);
    }

    // ---- Texture ------------------------------------------------------------

    {
        const bool useTexture = D::boolean(preset, "useTexture");
        const QVariantMap pattern = D::object(preset, "Txtr");
        bool enabled = false;

        if (useTexture && !pattern.isEmpty()) {
            const QString patternId = D::string(pattern, "Idnt");
            const QString patternName = D::string(pattern, "Nm  ");
            const PatternInfo info = patternResolver ? patternResolver(patternId, patternName) : PatternInfo();

            if (info.valid) {
                enabled = true;
                bool modeSupported = true;
                const QString blendMode = D::string(preset, "textureBlendMode", "Mltp");
                const int mode = texturingModeForBlendMode(blendMode, &modeSupported);
                if (!modeSupported) {
                    notes << QString("Texture: blend mode \"%1\" is shown as Multiply").arg(blendMode);
                }

                w.set("Texture/Pattern/Enabled", true);
                w.set("Texture/Pattern/Scale", qMax(0.01, D::fraction(preset, "textureScale", 1.0)));
                w.set("Texture/Pattern/Brightness", qBound(-1.0, -D::number(preset, "textureBrightness", 0.0) / 150.0, 1.0));
                w.set("Texture/Pattern/Contrast", qBound(0.0, 1.0 + D::number(preset, "textureContrast", 0.0) / 100.0, 2.0));
                w.set("Texture/Pattern/NeutralPoint", 0.5);
                w.set("Texture/Pattern/OffsetX", 0);
                w.set("Texture/Pattern/OffsetY", 0);
                w.set("Texture/Pattern/isRandomOffsetX", false);
                w.set("Texture/Pattern/isRandomOffsetY", false);
                w.set("Texture/Pattern/TexturingMode", mode);
                w.set("Texture/Pattern/UseSoftTexturing", false);
                w.set("Texture/Pattern/CutoffPolicy", 0);
                w.set("Texture/Pattern/CutoffLeft", 0);
                w.set("Texture/Pattern/CutoffRight", 255);
                w.set("Texture/Pattern/Invert", D::boolean(preset, "InvT"));
                w.set("Texture/Pattern/AutoInvertOnErase", false);
                w.set("Texture/Pattern/PatternMD5Sum", info.md5sum);
                w.set("Texture/Pattern/PatternFileName", info.filename);
                w.set("Texture/Pattern/Name", info.name);
                w.set("Texture/Pattern/Pattern", QString::fromLatin1(info.data.toBase64()));

                QList<Sensor> sensors;
                if (D::boolean(preset, "TxtC", true)) {
                    const Dynamics depth = readDynamics(preset, "textureDepthDynamics");
                    sensors = sizeLikeSensors(depth, D::fraction(preset, "minimumDepth", 0.0), true, "Texture depth", &notes);
                }
                // With "Texture Each Tip" off the texture is applied to the
                // stroke as a whole. Wash mode gives the same result: each
                // dab is textured, but the dabs don't build up.
                w.curveOption("Texture/Strength/", true, qBound(0.0, D::fraction(preset, "textureDepth", 1.0), 1.0), sensors);

            } else {
                notes << QString("Texture: pattern \"%1\" is not in the file").arg(patternName);
            }
        }

        if (!enabled) {
            w.set("Texture/Pattern/Enabled", false);
        }
    }

    // ---- Dual Brush -----------------------------------------------------------

    {
        const QVariantMap dual = D::object(preset, "dualBrush");
        const bool useDual = D::boolean(dual, "useDualBrush");
        w.set("MaskingBrush/Enabled", useDual);

        if (useDual) {
            const QVariantMap dualTip = D::object(dual, "Brsh");
            if (dualTip.isEmpty()) {
                notes << "Dual Brush: the second tip is missing";
                w.set("MaskingBrush/Enabled", false);
            } else {
                Writer mw(&result.properties, "MaskingBrush/Preset/");

                qreal dualSpacing = tipSpacing(dualTip, "Dual Brush", &notes);
                // the dual brush stores its own spacing next to the tip
                if (dual.contains("Spcn")) {
                    dualSpacing = D::fraction(dual, "Spcn", dualSpacing);
                }
                const bool dualScatter = D::boolean(dual, "useScatter", true);

                const TipResult maskTip = translateTip(dualTip, dualSpacing, tipResolver, "Dual Brush", &notes);

                bool modeSupported = true;
                const QString blendMode = D::string(dual, "BlnM", "Mltp");
                const QString op = maskingOpForBlendMode(blendMode, &modeSupported);
                if (!modeSupported) {
                    notes << QString("Dual Brush: blend mode \"%1\" is shown as Multiply").arg(blendMode);
                }

                w.set("MaskingBrush/MaskingCompositeOp", op);
                w.set("MaskingBrush/UseMasterSize", true);
                w.set("MaskingBrush/MasterSizeCoeff", qBound(0.01, maskTip.diameter / qMax(1.0, mainTip.diameter), 100.0));

                mw.set("brush_definition", maskTip.definition);
                mw.curveOption("Size", false, 1.0, {});
                mw.curveOption("Rotation", false, 1.0, {});
                mw.curveOption("Ratio", maskTip.roundness < 0.999, maskTip.roundness, {});

                const bool randomFlip = D::boolean(dual, "Flip");
                mw.curveOption("Mirror", randomFlip, 1.0, randomFlip ? QList<Sensor>{Sensor{"fuzzy", {{0, 0}, {1, 1}}, {}}} : QList<Sensor>{});
                mw.set("HorizontalMirrorEnabled", randomFlip);
                mw.set("VerticalMirrorEnabled", false);

                qreal amount = 0.0;
                QList<Sensor> scatterSensors;
                if (dualScatter) {
                    const Dynamics scatter = readDynamics(dual, "scatterDynamics");
                    amount = qBound(0.0, scatter.jitter * 0.5, 5.0);
                    if (std::optional<Sensor> s = controlSensor(scatter, 0.0, OptionKind::SizeLike, "Dual Brush scattering", &notes)) {
                        scatterSensors << *s;
                    }
                }
                mw.curveOption("Scatter", amount > 0.0, amount, scatterSensors);
                mw.set("Scattering/AxisX", D::boolean(dual, "bothAxes"));
                mw.set("Scattering/AxisY", true);

                // the dual tip is painted by a brush of its own, so Count works the same way
                const int dualCount = dualScatter ? qBound(1, qRound(D::number(dual, "Cnt ", 1.0)), 16) : 1;
                mw.curveOption("Count", dualCount > 1, 1.0, {});
                mw.set("Count/count", dualCount);
                mw.curveOption("Opacity", false, 1.0, {});
                mw.curveOption("Flow", false, 1.0, {});
            }
        }
    }

    // ---- Color Dynamics -------------------------------------------------------

    {
        const bool useColor = D::boolean(preset, "useColorDynamics");
        QList<Sensor> mix, hue, saturation, value;

        if (useColor) {
            const bool perDab = D::boolean(preset, "colorDynamicsPerTip", true);

            const Dynamics fgbg = readDynamics(preset, "clVr");
            // Krita mixes towards the foreground color as the value grows
            if (std::optional<Sensor> s = controlSensor(fgbg, fgbg.minimum, OptionKind::SizeLike, "Foreground/Background", &notes)) {
                mix << *s;
            }
            if (fgbg.jitter > 0.0) {
                mix << sizeJitterSensor(fgbg.jitter, 0.0, perDab);
            }

            const qreal hueJitter = D::fraction(preset, "H   ", 0.0);
            const qreal satJitter = D::fraction(preset, "Strt", 0.0);
            const qreal briJitter = D::fraction(preset, "Brgh", 0.0);
            const qreal purity = D::fraction(preset, "purity", 0.0);

            if (hueJitter > 0.0) hue << symmetricJitterSensor(hueJitter, perDab);
            if (satJitter > 0.0 || qAbs(purity) > 0.0) saturation << symmetricJitterSensor(satJitter, perDab, purity / 2.0);
            if (briJitter > 0.0) value << symmetricJitterSensor(briJitter, perDab);
        }

        w.curveOption("Mix", !mix.isEmpty(), 1.0, mix);
        w.curveOption("h", !hue.isEmpty(), 1.0, hue);
        w.curveOption("s", !saturation.isEmpty(), 1.0, saturation);
        w.curveOption("v", !value.isEmpty(), 1.0, value);
        w.curveOption("Darken", false, 1.0, {});
    }

    // ---- Transfer ---------------------------------------------------------------

    {
        const bool usePaintDynamics = D::boolean(preset, "usePaintDynamics");
        QList<Sensor> opacity, flow;

        if (usePaintDynamics) {
            const Dynamics op = readDynamics(preset, "opVr");
            opacity = sizeLikeSensors(op, op.minimum, false, "Opacity", &notes);
            const Dynamics fl = readDynamics(preset, "prVr");
            flow = sizeLikeSensors(fl, fl.minimum, false, "Flow", &notes);

            if (readDynamics(preset, "wtVr").isActive() || readDynamics(preset, "mxVr").isActive()) {
                notes << "Transfer: Wetness and Mix jitter only apply to the Mixer Brush";
            }
        }
        if (pressureOverridesOpacity && std::none_of(opacity.begin(), opacity.end(), [](const Sensor &s) { return s.id == "pressure"; })) {
            opacity.prepend(Sensor{"pressure", {{0.0, 0.0}, {1.0, 1.0}}, {}});
        }

        const qreal opacityValue = hasToolOptions ? qBound(0.0, D::number(toolOptions, "Opct", 100.0) / 100.0, 1.0) : 1.0;
        const qreal flowValue = hasToolOptions ? qBound(0.01, D::number(toolOptions, "flow", 100.0) / 100.0, 1.0) : 1.0;

        w.curveOption("Opacity", true, opacityValue, opacity);
        w.curveOption("Flow", true, flowValue, flow);
    }

    // ---- other options --------------------------------------------------------------

    w.set("PaintOpSettings/isAirbrushing", D::boolean(preset, "Rpt "));
    w.set("PaintOpSettings/ignoreSpacing", false);

    w.set("DabEffects/WetEdges", D::boolean(preset, "Wtdg"));
    w.set("DabEffects/Noise", D::boolean(preset, "Nose"));
    // kept for the Brush Settings panel, which carries the texture over
    // to the next preset when it is on
    w.set("ProtectTexture", D::boolean(preset, "useTexture") && D::boolean(preset, "protectTexture"));

    {   // Brush Pose
        const bool usePose = D::boolean(preset, "useBrushPose");
        w.set("BrushPose/Enabled", usePose);
        if (usePose) {
            w.set("BrushPose/TiltX", qBound(-1.0, D::number(preset, "brushPoseTiltX", 0.0) / 100.0, 1.0));
            w.set("BrushPose/TiltY", qBound(-1.0, D::number(preset, "brushPoseTiltY", 0.0) / 100.0, 1.0));
            w.set("BrushPose/Rotation", D::number(preset, "brushPoseAngle", 0.0));
            w.set("BrushPose/Pressure", qBound(0.0, D::fraction(preset, "brushPosePressure", 1.0), 1.0));
            w.set("BrushPose/OverrideTiltX", D::boolean(preset, "overridePoseTiltX"));
            w.set("BrushPose/OverrideTiltY", D::boolean(preset, "overridePoseTiltY"));
            w.set("BrushPose/OverrideRotation", D::boolean(preset, "overridePoseAngle"));
            w.set("BrushPose/OverridePressure", D::boolean(preset, "overridePosePressure"));
        }
    }
    if (hasToolOptions && D::boolean(toolOptions, "smoothing")) {
        notes << "Smoothing is a tool setting in Krita and is not stored in the preset";
    }

    result.thumbnail = makeThumbnail(mainTip.image);
    result.valid = true;
    return result;
}

QDomDocument KisAbrPresetTranslator::toPresetXml(const Result &result)
{
    QDomDocument doc;
    QDomElement root = doc.createElement("Preset");
    root.setAttribute("paintopid", "paintbrush");
    root.setAttribute("name", result.name);
    doc.appendChild(root);

    for (auto it = result.properties.constBegin(); it != result.properties.constEnd(); ++it) {
        QDomElement param = doc.createElement("param");
        param.setAttribute("name", it.key());
        param.setAttribute("type", "string");
        param.appendChild(doc.createCDATASection(it.value()));
        root.appendChild(param);
    }
    return doc;
}

QString KisAbrPresetTranslator::blendModeForCompositeOp(const QString &compositeOp)
{
    static const QStringList keys {
        "Nrml", "Dslv", "Bhnd", "Clar", "Drkn", "Mltp", "CBrn", "linearBurn", "darkerColor",
        "Lghn", "Scrn", "CDdg", "linearDodge", "lighterColor", "Ovrl", "SftL", "HrdL",
        "vividLight", "linearLight", "pinLight", "hardMix", "Dfrn", "Xclu", "Sbtr", "divide",
        "H   ", "Strt", "Clr ", "Lmns",
    };
    Q_FOREACH (const QString &key, keys) {
        if (compositeOpForBlendMode(key) == compositeOp) {
            return key;
        }
    }
    return QString();
}

int KisAbrPresetTranslator::textureModeForBlendMode(const QString &mode, bool *supported)
{
    bool ok = true;
    const int result = texturingModeForBlendMode(mode, &ok);
    if (supported) *supported = ok;
    return result;
}

QString KisAbrPresetTranslator::dualBrushOpForBlendMode(const QString &mode, bool *supported)
{
    bool ok = true;
    const QString result = maskingOpForBlendMode(mode, &ok);
    if (supported) *supported = ok;
    return result;
}

QStringList KisAbrPresetTranslator::textureBlendModes()
{
    return {"Mltp", "Sbtr", "Drkn", "Ovrl", "CDdg", "CBrn", "lbrn", "hMix", "lHgt", "hght"};
}

QStringList KisAbrPresetTranslator::dualBrushBlendModes()
{
    return {"Mltp", "Drkn", "Ovrl", "CDdg", "CBrn", "lbrn", "hMix", "lHgt"};
}

QString KisAbrPresetTranslator::canonicalBlendMode(const QString &mode)
{
    // Earlier ImageStudio builds saved these spellings in the Brush
    // Settings model; Photoshop writes the short keys.
    if (mode == "linearBurn") return "lbrn";
    if (mode == "hardMix") return "hMix";
    if (mode == "linearHeight") return "lHgt";
    if (mode == "Hght") return "hght";
    return mode;
}
