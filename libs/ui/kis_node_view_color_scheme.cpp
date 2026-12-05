/*
 *  SPDX-FileCopyrightText: 2015 Dmitry Kazakov <dimula73@gmail.com>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "kis_node_view_color_scheme.h"

#include <cmath>

#include <QTreeView>
#include <QStyle>

#include <kis_painting_tweaks.h>
#include <QApplication>

#include <QGlobalStatic>
#include <kis_config.h>
Q_GLOBAL_STATIC(KisNodeViewColorScheme, s_instance)

struct KisNodeViewColorScheme::Private
{
    Private() {
        if (colorLabels.isEmpty()) {
            colorLabels << Qt::transparent;
            colorLabels << QColor(91,173,220);
            colorLabels << QColor(151,202,63);
            colorLabels << QColor(247,229,61);
            colorLabels << QColor(255,170,63);
            colorLabels << QColor(177,102,63);
            colorLabels << QColor(238,50,51);
            colorLabels << QColor(191,106,209);
            colorLabels << QColor(118,119,114);

            const QColor noLabelSetColor = qApp->palette().color(QPalette::Highlight);
            for (auto it = colorLabels.begin(); it != colorLabels.end(); ++it) {
                KisPaintingTweaks::dragColor(&(*it), noLabelSetColor, 0.35);
            }
        }
    }

    static QVector<QColor> colorLabels;
};

QVector<QColor> KisNodeViewColorScheme::Private::colorLabels;


KisNodeViewColorScheme::KisNodeViewColorScheme()
    : m_d(new Private)
{
}

KisNodeViewColorScheme::~KisNodeViewColorScheme()
{
}

KisNodeViewColorScheme* KisNodeViewColorScheme::instance()
{
    return s_instance;
}

QColor KisNodeViewColorScheme::gridColor(const QStyleOptionViewItem &option, QTreeView *view) const
{
    const int gridHint = view->style()->styleHint(QStyle::SH_Table_GridLineColor, &option, view);
    const QColor gridColor = static_cast<QRgb>(gridHint);
    return gridColor;
}

int KisNodeViewColorScheme::visibilitySize() const
{
    // ImageStudio: the eye column matches the classic editor's at 100% scale
    return 16;
}

int KisNodeViewColorScheme::visibilityMargin() const
{
    return 7;
}


// ImageStudio: thumbnailSize() and thumbnailWidth() are called many times
// per row on every Layers panel repaint and layout; each used to build a
// KisConfig and look the settings up, so they are kept here instead.
// LayerBox writes both settings and calls reloadThumbnailSettings().
static int s_thumbnailSizeSetting = -1;
static bool s_thumbnailsHiddenSetting = false;

static void ensureThumbnailSettings()
{
    if (s_thumbnailSizeSetting >= 0) return;
    KisConfig cfg(true);
    s_thumbnailsHiddenSetting = cfg.readEntry("ImageStudioLayerThumbnailsHidden", false);
    s_thumbnailSizeSetting = cfg.layerThumbnailSize(false);
}

void KisNodeViewColorScheme::reloadThumbnailSettings()
{
    s_thumbnailSizeSetting = -1;
    ensureThumbnailSettings();
}

int KisNodeViewColorScheme::thumbnailSize() const
{
    ensureThumbnailSettings();
    // ImageStudio: "No Thumbnails" (thumbnail right-click menu) keeps rows
    // at the height of their icons
    if (s_thumbnailsHiddenSetting) {
        return 16;
    }
    // ImageStudio: the classic editor's rows top out at about 57px, so older
    // saved sizes from Krita's 20-80 slider are clamped to the new range
    return qBound(16, s_thumbnailSizeSetting, 48);
}

int KisNodeViewColorScheme::thumbnailMargin() const
{
    return 4;
}

int KisNodeViewColorScheme::decorationSize() const
{
    return 12;
}

int KisNodeViewColorScheme::decorationMargin() const
{
    return 1;
}


int KisNodeViewColorScheme::textMargin() const
{
    return 2;
}


int KisNodeViewColorScheme::iconSize() const
{
    return 16;
}

int KisNodeViewColorScheme::iconMargin() const
{
    return 1;
}

int KisNodeViewColorScheme::border() const
{
    return 1;
}

int KisNodeViewColorScheme::rowHeight() const
{
    return border() + 2 * thumbnailMargin() + thumbnailSize();
}

int KisNodeViewColorScheme::visibilityColumnWidth() const
{
    return border() +
        2 * visibilityMargin() + visibilitySize() +
        border();
}

int KisNodeViewColorScheme::indentation() const
{
    KisConfig cfg(true);
    int percentage = cfg.layerTreeIndentation();
    // ImageStudio: a fixed step like the classic editor's, so a group's
    // layers start under the group's folder whatever the thumbnail size;
    // the default 50% gives 38px
    const int absoluteMax = 76;

    return qMax(8, percentage*absoluteMax/100);
}

int KisNodeViewColorScheme::selectedButtonColumnWidth() const
{
    return visibilityColumnWidth();
}

QRect KisNodeViewColorScheme::relVisibilityRect() const
{
    return QRect(0, 0,
                 visibilitySize() + 2 * visibilityMargin() + 2 * border(),
                 visibilitySize() + 2 * visibilityMargin() + 1 * border());
}

QRect KisNodeViewColorScheme::relThumbnailRect() const
{
    // ImageStudio: a landscape box like the classic editor's thumbnails
    return QRect(0, 0,
                 thumbnailWidth() + 2 * thumbnailMargin() + 2 * border(),
                 thumbnailSize() + 2 * thumbnailMargin() + 1 * border());
}

// ImageStudio: thumbnails take the document's shape, as in the classic
// editor, from square up to four times as wide as tall, and never wider
// than 100px (or the old 5:3 box for small sizes)
static qreal s_thumbnailAspectRatio = 5.0 / 3.0;

static int thumbnailWidthFor(int height, qreal aspectRatio)
{
    const int maxWidth = qMax(100, height * 5 / 3);
    return qMin(maxWidth, qRound(height * qBound(1.0, aspectRatio, 4.0)));
}

void KisNodeViewColorScheme::setThumbnailAspectRatio(qreal aspectRatio)
{
    if (aspectRatio > 0.0 && std::isfinite(aspectRatio)) {
        s_thumbnailAspectRatio = aspectRatio;
    }
}

qreal KisNodeViewColorScheme::thumbnailAspectRatio()
{
    return s_thumbnailAspectRatio;
}

int KisNodeViewColorScheme::thumbnailWidth() const
{
    ensureThumbnailSettings();
    if (s_thumbnailsHiddenSetting) {
        return 0;
    }
    const int height = thumbnailSize();
    return thumbnailWidthFor(height, s_thumbnailAspectRatio);
}

QSize KisNodeViewColorScheme::thumbnailBoxFor(const QSize &imageSize, int height)
{
    const qreal aspect = imageSize.isEmpty() ? 1.0 : qreal(imageSize.width()) / imageSize.height();
    return QSize(thumbnailWidthFor(height, aspect), height);
}

QRect KisNodeViewColorScheme::relDecorationRect() const
{
    return QRect(0, 0,
                 decorationSize() + 2 * decorationMargin() + 2 * border(),
                 decorationSize() + 2 * decorationMargin() + 1 * border());
}

QRect KisNodeViewColorScheme::relExpandButtonRect() const
{
    const int newY = rowHeight() - decorationMargin() - decorationSize();
    QRect rc = relDecorationRect();
    rc.moveTop(newY);
    return rc;
}

QColor KisNodeViewColorScheme::colorFromLabelIndex(int index) const
{
    /**
     * We should ensure that the index of the overflowing range
     * will never be zero again.
     */
    if (index >= m_d->colorLabels.size()) {
        index = 1 + index % (m_d->colorLabels.size() - 1);
    } else {
        index = index % m_d->colorLabels.size();
    }

    return m_d->colorLabels[index];
}

QVector<QColor> KisNodeViewColorScheme::allColorLabels() const
{
    return m_d->colorLabels;
}
