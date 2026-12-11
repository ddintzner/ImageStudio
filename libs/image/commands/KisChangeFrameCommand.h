/*
 * SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_CHANGE_FRAME_COMMAND_H
#define KIS_CHANGE_FRAME_COMMAND_H

#include "kis_node_command.h"
#include "KisFrameInfo.h"

/// Undoable change of a group's frame data (making a frame, resizing it,
/// switching between rectangle and ellipse).
class KRITAIMAGE_EXPORT KisChangeFrameCommand : public KisNodeCommand
{
public:
    KisChangeFrameCommand(KisNodeSP group,
                          const KisFrameInfo &oldInfo,
                          const KisFrameInfo &newInfo);

    void redo() override;
    void undo() override;

private:
    KisFrameInfo m_oldInfo;
    KisFrameInfo m_newInfo;
};

#endif
