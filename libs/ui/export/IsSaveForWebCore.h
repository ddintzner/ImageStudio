/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef IS_SAVE_FOR_WEB_CORE_H
#define IS_SAVE_FOR_WEB_CORE_H

#include <QByteArray>
#include <QColor>
#include <QImage>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVector>

#include "kritaui_export.h"

/**
 * Plain-Qt engine of File > Export > Save for Web (Legacy): the settings of
 * one optimized view, colour reduction (the classic palette types), the
 * dither types, matte / transparency handling and the five encoders
 * (GIF incl. animated + interlaced + lossy, JPEG, PNG-8, PNG-24, WBMP).
 *
 * Nothing in here knows about documents or layers, so the window and the
 * encoders can be run and tested without the rest of the app.
 */
namespace IsSfw
{
enum Format { GIF = 0, JPEG, PNG8, PNG24, WBMP, FormatCount };
enum Reduction {
    Perceptual = 0, Selective, Adaptive, Restrictive, Custom,
    BlackWhite, Grayscale, MacOS, Windows, ReductionCount
};
enum Dither { NoDither = 0, Diffusion, Pattern, Noise, DitherCount };
/// JPEG quality names and the values they set
enum JpegLevel { Low = 0, Medium, High, VeryHigh, Maximum, JpegLevelCount };
enum Preview { MonitorColor = 0, LegacyMac, InternetStandard, DocumentProfile, PreviewCount };
enum Metadata { MetaNone = 0, MetaCopyright, MetaCopyrightContact, MetaAllExceptCamera, MetaAll, MetadataCount };
/// Image Size > Quality, in menu order
enum Resample { NearestNeighbor = 0, Bilinear, Bicubic, BicubicSmoother, BicubicSharper, ResampleCount };
/// Looping Options
enum Looping { LoopOnce = 0, LoopForever, LoopOther };

KRITAUI_EXPORT QStringList formatNames();      ///< "GIF", "JPEG", "PNG-8", "PNG-24", "WBMP"
KRITAUI_EXPORT QString extension(int format);   ///< "gif", "jpg", "png", "png", "wbmp"
KRITAUI_EXPORT QStringList reductionNames();    ///< "Perceptual" ... "Windows"
KRITAUI_EXPORT QStringList ditherNames();       ///< "No Dither", "Diffusion", "Pattern", "Noise"
KRITAUI_EXPORT QStringList transparencyDitherNames(); ///< "No Transparency Dither", ...
KRITAUI_EXPORT QStringList jpegLevelNames();    ///< "Low" ... "Maximum"
KRITAUI_EXPORT int jpegLevelQuality(int level); ///< 10, 30, 60, 80, 100
KRITAUI_EXPORT int jpegLevelFor(int quality);   ///< the name a quality falls under
KRITAUI_EXPORT QStringList previewNames();
KRITAUI_EXPORT QStringList metadataNames();
KRITAUI_EXPORT QStringList resampleNames();
KRITAUI_EXPORT QStringList loopingNames();      ///< "Once", "Forever", "Other..."

/// One optimized view's settings (what the right-hand side shows)
struct KRITAUI_EXPORT Settings {
    int format {GIF};

    // GIF / PNG-8 (WBMP uses dither + ditherAmount)
    int reduction {Selective};
    int colors {256};              ///< 2..256
    int dither {Diffusion};
    int ditherAmount {100};        ///< %
    bool transparency {true};      ///< GIF, PNG-8, PNG-24
    QColor matte {Qt::white};      ///< invalid = None
    int transparencyDither {NoDither};
    int transparencyDitherAmount {100};
    bool interlaced {false};       ///< GIF, PNG-8, PNG-24
    int webSnap {0};               ///< %
    int lossy {0};                 ///< GIF only, 0..100
    QVector<QRgb> customTable;     ///< Custom reduction: the table as edited
    QVector<QRgb> lockedColors;    ///< always kept in the table
    QVector<QRgb> transparentColors; ///< table colours mapped to transparent

    // JPEG
    int jpegQuality {60};          ///< 0..100
    bool progressive {false};
    bool optimized {true};
    bool embedProfile {false};
    double blur {0.0};             ///< 0..2 px

    // all formats
    bool convertToSrgb {true};
    int preview {MonitorColor};
    int metadata {MetaCopyrightContact};

    bool operator==(const Settings &o) const;
    bool operator!=(const Settings &o) const { return !(*this == o); }

    /// "key=value;..." for presets and the config file
    QString toString() const;
    static Settings fromString(const QString &text);
    static Settings fromString(const QString &text, const Settings &base);

    /// "GIF 128 Dithered", "JPEG High"...: the built-in presets in menu order
    static QStringList presetNames();
    static Settings preset(int index);
};

/// One frame of the document (animation frames, or the single image)
struct KRITAUI_EXPORT Frame {
    QImage image;     ///< ARGB32, at the output size
    int delayMs {0};  ///< display time; 0 for a still image
};

/// What optimizing gives back
struct KRITAUI_EXPORT Result {
    QByteArray data;            ///< the file as it would be saved
    QVector<QImage> preview;    ///< each frame as the file shows it (ARGB32)
    QVector<QRgb> colorTable;   ///< GIF / PNG-8 (alpha 0 = the transparent entry)
    QImage indexed;             ///< frame 0 as Indexed8 (GIF / PNG-8), for the Index readout
    QString error;
};

/**
 * Optimizes @p frames with @p s: reduces colours (or JPEG-compresses),
 * encodes and decodes back for the preview. @p text holds the metadata
 * strings ("Author", "Copyright", "Description", ...); which of them are
 * written follows Settings::metadata. @p loops: 0 = forever, else the
 * number of plays (animated GIF only).
 */
KRITAUI_EXPORT Result optimize(const QVector<Frame> &frames, const Settings &s,
                               const QMap<QString, QString> &text = {}, int loops = 0);

/// The palette the reduction gives for @p images (alpha already decided)
KRITAUI_EXPORT QVector<QRgb> buildPalette(const QVector<QImage> &images, const Settings &s);

/// 216-colour web palette (00, 33, 66, 99, CC, FF steps)
KRITAUI_EXPORT QVector<QRgb> webPalette();
/// @p c moved to the nearest web colour
KRITAUI_EXPORT QRgb webShift(QRgb c);
KRITAUI_EXPORT bool isWebSafe(QRgb c);

// -------- encoders (also used by tests)
/// GIF89a; frames share @p table; @p transparentIndex -1 for none
KRITAUI_EXPORT QByteArray writeGif(const QVector<QImage> &indexedFrames, const QVector<QRgb> &table,
                                   int transparentIndex, const QVector<int> &delaysMs,
                                   int loops, bool interlaced);
/// PNG of an Indexed8 (with tRNS) or ARGB32 image; Adam7 when @p interlaced
KRITAUI_EXPORT QByteArray writePng(const QImage &image, bool alpha, bool interlaced,
                                   bool srgbChunk, const QMap<QString, QString> &text = {});
/// WBMP (type 0, 1 bit) of a Mono-like image: true = white
KRITAUI_EXPORT QByteArray writeWbmp(const QImage &image, int dither, int amount);
KRITAUI_EXPORT QImage readWbmp(const QByteArray &data);

/// Estimated download time in seconds at @p kbps
KRITAUI_EXPORT double downloadSeconds(qint64 bytes, double kbps);
/// Connection speeds of the size-info menu, in Kbps
KRITAUI_EXPORT QVector<double> connectionSpeeds();
KRITAUI_EXPORT QString speedLabel(double kbps);   ///< "56.6 Kbps", "1.5 Mbps"
/// "5.682M", "48.3K", "512 bytes" (the classic short form)
KRITAUI_EXPORT QString shortSize(qint64 bytes);

/// Display transform of the Preview menu (Legacy Macintosh darkens)
KRITAUI_EXPORT QImage previewTransform(const QImage &image, int preview);
}

#endif
