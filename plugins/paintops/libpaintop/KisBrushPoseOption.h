/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KISBRUSHPOSEOPTION_H
#define KISBRUSHPOSEOPTION_H

#include <QtGlobal>

#include "kritapaintop_export.h"

class KisPropertiesConfiguration;
class KisPaintInformation;

/**
 * Brush Pose: a stylus pose (tilt, rotation and pressure) for input
 * that doesn't report it, such as a mouse. With "override" the value
 * replaces what the stylus reports, so the brush keeps a fixed pose.
 */
struct PAINTOP_EXPORT KisBrushPoseOptionData
{
    bool enabled {false};

    qreal tiltX {0.0};      ///< -1..1, left to right
    qreal tiltY {0.0};      ///< -1..1, front to back
    qreal rotation {0.0};   ///< degrees, 0..360
    qreal pressure {1.0};   ///< 0..1

    bool overrideTiltX {false};
    bool overrideTiltY {false};
    bool overrideRotation {false};
    bool overridePressure {false};

    bool read(const KisPropertiesConfiguration *setting);
    void write(KisPropertiesConfiguration *setting) const;

    bool operator==(const KisBrushPoseOptionData &rhs) const;
};

class PAINTOP_EXPORT KisBrushPoseOption
{
public:
    KisBrushPoseOption(const KisPropertiesConfiguration *setting);

    bool isEnabled() const { return m_data.enabled; }

    /// changes @p info in place
    void apply(KisPaintInformation &info) const;

private:
    KisBrushPoseOptionData m_data;
};

#endif // KISBRUSHPOSEOPTION_H
