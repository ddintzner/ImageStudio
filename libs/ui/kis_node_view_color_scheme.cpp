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
#include <klocalizedstring.h>
Q_GLOBAL_STATIC(KisNodeViewColorScheme, s_instance)

struct KisNodeViewColorScheme::Private
{
    Private() {
        if (colorLabels.isEmpty()) {
            // ImageStudio: the classic editor's layer colors. The index is
            // the label id stored in .kra files (Krita's ids 0-8 kept, the
            // four newer colors appended); the values are the swatches the
            // Color menus show. Brown (5) has no classic counterpart and is
            // only kept so older files still show it.
            colorLabels << Qt::transparent;          // 0  No Color
            colorLabels << QColor(0x89, 0xbd, 0xf8); // 1  Blue
            colorLabels << QColor(0x94, 0xdf, 0x7d); // 2  Green
            colorLabels << QColor(0xe3, 0xdb, 0x5d); // 3  Yellow
            colorLabels << QColor(0xfa, 0xa8, 0x55); // 4  Orange
            colorLabels << QColor(0xb1, 0x66, 0x3f); // 5  Brown (legacy)
            colorLabels << QColor(0xff, 0x75, 0x6e); // 6  Red
            colorLabels << QColor(0xa3, 0x8d, 0xdd); // 7  Violet
            colorLabels << QColor(0xac, 0xac, 0xac); // 8  Gray
            colorLabels << QColor(0x1b, 0x95, 0x9a); // 9  Seafoam
            colorLabels << QColor(0x67, 0x67, 0xec); // 10 Indigo
            colorLabels << QColor(0xd8, 0x37, 0x90); // 11 Magenta
            colorLabels << QColor(0xc0, 0x38, 0xcc); // 12 Fuchsia

            // the muted shade the Layers panel paints behind a colored
            // layer's eye (dark theme); Orange is measured from the classic
            // editor, the rest follow the same rule
            rowColors << Qt::transparent;
            rowColors << QColor(0x3d, 0x72, 0xa5); // Blue
            rowColors << QColor(0x4a, 0x93, 0x2c); // Green
            rowColors << QColor(0x9c, 0x93, 0x0e); // Yellow
            rowColors << QColor(0xa5, 0x62, 0x0a); // Orange (measured)
            rowColors << QColor(0x7a, 0x45, 0x29); // Brown (legacy)
            rowColors << QColor(0xa5, 0x2c, 0x25); // Red
            rowColors << QColor(0x6a, 0x4e, 0xa5); // Violet
            rowColors << QColor(0x6e, 0x6e, 0x6e); // Gray
            rowColors << QColor(0x0b, 0x8a, 0x8f); // Seafoam
            rowColors << QColor(0x3c, 0x3c, 0xb4); // Indigo
            rowColors << QColor(0x9c, 0x1c, 0x63); // Magenta
            rowColors << QColor(0x8d, 0x1f, 0x99); // Fuchsia
        }
    }

    static QVector<QColor> colorLabels;
    static QVector<QColor> rowColors;
};

QVector<QColor> KisNodeViewColorScheme::Private::colorLabels;
QVector<QColor> KisNodeViewColorScheme::Private::rowColors;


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

QColor KisNodeViewColorScheme::rowColorFromLabelIndex(int index) const
{
    if (index <= 0 || index >= m_d->rowColors.size()) return Qt::transparent;
    return m_d->rowColors[index];
}

QVector<QPair<QString, int>> KisNodeViewColorScheme::classicColorLabels(bool noneAsNone)
{
    // the classic editor's Color menu order; the numbers are label ids
    return {
        {noneAsNone ? i18nc("color label", "None") : i18nc("color label", "No Color"), NoColorLabel},
        {i18nc("color label", "Red"), RedLabel},
        {i18nc("color label", "Orange"), OrangeLabel},
        {i18nc("color label", "Yellow"), YellowLabel},
        {i18nc("color label", "Green"), GreenLabel},
        {i18nc("color label", "Seafoam"), SeafoamLabel},
        {i18nc("color label", "Blue"), BlueLabel},
        {i18nc("color label", "Indigo"), IndigoLabel},
        {i18nc("color label", "Magenta"), MagentaLabel},
        {i18nc("color label", "Fuchsia"), FuchsiaLabel},
        {i18nc("color label", "Violet"), VioletLabel},
        {i18nc("color label", "Gray"), GrayLabel},
    };
}
