/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisStartupTimer.h"

#include <QDateTime>
#include <QList>
#include <QPair>
#include <QString>
#include <QStringList>

#include "KisUsageLogger.h"

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {

qint64 processStartMsecs()
{
    static const qint64 start = [] {
#ifdef Q_OS_WIN
        FILETIME creation, exitTime, kernel, user;
        if (GetProcessTimes(GetCurrentProcess(), &creation, &exitTime, &kernel, &user)) {
            ULARGE_INTEGER t;
            t.LowPart = creation.dwLowDateTime;
            t.HighPart = creation.dwHighDateTime;
            // FILETIME counts 100 ns steps since 1601-01-01
            const qint64 msecsSince1601 = qint64(t.QuadPart / 10000ULL);
            const qint64 epochOffset = 11644473600000LL;
            return msecsSince1601 - epochOffset;
        }
#endif
        return QDateTime::currentMSecsSinceEpoch();
    }();
    return start;
}

struct Entry {
    QString label;
    qint64 time; // ms since process start, for phase marks
    qint64 duration; // ms, for detail lines; -1 for phase marks
};

QList<Entry> &marks()
{
    static QList<Entry> list;
    return list;
}

bool s_flushed = false;

}

qint64 KisStartupTimer::elapsedMs()
{
    return QDateTime::currentMSecsSinceEpoch() - processStartMsecs();
}

void KisStartupTimer::mark(const char *phase)
{
    if (s_flushed) return;
    processStartMsecs();
    marks().append({QString::fromUtf8(phase), elapsedMs(), -1});
}

void KisStartupTimer::detail(const QString &step, qint64 durationMs, qint64 thresholdMs)
{
    if (s_flushed) return;
    if (durationMs < thresholdMs) return;
    marks().append({step, 0, durationMs});
}

bool KisStartupTimer::isRecording()
{
    return !s_flushed;
}

KisStartupTimer::Scope::Scope(const QString &step, qint64 thresholdMs)
    : m_step(step)
    , m_thresholdMs(thresholdMs)
{
    if (!s_flushed) {
        m_timer.start();
    }
}

KisStartupTimer::Scope::~Scope()
{
    if (m_timer.isValid()) {
        KisStartupTimer::detail(m_step, m_timer.elapsed(), m_thresholdMs);
    }
}

void KisStartupTimer::flushToLog()
{
    if (s_flushed) return;
    s_flushed = true;

    QString text = QStringLiteral("Startup timing (ms since the process started):\n");
    qint64 previous = 0;
    // Detail lines are recorded while their phase runs, so they come before
    // the mark that ends the phase. Print each phase first, then its details.
    QStringList pendingDetails;
    for (const auto &m : marks()) {
        if (m.duration >= 0) {
            pendingDetails << QStringLiteral("                          %1 ms  %2\n")
                                  .arg(m.duration, 5)
                                  .arg(m.label);
            continue;
        }
        text += QStringLiteral("    %1 ms (+%2)  %3\n")
                    .arg(m.time, 6)
                    .arg(m.time - previous, 5)
                    .arg(m.label);
        text += pendingDetails.join(QString());
        pendingDetails.clear();
        previous = m.time;
    }
    text += pendingDetails.join(QString());
    KisUsageLogger::log(text);
    marks().clear();
}
