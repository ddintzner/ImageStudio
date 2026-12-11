/*
 * SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef PSD_ARTBOARD_H
#define PSD_ARTBOARD_H

#include <QDomDocument>
#include <QRectF>
#include <cmath>

#include <asl/kis_asl_xml_writer.h>
#include <KisArtboardInfo.h>

/**
 * ImageStudio: conversion between a group's artboard data and the PSD
 * per-layer artboard descriptor ('artb', 'artd' or 'abdd' block):
 *   artboardRect (classFloatRect: Top/Left/Btom/Rght), guideIndeces,
 *   artboardPresetName, Clr (RGBC: Rd/Grn/Bl), artboardBackgroundType.
 */
namespace PsdArtboard
{

inline QDomElement findKey(const QDomElement &parent, const QString &key)
{
    for (QDomElement el = parent.firstChildElement("node"); !el.isNull();
         el = el.nextSiblingElement("node")) {
        if (el.attribute("key") == key) return el;
    }
    return QDomElement();
}

inline double doubleValue(const QDomElement &parent, const QString &key, double fallback = 0.0)
{
    const QDomElement el = findKey(parent, key);
    return el.isNull() ? fallback : el.attribute("value").toDouble();
}

/// Reads the descriptor written by KisAslReader::readFillLayer().
inline KisArtboardInfo fromAsl(const QDomDocument &doc)
{
    KisArtboardInfo info;
    if (doc.isNull()) return info;

    // <asl><node type="Descriptor"> ... </node></asl>
    const QDomElement desc = doc.documentElement().firstChildElement("node");
    if (desc.isNull()) return info;

    const QDomElement rect = findKey(desc, "artboardRect");
    if (!rect.isNull()) {
        const double top = doubleValue(rect, "Top ");
        const double left = doubleValue(rect, "Left");
        const double bottom = doubleValue(rect, "Btom");
        const double right = doubleValue(rect, "Rght");
        info.rect = QRect(QPoint(int(std::lround(left)), int(std::lround(top))),
                          QPoint(int(std::lround(right)) - 1, int(std::lround(bottom)) - 1));
    }

    const QDomElement preset = findKey(desc, "artboardPresetName");
    if (!preset.isNull()) info.presetName = preset.attribute("value");

    const QDomElement clr = findKey(desc, "Clr ");
    if (!clr.isNull()) {
        info.color = QColor::fromRgbF(qBound(0.0, doubleValue(clr, "Rd  ", 255) / 255.0, 1.0),
                                      qBound(0.0, doubleValue(clr, "Grn ", 255) / 255.0, 1.0),
                                      qBound(0.0, doubleValue(clr, "Bl  ", 255) / 255.0, 1.0));
    }

    const QDomElement bg = findKey(desc, "artboardBackgroundType");
    if (!bg.isNull()) {
        const int type = bg.attribute("value").toInt();
        if (type >= KisArtboardInfo::White && type <= KisArtboardInfo::Other) {
            info.backgroundType = KisArtboardInfo::BackgroundType(type);
        }
    }

    return info;
}

inline QDomDocument toAsl(const KisArtboardInfo &info)
{
    KisAslXmlWriter w;
    w.enterDescriptor("", "", "artboard");
    w.writeFloatRect("artboardRect", QRectF(info.rect));
    w.enterList("guideIndeces");
    w.leaveList();
    w.writeText("artboardPresetName", info.presetName);
    w.enterDescriptor("Clr ", "", "RGBC");
    w.writeDouble("Rd  ", info.color.redF() * 255.0);
    w.writeDouble("Grn ", info.color.greenF() * 255.0);
    w.writeDouble("Bl  ", info.color.blueF() * 255.0);
    w.leaveDescriptor();
    w.writeInteger("artboardBackgroundType", int(info.backgroundType));
    w.leaveDescriptor();
    return w.document();
}

} // namespace PsdArtboard

#endif // PSD_ARTBOARD_H
