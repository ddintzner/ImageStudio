/*
 * ImageStudio: shared helpers for the Info, Properties and Adjustments panels.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef IS_PANEL_COMMON_H
#define IS_PANEL_COMMON_H

#include <QIcon>
#include <QList>
#include <QRect>
#include <QString>

#include <kis_types.h>

class KisViewManager;
class QWidget;

namespace IsPanel {

/// One of the panel icons from the approved mockup, drawn in the
/// widget's text colour (greyed automatically for disabled buttons).
QIcon icon(const QString &name, const QWidget *forWidget = nullptr);

/// The icon for an adjustment filter id (levels, is_exposure...).
QString adjustmentIconName(const QString &filterId);

/// The 16 adjustments in Photoshop's panel order, grouped by row.
QList<QStringList> adjustmentRows();

/// The menu name of an adjustment, as shown in tooltips and menus.
QString adjustmentTitle(const QString &filterId);

/**
 * Adds an adjustment layer with the filter's default settings above the
 * active layer, selects it and brings the Properties panel forward,
 * like clicking an icon in Photoshop's Adjustments panel. No dialog.
 */
KisNodeSP addAdjustmentLayer(KisViewManager *view, const QString &filterId, bool useSelectionAsMask);

/// Raises a dock panel of the main window by its object name.
void raisePanel(KisViewManager *view, const QString &objectName);

/**
 * Scales and moves @p nodes in one undoable step so that their
 * combined bounds become @p newRect (pixels).
 */
void setNodesBounds(KisViewManager *view, const KisNodeList &nodes, const QRect &oldRect, const QRect &newRect);

/// Moves @p node by (dx, dy) pixels as one undoable step.
void translateNodes(KisViewManager *view, const KisNodeList &nodes, int dx, int dy, const QString &actionName);

/// Rotates @p nodes about the centre of their bounds.
void rotateNodes(KisViewManager *view, const KisNodeList &nodes, qreal degrees);

/// Bounds of the layers' pixels in image coordinates.
QRect nodesBounds(const KisNodeList &nodes);

} // namespace IsPanel

#endif
