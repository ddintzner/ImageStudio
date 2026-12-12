/*
 * SPDX-FileCopyrightText: 2016 Boudewijn Rempt <boud@valdyas.org>
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

#include <KisOpenTiming.h>
#include <kis_image.h>
#include <kis_paint_device.h>
#include <QImage>
#include "kra_import.h"

#include <kpluginfactory.h>

#include <KisDocument.h>
#include <kis_image.h>

#include "kra_converter.h"

K_PLUGIN_FACTORY_WITH_JSON(ImportFactory, "krita_kra_import.json", registerPlugin<KraImport>();)

KraImport::KraImport(QObject *parent, const QVariantList &) : KisImportExportFilter(parent)
{
}

KraImport::~KraImport()
{
}

KisImportExportErrorCode KraImport::convert(KisDocument *document, QIODevice *io,  KisPropertiesConfigurationSP /*configuration*/)
{
    KraConverter kraConverter(document);
    KisImportExportErrorCode result = kraConverter.buildImage(io);
    if (result.isOk()) {
        KisNodeSP preActivatedNode = !kraConverter.activeNodes().isEmpty() ? kraConverter.activeNodes().first() : nullptr;
        KisImageSP image = kraConverter.image();

        /**
         * ImageStudio: like the classic editor, show the composite saved in
         * the file at once and render the layers in the background, instead
         * of blocking (with the "Waiting for image operation" popup) until
         * every layer, effect and adjustment has been rendered. The
         * rendered result replaces the stored one patch by patch; it is the
         * same picture, so nothing visibly changes.
         */
        QImage stored;
        if (document->asyncInitialRefresh() && image && image->projection()) {
            stored = kraConverter.storedMergedImage();
            if (stored.size() != image->bounds().size()) {
                stored = QImage();
            }
        }

        if (!stored.isNull()) {
            KisOpenTiming::Scope timing("set-image (async render)");
            document->setCurrentImage(image, false, preActivatedNode);
            if (stored.format() != QImage::Format_ARGB32) {
                stored = stored.convertToFormat(QImage::Format_ARGB32);
            }
            image->projection()->convertFromQImage(stored, nullptr, 0, 0);
            image->refreshGraphAsync(KisNodeSP(), QVector<QRect>({image->bounds()}), QRect());
        } else {
            KisOpenTiming::Scope timing("set-image (render and wait)");
            document->setCurrentImage(image, true, preActivatedNode);
        }

        if (kraConverter.assistants().size() > 0) {
            document->setAssistants(kraConverter.assistants());
        }
        if (kraConverter.storyboardItemList().size() > 0) {
            document->setStoryboardItemList(kraConverter.storyboardItemList(), true);
        }
        if (kraConverter.storyboardCommentList().size() > 0) {
            document->setStoryboardCommentList(kraConverter.storyboardCommentList(), true);
        }
    }
    return result;
}

#include <kra_import.moc>

