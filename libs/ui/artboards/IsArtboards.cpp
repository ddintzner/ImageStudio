/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "IsArtboards.h"

#include <klocalizedstring.h>
#include <kconfiggroup.h>
#include <ksharedconfig.h>

#include <KisImageSignals.h>
#include <KisViewManager.h>
#include <kis_config.h>
#include <commands/KisChangeArtboardCommand.h>
#include <commands/KisChangeFrameCommand.h>
#include <commands/KisNodeRenameCommand.h>
#include <commands_new/kis_node_move_command2.h>
#include <commands/kis_image_layer_add_command.h>
#include <commands/kis_image_layer_move_command.h>
#include <kis_group_layer.h>
#include <kis_image.h>
#include <kis_layer_utils.h>
#include <kis_node.h>
#include <kis_processing_applicator.h>

namespace IsArtboards
{

namespace {
KConfigGroup config()
{
    return KSharedConfig::openConfig()->group("ImageStudioArtboards");
}

QString nextName(KisImageSP image, const QString &base, bool artboard)
{
    int highest = 0;
    KisLayerUtils::recursiveApplyNodes(image->root(), [&](KisNodeSP node) {
        KisGroupLayer *group = qobject_cast<KisGroupLayer *>(node.data());
        if (!group || (artboard ? !group->isArtboard() : !group->isFrame())) return;
        const QString name = node->name();
        if (name.startsWith(base + QLatin1Char(' '))) {
            bool ok = false;
            const int n = name.mid(base.size() + 1).toInt(&ok);
            if (ok) highest = qMax(highest, n);
        }
    });
    return QStringLiteral("%1 %2").arg(base).arg(highest + 1);
}

/// Nodes in Layers-panel order, bottom first, without nested duplicates
KisNodeList sorted(KisImageSP image, const KisNodeList &nodes)
{
    KisNodeList list = KisLayerUtils::sortMergeableNodes(image->root(), nodes);
    KisLayerUtils::filterMergeableNodes(list);
    return list;
}

void reselect(KisImageSignalVector &signals_, KisNodeSP node)
{
    signals_ << ComplexNodeReselectionSignal(node, KisNodeList() << node);
}
}

const QList<Preset> &presets()
{
    static const QList<Preset> list = {
        {i18nc("artboard size", "Custom"), 0, 0},
        {i18nc("artboard size", "Mobile 750 × 1334"), 750, 1334},
        {i18nc("artboard size", "Mobile Plus 1242 × 2208"), 1242, 2208},
        {i18nc("artboard size", "Mobile X 1125 × 2436"), 1125, 2436},
        {i18nc("artboard size", "Mobile Small 640 × 1136"), 640, 1136},
        {i18nc("artboard size", "Tablet Pro 2048 × 2732"), 2048, 2732},
        {i18nc("artboard size", "Tablet Retina 1536 × 2048"), 1536, 2048},
        {i18nc("artboard size", "Tablet 768 × 1024"), 768, 1024},
        {i18nc("artboard size", "Android 1080p 1080 × 1920"), 1080, 1920},
        {i18nc("artboard size", "Watch 42mm 312 × 390"), 312, 390},
        {i18nc("artboard size", "Web 1280 × 800"), 1280, 800},
        {i18nc("artboard size", "Web 1366 × 768"), 1366, 768},
        {i18nc("artboard size", "Web 1920 × 1080"), 1920, 1080},
        {i18nc("artboard size", "Icon 1024 × 1024"), 1024, 1024},
        {i18nc("artboard size", "Icon 180 × 180"), 180, 180},
    };
    return list;
}

int presetIndex(const QSize &size)
{
    const QList<Preset> &list = presets();
    for (int i = 1; i < list.size(); ++i) {
        if (list[i].width == size.width() && list[i].height == size.height()) return i;
    }
    return 0;
}

KisGroupLayerSP asArtboard(KisNodeSP node)
{
    KisGroupLayer *group = qobject_cast<KisGroupLayer *>(node.data());
    return group && group->isArtboard() ? KisGroupLayerSP(group) : KisGroupLayerSP();
}

KisGroupLayerSP asFrame(KisNodeSP node)
{
    KisGroupLayer *group = qobject_cast<KisGroupLayer *>(node.data());
    return group && group->isFrame() ? KisGroupLayerSP(group) : KisGroupLayerSP();
}

QList<KisGroupLayerSP> artboards(KisImageSP image)
{
    QList<KisGroupLayerSP> list;
    if (!image) return list;
    for (KisNodeSP node = image->root()->lastChild(); node; node = node->prevSibling()) {
        if (KisGroupLayerSP ab = asArtboard(node)) list << ab;
    }
    return list;
}

QList<KisGroupLayerSP> frames(KisImageSP image)
{
    QList<KisGroupLayerSP> list;
    if (!image) return list;
    KisLayerUtils::recursiveApplyNodes(image->root(), [&](KisNodeSP node) {
        if (KisGroupLayerSP frame = asFrame(node)) list << frame;
    });
    return list;
}

bool hasArtboards(KisImageSP image)
{
    return !artboards(image).isEmpty();
}

KisGroupLayerSP artboardAt(KisImageSP image, const QPointF &imagePoint)
{
    Q_FOREACH (KisGroupLayerSP ab, artboards(image)) {
        if (QRectF(ab->artboardInfo().rect).contains(imagePoint)) return ab;
    }
    return KisGroupLayerSP();
}

KisGroupLayerSP artboardOf(KisNodeSP node)
{
    for (; node; node = node->parent()) {
        if (KisGroupLayerSP ab = asArtboard(node)) return ab;
    }
    return KisGroupLayerSP();
}

KisGroupLayerSP frameOf(KisNodeSP node)
{
    for (; node; node = node->parent()) {
        if (KisGroupLayerSP frame = asFrame(node)) return frame;
    }
    return KisGroupLayerSP();
}

QString nextArtboardName(KisImageSP image)
{
    return nextName(image, i18nc("default artboard name", "Artboard"), true);
}

QString nextFrameName(KisImageSP image)
{
    return nextName(image, i18nc("default frame name", "Frame"), false);
}

int canvasMargin()
{
    return 100;
}

bool autoSizeCanvas() { return config().readEntry("autoSizeCanvas", true); }
void setAutoSizeCanvas(bool on) { config().writeEntry("autoSizeCanvas", on); }
bool autoNestLayers() { return config().readEntry("autoNestLayers", true); }
void setAutoNestLayers(bool on) { config().writeEntry("autoNestLayers", on); }

KisArtboardInfo::BackgroundType newArtboardBackground()
{
    const int type = config().readEntry("newBackground", int(KisArtboardInfo::White));
    return type >= KisArtboardInfo::White && type <= KisArtboardInfo::Other
        ? KisArtboardInfo::BackgroundType(type) : KisArtboardInfo::White;
}

void setNewArtboardBackground(KisArtboardInfo::BackgroundType type)
{
    config().writeEntry("newBackground", int(type));
}

QStringList matteChoices()
{
    return {QStringLiteral("interface"), QStringLiteral("black"), QStringLiteral("default"), QStringLiteral("custom")};
}

QString matteChoice()
{
    const QString c = config().readEntry("matte", QStringLiteral("interface"));
    return matteChoices().contains(c) ? c : QStringLiteral("interface");
}

void setMatteChoice(const QString &choice) { config().writeEntry("matte", choice); }
QColor matteCustomColor() { return config().readEntry("matteCustom", QColor(0x4a, 0x4a, 0x4a)); }
void setMatteCustomColor(const QColor &color) { config().writeEntry("matteCustom", color); }

QColor matteColor()
{
    const QString c = matteChoice();
    if (c == QLatin1String("black")) return QColor(Qt::black);
    if (c == QLatin1String("default")) return QColor(0x4a, 0x4a, 0x4a);
    if (c == QLatin1String("custom")) return matteCustomColor();
    return KisConfig(true).canvasBorderColor();
}

bool showBorders() { return config().readEntry("borders", true); }
void setShowBorders(bool on) { config().writeEntry("borders", on); }

QPoint ensureCanvasFits(KisImageSP image, const QRect &rect)
{
    if (!image || !autoSizeCanvas()) return QPoint();
    const QRect bounds = image->bounds();
    const QRect wanted = rect.adjusted(-canvasMargin(), -canvasMargin(), canvasMargin(), canvasMargin());
    if (bounds.contains(rect)) return QPoint();

    const QRect grown = bounds | wanted;
    image->resizeImage(grown);
    // the content moves by -grown.topLeft()
    return -grown.topLeft();
}

KisGroupLayerSP createArtboard(KisViewManager *view, const QRect &rect, const QString &name,
                               const KisNodeList &contents, const QString &presetName)
{
    KisImageSP image = view ? KisImageSP(view->image()) : KisImageSP();
    if (!image || rect.isEmpty()) return KisGroupLayerSP();

    const QPoint shift = ensureCanvasFits(image, rect);

    KisGroupLayerSP artboard = new KisGroupLayer(image.data(), name, OPACITY_OPAQUE_U8);
    KisArtboardInfo info;
    info.rect = rect.translated(shift);
    info.backgroundType = newArtboardBackground();
    info.presetName = presetName;
    artboard->setArtboardInfo(info, false);

    // only layers on no artboard can go in; artboards never nest
    KisNodeList moving;
    Q_FOREACH (KisNodeSP node, sorted(image, contents)) {
        if (!artboardOf(node)) moving << node;
    }

    KisImageSignalVector emitSignals;
    reselect(emitSignals, artboard);
    KisProcessingApplicator applicator(image, KisNodeSP(), KisProcessingApplicator::NONE, emitSignals,
                                       contents.isEmpty() ? kundo2_i18n("New Artboard")
                                                          : kundo2_i18n("Artboard from Layers"));
    applicator.applyCommand(new KisImageLayerAddCommand(image, artboard, image->root(),
                                                        image->root()->lastChild(), true, true),
                            KisStrokeJobData::SEQUENTIAL, KisStrokeJobData::EXCLUSIVE);
    quint32 index = 0;
    Q_FOREACH (KisNodeSP node, moving) {
        applicator.applyCommand(new KisImageLayerMoveCommand(image, node, artboard, index++),
                                KisStrokeJobData::SEQUENTIAL, KisStrokeJobData::EXCLUSIVE);
    }
    applicator.end();
    return artboard;
}

void convertGroupToArtboard(KisViewManager *view, KisGroupLayerSP group, const QRect &rect,
                            const QString &name, const QString &presetName)
{
    KisImageSP image = view ? KisImageSP(view->image()) : KisImageSP();
    if (!image || !group || group->isArtboard() || group->parent() != image->root() || rect.isEmpty()) return;

    // nested artboards are not allowed: a group holding one stays a group
    bool holdsArtboard = false;
    KisLayerUtils::recursiveApplyNodes(KisNodeSP(group), [&](KisNodeSP node) {
        if (node != KisNodeSP(group) && asArtboard(node)) holdsArtboard = true;
    });
    if (holdsArtboard) return;

    KisArtboardInfo info;
    info.rect = rect.translated(ensureCanvasFits(image, rect));
    info.backgroundType = newArtboardBackground();
    info.presetName = presetName;

    KisImageSignalVector emitSignals;
    reselect(emitSignals, group);
    KisProcessingApplicator applicator(image, KisNodeSP(), KisProcessingApplicator::NONE, emitSignals,
                                       kundo2_i18n("Artboard from Group"));
    applicator.applyCommand(new KisChangeArtboardCommand(group, group->artboardInfo(), info),
                            KisStrokeJobData::SEQUENTIAL, KisStrokeJobData::EXCLUSIVE);
    if (!name.isEmpty() && name != group->name()) {
        applicator.applyCommand(new KisNodeRenameCommand(group, group->name(), name),
                                KisStrokeJobData::SEQUENTIAL, KisStrokeJobData::EXCLUSIVE);
    }
    applicator.end();
}

void changeArtboard(KisViewManager *view, KisGroupLayerSP artboard, const KisArtboardInfo &newInfo)
{
    KisImageSP image = view ? KisImageSP(view->image()) : KisImageSP();
    if (!image || !artboard || !artboard->isArtboard() || artboard->artboardInfo() == newInfo) return;

    KisArtboardInfo info = newInfo;
    info.rect.translate(ensureCanvasFits(image, newInfo.rect));

    KisProcessingApplicator applicator(image, KisNodeSP(), KisProcessingApplicator::NONE,
                                       KisImageSignalVector(), kundo2_i18n("Artboard Change"));
    applicator.applyCommand(new KisChangeArtboardCommand(artboard, artboard->artboardInfo(), info),
                            KisStrokeJobData::SEQUENTIAL, KisStrokeJobData::EXCLUSIVE);
    applicator.end();
}

void moveArtboard(KisViewManager *view, KisGroupLayerSP artboard, const QPoint &delta)
{
    KisImageSP image = view ? KisImageSP(view->image()) : KisImageSP();
    if (!image || !artboard || !artboard->isArtboard() || delta.isNull()) return;

    KisArtboardInfo info = artboard->artboardInfo();
    info.rect.translate(delta);
    const QPoint shift = ensureCanvasFits(image, info.rect);
    info.rect.translate(shift);

    KisProcessingApplicator applicator(image, KisNodeSP(artboard), KisProcessingApplicator::RECURSIVE,
                                       KisImageSignalVector(), kundo2_i18n("Move Artboard"));
    // the canvas growth (if any) already moves everything by shift
    KisLayerUtils::recursiveApplyNodes(KisNodeSP(artboard), [&](KisNodeSP node) {
        const QPoint from(node->x() + shift.x(), node->y() + shift.y());
        applicator.applyCommand(new KisNodeMoveCommand2(node, from, from + delta),
                                KisStrokeJobData::SEQUENTIAL, KisStrokeJobData::EXCLUSIVE);
    });
    KisArtboardInfo oldInfo = artboard->artboardInfo();
    oldInfo.rect.translate(shift);
    applicator.applyCommand(new KisChangeArtboardCommand(artboard, oldInfo, info),
                            KisStrokeJobData::SEQUENTIAL, KisStrokeJobData::EXCLUSIVE);
    applicator.end();
}

KisGroupLayerSP duplicateArtboard(KisViewManager *view, KisGroupLayerSP artboard, const QPoint &offset,
                                  bool withContents)
{
    KisImageSP image = view ? KisImageSP(view->image()) : KisImageSP();
    if (!image || !artboard || !artboard->isArtboard()) return KisGroupLayerSP();

    KisArtboardInfo info = artboard->artboardInfo();
    info.rect.translate(offset);
    const QPoint shift = ensureCanvasFits(image, info.rect);
    info.rect.translate(shift);

    KisGroupLayerSP copy;
    if (withContents) {
        copy = KisGroupLayerSP(qobject_cast<KisGroupLayer *>(artboard->clone().data()));
        if (!copy) return KisGroupLayerSP();
        copy->setName(artboard->name() + i18nc("suffix of a copied layer", " copy"));
        // the layers come along, keeping their place on the artboard
        const QPoint delta = offset;
        KisLayerUtils::recursiveApplyNodes(KisNodeSP(copy), [&](KisNodeSP node) {
            if (node == KisNodeSP(copy)) return;
            node->setX(node->x() + delta.x() + shift.x());
            node->setY(node->y() + delta.y() + shift.y());
        });
    } else {
        copy = new KisGroupLayer(image.data(), nextArtboardName(image), OPACITY_OPAQUE_U8);
    }
    copy->setArtboardInfo(info, false);

    KisImageSignalVector emitSignals;
    reselect(emitSignals, copy);
    KisProcessingApplicator applicator(image, KisNodeSP(), KisProcessingApplicator::NONE, emitSignals,
                                       withContents ? kundo2_i18n("Duplicate Artboard") : kundo2_i18n("New Artboard"));
    applicator.applyCommand(new KisImageLayerAddCommand(image, copy, image->root(), KisNodeSP(artboard), true, true),
                            KisStrokeJobData::SEQUENTIAL, KisStrokeJobData::EXCLUSIVE);
    applicator.end();
    return copy;
}

KisGroupLayerSP createFrame(KisViewManager *view, const QRect &rect, KisFrameInfo::Shape shape,
                            const QString &name, KisNodeSP content, KisNodeSP parent, KisNodeSP above)
{
    KisImageSP image = view ? KisImageSP(view->image()) : KisImageSP();
    if (!image || rect.isEmpty()) return KisGroupLayerSP();
    if (!parent) parent = image->root();

    KisGroupLayerSP frame = new KisGroupLayer(image.data(), name, OPACITY_OPAQUE_U8);
    KisFrameInfo info;
    info.rect = rect;
    info.shape = shape;
    frame->setFrameInfo(info, false);

    KisImageSignalVector emitSignals;
    reselect(emitSignals, frame);
    KisProcessingApplicator applicator(image, KisNodeSP(), KisProcessingApplicator::NONE, emitSignals,
                                       kundo2_i18n("New Frame"));
    applicator.applyCommand(new KisImageLayerAddCommand(image, frame, parent, above, true, true),
                            KisStrokeJobData::SEQUENTIAL, KisStrokeJobData::EXCLUSIVE);
    if (content) {
        applicator.applyCommand(new KisImageLayerMoveCommand(image, content, frame, quint32(0)),
                                KisStrokeJobData::SEQUENTIAL, KisStrokeJobData::EXCLUSIVE);
    }
    applicator.end();
    return frame;
}

void changeFrame(KisViewManager *view, KisGroupLayerSP frame, const KisFrameInfo &info)
{
    KisImageSP image = view ? KisImageSP(view->image()) : KisImageSP();
    if (!image || !frame || !frame->isFrame() || frame->frameInfo() == info) return;

    KisProcessingApplicator applicator(image, KisNodeSP(), KisProcessingApplicator::NONE,
                                       KisImageSignalVector(), kundo2_i18n("Frame Change"));
    applicator.applyCommand(new KisChangeFrameCommand(frame, frame->frameInfo(), info),
                            KisStrokeJobData::SEQUENTIAL, KisStrokeJobData::EXCLUSIVE);
    applicator.end();
}

} // namespace IsArtboards
