/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "KisBrushTipEdit.h"

#include <QDomDocument>
#include <QDomElement>
#include <QtMath>

#include <brushengine/kis_paintop_settings.h>

namespace KisBrushTipEdit
{
namespace
{
const QString DefinitionKey = QStringLiteral("brush_definition");

bool roundTip(const QDomDocument &doc, QDomElement *generator)
{
    const QDomElement brush = doc.documentElement();
    if (brush.isNull() || brush.attribute("type") != QLatin1String("auto_brush")) return false;
    const QDomElement gen = brush.firstChildElement("MaskGenerator");
    if (gen.isNull()) return false;
    // Krita's "Gaussian"/curve-based generators have their own softness;
    // the classic editor's hardness maps onto the default fade only
    if (gen.attribute("id", "default") != QLatin1String("default")) return false;
    if (generator) *generator = gen;
    return true;
}
}

qreal hardnessOf(const QString &brushDefinition)
{
    if (brushDefinition.isEmpty()) return -1.0;
    QDomDocument doc;
    if (!doc.setContent(brushDefinition)) return -1.0;
    QDomElement gen;
    if (!roundTip(doc, &gen)) return -1.0;
    // Krita's fade is the solid share of the radius: the same idea as hardness
    const qreal h = gen.attribute("hfade", "1").toDouble();
    const qreal v = gen.attribute("vfade", "1").toDouble();
    return qBound(0.0, qMax(h, v), 1.0);
}

QString withHardness(const QString &brushDefinition, qreal hardness)
{
    if (brushDefinition.isEmpty()) return QString();
    QDomDocument doc;
    if (!doc.setContent(brushDefinition)) return QString();
    QDomElement gen;
    if (!roundTip(doc, &gen)) return QString();
    const QString value = QString::number(qBound(0.0, hardness, 1.0), 'g', 6);
    gen.setAttribute("hfade", value);
    gen.setAttribute("vfade", value);
    return doc.toString();
}

qreal hardness(KisPaintOpSettingsSP settings)
{
    if (!settings || !settings->hasProperty(DefinitionKey)) return -1.0;
    return hardnessOf(settings->getString(DefinitionKey));
}

bool setHardness(KisPaintOpSettingsSP settings, qreal value)
{
    if (!settings || !settings->hasProperty(DefinitionKey)) return false;
    const QString definition = withHardness(settings->getString(DefinitionKey), value);
    if (definition.isEmpty()) return false;
    settings->setProperty(DefinitionKey, definition);
    return true;
}

qreal steppedHardness(qreal value, bool up)
{
    // 0, 25, 50, 75, 100 %; a value in between goes to the next step
    const qreal steps = value * 4.0;
    const qreal next = up ? qFloor(steps + 1e-6) + 1.0 : qCeil(steps - 1e-6) - 1.0;
    return qBound(0.0, next / 4.0, 1.0);
}
}
