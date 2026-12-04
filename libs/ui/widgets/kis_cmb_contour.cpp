/*
 *  SPDX-FileCopyrightText: 2015 Boudewijn Rempt <boud@valdyas.org>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "kis_cmb_contour.h"

#include <klocalizedstring.h>

KisCmbContour::KisCmbContour(QWidget *parent) :
    QComboBox(parent)
{
    // ImageStudio: only the linear contour is supported for now
    addItem(i18nc("layer style contour", "Linear"));
    setToolTip(i18n("Contour curves are not available yet."));
    setEnabled(false);
}
