/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "KisOpenTiming.h"

#include <QCoreApplication>
#include <QList>
#include <QMutex>
#include <QThread>

namespace {
QMutex s_lock;
QList<QByteArray> s_phases; // GUI thread only
bool isGuiThread() {
    return QCoreApplication::instance() && QThread::currentThread() == QCoreApplication::instance()->thread();
}
}

namespace KisOpenTiming {

QByteArray currentPhases()
{
    QMutexLocker l(&s_lock);
    QByteArray result;
    for (int i = 0; i < s_phases.size(); i++) {
        if (i) result += " > ";
        result += s_phases[i];
    }
    return result;
}

void pushPhase(const char *phase)
{
    if (!isGuiThread()) return;
    QMutexLocker l(&s_lock);
    s_phases.append(QByteArray(phase));
}

void popPhase()
{
    if (!isGuiThread()) return;
    QMutexLocker l(&s_lock);
    if (!s_phases.isEmpty()) s_phases.removeLast();
}

void reportGuiWait(const char *what, qint64 ms)
{
    if (!enabled() || ms < 30 || !isGuiThread()) return;
    const QByteArray phases = currentPhases();
    printLine(QByteArray("open gui-wait ") + what + " " + QByteArray::number(ms) + " ms during " +
              (phases.isEmpty() ? QByteArray("(no open phase)") : phases));
}

}
