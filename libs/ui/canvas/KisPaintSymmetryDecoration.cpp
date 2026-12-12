/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <QVariant>
#include "KisPaintSymmetryDecoration.h"

#include <QApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QtMath>

#include <QVariant>
#include <klocalizedstring.h>

#include <KisImagePaths.h>
#include <KoPointerEvent.h>
#include "KisView.h"
#include "kis_canvas2.h"
#include "kis_coordinates_converter.h"
#include "kis_floating_message.h"
#include "kis_image.h"
#include "input/kis_input_manager.h"
#include "tool/KisPaintSymmetryDocument.h"

const QString KisPaintSymmetryDecoration::Id = QStringLiteral("paint_symmetry");

namespace {
const QColor GuideColor(0x2f, 0x8a, 0xff);
const qreal HandleSize = 7.0;
const qreal HandleGrab = 6.0;
}

KisPaintSymmetryDecoration::KisPaintSymmetryDecoration(QPointer<KisView> view)
    : KisCanvasDecoration(Id, view)
{
    KisImagePathsNotifier *notifier = KisImagePathsNotifier::instance();
    auto mine = [this](KisImage *image) {
        return this->view() && this->view()->image() && this->view()->image().data() == image;
    };
    connect(notifier, &KisImagePathsNotifier::symmetryChanged, this, [this, mine](KisImage *image) {
        if (mine(image)) reload();
    });
    connect(notifier, &KisImagePathsNotifier::pathsChanged, this, [this, mine](KisImage *image) {
        if (mine(image)) reload();
    });
    connect(notifier, &KisImagePathsNotifier::symmetryTransformEndRequested, this,
            [this, mine](KisImage *image, bool commit) {
        if (mine(image) && m_transforming) endTransform(commit);
    });
    setVisible(true);
    reload();
}

KisPaintSymmetryDecoration::~KisPaintSymmetryDecoration()
{
}

void KisPaintSymmetryDecoration::reload()
{
    if (m_transforming) return;   // the box keeps its own copy until committed
    KisImageSP image = view() ? KisImageSP(view()->image()) : KisImageSP();
    m_symmetry = image ? KisPaintSymmetryDocument::active(image) : KisPaintSymmetry();
    m_hidden = image && KisPaintSymmetryDocument::isHidden(image);
    requestUpdate();
}

void KisPaintSymmetryDecoration::requestUpdate()
{
    if (view() && view()->canvasBase()) view()->canvasBase()->updateCanvasDecorations();
}

QPointF KisPaintSymmetryDecoration::toImage(const QPointF &widgetPos) const
{
    return view()->canvasBase()->coordinatesConverter()->widgetToImage(widgetPos);
}

QPointF KisPaintSymmetryDecoration::toWidget(const QPointF &imagePos) const
{
    return view()->canvasBase()->coordinatesConverter()->imageToWidget(imagePos);
}

void KisPaintSymmetryDecoration::beginTransform()
{
    if (m_transforming || !view()) return;
    reload();
    if (!m_symmetry.isOn()) return;
    m_transforming = true;
    m_drag = None;
    if (KisInputManager *input = view()->canvasBase()->globalInputManager()) {
        input->attachPriorityEventFilter(this);
    }
    if (KisImageSP image = view()->image()) {
        Q_EMIT KisImagePathsNotifier::instance()->symmetryTransformChanged(image.data(), true);
    }
    view()->showFloatingMessage(i18n("Drag to move, a handle to scale, outside the box to rotate. "
                                     "Enter commits, Esc cancels."),
                                QIcon(), 4000, KisFloatingMessage::Low);
    requestUpdate();
}

void KisPaintSymmetryDecoration::endTransform(bool commit)
{
    if (!m_transforming) return;
    m_transforming = false;
    m_drag = None;
    if (view()) {
        if (KisInputManager *input = view()->canvasBase()->globalInputManager()) {
            input->detachPriorityEventFilter(this);
        }
    }
    KisImageSP image = view() ? KisImageSP(view()->image()) : KisImageSP();
    if (image) {
        if (commit) KisPaintSymmetryDocument::commitTransform(image, m_symmetry);
        Q_EMIT KisImagePathsNotifier::instance()->symmetryTransformChanged(image.data(), false);
    }
    reload();
}

void KisPaintSymmetryDecoration::drawDecoration(QPainter &gc, const QRectF &,
                                                const KisCoordinatesConverter *converter, KisCanvas2 *canvas)
{
    if (!canvas || !m_symmetry.isOn()) return;
    if (m_hidden && !m_transforming) return;
    KisImageSP image = canvas->image();
    if (!image) return;

    const QTransform t = converter->imageToWidgetTransform();
    gc.save();
    gc.setRenderHint(QPainter::Antialiasing);

    // like Photoshop the guide shows over the canvas only
    gc.setClipRect(t.mapRect(QRectF(image->bounds())), Qt::IntersectClip);
    QPen pen(GuideColor, 1.0);
    pen.setCosmetic(true);
    gc.setPen(pen);
    gc.setBrush(Qt::NoBrush);
    gc.drawPath(t.map(m_symmetry.guide()));
    gc.setClipping(false);

    if (m_transforming) {
        const QPolygonF box = t.map(m_symmetry.frame());
        QPen boxPen(QColor(0x30, 0x30, 0x30), 1.0);
        boxPen.setCosmetic(true);
        gc.setPen(boxPen);
        gc.drawPolygon(box);
        gc.setBrush(Qt::white);
        for (int i = 0; i < box.size(); ++i) {
            for (const QPointF &h : {box[i], (box[i] + box[(i + 1) % box.size()]) / 2}) {
                gc.drawRect(QRectF(h - QPointF(HandleSize / 2, HandleSize / 2), QSizeF(HandleSize, HandleSize)));
            }
        }
        gc.setBrush(Qt::NoBrush);
        const QPointF c = t.map(m_symmetry.pivot());
        gc.drawEllipse(c, 4.5, 4.5);
    }
    gc.restore();
}

bool KisPaintSymmetryDecoration::eventFilter(QObject *target, QEvent *event)
{
    if (!m_transforming || !view()) return false;
    QObject *canvasWidget = view()->canvasBase()->canvasWidget();

    if (event->type() == QEvent::ShortcutOverride || event->type() == QEvent::KeyPress) {
        QKeyEvent *key = static_cast<QKeyEvent *>(event);
        const bool enter = key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter;
        const bool esc = key->key() == Qt::Key_Escape;
        if (!enter && !esc) return false;
        event->accept();
        if (event->type() == QEvent::KeyPress) endTransform(enter);
        return true;
    }

    if (target != canvasWidget) return false;

    const bool press = event->type() == QEvent::MouseButtonPress || event->type() == QEvent::TabletPress;
    const bool move = event->type() == QEvent::MouseMove || event->type() == QEvent::TabletMove;
    const bool release = event->type() == QEvent::MouseButtonRelease || event->type() == QEvent::TabletRelease;
    const bool dbl = event->type() == QEvent::MouseButtonDblClick;
    if (!press && !move && !release && !dbl) return false;

    QPointF widgetPos;
    Qt::MouseButtons buttons;
    Qt::KeyboardModifiers mods = QApplication::keyboardModifiers();
    if (QMouseEvent *me = dynamic_cast<QMouseEvent *>(event)) {
        widgetPos = me->position();
        buttons = me->buttons();
        if (press && me->button() != Qt::LeftButton) return false;
    } else if (QTabletEvent *te = dynamic_cast<QTabletEvent *>(event)) {
        widgetPos = te->position();
        buttons = te->buttons();
    } else {
        return false;
    }

    // other buttons (pan, zoom) keep working while transforming
    if (move && m_drag == None) return false;

    const QPointF imagePos = toImage(widgetPos);

    if (dbl) {
        endTransform(true);
        event->accept();
        return true;
    }

    if (press) {
        const QPolygonF box = m_symmetry.frame();
        m_drag = Rotate;
        for (int i = 0; i < box.size(); ++i) {
            for (const QPointF &h : {box[i], (box[i] + box[(i + 1) % box.size()]) / 2}) {
                const QPointF d = toWidget(h) - widgetPos;
                if (qAbs(d.x()) <= HandleGrab && qAbs(d.y()) <= HandleGrab) m_drag = Scale;
            }
        }
        if (m_drag == Rotate && box.containsPoint(imagePos, Qt::OddEvenFill)) m_drag = Move;
        m_start = m_symmetry;
        m_pressImage = imagePos;
        event->accept();
        return true;
    }

    if (move && (buttons & Qt::LeftButton)) {
        const QPointF c = m_start.pivot();
        KisPaintSymmetry s = m_start;
        if (m_drag == Move) {
            s.setPlacement(c + (imagePos - m_pressImage), m_start.angle(), m_start.scale());
        } else if (m_drag == Scale) {
            const qreal d0 = QLineF(c, m_pressImage).length();
            const qreal d1 = QLineF(c, imagePos).length();
            if (d0 > 1e-6) s.setPlacement(c, m_start.angle(), qMax(0.02, m_start.scale() * d1 / d0));
        } else if (m_drag == Rotate) {
            // QLineF angles count counter-clockwise; ours turn clockwise on screen
            qreal delta = QLineF(c, m_pressImage).angle() - QLineF(c, imagePos).angle();
            qreal angle = m_start.angle() + delta;
            if (mods & Qt::ShiftModifier) angle = qRound(angle / 15.0) * 15.0;
            s.setPlacement(c, angle, m_start.scale());
        }
        m_symmetry = s;
        requestUpdate();
        event->accept();
        return true;
    }

    if (release && m_drag != None) {
        m_drag = None;
        event->accept();
        return true;
    }
    return false;
}
