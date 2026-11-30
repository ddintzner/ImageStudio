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

    bool operator==(const KisImagePath &rhs) const {
        return name == rhs.name && path == rhs.path && isWorkPath == rhs.isWorkPath;
    }
};

namespace KisImagePaths {

/// Annotation type prefix; the Work Path uses "<prefix>work", saved paths "<prefix><n>"
KRITAIMAGE_EXPORT extern const QString annotationPrefix;

/// The Work Path first (if any), then the saved paths in order
KRITAIMAGE_EXPORT QList<KisImagePath> paths(KisImageSP image);

/// Replaces all paths. With @p undoText set, the change goes on the undo stack.
KRITAIMAGE_EXPORT void setPaths(KisImageSP image, const QList<KisImagePath> &paths,
                                const KUndo2MagicString &undoText);

/// PSD path records for @p path, coordinates relative to @p imageSize
KRITAIMAGE_EXPORT QByteArray toPsdPathRecords(const QPainterPath &path, const QSize &imageSize);

/// The path described by PSD path records, in pixels of @p imageSize
KRITAIMAGE_EXPORT QPainterPath fromPsdPathRecords(const QByteArray &records, const QSize &imageSize);

/// A unique "Path N" name not used by @p existing
KRITAIMAGE_EXPORT QString nextPathName(const QList<KisImagePath> &existing);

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
    void setActivePath(const KisImage *image, const QString &name) { m_active.insert(image, name); }
Q_SIGNALS:
    void pathsChanged(KisImage *image);

private:
    QHash<const KisImage *, QString> m_active;
};

#endif
