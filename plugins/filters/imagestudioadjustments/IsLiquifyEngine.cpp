/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "IsLiquifyEngine.h"

#include <QDataStream>
#include <QIODevice>
#include <QtGlobal>

#include <algorithm>
#include <cmath>
#include <thread>

namespace {
constexpr quint32 kMagic = 0x49534c51;   // "ISLQ"
constexpr qint32 kVersion = 1;
constexpr float kFixed = 8.f;            // 1/8 px steps in the stored field
}

void isLiquifyParallel(int n, const std::function<void(int, int)> &fn, int grain)
{
    if (n <= 0) return;
    int threads = int(std::max(1u, std::thread::hardware_concurrency()));
    threads = std::min(threads, std::max(1, n / std::max(1, grain)));
    if (threads <= 1) {
        fn(0, n);
        return;
    }
    const int chunk = (n + threads - 1) / threads;
    std::vector<std::thread> pool;
    pool.reserve(size_t(threads));
    for (int t = 1; t < threads; ++t) {
        const int b = t * chunk;
        const int e = std::min(n, b + chunk);
        if (b < e) pool.emplace_back(fn, b, e);
    }
    fn(0, std::min(n, chunk));
    for (std::thread &th : pool) th.join();
}

int isLiquifyStepFor(int width, int height)
{
    const double nodes = double(std::max(1, width)) * std::max(1, height);
    return std::max(1, int(std::ceil(std::sqrt(nodes / 4.0e6))));
}

// ------------------------------------------------------------------ field

void IsLiquifyField::init(int width, int height, int stepPx)
{
    imageW = std::max(1, width);
    imageH = std::max(1, height);
    step = std::max(1, stepPx);
    gw = (imageW + step - 1) / step + 1;
    gh = (imageH + step - 1) / step + 1;
    dx.assign(size_t(gw) * gh, 0.f);
    dy.assign(size_t(gw) * gh, 0.f);
    freeze.assign(size_t(gw) * gh, 0);
}

bool IsLiquifyField::isIdentity() const
{
    for (size_t i = 0; i < dx.size(); ++i) {
        if (dx[i] != 0.f || dy[i] != 0.f) return false;
    }
    return true;
}

void IsLiquifyField::clearDisplacement()
{
    std::fill(dx.begin(), dx.end(), 0.f);
    std::fill(dy.begin(), dy.end(), 0.f);
}

QRect IsLiquifyField::usedNodes() const
{
    int x0 = gw, y0 = gh, x1 = -1, y1 = -1;
    for (int y = 0; y < gh; ++y) {
        const size_t row = size_t(y) * gw;
        for (int x = 0; x < gw; ++x) {
            if (dx[row + x] != 0.f || dy[row + x] != 0.f) {
                x0 = std::min(x0, x);
                x1 = std::max(x1, x);
                y0 = std::min(y0, y);
                y1 = std::max(y1, y);
            }
        }
    }
    return x1 < 0 ? QRect() : QRect(QPoint(x0, y0), QPoint(x1, y1));
}

QByteArray IsLiquifyField::toBytes(bool withFreeze) const
{
    QByteArray raw;
    QDataStream s(&raw, QIODevice::WriteOnly);
    s.setByteOrder(QDataStream::LittleEndian);
    const QRect used = usedNodes();
    s << kMagic << kVersion << qint32(imageW) << qint32(imageH) << qint32(step)
      << qint32(used.x()) << qint32(used.y()) << qint32(used.width()) << qint32(used.height())
      << qint32(withFreeze ? 1 : 0);
    for (int y = used.top(); y <= used.bottom() && !used.isEmpty(); ++y) {
        for (int x = used.left(); x <= used.right(); ++x) {
            const size_t i = at(x, y);
            s << qint16(qBound(-32767.f, std::round(dx[i] * kFixed), 32767.f))
              << qint16(qBound(-32767.f, std::round(dy[i] * kFixed), 32767.f));
        }
    }
    if (withFreeze) {
        s.writeRawData(reinterpret_cast<const char *>(freeze.data()), int(freeze.size()));
    }
    return qCompress(raw, 6);
}

bool IsLiquifyField::fromBytes(const QByteArray &bytes, int width, int height)
{
    const QByteArray raw = qUncompress(bytes);
    if (raw.size() < 40) return false;
    QDataStream s(raw);
    s.setByteOrder(QDataStream::LittleEndian);
    quint32 magic = 0;
    qint32 version = 0, w = 0, h = 0, st = 1, ux = 0, uy = 0, uw = 0, uh = 0, hasFreeze = 0;
    s >> magic >> version >> w >> h >> st >> ux >> uy >> uw >> uh >> hasFreeze;
    if (magic != kMagic || version > kVersion || w <= 0 || h <= 0 || st <= 0) return false;

    IsLiquifyField f;
    f.init(w, h, st);
    if (uw < 0 || uh < 0 || ux < 0 || uy < 0 || ux + uw > f.gw || uy + uh > f.gh) return false;
    for (int y = uy; y < uy + uh; ++y) {
        for (int x = ux; x < ux + uw; ++x) {
            qint16 a = 0, b = 0;
            s >> a >> b;
            const size_t i = f.at(x, y);
            f.dx[i] = a / kFixed;
            f.dy[i] = b / kFixed;
        }
    }
    if (hasFreeze) {
        s.readRawData(reinterpret_cast<char *>(f.freeze.data()), int(f.freeze.size()));
    }
    if (s.status() != QDataStream::Ok) return false;

    if ((width <= 0 || width == w) && (height <= 0 || height == h)) {
        *this = std::move(f);
        return true;
    }
    // another image size: stretch the mesh to fit, like PS's Load Mesh
    init(width, height, isLiquifyStepFor(width, height));
    const float sx = float(w) / width, sy = float(h) / height;
    for (int y = 0; y < gh; ++y) {
        for (int x = 0; x < gw; ++x) {
            float ox = 0, oy = 0;
            f.sample(x * step * sx, y * step * sy, ox, oy);
            const size_t i = at(x, y);
            dx[i] = ox / sx;
            dy[i] = oy / sy;
            freeze[i] = quint8(f.frozen(x * step * sx, y * step * sy) * 255.f + 0.5f);
        }
    }
    return true;
}

// ------------------------------------------------------------------ brush

float IsLiquifyEngine::falloff(float d, float r, float density)
{
    if (r <= 0 || d >= r) return 0.f;
    const float t = 1.f - d / r;
    const float smooth = t * t * (3.f - 2.f * t);
    // density 0: hard edge (full strength out to the rim); 100: soft from the centre
    const float k = qBound(0.f, density / 100.f, 1.f);
    const float h = std::min(1.f, t * 2.f);
    return (1.f - k) * h * h * (3.f - 2.f * h) + k * smooth;
}

QRect IsLiquifyEngine::dab(IsLiquifyTool tool, const IsLiquifyBrush &brush, const QPointF &c, const QPointF &motion, double dt)
{
    IsLiquifyField &f = field;
    if (f.isNull()) return QRect();
    const float r = float(std::max(0.5, brush.size / 2.0));
    const float st = float(f.step);
    const float cx = float(c.x()), cy = float(c.y());

    const int gx0 = std::max(0, int(std::floor((cx - r) / st)));
    const int gy0 = std::max(0, int(std::floor((cy - r) / st)));
    const int gx1 = std::min(f.gw - 1, int(std::ceil((cx + r) / st)));
    const int gy1 = std::min(f.gh - 1, int(std::ceil((cy + r) / st)));
    if (gx0 > gx1 || gy0 > gy1) return QRect();

    const float pressure = float(qBound(0.0, brush.pressure, 100.0) / 100.0 * qBound(0.0, brush.stylus, 1.0));
    const float rate = float(qBound(0.0, brush.rate, 100.0) / 100.0);
    const float sign = brush.reverse ? -1.f : 1.f;
    const float density = float(brush.density);
    dt = qBound(0.0, dt, 0.25);

    const int bw = gx1 - gx0 + 1, bh = gy1 - gy0 + 1;
    const QRect dirty(int(std::floor(gx0 * st - st)), int(std::floor(gy0 * st - st)),
                      int(std::ceil(bw * st + 2 * st)), int(std::ceil(bh * st + 2 * st)));

    // ---- masks
    if (tool == IsLiquifyTool::Freeze || tool == IsLiquifyTool::Thaw) {
        for (int y = gy0; y <= gy1; ++y) {
            for (int x = gx0; x <= gx1; ++x) {
                const float w = falloff(std::hypot(x * st - cx, y * st - cy), r, density) * pressure;
                if (w <= 0) continue;
                quint8 &m = f.freeze[f.at(x, y)];
                if (tool == IsLiquifyTool::Freeze) m = std::max<quint8>(m, quint8(std::min(255.f, w * 255.f + 0.5f)));
                else m = std::min<quint8>(m, quint8(std::max(0.f, (1.f - w) * 255.f + 0.5f)));
            }
        }
        return dirty;
    }

    auto weightAt = [&](int x, int y) {
        const size_t i = f.at(x, y);
        return falloff(std::hypot(x * st - cx, y * st - cy), r, density) * (1.f - f.freeze[i] / 255.f);
    };
    auto pinEdge = [&](int x, int y) {
        if (!brush.pinEdges) return;
        if (x == 0 || x == f.gw - 1 || y == 0 || y == f.gh - 1 || x * st >= f.imageW || y * st >= f.imageH) {
            const size_t i = f.at(x, y);
            f.dx[i] = 0.f;
            f.dy[i] = 0.f;
        }
    };

    // ---- tools that change D in place
    if (tool == IsLiquifyTool::Reconstruct) {
        const float k = std::min(1.f, float(rate * dt * 4.0));
        const float kk = std::max(k, motion.isNull() ? 0.f : 0.08f * pressure);
        for (int y = gy0; y <= gy1; ++y) {
            for (int x = gx0; x <= gx1; ++x) {
                const float w = weightAt(x, y) * kk;
                if (w <= 0) continue;
                const size_t i = f.at(x, y);
                f.dx[i] *= 1.f - std::min(1.f, w);
                f.dy[i] *= 1.f - std::min(1.f, w);
            }
        }
        return dirty;
    }
    if (tool == IsLiquifyTool::Smooth) {
        // blend towards a box-blurred copy of D
        const int rb = std::max(1, int(r / st / 6.f));
        const int ex0 = std::max(0, gx0 - rb), ey0 = std::max(0, gy0 - rb);
        const int ex1 = std::min(f.gw - 1, gx1 + rb), ey1 = std::min(f.gh - 1, gy1 + rb);
        const int ew = ex1 - ex0 + 1, eh = ey1 - ey0 + 1;
        std::vector<float> hx(size_t(ew) * eh), hy(size_t(ew) * eh);
        for (int y = ey0; y <= ey1; ++y) {   // horizontal pass (running sums)
            const size_t row = f.at(0, y);
            float sx = 0, sy = 0;
            int lo = ex0, hi = ex0 - 1;
            for (int x = ex0; x <= ex1; ++x) {
                const int a = std::max(ex0, x - rb), z = std::min(ex1, x + rb);
                while (hi < z) { ++hi; sx += f.dx[row + hi]; sy += f.dy[row + hi]; }
                while (lo < a) { sx -= f.dx[row + lo]; sy -= f.dy[row + lo]; ++lo; }
                const float n = float(hi - lo + 1);
                hx[size_t(y - ey0) * ew + (x - ex0)] = sx / n;
                hy[size_t(y - ey0) * ew + (x - ex0)] = sy / n;
            }
        }
        // vertical pass into vx/vy over the dab rows
        std::vector<float> vx(size_t(bw) * bh), vy(size_t(bw) * bh);
        for (int x = gx0; x <= gx1; ++x) {
            float sx = 0, sy = 0;
            int lo = ey0, hi = ey0 - 1;
            for (int y = gy0; y <= gy1; ++y) {
                const int a = std::max(ey0, y - rb), z = std::min(ey1, y + rb);
                while (hi < z) { ++hi; sx += hx[size_t(hi - ey0) * ew + (x - ex0)]; sy += hy[size_t(hi - ey0) * ew + (x - ex0)]; }
                while (lo < a) { sx -= hx[size_t(lo - ey0) * ew + (x - ex0)]; sy -= hy[size_t(lo - ey0) * ew + (x - ex0)]; ++lo; }
                const float n = float(hi - lo + 1);
                vx[size_t(y - gy0) * bw + (x - gx0)] = sx / n;
                vy[size_t(y - gy0) * bw + (x - gx0)] = sy / n;
            }
        }
        const float k = std::min(1.f, float(rate * dt * 5.0) + (motion.isNull() ? 0.f : 0.1f * pressure));
        for (int y = gy0; y <= gy1; ++y) {
            for (int x = gx0; x <= gx1; ++x) {
                const float w = weightAt(x, y) * k;
                if (w <= 0) continue;
                const size_t i = f.at(x, y);
                const size_t v = size_t(y - gy0) * bw + (x - gx0);
                f.dx[i] += (vx[v] - f.dx[i]) * std::min(1.f, w);
                f.dy[i] += (vy[v] - f.dy[i]) * std::min(1.f, w);
                pinEdge(x, y);
            }
        }
        return dirty;
    }

    // ---- warping tools: D'(p) = D(p + s) + s
    // per-node sample offset s (image px) for a weight w at node position (px, py)
    float mx = float(motion.x()), my = float(motion.y());
    float amount = 0;     // bloat/pucker scale or twirl angle for this dab
    switch (tool) {
    case IsLiquifyTool::PushWarp:
        break;
    case IsLiquifyTool::PushLeft: {
        // left of the drag direction (y points down): (dy, -dx); Alt pushes right
        const float lx = my * sign, ly = -mx * sign;
        mx = lx;
        my = ly;
        break;
    }
    case IsLiquifyTool::Bloat:
    case IsLiquifyTool::Pucker:
        amount = float(rate * dt * 1.2) * ((tool == IsLiquifyTool::Bloat) ? sign : -sign);
        amount = qBound(-0.25f, amount, 0.25f);
        break;
    case IsLiquifyTool::TwirlCW:
        amount = float(rate * dt * 2.5) * sign;   // radians per second at full rate
        amount = qBound(-0.4f, amount, 0.4f);
        break;
    default:
        return QRect();
    }
    const bool dragging = tool == IsLiquifyTool::PushWarp || tool == IsLiquifyTool::PushLeft;
    if (dragging && mx == 0 && my == 0) return QRect();
    if (!dragging && amount == 0) return QRect();

    auto offset = [&](float px, float py, float w, float &sx, float &sy) {
        if (dragging) {
            sx = -mx * w * pressure;
            sy = -my * w * pressure;
        } else if (tool == IsLiquifyTool::TwirlCW) {
            // sample at the position rotated back by the angle -> content turns clockwise
            const float a = amount * w, c = std::cos(a), s = std::sin(a);
            const float vx = px - cx, vy = py - cy;
            sx = (c * vx + s * vy) - vx;
            sy = (-s * vx + c * vy) - vy;
        } else {
            // bloat: sample nearer the centre -> content grows
            sx = -(px - cx) * amount * w;
            sy = -(py - cy) * amount * w;
        }
    };
    // copy of D around the dab (grown by the largest offset) to read from
    float maxShift = dragging ? std::hypot(mx, my) * pressure : r * std::abs(amount) * 1.5f;
    const int grow = int(std::ceil(maxShift / st)) + 2;
    const int ex0 = std::max(0, gx0 - grow), ey0 = std::max(0, gy0 - grow);
    const int ex1 = std::min(f.gw - 1, gx1 + grow), ey1 = std::min(f.gh - 1, gy1 + grow);
    const int ew = ex1 - ex0 + 1, eh = ey1 - ey0 + 1;
    m_tmpX.resize(size_t(ew) * eh);
    m_tmpY.resize(size_t(ew) * eh);
    for (int y = ey0; y <= ey1; ++y) {
        std::copy_n(&f.dx[f.at(ex0, y)], ew, &m_tmpX[size_t(y - ey0) * ew]);
        std::copy_n(&f.dy[f.at(ex0, y)], ew, &m_tmpY[size_t(y - ey0) * ew]);
    }
    const float *tx = m_tmpX.data(), *ty = m_tmpY.data();
    auto readOld = [&](float ix, float iy, float &ox, float &oy) {   // image px
        float gx = ix / st - ex0, gy = iy / st - ey0;
        gx = qBound(0.f, gx, ew - 1.001f);
        gy = qBound(0.f, gy, eh - 1.001f);
        const int x0 = int(gx), y0 = int(gy);
        const float fx = gx - x0, fy = gy - y0;
        const size_t i = size_t(y0) * ew + x0;
        const size_t i1 = (x0 + 1 < ew) ? i + 1 : i;
        const size_t j = (y0 + 1 < eh) ? i + ew : i;
        const size_t j1 = (x0 + 1 < ew) ? j + 1 : j;
        const float a = tx[i] + (tx[i1] - tx[i]) * fx, b = tx[j] + (tx[j1] - tx[j]) * fx;
        const float c = ty[i] + (ty[i1] - ty[i]) * fx, d = ty[j] + (ty[j1] - ty[j]) * fx;
        ox = a + (b - a) * fy;
        oy = c + (d - c) * fy;
    };

    auto rows = [&](int b, int e) {
        for (int y = gy0 + b; y < gy0 + e; ++y) {
            for (int x = gx0; x <= gx1; ++x) {
                const float w = weightAt(x, y);
                if (w <= 0) continue;
                const float px = x * st, py = y * st;
                float sx = 0, sy = 0;
                offset(px, py, w, sx, sy);
                float ox = 0, oy = 0;
                readOld(px + sx, py + sy, ox, oy);
                const size_t i = f.at(x, y);
                f.dx[i] = ox + sx;
                f.dy[i] = oy + sy;
                pinEdge(x, y);
            }
        }
    };
    if (size_t(bw) * bh > 40000) isLiquifyParallel(bh, rows, 16);
    else rows(0, bh);

    // the dab moved pixels in from up to maxShift away: those areas show new content too
    return dirty.adjusted(-int(maxShift), -int(maxShift), int(maxShift), int(maxShift));
}

void IsLiquifyEngine::reconstructAll(double amount)
{
    const float keep = float(1.0 - qBound(0.0, amount, 100.0) / 100.0);
    IsLiquifyField &f = field;
    for (size_t i = 0; i < f.dx.size(); ++i) {
        const float fr = f.freeze[i] / 255.f;
        const float k = keep + (1.f - keep) * fr;   // frozen nodes keep their distortion
        f.dx[i] *= k;
        f.dy[i] *= k;
    }
}

// ------------------------------------------------------------------ preview

void IsLiquifyPyramid::build(const QImage &src)
{
    m_levels.clear();
    if (src.isNull()) return;
    m_levels.push_back(src.convertToFormat(QImage::Format_ARGB32_Premultiplied));
    while (m_levels.back().width() > 64 && m_levels.back().height() > 64) {
        const QImage &a = m_levels.back();
        const int w = (a.width() + 1) / 2, h = (a.height() + 1) / 2;
        QImage b(w, h, QImage::Format_ARGB32_Premultiplied);
        isLiquifyParallel(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                const quint32 *r0 = reinterpret_cast<const quint32 *>(a.constScanLine(std::min(a.height() - 1, 2 * y)));
                const quint32 *r1 = reinterpret_cast<const quint32 *>(a.constScanLine(std::min(a.height() - 1, 2 * y + 1)));
                quint32 *o = reinterpret_cast<quint32 *>(b.scanLine(y));
                for (int x = 0; x < w; ++x) {
                    const int x0 = std::min(a.width() - 1, 2 * x), x1 = std::min(a.width() - 1, 2 * x + 1);
                    quint32 v = 0;
                    for (int sh = 0; sh < 32; sh += 8) {
                        const quint32 s = ((r0[x0] >> sh) & 0xff) + ((r0[x1] >> sh) & 0xff)
                                        + ((r1[x0] >> sh) & 0xff) + ((r1[x1] >> sh) & 0xff);
                        v |= ((s + 2) >> 2) << sh;
                    }
                    o[x] = v;
                }
            }
        }, 16);
        m_levels.push_back(std::move(b));
    }
}

int IsLiquifyPyramid::levelFor(double imagePxPerScreenPx) const
{
    int l = 0;
    double s = imagePxPerScreenPx;
    while (s >= 2.0 && l + 1 < int(m_levels.size())) {
        s /= 2.0;
        ++l;
    }
    return l;
}

void isLiquifyRender(const IsLiquifyField &field, const IsLiquifyPyramid &src, QImage &dst,
                     const QPointF &origin, double scale, const QRect &dirty, bool pinEdges)
{
    if (src.isEmpty() || field.isNull() || dst.isNull()) return;
    const QRect area = dirty & dst.rect();
    if (area.isEmpty()) return;
    const int L = src.levelFor(scale);
    const QImage &img = src.level(L);
    // level pixels per image pixel (levels round sizes up, so use the real ratio)
    const float kx = float(img.width()) / src.size().width();
    const float ky = float(img.height()) / src.size().height();
    const int W = img.width(), H = img.height();
    const uchar *bits = img.constBits();
    const qsizetype bpl = img.bytesPerLine();
    const float ox = float(origin.x()), oy = float(origin.y()), sc = float(scale);
    const float iw = float(field.imageW), ih = float(field.imageH);

    isLiquifyParallel(area.height(), [&](int b, int e) {
        for (int j = area.top() + b; j < area.top() + e; ++j) {
            quint32 *out = reinterpret_cast<quint32 *>(dst.scanLine(j));
            const float y = oy + (j + 0.5f) * sc;
            for (int i = area.left(); i <= area.right(); ++i) {
                const float x = ox + (i + 0.5f) * sc;
                if (x < 0 || y < 0 || x >= iw || y >= ih) {
                    out[i] = 0;
                    continue;
                }
                float ddx = 0, ddy = 0;
                field.sample(x, y, ddx, ddy);
                float qx = x + ddx, qy = y + ddy;
                if (pinEdges) {
                    qx = qBound(0.f, qx, iw - 0.001f);
                    qy = qBound(0.f, qy, ih - 0.001f);
                }
                // bilinear in the level (pixel centres at +0.5)
                const float lx = qx * kx - 0.5f, ly = qy * ky - 0.5f;
                const int x0 = int(std::floor(lx)), y0 = int(std::floor(ly));
                const float fx = lx - x0, fy = ly - y0;
                auto px = [&](int xx, int yy) -> quint32 {
                    if (xx < 0 || yy < 0 || xx >= W || yy >= H) {
                        if (!pinEdges) return 0;
                        xx = qBound(0, xx, W - 1);
                        yy = qBound(0, yy, H - 1);
                    }
                    return reinterpret_cast<const quint32 *>(bits + yy * bpl)[xx];
                };
                const quint32 p00 = px(x0, y0), p10 = px(x0 + 1, y0), p01 = px(x0, y0 + 1), p11 = px(x0 + 1, y0 + 1);
                const int w00 = int((1 - fx) * (1 - fy) * 256 + 0.5f), w10 = int(fx * (1 - fy) * 256 + 0.5f);
                const int w01 = int((1 - fx) * fy * 256 + 0.5f), w11 = 256 - w00 - w10 - w01;
                quint32 v = 0;
                for (int sh = 0; sh < 32; sh += 8) {
                    const int s = int((p00 >> sh) & 0xff) * w00 + int((p10 >> sh) & 0xff) * w10
                                + int((p01 >> sh) & 0xff) * w01 + int((p11 >> sh) & 0xff) * w11;
                    v |= quint32(qBound(0, (s + 128) >> 8, 255)) << sh;
                }
                out[i] = v;
            }
        }
    }, 8);
}
