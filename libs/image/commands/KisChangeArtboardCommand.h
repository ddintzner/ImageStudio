/*
 * SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_CHANGE_ARTBOARD_COMMAND_H
#define KIS_CHANGE_ARTBOARD_COMMAND_H

#include "kis_node_command.h"
#include "KisArtboardInfo.h"

/// Undoable change of a group's artboard data (turning a group into an
/// artboard, resizing or moving the artboard rect, changing its
/// background). An empty info turns the artboard back into a group.
class KRITAIMAGE_EXPORT KisChangeArtboardCommand : public KisNodeCommand
{
public:
    KisChangeArtboardCommand(KisNodeSP group,
                             const KisArtboardInfo &oldInfo,
                             const KisArtboardInfo &newInfo);

    void redo() override;
    void undo() override;

private:
    KisArtboardInfo m_oldInfo;
    KisArtboardInfo m_newInfo;
};

#endif
