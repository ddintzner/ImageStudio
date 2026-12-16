/*
 *  SPDX-FileCopyrightText: 2023 Dmitry Kazakov <dimula73@gmail.com>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisMenuStyleDontCloseOnAlt.h"

#include <QStyleFactory>
#include "IsPopupStyle.h"

KisMenuStyleDontCloseOnAlt::KisMenuStyleDontCloseOnAlt(QStyle *baseStyle)
    // ImageStudio: on top of the app style's light pop-up drawing
    : QProxyStyle(IsPopupStyle::createWrapped(baseStyle->objectName()))
{
}

int KisMenuStyleDontCloseOnAlt::styleHint(StyleHint hint, const QStyleOption *option, const QWidget *widget, QStyleHintReturn *returnData) const
{
    if (hint == QStyle::SH_MenuBar_AltKeyNavigation) {
        return false;
    }

    return QProxyStyle::styleHint(hint, option, widget, returnData);
}
