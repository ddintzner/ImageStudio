/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisLayerMaskActions.h"

#include <QVariant>

#include <QDialog>
#include <QDialogButtonBox>
#include <QGroupBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QSpinBox>
#include <QVBoxLayout>

#include <klocalizedstring.h>
#include <kundo2magicstring.h>
#include <KoColor.h>
#include <KoColorSpaceRegistry.h>
#include <KoProperties.h>

#include <KisLayerMaskLink.h>
#include <KisViewManager.h>
#include <KisDocument.h>
#include <commands/kis_image_layer_remove_command.h>
#include <kis_color_button.h>
#include <kis_command_utils.h>
#include <kis_image.h>
#include <kis_layer_properties_icons.h>
#include <kis_mask.h>
#include <kis_node_manager.h>
#include <kis_paint_device.h>
#include <kis_paint_layer.h>
#include <kis_painter.h>
#include <kis_pixel_selection.h>
#include <kis_processing_applicator.h>
#include <kis_selection.h>
#include <kis_selection_manager.h>
#include <kis_transaction.h>
#include <selectandmask/KisSelectAndMask.h>

namespace KisLayerMaskActions {

KisNodeSP targetLayer(KisViewManager *view)
{
    KisNodeSP node = view ? view->activeNode() : KisNodeSP();
    if (node && KisLayerMaskLink::isLayerMask(node)) {
        return node->parent();
    }
    return (node && node->inherits("KisLayer")) ? node : KisNodeSP();
}

KisNodeSP maskOf(KisNodeSP layer)
{
    return KisLayerMaskLink::maskOf(layer);
}

bool isEnabled(KisNodeSP layer)
{
    KisNodeSP mask = maskOf(layer);
    return mask && mask->visible();
}

void toggleEnabled(KisViewManager *view, KisNodeSP layer)
{
    KisNodeSP mask = maskOf(layer);
    if (!view || !view->image() || !mask) return;
    KisLayerPropertiesIcons::setNodePropertyAutoUndo(mask, KisLayerPropertiesIcons::visible,
                                                     !mask->visible(), view->image());
}

void toggleLinked(KisViewManager *view, KisNodeSP layer)
{
    if (!view || !view->image() || !maskOf(layer)) return;
    KisLayerMaskLink::setLinked(view->image(), layer, !KisLayerMaskLink::isLinked(layer));
}

void deleteMask(KisViewManager *view, KisNodeSP layer)
{
    KisNodeSP mask = maskOf(layer);
    KisImageSP image;
    if (view) image = view->image();
    if (!image || !mask) return;
    if (!view->blockUntilOperationsFinished(image)) return;

    // the layer stays the target, as in the classic editor
    KisLayerMaskLink::setMaskTargeted(layer, false);
    if (view->activeNode() == mask && view->nodeManager()) {
        view->nodeManager()->slotNonUiActivatedNode(layer);
    }
    KisProcessingApplicator::runSingleCommandStroke(image,
        new KisImageLayerRemoveCommand(image, mask), KisStrokeJobData::SEQUENTIAL, KisStrokeJobData::NORMAL);
}

bool canApply(KisNodeSP layer)
{
    return maskOf(layer) && layer->inherits("KisPaintLayer") && layer->isEditable(true);
}

void applyMask(KisViewManager *view, KisNodeSP layer)
{
    KisNodeSP maskNode = maskOf(layer);
    KisMask *mask = dynamic_cast<KisMask *>(maskNode.data());
    KisImageSP image;
    if (view) image = view->image();
    if (!image || !mask || !canApply(layer)) return;
    if (!view->blockUntilOperationsFinished(image)) return;

    KisPaintDeviceSP dev = layer->paintDevice();
    KisSelectionSP selection = mask->selection();
    if (!dev || !selection) return;

    KisLayerMaskLink::setMaskTargeted(layer, false);
    if (view->activeNode() == maskNode && view->nodeManager()) {
        view->nodeManager()->slotNonUiActivatedNode(layer);
    }

    const KUndo2MagicString name = kundo2_i18n("Apply Layer Mask");
    KisProcessingApplicator ap(image, layer, KisProcessingApplicator::NONE, KisImageSignalVector(), name);

    // a disabled mask is still applied, as in the classic editor
    KisNodeSP layerNode = layer;
    ap.applyCommand(new KisCommandUtils::LambdaCommand([dev, selection, layerNode]() mutable -> KUndo2Command * {
                        const QRect rc = dev->exactBounds();
                        if (rc.isEmpty()) return nullptr;
                        KisPaintDeviceSP source = new KisPaintDevice(*dev);
                        KisTransaction t(dev);
                        dev->clear(rc);
                        KisPainter p(dev, selection);
                        p.bitBlt(rc.topLeft(), source, rc);
                        p.end();
                        layerNode->setDirty(rc);
                        return t.endAndTake();
                    }),
                    KisStrokeJobData::SEQUENTIAL, KisStrokeJobData::NORMAL);
    ap.applyCommand(new KisImageLayerRemoveCommand(image, maskNode),
                    KisStrokeJobData::SEQUENTIAL, KisStrokeJobData::NORMAL);
    ap.end();
}

void maskToSelection(KisViewManager *view, KisNodeSP layer, SelectionAction action)
{
    KisNodeSP mask = maskOf(layer);
    if (!view || !mask || !view->selectionManager()) return;
    view->selectionManager()->selectOpaqueOnNode(mask, action);
}

void selectAndMask(KisViewManager *view, KisNodeSP layer)
{
    KisNodeSP mask = maskOf(layer);
    if (!view || !mask) return;
    KisSelectAndMask::run(view, mask);
}

QColor overlayColor(KisNodeSP mask)
{
    QVariant v;
    if (mask && mask->nodeProperties().property(QString::fromLatin1(KisLayerMaskLink::overlayColorProperty), v)) {
        const QColor c = v.value<QColor>();
        if (c.isValid()) return c;
    }
    return QColor(255, 0, 0);
}

int overlayOpacity(KisNodeSP mask)
{
    QVariant v;
    if (mask && mask->nodeProperties().property(QString::fromLatin1(KisLayerMaskLink::overlayOpacityProperty), v)) {
        return qBound(0, v.toInt(), 100);
    }
    return 50;
}

void maskOptions(KisViewManager *view, KisNodeSP layer)
{
    KisNodeSP mask = maskOf(layer);
    if (!view || !mask) return;

    QDialog dlg(view->mainWindowAsQWidget());
    dlg.setWindowTitle(i18n("Layer Mask Display Options"));

    QGroupBox *box = new QGroupBox(i18n("Overlay"), &dlg);
    QFormLayout *form = new QFormLayout(box);
    KisColorButton *color = new KisColorButton(box);
    color->setFixedSize(40, 22);
    color->setColor(KoColor(overlayColor(mask), KoColorSpaceRegistry::instance()->rgb8()));
    form->addRow(i18n("Color:"), color);
    QSpinBox *opacity = new QSpinBox(box);
    opacity->setRange(0, 100);
    opacity->setSuffix(i18n(" %"));
    opacity->setValue(overlayOpacity(mask));
    form->addRow(i18n("Opacity:"), opacity);

    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                                     Qt::Vertical, &dlg);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    QHBoxLayout *layout = new QHBoxLayout(&dlg);
    layout->addWidget(box, 1);
    layout->addWidget(buttons, 0, Qt::AlignTop);

    if (dlg.exec() != QDialog::Accepted) return;

    // display settings, not part of the image, so not undoable
    mask->setNodeProperty(QString::fromLatin1(KisLayerMaskLink::overlayColorProperty), color->color().toQColor());
    mask->setNodeProperty(QString::fromLatin1(KisLayerMaskLink::overlayOpacityProperty), opacity->value());
    if (view->document()) view->document()->setModified(true);
}

}
