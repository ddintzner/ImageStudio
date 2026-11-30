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

QList<QPair<QString, qint64>> &marks()
{
    static QList<QPair<QString, qint64>> list;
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
    marks().append(qMakePair(QString::fromUtf8(phase), elapsedMs()));
}

void KisStartupTimer::flushToLog()
{
    if (s_flushed) return;
    s_flushed = true;

    QString text = QStringLiteral("Startup timing (ms since the process started):\n");
    qint64 previous = 0;
    for (const auto &m : marks()) {
        text += QStringLiteral("    %1 ms (+%2)  %3\n")
                    .arg(m.second, 6)
                    .arg(m.second - previous, 5)
                    .arg(m.first);
        previous = m.second;
    }
    KisUsageLogger::log(text);
    marks().clear();
}
