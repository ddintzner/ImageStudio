/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef KIS_ABR_DESCRIPTOR_READER_H
#define KIS_ABR_DESCRIPTOR_READER_H

#include <QByteArray>
#include <QString>
#include <QVariant>
#include <QVariantMap>

#include "kritabrush_export.h"

/**
 * A small, bounds-checked reader for the "action descriptor" structure
 * that Photoshop uses in the `desc` and `phry` sections of .abr files
 * (format version 6 and newer).
 *
 * The descriptor tree is returned as plain Qt containers so that the
 * preset translator can be tested without the rest of Krita:
 *
 *  - Objc / GlbO   -> QVariantMap; the class id is stored under "_class"
 *                     and the (rarely used) display name under "_name"
 *  - VlLs          -> QVariantList
 *  - UntF          -> QVariantMap { "_unit": "#Prc", "_value": double }
 *  - doub          -> double
 *  - long          -> int
 *  - comp          -> qlonglong
 *  - bool          -> bool
 *  - TEXT          -> QString
 *  - enum          -> QString (the enum value, e.g. "Mltp")
 *  - type / GlbC   -> QString (the class id)
 *  - tdta / alis   -> QByteArray
 *  - UnFl          -> QVariantMap { "_unit", "_values": QVariantList }
 *  - obj           -> QVariantList of the reference items (as strings)
 */
namespace KisAbrDescriptor
{

/**
 * Parse a descriptor that starts with a 4-byte descriptor version
 * (always 16), exactly as found at the start of the `desc` section.
 *
 * @param data the raw bytes of the section
 * @param ok set to false if the data is truncated or malformed
 */
BRUSH_EXPORT QVariantMap readVersionedDescriptor(const QByteArray &data, bool *ok = nullptr);

/// numeric value of a UntF/doub/long entry (UntF gives its value as is)
BRUSH_EXPORT double number(const QVariantMap &map, const QString &key, double defaultValue = 0.0);

/// a percentage entry converted to a 0..1 fraction
BRUSH_EXPORT double fraction(const QVariantMap &map, const QString &key, double defaultValue = 0.0);

BRUSH_EXPORT bool boolean(const QVariantMap &map, const QString &key, bool defaultValue = false);
BRUSH_EXPORT QString string(const QVariantMap &map, const QString &key, const QString &defaultValue = QString());
BRUSH_EXPORT QVariantMap object(const QVariantMap &map, const QString &key);
BRUSH_EXPORT QVariantList list(const QVariantMap &map, const QString &key);

}

#endif // KIS_ABR_DESCRIPTOR_READER_H
