/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisLayerMaskEditing.h"

#include <QTimer>
#include <QVariant>

#include <KoCanvasResourceProvider.h>
#include <KoCanvasResourcesIds.h>
#include <KoColorSpace.h>
#include <KoColorSpaceRegistry.h>
#include <KoCompositeOpRegistry.h>
#include <KisLayerMaskLink.h>
#include <KisViewManager.h>
#include <kis_canvas_resource_provider.h>

#include "kis_adjustment_layer.h"
#include "kis_clipboard.h"
#include "kis_command_utils.h"
#include "kis_image.h"
#include "kis_node.h"
#include "kis_node_manager.h"
#include "kis_paint_device.h"
#include "kis_painter.h"
#include "kis_processing_applicator.h"
#include "kis_selection.h"
#include "kis_sequential_iterator.h"
#include "kis_transaction.h"
#include "commands/KisDeselectActiveSelectionCommand.h"

namespace KisLayerMaskEditing {

bool isMaskTarget(KisNodeSP node)
{
    if (!node) return false;
    if (KisLayerMaskLink::isLayerMask(node)) return true;
    // an adjustment layer is painted through its own mask; the Layers panel
    // frames that mask when its thumbnail was clicked
    if (dynamic_cast<KisAdjustmentLayer *>(node.data()) && !KisLayerMaskLink::maskOf(node)) {
        return node->property("imagestudioMaskActive").toBool();
    }
    return false;
}

quint8 greyOf(const KoColor &color)
{
    // the value the mask stores for this colour (the same conversion a
    // brush stroke on the mask uses)
    KoColor alpha = color.convertedTo(KoColorSpaceRegistry::instance()->alpha8());
    return alpha.data()[0];
}

KoColor greyColor(const KoColor &color)
{
    // the mask value shown as a grey (alpha converts through Lab lightness)
    KoColor alpha(KoColorSpaceRegistry::instance()->alpha8());
    alpha.data()[0] = greyOf(color);
    return alpha.convertedTo(KoColorSpaceRegistry::instance()->rgb8());
}

namespace {

/// the grey (sRGB 8-bit) each mask value is shown as
struct GreyLut {
    quint8 v[256];
    GreyLut() {
        const KoColorSpace *alpha8 = KoColorSpaceRegistry::instance()->alpha8();
        const KoColorSpace *rgb8 = KoColorSpaceRegistry::instance()->rgb8();
        for (int i = 0; i < 256; ++i) {
            KoColor a(alpha8);
            a.data()[0] = quint8(i);
            v[i] = a.convertedTo(rgb8).data()[1]; // BGRA, any channel of a grey
        }
    }
};

const GreyLut &greyLut()
{
    static const GreyLut lut;
    return lut;
}

/// fills \p rc of a mask device with one grey, through the selection
void fillDevice(KisPaintDeviceSP device, KisSelectionSP selection, const QRect &rc, quint8 grey)
{
    if (rc.isEmpty()) return;
    KoColor c(device->colorSpace());
    device->colorSpace()->setOpacity(c.data(), grey, 1);
    if (device->colorSpace()->pixelSize() == 1) {
        c.data()[0] = grey;
    }

    KisPaintDeviceSP fill = new KisPaintDevice(device->colorSpace());
    fill->fill(rc, c);

    KisPainter gc(device);
    gc.setCompositeOpId(COMPOSITE_COPY);
    if (selection) {
        gc.setSelection(selection);
    }
    gc.bitBlt(rc.topLeft(), fill, rc);
    gc.end();
}

} // namespace

bool fillMask(KisImageSP image, KisNodeSP mask, KisSelectionSP selection,
              const KoColor &fillColor, const KUndo2MagicString &name, bool deselectAfter)
{
    if (!image || !mask || !mask->paintDevice() || !mask->isEditable()) return false;

    const quint8 grey = greyOf(fillColor);
    KisProcessingApplicator ap(image, mask, KisProcessingApplicator::NONE,
                               KisImageSignalVector(), name);
    // the rect is worked out here: the command lives in the image's undo
    // stack, so it must not hold the image
    const QRect rc = selection ? selection->selectedExactRect() : image->bounds();
    ap.applyCommand(new KisCommandUtils::LambdaCommand([mask, selection, grey, rc]() mutable -> KUndo2Command * {
                        KisPaintDeviceSP device = mask->paintDevice();
                        KisTransaction transaction(device);
                        fillDevice(device, selection, rc, grey);
                        mask->setDirty(rc);
                        return transaction.endAndTake();
                    }),
                    KisStrokeJobData::SEQUENTIAL, KisStrokeJobData::EXCLUSIVE);
    if (deselectAfter && selection) {
        // the classic editor drops the selection after a cut (same undo step)
        // EXCLUSIVE, like Select > Deselect: dropping the selection changes
        // the node graph, which must not overlap the recompositing that the
        // mask change above starts
        ap.applyCommand(new KisDeselectActiveSelectionCommand(selection, image),
                        KisStrokeJobData::SEQUENTIAL, KisStrokeJobData::EXCLUSIVE);
    }
    ap.end();
    return true;
}

bool copyFromMask(KisViewManager *view, bool cut)
{
    if (!view || !view->image()) return false;
    KisNodeSP mask = view->activeNode();
    if (!KisLayerMaskLink::isLayerMask(mask) || !mask->paintDevice()) return false;

    KisImageSP image = view->image();
    KisSelectionSP selection = view->selection();
    const QRect rc = selection ? selection->selectedExactRect() : image->bounds();
    if (rc.isEmpty()) return true;

    // the mask's greys as an RGB image; outside the selection is transparent
    const GreyLut &lut = greyLut();
    KisPaintDeviceSP src = mask->paintDevice();
    KisPaintDeviceSP clip = new KisPaintDevice(KoColorSpaceRegistry::instance()->rgb8());
    {
        KisSequentialConstIterator srcIt(src, rc);
        KisSequentialIterator dstIt(clip, rc);
        if (selection) {
            KisPaintDeviceSP selDev = selection->projection();
            KisSequentialConstIterator selIt(selDev, rc);
            while (srcIt.nextPixel() && dstIt.nextPixel() && selIt.nextPixel()) {
                const quint8 v = lut.v[src->colorSpace()->opacityU8(srcIt.oldRawData())];
                const quint8 a = selDev->colorSpace()->opacityU8(selIt.oldRawData());
                quint8 *d = dstIt.rawData(); // BGRA
                d[0] = d[1] = d[2] = v;
                d[3] = a;
            }
        } else {
            while (srcIt.nextPixel() && dstIt.nextPixel()) {
                const quint8 v = lut.v[src->colorSpace()->opacityU8(srcIt.oldRawData())];
                quint8 *d = dstIt.rawData();
                d[0] = d[1] = d[2] = v;
                d[3] = 255;
            }
        }
    }
    KisClipboard::instance()->setClip(clip, rc.topLeft());

    if (cut) {
        const KoColor bg = view->canvasResourceProvider()
            ? view->canvasResourceProvider()->bgColor()
            : KoColor(Qt::black, KoColorSpaceRegistry::instance()->rgb8());
        fillMask(image, mask, selection, bg, kundo2_i18n("Cut"), true);
    }
    return true;
}

bool pasteIntoMask(KisImageSP image, KisNodeSP mask, KisPaintDeviceSP clip)
{
    if (!image || !mask || !clip || !mask->paintDevice() || !mask->isEditable()) return false;

    // the clip's transparency (from RGBA) and its greys (the same conversion
    // a brush colour gets on the mask), mixed over the mask
    KisPaintDeviceSP rgb = new KisPaintDevice(*clip);
    rgb->convertTo(KoColorSpaceRegistry::instance()->rgb8());
    const QRect rc = rgb->exactBounds();
    if (rc.isEmpty()) return false;
    KisPaintDeviceSP greys = new KisPaintDevice(*rgb);
    greys->convertTo(KoColorSpaceRegistry::instance()->alpha8());

    KisProcessingApplicator ap(image, mask, KisProcessingApplicator::NONE,
                               KisImageSignalVector(), kundo2_i18n("Paste"));
    ap.applyCommand(new KisCommandUtils::LambdaCommand([mask, rgb, greys, rc]() mutable -> KUndo2Command * {
                        KisPaintDeviceSP device = mask->paintDevice();
                        const KoColorSpace *cs = device->colorSpace();
                        KisTransaction transaction(device);
                        KisSequentialConstIterator rgbIt(rgb, rc);
                        KisSequentialConstIterator greyIt(greys, rc);
                        KisSequentialIterator dstIt(device, rc);
                        while (rgbIt.nextPixel() && greyIt.nextPixel() && dstIt.nextPixel()) {
                            const quint8 a = rgbIt.oldRawData()[3];
                            if (!a) continue;
                            // the conversion already multiplied the grey by the clip's alpha
                            const int grey = greyIt.oldRawData()[0];
                            const int old = cs->opacityU8(dstIt.rawData());
                            const quint8 v = quint8(qMin(255, grey + (old * (255 - a) + 127) / 255));
                            cs->setOpacity(dstIt.rawData(), v, 1);
                        }
                        mask->setDirty(rc);
                        return transaction.endAndTake();
                    }),
                    KisStrokeJobData::SEQUENTIAL, KisStrokeJobData::EXCLUSIVE);
    ap.end();
    return true;
}

// ---------------------------------------------------------------------------

GreySwatches::GreySwatches(KisViewManager *view, KoCanvasResourceProvider *resources, QObject *parent)
    : QObject(parent)
    , m_view(view)
    , m_resources(resources)
{
    connect(m_resources, &KoCanvasResourceProvider::canvasResourceChanged,
            this, &GreySwatches::slotResourceChanged);
    connect(Notifier::instance(), &Notifier::sigEditTargetChanged, this, &GreySwatches::update);
}

void GreySwatches::setColors(const KoColor &fg, const KoColor &bg)
{
    m_updating = true;
    // background first: some colour selectors follow the last one set
    m_resources->setBackgroundColor(bg);
    m_resources->setForegroundColor(fg);
    m_updating = false;
}

void GreySwatches::update()
{
    const bool onMask = m_view && isMaskTarget(m_view->activeNode());
    if (onMask == m_active) return;
    m_active = onMask;

    if (onMask) {
        m_savedFg = m_resources->foregroundColor();
        m_savedBg = m_resources->backgroundColor();
        m_haveSaved = true;
        setColors(greyColor(m_savedFg), greyColor(m_savedBg));
    } else if (m_haveSaved) {
        // the colours from before the mask was targeted come back
        setColors(m_savedFg, m_savedBg);
        m_haveSaved = false;
    }
    Q_EMIT sigActiveChanged(m_active);
}

bool GreySwatches::resetForMask()
{
    if (!m_active) return false;
    const KoColorSpace *rgb8 = KoColorSpaceRegistry::instance()->rgb8();
    setColors(KoColor(Qt::white, rgb8), KoColor(Qt::black, rgb8));
    return true;
}

void GreySwatches::slotResourceChanged(int key, const QVariant &value)
{
    if (!m_active || m_updating) return;
    if (key != KoCanvasResource::ForegroundColor && key != KoCanvasResource::BackgroundColor) return;

    // a colour picked while on the mask lands as its grey (set once the
    // other listeners have seen the change)
    const KoColor color = value.value<KoColor>();
    const QColor q = color.toQColor();
    const int spread = qMax(q.red(), qMax(q.green(), q.blue())) - qMin(q.red(), qMin(q.green(), q.blue()));
    if (spread <= 2) return;

    const KoColor grey = greyColor(color);
    QTimer::singleShot(0, this, [this, key, grey]() {
        if (!m_active) return;
        m_updating = true;
        if (key == KoCanvasResource::ForegroundColor) {
            m_resources->setForegroundColor(grey);
        } else {
            m_resources->setBackgroundColor(grey);
        }
        m_updating = false;
    });
}

Notifier *Notifier::instance()
{
    static Notifier *s_instance = new Notifier();
    return s_instance;
}

} // namespace KisLayerMaskEditing
