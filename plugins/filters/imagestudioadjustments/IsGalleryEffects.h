/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef IS_GALLERY_EFFECTS_H
#define IS_GALLERY_EFFECTS_H

#include <QString>
#include <QStringList>
#include <QVector>

#include <vector>

/**
 * The 47 effects of PS Filter Gallery (Artistic, Brush Strokes, Distort,
 * Sketch, Stylize, Texture), written without Krita types so they can run on
 * a thumbnail for the effect grid and be tested on their own.
 *
 * Every effect is local (reads at most border() pixels round a pixel) and
 * uses absolute image coordinates for noise and textures, so tiles match.
 * Images are straight (not premultiplied) float RGBA, 0..1.
 */
namespace IsArt {

struct Img {
    int w = 0, h = 0;
    int ox = 0, oy = 0;          //!< image position of the top-left pixel
    std::vector<float> c[4];     //!< R, G, B, A
    void resize(int W, int H)
    {
        w = W; h = H;
        for (auto &p : c) p.assign(size_t(W) * H, 0.f);
    }
};

struct Rgb { float r, g, b; };

struct Ctx {
    Rgb fg {0, 0, 0};            //!< foreground colour (Sketch ink)
    Rgb bg {1, 1, 1};            //!< background colour (paper, Diffuse Glow)
    unsigned seed = 1;
};

/// one setting of an effect
struct Param {
    enum Type { Slider, Menu, Check, Color };
    QString key;
    QString label;
    Type type;
    double min, max, def;
    QStringList items;           //!< Menu entries
    QString defColor;            //!< Color default (#rrggbb)
};

struct Effect {
    QString id;                  //!< stable id stored in configs, e.g. "colored_pencil"
    QString name;                //!< PS name
    int group;                   //!< index into groupNames()
    QVector<Param> params;
};

QStringList groupNames();
const QVector<Effect> &effects();
int indexOf(const QString &id);

/// values in the order of Effect::params (Color: packed 0xRRGGBB)
using Values = std::vector<double>;
Values defaults(const Effect &e);

/// pixels needed round the area
int border(int effect, const Values &v);
/// \p out gets in's size and position
void apply(int effect, const Values &v, const Ctx &ctx, const Img &in, Img &out);

} // namespace IsArt

#endif
