/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisPerfRecorder.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QMutex>
#include <QMutexLocker>
#include <QThread>

#include <atomic>
#include <vector>

namespace {

// About 200k events (~10 MB) is several minutes of busy painting; older
// events are dropped first, the per-name totals keep counting.
constexpr int kCapacity = 200000;

std::atomic<bool> s_enabled {false};
std::atomic<int> s_nextThreadIndex {1};

struct RecorderData
{
    RecorderData() { clock.start(); }

    QElapsedTimer clock;
    QMutex lock;
    std::vector<KisPerfRecorder::Event> ring;
    qint64 written = 0;          // total events ever written into the ring
    qint64 recordedSinceUs = 0;
    QHash<QPair<int, QString>, KisPerfRecorder::Stat> totals;
};

RecorderData *data()
{
    // Constructed on first use (during startup, from the main thread);
    // intentionally leaked so hooks running during shutdown stay safe.
    static RecorderData *d = new RecorderData();
    return d;
}

quint16 currentThreadIndex()
{
    QCoreApplication *app = QCoreApplication::instance();
    if (app && QThread::currentThread() == app->thread()) {
        return 0;
    }
    thread_local quint16 index = quint16(s_nextThreadIndex.fetch_add(1));
    return index;
}

} // namespace

bool KisPerfRecorder::isEnabled()
{
    return s_enabled.load(std::memory_order_relaxed);
}

void KisPerfRecorder::setEnabled(bool enabled)
{
    RecorderData *d = data();
    {
        QMutexLocker l(&d->lock);
        if (enabled && d->ring.empty()) {
            d->ring.resize(kCapacity);
        }
        if (enabled && !s_enabled.load()) {
            d->recordedSinceUs = d->clock.nsecsElapsed() / 1000;
        }
    }
    s_enabled.store(enabled);
}

qint64 KisPerfRecorder::nowUs()
{
    return data()->clock.nsecsElapsed() / 1000;
}

void KisPerfRecorder::record(Category category, const QString &name,
                             qint64 startUs, qint64 durationUs,
                             const QString &detail)
{
    if (!isEnabled()) return;

    const quint16 thread = currentThreadIndex();
    RecorderData *d = data();

    QMutexLocker l(&d->lock);
    if (d->ring.empty()) return;

    Event &e = d->ring[size_t(d->written % kCapacity)];
    e.startUs = startUs;
    e.durationUs = durationUs;
    e.category = category;
    e.thread = thread;
    e.name = name;
    e.detail = detail;
    d->written++;

    Stat &s = d->totals[qMakePair(int(category), name)];
    s.count++;
    s.totalUs += durationUs;
    s.maxUs = qMax(s.maxUs, durationUs);
}

void KisPerfRecorder::note(Category category, const QString &name, const QString &detail)
{
    if (!isEnabled()) return;
    record(category, name, nowUs(), 0, detail);
}

QVector<KisPerfRecorder::Event> KisPerfRecorder::snapshot()
{
    RecorderData *d = data();
    QMutexLocker l(&d->lock);

    QVector<Event> result;
    if (d->ring.empty()) return result;

    const qint64 count = qMin<qint64>(d->written, kCapacity);
    const qint64 first = d->written - count;
    result.reserve(int(count));
    for (qint64 i = first; i < d->written; i++) {
        result.append(d->ring[size_t(i % kCapacity)]);
    }
    return result;
}

QHash<QPair<int, QString>, KisPerfRecorder::Stat> KisPerfRecorder::totals()
{
    RecorderData *d = data();
    QMutexLocker l(&d->lock);
    return d->totals;
}

qint64 KisPerfRecorder::recordedSinceUs()
{
    RecorderData *d = data();
    QMutexLocker l(&d->lock);
    return d->recordedSinceUs;
}

qint64 KisPerfRecorder::droppedEvents()
{
    RecorderData *d = data();
    QMutexLocker l(&d->lock);
    return qMax<qint64>(0, d->written - kCapacity);
}

int KisPerfRecorder::capacity()
{
    return kCapacity;
}

void KisPerfRecorder::clear()
{
    RecorderData *d = data();
    QMutexLocker l(&d->lock);
    for (Event &e : d->ring) {
        e = Event();
    }
    d->written = 0;
    d->totals.clear();
    d->recordedSinceUs = d->clock.nsecsElapsed() / 1000;
}

QString KisPerfRecorder::categoryName(Category category)
{
    switch (category) {
    case Stroke: return QStringLiteral("stroke");
    case StrokeJob: return QStringLiteral("stroke-job");
    case Recomposite: return QStringLiteral("recomposite");
    case LayerStyle: return QStringLiteral("layer-style");
    case UndoRedo: return QStringLiteral("undo-redo");
    case Command: return QStringLiteral("command");
    case GuiWait: return QStringLiteral("gui-wait");
    case BusyDialog: return QStringLiteral("busy-dialog");
    case UiStall: return QStringLiteral("ui-stall");
    case CanvasPaint: return QStringLiteral("canvas-paint");
    case Note: return QStringLiteral("note");
    case NCategories: break;
    }
    return QStringLiteral("unknown");
}

KisPerfRecorder::Scope::Scope(Category category, const char *name)
    : m_category(category)
{
    if (!KisPerfRecorder::isEnabled()) return;
    m_name = QLatin1String(name);
    m_startUs = KisPerfRecorder::nowUs();
}

KisPerfRecorder::Scope::Scope(Category category, const QString &name, const QString &detail)
    : m_category(category)
{
    if (!KisPerfRecorder::isEnabled()) return;
    m_name = name;
    m_detail = detail;
    m_startUs = KisPerfRecorder::nowUs();
}

KisPerfRecorder::Scope::~Scope()
{
    if (m_startUs < 0) return;
    KisPerfRecorder::record(m_category, m_name, m_startUs,
                            KisPerfRecorder::nowUs() - m_startUs, m_detail);
}
