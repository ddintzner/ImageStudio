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

#ifndef FILES_DATA_DIR
#error "FILES_DATA_DIR not set. A directory with the data used for testing the importing of files in krita"
#endif

namespace
{

const QString Tip8Bit = "11111111-2222-3333-4444-555555555555";
const QString Tip16Bit = "66666666-7777-8888-9999-000000000000";
const QString PatternId = "aaaaaaaa-bbbb-cccc-dddd-eeeeeeeeeeee";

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

KisAbrPresetTranslator::Result translate(int index)
{
    const KisAbrFile::Contents contents = readTestFile();

    auto tips = [contents](const QString &id) {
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

    auto patterns = [](const QString &id, const QString &name) {
        KisAbrPresetTranslator::PatternInfo info;
        if (id == PatternId) {
            info.valid = true;
            info.name = name;
            info.filename = "abr_dynamics_test_" + id + ".pat";
            info.md5sum = "4567";
            info.data = "pattern data";
        }
        return info;
    };

    return KisAbrPresetTranslator::translate(readPresets().value(index).toMap(), tips, patterns);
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

SIMPLE_TEST_MAIN(KisAbrPresetTranslatorTest)
