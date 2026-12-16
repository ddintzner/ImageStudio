/*
 *  SPDX-FileCopyrightText: 2010 Lukáš Tvrdý <lukast.dev@gmail.com>
 *  SPDX-FileCopyrightText: 2022 Dmitry Kazakov <dimula73@gmail.com>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisMirrorOption.h"


#include <kis_properties_configuration.h>
#include <kis_paint_information.h>
#include <KisMirrorOptionData.h>
#include <KisMirrorProperties.h>

#include <KisPaintOpOptionUtils.h>
namespace kpou = KisPaintOpOptionUtils;


KisMirrorOption::KisMirrorOption(const KisPropertiesConfiguration *setting)
    : KisMirrorOption(kpou::loadOptionData<KisMirrorOptionData>(setting))
{
}

KisMirrorOption::KisMirrorOption(const KisMirrorOptionData &data)
    : KisCurveOption(data)
    , m_enableHorizontalMirror(data.enableHorizontalMirror)
    , m_enableVerticalMirror(data.enableVerticalMirror)
    , m_independentAxes(data.independentAxes)
    , m_fixedHorizontalMirror(data.fixedHorizontalMirror)
    , m_fixedVerticalMirror(data.fixedVerticalMirror)
{
}

MirrorProperties KisMirrorOption::apply(const KisPaintInformation &info) const
{
    int mirrorXIncrement = info.canvasMirroredH();
    int mirrorYIncrement = info.canvasMirroredV();

    bool flipX = m_fixedHorizontalMirror;
    bool flipY = m_fixedVerticalMirror;

    if (isChecked() && (m_enableHorizontalMirror || m_enableVerticalMirror)) {

        const bool result = computeSizeLikeValue(info) >= 0.5;

        if (m_independentAxes && m_enableHorizontalMirror && m_enableVerticalMirror) {
            // a second evaluation draws new random values for the
            // fuzzy sensors, so the two axes flip independently
            const bool resultY = computeSizeLikeValue(info) >= 0.5;
            flipX ^= result;
            flipY ^= resultY;
        } else {
            flipX ^= result && m_enableHorizontalMirror;
            flipY ^= result && m_enableVerticalMirror;
        }
    }

    mirrorXIncrement += flipX;
    mirrorYIncrement += flipY;
    const bool coordinateSystemFlipped = flipX != flipY;

    MirrorProperties mirrors;

    mirrors.verticalMirror = mirrorYIncrement % 2;
    mirrors.horizontalMirror = mirrorXIncrement % 2;
    mirrors.coordinateSystemFlipped = coordinateSystemFlipped;

    return mirrors;
}
