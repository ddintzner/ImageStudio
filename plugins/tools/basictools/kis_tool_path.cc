/*
 *  SPDX-FileCopyrightText: 2007 Sven Langkamp <sven.langkamp@gmail.com>
 *  SPDX-FileCopyrightText: 2010 Cyrille Berger <cberger@cberger.net>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "kis_tool_path.h"
#include <KoPathShape.h>
#include <KoCanvasBase.h>
#include <kis_cursor.h>
#include <KisViewManager.h>
#include <canvas/kis_canvas2.h>
#include <kis_canvas_resource_provider.h>
#include <KisImagePaths.h>
#include <KoDocumentPathHook.h>
#include <kis_image.h>
#include <kundo2magicstring.h>
#include <klocalizedstring.h>
#include <KConfigGroup>
#include <KSharedConfig>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QWidget>

namespace {
KConfigGroup penToolConfig()
{
    return KSharedConfig::openConfig()->group(QStringLiteral("ImageStudioPenTool"));
}
}


KisToolPath::KisToolPath(KoCanvasBase * canvas)
    : DelegatedPathTool(canvas, Qt::ArrowCursor,
                        new __KisToolPathLocalTool(canvas, this))
{
    setIsOpacityPresetMode(true);
    m_toolMode = ToolMode(qBound(0, penToolConfig().readEntry("mode", int(PathMode)), 1));
    m_autoAddDelete = penToolConfig().readEntry("autoAddDelete", true);
    KisCanvas2 *kritaCanvas = dynamic_cast<KisCanvas2*>(canvas);

    connect(kritaCanvas->viewManager()->canvasResourceProvider(), SIGNAL(sigEffectiveCompositeOpChanged()), SLOT(resetCursorStyle()));

}

void KisToolPath::resetCursorStyle()
{
    if (isEraser() && (nodePaintAbility() == PAINT)) {
        useCursor(KisCursor::eraserCursor());
    } else {
        DelegatedPathTool::resetCursorStyle();
    }

    overrideCursorIfNotEditable();
}

void KisToolPath::requestStrokeEnd()
{
    localTool()->endPathWithoutLastPoint();
}

void KisToolPath::requestStrokeCancellation()
{
    // ImageStudio: Esc ends the path and keeps it (an open path still makes
    // a shape layer or a work path), like the classic editor
    localTool()->endPathWithoutLastPoint();
}

void KisToolPath::deactivate()
{
    if (localTool()->pathStarted()) {
        localTool()->endPathWithoutLastPoint();
    }
    DelegatedPathTool::deactivate();
}

KisPopupWidgetInterface* KisToolPath::popupWidget()
{
    return localTool()->pathStarted() ? nullptr : DelegatedPathTool::popupWidget();
}

void KisToolPath::mousePressEvent(KoPointerEvent *event)
{
    Q_UNUSED(event)
}

// Install an event filter to catch right-click events.
// The simplest way to accommodate the popup palette binding.
// This code is duplicated in kis_tool_select_path.cc
bool KisToolPath::eventFilter(QObject *obj, QEvent *event)
{
    Q_UNUSED(obj);
    if (!localTool()->pathStarted()) {
        return false;
    }
    if (event->type() == QEvent::MouseButtonPress ||
            event->type() == QEvent::MouseButtonDblClick) {
        QMouseEvent *mouseEvent = static_cast<QMouseEvent*>(event);
        if (mouseEvent->button() == Qt::RightButton) {
            localTool()->removeLastPoint();
            return true;
        }
    } else if (event->type() == QEvent::TabletPress) {
        QTabletEvent *tabletEvent = static_cast<QTabletEvent*>(event);
        if (tabletEvent->button() == Qt::RightButton) {
            localTool()->removeLastPoint();
            return true;
        }
    }
    return false;
}

void KisToolPath::beginAlternateAction(KoPointerEvent *event, AlternateAction action) {
    DelegatedPathTool::beginAlternateAction(event, action);
    if (!nodeEditable()) return;

    if (nodePaintAbility() == KisToolPath::MYPAINTBRUSH_UNPAINTABLE) {
        KisCanvas2 * kiscanvas = static_cast<KisCanvas2*>(canvas());
        QString message = i18n("The MyPaint Brush Engine is not available for this colorspace");
        kiscanvas->viewManager()->showFloatingMessage(message, koIcon("object-locked"));
        event->ignore();
        return;
    }
}

void KisToolPath::beginPrimaryAction(KoPointerEvent* event)
{
    m_autoMode = -1;
    // ImageStudio: like the classic editor's Auto Add/Delete, clicking a
    // segment of the selected path adds a point there and clicking one of
    // its points removes it
    if (m_toolMode == PathMode && m_autoAddDelete && !localTool()->pathStarted()) {
        if (KoDocumentPathHook *hook = KoDocumentPathHook::instance()) {
            if (hook->isActive(canvas())) {
                m_autoMode = hook->penAutoMode(canvas(), event);
                if (m_autoMode >= 0) {
                    hook->mousePress(canvas(), KoDocumentPathHook::Mode(m_autoMode), event);
                    return;
                }
            }
        }
    }
    // ImageStudio: Ctrl+click away ends the path and keeps it, open or
    // closed, like the classic editor
    if (localTool()->pathStarted() && (event->modifiers() & Qt::ControlModifier)) {
        localTool()->endPathWithoutLastPoint();
        return;
    }
    // a path belongs to the document and Shape mode makes a new layer, so
    // either can be drawn over any layer
    DelegatedPathTool::mousePressEvent(event);
}

void KisToolPath::continuePrimaryAction(KoPointerEvent *event)
{
    if (m_autoMode >= 0) {
        if (KoDocumentPathHook *hook = KoDocumentPathHook::instance()) {
            hook->mouseMove(canvas(), KoDocumentPathHook::Mode(m_autoMode), event);
        }
        return;
    }
    mouseMoveEvent(event);
}

void KisToolPath::endPrimaryAction(KoPointerEvent *event)
{
    if (m_autoMode >= 0) {
        if (KoDocumentPathHook *hook = KoDocumentPathHook::instance()) {
            hook->mouseRelease(canvas(), KoDocumentPathHook::Mode(m_autoMode), event);
        }
        m_autoMode = -1;
        return;
    }
    mouseReleaseEvent(event);
}

void KisToolPath::beginPrimaryDoubleClickAction(KoPointerEvent *event)
{
    DelegatedPathTool::mouseDoubleClickEvent(event);
}

QList<QPointer<QWidget> > KisToolPath::createOptionWidgets()
{
    QList<QPointer<QWidget> > widgets = DelegatedPathTool::createOptionWidgets();

    // ImageStudio: the classic editor's "Pick tool mode" choice
    QWidget *modeWidget = new QWidget();
    modeWidget->setObjectName(QStringLiteral("imagestudioPenToolMode"));
    modeWidget->setWindowTitle(i18n("Tool Mode"));
    QHBoxLayout *l = new QHBoxLayout(modeWidget);
    l->setContentsMargins(0, 0, 0, 0);
    l->addWidget(new QLabel(i18n("Mode:"), modeWidget));
    QComboBox *combo = new QComboBox(modeWidget);
    combo->addItem(i18n("Shape"), int(ShapeMode));
    combo->addItem(i18n("Path"), int(PathMode));
    combo->setToolTip(i18n("Shape makes a new shape layer; Path draws a path in the Paths panel"));
    combo->setCurrentIndex(combo->findData(int(m_toolMode)));
    m_modeCombo = combo;
    connect(combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, combo](int i) {
        m_toolMode = ToolMode(combo->itemData(i).toInt());
        penToolConfig().writeEntry("mode", int(m_toolMode));
    });
    l->addWidget(combo, 1);
    widgets.prepend(modeWidget);

    return widgets;
}

QVariant KisToolPath::barOption(const QString &key) const
{
    if (key == "toolMode") return int(m_toolMode);
    if (key == "autoAddDelete") return m_autoAddDelete;
    return QVariant();
}

void KisToolPath::setBarOption(const QString &key, const QVariant &value)
{
    if (key == "toolMode") {
        const ToolMode mode = ToolMode(qBound(0, value.toInt(), 1));
        if (m_modeCombo) {
            m_modeCombo->setCurrentIndex(m_modeCombo->findData(int(mode)));
        } else {
            m_toolMode = mode;
            penToolConfig().writeEntry("mode", int(m_toolMode));
        }
    } else if (key == "autoAddDelete") {
        m_autoAddDelete = value.toBool();
        penToolConfig().writeEntry("autoAddDelete", m_autoAddDelete);
    }
}


__KisToolPathLocalTool::__KisToolPathLocalTool(KoCanvasBase * canvas, KisToolPath* parentTool)
    : KoCreatePathTool(canvas)
    , m_parentTool(parentTool) {
    setIsOpacityPresetMode(true);
}

void __KisToolPathLocalTool::paintPath(KoPathShape &pathShape, QPainter &painter, const KoViewConverter &converter)
{
    Q_UNUSED(converter);

    QTransform matrix;
    matrix.scale(m_parentTool->image()->xRes(), m_parentTool->image()->yRes());
    matrix.translate(pathShape.position().x(), pathShape.position().y());
    m_parentTool->paintToolOutline(&painter, m_parentTool->pixelToView(matrix.map(pathShape.outline())));
}

void __KisToolPathLocalTool::addPathShape(KoPathShape* pathShape)
{
    // a single click is no path yet
    if (!pathShape || pathShape->pointCount() < 2) {
        delete pathShape;
        return;
    }
    if (m_parentTool->toolMode() == KisToolPath::PathMode) {
        m_parentTool->addToImagePaths(pathShape);
        return;
    }
    // Shape mode: each new shape gets its own shape layer, like the classic
    // editor; continuing a selected open path still extends that path
    if (!KoCreatePathTool::tryMergeInPathShape(pathShape)) {
        pathShape->normalize();
        m_parentTool->addShape(pathShape, true);
    }
}

void KisToolPath::addToImagePaths(KoPathShape *pathShape)
{
    KisImageSP image = this->image();
    if (!image || !pathShape) {
        delete pathShape;
        return;
    }

    QTransform matrix;
    matrix.scale(image->xRes(), image->yRes());
    matrix.translate(pathShape->position().x(), pathShape->position().y());
    const QPainterPath drawn = matrix.map(pathShape->outline());
    delete pathShape;
    if (drawn.isEmpty()) return;

    KisImagePathsNotifier *notifier = KisImagePathsNotifier::instance();
    QList<KisImagePath> paths = KisImagePaths::paths(image);
    const QString active = notifier->activePath(image.data());

    int target = -1;
    for (int i = 0; i < paths.size(); ++i) {
        if (!active.isEmpty() && paths[i].name == active) { target = i; break; }
    }

    if (target >= 0) {
        // the selected path grows by a new subpath
        paths[target].path.addPath(drawn);
    } else {
        // nothing selected: the drawing replaces the Work Path
        for (int i = paths.size() - 1; i >= 0; --i) {
            if (paths[i].isWorkPath) paths.removeAt(i);
        }
        KisImagePath work;
        work.isWorkPath = true;
        work.name = i18n("Work Path");
        work.path = drawn;
        paths.prepend(work);
        target = 0;
    }

    notifier->setActivePath(image.data(), paths[target].name);
    KisImagePaths::setPaths(image, paths, kundo2_i18n("Add Path"));
}
