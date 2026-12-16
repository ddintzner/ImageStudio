/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisToolMagicEraser.h"

#include <QCheckBox>
#include <QHBoxLayout>
#include <QLabel>

#include <KoPointerEvent.h>
#include <KisCursorOverrideLock.h>
#include <kis_command_utils.h>
#include <kis_cursor.h>
#include <kis_fill_painter.h>
#include <kis_image.h>
#include <kis_node.h>
#include <kis_paint_device.h>
#include <kis_pixel_selection.h>
#include <kis_processing_applicator.h>
#include <kis_selection.h>
#include <kis_slider_spin_box.h>
#include <kis_transaction.h>
#include <kis_config.h>
#include <kis_default_bounds.h>
#include <KisImageResolutionProxy.h>

KisToolMagicEraser::KisToolMagicEraser(KoCanvasBase *canvas)
    : KisTool(canvas, KisCursor::eraserCursor())
{
    setObjectName("tool_magic_eraser");
    KisConfig cfg(true);
    m_tolerance = cfg.readEntry("ImageStudioMagicEraserTolerance", 32);
    m_antiAlias = cfg.readEntry("ImageStudioMagicEraserAntiAlias", true);
    m_contiguous = cfg.readEntry("ImageStudioMagicEraserContiguous", true);
    m_sampleAllLayers = cfg.readEntry("ImageStudioMagicEraserSampleAll", false);
}

void KisToolMagicEraser::saveOptions()
{
    KisConfig cfg(false);
    cfg.writeEntry("ImageStudioMagicEraserTolerance", m_tolerance);
    cfg.writeEntry("ImageStudioMagicEraserAntiAlias", m_antiAlias);
    cfg.writeEntry("ImageStudioMagicEraserContiguous", m_contiguous);
    cfg.writeEntry("ImageStudioMagicEraserSampleAll", m_sampleAllLayers);
}

void KisToolMagicEraser::beginPrimaryAction(KoPointerEvent *event)
{
    KisNodeSP node = currentNode();
    KisPaintDeviceSP dev = node ? node->paintDevice() : KisPaintDeviceSP();
    if (!dev || !nodeEditable()) {
        event->ignore();
        return;
    }

    KisCursorOverrideLock cursorLock(KisCursor::waitCursor());

    KisImageSP image = currentImage();
    KisProcessingApplicator applicator(image, node, KisProcessingApplicator::NONE,
                                       KisImageSignalVector(), kundo2_i18n("Magic Eraser"));

    const QPoint pos = convertToImagePixelCoordFloored(event);
    const QRect bounds = image->bounds();
    KisPaintDeviceSP sourceDevice = m_sampleAllLayers ? image->projection() : dev;
    KisSelectionSP eraseSelection = new KisSelection(new KisSelectionDefaultBounds(dev), toQShared(new KisImageResolutionProxy(image)));
    KisPixelSelectionSP selection = eraseSelection->pixelSelection();
    // the classic editor's tolerance runs 0-255 like this threshold
    const int threshold = m_tolerance;
    const bool antiAlias = m_antiAlias;
    const bool contiguous = m_contiguous;

    applicator.applyCommand(new KisCommandUtils::LambdaCommand(
        [dev, node, bounds, pos, sourceDevice, eraseSelection, selection, threshold, antiAlias, contiguous]() mutable -> KUndo2Command * {
            KisFillPainter fillPainter(dev);
            fillPainter.setWidth(bounds.width());
            fillPainter.setHeight(bounds.height());
            fillPainter.setFillThreshold(threshold);
            fillPainter.setAntiAlias(antiAlias);
            fillPainter.setUseCompositing(true);
            if (contiguous) {
                fillPainter.createFloodSelection(selection, pos.x(), pos.y(), sourceDevice, KisPaintDeviceSP());
            } else {
                KoColor reference(sourceDevice->colorSpace());
                sourceDevice->pixel(pos.x(), pos.y(), &reference);
                fillPainter.createSimilarColorsSelection(selection, reference, sourceDevice, bounds, KisPixelSelectionSP());
            }

            const QRect rect = selection->selectedExactRect();
            if (rect.isEmpty()) return nullptr;

            KisTransaction transaction(dev);
            eraseSelection->updateProjection(rect);
            dev->clearSelection(eraseSelection);
            node->setDirty(rect);
            return transaction.endAndTake();
        }),
        KisStrokeJobData::BARRIER, KisStrokeJobData::EXCLUSIVE);

    applicator.end();
}

void KisToolMagicEraser::paint(QPainter &painter, const KoViewConverter &converter)
{
    Q_UNUSED(painter);
    Q_UNUSED(converter);
}

QWidget *KisToolMagicEraser::createOptionWidget()
{
    m_optionsWidget = new QWidget();
    m_optionsWidget->setObjectName(toolId() + " option widget");
    QHBoxLayout *layout = new QHBoxLayout(m_optionsWidget);
    layout->setContentsMargins(0, 0, 0, 0);

    layout->addWidget(new QLabel(i18n("Tolerance:"), m_optionsWidget));
    KisSliderSpinBox *tolerance = new KisSliderSpinBox(m_optionsWidget);
    tolerance->setRange(0, 255);
    tolerance->setValue(m_tolerance);
    tolerance->setMinimumWidth(90);
    layout->addWidget(tolerance);
    connect(tolerance, QOverload<int>::of(&KisSliderSpinBox::valueChanged), this, [this](int v) {
        m_tolerance = v;
        saveOptions();
    });

    auto addCheck = [this, layout](const QString &text, bool *value) {
        QCheckBox *box = new QCheckBox(text, m_optionsWidget);
        box->setChecked(*value);
        layout->addWidget(box);
        connect(box, &QCheckBox::toggled, this, [this, value](bool on) {
            *value = on;
            saveOptions();
        });
    };
    addCheck(i18n("Anti-alias"), &m_antiAlias);
    addCheck(i18n("Contiguous"), &m_contiguous);
    addCheck(i18n("Sample All Layers"), &m_sampleAllLayers);
    layout->addStretch(1);
    return m_optionsWidget;
}
