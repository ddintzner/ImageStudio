/*
 * SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisChangeFrameCommand.h"

#include <klocalizedstring.h>
#include "kis_group_layer.h"

KisChangeFrameCommand::KisChangeFrameCommand(KisNodeSP group,
                                             const KisFrameInfo &oldInfo,
                                             const KisFrameInfo &newInfo,
                                                   KUndo2Command *parent)
    : KUndo2Command(!oldInfo.isValid() ? kundo2_i18n("New Frame") : kundo2_i18n("Frame Change"), parent)
    , m_node(group)
    , m_oldInfo(oldInfo)
    , m_newInfo(newInfo)
{
}

void KisChangeFrameCommand::redo()
{
    KisGroupLayer *group = qobject_cast<KisGroupLayer*>(m_node.data());
    if (group) group->setFrameInfo(m_newInfo);
}

void KisChangeFrameCommand::undo()
{
    KisGroupLayer *group = qobject_cast<KisGroupLayer*>(m_node.data());
    if (group) group->setFrameInfo(m_oldInfo);
}
