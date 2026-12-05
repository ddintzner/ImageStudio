/*
 * SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

#include "KoPathAnchorTool.h"
#include "KoDocumentPathHook.h"

#include <QAction>
#include <QMetaObject>

#include <KoIcon.h>
#include <klocalizedstring.h>

#include "KoParameterShape.h"
#include "KoPathPoint.h"
#include "KoPathShape.h"
#include "KoPathSegment.h"
#include "KoPointerEvent.h"

namespace
{
QString toolIdFor(KoPathAnchorTool::Mode mode)
{
    switch (mode) {
    case KoPathAnchorTool::AddAnchor:
        return QStringLiteral("PathAddAnchorTool");
    case KoPathAnchorTool::DeleteAnchor:
        return QStringLiteral("PathDeleteAnchorTool");
    case KoPathAnchorTool::ConvertPoint:
        break;
    }
    return QStringLiteral("PathConvertPointTool");
}

bool isEditablePath(KoPathShape *shape)
{
    KoParameterShape *parameterShape = dynamic_cast<KoParameterShape *>(shape);
    return !(parameterShape && parameterShape->isParametricShape());
}
}

KoPathAnchorTool::KoPathAnchorTool(KoCanvasBase *canvas, Mode mode)
    : KoPathTool(canvas)
    , m_mode(mode)
{
}

KoPathPoint *KoPathAnchorTool::nodeAt(const QPointF &documentPoint, KoPathShape **shapeOut) const
{
    const QRectF grab = handleGrabRect(documentPoint);
    Q_FOREACH (KoPathShape *shape, m_pointSelection.selectedShapes()) {
        if (!isEditablePath(shape)) continue;
        const QRectF roi = shape->documentToShape(grab);
        Q_FOREACH (KoPathPoint *p, shape->pointsAt(roi, false)) {
            if (roi.contains(p->point())) {
                if (shapeOut) *shapeOut = shape;
                return p;
            }
        }
    }
    return nullptr;
}

bool KoPathAnchorTool::segmentAt(const QPointF &documentPoint) const
{
    const QRectF grab = handleGrabRect(documentPoint);
    Q_FOREACH (KoPathShape *shape, m_pointSelection.selectedShapes()) {
        if (!isEditablePath(shape)) continue;
        if (shape->segmentAtPoint(documentPoint, grab).isValid()) {
            return true;
        }
    }
    return false;
}

void KoPathAnchorTool::triggerForSinglePoint(KoPathShape *shape, KoPathPoint *point, const QString &actionName)
{
    Q_UNUSED(shape);
    m_pointSelection.clear();
    m_pointSelection.add(point, true);
    // the shape tool enables its actions from the point selection
    QMetaObject::invokeMethod(this, "updateActions", Qt::DirectConnection);
    if (QAction *a = action(actionName)) {
        a->trigger();
    }
}

void KoPathAnchorTool::updateHoverCursor(const QPointF &documentPoint)
{
    switch (m_mode) {
    case AddAnchor:
        if (!nodeAt(documentPoint, nullptr) && segmentAt(documentPoint)) {
            Q_EMIT statusTextChanged(i18n("Click to add an anchor point."));
        }
        break;
    case DeleteAnchor:
        if (nodeAt(documentPoint, nullptr)) {
            Q_EMIT statusTextChanged(i18n("Click to delete the anchor point."));
        }
        break;
    case ConvertPoint:
        if (nodeAt(documentPoint, nullptr)) {
            Q_EMIT statusTextChanged(i18n("Click to switch the point between corner and smooth."));
        }
        break;
    }
}

namespace {
KoDocumentPathHook::Mode hookMode(KoPathAnchorTool::Mode mode)
{
    switch (mode) {
    case KoPathAnchorTool::AddAnchor: return KoDocumentPathHook::AddAnchorMode;
    case KoPathAnchorTool::DeleteAnchor: return KoDocumentPathHook::DeleteAnchorMode;
    case KoPathAnchorTool::ConvertPoint: break;
    }
    return KoDocumentPathHook::ConvertPointMode;
}
}

void KoPathAnchorTool::mousePressEvent(KoPointerEvent *event)
{
    // ImageStudio: with a path selected in the Paths panel, edit that path
    if (KoDocumentPathHook *hook = KoDocumentPathHook::instance()) {
        if (hook->isActive(canvas())) {
            hook->mousePress(canvas(), hookMode(m_mode), event);
            return;
        }
    }
    m_swallowRelease = false;

    if (event->button() == Qt::LeftButton) {
        KoPathShape *shape = nullptr;
        KoPathPoint *node = nodeAt(event->point, &shape);

        switch (m_mode) {
        case AddAnchor:
            if (!node && segmentAt(event->point)) {
                // let the shape tool find the segment under the pointer, then
                // use its double-click insertion; the new point is selected
                // and the press below starts dragging it
                KoPathTool::mouseMoveEvent(event);
                KoPathTool::mouseDoubleClickEvent(event);
                KoPathTool::mousePressEvent(event);
                return;
            }
            break;
        case DeleteAnchor:
            if (node) {
                triggerForSinglePoint(shape, node, QStringLiteral("pathpoint-remove"));
                m_swallowRelease = true;
                event->accept();
                return;
            }
            break;
        case ConvertPoint:
            if (node) {
                const bool hasHandles = node->activeControlPoint1() || node->activeControlPoint2();
                triggerForSinglePoint(shape, node, hasHandles ? QStringLiteral("pathpoint-line")
                                                              : QStringLiteral("pathpoint-curve"));
                m_swallowRelease = true;
                event->accept();
                return;
            }
            break;
        }
    }

    KoPathTool::mousePressEvent(event);
}

void KoPathAnchorTool::mouseMoveEvent(KoPointerEvent *event)
{
    if (KoDocumentPathHook *hook = KoDocumentPathHook::instance()) {
        if (hook->isActive(canvas())) {
            hook->mouseMove(canvas(), hookMode(m_mode), event);
            return;
        }
    }
    if (m_swallowRelease) {
        event->accept();
        return;
    }
    KoPathTool::mouseMoveEvent(event);
    if (event->buttons() == Qt::NoButton) {
        updateHoverCursor(event->point);
    }
}

void KoPathAnchorTool::mouseReleaseEvent(KoPointerEvent *event)
{
    if (KoDocumentPathHook *hook = KoDocumentPathHook::instance()) {
        if (hook->isActive(canvas())) {
            hook->mouseRelease(canvas(), hookMode(m_mode), event);
            return;
        }
    }
    if (m_swallowRelease) {
        m_swallowRelease = false;
        event->accept();
        // refresh the hover state now that the points changed
        KoPathTool::mouseMoveEvent(event);
        return;
    }
    KoPathTool::mouseReleaseEvent(event);
}

void KoPathAnchorTool::mouseDoubleClickEvent(KoPointerEvent *event)
{
    // a double click is two clicks for these tools, never a second insert
    event->accept();
}

KoPathAnchorToolFactory::KoPathAnchorToolFactory(KoPathAnchorTool::Mode mode)
    : KoPathToolFactory(toolIdFor(mode))
    , m_mode(mode)
{
    switch (mode) {
    case KoPathAnchorTool::AddAnchor:
        setToolTip(i18n("Add Anchor Point Tool"));
        setIconName(koIconNameCStr("tool_add_anchor"));
        setPriority(3);
        break;
    case KoPathAnchorTool::DeleteAnchor:
        setToolTip(i18n("Delete Anchor Point Tool"));
        setIconName(koIconNameCStr("tool_delete_anchor"));
        setPriority(4);
        break;
    case KoPathAnchorTool::ConvertPoint:
        setToolTip(i18n("Convert Point Tool"));
        setIconName(koIconNameCStr("tool_convert_anchor"));
        setPriority(5);
        break;
    }
}

KoToolBase *KoPathAnchorToolFactory::createTool(KoCanvasBase *canvas)
{
    return new KoPathAnchorTool(canvas, m_mode);
}
