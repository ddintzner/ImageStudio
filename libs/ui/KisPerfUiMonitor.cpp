/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisPerfUiMonitor.h"

#include <QAbstractButton>
#include <QAbstractEventDispatcher>
#include <QAction>
#include <QApplication>
#include <QEvent>
#include <QKeyEvent>
#include <QKeySequence>
#include <QMenu>
#include <QMetaEnum>
#include <QToolButton>

#include <KisPerfRecorder.h>

namespace {

struct MonitorState
{
    bool connected = false;
    quint64 segment = 1;
    qint64 segmentStartUs = -1;

    // slowest event of the current segment
    qint64 bestUs = 0;
    QString bestLabel;

    // slowest event of the current segment that came from user input
    qint64 bestInputUs = 0;
    QString bestInputLabel;

    // last user input on any segment, to name freezes that start a bit
    // later (a timer or queued call fired by the click)
    QString lastInputLabel;
    qint64 lastInputUs = -1;
};

MonitorState &state()
{
    static MonitorState s; // GUI thread only
    return s;
}

QString eventTypeName(int type)
{
    const char *key = QMetaEnum::fromType<QEvent::Type>().valueToKey(type);
    return key ? QString::fromLatin1(key) : QString("Event %1").arg(type);
}

QString cleanText(QString text)
{
    text.remove(QLatin1Char('&'));
    if (text.endsWith(QStringLiteral("..."))) text.chop(3);
    if (text.endsWith(QChar(0x2026))) text.chop(1);
    return text.trimmed();
}

QString describeAction(QAction *action)
{
    if (!action) return QString();
    const QString text = cleanText(action->text());
    if (text.isEmpty()) return action->objectName();
    if (action->objectName().isEmpty()) return text;
    return QString("%1 (%2)").arg(text, action->objectName());
}

QString describeWidget(QObject *receiver)
{
    QString name = QString::fromLatin1(receiver->metaObject()->className());
    if (!receiver->objectName().isEmpty()) {
        name += QString(" '%1'").arg(receiver->objectName());
    }
    return name;
}

QString inputLabelFor(QObject *receiver, QEvent *event)
{
    const QEvent::Type type = event->type();

    if (type == QEvent::Shortcut) {
        if (QAction *action = qobject_cast<QAction*>(receiver)) {
            return QStringLiteral("Shortcut: ") + describeAction(action);
        }
        return QStringLiteral("Shortcut on ") + describeWidget(receiver);
    }

    if (!receiver->isWidgetType()) return QString();

    switch (type) {
    case QEvent::MouseButtonRelease:
        if (QMenu *menu = qobject_cast<QMenu*>(receiver)) {
            if (QAction *action = menu->activeAction()) {
                return QStringLiteral("Menu: ") + describeAction(action);
            }
        }
        if (QToolButton *button = qobject_cast<QToolButton*>(receiver)) {
            if (button->defaultAction()) {
                return QStringLiteral("Button: ") + describeAction(button->defaultAction());
            }
        }
        if (QAbstractButton *button = qobject_cast<QAbstractButton*>(receiver)) {
            QString text = cleanText(button->text());
            if (text.isEmpty()) text = cleanText(button->toolTip());
            if (!text.isEmpty()) {
                return QString("Button: %1 (%2)").arg(text, describeWidget(receiver));
            }
        }
        return QStringLiteral("Mouse release on ") + describeWidget(receiver);
    case QEvent::MouseButtonPress:
        return QStringLiteral("Mouse press on ") + describeWidget(receiver);
    case QEvent::MouseButtonDblClick:
        return QStringLiteral("Double-click on ") + describeWidget(receiver);
    case QEvent::TabletPress:
        return QStringLiteral("Pen down on ") + describeWidget(receiver);
    case QEvent::TabletRelease:
        return QStringLiteral("Pen up on ") + describeWidget(receiver);
    case QEvent::Wheel:
        return QStringLiteral("Wheel on ") + describeWidget(receiver);
    case QEvent::KeyPress: {
        QKeyEvent *keyEvent = static_cast<QKeyEvent*>(event);
        const QString keys = QKeySequence(keyEvent->keyCombination()).toString(QKeySequence::PortableText);
        return QString("Key %1 on %2").arg(keys, describeWidget(receiver));
    }
    default:
        return QString();
    }
}

void endSegment(qint64 nowUs)
{
    MonitorState &s = state();

    if (s.segmentStartUs >= 0 && KisPerfRecorder::isEnabled()) {
        const qint64 busyUs = nowUs - s.segmentStartUs;
        if (busyUs >= KisPerfUiMonitor::freezeThresholdUs) {
            QString label;
            QString detail;
            if (!s.bestInputLabel.isEmpty() && s.bestInputUs * 2 >= s.bestUs) {
                label = s.bestInputLabel;
                detail = QString("slowest event: %1 (%2 ms)").arg(s.bestLabel).arg(s.bestUs / 1000);
            } else {
                label = s.bestLabel.isEmpty() ? QStringLiteral("(no event)") : s.bestLabel;
                if (!s.lastInputLabel.isEmpty()) {
                    detail = QString("last input %1 ms before: %2")
                                 .arg((s.segmentStartUs - s.lastInputUs) / 1000)
                                 .arg(s.lastInputLabel);
                }
            }
            KisPerfRecorder::record(KisPerfRecorder::UiStall, label, s.segmentStartUs, busyUs, detail);
        }
    }

    s.segmentStartUs = -1;
    s.segment++;
    s.bestUs = 0;
    s.bestLabel.clear();
    s.bestInputUs = 0;
    s.bestInputLabel.clear();
}

void ensureConnected()
{
    MonitorState &s = state();
    if (s.connected) return;

    QAbstractEventDispatcher *dispatcher = QAbstractEventDispatcher::instance();
    if (!dispatcher) return;

    QObject::connect(dispatcher, &QAbstractEventDispatcher::aboutToBlock, dispatcher,
                     []() { endSegment(KisPerfRecorder::nowUs()); },
                     Qt::DirectConnection);
    QObject::connect(dispatcher, &QAbstractEventDispatcher::awake, dispatcher,
                     []() {
                         MonitorState &st = state();
                         if (st.segmentStartUs < 0 && KisPerfRecorder::isEnabled()) {
                             st.segmentStartUs = KisPerfRecorder::nowUs();
                         }
                     },
                     Qt::DirectConnection);
    s.connected = true;
}

} // namespace

KisPerfUiMonitor::EventToken KisPerfUiMonitor::begin(QObject *receiver, QEvent *event)
{
    EventToken token;
    if (!KisPerfRecorder::isEnabled() || !receiver || !event) return token;

    ensureConnected();

    MonitorState &s = state();
    token.startUs = KisPerfRecorder::nowUs();
    if (s.segmentStartUs < 0) {
        s.segmentStartUs = token.startUs;
    }

    token.active = true;
    token.segment = s.segment;
    token.type = int(event->type());
    token.className = receiver->metaObject()->className();
    token.objectName = receiver->objectName();
    token.inputLabel = inputLabelFor(receiver, event);

    if (!token.inputLabel.isEmpty()) {
        s.lastInputLabel = token.inputLabel;
        s.lastInputUs = token.startUs;
    }
    return token;
}

void KisPerfUiMonitor::end(const EventToken &token)
{
    if (!token.active) return;

    MonitorState &s = state();
    // the event ran a nested event loop that went idle (a modal dialog):
    // its own duration is not a freeze, the segments inside it were measured
    if (token.segment != s.segment) return;

    const qint64 durationUs = KisPerfRecorder::nowUs() - token.startUs;

    if (durationUs > s.bestUs) {
        s.bestUs = durationUs;
        QString target = QString::fromLatin1(token.className ? token.className : "QObject");
        if (!token.objectName.isEmpty()) {
            target += QString(" '%1'").arg(token.objectName);
        }
        s.bestLabel = QString("%1 on %2").arg(eventTypeName(token.type), target);
    }
    if (!token.inputLabel.isEmpty() && durationUs > s.bestInputUs) {
        s.bestInputUs = durationUs;
        s.bestInputLabel = token.inputLabel;
    }
}
