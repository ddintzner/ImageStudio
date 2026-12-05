/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef KIS_ABR_WRITER_H
#define KIS_ABR_WRITER_H

#include <QByteArray>
#include <QImage>
#include <QString>
#include <QVector>

#include "kritabrush_export.h"

/**
 * ImageStudio: writes brush presets as a version 6.2 .abr file, the format
 * the classic editor reads and writes (8BIM "samp" tips + "desc" presets).
 *
 * Only the settings both editors share are written: the tip (computed
 * round or sampled image), diameter, hardness, angle, roundness, spacing,
 * flips, and pen pressure for size and opacity. Krita-only settings are
 * left out.
 *
 * Only QtCore/QtGui are used, so it can be tested without a running Krita.
 */
namespace KisAbrWriter
{

struct Brush {
    QString name;
    /// a sampled tip: black ink on white (as Krita stores .abr tips) or
    /// any image whose alpha or darkness is the ink; null for a computed tip
    QImage tip;
    double diameter {30.0};   ///< pixels
    double hardness {1.0};    ///< 0..1, computed tips only
    double angle {0.0};       ///< degrees
    double roundness {1.0};   ///< 0..1
    double spacing {0.25};    ///< fraction of the diameter
    bool flipX {false};
    bool flipY {false};
    bool pressureSize {false};
    bool pressureOpacity {false};
};

/// the whole .abr file
BRUSH_EXPORT QByteArray write(const QVector<Brush> &brushes);

}

#endif
