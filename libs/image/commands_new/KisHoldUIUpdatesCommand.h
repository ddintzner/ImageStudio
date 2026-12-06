/*
 *  SPDX-FileCopyrightText: 2019 Dmitry Kazakov <dimula73@gmail.com>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef KISHOLDUIUPDATESCOMMAND_H
#define KISHOLDUIUPDATESCOMMAND_H

#include "kis_stroke_strategy_undo_command_based.h"
#include "kis_node.h"
#include "kis_command_utils.h"
#include <QSharedPointer>

class KisUpdatesFacade;


class KRITAIMAGE_EXPORT KisHoldUIUpdatesCommand : public KisCommandUtils::FlipFlopCommand, public KisStrokeStrategyUndoCommandBased::MutatedCommandInterface
{
public:
    /**
     * \p levelOfDetail is the level of detail of the stroke jobs that run
     * this command. When it is > 0 (an Instant Preview job inside a lod0
     * stroke), the dirty rects that were held are in lodN coordinates, so
     * the jobs that re-emit them must run at the same lod; otherwise the
     * canvas reads the untouched lod0 projection and the preview never
     * shows. Pass -1 (default) for the plain stroke level of detail.
     */
    KisHoldUIUpdatesCommand(KisUpdatesFacade *updatesFacade, State state, int levelOfDetail = -1);

    void partA() override;
    void partB() override;

private:
    KisUpdatesFacade *m_updatesFacade;
    QSharedPointer<bool> m_batchUpdateStarted;
    int m_levelOfDetail = -1;
};

#endif // KISHOLDUIUPDATESCOMMAND_H
