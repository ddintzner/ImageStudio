/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef IS_WIDE_ANGLE_ENGINE_H
#define IS_WIDE_ANGLE_ENGINE_H

#include <QPointF>
#include <QPolygonF>
#include <QSize>
#include <QString>

#include <vector>

#include "IsPlanes.h"

/**
 * Filter > Adaptive Wide Angle, the part that does not need Krita.
 *
 * Every pixel of the photo is turned into a viewing direction with a lens
 * model (equidistant fisheye, rectilinear, or a 360-degree equirectangular
 * panorama). A mesh over the photo is then placed in the output so that
 *   - each cell keeps its shape (as-similar-as-possible to a conformal
 *     projection of the directions: stereographic for fisheye),
 *   - every constraint (a straight line in the scene, i.e. a great circle
 *     of directions between its two end points) comes out straight, and
 *     horizontal / vertical / at a fixed angle if asked,
 *   - inside a polygon constraint, everything is a plain perspective view.
 * It is a sparse least-squares problem (Eigen), solved a few times so the
 * free ("unfixed") lines can pick their own angle. The image is then
 * resampled through the mesh.
 *
 * Constraint points are stored in photo pixels of the full-size layer, so
 * the dialog's scaled preview and the full-size result solve the same mesh.
 */

struct IsWaConstraint {
    enum Kind { Unfixed, Arbitrary, Horizontal, Vertical };
    Kind kind = Unfixed;
    QPointF a, b;          //!< end points, photo pixels
    double angle = 0.0;    //!< Arbitrary: output angle, degrees
};

struct IsWaPolygon {
    std::vector<QPointF> pts;   //!< photo pixels
};

struct IsWaSettings {
    enum Correction { Fisheye, Perspective, FullSpherical, Auto };
    Correction correction = Auto;
    double scale = 100.0;        //!< percent
    double focalLength = 10.0;   //!< mm (35mm film width when crop is 1)
    double cropFactor = 1.0;
    QPointF offset;              //!< Move tool, output pixels of the full-size image
    std::vector<IsWaConstraint> constraints;
    std::vector<IsWaPolygon> polygons;

    QString toJson() const;
    bool fromJson(const QString &json);
    //! Auto resolved for an image of this size
    Correction resolved(const QSize &image) const;
};

/// A solved mesh: vertex i of the photo grid lands at out[i] (full-size pixels).
class IsWaMesh
{
public:
    void solve(const IsWaSettings &s, const QSize &image);

    int nx() const { return m_nx; }
    int ny() const { return m_ny; }
    QPointF vertexIn(int i, int j) const;        //!< photo position of a grid vertex
    QPointF vertexOut(int i, int j) const { return m_out[size_t(j) * m_nx + i]; }

    //! photo pixel -> output pixel (bilinear in its grid cell)
    QPointF forward(const QPointF &photo) const;
    //! points of a constraint's great circle, photo pixels
    std::vector<QPointF> constraintCurve(const IsWaConstraint &c, int samples = 48) const;
    //! true if a constraint could not be made straight (red in the dialog)
    bool constraintFailed(int index) const { return index < int(m_failed.size()) && m_failed[size_t(index)]; }

    /**
     * Resamples \p src (the photo at \p srcScale of full size) into \p dst
     * (the output at \p dstScale), with dst's ox/oy as its origin in
     * dst-scaled output pixels. Pixels outside the mesh become transparent.
     * If \p inverseMap is given it receives the photo position (full-size
     * pixels) of every dst pixel (NaN outside).
     */
    void render(const IsPlanes &src, double srcScale, IsPlanes &dst, double dstScale,
                std::vector<float> *inverseMap = nullptr) const;

    // lens model (public for the dialog)
    struct Dir { double x, y, z; };
    Dir toDir(const QPointF &photo) const;
    bool toPhoto(const Dir &d, QPointF *photo) const;

private:
    QPointF baseProject(const Dir &d) const;

    IsWaSettings::Correction m_kind = IsWaSettings::Fisheye;
    QSize m_size;
    double m_f = 1000.0;
    double m_cx = 0, m_cy = 0;
    double m_scale = 1.0;
    QPointF m_offset;
    int m_nx = 0, m_ny = 0;
    std::vector<QPointF> m_out;
    std::vector<bool> m_failed;
};

#endif
