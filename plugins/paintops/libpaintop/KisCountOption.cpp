/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisCountOption.h"

#include <kis_properties_configuration.h>
#include <KisCountOptionData.h>
#include <KisPaintOpOptionUtils.h>

namespace kpou = KisPaintOpOptionUtils;

KisCountOption::KisCountOption(const KisPropertiesConfiguration *setting)
    : KisCountOption(kpou::loadOptionData<KisCountOptionData>(setting))
{
}

KisCountOption::KisCountOption(const KisCountOptionData &data)
    : KisCurveOption(data)
    , m_count(data.count)
{
}

int KisCountOption::apply(const KisPaintInformation &info) const
{
    if (!isChecked() || m_count <= 1) {
        return 1;
    }
    return qMax(1, qRound(m_count * computeSizeLikeValue(info)));
}
