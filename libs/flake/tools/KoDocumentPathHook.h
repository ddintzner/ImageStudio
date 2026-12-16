/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: LGPL-2.0-or-later
 */
#ifndef KO_DOCUMENT_PATH_HOOK_H
#define KO_DOCUMENT_PATH_HOOK_H

#include "kritaflake_export.h"

class KoCanvasBase;
class KoPointerEvent;
class QKeyEvent;

/**
 * Lets the Path Selection, Direct Selection and anchor point tools edit the document's
 * paths (the ones in the Paths panel), which live in the image rather than
 * in a vector layer. The image library sets the instance; while it reports
 * a path as active for the canvas, both tools hand their input to it.
 */
class KRITAFLAKE_EXPORT KoDocumentPathHook
{
public:
    enum Mode {
        ComponentMode,  ///< Path Selection: whole path components
        DirectMode,     ///< Direct Selection: anchor points, direction points, segments
        AddAnchorMode,  ///< Add Anchor Point: click a segment to add a point
        DeleteAnchorMode, ///< Delete Anchor Point: click a point to remove it
        ConvertPointMode  ///< Convert Point: click a point to toggle corner/smooth, drag to pull out handles
    };

    virtual ~KoDocumentPathHook();

    /// True when a document path is selected in the Paths panel of @p canvas
    virtual bool isActive(KoCanvasBase *canvas) const = 0;

    virtual void mousePress(KoCanvasBase *canvas, Mode mode, KoPointerEvent *event) = 0;
    virtual void mouseMove(KoCanvasBase *canvas, Mode mode, KoPointerEvent *event) = 0;
    virtual void mouseRelease(KoCanvasBase *canvas, Mode mode, KoPointerEvent *event) = 0;
    /// Arrow keys nudge the selection, Escape cancels a drag. Returns true if handled.
    virtual bool keyPress(KoCanvasBase *canvas, Mode mode, QKeyEvent *event) = 0;
    /// Delete/Backspace. Returns true if something was deleted.
    virtual bool deleteSelection(KoCanvasBase *canvas, Mode mode) = 0;
    /// The Pen tool's automatic add/delete: AddAnchorMode over a segment of
    /// the active path, DeleteAnchorMode over one of its anchor points (not
    /// the end of an open component, where the Pen continues), else -1
    virtual int penAutoMode(KoCanvasBase *canvas, KoPointerEvent *event) const = 0;

    /// The tool was switched away from: drop any drag in progress
    virtual void deactivate(KoCanvasBase *canvas) = 0;

    static KoDocumentPathHook *instance();
    static void setInstance(KoDocumentPathHook *hook);
};

#endif
