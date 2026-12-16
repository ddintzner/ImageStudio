/*
 * SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_CHANGE_FRAME_COMMAND_H
#define KIS_CHANGE_FRAME_COMMAND_H

#include <kundo2command.h>
#include "kritaimage_export.h"
#include "kis_types.h"
#include "KisFrameInfo.h"

/// Undoable change of a group's frame data (making a frame, resizing it,
/// switching between rectangle and ellipse).
class KRITAIMAGE_EXPORT KisChangeFrameCommand : public KUndo2Command
{
public:
    KisChangeFrameCommand(KisNodeSP group,
                          const KisFrameInfo &oldInfo,
                          const KisFrameInfo &newInfo,
                             KUndo2Command *parent = nullptr);

    void redo() override;
    void undo() override;

private:
    KisNodeSP m_node;
    KisFrameInfo m_oldInfo;
    KisFrameInfo m_newInfo;
};

#endif
