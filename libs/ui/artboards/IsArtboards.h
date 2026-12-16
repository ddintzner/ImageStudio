/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef IS_ARTBOARDS_H
#define IS_ARTBOARDS_H

#include <QColor>
#include <QList>
#include <QRect>
#include <QString>

#include <kritaui_export.h>
#include <kis_types.h>
#include <KisArtboardInfo.h>
#include <KisFrameInfo.h>

class KisViewManager;

/**
 * ImageStudio: artboards and frames, shared by the Artboard and Frame
 * tools, the Layer menu, the Layers and Properties panels and the canvas.
 * Artboards and frames are group layers carrying KisArtboardInfo /
 * KisFrameInfo (see KisGroupLayer). Every edit here is one undo step.
 */
namespace IsArtboards
{
struct Preset {
    QString name;   ///< shown in the Size lists, e.g. "Mobile 750 × 1334"
    int width;
    int height;
};

/// The artboard size presets; entry 0 is "Custom" (0 × 0)
KRITAUI_EXPORT const QList<Preset> &presets();
/// Index in presets() of the preset with this size, or 0 (Custom)
KRITAUI_EXPORT int presetIndex(const QSize &size);

/// Artboards of @p image, top of the Layers panel first
KRITAUI_EXPORT QList<KisGroupLayerSP> artboards(KisImageSP image);
KRITAUI_EXPORT bool hasArtboards(KisImageSP image);
/// The topmost artboard under @p imagePoint, or null
KRITAUI_EXPORT KisGroupLayerSP artboardAt(KisImageSP image, const QPointF &imagePoint);
/// @p node itself or the artboard it sits in, or null
KRITAUI_EXPORT KisGroupLayerSP artboardOf(KisNodeSP node);
KRITAUI_EXPORT KisGroupLayerSP asArtboard(KisNodeSP node);
KRITAUI_EXPORT KisGroupLayerSP asFrame(KisNodeSP node);
/// @p node itself or the frame it sits in, or null
KRITAUI_EXPORT KisGroupLayerSP frameOf(KisNodeSP node);
/// Frames of @p image, at any depth
KRITAUI_EXPORT QList<KisGroupLayerSP> frames(KisImageSP image);

KRITAUI_EXPORT QString nextArtboardName(KisImageSP image);
KRITAUI_EXPORT QString nextFrameName(KisImageSP image);

/// Gap the canvas keeps around artboards when it grows to fit them
KRITAUI_EXPORT int canvasMargin();
/// Auto-size Canvas (the Artboard Tool's gear menu), on by default
KRITAUI_EXPORT bool autoSizeCanvas();
KRITAUI_EXPORT void setAutoSizeCanvas(bool on);
KRITAUI_EXPORT bool autoNestLayers();
KRITAUI_EXPORT void setAutoNestLayers(bool on);
KRITAUI_EXPORT KisArtboardInfo::BackgroundType newArtboardBackground();
KRITAUI_EXPORT void setNewArtboardBackground(KisArtboardInfo::BackgroundType type);

/// Preferences > Interface, Artboards: the matte around artboards
/// ("interface" = the canvas colour, "black", "default", "custom")
KRITAUI_EXPORT QStringList matteChoices();
KRITAUI_EXPORT QString matteChoice();
KRITAUI_EXPORT void setMatteChoice(const QString &choice);
KRITAUI_EXPORT QColor matteCustomColor();
KRITAUI_EXPORT void setMatteCustomColor(const QColor &color);
KRITAUI_EXPORT QColor matteColor();
/// Border: Line (true) or None
KRITAUI_EXPORT bool showBorders();
KRITAUI_EXPORT void setShowBorders(bool on);

/// Grows the canvas so that @p rect (plus the margin) fits. Returns how far
/// existing content moved (the canvas grew up or left), so callers can
/// shift @p rect by it.
KRITAUI_EXPORT QPoint ensureCanvasFits(KisImageSP image, const QRect &rect);

/**
 * New artboard at @p rect, on top of the layer stack (or above the
 * artboard @p above). @p contents are moved into it, keeping their place
 * on the canvas. Returns the new artboard; it is added asynchronously.
 */
KRITAUI_EXPORT KisGroupLayerSP createArtboard(KisViewManager *view, const QRect &rect, const QString &name,
                                              const KisNodeList &contents = KisNodeList(),
                                              const QString &presetName = QString());
/// Turns a top-level group into an artboard at @p rect named @p name
KRITAUI_EXPORT void convertGroupToArtboard(KisViewManager *view, KisGroupLayerSP group, const QRect &rect,
                                           const QString &name, const QString &presetName = QString());
/// New rect / background / preset for @p artboard; contents stay put
KRITAUI_EXPORT void changeArtboard(KisViewManager *view, KisGroupLayerSP artboard, const KisArtboardInfo &info);
/// Moves @p artboard and its layers by @p delta (one undo step)
KRITAUI_EXPORT void moveArtboard(KisViewManager *view, KisGroupLayerSP artboard, const QPoint &delta);
/// Copy of @p artboard (with or without its layers) moved by @p offset
KRITAUI_EXPORT KisGroupLayerSP duplicateArtboard(KisViewManager *view, KisGroupLayerSP artboard,
                                                 const QPoint &offset, bool withContents);

/// New frame at @p rect inside @p parent; @p content (may be null) goes in it
KRITAUI_EXPORT KisGroupLayerSP createFrame(KisViewManager *view, const QRect &rect, KisFrameInfo::Shape shape,
                                           const QString &name, KisNodeSP content, KisNodeSP parent,
                                           KisNodeSP above);
KRITAUI_EXPORT void changeFrame(KisViewManager *view, KisGroupLayerSP frame, const KisFrameInfo &info);
}

#endif
