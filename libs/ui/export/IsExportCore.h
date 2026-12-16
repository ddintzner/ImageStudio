/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef IS_EXPORT_CORE_H
#define IS_EXPORT_CORE_H

#include <QByteArray>
#include <QImage>
#include <QMap>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QVector>

#include "kritaui_export.h"

/**
 * Plain-Qt pieces of Quick Export and Export As: the per-asset settings,
 * the file encoders (PNG, PNG-8, JPG, GIF) and file naming. Nothing in here
 * knows about layers or documents, so the dialog and the encoders can be
 * tested without the rest of the app.
 */
namespace IsExport
{
enum Format { PNG = 0, JPG = 1, GIF = 2, SVG = 3, FormatCount };

/// "PNG", "JPG", "GIF", "SVG"
KRITAUI_EXPORT QString formatName(int format);
/// "png", "jpg", "gif", "svg"
KRITAUI_EXPORT QString extension(int format);
/// format from a name ("png", "JPG"...), PNG when unknown
KRITAUI_EXPORT int formatFromName(const QString &name);

/// Resample methods of the Image Size section, in menu order
enum Resample {
    BicubicAutomatic = 0, PreserveDetails, BicubicSmoother, BicubicSharper,
    Bicubic, Bilinear, NearestNeighbor, ResampleCount
};
KRITAUI_EXPORT QStringList resampleNames();

/// One asset's settings in Export As (and what Quick Export uses)
struct KRITAUI_EXPORT Settings {
    int format {PNG};
    bool transparency {true};    ///< PNG and GIF
    bool smallerFile {false};    ///< PNG: 8-bit palette (PNG-8)
    int quality {90};            ///< JPG, 1..100
    QSize imageSize;             ///< output pixels, before the canvas
    int resample {BicubicAutomatic};
    QSize canvasSize;            ///< output canvas, image centred on it
    bool copyrightMetadata {false};
    bool convertToSrgb {true};
    bool embedProfile {false};   ///< PNG and JPG

    bool operator==(const Settings &o) const;
    bool operator!=(const Settings &o) const { return !(*this == o); }
};

/// A "Scale All" row: a size multiplier and the file name suffix
struct KRITAUI_EXPORT Scale {
    double factor {1.0};
    QString suffix;
};
/// The Size menu of a Scale All row ("0.5x" ... "5x")
KRITAUI_EXPORT QVector<double> scaleFactors();
KRITAUI_EXPORT QString scaleLabel(double factor);

/**
 * Puts @p image (already at Settings::imageSize) on the output canvas:
 * centred, transparent around it (white for JPG or with Transparency off).
 */
KRITAUI_EXPORT QImage placeOnCanvas(const QImage &image, const Settings &s);

/**
 * Encodes @p image (ARGB, at its final canvas size) as @p s.format
 * (PNG, JPG or GIF; SVG is built elsewhere). @p text holds metadata
 * ("Author", "Copyright"...) that goes in only with copyrightMetadata.
 */
KRITAUI_EXPORT QByteArray encode(const QImage &image, const Settings &s,
                                 const QMap<QString, QString> &text = {},
                                 QString *error = nullptr);

/**
 * Up to @p maxColors colours (alpha kept) with median cut and
 * Floyd-Steinberg dithering; returns an Indexed8 image whose colour table
 * carries alpha. Used for PNG-8 and GIF.
 */
KRITAUI_EXPORT QImage quantize(const QImage &image, int maxColors = 256, bool dither = true);

/// GIF89a of an Indexed8 image; entries with alpha < 128 become transparent
KRITAUI_EXPORT QByteArray writeGif(const QImage &indexed, bool transparency);

/**
 * A raster SVG: the PNG of @p image embedded in an <svg> sized to it
 * (what the classic editor writes for pixel layers).
 */
KRITAUI_EXPORT QByteArray rasterSvg(const QImage &image);

/// Characters a file name can't hold become "-", trimmed, never empty
KRITAUI_EXPORT QString safeFileName(const QString &name);

/// "123.4 KB", "1.2 MB"
KRITAUI_EXPORT QString formatFileSize(qint64 bytes);
}

#endif
