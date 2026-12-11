/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef IS_LIQUIFY_ENGINE_H
#define IS_LIQUIFY_ENGINE_H

#include <QByteArray>
#include <QImage>
#include <QPointF>
#include <QRect>

#include <functional>
#include <vector>

/**
 * Engine of Filter > Liquify (Krita-free, Qt Core/Gui only, so
 * tools/filter-bench can build it on its own).
 *
 * The warp is a backward displacement field: the result at image
 * position p is the source at p + D(p). D lives on a grid of nodes
 * `step` image pixels apart and is interpolated bilinearly between them,
 * which keeps brush dabs cheap on big images and makes the field smooth.
 *
 * A brush dab maps every node inside the brush to a sample offset s
 * (scaled by the brush weight w) and sets D'(p) = D(p + s) + s, which
 * moves the picture by -s there. Reconstruct scales D towards 0, Smooth
 * blurs it. The freeze mask (0..255 per node) scales w down.
 */
struct IsLiquifyField {
    int imageW = 0;
    int imageH = 0;
    int step = 1;   //!< image pixels between grid nodes
    int gw = 0;     //!< nodes across (covers imageW inclusive)
    int gh = 0;
    std::vector<float> dx;
    std::vector<float> dy;
    std::vector<quint8> freeze;

    void init(int width, int height, int stepPx);
    bool isNull() const { return gw == 0; }
    bool isIdentity() const;
    void clearDisplacement();

    inline size_t at(int gx, int gy) const { return size_t(gy) * gw + gx; }

    //! displacement at an image position (bilinear between nodes, clamped)
    inline void sample(float x, float y, float &ox, float &oy) const
    {
        float fx = x / step, fy = y / step;
        fx = fx < 0 ? 0 : (fx > gw - 1.001f ? gw - 1.001f : fx);
        fy = fy < 0 ? 0 : (fy > gh - 1.001f ? gh - 1.001f : fy);
        const int ix = int(fx), iy = int(fy);
        const float tx = fx - ix, ty = fy - iy;
        const size_t i = size_t(iy) * gw + ix;
        const float a = dx[i] + (dx[i + 1] - dx[i]) * tx;
        const float b = dx[i + gw] + (dx[i + gw + 1] - dx[i + gw]) * tx;
        const float c = dy[i] + (dy[i + 1] - dy[i]) * tx;
        const float d = dy[i + gw] + (dy[i + gw + 1] - dy[i + gw]) * tx;
        ox = a + (b - a) * ty;
        oy = c + (d - c) * ty;
    }
    //! freeze value 0..1 at an image position (nearest node)
    inline float frozen(float x, float y) const
    {
        const int gx = qBound(0, int(x / step + 0.5f), gw - 1);
        const int gy = qBound(0, int(y / step + 0.5f), gh - 1);
        return freeze[at(gx, gy)] / 255.f;
    }

    //! nodes whose displacement is not zero (grid coordinates), empty if none
    QRect usedNodes() const;

    //! compact serialisation (only the used area, 1/16 px fixed point, zlib)
    QByteArray toBytes(bool withFreeze = false) const;
    //! false if \p bytes is not a field; the field is re-gridded to \p width x \p height if those differ
    bool fromBytes(const QByteArray &bytes, int width = 0, int height = 0);
};

/// Grid step that keeps a field of an image this size at or below ~4M nodes.
int isLiquifyStepFor(int width, int height);

enum class IsLiquifyTool {
    PushWarp,     //!< W  ("Forward Warp" in PS)
    Reconstruct,  //!< R
    Smooth,       //!< E
    TwirlCW,      //!< C  (Alt: counter-clockwise)
    Pucker,       //!< S  (Alt: Bloat)
    Bloat,        //!< B  (Alt: Pucker)
    PushLeft,     //!< O  (Alt: push right)
    Freeze,       //!< F
    Thaw,         //!< D
};

struct IsLiquifyBrush {
    double size = 100;       //!< diameter in image pixels (PS 1..15000)
    double density = 50;     //!< 0..100 how much the edge feathers
    double pressure = 100;   //!< 1..100 strength of dragging tools
    double rate = 80;        //!< 0..100 speed of tools that work in place
    double stylus = 1.0;     //!< tablet pressure 0..1 (1 when Stylus Pressure is off)
    bool reverse = false;    //!< Alt held
    bool pinEdges = true;    //!< keep the image edges where they are
};

class IsLiquifyEngine
{
public:
    IsLiquifyField field;

    /**
     * One dab of \p tool at image position \p c. \p motion is how far the
     * pointer moved since the last dab (image px; dragging tools), \p dt the
     * time the brush has been held there in seconds (tools that work in
     * place). Returns the image area whose result changed.
     */
    QRect dab(IsLiquifyTool tool, const IsLiquifyBrush &brush, const QPointF &c, const QPointF &motion, double dt);

    //! Reconstruct... dialog: keep (100 - amount)% of the distortion outside frozen areas
    void reconstructAll(double amount);
    //! Restore All: remove all distortion (ignores the freeze mask, like PS)
    void restoreAll() { field.clearDisplacement(); }

    //! brush weight 0..1 at distance \p d of a brush of radius \p r
    static float falloff(float d, float r, float density);

private:
    std::vector<float> m_tmpX, m_tmpY;
};

/// Downscaled copies of the source for the on-screen preview.
class IsLiquifyPyramid
{
public:
    //! \p src is converted to premultiplied ARGB32
    void build(const QImage &src);
    bool isEmpty() const { return m_levels.empty(); }
    QSize size() const { return m_levels.empty() ? QSize() : m_levels[0].size(); }
    //! level whose pixels are about \p imagePxPerScreenPx image pixels big
    int levelFor(double imagePxPerScreenPx) const;
    const QImage &level(int i) const { return m_levels[size_t(i)]; }
    int levels() const { return int(m_levels.size()); }

private:
    std::vector<QImage> m_levels;
};

/**
 * Draws the warped image into \p dst (premultiplied ARGB32). Screen pixel
 * (i, j) shows image position origin + (i + 0.5, j + 0.5) * scale, where
 * scale = image px per screen px. Only \p dirty (dst coordinates) is drawn;
 * runs on all cores. Areas sampled from outside the image are transparent
 * unless \p pinEdges (then the edge repeats).
 */
void isLiquifyRender(const IsLiquifyField &field, const IsLiquifyPyramid &src, QImage &dst,
                     const QPointF &origin, double scale, const QRect &dirty, bool pinEdges);

/// Runs fn(begin, end) over [0, n) on all cores.
void isLiquifyParallel(int n, const std::function<void(int, int)> &fn, int grain = 8);

#endif
