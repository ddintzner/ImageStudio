/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisCountOptionData.h"

#include <klocalizedstring.h>

const QString COUNT_VALUE = "Count/count";

bool KisCountOptionMixInImpl::read(const KisPropertiesConfiguration *setting)
{
    count = qBound(1, setting->getInt(COUNT_VALUE, 1), 16);
    return true;
}

void KisCountOptionMixInImpl::write(KisPropertiesConfiguration *setting) const
{
    setting->setProperty(COUNT_VALUE, count);
}

KisCountOptionData::KisCountOptionData(const QString &prefix)
    : KisOptionTuple<KisCurveOptionData, KisCountOptionMixIn>(prefix, KoID("Count", i18n("Count")))
{
}
