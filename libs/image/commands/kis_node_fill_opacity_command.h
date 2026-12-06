/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_NODE_FILL_OPACITY_COMMAND_H
#define KIS_NODE_FILL_OPACITY_COMMAND_H

#include "kis_node_command.h"
#include "commands_new/KisAsynchronouslyMergeableCommandInterface.h"
#include "boost/optional.hpp"

/// ImageStudio: sets a layer's Fill (interior) opacity, see KisBaseNode::fillOpacity()
class KRITAIMAGE_EXPORT KisNodeFillOpacityCommand : public KisNodeCommand, public KisAsynchronouslyMergeableCommandInterface
{
public:
    KisNodeFillOpacityCommand(KisNodeSP node, quint8 newFillOpacity);

    void redo() override;
    void undo() override;

    int id() const override;
    bool mergeWith(const KUndo2Command *command) override;
    bool canMergeWith(const KUndo2Command *command) const override;

private:
    boost::optional<quint8> m_oldFillOpacity;
    quint8 m_newFillOpacity;
};

#endif /* KIS_NODE_FILL_OPACITY_COMMAND_H */
