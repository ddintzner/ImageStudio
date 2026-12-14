/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisPositionLock.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QMessageBox>
#include <QTimer>

#include <klocalizedstring.h>

#include "kis_image.h"
#include "kis_node.h"
#include <KoProperties.h>

namespace KisPositionLock
{
const char *propertyName = "imagestudio-position-locked";

bool isLocked(const KisNode *node)
{
    return node && node->nodeProperties().boolProperty(QString::fromLatin1(propertyName), false);
}

bool anyLocked(const KisNodeList &nodes)
{
    for (const KisNodeSP &node : nodes) {
        if (isLocked(node)) return true;
    }
    return false;
}

void setLocked(KisNodeSP node, bool locked)
{
    if (!node || isLocked(node) == locked) return;
    node->setNodeProperty(QString::fromLatin1(propertyName), locked);
    if (KisImageSP image = node->image().toStrongRef()) {
        image->setModifiedWithoutUndo();
    }
}

void warnLocked(const QString &what)
{
    // one alert per gesture: a drag (or held arrow key) can ask several times
    static QElapsedTimer last;
    if (last.isValid() && last.elapsed() < 800) return;
    last.start();

    const QString text = i18n("Could not use the %1 because the layer is locked.", what);
    // after the press has been handled, so the canvas never waits for a
    // release that the dialog swallowed
    QTimer::singleShot(0, qApp, [text]() {
        QMessageBox::warning(qApp->activeWindow(), i18n("ImageStudio"), text);
    });
}
}
