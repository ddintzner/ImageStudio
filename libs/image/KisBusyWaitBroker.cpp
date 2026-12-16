/*
 *  SPDX-FileCopyrightText: 2020 Dmitry Kazakov <dimula73@gmail.com>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisBusyWaitBroker.h"
#include "KisOpenTiming.h"

#include <QGlobalStatic>
#include <QMutex>
#include <QMutexLocker>

#include <QThread>
#include <QApplication>
#include <QDateTime>
#include <QElapsedTimer>
#include <QFile>

#include "kis_image.h"
#include <KisPerfRecorder.h>


Q_GLOBAL_STATIC(KisBusyWaitBroker, s_instance)

namespace {
/**
 * ImageStudio: when IMAGESTUDIO_PERF_LOG names a file, every time the GUI
 * thread has to sleep until the image is done (the waits that show the
 * "Waiting for image operation to complete..." dialog after a second) is
 * appended to it as one JSON line. The speed test after each CI build reads
 * it to catch actions that block the UI.
 */
QString perfLogPath()
{
    static const QString path = qEnvironmentVariable("IMAGESTUDIO_PERF_LOG");
    return path;
}

void writePerfLogLine(const char *kind, qint64 waitMs)
{
    QFile file(perfLogPath());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Append)) return;
    const QByteArray line = QByteArray("{\"epoch_ms\": ")
        + QByteArray::number(QDateTime::currentMSecsSinceEpoch())
        + ", \"wait_ms\": " + QByteArray::number(waitMs)
        + ", \"kind\": \"" + kind + "\"}\n";
    file.write(line);
}
}


struct KisBusyWaitBroker::Private
{
    QMutex lock;
    QHash<KisImage*, int> waitingOnImages;
    int guiThreadLockCount = 0;

    // ImageStudio: timing of the outermost GUI-thread wait (perf log only)
    QElapsedTimer perfWaitTimer;
    const char *perfWaitKind = "image";
    // ImageStudio: start of the wait on the performance report's clock
    qint64 perfWaitStartUs = 0;

    std::function<void(KisImageSP)> feedbackCallback;
};


KisBusyWaitBroker::KisBusyWaitBroker()
    : m_d(new Private)
{
}

KisBusyWaitBroker::~KisBusyWaitBroker()
{
}

KisBusyWaitBroker *KisBusyWaitBroker::instance()
{
    return s_instance;
}

void KisBusyWaitBroker::notifyWaitOnImageStarted(KisImage* image)
{
    if (QThread::currentThread() != qApp->thread()) return;

    bool needsStartCallback = false;

    {
        QMutexLocker l(&m_d->lock);

        if (m_d->guiThreadLockCount == 0 &&
            (!perfLogPath().isEmpty() || KisPerfRecorder::isEnabled())) {
            m_d->perfWaitTimer.start();
            m_d->perfWaitKind = "image";
            m_d->perfWaitStartUs = KisPerfRecorder::nowUs();
        }
        m_d->guiThreadLockCount++;
        m_d->waitingOnImages[image]++;

        needsStartCallback = m_d->waitingOnImages[image] == 1;
    }

    if (m_d->feedbackCallback && needsStartCallback && image->refCount()) {
        m_d->feedbackCallback(image);
    }
}

void KisBusyWaitBroker::notifyWaitOnImageEnded(KisImage* image)
{
    if (QThread::currentThread() != qApp->thread()) return;

    qint64 perfWaitMs = -1;
    const char *perfWaitKind = "image";
    qint64 perfWaitStartUs = 0;

    {
        QMutexLocker l(&m_d->lock);
        m_d->guiThreadLockCount--;

        m_d->waitingOnImages[image]--;
        KIS_SAFE_ASSERT_RECOVER_NOOP(m_d->waitingOnImages[image] >= 0);

        if (m_d->waitingOnImages[image] == 0) {
            m_d->waitingOnImages.remove(image);
        }

        if (m_d->guiThreadLockCount == 0 && m_d->perfWaitTimer.isValid()) {
            perfWaitMs = m_d->perfWaitTimer.elapsed();
            perfWaitKind = m_d->perfWaitKind;
            perfWaitStartUs = m_d->perfWaitStartUs;
            m_d->perfWaitTimer.invalidate();
        }
    }

    if (perfWaitMs >= 0) {
        if (!perfLogPath().isEmpty()) {
            writePerfLogLine(perfWaitKind, perfWaitMs);
        }
        // ImageStudio: which open phase waited (CI speed test log)
        KisOpenTiming::reportGuiWait(perfWaitKind, perfWaitMs);
        KisPerfRecorder::record(KisPerfRecorder::GuiWait,
                                QLatin1String(perfWaitKind) == QLatin1String("image")
                                    ? QStringLiteral("wait for image") : QStringLiteral("general wait"),
                                perfWaitStartUs, KisPerfRecorder::nowUs() - perfWaitStartUs);
    }
}

void KisBusyWaitBroker::notifyGeneralWaitStarted()
{
    if (QThread::currentThread() != qApp->thread()) return;

    QMutexLocker l(&m_d->lock);
    if (m_d->guiThreadLockCount == 0 &&
        (!perfLogPath().isEmpty() || KisPerfRecorder::isEnabled())) {
        m_d->perfWaitTimer.start();
        m_d->perfWaitKind = "general";
        m_d->perfWaitStartUs = KisPerfRecorder::nowUs();
    }
    m_d->guiThreadLockCount++;
}

void KisBusyWaitBroker::notifyGeneralWaitEnded()
{
    if (QThread::currentThread() != qApp->thread()) return;

    qint64 perfWaitMs = -1;
    const char *perfWaitKind = "general";
    qint64 perfWaitStartUs = 0;

    {
        QMutexLocker l(&m_d->lock);
        m_d->guiThreadLockCount--;

        if (m_d->guiThreadLockCount == 0 && m_d->perfWaitTimer.isValid()) {
            perfWaitMs = m_d->perfWaitTimer.elapsed();
            perfWaitKind = m_d->perfWaitKind;
            perfWaitStartUs = m_d->perfWaitStartUs;
            m_d->perfWaitTimer.invalidate();
        }
    }

    if (perfWaitMs >= 0) {
        if (!perfLogPath().isEmpty()) {
            writePerfLogLine(perfWaitKind, perfWaitMs);
        }
        // ImageStudio: which open phase waited (CI speed test log)
        KisOpenTiming::reportGuiWait(perfWaitKind, perfWaitMs);
        KisPerfRecorder::record(KisPerfRecorder::GuiWait,
                                QLatin1String(perfWaitKind) == QLatin1String("image")
                                    ? QStringLiteral("wait for image") : QStringLiteral("general wait"),
                                perfWaitStartUs, KisPerfRecorder::nowUs() - perfWaitStartUs);
    }
}

void KisBusyWaitBroker::setFeedbackCallback(std::function<void (KisImageSP)> callback)
{
    m_d->feedbackCallback = callback;
}

bool KisBusyWaitBroker::guiThreadIsWaitingForBetterWeather() const
{
    return m_d->guiThreadLockCount;
}


