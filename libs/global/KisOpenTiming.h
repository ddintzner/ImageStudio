/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef KISOPENTIMING_H
#define KISOPENTIMING_H

#include "kritaglobal_export.h"

#include <QByteArray>
#include <QElapsedTimer>
#include <QtGlobal>
#include <cstdio>

/**
 * ImageStudio: timing lines for the phases of opening a document, printed
 * to stdout as "perftest-app: open <phase> <ms> ms". Only when the CI speed
 * test runs (IMAGESTUDIO_PERFTEST_OUT) or IMAGESTUDIO_OPEN_TIMING is set;
 * otherwise each scope costs one cached bool check.
 */
namespace KisOpenTiming {

inline bool enabled()
{
    static const bool value =
        qEnvironmentVariableIsSet("IMAGESTUDIO_PERFTEST_OUT") ||
        qEnvironmentVariableIsSet("IMAGESTUDIO_OPEN_TIMING");
    return value;
}

inline void print(const char *phase, qint64 ms)
{
    if (!enabled()) return;
    std::fprintf(stdout, "perftest-app: open %s %lld ms\n", phase, static_cast<long long>(ms));
    std::fflush(stdout);
}

/// any other "perftest-app: <text>" line, same conditions as print()
inline void printLine(const QByteArray &text)
{
    if (!enabled()) return;
    std::fprintf(stdout, "perftest-app: %s\n", text.constData());
    std::fflush(stdout);
}

/// the open phases running on the GUI thread now, innermost last ("a > b")
KRITAGLOBAL_EXPORT QByteArray currentPhases();
KRITAGLOBAL_EXPORT void pushPhase(const char *phase);
KRITAGLOBAL_EXPORT void popPhase();

/**
 * Prints "perftest-app: open gui-wait <what> <ms> ms during <phases>" for a
 * GUI-thread wait of 30 ms or more, so a freeze can be traced to the phase
 * (panel, view setup...) that waited.
 */
KRITAGLOBAL_EXPORT void reportGuiWait(const char *what, qint64 ms);

struct Scope
{
    explicit Scope(const char *phase) : m_phase(phase) {
        if (enabled()) {
            m_timer.start();
            pushPhase(phase);
        }
    }
    ~Scope() {
        if (m_timer.isValid()) {
            popPhase();
            print(m_phase, m_timer.elapsed());
        }
    }
private:
    const char *m_phase;
    QElapsedTimer m_timer;
};

} // namespace KisOpenTiming

#endif // KISOPENTIMING_H
