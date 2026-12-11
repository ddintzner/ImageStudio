/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "IsWideAngleEngine.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineF>
#include <QtMath>

#include <Eigen/Sparse>
#include <Eigen/SparseCholesky>

#include <algorithm>
#include <cmath>
#include <limits>

// ------------------------------------------------------------------ settings

namespace
{
QJsonArray jpt(const QPointF &p) { return QJsonArray({p.x(), p.y()}); }
QPointF jpt(const QJsonValue &v)
{
    const QJsonArray a = v.toArray();
    return a.size() == 2 ? QPointF(a[0].toDouble(), a[1].toDouble()) : QPointF();
}
}

QString IsWaSettings::toJson() const
{
    QJsonObject o;
    o["correction"] = int(correction);
    o["scale"] = scale;
    o["focal"] = focalLength;
    o["crop"] = cropFactor;
    o["offset"] = jpt(offset);
    QJsonArray cs;
    for (const IsWaConstraint &c : constraints) {
        QJsonObject co;
        co["kind"] = int(c.kind);
        co["a"] = jpt(c.a);
        co["b"] = jpt(c.b);
        co["angle"] = c.angle;
        cs.append(co);
    }
    o["constraints"] = cs;
    QJsonArray ps;
    for (const IsWaPolygon &p : polygons) {
        QJsonArray pts;
        for (const QPointF &q : p.pts) pts.append(jpt(q));
        ps.append(pts);
    }
    o["polygons"] = ps;
    return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
}

bool IsWaSettings::fromJson(const QString &json)
{
    const QJsonDocument doc = QJsonDocument::fromJson(json.toUtf8());
    if (!doc.isObject()) return false;
    const QJsonObject o = doc.object();
    correction = Correction(qBound(0, o["correction"].toInt(int(Auto)), int(Auto)));
    scale = o["scale"].toDouble(100.0);
    focalLength = o["focal"].toDouble(10.0);
    cropFactor = o["crop"].toDouble(1.0);
    offset = jpt(o["offset"]);
    constraints.clear();
    for (const QJsonValue &v : o["constraints"].toArray()) {
        const QJsonObject co = v.toObject();
        IsWaConstraint c;
        c.kind = IsWaConstraint::Kind(qBound(0, co["kind"].toInt(), int(IsWaConstraint::Vertical)));
        c.a = jpt(co["a"]);
        c.b = jpt(co["b"]);
        c.angle = co["angle"].toDouble();
        constraints.push_back(c);
    }
    polygons.clear();
    for (const QJsonValue &v : o["polygons"].toArray()) {
        IsWaPolygon p;
        for (const QJsonValue &q : v.toArray()) p.pts.push_back(jpt(q));
        if (p.pts.size() >= 3) polygons.push_back(p);
    }
    return true;
}

IsWaSettings::Correction IsWaSettings::resolved(const QSize &image) const
{
    if (correction != Auto) return correction;
    if (image.height() > 0 && std::abs(double(image.width()) / image.height() - 2.0) < 0.02) return FullSpherical;
    return focalLength * cropFactor < 17.0 ? Fisheye : Perspective;
}

// ------------------------------------------------------------------ lens

IsWaMesh::Dir IsWaMesh::toDir(const QPointF &p) const
{
    const double dx = p.x() - m_cx, dy = p.y() - m_cy;
    switch (m_kind) {
    case IsWaSettings::Fisheye: {
        const double r = std::hypot(dx, dy);
        if (r < 1e-9) return {0, 0, 1};
        const double th = r / m_f;
        const double s = std::sin(th);
        return {s * dx / r, s * dy / r, std::cos(th)};
    }
    case IsWaSettings::FullSpherical: {
        const double lon = (p.x() / std::max(1, m_size.width()) - 0.5) * 2.0 * M_PI;
        const double lat = (0.5 - p.y() / std::max(1, m_size.height())) * M_PI;
        return {std::cos(lat) * std::sin(lon), -std::sin(lat), std::cos(lat) * std::cos(lon)};
    }
    default: {
        const double x = dx / m_f, y = dy / m_f;
        const double n = std::sqrt(x * x + y * y + 1.0);
        return {x / n, y / n, 1.0 / n};
    }
    }
}

bool IsWaMesh::toPhoto(const Dir &d, QPointF *p) const
{
    switch (m_kind) {
    case IsWaSettings::Fisheye: {
        const double th = std::acos(qBound(-1.0, d.z, 1.0));
        const double r = m_f * th;
        const double phi = std::atan2(d.y, d.x);
        *p = QPointF(m_cx + r * std::cos(phi), m_cy + r * std::sin(phi));
        return th < M_PI * 0.999;
    }
    case IsWaSettings::FullSpherical: {
        const double lon = std::atan2(d.x, d.z);
        const double lat = std::asin(qBound(-1.0, -d.y, 1.0));
        *p = QPointF((lon / (2.0 * M_PI) + 0.5) * m_size.width(), (0.5 - lat / M_PI) * m_size.height());
        return true;
    }
    default:
        if (d.z < 1e-6) return false;
        *p = QPointF(m_cx + m_f * d.x / d.z, m_cy + m_f * d.y / d.z);
        return true;
    }
}

QPointF IsWaMesh::baseProject(const Dir &d) const
{
    switch (m_kind) {
    case IsWaSettings::Fisheye: {
        // stereographic: conformal, and the widest views stay bounded
        const double th = std::acos(qBound(-1.0, d.z, 1.0));
        const double r = 2.0 * m_f * std::tan(std::min(th, M_PI * 0.95) / 2.0);
        const double phi = std::atan2(d.y, d.x);
        return QPointF(m_cx + r * std::cos(phi), m_cy + r * std::sin(phi));
    }
    default: {
        QPointF p;
        toPhoto(d, &p);
        return p;
    }
    }
}

QPointF IsWaMesh::vertexIn(int i, int j) const
{
    return QPointF(double(i) * m_size.width() / (m_nx - 1), double(j) * m_size.height() / (m_ny - 1));
}

namespace
{
struct Bilinear {
    int v[4];
    double w[4];
};

Bilinear weightsAt(const QPointF &p, const QSize &size, int nx, int ny)
{
    Bilinear b;
    const double cw = double(size.width()) / (nx - 1), ch = double(size.height()) / (ny - 1);
    const double gx = qBound(0.0, p.x() / cw, double(nx - 1) - 1e-9);
    const double gy = qBound(0.0, p.y() / ch, double(ny - 1) - 1e-9);
    const int i = int(gx), j = int(gy);
    const double fx = gx - i, fy = gy - j;
    b.v[0] = j * nx + i;
    b.v[1] = j * nx + i + 1;
    b.v[2] = (j + 1) * nx + i;
    b.v[3] = (j + 1) * nx + i + 1;
    b.w[0] = (1 - fx) * (1 - fy);
    b.w[1] = fx * (1 - fy);
    b.w[2] = (1 - fx) * fy;
    b.w[3] = fx * fy;
    return b;
}

IsWaMesh::Dir unit(const IsWaMesh::Dir &d)
{
    const double n = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
    return n > 1e-300 ? IsWaMesh::Dir{d.x / n, d.y / n, d.z / n} : d;
}
}

std::vector<QPointF> IsWaMesh::constraintCurve(const IsWaConstraint &c, int samples) const
{
    std::vector<QPointF> pts;
    const Dir a = toDir(c.a), b = toDir(c.b);
    const double dot = qBound(-1.0, a.x * b.x + a.y * b.y + a.z * b.z, 1.0);
    const double om = std::acos(dot);
    for (int k = 0; k <= samples; ++k) {
        const double t = double(k) / samples;
        Dir d;
        if (om < 1e-9) {
            d = a;
        } else {
            const double s0 = std::sin((1 - t) * om) / std::sin(om), s1 = std::sin(t * om) / std::sin(om);
            d = unit(Dir{a.x * s0 + b.x * s1, a.y * s0 + b.y * s1, a.z * s0 + b.z * s1});
        }
        QPointF p;
        if (toPhoto(d, &p)) pts.push_back(p);
    }
    if (!pts.empty()) {
        pts.front() = c.a;
        pts.back() = c.b;
    }
    return pts;
}

QPointF IsWaMesh::forward(const QPointF &photo) const
{
    if (m_out.empty()) return photo;
    const Bilinear b = weightsAt(photo, m_size, m_nx, m_ny);
    QPointF r;
    for (int k = 0; k < 4; ++k) r += m_out[size_t(b.v[k])] * b.w[k];
    return r;
}

// ------------------------------------------------------------------ solve

void IsWaMesh::solve(const IsWaSettings &s, const QSize &image)
{
    m_size = image;
    m_kind = s.resolved(image);
    m_cx = image.width() * 0.5;
    m_cy = image.height() * 0.5;
    const double longest = std::max(1, std::max(image.width(), image.height()));
    m_f = std::max(1.0, s.focalLength * std::max(0.1, s.cropFactor) / 36.0 * longest);
    m_scale = std::max(0.01, s.scale / 100.0);
    m_offset = s.offset;

    const int cells = 40;
    if (image.width() >= image.height()) {
        m_nx = cells + 1;
        m_ny = std::max(2, int(std::lround(cells * double(image.height()) / std::max(1, image.width())))) + 1;
    } else {
        m_ny = cells + 1;
        m_nx = std::max(2, int(std::lround(cells * double(image.width()) / std::max(1, image.height())))) + 1;
    }
    const int N = m_nx * m_ny;
    const int P = int(s.polygons.size());
    const int U = 2 * N + 4 * P;

    std::vector<QPointF> base(static_cast<size_t>(N));
    for (int j = 0; j < m_ny; ++j) {
        for (int i = 0; i < m_nx; ++i) base[size_t(j * m_nx + i)] = baseProject(toDir(vertexIn(i, j)));
    }

    // constraint samples
    struct Line {
        int kind;
        double angle;
        std::vector<Bilinear> w;
    };
    std::vector<Line> lines;
    for (const IsWaConstraint &c : s.constraints) {
        Line l;
        l.kind = int(c.kind);
        l.angle = c.angle;
        for (const QPointF &p : constraintCurve(c, 32)) {
            if (p.x() < 0 || p.y() < 0 || p.x() > image.width() || p.y() > image.height()) continue;
            l.w.push_back(weightsAt(p, image, m_nx, m_ny));
        }
        lines.push_back(l);
    }

    std::vector<double> x(static_cast<size_t>(U), 0.0);
    for (int v = 0; v < N; ++v) {
        x[size_t(2 * v)] = base[size_t(v)].x();
        x[size_t(2 * v + 1)] = base[size_t(v)].y();
    }
    for (int p = 0; p < P; ++p) x[size_t(2 * N + 4 * p)] = 1.0;

    // polygon frames (gnomonic view around each polygon's centre)
    struct Poly {
        Dir c, e1, e2;
        std::vector<std::pair<int, QPointF>> verts;
    };
    std::vector<Poly> polys;
    for (const IsWaPolygon &poly : s.polygons) {
        Poly pf;
        QPolygonF qp;
        QPointF centre;
        for (const QPointF &q : poly.pts) {
            qp << q;
            centre += q;
        }
        centre /= double(poly.pts.size());
        pf.c = toDir(centre);
        const Dir dx = toDir(centre + QPointF(1, 0));
        Dir e1{dx.x - pf.c.x, dx.y - pf.c.y, dx.z - pf.c.z};
        const double proj = e1.x * pf.c.x + e1.y * pf.c.y + e1.z * pf.c.z;
        e1 = unit(Dir{e1.x - pf.c.x * proj, e1.y - pf.c.y * proj, e1.z - pf.c.z * proj});
        pf.e1 = e1;
        pf.e2 = unit(Dir{pf.c.y * e1.z - pf.c.z * e1.y, pf.c.z * e1.x - pf.c.x * e1.z, pf.c.x * e1.y - pf.c.y * e1.x});
        for (int j = 0; j < m_ny; ++j) {
            for (int i = 0; i < m_nx; ++i) {
                const QPointF q = vertexIn(i, j);
                if (!qp.containsPoint(q, Qt::OddEvenFill)) continue;
                const Dir d = toDir(q);
                const double z = d.x * pf.c.x + d.y * pf.c.y + d.z * pf.c.z;
                if (z < 0.1) continue;
                const QPointF g((d.x * e1.x + d.y * e1.y + d.z * e1.z) / z * m_f,
                                (d.x * pf.e2.x + d.y * pf.e2.y + d.z * pf.e2.z) / z * m_f);
                pf.verts.push_back({j * m_nx + i, g});
            }
        }
        polys.push_back(pf);
    }

    bool anyUnfixed = false;
    for (const Line &l : lines) anyUnfixed = anyUnfixed || l.kind == IsWaConstraint::Unfixed;
    const int iterations = anyUnfixed ? 4 : 1;

    using Trip = Eigen::Triplet<double>;
    for (int it = 0; it < iterations; ++it) {
        std::vector<Trip> trips;
        std::vector<double> rhs;
        int row = 0;
        auto add = [&](std::initializer_list<std::pair<int, double>> coeffs, double b, double w) {
            for (const auto &c : coeffs) trips.emplace_back(row, c.first, c.second * w);
            rhs.push_back(b * w);
            ++row;
        };

        // shape: as-similar-as-possible to the base projection, per triangle
        const double ws = 1.0;
        auto tri = [&](int vi, int vj, int vk) {
            const QPointF bi = base[size_t(vi)], bj = base[size_t(vj)], bk = base[size_t(vk)];
            const QPointF e = bj - bi;
            const double l2 = e.x() * e.x() + e.y() * e.y();
            if (l2 < 1e-12) return;
            const QPointF d = bk - bi;
            const double u = (d.x() * e.x() + d.y() * e.y()) / l2;
            const double v = (d.x() * -e.y() + d.y() * e.x()) / l2;
            const double w = ws / std::sqrt(l2) * 10.0;
            const int ix = 2 * vi, iy = 2 * vi + 1, jx = 2 * vj, jy = 2 * vj + 1, kx = 2 * vk, ky = 2 * vk + 1;
            add({{kx, 1.0}, {ix, -1.0 + u}, {jx, -u}, {jy, v}, {iy, -v}}, 0.0, w);
            add({{ky, 1.0}, {iy, -1.0 + u}, {jy, -u}, {jx, -v}, {ix, v}}, 0.0, w);
        };
        for (int j = 0; j + 1 < m_ny; ++j) {
            for (int i = 0; i + 1 < m_nx; ++i) {
                const int a = j * m_nx + i, b = a + 1, c = a + m_nx, d = c + 1;
                tri(a, b, d); tri(b, d, a); tri(d, a, b);
                tri(a, d, c); tri(d, c, a); tri(c, a, d);
            }
        }
        // anchor: keeps the overall placement
        for (int v = 0; v < N; ++v) {
            add({{2 * v, 1.0}}, base[size_t(v)].x(), 0.02);
            add({{2 * v + 1, 1.0}}, base[size_t(v)].y(), 0.02);
        }
        // straight lines
        const double wl = 8.0;
        for (const Line &l : lines) {
            if (l.w.size() < 3) continue;
            double nxv = 0, nyv = 1;
            if (l.kind == IsWaConstraint::Horizontal) { nxv = 0; nyv = 1; }
            else if (l.kind == IsWaConstraint::Vertical) { nxv = 1; nyv = 0; }
            else if (l.kind == IsWaConstraint::Arbitrary) {
                const double a = qDegreesToRadians(l.angle);
                nxv = std::sin(a);
                nyv = std::cos(a);
            } else {
                // free angle: the line through the current end points
                QPointF p0, p1;
                for (int k = 0; k < 4; ++k) {
                    p0 += QPointF(x[size_t(2 * l.w.front().v[k])], x[size_t(2 * l.w.front().v[k] + 1)]) * l.w.front().w[k];
                    p1 += QPointF(x[size_t(2 * l.w.back().v[k])], x[size_t(2 * l.w.back().v[k] + 1)]) * l.w.back().w[k];
                }
                const QPointF t = p1 - p0;
                const double len = std::hypot(t.x(), t.y());
                if (len < 1e-9) continue;
                nxv = -t.y() / len;
                nyv = t.x() / len;
            }
            const Bilinear &b0 = l.w.front();
            for (size_t k = 1; k < l.w.size(); ++k) {
                const Bilinear &bk = l.w[k];
                for (int q = 0; q < 4; ++q) {
                    trips.emplace_back(row, 2 * bk.v[q], nxv * bk.w[q] * wl);
                    trips.emplace_back(row, 2 * bk.v[q] + 1, nyv * bk.w[q] * wl);
                    trips.emplace_back(row, 2 * b0.v[q], -nxv * b0.w[q] * wl);
                    trips.emplace_back(row, 2 * b0.v[q] + 1, -nyv * b0.w[q] * wl);
                }
                rhs.push_back(0.0);
                ++row;
            }
        }
        // polygons: a similarity of the plain perspective view
        const double wp = 4.0;
        for (int p = 0; p < int(polys.size()); ++p) {
            const int a = 2 * N + 4 * p, b = a + 1, tx = a + 2, ty = a + 3;
            for (const auto &vg : polys[size_t(p)].verts) {
                const int v = vg.first;
                const QPointF g = vg.second;
                add({{2 * v, 1.0}, {a, -g.x()}, {b, g.y()}, {tx, -1.0}}, 0.0, wp);
                add({{2 * v + 1, 1.0}, {b, -g.x()}, {a, -g.y()}, {ty, -1.0}}, 0.0, wp);
            }
            // keep the similarity well defined if the polygon holds no vertex
            add({{a, 1.0}}, 1.0, 1e-3);
            add({{b, 1.0}}, 0.0, 1e-3);
            add({{tx, 1.0}}, m_cx, 1e-6);
            add({{ty, 1.0}}, m_cy, 1e-6);
        }

        Eigen::SparseMatrix<double> A(row, U);
        A.setFromTriplets(trips.begin(), trips.end());
        Eigen::VectorXd bv(row);
        for (int r = 0; r < row; ++r) bv[r] = rhs[size_t(r)];
        Eigen::SparseMatrix<double> AtA = A.transpose() * A;
        Eigen::VectorXd Atb = A.transpose() * bv;
        Eigen::SimplicialLDLT<Eigen::SparseMatrix<double>> ldlt;
        ldlt.compute(AtA);
        if (ldlt.info() != Eigen::Success) break;
        const Eigen::VectorXd sol = ldlt.solve(Atb);
        if (ldlt.info() != Eigen::Success) break;
        for (int k = 0; k < U; ++k) x[size_t(k)] = sol[k];
    }

    // how straight did each line come out?
    m_failed.assign(lines.size(), false);
    for (size_t li = 0; li < lines.size(); ++li) {
        const Line &l = lines[li];
        if (l.w.size() < 3) continue;
        std::vector<QPointF> pts;
        for (const Bilinear &b : l.w) {
            QPointF p;
            for (int k = 0; k < 4; ++k) p += QPointF(x[size_t(2 * b.v[k])], x[size_t(2 * b.v[k] + 1)]) * b.w[k];
            pts.push_back(p);
        }
        const QLineF chord(pts.front(), pts.back());
        const double len = chord.length();
        if (len < 1e-6) continue;
        double worst = 0;
        for (const QPointF &p : pts) {
            const double d = std::abs((p.x() - chord.x1()) * chord.dy() - (p.y() - chord.y1()) * chord.dx()) / len;
            worst = std::max(worst, d);
        }
        m_failed[li] = worst > std::max(3.0, len * 0.02);
    }

    m_out.resize(size_t(N));
    const QPointF c(m_cx, m_cy);
    for (int v = 0; v < N; ++v) {
        const QPointF p(x[size_t(2 * v)], x[size_t(2 * v + 1)]);
        m_out[size_t(v)] = c + (p - c) * m_scale + m_offset;
    }
}

// ------------------------------------------------------------------ render

namespace
{
bool sampleBilinear(const IsPlanes &s, double x, double y, quint16 out[4])
{
    x -= 0.5;
    y -= 0.5;
    const double fx = std::floor(x), fy = std::floor(y);
    const int x0 = int(fx) - s.ox, y0 = int(fy) - s.oy;
    if (x0 < -1 || y0 < -1 || x0 >= s.w || y0 >= s.h) return false;
    const double ax = x - fx, ay = y - fy;
    auto cl = [](int v, int n) { return v < 0 ? 0 : (v >= n ? n - 1 : v); };
    const int xs[4] = {cl(x0, s.w), cl(x0 + 1, s.w), cl(x0, s.w), cl(x0 + 1, s.w)};
    const int ys[4] = {cl(y0, s.h), cl(y0, s.h), cl(y0 + 1, s.h), cl(y0 + 1, s.h)};
    const double ws[4] = {(1 - ax) * (1 - ay), ax * (1 - ay), (1 - ax) * ay, ax * ay};
    double acc[4] = {0, 0, 0, 0};
    for (int i = 0; i < 4; ++i) {
        const double a = s.at(3, xs[i], ys[i]) * ws[i];
        acc[0] += s.at(0, xs[i], ys[i]) * a;
        acc[1] += s.at(1, xs[i], ys[i]) * a;
        acc[2] += s.at(2, xs[i], ys[i]) * a;
        acc[3] += a;
    }
    if (acc[3] <= 1e-9) {
        out[0] = out[1] = out[2] = out[3] = 0;
        return true;
    }
    for (int c = 0; c < 3; ++c) out[c] = quint16(qBound(0.0, acc[c] / acc[3], 65535.0) + 0.5);
    out[3] = quint16(qBound(0.0, acc[3], 65535.0) + 0.5);
    return true;
}
}

void IsWaMesh::render(const IsPlanes &src, double srcScale, IsPlanes &dst, double dstScale,
                      std::vector<float> *inverseMap) const
{
    for (auto &p : dst.c) std::fill(p.begin(), p.end(), 0);
    if (inverseMap) inverseMap->assign(size_t(dst.w) * dst.h * 2, std::numeric_limits<float>::quiet_NaN());
    if (m_out.empty()) return;

    auto outPos = [&](int v) {
        const QPointF p = m_out[size_t(v)] * dstScale;
        return QPointF(p.x() - dst.ox, p.y() - dst.oy);
    };
    // one band of cells per job; triangles of a band rarely overlap another's
    isParallelFor(m_ny - 1, [&](int j0, int j1) {
        for (int j = j0; j < j1; ++j) {
            for (int i = 0; i + 1 < m_nx; ++i) {
                const int a = j * m_nx + i, b = a + 1, c = a + m_nx, d = c + 1;
                const int tris[2][3] = {{a, b, d}, {a, d, c}};
                for (const auto &t : tris) {
                    const QPointF p0 = outPos(t[0]), p1 = outPos(t[1]), p2 = outPos(t[2]);
                    const QPointF q0 = vertexIn(t[0] % m_nx, t[0] / m_nx);
                    const QPointF q1 = vertexIn(t[1] % m_nx, t[1] / m_nx);
                    const QPointF q2 = vertexIn(t[2] % m_nx, t[2] / m_nx);
                    const double den = (p1.y() - p2.y()) * (p0.x() - p2.x()) + (p2.x() - p1.x()) * (p0.y() - p2.y());
                    if (std::abs(den) < 1e-12) continue;
                    const int x0 = std::max(0, int(std::floor(std::min({p0.x(), p1.x(), p2.x()}))));
                    const int x1 = std::min(dst.w - 1, int(std::ceil(std::max({p0.x(), p1.x(), p2.x()}))));
                    const int y0 = std::max(0, int(std::floor(std::min({p0.y(), p1.y(), p2.y()}))));
                    const int y1 = std::min(dst.h - 1, int(std::ceil(std::max({p0.y(), p1.y(), p2.y()}))));
                    for (int y = y0; y <= y1; ++y) {
                        for (int x = x0; x <= x1; ++x) {
                            const double px = x + 0.5, py = y + 0.5;
                            const double l0 = ((p1.y() - p2.y()) * (px - p2.x()) + (p2.x() - p1.x()) * (py - p2.y())) / den;
                            const double l1 = ((p2.y() - p0.y()) * (px - p2.x()) + (p0.x() - p2.x()) * (py - p2.y())) / den;
                            const double l2 = 1.0 - l0 - l1;
                            const double eps = -1e-7;
                            if (l0 < eps || l1 < eps || l2 < eps) continue;
                            const QPointF q = q0 * l0 + q1 * l1 + q2 * l2;
                            quint16 px4[4];
                            if (!sampleBilinear(src, q.x() * srcScale, q.y() * srcScale, px4)) continue;
                            for (int ch = 0; ch < 4; ++ch) dst.at(ch, x, y) = px4[ch];
                            if (inverseMap) {
                                const size_t k = (size_t(y) * dst.w + x) * 2;
                                (*inverseMap)[k] = float(q.x());
                                (*inverseMap)[k + 1] = float(q.y());
                            }
                        }
                    }
                }
            }
        }
    }, 2);
}
