/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef KIS_ABR_PRESET_TRANSLATOR_TEST_H
#define KIS_ABR_PRESET_TRANSLATOR_TEST_H

#include <QObject>

/**
 * Tests the .abr reader and the Photoshop -> Krita preset translation
 * on data/abr_dynamics_test.abr (written by data/make_abr_dynamics_test.py).
 */
class KisAbrPresetTranslatorTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void testReadFile();
    void testReadDescriptor();
    void testPlainComputedBrush();
    void testShapeDynamics();
    void testScatteringAndTransfer();
    void testDualBrushColorAndTexture();
    void testMissingTip();
    void testPresetXml();

    void testModelRoundTrip();
    void testModelDetectsEdits();
    void testModelFromProperties();
    void testSameValue();
    void testDefaultModel();
    void testImportWithFileIds();
    void testPhotoshopBlendModeKeys();
};

#endif
