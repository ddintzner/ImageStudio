/*
 * SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

#ifndef KOPATHANCHORTOOL_H
#define KOPATHANCHORTOOL_H

#include "KoPathTool.h"
#include "KoPathToolFactory.h"

class KoPathPoint;
class KoPathShape;

/**
 * The anchor point tools of the Pen flyout: Add Anchor Point, Delete Anchor
 * Point and Convert Point. Each one is the shape editing tool with a click
 * that does one job:
 *
 *  - Add: a click on a segment of the selected path inserts a point there,
 *    and the new point can be dragged at once.
 *  - Delete: a click on a point removes it.
 *  - Convert: a click on a smooth point makes it a corner (its handles are
 *    removed); a click on a corner point gives it handles.
 *
 * Anywhere else the tool behaves like the shape editing tool, so paths can
 * still be picked, and points and handles dragged.
 */
class KoPathAnchorTool : public KoPathTool
{
    Q_OBJECT
public:
    enum Mode {
        AddAnchor,
        DeleteAnchor,
        ConvertPoint
    };

    KoPathAnchorTool(KoCanvasBase *canvas, Mode mode);

    void mousePressEvent(KoPointerEvent *event) override;
    void mouseMoveEvent(KoPointerEvent *event) override;
    void mouseReleaseEvent(KoPointerEvent *event) override;
    void mouseDoubleClickEvent(KoPointerEvent *event) override;

private:
    /// the node point of a selected path under @p documentPoint, or null
    KoPathPoint *nodeAt(const QPointF &documentPoint, KoPathShape **shape) const;
    bool segmentAt(const QPointF &documentPoint) const;
    void triggerForSinglePoint(KoPathShape *shape, KoPathPoint *point, const QString &actionName);
    void updateHoverCursor(const QPointF &documentPoint);

    Mode m_mode;
    bool m_swallowRelease {false};
};

class KoPathAnchorToolFactory : public KoPathToolFactory
{
public:
    explicit KoPathAnchorToolFactory(KoPathAnchorTool::Mode mode);

    KoToolBase *createTool(KoCanvasBase *canvas) override;

private:
    KoPathAnchorTool::Mode m_mode;
};

#endif
