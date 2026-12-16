/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KISPERFRECORDER_H
#define KISPERFRECORDER_H

#include "kritaglobal_export.h"

#include <QHash>
#include <QString>
#include <QVector>
#include <QtGlobal>

/**
 * ImageStudio: in-app performance recorder.
 *
 * While recording is switched on (Preferences > Performance > Performance
 * Report), timed operations are stored in a fixed-size ring buffer in memory:
 * strokes and their jobs, layer recomposites, layer style passes, undo/redo,
 * GUI-thread waits on the image, the "Waiting for image operation" dialog,
 * slow UI events (frozen screen) and canvas repaints. Nothing is written to
 * disk or sent anywhere until the user picks Help > Save Performance Report,
 * which calls snapshot() and totals().
 *
 * When recording is off every hook costs one relaxed atomic load.
 */
class KRITAGLOBAL_EXPORT KisPerfRecorder
{
public:
    enum Category : quint8 {
        Stroke = 0,      ///< a whole stroke, from start to its last job
        StrokeJob,       ///< one job of a stroke, run on a worker thread
        Recomposite,     ///< one merge (projection update) job
        LayerStyle,      ///< one layer style pass (shadow, glow, bevel...)
        UndoRedo,        ///< Edit > Undo / Redo on the GUI thread
        Command,         ///< an undoable command added to the history (instant)
        GuiWait,         ///< GUI thread sleeping until the image is done
        BusyDialog,      ///< "Waiting for image operation" dialog shown
        UiStall,         ///< one UI event that kept the screen frozen
        CanvasPaint,     ///< one canvas repaint
        Note,            ///< free-form marker (tool switch, document opened...)
        NCategories
    };

    struct Event {
        qint64 startUs = 0;      ///< microseconds since the recorder started
        qint64 durationUs = 0;
        Category category = Note;
        quint16 thread = 0;      ///< 0 = GUI thread, 1.. = worker threads
        QString name;
        QString detail;
    };

    struct Stat {
        qint64 count = 0;
        qint64 totalUs = 0;
        qint64 maxUs = 0;
    };

    static bool isEnabled();
    static void setEnabled(bool enabled);

    /// Microseconds since the recorder's clock started (process start, roughly)
    static qint64 nowUs();

    static void record(Category category, const QString &name,
                       qint64 startUs, qint64 durationUs,
                       const QString &detail = QString());

    /// An instant event (duration 0)
    static void note(Category category, const QString &name, const QString &detail = QString());

    /// Events still in the ring buffer, oldest first
    static QVector<Event> snapshot();

    /// Per category+name totals since recording was switched on; these keep
    /// counting after the ring buffer wraps
    static QHash<QPair<int, QString>, Stat> totals();

    static qint64 recordedSinceUs();     ///< when recording was last switched on
    static qint64 droppedEvents();       ///< events overwritten by the ring
    static int capacity();
    static void clear();

    static QString categoryName(Category category);

    /// Times the enclosing scope. Does nothing while recording is off.
    class KRITAGLOBAL_EXPORT Scope
    {
    public:
        Scope(Category category, const char *name);
        Scope(Category category, const QString &name, const QString &detail = QString());
        ~Scope();
        void setDetail(const QString &detail) { m_detail = detail; }
        Q_DISABLE_COPY(Scope)
    private:
        qint64 m_startUs = -1;
        Category m_category;
        QString m_name;
        QString m_detail;
    };
};

#endif
