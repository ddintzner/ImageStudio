/* This file is part of the KDE project
   SPDX-FileCopyrightText: 2006 Laurent Montel <montel@kde.org>
   SPDX-FileCopyrightText: 2008 Jan Hambrecht <jaham@gmx.net>
   SPDX-FileCopyrightText: 2015 Dmitry Kazakov <dimula73@gmail.com>

   SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "kis_guides_config.h"

#include <QDomDocument>
#include <QColor>
#include <QPen>
#include <QMap>
#include <QStringList>

#include "kis_config.h"
#include "kis_dom_utils.h"
#include "kis_algebra_2d.h"
#include "kis_global.h"
#include <KisStaticInitializer.h>

KIS_DECLARE_STATIC_INITIALIZER {
    qRegisterMetaType<KisGuidesConfig>("KisGuidesConfig");
}

class Q_DECL_HIDDEN KisGuidesConfig::Private
{
public:

    bool operator==(const Private &rhs) {
        return horzGuideLines == rhs.horzGuideLines &&
            vertGuideLines == rhs.vertGuideLines &&
            showGuides == rhs.showGuides &&
            snapToGuides == rhs.snapToGuides &&
            lockGuides == rhs.lockGuides &&
            guidesColor == rhs.guidesColor &&
            guidesLineType == rhs.guidesLineType &&
            horzColors == rhs.horzColors &&
            vertColors == rhs.vertColors &&
            rulersMultiple2 == rhs.rulersMultiple2 &&
            unitType == rhs.unitType;
    }

    QList<qreal> horzGuideLines;
    QList<qreal> vertGuideLines;

    bool showGuides {false};
    bool snapToGuides {false};
    bool lockGuides {false};
    bool rulersMultiple2 {false};

    KoUnit::Type unitType {KoUnit::Pixel};

    QColor guidesColor;
    LineTypeInternal guidesLineType {LINE_SOLID};

    // Per-guide colors keyed by guide position (document coordinates).
    QMap<qreal, QColor> horzColors;
    QMap<qreal, QColor> vertColors;

    QMap<qreal, QColor> &colorsFor(Qt::Orientation o) {
        return o == Qt::Horizontal ? horzColors : vertColors;
    }
    static void prune(QMap<qreal, QColor> &colors, const QList<qreal> &lines) {
        for (auto it = colors.begin(); it != colors.end();) {
            if (!lines.contains(it.key())) {
                it = colors.erase(it);
            } else {
                ++it;
            }
        }
    }

    Qt::PenStyle toPenStyle(LineTypeInternal type);
};

KisGuidesConfig::KisGuidesConfig()
    : d(new Private())
{
    loadStaticData();
}

KisGuidesConfig::~KisGuidesConfig()
{
}

KisGuidesConfig::KisGuidesConfig(const KisGuidesConfig &rhs)
    : d(new Private(*rhs.d))
{
}

KisGuidesConfig& KisGuidesConfig::operator=(const KisGuidesConfig &rhs)
{
    if (&rhs != this) {
        *d = *rhs.d;
    }

    return *this;
}

bool KisGuidesConfig::operator==(const KisGuidesConfig &rhs) const
{
    return *d == *rhs.d;
}

bool KisGuidesConfig::hasSamePositionAs(const KisGuidesConfig &rhs) const
{
    return horizontalGuideLines() == rhs.horizontalGuideLines() &&
        verticalGuideLines() == rhs.verticalGuideLines();
}

void KisGuidesConfig::setHorizontalGuideLines(const QList<qreal> &lines)
{
    d->horzGuideLines = lines;
    Private::prune(d->horzColors, lines);
}

void KisGuidesConfig::setVerticalGuideLines(const QList<qreal> &lines)
{
    d->vertGuideLines = lines;
    Private::prune(d->vertColors, lines);
}

void KisGuidesConfig::addGuideLine(Qt::Orientation o, qreal pos)
{
    if (o == Qt::Horizontal) {
        d->horzGuideLines.append(pos);
    } else {
        d->vertGuideLines.append(pos);
    }
}

void KisGuidesConfig::removeAllGuides()
{
    QList<qreal> emptyGuides ;
    setVerticalGuideLines(emptyGuides);
    setHorizontalGuideLines(emptyGuides);
}

bool KisGuidesConfig::showGuides() const
{
    return d->showGuides;
}

void KisGuidesConfig::setShowGuides(bool value)
{
    d->showGuides = value;
}

bool KisGuidesConfig::lockGuides() const
{
    return d->lockGuides;
}

void KisGuidesConfig::setLockGuides(bool value)
{
    d->lockGuides = value;
}

bool KisGuidesConfig::snapToGuides() const
{
    return d->snapToGuides;
}

void KisGuidesConfig::setSnapToGuides(bool value)
{
    d->snapToGuides = value;
}

bool KisGuidesConfig::rulersMultiple2() const
{
    return d->rulersMultiple2;
}

void KisGuidesConfig::setRulersMultiple2(bool value)
{
    d->rulersMultiple2 = value;
}

KoUnit::Type KisGuidesConfig::unitType() const
{
    return d->unitType;
}

void KisGuidesConfig::setUnitType(const KoUnit::Type type)
{
    d->unitType = type;
}

KisGuidesConfig::LineTypeInternal
KisGuidesConfig::guidesLineType() const
{
    return d->guidesLineType;
}

void KisGuidesConfig::setGuidesLineType(LineTypeInternal value)
{
    d->guidesLineType = value;
}


QColor KisGuidesConfig::guidesColor() const
{
    return d->guidesColor;
}

void KisGuidesConfig::setGuidesColor(const QColor &value)
{
    d->guidesColor = value;
}

 Qt::PenStyle KisGuidesConfig::Private::toPenStyle(LineTypeInternal type) {
    return type == LINE_SOLID ? Qt::SolidLine :
        type == LINE_DASHED ? Qt::DashLine :
        type == LINE_DOTTED ? Qt::DotLine :
        Qt::DashDotDotLine;
}

QColor KisGuidesConfig::guideColor(Qt::Orientation orientation, qreal position) const
{
    const QMap<qreal, QColor> &colors = orientation == Qt::Horizontal ? d->horzColors : d->vertColors;
    return colors.value(position, d->guidesColor);
}

bool KisGuidesConfig::hasCustomGuideColor(Qt::Orientation orientation, qreal position) const
{
    const QMap<qreal, QColor> &colors = orientation == Qt::Horizontal ? d->horzColors : d->vertColors;
    return colors.contains(position);
}

void KisGuidesConfig::setCustomGuideColor(Qt::Orientation orientation, qreal position, const QColor &color)
{
    QMap<qreal, QColor> &colors = d->colorsFor(orientation);
    if (color.isValid()) {
        colors.insert(position, color);
    } else {
        colors.remove(position);
    }
}

void KisGuidesConfig::moveGuideColor(Qt::Orientation orientation, qreal from, qreal to)
{
    QMap<qreal, QColor> &colors = d->colorsFor(orientation);
    if (from == to || !colors.contains(from)) return;
    const QColor c = colors.take(from);
    colors.insert(to, c);
}

QPen KisGuidesConfig::guidesPen() const
{
    return QPen(d->guidesColor, 0, d->toPenStyle(d->guidesLineType));
}

const QList<qreal>& KisGuidesConfig::horizontalGuideLines() const
{
    return d->horzGuideLines;
}

const QList<qreal>& KisGuidesConfig::verticalGuideLines() const
{
    return d->vertGuideLines;
}

bool KisGuidesConfig::hasGuides() const
{
    return !d->horzGuideLines.isEmpty() || !d->vertGuideLines.isEmpty();
}

void KisGuidesConfig::loadStaticData()
{
    KisConfig cfg(true);
    d->guidesLineType = LineTypeInternal(cfg.guidesLineStyle());
    d->guidesColor = cfg.guidesColor();
}

void KisGuidesConfig::saveStaticData() const
{
    KisConfig cfg(false);
    cfg.setGuidesLineStyle(d->guidesLineType);
    cfg.setGuidesColor(d->guidesColor);
}

QDomElement KisGuidesConfig::saveToXml(QDomDocument& doc, const QString &tag) const
{
    QDomElement guidesElement = doc.createElement(tag);
    KisDomUtils::saveValue(&guidesElement, "showGuides", d->showGuides);
    KisDomUtils::saveValue(&guidesElement, "snapToGuides", d->snapToGuides);
    KisDomUtils::saveValue(&guidesElement, "lockGuides", d->lockGuides);
    KisDomUtils::saveValue(&guidesElement, "colorGuides", d->guidesColor);
    KisDomUtils::saveValue(&guidesElement, "lineTypeGuides", d->guidesLineType);

    KisDomUtils::saveValue(&guidesElement, "horizontalGuides", d->horzGuideLines.toVector());
    KisDomUtils::saveValue(&guidesElement, "verticalGuides", d->vertGuideLines.toVector());

    // Per-guide colors: positions plus "#rrggbb" names in the same order.
    auto saveColors = [&](const QMap<qreal, QColor> &colors, const QString &prefix) {
        if (colors.isEmpty()) return;
        QStringList names;
        for (auto it = colors.constBegin(); it != colors.constEnd(); ++it) {
            names << it.value().name();
        }
        KisDomUtils::saveValue(&guidesElement, prefix + "ColorPositions", colors.keys().toVector());
        KisDomUtils::saveValue(&guidesElement, prefix + "ColorNames", names.join(','));
    };
    saveColors(d->horzColors, "horizontalGuide");
    saveColors(d->vertColors, "verticalGuide");

    KisDomUtils::saveValue(&guidesElement, "rulersMultiple2", d->rulersMultiple2);
    KoUnit tmp(d->unitType);
    KisDomUtils::saveValue(&guidesElement, "unit", tmp.symbol());

    return guidesElement;
}

bool KisGuidesConfig::loadFromXml(const QDomElement &parent)
{
    KisConfig cfg(false);
    bool result = true;

    result &= KisDomUtils::loadValue(parent, "showGuides", &d->showGuides);
    result &= KisDomUtils::loadValue(parent, "snapToGuides", &d->snapToGuides);
    result &= KisDomUtils::loadValue(parent, "lockGuides", &d->lockGuides);

    QVector<qreal> hGuides;
    QVector<qreal> vGuides;

    result &= KisDomUtils::loadValue(parent, "horizontalGuides", &hGuides);
    result &= KisDomUtils::loadValue(parent, "verticalGuides", &vGuides);

    d->horzGuideLines = QList<qreal>::fromVector(hGuides);
    d->vertGuideLines = QList<qreal>::fromVector(vGuides);

    // optional per-guide colors
    auto loadColors = [&](QMap<qreal, QColor> &colors, const QString &prefix) {
        colors.clear();
        QVector<qreal> positions;
        QString names;
        if (!KisDomUtils::loadValue(parent, prefix + "ColorPositions", &positions)) return;
        if (!KisDomUtils::loadValue(parent, prefix + "ColorNames", &names)) return;
        const QStringList list = names.split(',');
        for (int i = 0; i < positions.size() && i < list.size(); i++) {
            const QColor c(list[i]);
            if (c.isValid()) colors.insert(positions[i], c);
        }
    };
    loadColors(d->horzColors, "horizontalGuide");
    loadColors(d->vertColors, "verticalGuide");

    result &= KisDomUtils::loadValue(parent, "rulersMultiple2", &d->rulersMultiple2);
    QString unit;
    result &= KisDomUtils::loadValue(parent, "unit", &unit);
    bool ok = false;
    KoUnit tmp = KoUnit::fromSymbol(unit, &ok);
    if (ok) {
        d->unitType = tmp.type();
    }
    result &= ok;

    // Guide color and style are application preferences, as in Photoshop
    // (Preferences > Guides & Grid), not per-file settings. Values stored in
    // older files (often Krita's old gray) are ignored.
    d->guidesLineType = LineTypeInternal(cfg.guidesLineStyle());
    d->guidesColor = cfg.guidesColor();

    return result;
}

bool KisGuidesConfig::isDefault() const
{
    KisGuidesConfig defaultObject;
    defaultObject.loadStaticData();

    return *this == defaultObject;
}

void KisGuidesConfig::transform(const QTransform &transform)
{
    if (transform.type() >= QTransform::TxShear) return;

    KisAlgebra2D::DecomposedMatrix m(transform);

    QTransform t = m.scaleTransform();

    const qreal eps = 1e-3;
    int numWraps = 0;
    const qreal wrappedRotation = KisAlgebra2D::wrapValue(m.angle, 90.0);
    if (wrappedRotation <= eps || wrappedRotation >= 90.0 - eps) {
        t *= m.rotateTransform();
        numWraps = qRound(normalizeAngleDegrees(m.angle) / 90.0);
    }

    t *= m.translateTransform();


    QList<qreal> newHorzGuideLines;
    QList<qreal> newVertGuideLines;

    Q_FOREACH (qreal hRuler, d->horzGuideLines) {
        const QPointF pt = t.map(QPointF(0, hRuler));

        if (numWraps & 0x1) {
            newVertGuideLines << pt.x();
        } else {
            newHorzGuideLines << pt.y();
        }
    }

    Q_FOREACH (qreal vRuler, d->vertGuideLines) {
        const QPointF pt = t.map(QPointF(vRuler, 0));

        if (!(numWraps & 0x1)) {
            newVertGuideLines << pt.x();
        } else {
            newHorzGuideLines << pt.y();
        }
    }

    // Per-guide colors follow their guides through the transform.
    QMap<qreal, QColor> newHorzColors;
    QMap<qreal, QColor> newVertColors;
    for (auto it = d->horzColors.constBegin(); it != d->horzColors.constEnd(); ++it) {
        const QPointF pt = t.map(QPointF(0, it.key()));
        if (numWraps & 0x1) newVertColors.insert(pt.x(), it.value());
        else newHorzColors.insert(pt.y(), it.value());
    }
    for (auto it = d->vertColors.constBegin(); it != d->vertColors.constEnd(); ++it) {
        const QPointF pt = t.map(QPointF(it.key(), 0));
        if (!(numWraps & 0x1)) newVertColors.insert(pt.x(), it.value());
        else newHorzColors.insert(pt.y(), it.value());
    }

    d->horzGuideLines = newHorzGuideLines;
    d->vertGuideLines = newVertGuideLines;
    d->horzColors = newHorzColors;
    d->vertColors = newVertColors;
}
