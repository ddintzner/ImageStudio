/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisNewDocumentDialog.h"

#include <KoColor.h>
#include <KoColorModelStandardIds.h>
#include <KoColorProfile.h>
#include <KoColorSpace.h>
#include <KoColorSpaceRegistry.h>

#include "KisDocument.h"
#include "KisPart.h"
#include "kis_config.h"

namespace
{
KoID modelId(KisNewDocumentDialog::ColorMode mode)
{
    switch (mode) {
    case KisNewDocumentDialog::Grayscale: return GrayAColorModelID;
    case KisNewDocumentDialog::CMYKColor: return CMYKAColorModelID;
    case KisNewDocumentDialog::LabColor: return LABAColorModelID;
    case KisNewDocumentDialog::RGBColor: break;
    }
    return RGBAColorModelID;
}

KoID depthId(KisNewDocumentDialog::BitDepth depth)
{
    switch (depth) {
    case KisNewDocumentDialog::Depth16: return Integer16BitsColorDepthID;
    case KisNewDocumentDialog::Depth32: return Float32BitsColorDepthID;
    case KisNewDocumentDialog::Depth8: break;
    }
    return Integer8BitsColorDepthID;
}
}

KisDocument *KisNewDocumentDialog::createDocument(const Spec &spec)
{
    KoColorSpaceRegistry *registry = KoColorSpaceRegistry::instance();
    const QString model = modelId(spec.mode).id();
    const QString depth = depthId(spec.depth).id();
    const KoColorSpace *cs = spec.profile.isEmpty()
        ? registry->colorSpace(model, depth)
        : registry->colorSpace(model, depth, spec.profile);
    if (!cs) {
        cs = registry->colorSpace(model, depth);
    }
    if (!cs) {
        return nullptr;
    }

    // White, black and color backgrounds give one "Background" layer, a
    // transparent background gives one empty layer, as the classic editor does.
    KisConfig::BackgroundStyle style = KisConfig::RASTER_LAYER;
    QColor qc = spec.backgroundColor;
    if (spec.background == Transparent) {
        style = KisConfig::CANVAS_COLOR;
        qc = QColor(0, 0, 0, 0);
    } else {
        qc.setAlpha(255);
    }
    const KoColor bgColor(qc, cs);

    // Krita keeps resolution in pixels per point
    const double resolution = spec.ppi / 72.0;

    KisDocument *doc = static_cast<KisDocument *>(KisPart::instance()->createDocument());
    doc->newImage(spec.name, spec.widthPx, spec.heightPx, cs, bgColor, style, 1, QString(), resolution);
    doc->setModified(false);
    return doc;
}
