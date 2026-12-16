/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisLayerMaskLink.h"

#include <kundo2command.h>
#include <kundo2magicstring.h>
#include <KoProperties.h>
#include <QVariant>

#include "kis_node.h"
#include "kis_image.h"
#include "kis_processing_applicator.h"

namespace {

class SetLinkedCommand : public KUndo2Command
{
public:
    SetLinkedCommand(KisNodeSP layer, bool linked)
        : KUndo2Command(linked ? kundo2_i18n("Link Layer Mask") : kundo2_i18n("Unlink Layer Mask"))
        , m_layer(layer)
        , m_linked(linked)
    {
    }

    void redo() override { apply(m_linked); }
    void undo() override { apply(!m_linked); }

private:
    void apply(bool linked)
    {
        m_layer->setNodeProperty(QString::fromLatin1(KisLayerMaskLink::propertyName), !linked);
        // the row is redrawn from the layer's changed signal
    }

    KisNodeSP m_layer;
    bool m_linked;
};

}

namespace KisLayerMaskLink {

const char *const propertyName = "imagestudio-mask-unlinked";
const char *const overlayColorProperty = "imagestudio-mask-overlay-color";
const char *const overlayOpacityProperty = "imagestudio-mask-overlay-opacity";

KisNodeSP maskOf(KisNodeSP layer)
{
    if (!layer || !layer->inherits("KisLayer")) return KisNodeSP();

    for (KisNodeSP child = layer->firstChild(); child; child = child->nextSibling()) {
        if (child->inherits("KisTransparencyMask")) {
            return child;
        }
    }
    return KisNodeSP();
}

bool isLayerMask(KisNodeSP node)
{
    return node && node->inherits("KisTransparencyMask") &&
        node->parent() && maskOf(node->parent()) == node;
}

bool isLinked(KisNodeSP layer)
{
    if (!layer) return true;
    return !layer->nodeProperties().boolProperty(QString::fromLatin1(propertyName), false);
}

KUndo2Command *createSetLinkedCommand(KisNodeSP layer, bool linked)
{
    return new SetLinkedCommand(layer, linked);
}

void setLinked(KisImageSP image, KisNodeSP layer, bool linked)
{
    if (!image || !layer || isLinked(layer) == linked) return;
    KisProcessingApplicator::runSingleCommandStroke(image, createSetLinkedCommand(layer, linked));
}

KisNodeList resolveTargets(const KisNodeList &selected, KisNodeSP active)
{
    if (!isLayerMask(active)) return selected;

    KisNodeList result;
    bool found = false;
    Q_FOREACH (KisNodeSP node, selected) {
        if (node == active->parent() || node == active) {
            if (!found) result << active;
            found = true;
        } else {
            result << node;
        }
    }
    if (!found) result.prepend(active);
    return result;
}

KisNodeList mapRootsForTransform(const KisNodeList &roots)
{
    KisNodeList result;
    Q_FOREACH (KisNodeSP node, roots) {
        KisNodeSP target = node;
        if (isLayerMask(node) && isLinked(node->parent())) {
            target = node->parent();
        }
        if (!result.contains(target)) {
            result << target;
        }
    }
    return result;
}

bool isUnlinkedMaskToSkip(KisNodeSP node, const KisNodeList &roots)
{
    return isLayerMask(node) && !isLinked(node->parent()) && !roots.contains(node);
}

static const char *const maskTargetedProperty = "imagestudioMaskTargeted";

bool isMaskTargeted(KisNodeSP layer)
{
    return layer && layer->property(maskTargetedProperty).toBool();
}

void setMaskTargeted(KisNodeSP layer, bool targeted)
{
    if (!layer || isMaskTargeted(layer) == targeted) return;
    layer->setProperty(maskTargetedProperty, targeted);
}

KisNodeSP editTargetFor(KisNodeSP node)
{
    if (!node || !isMaskTargeted(node)) return node;
    KisNodeSP mask = maskOf(node);
    return mask ? mask : node;
}

}
