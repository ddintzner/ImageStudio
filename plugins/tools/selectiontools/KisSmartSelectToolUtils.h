/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_SMART_SELECT_TOOL_UTILS_H
#define KIS_SMART_SELECT_TOOL_UTILS_H

#include <QImage>
#include <QRect>
#include <QVector>

#include <kis_paint_device.h>
#include <kis_pixel_selection.h>
#include <kis_default_bounds.h>
#include <kis_selection.h>

#include <cstring>
#include <kis_types.h>

#include <selectandmask/KisSmartSelect.h>

/**
 * Glue between the Quick/Object Selection tools and the plain-Qt engine
 * (KisSmartSelect): reading layer pixels and the current selection as
 * QImages, and turning a result mask back into a pixel selection.
 */
namespace KisSmartSelectToolUtils {

/// Reads @p device (a copy taken when the stroke starts) as RGB images
inline KisSmartSelect::ReadPixels readPixels(KisPaintDeviceSP device)
{
    return [device](const QRect &rect, const QSize &size) mutable -> QImage {
        if (rect.isEmpty()) return QImage();
        QImage img;
        if (size.width() * 2 < rect.width() && size.height() * 2 < rect.height()) {
            // much smaller: let the device build a thumbnail instead of
            // converting every pixel first
            img = device->createThumbnailUncached(size.width(), size.height(), rect);
        } else {
            img = device->convertToQImage(nullptr, rect);
        }
        if (img.size() != size) {
            img = img.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        }
        return img.convertToFormat(QImage::Format_ARGB32);
    };
}

/// Reads the selection @p selection (may be null) as Grayscale8 masks
inline KisSmartSelect::ReadMask readMask(KisPixelSelectionSP selection)
{
    return [selection](const QRect &rect) -> QImage {
        if (!selection || rect.isEmpty()) return QImage();
        QVector<quint8> bytes(rect.width() * rect.height());
        selection->readBytes(bytes.data(), rect);
        QImage m(rect.size(), QImage::Format_Grayscale8);
        for (int y = 0; y < rect.height(); ++y) {
            memcpy(m.scanLine(y), bytes.constData() + y * rect.width(), size_t(rect.width()));
        }
        return m;
    };
}

/// A pixel selection holding @p mask at @p rect
inline KisPixelSelectionSP toPixelSelection(const QImage &mask, const QRect &rect, KisPaintDeviceSP boundsSource)
{
    KisPixelSelectionSP sel = new KisPixelSelection(new KisSelectionDefaultBounds(boundsSource));
    if (mask.isNull() || rect.isEmpty()) return sel;
    const QImage m = mask.convertToFormat(QImage::Format_Grayscale8);
    QVector<quint8> bytes(rect.width() * rect.height());
    for (int y = 0; y < rect.height(); ++y) {
        memcpy(bytes.data() + y * rect.width(), m.constScanLine(y), size_t(rect.width()));
    }
    sel->writeBytes(bytes.constData(), rect);
    sel->invalidateOutlineCache();
    return sel;
}

}

#endif
