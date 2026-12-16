/*
 * SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_FRAME_INFO_H
#define KIS_FRAME_INFO_H

#include <QRect>

/**
 * Frame data carried by a group layer. A group with a valid KisFrameInfo
 * is a frame (the Frame Tool's placeholder for images): it clips its
 * content to a rectangle or an ellipse inside \p rect. The content is the
 * group's single child layer, fitted with a transform mask so the fit can
 * be changed without losing pixels. An empty frame has no children and
 * draws a placeholder on the canvas.
 */
struct KisFrameInfo
{
    enum Shape {
        Rectangle = 0,
        Ellipse = 1
    };

    QRect rect;
    Shape shape {Rectangle};

    bool isValid() const { return !rect.isEmpty(); }

    bool operator==(const KisFrameInfo &rhs) const {
        return rect == rhs.rect && shape == rhs.shape;
    }
    bool operator!=(const KisFrameInfo &rhs) const { return !(*this == rhs); }
};

#endif // KIS_FRAME_INFO_H
