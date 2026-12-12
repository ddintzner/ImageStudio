/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "IsArtboardActions.h"

#include <klocalizedstring.h>

#include <KisImageSignals.h>
#include <KisViewManager.h>
#include <commands/kis_image_layer_add_command.h>
#include <commands/kis_image_layer_remove_command.h>
#include <kis_action.h>
#include <kis_action_manager.h>
#include <kis_group_layer.h>
#include <kis_image.h>
#include <kis_layer_utils.h>
#include <kis_node_manager.h>
#include <kis_processing_applicator.h>
#include <kis_shape_layer.h>

#include "IsArtboardDialog.h"
#include "IsArtboards.h"

namespace {
QRect unitedBounds(const KisNodeList &nodes)
{
    QRect r;
    Q_FOREACH (KisNodeSP node, nodes) {
        r |= node->exactBounds();
    }
    return r;
}

/// selected layers that can go on a new artboard (on no artboard yet)
KisNodeList looseSelection(KisViewManager *view)
{
    KisNodeList list;
    if (!view || !view->nodeManager()) return list;
    Q_FOREACH (KisNodeSP node, view->nodeManager()->selectedNodes()) {
        if (node->inherits("KisLayer") && !IsArtboards::artboardOf(node) &&
            node->parent() == view->image()->root()) {
            list << node;
        }
    }
    return list;
}
}

IsArtboardActions::IsArtboardActions(KisViewManager *view, KisActionManager *actionManager, QObject *parent)
    : QObject(parent)
    , m_view(view)
    , m_actionManager(actionManager)
{
    m_newArtboard = actionManager->createAction("is_new_artboard");
    connect(m_newArtboard, SIGNAL(triggered()), this, SLOT(newArtboard()));
    m_fromGroup = actionManager->createAction("is_artboard_from_group");
    connect(m_fromGroup, SIGNAL(triggered()), this, SLOT(artboardFromGroup()));
    m_fromLayers = actionManager->createAction("is_artboard_from_layers");
    connect(m_fromLayers, SIGNAL(triggered()), this, SLOT(artboardFromLayers()));
    m_frameFromLayers = actionManager->createAction("is_frame_from_layers");
    connect(m_frameFromLayers, SIGNAL(triggered()), this, SLOT(frameFromLayers()));
    m_convertToFrame = actionManager->createAction("is_convert_to_frame");
    connect(m_convertToFrame, SIGNAL(triggered()), this, SLOT(convertToFrame()));

    if (view && view->nodeManager()) {
        connect(view->nodeManager(), SIGNAL(sigNodeActivated(KisNodeSP)), this, SLOT(updateActions()));
    }
    updateActions();
}

void IsArtboardActions::updateActions()
{
    KisImageSP image = m_view ? KisImageSP(m_view->image()) : KisImageSP();
    KisNodeSP active = m_view && m_view->nodeManager() ? m_view->nodeManager()->activeNode() : KisNodeSP();

    KisGroupLayer *group = qobject_cast<KisGroupLayer *>(active.data());
    const bool topGroup = image && group && !group->isArtboard() && !group->isFrame() &&
        active->parent() == image->root();
    const bool layer = active && active->inherits("KisLayer") && !IsArtboards::asArtboard(active) &&
        !IsArtboards::asFrame(active);

    // the actions manager may re-enable these by its own flags; only grey
    if (m_fromGroup) m_fromGroup->setEnabled(topGroup);
    if (m_fromLayers) m_fromLayers->setEnabled(!looseSelection(m_view).isEmpty());
    if (m_frameFromLayers) m_frameFromLayers->setEnabled(layer && !IsArtboards::frameOf(active));
    if (m_convertToFrame) m_convertToFrame->setEnabled(active && active->inherits("KisShapeLayer"));

    // Layer > Rename names what is selected
    if (m_actionManager) {
        if (KisAction *rename = m_actionManager->actionByName("RenameCurrentLayer")) {
            rename->setText(IsArtboards::asArtboard(active) ? i18n("Rename Artboard...") : i18n("Rename Layer..."));
        }
    }
}

void IsArtboardActions::newArtboard()
{
    KisImageSP image = m_view ? KisImageSP(m_view->image()) : KisImageSP();
    if (!image) return;

    // size: the selected artboard's, else the canvas
    KisNodeSP active = m_view->nodeManager()->activeNode();
    KisGroupLayerSP current = IsArtboards::artboardOf(active);
    QList<KisGroupLayerSP> boards = IsArtboards::artboards(image);
    const QSize size = current ? current->artboardInfo().rect.size()
        : !boards.isEmpty() ? boards.first()->artboardInfo().rect.size() : image->bounds().size();

    IsArtboardDialog dlg(IsArtboardDialog::Artboard, IsArtboards::nextArtboardName(image), size,
                         m_view->mainWindowAsQWidget());
    if (dlg.exec() != QDialog::Accepted) return;

    // place: right of the rightmost artboard, else the canvas' top-left
    QPoint origin(0, 0);
    if (!boards.isEmpty()) {
        int right = INT_MIN;
        int top = 0;
        Q_FOREACH (KisGroupLayerSP ab, boards) {
            const QRect r = ab->artboardInfo().rect;
            if (r.right() > right) {
                right = r.right();
                top = r.top();
            }
        }
        origin = QPoint(right + 1 + IsArtboards::canvasMargin(), top);
    }
    IsArtboards::createArtboard(m_view, QRect(origin, dlg.size()), dlg.name(), KisNodeList(), dlg.presetName());
}

void IsArtboardActions::artboardFromGroup()
{
    KisImageSP image = m_view ? KisImageSP(m_view->image()) : KisImageSP();
    KisNodeSP active = m_view ? m_view->nodeManager()->activeNode() : KisNodeSP();
    KisGroupLayerSP group(qobject_cast<KisGroupLayer *>(active.data()));
    if (!image || !group || group->isArtboard() || group->parent() != image->root()) return;

    QRect bounds = group->calculateChildrenTightUserVisibleBounds();
    if (bounds.isEmpty()) bounds = image->bounds();

    IsArtboardDialog dlg(IsArtboardDialog::Artboard, group->name(), bounds.size(), m_view->mainWindowAsQWidget());
    if (dlg.exec() != QDialog::Accepted) return;
    IsArtboards::convertGroupToArtboard(m_view, group, QRect(bounds.topLeft(), dlg.size()), dlg.name(),
                                        dlg.presetName());
}

void IsArtboardActions::artboardFromLayers()
{
    KisImageSP image = m_view ? KisImageSP(m_view->image()) : KisImageSP();
    const KisNodeList nodes = looseSelection(m_view);
    if (!image || nodes.isEmpty()) return;

    QRect bounds = unitedBounds(nodes);
    if (bounds.isEmpty()) bounds = image->bounds();

    IsArtboardDialog dlg(IsArtboardDialog::Artboard, IsArtboards::nextArtboardName(image), bounds.size(),
                         m_view->mainWindowAsQWidget());
    if (dlg.exec() != QDialog::Accepted) return;
    IsArtboards::createArtboard(m_view, QRect(bounds.topLeft(), dlg.size()), dlg.name(), nodes, dlg.presetName());
}

void IsArtboardActions::frameFromLayers()
{
    KisImageSP image = m_view ? KisImageSP(m_view->image()) : KisImageSP();
    KisNodeSP active = m_view ? m_view->nodeManager()->activeNode() : KisNodeSP();
    if (!image || !active || !active->inherits("KisLayer") || IsArtboards::frameOf(active)) return;

    QRect bounds = active->exactBounds();
    if (bounds.isEmpty()) bounds = image->bounds();

    IsArtboardDialog dlg(IsArtboardDialog::Frame, IsArtboards::nextFrameName(image), bounds.size(),
                         m_view->mainWindowAsQWidget());
    if (dlg.exec() != QDialog::Accepted) return;

    // the frame is centred on the layer
    QRect rect(QPoint(), dlg.size());
    rect.moveCenter(bounds.center());
    IsArtboards::createFrame(m_view, rect, KisFrameInfo::Rectangle, dlg.name(), active, active->parent(), active);
}

void IsArtboardActions::convertToFrame()
{
    KisImageSP image = m_view ? KisImageSP(m_view->image()) : KisImageSP();
    KisNodeSP active = m_view ? m_view->nodeManager()->activeNode() : KisNodeSP();
    if (!image || !active || !active->inherits("KisShapeLayer")) return;

    const QRect bounds = active->exactBounds();
    IsArtboardDialog dlg(IsArtboardDialog::Frame, IsArtboards::nextFrameName(image),
                         bounds.isEmpty() ? QSize(256, 256) : bounds.size(), m_view->mainWindowAsQWidget());
    if (dlg.exec() != QDialog::Accepted) return;

    QRect rect(QPoint(), dlg.size());
    rect.moveCenter(bounds.isEmpty() ? image->bounds().center() : bounds.center());

    // The shape or text becomes the frame: the frame takes its place
    KisGroupLayerSP frame = new KisGroupLayer(image.data(), dlg.name(), OPACITY_OPAQUE_U8);
    KisFrameInfo info;
    info.rect = rect;
    frame->setFrameInfo(info, false);

    KisImageSignalVector emitSignals;
    emitSignals << ComplexNodeReselectionSignal(frame, KisNodeList() << KisNodeSP(frame));
    KisProcessingApplicator applicator(image, KisNodeSP(), KisProcessingApplicator::NONE, emitSignals,
                                       kundo2_i18n("Convert to Frame"));
    applicator.applyCommand(new KisImageLayerAddCommand(image, frame, active->parent(), active, true, true),
                            KisStrokeJobData::SEQUENTIAL, KisStrokeJobData::EXCLUSIVE);
    applicator.applyCommand(new KisImageLayerRemoveCommand(image, active),
                            KisStrokeJobData::SEQUENTIAL, KisStrokeJobData::EXCLUSIVE);
    applicator.end();
}
