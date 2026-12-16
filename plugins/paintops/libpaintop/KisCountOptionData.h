/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KISCOUNTOPTIONDATA_H
#define KISCOUNTOPTIONDATA_H

#include "KisCurveOptionData.h"

#include <KisOptionTuple.h>
#include <KisPrefixedOptionDataWrapper.h>

struct PAINTOP_EXPORT KisCountOptionMixInImpl
    : boost::equality_comparable<KisCountOptionMixInImpl>
{
    inline friend bool operator==(const KisCountOptionMixInImpl &lhs, const KisCountOptionMixInImpl &rhs) {
        return lhs.count == rhs.count;
    }

    /// number of dabs painted at each spacing step (Scattering > Count)
    int count {1};

    bool read(const KisPropertiesConfiguration *setting);
    void write(KisPropertiesConfiguration *setting) const;
};

using KisCountOptionMixIn = KisPrefixedOptionDataWrapper<KisCountOptionMixInImpl>;

/**
 * Paints several dabs at every spacing step. The curve scales the count
 * (Count Jitter and its Control), the result is rounded and is at least one.
 *
 * The option is written only by presets that use it, Krita's own brush
 * editor does not show it.
 */
struct PAINTOP_EXPORT KisCountOptionData : KisOptionTuple<KisCurveOptionData, KisCountOptionMixIn>
{
    KisCountOptionData(const QString &prefix = "");
};

#endif // KISCOUNTOPTIONDATA_H
