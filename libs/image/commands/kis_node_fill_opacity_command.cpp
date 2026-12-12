/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "commands/kis_node_fill_opacity_command.h"

#include <klocalizedstring.h>
#include "kis_node.h"
#include "kis_command_ids.h"

KisNodeFillOpacityCommand::KisNodeFillOpacityCommand(KisNodeSP node, quint8 newFillOpacity)
    : KisNodeCommand(kundo2_i18n("Fill Opacity Change"), node)
    , m_newFillOpacity(newFillOpacity)
{
}

void KisNodeFillOpacityCommand::redo()
{
    if (!m_oldFillOpacity) {
        m_oldFillOpacity = m_node->fillOpacity();
    }
    m_node->setFillOpacity(m_newFillOpacity);
    m_node->setDirty();
}

void KisNodeFillOpacityCommand::undo()
{
    KIS_SAFE_ASSERT_RECOVER_RETURN(m_oldFillOpacity);
    m_node->setFillOpacity(*m_oldFillOpacity);
    m_node->setDirty();
}

int KisNodeFillOpacityCommand::id() const
{
    return KisCommandUtils::ChangeNodeFillOpacityId;
}

bool KisNodeFillOpacityCommand::mergeWith(const KUndo2Command *command)
{
    const KisNodeFillOpacityCommand *other = dynamic_cast<const KisNodeFillOpacityCommand*>(command);
    if (other && other->m_node == m_node) {
        m_newFillOpacity = other->m_newFillOpacity;
        return true;
    }
    return false;
}

bool KisNodeFillOpacityCommand::canMergeWith(const KUndo2Command *command) const
{
    const KisNodeFillOpacityCommand *other = dynamic_cast<const KisNodeFillOpacityCommand*>(command);
    return other && other->m_node == m_node;
}
