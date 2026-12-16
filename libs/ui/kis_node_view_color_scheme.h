/*
 *  SPDX-FileCopyrightText: 2015 Dmitry Kazakov <dimula73@gmail.com>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef __KIS_NODE_VIEW_COLOR_SCHEME_H
#define __KIS_NODE_VIEW_COLOR_SCHEME_H

#include <QScopedPointer>
#include <QColor>
#include <QPair>
#include <QString>
#include <QSize>

#include "kritaui_export.h"

class QTreeView;
class QStyleOptionViewItem;
class QRect;

class KRITAUI_EXPORT KisNodeViewColorScheme
{
public:
    KisNodeViewColorScheme();
    ~KisNodeViewColorScheme();

    static KisNodeViewColorScheme* instance();

    QColor gridColor(const QStyleOptionViewItem &option, QTreeView *view) const;

    int visibilitySize() const;
    int visibilityMargin() const;

    int thumbnailSize() const;
    int thumbnailWidth() const;
    /// ImageStudio: the document's width / height, which sets thumbnailWidth()
    static void setThumbnailAspectRatio(qreal aspectRatio);
    static qreal thumbnailAspectRatio();
    /// ImageStudio: re-read the thumbnail size and "No Thumbnails" settings,
    /// which are kept in memory (call after writing either of them)
    static void reloadThumbnailSettings();
    /// ImageStudio: the thumbnail box for a document of \p imageSize at row
    /// thumbnail height \p height, sized the way Layers sizes its thumbnails
    /// (square up to four times as wide as tall, at most 100px wide). The
    /// Channels and Paths panels use it so their thumbnails match Layers.
    static QSize thumbnailBoxFor(const QSize &imageSize, int height);
    int thumbnailMargin() const;

    int decorationSize() const;
    int decorationMargin() const;

    int textMargin() const;

    int iconSize() const;
    int iconMargin() const;

    int border() const;

    int rowHeight() const;
    int visibilityColumnWidth() const;
    int indentation() const;
    int selectedButtonColumnWidth() const;

    QRect relVisibilityRect() const;
    QRect relThumbnailRect() const;
    QRect relDecorationRect() const;
    QRect relExpandButtonRect() const;

    QColor colorFromLabelIndex(int index) const;
    QVector<QColor> allColorLabels() const;

    // ImageStudio: label ids stored in .kra files (Krita's 0-8 + four more)
    enum ColorLabel {
        NoColorLabel = 0, BlueLabel = 1, GreenLabel = 2, YellowLabel = 3, OrangeLabel = 4,
        BrownLabel = 5, RedLabel = 6, VioletLabel = 7, GrayLabel = 8,
        SeafoamLabel = 9, IndigoLabel = 10, MagentaLabel = 11, FuchsiaLabel = 12
    };
    // the muted shade painted behind a colored layer's eye in the Layers panel
    QColor rowColorFromLabelIndex(int index) const;
    // the classic Color menu: names in menu order with their label ids
    static QVector<QPair<QString, int>> classicColorLabels(bool noneAsNone = false);

private:
    struct Private;
    const QScopedPointer<Private> m_d;
};

#endif /* __KIS_NODE_VIEW_COLOR_SCHEME_H */
