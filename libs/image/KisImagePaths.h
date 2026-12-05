/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_IMAGE_PATHS_H
#define KIS_IMAGE_PATHS_H

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QPair>
#include <QPointF>
#include <QRectF>
#include <QSet>
#include <QObject>
#include <QPainterPath>
#include <QSize>
#include <QString>

#include <kundo2magicstring.h>

#include "kis_types.h"
#include "kritaimage_export.h"

/**
 * Document-level paths, like the classic desktop editor's Paths panel: an
 * optional Work Path plus named saved paths. They belong to the image, not
 * to any layer.
 *
 * Each path is kept as an image annotation whose data is the PSD path
 * resource format (26-byte path records), so .kra saves it with the other
 * annotations and PSD import/export maps it to path resource blocks
 * (0x0401 for the Work Path, 2000+ for saved paths) without conversion.
 */
struct KRITAIMAGE_EXPORT KisImagePath {
    QString name;
    QPainterPath path;      ///< in image pixel coordinates
    bool isWorkPath {false};
    /// Paint symmetry kept with this path ("kind=Radial;segments=5;..."),
    /// empty for an ordinary path. Read by KisPaintSymmetry (libs/ui).
    QString symmetry;

    bool operator==(const KisImagePath &rhs) const {
        return name == rhs.name && path == rhs.path && isWorkPath == rhs.isWorkPath
            && symmetry == rhs.symmetry;
    }
};

/// Which symmetry path paints, like Photoshop's butterfly on one path
struct KRITAIMAGE_EXPORT KisImageSymmetryState {
    QString active;          ///< name of the path whose symmetry paints, "" for off
    QString last;            ///< the one before it, for Last Used Symmetry
    bool hidden {false};     ///< Hide Symmetry: still paints, guide not drawn

    bool operator==(const KisImageSymmetryState &rhs) const {
        return active == rhs.active && last == rhs.last && hidden == rhs.hidden;
    }
    bool operator!=(const KisImageSymmetryState &rhs) const { return !(*this == rhs); }
};

/// One anchor point of a path with its two direction points (equal to the
/// anchor when the point has no direction line on that side)
struct KRITAIMAGE_EXPORT KisImagePathKnot {
    QPointF in, anchor, out;
    bool operator==(const KisImagePathKnot &rhs) const {
        return in == rhs.in && anchor == rhs.anchor && out == rhs.out;
    }
};

/// One path component (subpath): its anchor points in order
struct KRITAIMAGE_EXPORT KisImagePathComponent {
    QList<KisImagePathKnot> knots;
    bool closed {false};
    bool operator==(const KisImagePathComponent &rhs) const {
        return knots == rhs.knots && closed == rhs.closed;
    }
};

/// Which parts of the active path the path selection tools have selected
struct KRITAIMAGE_EXPORT KisImagePathSelection {
    QSet<int> components;               ///< components showing their anchor points
    QSet<QPair<int, int>> knots;        ///< (component, knot) anchors drawn solid
    bool isEmpty() const { return components.isEmpty() && knots.isEmpty(); }
    bool operator==(const KisImagePathSelection &rhs) const {
        return components == rhs.components && knots == rhs.knots;
    }
    bool operator!=(const KisImagePathSelection &rhs) const { return !(*this == rhs); }
};

namespace KisImagePaths {

/// The components of @p path as anchor points with direction points
KRITAIMAGE_EXPORT QList<KisImagePathComponent> components(const QPainterPath &path);

/// The path made of @p components
KRITAIMAGE_EXPORT QPainterPath fromComponents(const QList<KisImagePathComponent> &components);

/// Annotation type prefix; the Work Path uses "<prefix>work", saved paths "<prefix><n>"
KRITAIMAGE_EXPORT extern const QString annotationPrefix;

/// The Work Path first (if any), then the saved paths in order
KRITAIMAGE_EXPORT QList<KisImagePath> paths(KisImageSP image);

/// Replaces all paths. With @p undoText set, the change goes on the undo stack.
KRITAIMAGE_EXPORT void setPaths(KisImageSP image, const QList<KisImagePath> &paths,
                                const KUndo2MagicString &undoText);

/// Like setPaths, with the state to restore on undo given explicitly
KRITAIMAGE_EXPORT void setPaths(KisImageSP image, const QList<KisImagePath> &before,
                                const QList<KisImagePath> &paths, const KUndo2MagicString &undoText);

/// PSD path records for @p path, coordinates relative to @p imageSize
KRITAIMAGE_EXPORT QByteArray toPsdPathRecords(const QPainterPath &path, const QSize &imageSize);

/// The path described by PSD path records, in pixels of @p imageSize
KRITAIMAGE_EXPORT QPainterPath fromPsdPathRecords(const QByteArray &records, const QSize &imageSize);

/// A unique "Path N" name not used by @p existing
KRITAIMAGE_EXPORT QString nextPathName(const QList<KisImagePath> &existing);

/// "Radial Symmetry 1", "Radial Symmetry 2"... for @p base "Radial Symmetry"
KRITAIMAGE_EXPORT QString nextPathName(const QList<KisImagePath> &existing, const QString &base);

KRITAIMAGE_EXPORT KisImageSymmetryState symmetryState(KisImageSP image);

/// Change the paths and the active symmetry as one undo step (no undo with empty @p undoText)
KRITAIMAGE_EXPORT void setPathsAndSymmetry(KisImageSP image, const QList<KisImagePath> &paths,
                                           const KisImageSymmetryState &state,
                                           const KUndo2MagicString &undoText);

}

/// Tells panels that an image's paths changed (no image signal covers annotations)
class KRITAIMAGE_EXPORT KisImagePathsNotifier : public QObject
{
    Q_OBJECT
public:
    static KisImagePathsNotifier *instance();
    void notify(KisImage *image) { Q_EMIT pathsChanged(image); }

    /// The path the Paths panel has selected in @p image, by name ("" for none).
    /// The Pen tool adds to it; with none selected it replaces the Work Path.
    QString activePath(const KisImage *image) const { return m_active.value(image); }
    void setActivePath(const KisImage *image, const QString &name);

    /// The anchor points the Path Selection and Direct Selection tools selected
    KisImagePathSelection selection(const KisImage *image) const { return m_selection.value(image); }
    void setSelection(const KisImage *image, const KisImagePathSelection &selection);

    /// While a path selection tool drags, the active path as it will be when
    /// the drag ends; the canvas shows it instead of the stored path
    bool hasPreview(const KisImage *image) const { return m_preview.contains(image); }
    QPainterPath preview(const KisImage *image) const { return m_preview.value(image); }
    void setPreview(const KisImage *image, const QPainterPath &path);
    void clearPreview(const KisImage *image);

    /// The marquee a path selection tool is dragging, in image pixels (empty for none)
    QRectF marquee(const KisImage *image) const { return m_marquee.value(image); }
    void setMarquee(const KisImage *image, const QRectF &rect);

    /// Forget everything kept for @p image (it is closing)
    void forget(const KisImage *image);

    /// View > Show > Target Path (Ctrl+Shift+H): whether the selected
    /// path's outline is drawn on the canvas
    bool targetPathShown() const { return m_targetPathShown; }
    void setTargetPathShown(bool shown) { if (shown != m_targetPathShown) { m_targetPathShown = shown; Q_EMIT targetPathShownChanged(shown); } }

Q_SIGNALS:
    void targetPathShownChanged(bool shown);
    void pathsChanged(KisImage *image);
    /// The selection or preview changed: the canvas needs repainting
    void selectionChanged(KisImage *image);
    /// The active symmetry, its path, or Hide Symmetry changed
    void symmetryChanged(KisImage *image);
    /// Transform Symmetry started or ended on @p image (the options bar shows Commit/Cancel)
    void symmetryTransformChanged(KisImage *image, bool transforming);
    /// The options bar's Commit (true) or Cancel (false) was pressed
    void symmetryTransformEndRequested(KisImage *image, bool commit);

private:
    QHash<const KisImage *, QString> m_active;
    QHash<const KisImage *, KisImagePathSelection> m_selection;
    QHash<const KisImage *, QPainterPath> m_preview;
    QHash<const KisImage *, QRectF> m_marquee;
    bool m_targetPathShown {true};
};

#endif
