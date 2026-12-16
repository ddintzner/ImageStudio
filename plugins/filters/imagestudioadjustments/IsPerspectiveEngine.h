/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef IS_PERSPECTIVE_ENGINE_H
#define IS_PERSPECTIVE_ENGINE_H

#include <QColor>
#include <QImage>
#include <QPointF>
#include <QPolygonF>
#include <QRect>
#include <QRectF>
#include <QSize>
#include <QString>
#include <QTransform>

#include <vector>

#include "IsPlanes.h"

/**
 * Filter > Perspective Plane (Photoshop's Vanishing Point), the part that
 * does not need Krita: plane geometry and the edits that follow it.
 *
 * Planes
 *   A plane is four corner nodes in image pixels. From the two vanishing
 *   points of a plane the engine recovers a pinhole camera (focal length,
 *   principal point at the image centre) and the plane's 3D orientation,
 *   so a plane has a metric 2D frame: "metric" coordinates are lengths on
 *   the real surface, scaled so that one unit is about one image pixel on
 *   the plane's longest edge. Grid squares, marquee rectangles and brush
 *   dabs are squares/rectangles/circles in metric coordinates.
 *
 *   A torn-off plane (Ctrl-drag of an edge node) shares that edge with its
 *   parent and is solved in the parent's 3D frame, so content keeps its
 *   real size when it moves from one plane to the other.
 *
 * Edits (ops)
 *   Every edit made in the dialog is recorded as an op in image
 *   coordinates. The dialog applies them to a scaled working copy as you
 *   go; OK hands the op list to the filter, which replays it at full size
 *   (so Ctrl+F repeats the session like PS).
 */

struct IsPpPlane {
    QString name;
    QPointF c[4];          //!< corner nodes, image pixels
    double grid = 100.0;   //!< grid size, metric units
    int parent = -1;       //!< plane this one was torn off from
    int parentEdge = -1;   //!< edge of the parent (0: c0-c1, 1: c1-c2, 2: c2-c3, 3: c3-c0)
    double angle = 90.0;   //!< angle to the parent, degrees
    int fold = 1;          //!< which side of the parent the plane folds to (+1/-1)
};

struct IsPpVec3 {
    double x = 0, y = 0, z = 0;
};

/// A plane after solving.
struct IsPpSolved {
    enum Status { Valid, NoAspect, NoVanishing };   //!< blue, red, yellow in the dialog
    Status status = NoVanishing;
    QTransform toImage;    //!< metric -> image (projective)
    QTransform toMetric;   //!< image -> metric
    QPolygonF quad;        //!< the corners, image pixels
    QPolygonF metricQuad;  //!< the corners, metric
    IsPpVec3 x0, e1, e2, n; //!< 3D frame (camera space)
    double k = 1.0;        //!< metric units per 3D unit
    bool ok() const { return status == Valid; }
};

class IsPpScene
{
public:
    std::vector<IsPpPlane> planes;
    QSize imageSize;

    //! solves every plane (call after any change to planes)
    void solve();
    const std::vector<IsPpSolved> &solved() const { return m_solved; }
    double focal() const { return m_focal; }

    //! topmost plane containing the image point, -1 if none
    int planeAt(const QPointF &imagePt, int prefer = -1) const;
    //! all planes containing the point, last created first
    std::vector<int> planesAt(const QPointF &imagePt) const;
    //! true if the point (image) maps onto the plane in front of the camera
    bool toMetric(int plane, const QPointF &imagePt, QPointF *metric) const;
    QPointF toImage(int plane, const QPointF &metric) const;
    //! image size of one metric unit at a metric point (for spacing)
    double imageScaleAt(int plane, const QPointF &metric) const;

    //! a new plane torn off edge \p edge of plane \p parent (not added)
    IsPpPlane tearOff(int parent, int edge) const;
    //! recomputes the far corners of a torn-off plane after its angle changed
    void applyAngle(int plane);

    //! moves every corner at \p from (any plane) to \p to, so connected planes stay connected
    void moveLinkedCorner(const QPointF &from, const QPointF &to);
    //! deletes a plane; its children become free planes
    void removePlane(int plane);

    QString toJson() const;
    bool fromJson(const QString &json);

private:
    IsPpSolved solveOne(int index, const std::vector<IsPpSolved> &done) const;
    std::vector<IsPpSolved> m_solved;
    double m_focal = 1000.0;
    double m_cx = 0, m_cy = 0;
};

/// One recorded edit.
struct IsPpOp {
    enum Type { Paint, Stamp, Float, Grids, Measures };
    Type type = Paint;

    // shared
    double opacity = 100.0;   //!< percent
    int heal = 0;             //!< 0 off, 1 luminance, 2 on
    bool clip = true;         //!< clip to the plane edges
    bool multi = true;        //!< allow multi-surface operations

    // Paint / Stamp
    QColor color = Qt::black;
    double diameter = 60.0;   //!< metric units
    double hardness = 50.0;   //!< percent
    int plane = -1;           //!< plane the stroke started in
    std::vector<QPointF> pts; //!< stroke, image pixels
    // Stamp: source = dest metric - dstAnchor + srcAnchor (in srcPlane)
    int srcPlane = -1;
    QPointF srcAnchor;        //!< metric, srcPlane
    QPointF dstAnchor;        //!< metric, plane

    // Float (marquee copy, Ctrl-drag fill, paste, transform)
    bool fromClipboard = false;
    QRectF srcRect;           //!< metric in srcPlane (or clipboard pixels)
    int dstPlane = -1;        //!< -1: flat on the image (a paste not moved into a plane yet)
    QPointF dstCenter;        //!< metric in dstPlane (image pixels when dstPlane is -1)
    double rotation = 0.0;    //!< degrees
    double scale = 1.0;
    bool flip = false;        //!< mirror across the plane's vertical axis
    bool flop = false;        //!< mirror across the plane's horizontal axis
    double feather = 1.0;     //!< metric units

    // Grids / Measures: pen colour + width in image pixels
    double lineWidth = 1.0;

    //! planes the op was made with (IsPpSession::versions); -1: the session's current planes
    int sceneIndex = -1;
};

struct IsPpMeasure {
    int plane = -1;
    QPointF a, b;   //!< metric
    QString name;
};

/// The whole session: planes, edits and measurements.
struct IsPpSession {
    IsPpScene scene;
    std::vector<IsPpOp> ops;
    std::vector<IsPpMeasure> measures;
    //! plane sets edits were made with: editing a plane later must not move earlier edits
    std::vector<std::vector<IsPpPlane>> versions;
    QImage clipboard;   //!< only if an op uses it

    //! records the current planes for a new op; returns its sceneIndex
    int currentVersion();
    //! the solved planes an op was made with
    IsPpScene sceneFor(int sceneIndex) const;

    QString toJson(bool withOps) const;
    bool fromJson(const QString &json);
};

/// Where an IsPlanes buffer sits on the image: buffer px = image px * scale - origin.
struct IsPpTarget {
    IsPlanes *img = nullptr;
    double scale = 1.0;

    QPointF toBuffer(const QPointF &p) const { return QPointF(p.x() * scale - img->ox, p.y() * scale - img->oy); }
    QPointF toImage(double bx, double by) const { return QPointF((bx + img->ox) / scale, (by + img->oy) / scale); }
};

namespace IsPp
{
//! image-space footprint of an op (image pixels), empty if none
QRectF opBounds(const IsPpScene &scene, const IsPpOp &op, const QImage &clipboard);
//! applies an op; returns the changed area in buffer pixels
QRect apply(const IsPpTarget &t, const IsPpScene &scene, const IsPpOp &op, const QImage &clipboard,
            const std::vector<IsPpMeasure> &measures = {});
//! the four corners (metric in dstPlane, or image when dstPlane is -1) of a float op's content
QPolygonF floatCorners(const IsPpOp &op, const QImage &clipboard);
//! converts a QImage (any format) to planes at 1:1
void fromQImage(const QImage &src, IsPlanes &dst);
//! converts planes to an ARGB32 QImage
QImage toQImage(const IsPlanes &src);
}

#endif
