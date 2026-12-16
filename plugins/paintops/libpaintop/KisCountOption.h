/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KISCOUNTOPTION_H
#define KISCOUNTOPTION_H

#include <KisCurveOption.h>

struct KisCountOptionData;

class PAINTOP_EXPORT KisCountOption : public KisCurveOption
{
public:
    KisCountOption(const KisPropertiesConfiguration *setting);

    /// number of dabs to paint at this position, at least one
    int apply(const KisPaintInformation &info) const;

private:
    KisCountOption(const KisCountOptionData &data);

private:
    int m_count;
};

#endif // KISCOUNTOPTION_H
