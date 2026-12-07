/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef KISOPENTIMING_H
#define KISOPENTIMING_H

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

struct Scope
{
    explicit Scope(const char *phase) : m_phase(phase) {
        if (enabled()) m_timer.start();
    }
    ~Scope() {
        if (m_timer.isValid()) print(m_phase, m_timer.elapsed());
    }
private:
    const char *m_phase;
    QElapsedTimer m_timer;
};

} // namespace KisOpenTiming

#endif // KISOPENTIMING_H
