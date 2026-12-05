/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "KisAbrPresetTranslatorTest.h"

#include <simpletest.h>

#include <QFile>
#include <QtMath>

#include <KisAbrDescriptorReader.h>
#include <KisAbrFile.h>
#include <KisAbrPresetTranslator.h>
#include <KisBrushSettingsModel.h>

#ifndef FILES_DATA_DIR
#error "FILES_DATA_DIR not set. A directory with the data used for testing the importing of files in krita"
#endif

namespace
{

const QString Tip8Bit = "11111111-2222-3333-4444-555555555555";
const QString Tip16Bit = "66666666-7777-8888-9999-000000000000";
const QString PatternId = "aaaaaaaa-bbbb-cccc-dddd-eeeeeeeeeeee";
const QString MissingTip = "ffffffff-0000-0000-0000-000000000000";

KisAbrFile::Contents readTestFile()
{
    QFile file(QString(FILES_DATA_DIR) + "/abr_dynamics_test.abr");
    KisAbrFile::Contents contents;
    if (file.open(QIODevice::ReadOnly)) {
        KisAbrFile::read(file.readAll(), &contents);
    }
    return contents;
}

QVariantList readPresets()
{
    bool ok = false;
    const QVariantMap desc = KisAbrDescriptor::readVersionedDescriptor(readTestFile().desc, &ok);
    return KisAbrDescriptor::list(desc, "Brsh");
}

/// tips of the test file, by sample UUID or by the panel's resource id
KisAbrPresetTranslator::TipResolver testTips()
{
    const KisAbrFile::Contents contents = readTestFile();

    return [contents](const QString &id) {
        QString filename;
        const bool isResource = KisBrushSettingsModel::parseResourceId(id, nullptr, &filename);

        KisAbrPresetTranslator::TipInfo info;
        for (int i = 0; i < contents.samples.size(); i++) {
            const QString name = QString("abr_dynamics_test_%1").arg(i + 1);
            if (isResource ? filename == name : contents.samples[i].id == id) {
                info.valid = true;
                info.filename = name;
                info.md5sum = "0123";
                info.image = contents.samples[i].image;
                info.size = info.image.size();
            }
        }
        return info;
    };
}

KisAbrPresetTranslator::PatternResolver testPatterns()
{
    return [](const QString &id, const QString &name) {
        KisAbrPresetTranslator::PatternInfo info;
        const QString filename = "abr_dynamics_test_" + PatternId + ".pat";
        QString resourceFile;
        if (id == PatternId || (KisBrushSettingsModel::parseResourceId(id, nullptr, &resourceFile) && resourceFile == filename)) {
            info.valid = true;
            info.name = name;
            info.filename = filename;
            info.md5sum = "4567";
            info.data = "pattern data";
        }
        return info;
    };
}

/// what the reverse translation knows about tips: their size
KisBrushSettingsModel::TipLookup testTipLookup()
{
    const KisAbrPresetTranslator::TipResolver tips = testTips();
    return [tips](const QString &md5sum, const QString &filename) {
        return tips(KisBrushSettingsModel::resourceId(md5sum, filename));
    };
}

/// tips by the file's own UUIDs only, the way KisAbrBrushCollection finds them
KisAbrPresetTranslator::TipResolver fileTips()
{
    const KisAbrFile::Contents contents = readTestFile();
    return [contents](const QString &id) {
        KisAbrPresetTranslator::TipInfo info;
        for (int i = 0; i < contents.samples.size(); i++) {
            if (contents.samples[i].id == id) {
                info.valid = true;
                info.filename = QString("abr_dynamics_test_%1").arg(i + 1);
                info.md5sum = "0123";
                info.image = contents.samples[i].image;
                info.size = info.image.size();
            }
        }
        return info;
    };
}

KisAbrPresetTranslator::PatternResolver filePatterns()
{
    return [](const QString &id, const QString &name) {
        KisAbrPresetTranslator::PatternInfo info;
        if (id == PatternId) {
            info.valid = true;
            info.name = name;
            info.filename = "abr_dynamics_test_" + PatternId + ".pat";
            info.md5sum = "4567";
            info.data = "pattern";
        }
        return info;
    };
}

KisAbrPresetTranslator::Result translate(int index)
{
    return KisAbrPresetTranslator::translate(readPresets().value(index).toMap(), testTips(), testPatterns());
}

KisBrushSettingsModel::PropertyGetter getter(const QMap<QString, QString> &properties)
{
    return [properties](const QString &key) {
        return properties.contains(key) ? QVariant(properties.value(key)) : QVariant();
    };
}

/// the <curve> of the sensor @p id in a "...Sensor" property, or "" if absent
QString sensorCurve(const KisAbrPresetTranslator::Result &r, const QString &option, const QString &id)
{
    QDomDocument doc;
    doc.setContent(r.properties.value(option + "Sensor"));
    QDomElement root = doc.documentElement();

    QList<QDomElement> sensors;
    if (root.attribute("id") == "sensorslist") {
        for (QDomElement e = root.firstChildElement("ChildSensor"); !e.isNull(); e = e.nextSiblingElement("ChildSensor")) {
            sensors << e;
        }
    } else {
        sensors << root;
    }

    Q_FOREACH (const QDomElement &e, sensors) {
        if (e.attribute("id") == id) {
            return e.firstChildElement("curve").text();
        }
    }
    return QString();
}

QDomElement brushDefinition(const KisAbrPresetTranslator::Result &r, const QString &prefix = QString())
{
    QDomDocument doc;
    doc.setContent(r.properties.value(prefix + "brush_definition"));
    return doc.documentElement();
}

bool hasNote(const KisAbrPresetTranslator::Result &r, const QString &text)
{
    Q_FOREACH (const QString &note, r.notes) {
        if (note.contains(text)) return true;
    }
    return false;
}

}

void KisAbrPresetTranslatorTest::testReadFile()
{
    const KisAbrFile::Contents contents = readTestFile();

    QCOMPARE(contents.version, 10);
    QCOMPARE(contents.subversion, 2);
    QVERIFY(contents.warnings.isEmpty());
    QCOMPARE(contents.samples.size(), 2);

    const KisAbrFile::Sample &raw8 = contents.samples[0];
    QCOMPARE(raw8.id, Tip8Bit);
    QCOMPARE(raw8.depth, 8);
    QCOMPARE(raw8.image.size(), QSize(16, 12));
    // the file stores ink coverage, Krita wants black ink on white
    QCOMPARE(qGray(raw8.image.pixel(0, 0)), 255);
    QCOMPARE(qGray(raw8.image.pixel(15, 0)), 0);
    QCOMPARE(qGray(raw8.image.pixel(0, 1)), 0);

    const KisAbrFile::Sample &rle16 = contents.samples[1];
    QCOMPARE(rle16.id, Tip16Bit);
    QCOMPARE(rle16.depth, 16);
    QCOMPARE(rle16.image.size(), QSize(10, 10));
    QCOMPARE(qGray(rle16.image.pixel(0, 0)), 255);
    QCOMPARE(qGray(rle16.image.pixel(9, 0)), 0);

    QVERIFY(!contents.patt.isEmpty());
    QVERIFY(!contents.desc.isEmpty());
}

void KisAbrPresetTranslatorTest::testReadDescriptor()
{
    const QVariantList presets = readPresets();
    QCOMPARE(presets.size(), 5);

    QStringList names;
    Q_FOREACH (const QVariant &p, presets) {
        names << KisAbrDescriptor::string(p.toMap(), "Nm  ");
    }
    QCOMPARE(names, QStringList({"Soft Round 40", "Shape Dynamics", "Scatter Transfer", "Dual Color Texture", "Missing Tip"}));

    const QVariantMap shape = presets[1].toMap();
    QCOMPARE(KisAbrDescriptor::object(shape, "Brsh").value("_class").toString(), QString("sampledBrush"));
    QCOMPARE(KisAbrDescriptor::number(KisAbrDescriptor::object(shape, "Brsh"), "Dmtr"), 60.0);
    QCOMPARE(KisAbrDescriptor::fraction(shape, "minimumDiameter"), 0.25);
    QCOMPARE(KisAbrDescriptor::number(KisAbrDescriptor::object(shape, "szVr"), "bVTy"), 2.0);
}

void KisAbrPresetTranslatorTest::testPlainComputedBrush()
{
    const KisAbrPresetTranslator::Result r = translate(0);
    QVERIFY(r.valid);
    QCOMPARE(r.name, QString("Soft Round 40"));

    const QDomElement brush = brushDefinition(r);
    QCOMPARE(brush.attribute("type"), QString("auto_brush"));
    QCOMPARE(brush.attribute("spacing").toDouble(), 0.25);
    const QDomElement gen = brush.firstChildElement("MaskGenerator");
    QCOMPARE(gen.attribute("diameter").toDouble(), 40.0);
    QCOMPARE(gen.attribute("hfade").toDouble(), 0.0);

    // no dynamics in Photoshop: constant size, opacity and flow
    QCOMPARE(r.properties["PressureSize"], QString("false"));
    QCOMPARE(r.properties["OpacityUseCurve"], QString("false"));
    QCOMPARE(r.properties["FlowUseCurve"], QString("false"));
    QCOMPARE(r.properties["MaskingBrush/Enabled"], QString("false"));
    QCOMPARE(r.properties["Texture/Pattern/Enabled"], QString("false"));
    QVERIFY(r.notes.isEmpty());
    QVERIFY(!r.thumbnail.isNull());
}

void KisAbrPresetTranslatorTest::testShapeDynamics()
{
    const KisAbrPresetTranslator::Result r = translate(1);
    QVERIFY(r.valid);

    const QDomElement brush = brushDefinition(r);
    QCOMPARE(brush.attribute("type"), QString("abr_brush"));
    QCOMPARE(brush.attribute("filename"), QString("abr_dynamics_test_1"));
    QCOMPARE(brush.attribute("scale").toDouble(), 60.0 / 16.0);
    QCOMPARE(brush.attribute("spacing").toDouble(), 0.1);
    QVERIFY(qAbs(brush.attribute("angle").toDouble() - qDegreesToRadians(30.0)) < 1e-6);

    // size: pen pressure down to the 25% minimum, and 20% jitter
    QCOMPARE(r.properties["PressureSize"], QString("true"));
    QCOMPARE(r.properties["SizeUseCurve"], QString("true"));
    QCOMPARE(r.properties["SizeUseSameCurve"], QString("false"));
    QCOMPARE(sensorCurve(r, "Size", "pressure"), QString("0,0.25;1,1;"));
    QCOMPARE(sensorCurve(r, "Size", "fuzzy"), QString("0,0.8;1,1;"));

    // angle: follows the stroke, plus +-10% of a full turn
    QCOMPARE(r.properties["PressureRotation"], QString("true"));
    QVERIFY(!sensorCurve(r, "Rotation", "drawingangle").isEmpty());
    QCOMPARE(sensorCurve(r, "Rotation", "fuzzy"), QString("0,0.45;1,0.55;"));

    // roundness: 50% tip roundness, 50% jitter limited by the 30% minimum
    QCOMPARE(r.properties["PressureRatio"], QString("true"));
    QCOMPARE(r.properties["RatioValue"].toDouble(), 0.5);
    QCOMPARE(sensorCurve(r, "Ratio", "fuzzy"), QString("0,0.5;1,1;"));

    // flip X jitter, on top of the tip's fixed vertical flip
    QCOMPARE(r.properties["PressureMirror"], QString("true"));
    QCOMPARE(r.properties["HorizontalMirrorEnabled"], QString("true"));
    QCOMPARE(r.properties["VerticalMirrorEnabled"], QString("false"));
    QCOMPARE(r.properties["MirrorIndependentAxes"], QString("false"));
    QCOMPARE(r.properties["MirrorFixedHorizontal"], QString("false"));
    QCOMPARE(r.properties["MirrorFixedVertical"], QString("true"));
    QCOMPARE(sensorCurve(r, "Mirror", "fuzzy"), QString("0,0;1,1;"));

    // nothing else is on
    QCOMPARE(r.properties["PressureCount"], QString("false"));
    QCOMPARE(r.properties["DabEffects/WetEdges"], QString("false"));
    QCOMPARE(r.properties["DabEffects/Noise"], QString("false"));
    QCOMPARE(r.properties["BrushPose/Enabled"], QString("false"));

    QVERIFY(r.notes.isEmpty());
}

void KisAbrPresetTranslatorTest::testScatteringAndTransfer()
{
    const KisAbrPresetTranslator::Result r = translate(2);
    QVERIFY(r.valid);

    // 16-bit tip, 50% spacing
    const QDomElement brush = brushDefinition(r);
    QCOMPARE(brush.attribute("filename"), QString("abr_dynamics_test_2"));
    QCOMPARE(brush.attribute("spacing").toDouble(), 0.5);

    // four dabs per step, with 50% count jitter
    QCOMPARE(r.properties["PressureCount"], QString("true"));
    QCOMPARE(r.properties["Count/count"], QString("4"));
    QCOMPARE(sensorCurve(r, "Count", "fuzzy"), QString("0,0.5;1,1;"));

    // 200% scatter across the stroke only, controlled by pressure
    QCOMPARE(r.properties["PressureScatter"], QString("true"));
    QCOMPARE(r.properties["ScatterValue"].toDouble(), 1.0);
    QCOMPARE(r.properties["Scattering/AxisX"], QString("false"));
    QCOMPARE(r.properties["Scattering/AxisY"], QString("true"));
    QCOMPARE(sensorCurve(r, "Scatter", "pressure"), QString("0,0;1,1;"));

    // tool options and Transfer
    QCOMPARE(r.properties["CompositeOp"], QString("multiply"));
    QCOMPARE(r.properties["OpacityValue"].toDouble(), 0.8);
    QCOMPARE(r.properties["FlowValue"].toDouble(), 0.6);
    QCOMPARE(sensorCurve(r, "Opacity", "pressure"), QString("0,0.1;1,1;"));
    QCOMPARE(sensorCurve(r, "Flow", "fuzzy"), QString("0,0.6;1,1;"));

    QCOMPARE(r.properties["PaintOpSettings/isAirbrushing"], QString("true"));
    QCOMPARE(r.properties["DabEffects/WetEdges"], QString("true"));
    QCOMPARE(r.properties["DabEffects/Noise"], QString("true"));
    QCOMPARE(r.properties["PaintOpAction"], QString("2"));

    // Brush Pose: tilt X and pressure are fixed, tilt Y and the angle only fill in
    QCOMPARE(r.properties["BrushPose/Enabled"], QString("true"));
    QCOMPARE(r.properties["BrushPose/TiltX"].toDouble(), 0.5);
    QCOMPARE(r.properties["BrushPose/TiltY"].toDouble(), -0.25);
    QCOMPARE(r.properties["BrushPose/Rotation"].toDouble(), 90.0);
    QCOMPARE(r.properties["BrushPose/Pressure"].toDouble(), 0.4);
    QCOMPARE(r.properties["BrushPose/OverrideTiltX"], QString("true"));
    QCOMPARE(r.properties["BrushPose/OverrideTiltY"], QString("false"));
    QCOMPARE(r.properties["BrushPose/OverrideRotation"], QString("false"));
    QCOMPARE(r.properties["BrushPose/OverridePressure"], QString("true"));

    QVERIFY(r.notes.isEmpty());
}

void KisAbrPresetTranslatorTest::testDualBrushColorAndTexture()
{
    const KisAbrPresetTranslator::Result r = translate(3);
    QVERIFY(r.valid);

    // size fades to 10% over 40 dabs
    QCOMPARE(sensorCurve(r, "Size", "fade"), QString("0,1;1,0.1;"));

    // dual brush: masking brush with color burn, half the main size, random flip
    QCOMPARE(r.properties["MaskingBrush/Enabled"], QString("true"));
    QCOMPARE(r.properties["MaskingBrush/MaskingCompositeOp"], QString("burn"));
    QCOMPARE(r.properties["MaskingBrush/MasterSizeCoeff"].toDouble(), 0.5);
    const QDomElement mask = brushDefinition(r, "MaskingBrush/Preset/");
    QCOMPARE(mask.attribute("filename"), QString("abr_dynamics_test_1"));
    QCOMPARE(mask.attribute("spacing").toDouble(), 0.3);
    QCOMPARE(r.properties["MaskingBrush/Preset/PressureMirror"], QString("true"));
    QCOMPARE(r.properties["MaskingBrush/Preset/ScatterValue"].toDouble(), 0.5);
    QCOMPARE(r.properties["MaskingBrush/Preset/Count/count"], QString("1"));
    QCOMPARE(r.properties["MaskingBrush/Preset/PressureCount"], QString("false"));

    // color dynamics once per stroke
    QCOMPARE(r.properties["PressureMix"], QString("true"));
    QCOMPARE(sensorCurve(r, "Mix", "fuzzystroke"), QString("0,0.5;1,1;"));
    QCOMPARE(sensorCurve(r, "h", "fuzzystroke"), QString("0,0.4;1,0.6;"));
    QCOMPARE(sensorCurve(r, "s", "fuzzystroke"), QString("0,0.35;1,0.45;"));
    QCOMPARE(sensorCurve(r, "v", "fuzzystroke"), QString("0,0.35;1,0.65;"));

    // texture, embedded in the preset
    QCOMPARE(r.properties["Texture/Pattern/Enabled"], QString("true"));
    QCOMPARE(r.properties["Texture/Pattern/TexturingMode"], QString("15"));
    QCOMPARE(r.properties["Texture/Pattern/Scale"].toDouble(), 0.5);
    QCOMPARE(r.properties["Texture/Pattern/Invert"], QString("true"));
    QCOMPARE(r.properties["Texture/Pattern/Brightness"].toDouble(), -0.2);
    QCOMPARE(r.properties["Texture/Pattern/Contrast"].toDouble(), 1.5);
    QCOMPARE(r.properties["Texture/Pattern/Name"], QString("Test Grain"));
    QCOMPARE(QByteArray::fromBase64(r.properties["Texture/Pattern/Pattern"].toLatin1()), QByteArray("pattern data"));
    QCOMPARE(r.properties["Texture/Strength/Value"].toDouble(), 0.7);
    QCOMPARE(sensorCurve(r, "Texture/Strength/", "pressure"), QString("0,0.2;1,1;"));

    QVERIFY(r.notes.isEmpty());
}

void KisAbrPresetTranslatorTest::testMissingTip()
{
    const KisAbrPresetTranslator::Result r = translate(4);
    QVERIFY(r.valid);
    QCOMPARE(brushDefinition(r).attribute("type"), QString("auto_brush"));
    QVERIFY(hasNote(r, "missing"));
}

void KisAbrPresetTranslatorTest::testPresetXml()
{
    const KisAbrPresetTranslator::Result r = translate(1);
    const QDomDocument doc = KisAbrPresetTranslator::toPresetXml(r);
    const QDomElement root = doc.documentElement();

    QCOMPARE(root.tagName(), QString("Preset"));
    QCOMPARE(root.attribute("paintopid"), QString("paintbrush"));
    QCOMPARE(root.attribute("name"), QString("Shape Dynamics"));
    QCOMPARE(root.elementsByTagName("param").size(), r.properties.size());
}

void KisAbrPresetTranslatorTest::testModelRoundTrip()
{
    for (int i = 0; i < 4; i++) {
        const QVariantMap preset = readPresets().value(i).toMap();
        const KisAbrPresetTranslator::Result r = KisBrushSettingsModel::toProperties(preset, testTips(), testPatterns());
        QVERIFY(r.valid);
        QVERIFY(r.properties.contains(KisBrushSettingsModel::ModelProperty));

        // the saved model still matches the preset, and has the tips by resource id
        QVariantMap model;
        QVERIFY(KisBrushSettingsModel::savedModel(getter(r.properties), testTips(), testPatterns(), &model));
        QCOMPARE(model.value("Nm  ").toString(), preset.value("Nm  ").toString());

        const QVariantMap tip = model.value("Brsh").toMap();
        if (tip.value("_class") == "sampledBrush") {
            QVERIFY(tip.value("sampledData").toString().startsWith("krita:0123:abr_dynamics_test_"));
        }

        // translating the saved model gives the same preset again
        const KisAbrPresetTranslator::Result again = KisBrushSettingsModel::toProperties(model, testTips(), testPatterns());
        for (auto it = r.properties.constBegin(); it != r.properties.constEnd(); ++it) {
            if (it.key() == KisBrushSettingsModel::ModelProperty) continue;
            QVERIFY2(KisBrushSettingsModel::sameValue(it.value(), again.properties.value(it.key())),
                     qPrintable(QString("preset %1, %2: %3 vs %4").arg(i).arg(it.key(), it.value(), again.properties.value(it.key()))));
        }
    }
}

void KisAbrPresetTranslatorTest::testModelDetectsEdits()
{
    const QVariantMap preset = readPresets().value(1).toMap();
    KisAbrPresetTranslator::Result r = KisBrushSettingsModel::toProperties(preset, testTips(), testPatterns());

    // Krita writes the same values in its own format: still the same brush
    r.properties["SizeValue"] = "1.0000";
    r.properties["PaintOpAction"] = "2.0";
    QVariantMap model;
    QVERIFY(KisBrushSettingsModel::savedModel(getter(r.properties), testTips(), testPatterns(), &model));

    // the size option was changed in Krita's own brush editor
    r.properties["PressureSize"] = "false";
    QVERIFY(!KisBrushSettingsModel::savedModel(getter(r.properties), testTips(), testPatterns(), &model));

    // the panel then rebuilds the model from the settings
    model = KisBrushSettingsModel::modelForPreset(getter(r.properties), testTips(), testPatterns(), testTipLookup());
    QCOMPARE(model.value("szVr").toMap().value("bVTy").toInt(), int(KisBrushSettingsModel::ControlOff));
    QCOMPARE(model.value("angleDynamics").toMap().value("bVTy").toInt(), int(KisBrushSettingsModel::ControlDirection));
}

void KisAbrPresetTranslatorTest::testModelFromProperties()
{
    using namespace KisBrushSettingsModel;

    // translate each test preset, drop the saved model and read it back
    auto rebuild = [](int index) {
        KisAbrPresetTranslator::Result r = translate(index);
        r.properties.remove(ModelProperty);
        return fromProperties(getter(r.properties), testTipLookup());
    };
    auto dyn = [](const QVariantMap &model, const QString &key, const QString &field) {
        return model.value(key).toMap().value(field).toDouble();
    };

    {   // Shape Dynamics
        const QVariantMap m = rebuild(1);
        const QVariantMap tip = m.value("Brsh").toMap();
        QCOMPARE(tip.value("_class").toString(), QString("sampledBrush"));
        QCOMPARE(tip.value("sampledData").toString(), resourceId("0123", "abr_dynamics_test_1"));
        QCOMPARE(qRound(tip.value("Dmtr").toDouble()), 60);
        QCOMPARE(qRound(tip.value("Spcn").toDouble()), 10);
        QCOMPARE(qRound(tip.value("Angl").toDouble()), 30);
        QCOMPARE(qRound(tip.value("Rndn").toDouble()), 50);
        QCOMPARE(tip.value("flipY").toBool(), true);

        QVERIFY(m.value("useTipDynamics").toBool());
        QCOMPARE(dyn(m, "szVr", "bVTy"), 2.0);
        QCOMPARE(qRound(dyn(m, "szVr", "jitter")), 20);
        QCOMPARE(qRound(m.value("minimumDiameter").toDouble()), 25);
        QCOMPARE(dyn(m, "angleDynamics", "bVTy"), 6.0);
        QCOMPARE(qRound(dyn(m, "angleDynamics", "jitter")), 10);
        QCOMPARE(qRound(dyn(m, "roundnessDynamics", "jitter")), 50);
        QCOMPARE(m.value("flipX").toBool(), true);
        QCOMPARE(m.value("flipY").toBool(), false);
    }

    {   // Scattering, Transfer and the other sections
        const QVariantMap m = rebuild(2);
        QVERIFY(m.value("useScatter").toBool());
        QCOMPARE(qRound(dyn(m, "scatterDynamics", "jitter")), 200);
        QCOMPARE(dyn(m, "scatterDynamics", "bVTy"), 2.0);
        QCOMPARE(m.value("bothAxes").toBool(), false);
        QCOMPARE(m.value("Cnt ").toInt(), 4);
        QCOMPARE(qRound(dyn(m, "countDynamics", "jitter")), 50);

        QVERIFY(m.value("usePaintDynamics").toBool());
        QCOMPARE(dyn(m, "opVr", "bVTy"), 2.0);
        QCOMPARE(qRound(dyn(m, "opVr", "Mnm ")), 10);
        QCOMPARE(qRound(dyn(m, "prVr", "jitter")), 40);
        QCOMPARE(qRound(m.value("toolOptions").toMap().value("Opct").toDouble()), 80);
        QCOMPARE(m.value("toolOptions").toMap().value("Md  ").toString(), QString("Mltp"));

        QVERIFY(m.value("Wtdg").toBool());
        QVERIFY(m.value("Nose").toBool());
        QVERIFY(m.value("Rpt ").toBool());
        QVERIFY(m.value("useBrushPose").toBool());
        QCOMPARE(m.value("brushPoseTiltX").toInt(), 50);
        QCOMPARE(qRound(m.value("brushPosePressure").toDouble()), 40);
        QVERIFY(m.value("overridePosePressure").toBool());
    }

    {   // Dual Brush, Color Dynamics and Texture
        const QVariantMap m = rebuild(3);
        const QVariantMap dual = m.value("dualBrush").toMap();
        QVERIFY(dual.value("useDualBrush").toBool());
        QCOMPARE(dual.value("BlnM").toString(), QString("CBrn"));
        QCOMPARE(qRound(dual.value("Brsh").toMap().value("Dmtr").toDouble()), 25);
        QCOMPARE(qRound(dual.value("Spcn").toDouble()), 30);
        QCOMPARE(qRound(dual.value("scatterDynamics").toMap().value("jitter").toDouble()), 100);
        QVERIFY(dual.value("Flip").toBool());

        QVERIFY(m.value("useColorDynamics").toBool());
        QCOMPARE(m.value("colorDynamicsPerTip").toBool(), false);
        QCOMPARE(qRound(dyn(m, "clVr", "jitter")), 50);
        QCOMPARE(qRound(m.value("H   ").toDouble()), 20);
        QCOMPARE(qRound(m.value("Strt").toDouble()), 10);
        QCOMPARE(qRound(m.value("Brgh").toDouble()), 30);
        QCOMPARE(m.value("purity").toInt(), -20);

        QVERIFY(m.value("useTexture").toBool());
        // the test file uses the old "linearHeight" spelling: it comes back as Photoshop's key
        QCOMPARE(m.value("textureBlendMode").toString(), QString("lHgt"));
        QCOMPARE(qRound(m.value("textureScale").toDouble()), 50);
        QCOMPARE(qRound(m.value("textureDepth").toDouble()), 70);
        QCOMPARE(qRound(m.value("minimumDepth").toDouble()), 20);
        QCOMPARE(m.value("textureBrightness").toInt(), 30);
        QCOMPARE(m.value("textureContrast").toInt(), 50);
        QVERIFY(m.value("InvT").toBool());
        QCOMPARE(m.value("Txtr").toMap().value("Idnt").toString(),
                 resourceId("4567", "abr_dynamics_test_" + PatternId + ".pat"));

        // a computed round tip comes back as one
        const QVariantMap tip = m.value("Brsh").toMap();
        QCOMPARE(tip.value("_class").toString(), QString("computedBrush"));
        QCOMPARE(qRound(tip.value("Dmtr").toDouble()), 50);
        QCOMPARE(qRound(tip.value("Hrdn").toDouble()), 100);
    }
}

void KisAbrPresetTranslatorTest::testSameValue()
{
    using KisBrushSettingsModel::sameValue;
    QVERIFY(sameValue("0.5", "0.50000"));
    QVERIFY(sameValue("2", "2.0"));
    QVERIFY(!sameValue("0.5", "0.6"));
    QVERIFY(sameValue("true", "true"));
    QVERIFY(!sameValue("true", "false"));
    QVERIFY(sameValue("<params id=\"pressure\"><curve>0,0;1,1;</curve></params>",
                      "<!DOCTYPE params>\n<params id=\"pressure\">\n <curve>0,0;1,1.0;</curve>\n</params>\n"));
    QVERIFY(!sameValue("<params id=\"pressure\"><curve>0,0;1,1;</curve></params>",
                       "<params id=\"fuzzy\"><curve>0,0;1,1;</curve></params>"));
}

void KisAbrPresetTranslatorTest::testDefaultModel()
{
    const QVariantMap model = KisBrushSettingsModel::defaultModel();
    const KisAbrPresetTranslator::Result r = KisBrushSettingsModel::toProperties(model, testTips(), testPatterns());
    QVERIFY(r.valid);
    QCOMPARE(brushDefinition(r).attribute("type"), QString("auto_brush"));
    QCOMPARE(r.properties["PressureSize"], QString("false"));
    QCOMPARE(r.properties["MaskingBrush/Enabled"], QString("false"));
    QCOMPARE(r.properties["Texture/Pattern/Enabled"], QString("false"));
    QVERIFY(r.notes.isEmpty());

    for (int s = KisBrushSettingsModel::ShapeDynamics; s < KisBrushSettingsModel::SectionCount; s++) {
        QVERIFY(!KisBrushSettingsModel::isSectionEnabled(model, KisBrushSettingsModel::Section(s)));
    }
}

void KisAbrPresetTranslatorTest::testImportWithFileIds()
{
    // KisAbrBrushCollection only knows the UUIDs used inside the file. The
    // saved model switches to resourceId()s, but the translation must still
    // find every tip and pattern (it used to turn them all into round tips).
    const QVariantList presets = readPresets();
    QVERIFY(!presets.isEmpty());
    int sampled = 0;
    int textured = 0;

    for (int i = 0; i < presets.size(); i++) {
        const QVariantMap preset = presets[i].toMap();
        if (preset.value("Brsh").toMap().value("sampledData").toString() == MissingTip) {
            continue;   // testMissingTip() covers this one
        }
        const KisAbrPresetTranslator::Result r = KisBrushSettingsModel::toProperties(preset, fileTips(), filePatterns());
        QVERIFY(r.valid);
        Q_FOREACH (const QString &note, r.notes) {
            QVERIFY2(!note.contains("missing from the file"), qPrintable(note));
            QVERIFY2(!note.contains("is not in the file"), qPrintable(note));
        }
        if (preset.value("Brsh").toMap().value("_class").toString() == "sampledBrush") {
            sampled++;
            QVERIFY(r.properties.value("brush_definition").contains("abr_dynamics_test_"));
        }
        if (preset.value("useTexture").toBool()) {
            textured++;
            QCOMPARE(r.properties.value("Texture/Pattern/Enabled"), QString("true"));
        }

        // the saved model refers to the imported resources
        bool ok = false;
        const QVariantMap model = KisBrushSettingsModel::fromJson(r.properties.value(KisBrushSettingsModel::ModelProperty).toUtf8(), &ok);
        QVERIFY(ok);
        const QString tipId = model.value("Brsh").toMap().value("sampledData").toString();
        QVERIFY(tipId.isEmpty() || KisBrushSettingsModel::parseResourceId(tipId, nullptr, nullptr));
    }
    QVERIFY(sampled > 0);
    QVERIFY(textured > 0);
}

void KisAbrPresetTranslatorTest::testPhotoshopBlendModeKeys()
{
    using T = KisAbrPresetTranslator;

    // the keys Photoshop writes, and the spellings older presets used
    QCOMPARE(T::textureModeForBlendMode("hght"), 14);
    QCOMPARE(T::textureModeForBlendMode("Hght"), 14);
    QCOMPARE(T::textureModeForBlendMode("lHgt"), 15);
    QCOMPARE(T::textureModeForBlendMode("linearHeight"), 15);
    QCOMPARE(T::textureModeForBlendMode("hMix"), 10);
    QCOMPARE(T::textureModeForBlendMode("lbrn"), 9);

    bool supported = false;
    QCOMPARE(T::dualBrushOpForBlendMode("lHgt", &supported), QString("linear_height_photoshop"));
    QVERIFY(supported);
    QCOMPARE(T::dualBrushOpForBlendMode("hght", &supported), QString("height_photoshop"));
    QVERIFY(supported);
    QCOMPARE(T::dualBrushOpForBlendMode("hMix", &supported), QString("hard_mix_photoshop"));
    QCOMPARE(T::dualBrushOpForBlendMode("hardMix", &supported), QString("hard_mix_photoshop"));
    QCOMPARE(T::dualBrushOpForBlendMode("lbrn", &supported), QString("linear_burn"));
    QVERIFY(supported);

    QCOMPARE(T::compositeOpForBlendMode("lbrn"), QString("linear_burn"));

    Q_FOREACH (const QString &mode, T::textureBlendModes()) {
        QCOMPARE(T::canonicalBlendMode(mode), mode);
        T::textureModeForBlendMode(mode, &supported);
        QVERIFY2(supported, qPrintable(mode));
    }
    Q_FOREACH (const QString &mode, T::dualBrushBlendModes()) {
        QCOMPARE(T::canonicalBlendMode(mode), mode);
        T::dualBrushOpForBlendMode(mode, &supported);
        QVERIFY2(supported, qPrintable(mode));
    }

    // a model saved with an old spelling opens with Photoshop's key
    QVariantMap old = KisBrushSettingsModel::defaultModel();
    old["textureBlendMode"] = "linearHeight";
    QVariantMap dual = old.value("dualBrush").toMap();
    dual["BlnM"] = "hardMix";
    old["dualBrush"] = dual;
    const QVariantMap model = KisBrushSettingsModel::withDefaults(old);
    QCOMPARE(model.value("textureBlendMode").toString(), QString("lHgt"));
    QCOMPARE(model.value("dualBrush").toMap().value("BlnM").toString(), QString("hMix"));
}

SIMPLE_TEST_MAIN(KisAbrPresetTranslatorTest)
