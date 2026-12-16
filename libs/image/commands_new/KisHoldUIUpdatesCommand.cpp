/*
 *  SPDX-FileCopyrightText: 2019 Dmitry Kazakov <dimula73@gmail.com>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "KisHoldUIUpdatesCommand.h"

#include <algorithm>
#include "kis_image_interfaces.h"
#include "krita_utils.h"
#include "kis_paintop_utils.h"
#include "kis_image_signal_router.h"
#include "KisRunnableStrokeJobData.h"
#include "KisRunnableStrokeJobUtils.h"
#include "KisRunnableStrokeJobsInterface.h"


KisHoldUIUpdatesCommand::KisHoldUIUpdatesCommand(KisUpdatesFacade *updatesFacade, State state, int levelOfDetail)
    : KisCommandUtils::FlipFlopCommand(state),
      m_updatesFacade(updatesFacade),
      m_batchUpdateStarted(new bool(false)),
      m_levelOfDetail(levelOfDetail)
{
}

void KisHoldUIUpdatesCommand::partA()
{
    if (*m_batchUpdateStarted) {
        m_updatesFacade->notifyBatchUpdateEnded();
        *m_batchUpdateStarted = false;
    }

    m_updatesFacade->disableUIUpdates();
}

void KisHoldUIUpdatesCommand::partB()
{
    QVector<QRect> totalDirtyRects = m_updatesFacade->enableUIUpdates();

    const QRect totalRect =
        m_updatesFacade->bounds() &
        std::accumulate(totalDirtyRects.begin(), totalDirtyRects.end(), QRect(), std::bit_or<QRect>());

    totalDirtyRects =
        KisPaintOpUtils::splitAndFilterDabRect(totalRect,
                                               totalDirtyRects,
                                               KritaUtils::optimalPatchSize().width());

    *m_batchUpdateStarted = true;
    m_updatesFacade->notifyBatchUpdateStarted();

    KisUpdatesFacade *updatesFacade = m_updatesFacade;
    QSharedPointer<bool> batchUpdateStarted = m_batchUpdateStarted;

    QVector<KisRunnableStrokeJobDataBase*> jobsData;
    Q_FOREACH (const QRect &rc, totalDirtyRects) {
        auto func = [updatesFacade, rc] () {
            updatesFacade->notifyUIUpdateCompleted(rc);
        };
        // ImageStudio: re-emit lodN rects at lodN, so that the canvas
        // upscales them and reads the lodN (preview) projection
        if (m_levelOfDetail > 0) {
            KritaUtils::addJobConcurrent(jobsData, m_levelOfDetail, func);
        } else {
            KritaUtils::addJobConcurrent(jobsData, func);
        }
    }

    auto endBatch = [updatesFacade, batchUpdateStarted] () {
        // ImageStudio: partA() may already have closed this batch;
        // a second "end" would unbalance the canvas batch counter
        if (!*batchUpdateStarted) return;
        updatesFacade->notifyBatchUpdateEnded();
        *batchUpdateStarted = false;
    };
    if (m_levelOfDetail > 0) {
        KritaUtils::addJobBarrier(jobsData, m_levelOfDetail, endBatch);
    } else {
        KritaUtils::addJobBarrier(jobsData, endBatch);
    }

    runnableJobsInterface()->addRunnableJobs(jobsData);
}
