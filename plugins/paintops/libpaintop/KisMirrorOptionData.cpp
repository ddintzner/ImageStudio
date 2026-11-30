/*
 *  SPDX-FileCopyrightText: 2022 Dmitry Kazakov <dimula73@gmail.com>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisMirrorOptionData.h"

const QString MIRROR_HORIZONTAL_ENABLED = "HorizontalMirrorEnabled";
const QString MIRROR_VERTICAL_ENABLED = "VerticalMirrorEnabled";
const QString MIRROR_INDEPENDENT_AXES = "MirrorIndependentAxes";
const QString MIRROR_FIXED_HORIZONTAL = "MirrorFixedHorizontal";
const QString MIRROR_FIXED_VERTICAL = "MirrorFixedVertical";


bool KisMirrorOptionMixInImpl::read(const KisPropertiesConfiguration *setting)
{
    enableHorizontalMirror = setting->getBool(MIRROR_HORIZONTAL_ENABLED, false);
    enableVerticalMirror = setting->getBool(MIRROR_VERTICAL_ENABLED, false);
    independentAxes = setting->getBool(MIRROR_INDEPENDENT_AXES, false);
    fixedHorizontalMirror = setting->getBool(MIRROR_FIXED_HORIZONTAL, false);
    fixedVerticalMirror = setting->getBool(MIRROR_FIXED_VERTICAL, false);
    return true;
}

void KisMirrorOptionMixInImpl::write(KisPropertiesConfiguration *setting) const
{
    setting->setProperty(MIRROR_HORIZONTAL_ENABLED, enableHorizontalMirror);
    setting->setProperty(MIRROR_VERTICAL_ENABLED, enableVerticalMirror);

    // only written when used, so that existing presets stay unchanged
    if (independentAxes) {
        setting->setProperty(MIRROR_INDEPENDENT_AXES, independentAxes);
    }
    if (fixedHorizontalMirror) {
        setting->setProperty(MIRROR_FIXED_HORIZONTAL, fixedHorizontalMirror);
    }
    if (fixedVerticalMirror) {
        setting->setProperty(MIRROR_FIXED_VERTICAL, fixedVerticalMirror);
    }
}
