/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "KisLayerAlign.h"

#include <QIcon>

#include <klocalizedstring.h>
#include <kundo2magicstring.h>

#include "KisViewManager.h"
#include "kis_action.h"
#include "kis_action_manager.h"
#include "kis_config.h"
#include "kis_node_manager.h"
#include <kis_image.h>
#include <kis_node.h>
#include <kis_selection.h>
#include <kis_filter_strategy.h>
#include <kis_processing_applicator.h>
#include <processing/kis_transform_processing_visitor.h>
#include <commands_new/kis_processing_command.h>
#include <kis_layer_utils.h>

#include <algorithm>

namespace {
const char AlignToCanvasKey[] = "ImageStudioAlignToCanvas";

/// the layers the command works on and what they line up against
struct AlignJob {
    KisImageSP image;
    KisNodeList nodes;
    QRect reference;
};

AlignJob alignJob(KisViewManager *view, bool needReference)
{
    AlignJob job;
    if (!view || !view->nodeManager()) return job;
    job.image = view->image().toStrongRef();
    if (!job.image) return job;

    for (const KisNodeSP &node : view->nodeManager()->selectedNodes()) {
        // locked layers stay put, as in the classic editor
        if (node && node->isEditable(false) && !node->exactBounds().isEmpty()) {
            job.nodes << node;
        }
    }
    if (!needReference) return job;

    KisSelectionSP selection = job.image->globalSelection();
    const QRect selected = selection ? selection->selectedExactRect() : QRect();
    if (!selected.isEmpty()) {
        job.reference = selected;
    } else if (KisLayerAlign::alignToCanvas()) {
        job.reference = job.image->bounds();
    } else if (job.nodes.size() > 1) {
        for (const KisNodeSP &node : job.nodes) {
            job.reference |= node->exactBounds();
        }
    }
    return job;
}

void moveNodes(KisViewManager *view, const KisImageSP &image,
               const QList<QPair<KisNodeSP, QPoint>> &moves, const KUndo2MagicString &name)
{
    if (moves.isEmpty()) return;
    if (!view->blockUntilOperationsFinished(image)) return;

    KisNodeList all;
    for (const auto &m : moves) all << m.first;
    // one history step for the whole command; each layer (with everything
    // inside it, for a group) gets its own offset
    KisProcessingApplicator applicator(image, all, KisProcessingApplicator::NONE,
                                       KisImageSignalVector(), name);
    KisFilterStrategy *filter = KisFilterStrategyRegistry::instance()->value("Bicubic");
    for (const auto &m : moves) {
        if (m.second.isNull()) continue;
        KisProcessingVisitorSP visitor =
            new KisTransformProcessingVisitor(1.0, 1.0, 0, 0, 0, m.second.x(), m.second.y(), filter);
        KisLayerUtils::recursiveApplyNodes(m.first, [&applicator, visitor](KisNodeSP node) {
            applicator.applyCommand(new KisProcessingCommand(visitor, node));
        });
    }
    applicator.end();
}

qreal edgeOf(const QRect &r, int edge)
{
    switch (edge) {
    case KisLayerAlign::Left: return r.left();
    case KisLayerAlign::HCenter: return r.left() + r.width() / 2.0;
    case KisLayerAlign::Right: return r.left() + r.width();
    case KisLayerAlign::Top: return r.top();
    case KisLayerAlign::VCenter: return r.top() + r.height() / 2.0;
    default: return r.top() + r.height();
    }
}

bool horizontalEdge(int edge)
{
    return edge <= KisLayerAlign::Right;
}
}

KisLayerAlign::KisLayerAlign(KisViewManager *view, QObject *parent)
    : QObject(parent)
    , m_view(view)
{
}

void KisLayerAlign::setup(KisActionManager *actionManager)
{
    // the menu items were placeholders (is_planned_*); real actions with
    // the same names take their place and keep the menu layout
    const char *alignNames[6] = {"is_planned_align_left", "is_planned_align_hcenter", "is_planned_align_right",
                                 "is_planned_align_top", "is_planned_align_vcenter", "is_planned_align_bottom"};
    const char *distributeNames[6] = {"is_planned_distribute_left", "is_planned_distribute_hcenter", "is_planned_distribute_right",
                                      "is_planned_distribute_top", "is_planned_distribute_vcenter", "is_planned_distribute_bottom"};
    for (int i = 0; i < 6; ++i) {
        KisAction *a = actionManager->createAction(alignNames[i]);
        a->setToolTip(QString());
        connect(a, &QAction::triggered, this, [this, i]() { align(i); });
        KisAction *d = actionManager->createAction(distributeNames[i]);
        d->setToolTip(QString());
        connect(d, &QAction::triggered, this, [this, i]() { distribute(i); });
    }
}

bool KisLayerAlign::alignToCanvas()
{
    KisConfig cfg(true);
    return cfg.readEntry(AlignToCanvasKey, false);
}

void KisLayerAlign::setAlignToCanvas(bool canvas)
{
    KisConfig cfg(false);
    cfg.writeEntry(AlignToCanvasKey, canvas);
}

void KisLayerAlign::align(int edge)
{
    const AlignJob job = alignJob(m_view, true);
    if (job.nodes.isEmpty() || job.reference.isEmpty()) {
        m_view->showFloatingMessage(i18n("Select two or more layers, or make a selection, to align to"), QIcon());
        return;
    }
    const qreal target = edgeOf(job.reference, edge);
    QList<QPair<KisNodeSP, QPoint>> moves;
    for (const KisNodeSP &node : job.nodes) {
        const int d = qRound(target - edgeOf(node->exactBounds(), edge));
        if (d == 0) continue;
        moves << qMakePair(node, horizontalEdge(edge) ? QPoint(d, 0) : QPoint(0, d));
    }
    moveNodes(m_view, job.image, moves, kundo2_i18n("Align"));
}

void KisLayerAlign::distribute(int edge)
{
    AlignJob job = alignJob(m_view, false);
    if (job.nodes.size() < 3) {
        m_view->showFloatingMessage(i18n("Select three or more layers to distribute"), QIcon());
        return;
    }
    std::sort(job.nodes.begin(), job.nodes.end(), [edge](const KisNodeSP &a, const KisNodeSP &b) {
        return edgeOf(a->exactBounds(), edge) < edgeOf(b->exactBounds(), edge);
    });
    const qreal first = edgeOf(job.nodes.first()->exactBounds(), edge);
    const qreal last = edgeOf(job.nodes.last()->exactBounds(), edge);
    const qreal step = (last - first) / (job.nodes.size() - 1);
    QList<QPair<KisNodeSP, QPoint>> moves;
    for (int i = 1; i < job.nodes.size() - 1; ++i) {
        const int d = qRound(first + step * i - edgeOf(job.nodes[i]->exactBounds(), edge));
        if (d == 0) continue;
        moves << qMakePair(job.nodes[i], horizontalEdge(edge) ? QPoint(d, 0) : QPoint(0, d));
    }
    moveNodes(m_view, job.image, moves, kundo2_i18n("Distribute"));
}

void KisLayerAlign::distributeSpacing(bool horizontal)
{
    AlignJob job = alignJob(m_view, false);
    if (job.nodes.size() < 3) {
        m_view->showFloatingMessage(i18n("Select three or more layers to distribute"), QIcon());
        return;
    }
    const int lead = horizontal ? Left : Top;
    std::sort(job.nodes.begin(), job.nodes.end(), [lead](const KisNodeSP &a, const KisNodeSP &b) {
        return edgeOf(a->exactBounds(), lead) < edgeOf(b->exactBounds(), lead);
    });
    qreal total = 0;
    for (const KisNodeSP &node : job.nodes) {
        const QRect b = node->exactBounds();
        total += horizontal ? b.width() : b.height();
    }
    const qreal start = edgeOf(job.nodes.first()->exactBounds(), lead);
    const qreal end = edgeOf(job.nodes.last()->exactBounds(), horizontal ? Right : Bottom);
    const qreal gap = (end - start - total) / (job.nodes.size() - 1);

    QList<QPair<KisNodeSP, QPoint>> moves;
    qreal pos = start;
    for (int i = 0; i < job.nodes.size(); ++i) {
        const QRect b = job.nodes[i]->exactBounds();
        if (i > 0 && i < job.nodes.size() - 1) {
            const int d = qRound(pos - edgeOf(b, lead));
            if (d != 0) moves << qMakePair(job.nodes[i], horizontal ? QPoint(d, 0) : QPoint(0, d));
        }
        pos += (horizontal ? b.width() : b.height()) + gap;
    }
    moveNodes(m_view, job.image, moves, horizontal ? kundo2_i18n("Distribute Horizontal Spacing")
                                                   : kundo2_i18n("Distribute Vertical Spacing"));
}
