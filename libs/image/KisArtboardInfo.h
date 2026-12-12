/*
 * SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_ARTBOARD_INFO_H
#define KIS_ARTBOARD_INFO_H

#include <QColor>
#include <QRect>
#include <QString>

/**
 * Artboard data carried by a group layer. A group with a valid
 * KisArtboardInfo is an artboard: it clips its children to \p rect and
 * paints \p background under them, like the artboards of the classic
 * desktop editor. Artboards only live directly under the root layer.
 *
 * The background type values match the PSD "artboardBackgroundType"
 * field: 1 white, 2 black, 3 transparent, 4 other (\p color).
 */
struct KisArtboardInfo
{
    enum BackgroundType {
        White = 1,
        Black = 2,
        Transparent = 3,
        Other = 4
    };

    QRect rect;
    BackgroundType backgroundType {White};
    QColor color {Qt::white};
    QString presetName;

    bool isValid() const { return !rect.isEmpty(); }

    /// The colour painted under the children, or an invalid colour
    /// for a transparent artboard.
    QColor backgroundColor() const {
        switch (backgroundType) {
        case White: return QColor(Qt::white);
        case Black: return QColor(Qt::black);
        case Transparent: return QColor();
        case Other: return color;
        }
        return QColor(Qt::white);
    }

    bool operator==(const KisArtboardInfo &rhs) const {
        return rect == rhs.rect && backgroundType == rhs.backgroundType &&
            color == rhs.color && presetName == rhs.presetName;
    }
    bool operator!=(const KisArtboardInfo &rhs) const { return !(*this == rhs); }
};

#endif // KIS_ARTBOARD_INFO_H
