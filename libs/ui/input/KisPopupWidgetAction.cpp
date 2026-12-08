/* This file is part of the KDE project
 * SPDX-FileCopyrightText: 2012 Arjen Hiemstra <ahiemstra@heimr.nl>
 * SPDX-FileCopyrightText: 2021 Emmet O 'Neill <emmetoneill.pdx@gmail.com>
 * SPDX-FileCopyrightText: 2021 Eoin O 'Neill <eoinoneill1991@gmail.com>
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "KisPopupWidgetAction.h"

#include <QCursor>
#include <QMenu>
#include <QTouchEvent>

#include <klocalizedstring.h>

#include <kis_favorite_resource_manager.h>
#include <kis_canvas2.h>
#include "kis_tool_proxy.h"
#include "kis_popup_palette.h"
#include "kis_input_manager.h"
#include <QTimer>
#include <QPointer>
#include <KoToolManager.h>
#include <KoPointerEvent.h>
#include "KisViewManager.h"
#include "kis_paintop_box.h"
#include "tool/kis_tool.h"
#include "kis_coordinates_converter.h"
#include "kis_canvas2.h"
#include "kis_image.h"
#include "canvas/KisPasteboardMenu.h"

struct SinglePressEventEater : public QObject
{
    bool eventFilter(QObject *, QEvent *event) override {
        if (hungry && event->type() == QEvent::MouseButtonPress) {
            hungry = false;
            return true;
        }

        return false;
    }

private:
    bool hungry = true;
};


//=================================================================

KisPopupWidgetAction::KisPopupWidgetAction()
    : KisAbstractInputAction("Show Popup Widget")
{
    setName(i18n("Show Popup Widget"));
    setDescription(i18n("Show the current tool's popup widget."));
}

KisPopupWidgetAction::~KisPopupWidgetAction()
{
}

bool KisPopupWidgetAction::showBrushPickerInstead(QEvent *event)
{
    KisCanvas2 *canvas = inputManager()->canvas();
    if (!canvas || !canvas->viewManager() || !canvas->viewManager()->paintOpBox()) return false;

    KisTool *tool = dynamic_cast<KisTool *>(KoToolManager::instance()->toolById(canvas, KoToolManager::instance()->activeToolId()));
    if (!tool || !(tool->flags() & KisTool::FLAG_USES_CUSTOM_PRESET)) return false;

    std::optional<QPointF> globalPos = KoPointerEvent::fetchGlobalPositionFromPointerEvent(event);
    const QPoint pos = globalPos ? globalPos->toPoint() : QCursor::pos();
    KisPaintopBox *box = canvas->viewManager()->paintOpBox();
    // as with the popup menus: open it after the input filtering is done
    QTimer::singleShot(0, box, [box, pos]() { box->showPresetPickerAt(pos); });
    return true;
}

QMenu *KisPopupWidgetAction::ctrlPickerMenu(QEvent *event)
{
    // ImageStudio: Ctrl turns a selection tool into the Move tool, as in the
    // classic editor, so Ctrl+right-click opens the Move tool's list of the
    // layers under the pointer
    QInputEvent *input = dynamic_cast<QInputEvent *>(event);
    if (!input || !(input->modifiers() & Qt::ControlModifier)) return nullptr;
    KisCanvas2 *canvas = inputManager()->canvas();
    if (!canvas) return nullptr;
    KoToolManager *manager = KoToolManager::instance();
    if (!manager->activeToolId().startsWith(QLatin1String("KisToolSelect"))) return nullptr;
    KisTool *move = dynamic_cast<KisTool *>(manager->toolById(canvas, QStringLiteral("KritaTransform/KisToolMove")));
    if (!move) return nullptr;
    QPointF widgetPos = eventPosF(event);
    if (widgetPos.isNull()) widgetPos = canvas->canvasWidget()->mapFromGlobal(QCursor::pos());
    const QPointF imagePos = canvas->coordinatesConverter()->widgetToImage(widgetPos);
    QMetaObject::invokeMethod(move, "setLayerPickPosition", Q_ARG(QPointF, imagePos));
    return move->popupActionsMenu();
}

bool KisPopupWidgetAction::isOnPasteboard(QEvent *event)
{
    // ImageStudio: a right-click outside the image opens the pasteboard
    // colour menu, with every tool, as in the classic editor
    QInputEvent *input = dynamic_cast<QInputEvent *>(event);
    if (input && (input->modifiers() & Qt::ControlModifier)) return false;
    KisCanvas2 *canvas = inputManager()->canvas();
    if (!canvas || !canvas->image()) return false;
    QPointF widgetPos = eventPosF(event);
    if (widgetPos.isNull()) widgetPos = canvas->canvasWidget()->mapFromGlobal(QCursor::pos());
    const QPointF imagePos = canvas->coordinatesConverter()->widgetToImage(widgetPos);
    return !QRectF(canvas->image()->bounds()).contains(imagePos);
}

void KisPopupWidgetAction::end(QEvent *event)
{
    if (isOnPasteboard(event)) {
        std::optional<QPointF> globalPos = KoPointerEvent::fetchGlobalPositionFromPointerEvent(event);
        const QPoint pos = globalPos ? globalPos->toPoint() : QCursor::pos();
        QPointer<QWidget> owner(inputManager()->canvas()->canvasWidget());
        QTimer::singleShot(0, this, [owner, pos]() {
            if (!owner) return;
            KisPasteboardMenu::create(owner.data())->popup(pos);
        });
        return;
    }

    QMenu *popupMenu = ctrlPickerMenu(event);
    if (!popupMenu) popupMenu = inputManager()->toolProxy()->popupActionsMenu();
    if (popupMenu) { // Handle popup menus...
        QEvent::Type requestingEventType = event ? event->type() : QEvent::None;
        std::optional<QPointF> basePopupPos = KoPointerEvent::fetchGlobalPositionFromPointerEvent(event);

        /**
         * Opening a menu changes the focus of the windows, so we should not open it
         * inside the filtering loop. Just raise it using the timer.
         */
        QTimer::singleShot(0, this, [popupMenu, requestingEventType, basePopupPos](){
            if (popupMenu) {
                QPoint popupPos;
                QScopedPointer<SinglePressEventEater> eventEater;

                if (basePopupPos && requestingEventType == QEvent::TabletPress) {
                    eventEater.reset(new SinglePressEventEater());
                    popupMenu->installEventFilter(eventEater.data());
                    popupPos = basePopupPos->toPoint() + QPoint(10,10);
                } else if (basePopupPos) {
                    popupPos = basePopupPos->toPoint();
                } else {
                    popupPos = QCursor::pos();
                }

                popupMenu->exec(popupPos);
                popupMenu->clear();
            }
        });
    } else if (showBrushPickerInstead(event)) {
        // ImageStudio: with a painting tool, right-click opens the brush picker
    } else if (KisPopupWidgetInterface *popupWidget = inputManager()->toolProxy()->popupWidget()) { // Handle other popup widgets...
        if (!popupWidget->onScreen()) {
            QPoint pos = eventPos(event);
            if (pos.isNull()) {
                pos = inputManager()->canvas()->canvasWidget()->mapFromGlobal(QCursor::pos());
            }
            inputManager()->registerPopupWidget(popupWidget);

            /// the popup widget in not modal, so we shouldn't
            /// wrap it into a QTimer
            popupWidget->popup(pos);
        } else {
            popupWidget->dismiss();
        }
    }
}
