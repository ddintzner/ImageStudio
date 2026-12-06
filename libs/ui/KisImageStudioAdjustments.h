/*
 * ImageStudio: the Photoshop-style adjustment list, shared by the Layers
 * panel, the Layer menu, the Adjustments panel and Properties.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_IMAGESTUDIO_ADJUSTMENTS_H
#define KIS_IMAGESTUDIO_ADJUSTMENTS_H

#include <QList>
#include <QString>
#include <QByteArray>
#include <QIcon>
#include <QColor>
#include "kritaui_export.h"

class QMainWindow;
#include <kis_types.h>

namespace KisImageStudioAdjustments {

struct Entry {
    QString filterId;   ///< filter registry id
    QString iconName;   ///< icon key in the panels' icon set (a-*)
    QString title;      ///< translated Photoshop-style title, e.g. "Curves"
    int group;          ///< menu group: 0..3, separators between groups
};

/// All 16 adjustments in Photoshop's order
KRITAUI_EXPORT QList<Entry> entries();

/// "Curves" for "perchannel"; falls back to the filter's own name
KRITAUI_EXPORT QString title(const QString &filterId);

/// Photoshop numbering: "Curves 1", "Curves 2", counted per name
KRITAUI_EXPORT QString nextLayerName(KisImageSP image, const QString &baseName);

/// icon key, e.g. "a-cur"; empty when unknown
KRITAUI_EXPORT QString iconName(const QString &filterId);

/// SVG source of an adjustment icon ("a-cur"), with CURRENT and BACKGROUND
/// color placeholders; empty when unknown
KRITAUI_EXPORT QByteArray iconSvg(const QString &iconName);

/// the adjustment's icon drawn in the given color, for a filter id
KRITAUI_EXPORT QIcon icon(const QString &filterId, const QColor &fg, const QColor &bg);

/// Opens a panel if it is closed and brings it to the front of its tab
/// group, like Photoshop does with Properties when an adjustment is added.
/// QDockWidget::raise() alone doesn't always switch tabs, so the tab is
/// also selected directly, now and once more after pending events.
KRITAUI_EXPORT void showPanel(QMainWindow *mainWindow, const QString &objectName);

}

#endif
