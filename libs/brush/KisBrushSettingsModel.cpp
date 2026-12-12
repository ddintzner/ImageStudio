/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "KisBrushSettingsModel.h"

#include "KisAbrDescriptorReader.h"

#include <QDomDocument>
#include <QDomElement>
#include <QJsonDocument>
#include <QPointF>
#include <QVector>
#include <QtMath>

namespace D = KisAbrDescriptor;

namespace KisBrushSettingsModel
{

const QString ModelProperty = "BrushSettingsModel";
const QString ProtectTextureProperty = "ProtectTexture";

namespace
{

const QString ResourcePrefix = "krita:";

QVariantMap object(const QString &cls, const QList<QPair<QString, QVariant>> &items)
{
    QVariantMap result;
    result["_class"] = cls;
    for (const auto &item : items) {
        result[item.first] = item.second;
    }
    return result;
}

/// set @p key to @p value unless the model already has it
void ensure(QVariantMap *model, const QString &key, const QVariant &value)
{
    if (!model->contains(key)) {
        model->insert(key, value);
    }
}

struct SensorData {
    QString id;
    QVector<QPointF> curve;
    QMap<QString, QString> attributes;

    qreal y0() const { return curve.isEmpty() ? 0.0 : curve.first().y(); }
    qreal y1() const { return curve.isEmpty() ? 1.0 : curve.last().y(); }
};

QVector<QPointF> parseCurve(const QString &text)
{
    QVector<QPointF> points;
    Q_FOREACH (const QString &pair, text.split(';', Qt::SkipEmptyParts)) {
        const QStringList xy = pair.split(',');
        if (xy.size() == 2) {
            points << QPointF(xy[0].toDouble(), xy[1].toDouble());
        }
    }
    return points;
}

SensorData readSensorElement(const QDomElement &e)
{
    SensorData s;
    s.id = e.attribute("id");
    const QDomNamedNodeMap attributes = e.attributes();
    for (int i = 0; i < attributes.count(); i++) {
        const QDomAttr a = attributes.item(i).toAttr();
        s.attributes[a.name()] = a.value();
    }
    s.curve = parseCurve(e.firstChildElement("curve").text());
    return s;
}

QList<SensorData> parseSensors(const QString &xml)
{
    QList<SensorData> result;
    QDomDocument doc;
    if (xml.isEmpty() || !doc.setContent(xml)) return result;

    const QDomElement root = doc.documentElement();
    if (root.attribute("id") == "sensorslist") {
        for (QDomElement child = root.firstChildElement("ChildSensor"); !child.isNull();
             child = child.nextSiblingElement("ChildSensor")) {
            result << readSensorElement(child);
        }
    } else {
        result << readSensorElement(root);
    }
    return result;
}

/// the sensors of a curve option, empty when the option is off or constant
QList<SensorData> optionSensors(const PropertyGetter &get, const QString &id)
{
    if (!get("Pressure" + id).toBool()) return {};
    if (!get(id + "UseCurve").toBool()) return {};
    return parseSensors(get(id + "Sensor").toString());
}

bool isRandom(const SensorData &s)
{
    return s.id == "fuzzy" || s.id == "fuzzystroke";
}

/// a size-like option: jitter lowers the value, a control goes from the minimum up
QVariantMap sizeLikeDynamics(const QList<SensorData> &sensors, qreal *minimum = nullptr)
{
    int control = ControlOff;
    int steps = 25;
    qreal jitter = 0.0;
    qreal min = 0.0;

    Q_FOREACH (const SensorData &s, sensors) {
        if (isRandom(s)) {
            jitter = qBound(0.0, 1.0 - s.y0(), 1.0);
        } else if (s.id == "pressure") {
            control = ControlPenPressure;
            min = s.y0();
        } else if (s.id == "declination") {
            control = ControlPenTilt;
            min = s.y0();
        } else if (s.id == "tangentialpressure") {
            control = ControlStylusWheel;
            min = s.y0();
        } else if (s.id == "fade") {
            control = ControlFade;
            steps = qMax(1, s.attributes.value("length", "25").toInt());
            min = s.y1();
        } else if (s.id == "rotation") {
            control = ControlRotation;
            min = s.y0();
        }
    }

    if (minimum) *minimum = min;
    return dynamics(control, jitter * 100.0, min * 100.0, steps);
}

/// an additive option (angle, hue...): jitter spreads around the middle
QVariantMap angleDynamics(const QList<SensorData> &sensors)
{
    int control = ControlOff;
    int steps = 25;
    qreal jitter = 0.0;

    Q_FOREACH (const SensorData &s, sensors) {
        if (isRandom(s)) {
            jitter = qBound(0.0, s.y1() - s.y0(), 1.0);
        } else if (s.id == "drawingangle") {
            control = s.attributes.value("lockedAngleMode") == "1" ? ControlInitialDirection : ControlDirection;
        } else if (s.id == "pressure") {
            control = ControlPenPressure;
        } else if (s.id == "ascension") {
            control = ControlPenTilt;
        } else if (s.id == "tangentialpressure") {
            control = ControlStylusWheel;
        } else if (s.id == "rotation") {
            control = ControlRotation;
        } else if (s.id == "fade") {
            control = ControlFade;
            steps = qMax(1, s.attributes.value("length", "25").toInt());
        }
    }
    return dynamics(control, jitter * 100.0, 0.0, steps);
}

struct TipRead {
    QVariantMap tip;
    qreal diameter {30.0};
    bool valid {false};
};

TipRead readTip(const QString &definition, qreal ratioValue, const TipLookup &tipLookup)
{
    TipRead result;
    QDomDocument doc;
    if (definition.isEmpty() || !doc.setContent(definition)) return result;

    const QDomElement brush = doc.documentElement();
    const QString type = brush.attribute("type");
    const qreal spacing = brush.attribute("spacing", "0.25").toDouble() * 100.0;
    const qreal angle = qRadiansToDegrees(brush.attribute("angle", "0").toDouble());

    if (type == "auto_brush") {
        const QDomElement gen = brush.firstChildElement("MaskGenerator");
        result.diameter = gen.attribute("diameter", "30").toDouble();
        const qreal roundness = gen.attribute("ratio", "1").toDouble() * ratioValue * 100.0;
        const qreal hardness = gen.attribute("hfade", "1").toDouble() * 100.0;
        result.tip = computedTip(result.diameter, hardness, spacing, angle, roundness);
        result.valid = true;
        return result;
    }

    const QString filename = brush.attribute("filename");
    const QString md5 = brush.attribute("md5sum");
    if (filename.isEmpty() && md5.isEmpty()) return result;

    const KisAbrPresetTranslator::TipInfo info = tipLookup ? tipLookup(md5, filename) : KisAbrPresetTranslator::TipInfo();
    const qreal nativeSize = info.valid ? qMax(1, qMax(info.size.width(), info.size.height())) : 100.0;
    result.diameter = qMax(1.0, brush.attribute("scale", "1").toDouble() * nativeSize);
    result.tip = sampledTip(resourceId(info.valid ? info.md5sum : md5, info.valid ? info.filename : filename),
                            result.diameter, spacing, angle, ratioValue * 100.0);
    result.valid = true;
    return result;
}

bool sameElement(const QDomElement &a, const QDomElement &b)
{
    if (a.tagName() != b.tagName()) return false;

    const QDomNamedNodeMap aa = a.attributes();
    const QDomNamedNodeMap ba = b.attributes();
    if (aa.count() != ba.count()) return false;
    for (int i = 0; i < aa.count(); i++) {
        const QDomAttr attr = aa.item(i).toAttr();
        if (!b.hasAttribute(attr.name()) || !sameValue(attr.value(), b.attribute(attr.name()))) {
            return false;
        }
    }

    QDomElement ca = a.firstChildElement();
    QDomElement cb = b.firstChildElement();
    if (ca.isNull() && cb.isNull()) {
        const QString ta = a.text().trimmed();
        const QString tb = b.text().trimmed();
        if (ta == tb) return true;
        // curves: compare point by point
        const QVector<QPointF> pa = parseCurve(ta);
        const QVector<QPointF> pb = parseCurve(tb);
        if (pa.isEmpty() || pa.size() != pb.size()) return false;
        for (int i = 0; i < pa.size(); i++) {
            if (qAbs(pa[i].x() - pb[i].x()) > 1e-4 || qAbs(pa[i].y() - pb[i].y()) > 1e-4) return false;
        }
        return true;
    }
    while (!ca.isNull() && !cb.isNull()) {
        if (!sameElement(ca, cb)) return false;
        ca = ca.nextSiblingElement();
        cb = cb.nextSiblingElement();
    }
    return ca.isNull() && cb.isNull();
}

bool isFalsy(const QString &value)
{
    return value.isEmpty() || value == "false" || value == "0";
}

} // namespace

QString sectionKey(Section section)
{
    switch (section) {
    case ShapeDynamics: return "useTipDynamics";
    case Scattering: return "useScatter";
    case Texture: return "useTexture";
    case DualBrush: return "useDualBrush";
    case ColorDynamics: return "useColorDynamics";
    case Transfer: return "usePaintDynamics";
    case BrushPose: return "useBrushPose";
    case Noise: return "Nose";
    case WetEdges: return "Wtdg";
    case BuildUp: return "Rpt ";
    case Smoothing: return "smoothing";
    case ProtectTexture: return "protectTexture";
    default: return QString();
    }
}

QStringList sectionKeys(Section section)
{
    switch (section) {
    case BrushTipShape: return {"Brsh"};
    case ShapeDynamics: return {"useTipDynamics", "szVr", "minimumDiameter", "tiltScale", "angleDynamics",
                                "roundnessDynamics", "minimumRoundness", "flipX", "flipY", "brushProjection"};
    case Scattering: return {"useScatter", "bothAxes", "scatterDynamics", "Cnt ", "countDynamics"};
    case Texture: return {"useTexture", "Txtr", "textureScale", "textureBrightness", "textureContrast", "TxtC",
                          "textureBlendMode", "textureDepth", "minimumDepth", "textureDepthDynamics", "InvT"};
    case DualBrush: return {"dualBrush"};
    case ColorDynamics: return {"useColorDynamics", "clVr", "H   ", "Strt", "Brgh", "purity", "colorDynamicsPerTip"};
    case Transfer: return {"usePaintDynamics", "opVr", "prVr"};
    case BrushPose: return {"useBrushPose", "brushPoseTiltX", "brushPoseTiltY", "brushPoseAngle", "brushPosePressure",
                            "overridePoseTiltX", "overridePoseTiltY", "overridePoseAngle", "overridePosePressure"};
    case Noise: return {"Nose"};
    case WetEdges: return {"Wtdg"};
    case BuildUp: return {"Rpt "};
    case Smoothing: return {"smoothing"};
    case ProtectTexture: return {"protectTexture"};
    default: return {};
    }
}

bool isSectionEnabled(const QVariantMap &model, Section section)
{
    if (section == BrushTipShape) return true;
    if (section == DualBrush) return D::boolean(D::object(model, "dualBrush"), "useDualBrush");
    return D::boolean(model, sectionKey(section));
}

void setSectionEnabled(QVariantMap *model, Section section, bool enabled)
{
    if (section == BrushTipShape) return;
    if (section == DualBrush) {
        QVariantMap dual = D::object(*model, "dualBrush");
        if (dual.isEmpty()) dual["_class"] = "dualBrush";
        dual["useDualBrush"] = enabled;
        model->insert("dualBrush", dual);
        return;
    }
    model->insert(sectionKey(section), enabled);
}

QString resourceId(const QString &md5sum, const QString &filename)
{
    return ResourcePrefix + md5sum + ":" + filename;
}

bool parseResourceId(const QString &id, QString *md5sum, QString *filename)
{
    if (!id.startsWith(ResourcePrefix)) return false;
    const QString rest = id.mid(ResourcePrefix.size());
    const int colon = rest.indexOf(':');
    if (colon < 0) return false;
    if (md5sum) *md5sum = rest.left(colon);
    if (filename) *filename = rest.mid(colon + 1);
    return true;
}

QVariantMap dynamics(int control, qreal jitter, qreal minimum, int fadeSteps)
{
    return object("brVr", {{"bVTy", control}, {"fStp", fadeSteps}, {"jitter", jitter}, {"Mnm ", minimum}});
}

QVariantMap computedTip(qreal diameter, qreal hardness, qreal spacing, qreal angle, qreal roundness)
{
    return object("computedBrush", {
        {"Dmtr", diameter}, {"Hrdn", hardness}, {"Angl", angle}, {"Rndn", roundness},
        {"Spcn", spacing}, {"Intr", true}, {"flipX", false}, {"flipY", false}});
}

QVariantMap sampledTip(const QString &sampleId, qreal diameter, qreal spacing, qreal angle, qreal roundness)
{
    return object("sampledBrush", {
        {"Dmtr", diameter}, {"Angl", angle}, {"Rndn", roundness}, {"Spcn", spacing},
        {"Intr", true}, {"flipX", false}, {"flipY", false}, {"sampledData", sampleId}});
}

QVariantMap defaultModel()
{
    QVariantMap model;
    model["_class"] = "brushPreset";
    model["Nm  "] = "Hard Round";
    model["Brsh"] = computedTip(30.0, 100.0);
    return withDefaults(model);
}

QVariantMap withDefaults(const QVariantMap &source)
{
    QVariantMap model = source;
    ensure(&model, "_class", "brushPreset");
    ensure(&model, "Brsh", computedTip(30.0, 100.0));

    // imported brushes keep Smoothing with the tool options
    const QVariantMap importedTool = D::object(model, "toolOptions");
    if (!model.contains("smoothing") && importedTool.contains("smoothing")) {
        model["smoothing"] = D::boolean(importedTool, "smoothing");
    }

    for (int s = ShapeDynamics; s < SectionCount; s++) {
        if (s == DualBrush) continue;
        ensure(&model, sectionKey(Section(s)), false);
    }

    // Shape Dynamics
    ensure(&model, "szVr", dynamics());
    ensure(&model, "minimumDiameter", 0.0);
    ensure(&model, "tiltScale", 0.0);
    ensure(&model, "angleDynamics", dynamics());
    ensure(&model, "roundnessDynamics", dynamics());
    ensure(&model, "minimumRoundness", 25.0);
    ensure(&model, "flipX", false);
    ensure(&model, "flipY", false);
    ensure(&model, "brushProjection", false);

    // Scattering
    ensure(&model, "bothAxes", false);
    ensure(&model, "scatterDynamics", dynamics());
    ensure(&model, "Cnt ", 1.0);
    ensure(&model, "countDynamics", dynamics());

    // Texture
    ensure(&model, "Txtr", QVariantMap());
    ensure(&model, "textureScale", 100.0);
    ensure(&model, "textureBrightness", 0.0);
    ensure(&model, "textureContrast", 0.0);
    ensure(&model, "TxtC", true);
    ensure(&model, "textureBlendMode", "Mltp");
    model["textureBlendMode"] = KisAbrPresetTranslator::canonicalBlendMode(D::string(model, "textureBlendMode"));
    ensure(&model, "textureDepth", 100.0);
    ensure(&model, "minimumDepth", 0.0);
    ensure(&model, "textureDepthDynamics", dynamics());
    ensure(&model, "InvT", false);

    // Dual Brush
    QVariantMap dual = D::object(model, "dualBrush");
    ensure(&dual, "_class", "dualBrush");
    ensure(&dual, "useDualBrush", false);
    ensure(&dual, "Flip", false);
    ensure(&dual, "Brsh", computedTip(25.0, 100.0));
    ensure(&dual, "BlnM", "Mltp");
    dual["BlnM"] = KisAbrPresetTranslator::canonicalBlendMode(D::string(dual, "BlnM"));
    ensure(&dual, "useScatter", true);
    ensure(&dual, "Spcn", D::number(D::object(dual, "Brsh"), "Spcn", 25.0));
    ensure(&dual, "Cnt ", 1.0);
    ensure(&dual, "bothAxes", false);
    ensure(&dual, "countDynamics", dynamics());
    ensure(&dual, "scatterDynamics", dynamics());
    model["dualBrush"] = dual;

    // Color Dynamics
    ensure(&model, "clVr", dynamics());
    ensure(&model, "H   ", 0.0);
    ensure(&model, "Strt", 0.0);
    ensure(&model, "Brgh", 0.0);
    ensure(&model, "purity", 0.0);
    ensure(&model, "colorDynamicsPerTip", true);

    // Transfer
    ensure(&model, "opVr", dynamics());
    ensure(&model, "prVr", dynamics());

    // Brush Pose
    ensure(&model, "brushPoseTiltX", 0.0);
    ensure(&model, "brushPoseTiltY", 0.0);
    ensure(&model, "brushPoseAngle", 0.0);
    ensure(&model, "brushPosePressure", 100.0);
    ensure(&model, "overridePoseTiltX", false);
    ensure(&model, "overridePoseTiltY", false);
    ensure(&model, "overridePoseAngle", false);
    ensure(&model, "overridePosePressure", false);

    // options bar; imported brushes keep Smoothing there
    QVariantMap tool = D::object(model, "toolOptions");
    ensure(&tool, "_class", "PbTl");
    ensure(&tool, "Opct", 100.0);
    ensure(&tool, "flow", 100.0);
    ensure(&tool, "Md  ", "Nrml");
    model["toolOptions"] = tool;

    return model;
}

QByteArray toJson(const QVariantMap &model)
{
    return QJsonDocument::fromVariant(model).toJson(QJsonDocument::Compact);
}

QVariantMap fromJson(const QByteArray &json, bool *ok)
{
    QJsonParseError error;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &error);
    const bool valid = error.error == QJsonParseError::NoError && doc.isObject();
    if (ok) *ok = valid;
    return valid ? doc.toVariant().toMap() : QVariantMap();
}

QVariantMap withResourceIds(const QVariantMap &source,
                            const KisAbrPresetTranslator::TipResolver &tipResolver,
                            const KisAbrPresetTranslator::PatternResolver &patternResolver)
{
    QVariantMap model = source;

    auto fixTip = [&tipResolver](QVariantMap tip) {
        if (tip.value("_class").toString() != "sampledBrush" || !tipResolver) return tip;
        const KisAbrPresetTranslator::TipInfo info = tipResolver(D::string(tip, "sampledData"));
        if (info.valid) {
            tip["sampledData"] = resourceId(info.md5sum, info.filename);
        }
        return tip;
    };

    model["Brsh"] = fixTip(D::object(model, "Brsh"));

    if (model.contains("dualBrush")) {
        QVariantMap dual = D::object(model, "dualBrush");
        if (dual.contains("Brsh")) {
            dual["Brsh"] = fixTip(D::object(dual, "Brsh"));
        }
        model["dualBrush"] = dual;
    }

    QVariantMap texture = D::object(model, "Txtr");
    if (!texture.isEmpty() && patternResolver) {
        const KisAbrPresetTranslator::PatternInfo info = patternResolver(D::string(texture, "Idnt"), D::string(texture, "Nm  "));
        if (info.valid) {
            texture["Idnt"] = resourceId(info.md5sum, info.filename);
            texture["Nm  "] = info.name;
            model["Txtr"] = texture;
        }
    }
    return model;
}

KisAbrPresetTranslator::Result toProperties(const QVariantMap &source,
                                           const KisAbrPresetTranslator::TipResolver &tipResolver,
                                           const KisAbrPresetTranslator::PatternResolver &patternResolver)
{
    // Translate the model as given: the resolvers know the ids it uses
    // (an .abr file's own UUIDs on import, resourceId()s from the panel).
    // Only the copy saved with the preset gets the resourceId()s, so that
    // it keeps working after the import. Translating the rewritten model
    // made every imported tip and texture "missing".
    const QVariantMap model = withResourceIds(source, tipResolver, patternResolver);
    KisAbrPresetTranslator::Result result = KisAbrPresetTranslator::translate(source, tipResolver, patternResolver);
    if (result.valid) {
        result.properties[ModelProperty] = QString::fromUtf8(toJson(model));
        result.properties[ProtectTextureProperty] =
            D::boolean(model, "protectTexture") ? "true" : "false";
    }
    return result;
}

bool sameValue(const QString &a, const QString &b)
{
    if (a == b) return true;

    bool okA = false;
    bool okB = false;
    const double da = a.toDouble(&okA);
    const double db = b.toDouble(&okB);
    if (okA && okB) {
        return qAbs(da - db) <= 1e-6 * qMax(1.0, qMax(qAbs(da), qAbs(db)));
    }

    const QString ta = a.trimmed();
    const QString tb = b.trimmed();
    if (ta.startsWith('<') && tb.startsWith('<')) {
        QDomDocument docA;
        QDomDocument docB;
        if (docA.setContent(ta) && docB.setContent(tb)) {
            return sameElement(docA.documentElement(), docB.documentElement());
        }
    }
    return false;
}

bool savedModel(const PropertyGetter &settings,
                const KisAbrPresetTranslator::TipResolver &tipResolver,
                const KisAbrPresetTranslator::PatternResolver &patternResolver,
                QVariantMap *model)
{
    bool ok = false;
    const QVariantMap saved = fromJson(settings(ModelProperty).toString().toUtf8(), &ok);
    if (!ok) return false;

    const KisAbrPresetTranslator::Result expected = KisAbrPresetTranslator::translate(saved, tipResolver, patternResolver);
    if (!expected.valid) return false;

    for (auto it = expected.properties.constBegin(); it != expected.properties.constEnd(); ++it) {
        const QVariant current = settings(it.key());
        if (!current.isValid()) {
            if (isFalsy(it.value())) continue;
            return false;
        }
        if (!sameValue(it.value(), current.toString())) {
            return false;
        }
    }

    *model = withDefaults(saved);
    return true;
}

QVariantMap fromProperties(const PropertyGetter &get, const TipLookup &tipLookup)
{
    QVariantMap model;
    model["_class"] = "brushPreset";

    auto number = [&get](const QString &key, qreal defaultValue) {
        bool ok = false;
        const qreal v = get(key).toString().toDouble(&ok);
        return ok ? v : defaultValue;
    };
    auto flag = [&get](const QString &key) {
        const QString v = get(key).toString();
        return v == "true" || v == "1";
    };

    // ---- Brush Tip Shape ----------------------------------------------------

    // the roundness of image tips is the strength of the Ratio option
    const qreal ratioValue = flag("PressureRatio") ? qBound(0.01, number("RatioValue", 1.0), 1.0) : 1.0;

    TipRead mainTip = readTip(get("brush_definition").toString(), ratioValue, tipLookup);
    if (!mainTip.valid) {
        mainTip.tip = computedTip(30.0, 100.0);
    }

    // flips of the tip: the fixed flips, or a mirror option without sensors
    const bool mirrorOn = flag("PressureMirror");
    const bool mirrorRandom = mirrorOn && flag("MirrorUseCurve");
    bool tipFlipX = flag("MirrorFixedHorizontal");
    bool tipFlipY = flag("MirrorFixedVertical");
    if (mirrorOn && !mirrorRandom) {
        tipFlipX ^= flag("HorizontalMirrorEnabled");
        tipFlipY ^= flag("VerticalMirrorEnabled");
    }
    mainTip.tip["flipX"] = tipFlipX;
    mainTip.tip["flipY"] = tipFlipY;
    model["Brsh"] = mainTip.tip;

    // ---- Shape Dynamics -------------------------------------------------------

    qreal minimumDiameter = 0.0;
    const QVariantMap size = sizeLikeDynamics(optionSensors(get, "Size"), &minimumDiameter);
    const QVariantMap angle = angleDynamics(optionSensors(get, "Rotation"));
    qreal minimumRoundness = 0.25;
    const QList<SensorData> ratioSensors = optionSensors(get, "Ratio");
    QVariantMap roundness = sizeLikeDynamics(ratioSensors, &minimumRoundness);
    Q_FOREACH (const SensorData &s, ratioSensors) {
        if (isRandom(s)) {
            // the curve stops at the larger of 1 - jitter and the minimum
            minimumRoundness = qMax(minimumRoundness, s.y0());
        }
    }

    const bool flipJitterX = mirrorRandom && flag("HorizontalMirrorEnabled");
    const bool flipJitterY = mirrorRandom && flag("VerticalMirrorEnabled");

    const bool hasShapeDynamics =
        D::number(size, "bVTy", 0) != ControlOff || D::number(size, "jitter", 0) > 0 ||
        D::number(angle, "bVTy", 0) != ControlOff || D::number(angle, "jitter", 0) > 0 ||
        D::number(roundness, "bVTy", 0) != ControlOff || D::number(roundness, "jitter", 0) > 0 ||
        flipJitterX || flipJitterY;

    model["useTipDynamics"] = hasShapeDynamics;
    model["szVr"] = size;
    model["minimumDiameter"] = minimumDiameter * 100.0;
    model["angleDynamics"] = angle;
    model["roundnessDynamics"] = roundness;
    model["minimumRoundness"] = minimumRoundness * 100.0;
    model["flipX"] = flipJitterX;
    model["flipY"] = flipJitterY;

    // ---- Scattering -------------------------------------------------------------

    const bool scatterOn = flag("PressureScatter");
    QVariantMap scatter = sizeLikeDynamics(optionSensors(get, "Scatter"));
    scatter["jitter"] = scatterOn ? number("ScatterValue", 0.0) * 2.0 * 100.0 : 0.0;
    const int count = flag("PressureCount") ? qMax(1, int(number("Count/count", 1))) : 1;
    model["useScatter"] = scatterOn || count > 1;
    model["scatterDynamics"] = scatter;
    model["bothAxes"] = flag("Scattering/AxisX");
    model["Cnt "] = qreal(count);
    model["countDynamics"] = sizeLikeDynamics(optionSensors(get, "Count"));

    // ---- Texture ------------------------------------------------------------------

    const bool textureOn = flag("Texture/Pattern/Enabled");
    model["useTexture"] = textureOn;
    if (textureOn) {
        QVariantMap pattern;
        pattern["_class"] = "Ptrn";
        pattern["Nm  "] = get("Texture/Pattern/Name").toString();
        pattern["Idnt"] = resourceId(get("Texture/Pattern/PatternMD5Sum").toString(),
                                     get("Texture/Pattern/PatternFileName").toString());
        model["Txtr"] = pattern;
    }
    model["textureScale"] = number("Texture/Pattern/Scale", 1.0) * 100.0;
    model["textureBrightness"] = qRound(-number("Texture/Pattern/Brightness", 0.0) * 150.0);
    model["textureContrast"] = qRound((number("Texture/Pattern/Contrast", 1.0) - 1.0) * 100.0);
    model["InvT"] = flag("Texture/Pattern/Invert");

    const int textureMode = int(number("Texture/Pattern/TexturingMode", 0));
    QString blendMode = "Mltp";
    Q_FOREACH (const QString &mode, KisAbrPresetTranslator::textureBlendModes()) {
        if (KisAbrPresetTranslator::textureModeForBlendMode(mode) == textureMode) {
            blendMode = mode;
            break;
        }
    }
    model["textureBlendMode"] = blendMode;

    qreal minimumDepth = 0.0;
    model["textureDepthDynamics"] = sizeLikeDynamics(optionSensors(get, "Texture/Strength/"), &minimumDepth);
    model["minimumDepth"] = minimumDepth * 100.0;
    model["textureDepth"] = (flag("PressureTexture/Strength/") ? number("Texture/Strength/Value", 1.0) : 1.0) * 100.0;
    model["TxtC"] = true;
    model["protectTexture"] = flag(ProtectTextureProperty);

    // ---- Dual Brush -----------------------------------------------------------------

    {
        QVariantMap dual;
        dual["_class"] = "dualBrush";
        dual["useDualBrush"] = flag("MaskingBrush/Enabled");

        const QString prefix = "MaskingBrush/Preset/";
        auto maskGet = [&get, &prefix](const QString &key) { return get(prefix + key); };

        TipRead maskTip = readTip(maskGet("brush_definition").toString(), 1.0, tipLookup);
        if (!maskTip.valid) {
            maskTip.tip = computedTip(25.0, 100.0);
            maskTip.diameter = 25.0;
        }
        if (flag("MaskingBrush/UseMasterSize")) {
            const qreal diameter = qMax(1.0, number("MaskingBrush/MasterSizeCoeff", 1.0) * mainTip.diameter);
            maskTip.tip["Dmtr"] = diameter;
        }
        dual["Brsh"] = maskTip.tip;
        dual["Spcn"] = D::number(maskTip.tip, "Spcn", 25.0);

        const QString op = get("MaskingBrush/MaskingCompositeOp").toString();
        QString mode = "Mltp";
        Q_FOREACH (const QString &m, KisAbrPresetTranslator::dualBrushBlendModes()) {
            bool supported = false;
            if (KisAbrPresetTranslator::dualBrushOpForBlendMode(m, &supported) == op && supported) {
                mode = m;
                break;
            }
        }
        dual["BlnM"] = mode;
        dual["Flip"] = flag(prefix + "PressureMirror") && flag(prefix + "HorizontalMirrorEnabled");

        const bool maskScatter = flag(prefix + "PressureScatter");
        const int maskCount = flag(prefix + "PressureCount") ? qMax(1, int(number(prefix + "Count/count", 1))) : 1;
        dual["useScatter"] = maskScatter || maskCount > 1;
        QVariantMap maskScatterDynamics = sizeLikeDynamics(parseSensors(maskGet("ScatterSensor").toString()));
        if (!flag(prefix + "ScatterUseCurve")) {
            maskScatterDynamics = dynamics();
        }
        maskScatterDynamics["jitter"] = maskScatter ? number(prefix + "ScatterValue", 0.0) * 2.0 * 100.0 : 0.0;
        dual["scatterDynamics"] = maskScatterDynamics;
        dual["bothAxes"] = flag(prefix + "Scattering/AxisX");
        dual["Cnt "] = qreal(maskCount);
        dual["countDynamics"] = dynamics();
        model["dualBrush"] = dual;
    }

    // ---- Color Dynamics ---------------------------------------------------------------

    {
        const QList<SensorData> mix = optionSensors(get, "Mix");
        const QList<SensorData> hue = optionSensors(get, "h");
        const QList<SensorData> sat = optionSensors(get, "s");
        const QList<SensorData> val = optionSensors(get, "v");

        bool perTip = true;
        bool any = false;
        auto spread = [&perTip, &any](const QList<SensorData> &sensors, qreal *center) {
            Q_FOREACH (const SensorData &s, sensors) {
                if (isRandom(s)) {
                    any = true;
                    if (s.id == "fuzzystroke") perTip = false;
                    if (center) *center = (s.y0() + s.y1()) / 2.0;
                    return qBound(0.0, s.y1() - s.y0(), 1.0) * 100.0;
                }
            }
            return 0.0;
        };

        QVariantMap mixDynamics = sizeLikeDynamics(mix);
        Q_FOREACH (const SensorData &s, mix) {
            if (isRandom(s)) {
                any = true;
                if (s.id == "fuzzystroke") perTip = false;
            }
        }
        if (D::number(mixDynamics, "bVTy", 0) != ControlOff) any = true;

        qreal satCenter = 0.5;
        model["clVr"] = mixDynamics;
        model["H   "] = spread(hue, nullptr);
        model["Strt"] = spread(sat, &satCenter);
        model["Brgh"] = spread(val, nullptr);
        model["purity"] = qRound((satCenter - 0.5) * 2.0 * 100.0);
        model["colorDynamicsPerTip"] = perTip;
        model["useColorDynamics"] = any;
    }

    // ---- Transfer -------------------------------------------------------------------------

    {
        const QList<SensorData> opacity = optionSensors(get, "Opacity");
        const QList<SensorData> flow = optionSensors(get, "Flow");
        model["opVr"] = sizeLikeDynamics(opacity);
        model["prVr"] = sizeLikeDynamics(flow);
        model["usePaintDynamics"] = !opacity.isEmpty() || !flow.isEmpty();
    }

    // ---- the other sections ---------------------------------------------------------------

    model["Nose"] = flag("DabEffects/Noise");
    model["Wtdg"] = flag("DabEffects/WetEdges");
    model["Rpt "] = flag("PaintOpSettings/isAirbrushing");

    model["useBrushPose"] = flag("BrushPose/Enabled");
    model["brushPoseTiltX"] = qRound(number("BrushPose/TiltX", 0.0) * 100.0);
    model["brushPoseTiltY"] = qRound(number("BrushPose/TiltY", 0.0) * 100.0);
    model["brushPoseAngle"] = number("BrushPose/Rotation", 0.0);
    model["brushPosePressure"] = number("BrushPose/Pressure", 1.0) * 100.0;
    model["overridePoseTiltX"] = flag("BrushPose/OverrideTiltX");
    model["overridePoseTiltY"] = flag("BrushPose/OverrideTiltY");
    model["overridePoseAngle"] = flag("BrushPose/OverrideRotation");
    model["overridePosePressure"] = flag("BrushPose/OverridePressure");

    // options bar
    QVariantMap tool;
    tool["_class"] = "PbTl";
    tool["Opct"] = number("OpacityValue", 1.0) * 100.0;
    tool["flow"] = number("FlowValue", 1.0) * 100.0;
    const QString mode = KisAbrPresetTranslator::blendModeForCompositeOp(get("CompositeOp").toString());
    tool["Md  "] = mode.isEmpty() ? QString("Nrml") : mode;
    model["toolOptions"] = tool;

    return withDefaults(model);
}

QVariantMap modelForPreset(const PropertyGetter &settings,
                           const KisAbrPresetTranslator::TipResolver &tipResolver,
                           const KisAbrPresetTranslator::PatternResolver &patternResolver,
                           const TipLookup &tipLookup)
{
    QVariantMap model;
    if (savedModel(settings, tipResolver, patternResolver, &model)) {
        return model;
    }
    return fromProperties(settings, tipLookup);
}

} // namespace KisBrushSettingsModel
