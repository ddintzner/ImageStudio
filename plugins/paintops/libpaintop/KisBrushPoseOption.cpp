/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisBrushPoseOption.h"

#include <QtMath>

#include <kis_paint_information.h>
#include <kis_properties_configuration.h>

namespace {
const QString POSE_ENABLED = "BrushPose/Enabled";
const QString POSE_TILT_X = "BrushPose/TiltX";
const QString POSE_TILT_Y = "BrushPose/TiltY";
const QString POSE_ROTATION = "BrushPose/Rotation";
const QString POSE_PRESSURE = "BrushPose/Pressure";
const QString POSE_OVERRIDE_TILT_X = "BrushPose/OverrideTiltX";
const QString POSE_OVERRIDE_TILT_Y = "BrushPose/OverrideTiltY";
const QString POSE_OVERRIDE_ROTATION = "BrushPose/OverrideRotation";
const QString POSE_OVERRIDE_PRESSURE = "BrushPose/OverridePressure";

// KisPaintInformation keeps the tilt in degrees, a full tilt is 60
const qreal MaxTilt = 60.0;
}

bool KisBrushPoseOptionData::read(const KisPropertiesConfiguration *setting)
{
    enabled = setting->getBool(POSE_ENABLED, false);
    tiltX = qBound(-1.0, setting->getDouble(POSE_TILT_X, 0.0), 1.0);
    tiltY = qBound(-1.0, setting->getDouble(POSE_TILT_Y, 0.0), 1.0);
    rotation = setting->getDouble(POSE_ROTATION, 0.0);
    pressure = qBound(0.0, setting->getDouble(POSE_PRESSURE, 1.0), 1.0);
    overrideTiltX = setting->getBool(POSE_OVERRIDE_TILT_X, false);
    overrideTiltY = setting->getBool(POSE_OVERRIDE_TILT_Y, false);
    overrideRotation = setting->getBool(POSE_OVERRIDE_ROTATION, false);
    overridePressure = setting->getBool(POSE_OVERRIDE_PRESSURE, false);
    return true;
}

void KisBrushPoseOptionData::write(KisPropertiesConfiguration *setting) const
{
    setting->setProperty(POSE_ENABLED, enabled);
    setting->setProperty(POSE_TILT_X, tiltX);
    setting->setProperty(POSE_TILT_Y, tiltY);
    setting->setProperty(POSE_ROTATION, rotation);
    setting->setProperty(POSE_PRESSURE, pressure);
    setting->setProperty(POSE_OVERRIDE_TILT_X, overrideTiltX);
    setting->setProperty(POSE_OVERRIDE_TILT_Y, overrideTiltY);
    setting->setProperty(POSE_OVERRIDE_ROTATION, overrideRotation);
    setting->setProperty(POSE_OVERRIDE_PRESSURE, overridePressure);
}

bool KisBrushPoseOptionData::operator==(const KisBrushPoseOptionData &rhs) const
{
    return enabled == rhs.enabled &&
        qFuzzyCompare(tiltX, rhs.tiltX) && qFuzzyCompare(tiltY, rhs.tiltY) &&
        qFuzzyCompare(rotation, rhs.rotation) && qFuzzyCompare(pressure, rhs.pressure) &&
        overrideTiltX == rhs.overrideTiltX && overrideTiltY == rhs.overrideTiltY &&
        overrideRotation == rhs.overrideRotation && overridePressure == rhs.overridePressure;
}

KisBrushPoseOption::KisBrushPoseOption(const KisPropertiesConfiguration *setting)
{
    m_data.read(setting);
}

void KisBrushPoseOption::apply(KisPaintInformation &info) const
{
    if (!m_data.enabled) return;

    // A mouse reports no tilt, no rotation and full pressure. Without
    // "override" the pose only fills in for input like that.
    const bool noTilt = qFuzzyIsNull(info.xTilt()) && qFuzzyIsNull(info.yTilt());
    const bool noRotation = qFuzzyIsNull(info.rotation());
    const bool noPressure = noTilt && qFuzzyCompare(info.pressure(), 1.0);

    qreal xTilt = info.xTilt();
    qreal yTilt = info.yTilt();
    if (m_data.overrideTiltX || noTilt) xTilt = m_data.tiltX * MaxTilt;
    if (m_data.overrideTiltY || noTilt) yTilt = m_data.tiltY * MaxTilt;
    info.setTilt(xTilt, yTilt);

    if (m_data.overrideRotation || noRotation) {
        info.setRotation(m_data.rotation);
    }
    if (m_data.overridePressure || noPressure) {
        info.setPressure(m_data.pressure);
    }
}
