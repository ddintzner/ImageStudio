/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KISPERFUIMONITOR_H
#define KISPERFUIMONITOR_H

#include "kritaui_export.h"

#include <QString>
#include <QtGlobal>

class QObject;
class QEvent;

/**
 * ImageStudio: finds UI freezes for the performance report.
 *
 * The GUI thread's busy time is cut into segments at every point where its
 * event loop goes to sleep (QAbstractEventDispatcher::aboutToBlock). A
 * segment that lasts 50 ms or more is a freeze: the window could not react
 * to input for that long. Busy loops that spin processEvents() (like the
 * "Waiting for image operation" wait) never sleep, so they count as frozen,
 * which is what the user sees. Time spent idle inside a modal dialog's own
 * event loop ends the segment, so an open dialog is not a freeze.
 *
 * Each freeze is named after the slowest event that ran inside it, e.g. the
 * menu item, shortcut or mouse click that caused it.
 *
 * KisApplication::notify() calls begin()/end() around every event on the
 * GUI thread while recording is on.
 */
class KRITAUI_EXPORT KisPerfUiMonitor
{
public:
    struct EventToken {
        bool active = false;
        qint64 startUs = 0;
        quint64 segment = 0;
        int type = 0;
        const char *className = nullptr;
        QString objectName;
        QString inputLabel;
    };

    /// GUI thread only; returns an inactive token when recording is off
    static EventToken begin(QObject *receiver, QEvent *event);
    static void end(const EventToken &token);

    /// Freezes shorter than this are not recorded
    static constexpr qint64 freezeThresholdUs = 50000;
};

#endif
