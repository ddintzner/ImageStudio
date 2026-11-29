/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KISSTARTUPTIMER_H
#define KISSTARTUPTIMER_H

#include "kritaglobal_export.h"

#include <QtGlobal>

class QString;

/**
 * ImageStudio: records how long each startup phase takes, so a slow launch
 * can be traced to a phase on the user's machine.
 *
 * mark() only stores the time, because the usage log is not open yet for the
 * first phases. flushToLog() writes every mark to imagestudio.log as one
 * "Startup timing" block. Times are counted from the moment the operating
 * system created the process (Windows), so the time spent loading DLLs before
 * main() shows up too; elsewhere they are counted from the first mark.
 */
class KRITAGLOBAL_EXPORT KisStartupTimer
{
public:
    static void mark(const char *phase);
    static void flushToLog();
    /// Milliseconds since process creation (or since the first mark)
    static qint64 elapsedMs();
};

#endif
