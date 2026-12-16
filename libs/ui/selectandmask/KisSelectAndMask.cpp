/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisSelectAndMask.h"
#include <QVariant>
#include <kis_mask.h>
#include <kis_transaction.h>
#include <kis_command_utils.h>

#include <QApplication>
#include <QFileInfo>

#include <kconfiggroup.h>
#include <klocalizedstring.h>
#include <ksharedconfig.h>
#include <kundo2magicstring.h>

#include <KoColorSpace.h>
#include <KoDocumentInfo.h>
#include <KisDocument.h>
#include <KisMainWindow.h>
#include <KisPart.h>
#include <KisViewManager.h>
#include <commands/kis_image_layer_add_command.h>
#include <commands/kis_selection_commands.h>
#include <kis_canvas2.h>
#include <kis_cursor_override_hijacker.h>
#include <kis_default_bounds.h>
#include <kis_group_layer.h>
#include <kis_image.h>
#include <KisImageResolutionProxy.h>
#include <kis_layer.h>
#include <kis_layer_properties_icons.h>
#include <kis_paint_device.h>
#include <kis_paint_layer.h>
#include <kis_painter.h>
#include <kis_pixel_selection.h>
#include <kis_processing_applicator.h>
#include <kis_selection.h>
#include <kis_transparency_mask.h>
#include <tool/kis_selection_tool_helper.h>

#include "KisSelectAndMaskDialog.h"
#include "KisSelectAndMaskRefiner.h"

namespace {

const char *configGroup = "ImageStudioSelectAndMask";

typedef KisSelectAndMaskDialog::Settings Settings;

Settings loadSettings()
{
    KConfigGroup cfg = KSharedConfig::openConfig()->group(configGroup);
    Settings s;
    s.remember = cfg.readEntry("Remember", false);
    s.view = KisSelectAndMaskDialog::ViewMode(qBound(0, cfg.readEntry("View", 0), int(KisSelectAndMaskDialog::ViewModeCount) - 1));
    s.onionTransparency = cfg.readEntry("OnionTransparency", 50);
    s.overlayOpacity = cfg.readEntry("OverlayOpacity", 50);
    s.blackWhiteOpacity = cfg.readEntry("BlackWhiteOpacity", 100);
    s.layersTransparency = cfg.readEntry("LayersTransparency", 100);
    s.overlayColor = cfg.readEntry("OverlayColor", QColor(255, 0, 0));
    s.highQuality = cfg.readEntry("HighQuality", false);
    s.brushSize = cfg.readEntry("BrushSize", 25);
    if (s.remember) {
        // Remember Settings keeps the refinement values for every image
        s.params.radius = cfg.readEntry("Radius", 0.0);
        s.params.smartRadius = cfg.readEntry("SmartRadius", false);
        s.params.smooth = cfg.readEntry("Smooth", 0.0);
        s.params.feather = cfg.readEntry("Feather", 0.0);
        s.params.contrast = cfg.readEntry("Contrast", 0.0);
        s.params.shiftEdge = cfg.readEntry("ShiftEdge", 0.0);
        s.params.decontaminate = cfg.readEntry("Decontaminate", false);
        s.params.amount = cfg.readEntry("Amount", 100.0);
        s.output = KisSelectAndMaskDialog::Output(qBound(0, cfg.readEntry("Output", 0), 5));
        s.sampleAllLayers = cfg.readEntry("SampleAllLayers", false);
    }
    return s;
}

void saveSettings(const Settings &s)
{
    KConfigGroup cfg = KSharedConfig::openConfig()->group(configGroup);
    cfg.writeEntry("Remember", s.remember);
    cfg.writeEntry("View", int(s.view));
    cfg.writeEntry("OnionTransparency", s.onionTransparency);
    cfg.writeEntry("OverlayOpacity", s.overlayOpacity);
    cfg.writeEntry("BlackWhiteOpacity", s.blackWhiteOpacity);
    cfg.writeEntry("LayersTransparency", s.layersTransparency);
    cfg.writeEntry("OverlayColor", s.overlayColor);
    cfg.writeEntry("HighQuality", s.highQuality);
    cfg.writeEntry("BrushSize", s.brushSize);
    if (s.remember) {
        cfg.writeEntry("Radius", double(s.params.radius));
        cfg.writeEntry("SmartRadius", s.params.smartRadius);
        cfg.writeEntry("Smooth", double(s.params.smooth));
        cfg.writeEntry("Feather", double(s.params.feather));
        cfg.writeEntry("Contrast", double(s.params.contrast));
        cfg.writeEntry("ShiftEdge", double(s.params.shiftEdge));
        cfg.writeEntry("Decontaminate", s.params.decontaminate);
        cfg.writeEntry("Amount", double(s.params.amount));
        cfg.writeEntry("Output", int(s.output));
        cfg.writeEntry("SampleAllLayers", s.sampleAllLayers);
    }
}

QImage readMask(KisSelectionSP selection, const QRect &bounds)
{
    QImage m(bounds.size(), QImage::Format_Grayscale8);
    m.fill(0);
    if (!selection) return m;
    KisPixelSelectionSP ps = selection->projection();
    for (int y = 0; y < bounds.height(); ++y) {
        ps->readBytes(m.scanLine(y), bounds.x(), bounds.y() + y, bounds.width(), 1);
    }
    return m;
}

KisPixelSelectionSP toPixelSelection(const QImage &mask, const QRect &bounds, KisImageSP image)
{
    KisPixelSelectionSP ps = new KisPixelSelection(new KisDefaultBounds(image));
    for (int y = 0; y < bounds.height(); ++y) {
        ps->writeBytes(mask.constScanLine(y), bounds.x(), bounds.y() + y, bounds.width(), 1);
    }
    ps->invalidateOutlineCache();
    return ps;
}

QImage scaledToFit(const QImage &img, int maxDim)
{
    if (img.width() <= maxDim && img.height() <= maxDim) return img;
    return img.scaled(QSize(maxDim, maxDim), Qt::KeepAspectRatio, Qt::SmoothTransformation);
}

/// the layer's pixels, decontaminated when asked, as a device in its colour space
KisPaintDeviceSP outputPixels(KisLayerSP layer, const QImage &mask, const QRect &bounds,
                              const KisSelectAndMaskRefiner::Params &params)
{
    KisPaintDeviceSP src = layer->projection();
    KisPaintDeviceSP dev = new KisPaintDevice(*src);
    if (params.decontaminate) {
        const QImage pixels = src->convertToQImage(nullptr, bounds.x(), bounds.y(), bounds.width(), bounds.height());
        const QImage fixed = KisSelectAndMaskRefiner::decontaminate(pixels, mask, params.radius + params.feather, params.amount);
        dev->convertFromQImage(fixed, nullptr, bounds.x(), bounds.y());
    }
    return dev;
}

KisPaintDeviceSP maskedPixels(KisPaintDeviceSP pixels, KisPixelSelectionSP ps, const QRect &bounds)
{
    KisPaintDeviceSP out = new KisPaintDevice(pixels->colorSpace());
    KisSelectionSP sel = new KisSelection(KisPaintDeviceSP(ps.data()), KritaUtils::CopySnapshot,
                                          ps->defaultBounds(), KisImageResolutionProxySP(new KisImageResolutionProxy(nullptr)));
    KisPainter p(out, sel);
    p.bitBlt(bounds.topLeft(), pixels, bounds);
    p.end();
    return out;
}

void openAsNewDocument(KisViewManager *view, KisPaintDeviceSP pixels, KisPixelSelectionSP mask, const QString &name)
{
    KisImageSP src = view->image();
    KisDocument *doc = KisPart::instance()->createDocument();
    doc->documentInfo()->setAboutInfo("title", i18n("Untitled"));
    KisImageSP image = new KisImage(doc->createUndoStore(), src->width(), src->height(), pixels->colorSpace(), name);
    image->setResolution(src->xRes(), src->yRes());
    KisPaintLayerSP layer = new KisPaintLayer(image.data(), name, OPACITY_OPAQUE_U8, pixels->colorSpace());
    KisPainter::copyAreaOptimized(QPoint(), pixels, layer->paintDevice(), src->bounds());
    image->addNode(layer.data(), image->rootLayer());
    if (mask) {
        KisTransparencyMaskSP tm = new KisTransparencyMask(image, i18n("Layer Mask"));
        tm->initSelection(KisPaintDeviceSP(mask.data()), layer);
        image->addNode(tm.data(), layer);
    }
    doc->setCurrentImage(image);
    KisPart::instance()->addDocument(doc);
    view->mainWindow()->addViewAndNotifyLoadingCompleted(doc);
}

}

namespace KisSelectAndMask {

void run(KisViewManager *view)
{
    run(view, KisNodeSP());
}

void run(KisViewManager *view, KisNodeSP fromMask)
{
    if (!view || !view->image() || !view->canvasBase()) return;
    KisImageSP image = view->image();
    KisMask *sourceMask = dynamic_cast<KisMask *>(fromMask.data());
    KisLayerSP layer = sourceMask ? KisLayerSP(qobject_cast<KisLayer *>(fromMask->parent().data()))
                                  : view->activeLayer();
    if (!layer) return;
    if (!view->blockUntilOperationsFinished(image)) return;

    const QRect bounds = image->bounds();
    // the canvas selection, or the mask the command was started from
    KisSelectionSP selection = view->selection();
    KisSelectionSP startSelection = sourceMask ? sourceMask->selection() : selection;

    // full-size sources, made on first use
    QImage layerPixels, allPixels;
    auto fullGuide = [&](bool all) -> const QImage & {
        QImage &cache = all ? allPixels : layerPixels;
        if (cache.isNull()) {
            KisPaintDeviceSP dev = all ? image->projection() : layer->projection();
            cache = dev->convertToQImage(nullptr, bounds.x(), bounds.y(), bounds.width(), bounds.height());
        }
        return cache;
    };
    QImage fullMask;
    auto startMask = [&]() -> const QImage & {
        if (fullMask.isNull()) fullMask = readMask(startSelection, bounds);
        return fullMask;
    };

    KisSelectAndMaskDialog::Source source;
    source.imageSize = bounds.size();
    source.title = layer->name();
    source.guide = [&](int maxDim, bool all) { return scaledToFit(fullGuide(all), maxDim).convertToFormat(QImage::Format_RGB32); };
    source.mask = [&](int maxDim) { return scaledToFit(startMask(), maxDim).convertToFormat(QImage::Format_Grayscale8); };

    Settings startSettings = loadSettings();
    if (sourceMask) {
        // started from a layer mask: the result goes back into it
        startSettings.output = KisSelectAndMaskDialog::OutLayerMask;
    }
    KisSelectAndMaskDialog dialog(source, startSettings, view->mainWindowAsQWidget());
    const bool accepted = dialog.exec() == QDialog::Accepted;
    const Settings s = dialog.settings();
    saveSettings(s);
    if (!accepted) return;

    // render the result at full size
    QApplication::setOverrideCursor(Qt::WaitCursor);
    QImage mask = startMask().copy();
    QImage area;
    KisSelectAndMaskRefiner::applyEdits(mask, area, dialog.edits(), 1.0,
                                        fullGuide(s.sampleAllLayers).convertToFormat(QImage::Format_ARGB32));
    bool anyArea = false;
    for (const KisSelectAndMaskRefiner::Edit &e : dialog.edits()) {
        anyArea = anyArea || e.kind == KisSelectAndMaskRefiner::Edit::RefineAdd;
    }
    const QImage refined = KisSelectAndMaskRefiner::refine(fullGuide(s.sampleAllLayers), mask,
                                                           anyArea ? area : QImage(), s.params);
    KisPixelSelectionSP ps = toPixelSelection(refined, bounds, image);
    QApplication::restoreOverrideCursor();

    const KUndo2MagicString undoName = kundo2_i18n("Select and Mask");
    switch (s.output) {
    case KisSelectAndMaskDialog::OutSelection: {
        KisSelectionToolHelper helper(view->canvasBase(), undoName);
        helper.selectPixelSelection(ps, SELECTION_REPLACE);
        break;
    }
    case KisSelectAndMaskDialog::OutLayerMask: {
        if (sourceMask && sourceMask->selection()) {
            // back into the mask it started from
            KisPixelSelectionSP dst = sourceMask->selection()->pixelSelection();
            KisNodeSP maskNode = fromMask;
            KisProcessingApplicator ap(image, nullptr, KisProcessingApplicator::NONE, KisImageSignalVector(), undoName);
            ap.applyCommand(new KisCommandUtils::LambdaCommand([dst, ps, bounds, maskNode]() mutable {
                                KisTransaction t(dst);
                                dst->clear();
                                KisPainter::copyAreaOptimized(bounds.topLeft(), KisPaintDeviceSP(ps.data()),
                                                              KisPaintDeviceSP(dst.data()), bounds);
                                dst->invalidateOutlineCache();
                                maskNode->setDirty();
                                return t.endAndTake();
                            }),
                            KisStrokeJobData::SEQUENTIAL, KisStrokeJobData::NORMAL);
            ap.end();
            break;
        }
        KisTransparencyMaskSP tm = new KisTransparencyMask(image, i18n("Layer Mask"));
        tm->initSelection(KisPaintDeviceSP(ps.data()), layer);
        KisProcessingApplicator ap(image, nullptr, KisProcessingApplicator::NONE, KisImageSignalVector(), undoName);
        ap.applyCommand(new KisImageLayerAddCommand(image, tm, layer, KisNodeSP()),
                        KisStrokeJobData::SEQUENTIAL, KisStrokeJobData::NORMAL);
        if (selection) {
            ap.applyCommand(new KisDeselectActiveSelectionCommand(selection, image),
                            KisStrokeJobData::SEQUENTIAL, KisStrokeJobData::NORMAL);
        }
        ap.end();
        break;
    }
    case KisSelectAndMaskDialog::OutNewLayer:
    case KisSelectAndMaskDialog::OutNewLayerWithMask: {
        const bool withMask = s.output == KisSelectAndMaskDialog::OutNewLayerWithMask;
        KisPaintDeviceSP pixels = outputPixels(layer, refined, bounds, s.params);
        if (!withMask) pixels = maskedPixels(pixels, ps, bounds);
        KisPaintLayerSP newLayer = new KisPaintLayer(image.data(), layer->name() + i18n(" copy"),
                                                     OPACITY_OPAQUE_U8, pixels->colorSpace());
        KisPainter::copyAreaOptimized(bounds.topLeft(), pixels, newLayer->paintDevice(), bounds);
        KisProcessingApplicator ap(image, nullptr, KisProcessingApplicator::NONE, KisImageSignalVector(), undoName);
        ap.applyCommand(new KisImageLayerAddCommand(image, newLayer, layer->parent(), KisNodeSP(layer)),
                        KisStrokeJobData::SEQUENTIAL, KisStrokeJobData::NORMAL);
        if (withMask) {
            KisTransparencyMaskSP tm = new KisTransparencyMask(image, i18n("Layer Mask"));
            tm->initSelection(KisPaintDeviceSP(ps.data()), KisLayerSP(newLayer.data()));
            ap.applyCommand(new KisImageLayerAddCommand(image, tm, newLayer, KisNodeSP()),
                            KisStrokeJobData::SEQUENTIAL, KisStrokeJobData::NORMAL);
        }
        if (selection) {
            ap.applyCommand(new KisDeselectActiveSelectionCommand(selection, image),
                            KisStrokeJobData::SEQUENTIAL, KisStrokeJobData::NORMAL);
        }
        ap.end();
        // the original layer is hidden, as in the classic editor
        KisLayerPropertiesIcons::setNodePropertyAutoUndo(layer, KisLayerPropertiesIcons::visible, false, image);
        break;
    }
    case KisSelectAndMaskDialog::OutNewDocument:
    case KisSelectAndMaskDialog::OutNewDocumentWithMask: {
        const bool withMask = s.output == KisSelectAndMaskDialog::OutNewDocumentWithMask;
        KisPaintDeviceSP pixels = outputPixels(layer, refined, bounds, s.params);
        if (!withMask) pixels = maskedPixels(pixels, ps, bounds);
        openAsNewDocument(view, pixels, withMask ? ps : KisPixelSelectionSP(), layer->name());
        break;
    }
    }
}

}
