/*
 * SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisChangeArtboardCommand.h"

#include <klocalizedstring.h>
#include "kis_group_layer.h"

KisChangeArtboardCommand::KisChangeArtboardCommand(KisNodeSP group,
                                                   const KisArtboardInfo &oldInfo,
                                                   const KisArtboardInfo &newInfo,
                                                   KUndo2Command *parent)
    : KUndo2Command(!oldInfo.isValid() ? kundo2_i18n("New Artboard")
                     : !newInfo.isValid() ? kundo2_i18n("Ungroup Artboards")
                     : kundo2_i18n("Artboard Change"),
                     parent)
    , m_node(group)
    , m_oldInfo(oldInfo)
    , m_newInfo(newInfo)
{
}

void KisChangeArtboardCommand::redo()
{
    KisGroupLayer *group = qobject_cast<KisGroupLayer*>(m_node.data());
    if (group) group->setArtboardInfo(m_newInfo);
}

void KisChangeArtboardCommand::undo()
{
    KisGroupLayer *group = qobject_cast<KisGroupLayer*>(m_node.data());
    if (group) group->setArtboardInfo(m_oldInfo);
}
