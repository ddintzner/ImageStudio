/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef KIS_ABR_FILE_H
#define KIS_ABR_FILE_H

#include <QByteArray>
#include <QImage>
#include <QString>
#include <QStringList>
#include <QVector>

#include "kritabrush_export.h"

/**
 * Container-level reader for "new style" .abr files: version 6
 * (Photoshop 7 to CS5) and versions 7, 9 and 10 (CS6 and Creative Cloud).
 * They all share one layout:
 *
 *   int16 version, int16 subversion (1 or 2),
 *   then a list of "8BIM" sections, each padded to 4 bytes:
 *     samp - the brush tip bitmaps, each with a UUID
 *     patt - patterns used by the Texture option
 *     desc - one descriptor with the list of brush presets ("Brsh")
 *     phry - the preset folder hierarchy (CC)
 *
 * Krita used to accept only version 6, so brushes saved by any recent
 * Photoshop (version 10) did not load at all.
 *
 * This part only depends on QtCore/QtGui so it can be tested in isolation.
 */
namespace KisAbrFile
{

struct Sample {
    QString id;        ///< UUID referenced by "sampledData" in the descriptor
    QImage image;      ///< tip as Krita stores it: black ink on white, RGB32
    int depth {8};     ///< 8 or 16 bits per pixel in the file
};

struct Contents {
    int version {0};
    int subversion {0};
    QVector<Sample> samples;
    QByteArray desc;   ///< raw `desc` section (versioned descriptor)
    QByteArray patt;   ///< raw `patt` section (list of patterns)
    QByteArray phry;   ///< raw `phry` section (versioned descriptor)
    QStringList warnings;
};

/// true for the versions this reader understands (6, 7, 9 and 10)
BRUSH_EXPORT bool isSectionedVersion(int version);

/**
 * Read the sections of an .abr file.
 *
 * Samples that fail to decode are skipped with a warning; the function
 * returns false only when the file is not a sectioned .abr at all.
 */
BRUSH_EXPORT bool read(const QByteArray &data, Contents *contents);

/**
 * Decode one PackBits (RLE) compressed plane: @p rows row lengths
 * (uint16 each) followed by the packed rows.
 *
 * @return the unpacked data, or an empty array on error
 */
BRUSH_EXPORT QByteArray unpackBitsPlane(const char *data, qint64 size, int rows, int rowBytes, qint64 *consumed = nullptr);

/**
 * Folder path of every preset, in `desc` order, taken from the `phry`
 * section. Presets outside any folder get an empty string.
 */
BRUSH_EXPORT QStringList presetGroups(const QByteArray &phry, int presetCount);

}

#endif // KIS_ABR_FILE_H
