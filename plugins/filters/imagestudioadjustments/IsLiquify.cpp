/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "IsLiquify.h"

#include "IsLiquifyDialog.h"
#include "IsLiquifyEngine.h"

#include <QHash>
#include <QMutex>
#include <QMutexLocker>
#include <QSharedPointer>

#include <cmath>

#include <filter/kis_filter_category_ids.h>
#include <filter/kis_filter_configuration.h>
#include <KisGlobalResourcesInterface.h>
#include <kis_paint_device.h>
#include <kis_selection.h>

#include <cstring>
#include <vector>

namespace {
// the decoded mesh of the last configuration (the preview and the final
// run read the same mesh many times)
QSharedPointer<const IsLiquifyField> meshFor(const KisFilterConfigurationSP config)
{
    static QMutex mutex;
    static QByteArray lastKey;
    static QSharedPointer<const IsLiquifyField> last;
    const QByteArray key = config ? config->getString("mesh").toLatin1() : QByteArray();
    QMutexLocker l(&mutex);
    if (key == lastKey && last) return last;
    QSharedPointer<IsLiquifyField> f(new IsLiquifyField);
    if (key.isEmpty() || !f->fromBytes(QByteArray::fromBase64(key))) f.reset();
    lastKey = key;
    last = f;
    return last;
}
}

IsLiquifyFilter::IsLiquifyFilter()
    : IsPlaneFilter(id(), FiltersCategoryOtherId, i18n("Li&quify..."))
{
    // the mesh covers the whole canvas and pixels move anywhere: one job,
    // split over the cores inside run()
    setSupportsThreading(false);
    setShowConfigurationWidget(false);
}

KisFilterConfigurationSP IsLiquifyFilter::defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const
{
    KisFilterConfigurationSP config = factoryConfiguration(resourcesInterface);
    config->setProperty("mesh", QString());
    config->setProperty("pin_edges", true);
    return config;
}

KisFilterConfigurationSP IsLiquifyFilter::execWorkspace(WorkspaceContext &context) const
{
    const QRect canvas = context.imageBounds;
    if (!context.device || canvas.isEmpty()) return KisFilterConfigurationSP();

    IsLiquifyInput in;
    in.title = context.documentName.isEmpty() ? i18n("Untitled") : context.documentName;
    in.layer = context.device->convertToQImage(nullptr, canvas.x(), canvas.y(), canvas.width(), canvas.height());
    if (context.projection) {
        in.backdrop = context.projection->convertToQImage(nullptr, canvas.x(), canvas.y(), canvas.width(), canvas.height());
    }
    if (context.selection) {
        QImage mask(canvas.size(), QImage::Format_Grayscale8);
        std::vector<quint8> bytes(size_t(canvas.width()) * canvas.height());
        context.selection->projection()->readBytes(bytes.data(), canvas);
        for (int y = 0; y < canvas.height(); ++y) {
            memcpy(mask.scanLine(y), bytes.data() + size_t(y) * canvas.width(), size_t(canvas.width()));
        }
        in.selection = mask;
    }
    in.horizontalGuides = context.horizontalGuides;
    in.verticalGuides = context.verticalGuides;
    in.lastConfiguration = context.lastConfiguration;

    IsLiquifyDialog dlg(in, context.parent);
    if (dlg.exec() != QDialog::Accepted) return KisFilterConfigurationSP();
    KisFilterConfigurationSP config = defaultConfiguration(KisGlobalResourcesInterface::instance());
    config->setProperty("mesh", QString::fromLatin1(dlg.meshBytes().toBase64()));
    config->setProperty("pin_edges", dlg.pinEdges());
    return config;
}

QRect IsLiquifyFilter::inputRect(const QRect &applyRect, const QRect &canvas, const KisFilterConfigurationSP, int) const
{
    return canvas.isEmpty() ? applyRect : (canvas | applyRect);
}

void IsLiquifyFilter::run(const Planes &in, Planes &out, int, const KisFilterConfigurationSP config) const
{
    const RunContext &ctx = context();
    const QRect canvas = !ctx.canvas.isEmpty() ? ctx.canvas : QRect(in.ox, in.oy, in.w, in.h);
    QSharedPointer<const IsLiquifyField> mesh = meshFor(config);
    const bool pin = config ? config->getBool("pin_edges", true) : true;

    auto copyThrough = [&]() {
        for (int y = 0; y < out.h; ++y) {
            for (int x = 0; x < out.w; ++x) {
                const int sx = qBound(0, out.ox + x - in.ox, in.w - 1), sy = qBound(0, out.oy + y - in.oy, in.h - 1);
                for (int c = 0; c < 4; ++c) out.at(c, x, y) = in.at(c, sx, sy);
            }
        }
    };
    if (!mesh || mesh->isNull()) {
        copyThrough();
        return;
    }

    // premultiplied float copy for bicubic taps
    const int W = in.w, H = in.h;
    std::vector<float> src(size_t(W) * H * 4);
    parallelFor(H, [&](int y0, int y1) {
        for (size_t i = size_t(y0) * W; i < size_t(y1) * W; ++i) {
            const float a = in.c[3][i];
            src[i * 4 + 0] = in.c[0][i] * a / 65535.f;
            src[i * 4 + 1] = in.c[1][i] * a / 65535.f;
            src[i * 4 + 2] = in.c[2][i] * a / 65535.f;
            src[i * 4 + 3] = a;
        }
    }, 32);

    // this level of detail -> full-size mesh coordinates
    const float kx = float(mesh->imageW) / canvas.width();
    const float ky = float(mesh->imageH) / canvas.height();
    const float cl = float(canvas.left()), ct = float(canvas.top());
    const float cr = float(canvas.right() + 1), cb = float(canvas.bottom() + 1);

    auto fetch = [&](int X, int Y, bool &outside) -> const float * {
        if (X < canvas.left() || Y < canvas.top() || X > canvas.right() || Y > canvas.bottom()) {
            outside = true;
            X = qBound(canvas.left(), X, canvas.right());
            Y = qBound(canvas.top(), Y, canvas.bottom());
        }
        const int lx = qBound(0, X - in.ox, W - 1), ly = qBound(0, Y - in.oy, H - 1);
        return &src[(size_t(ly) * W + lx) * 4];
    };

    parallelFor(out.h, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            const float Y = out.oy + y + 0.5f;
            for (int x = 0; x < out.w; ++x) {
                const float X = out.ox + x + 0.5f;
                if (X < cl || Y < ct || X >= cr || Y >= cb) {   // outside the canvas: untouched
                    const int sx = qBound(0, out.ox + x - in.ox, in.w - 1), sy = qBound(0, out.oy + y - in.oy, in.h - 1);
                    for (int c = 0; c < 4; ++c) out.at(c, x, y) = in.at(c, sx, sy);
                    continue;
                }
                float ddx = 0, ddy = 0;
                mesh->sample((X - cl) * kx, (Y - ct) * ky, ddx, ddy);
                double fx = X + ddx / kx, fy = Y + ddy / ky;
                if (pin) {
                    fx = qBound(double(cl), fx, double(cr) - 0.001);
                    fy = qBound(double(ct), fy, double(cb) - 0.001);
                }
                // Catmull-Rom bicubic (pixel centres at +0.5)
                fx -= 0.5;
                fy -= 0.5;
                const int ix = int(std::floor(fx)), iy = int(std::floor(fy));
                const float tx = float(fx - ix), ty = float(fy - iy);
                float wx[4], wy[4];
                auto weights = [](float t, float w[4]) {
                    const float t2 = t * t, t3 = t2 * t;
                    w[0] = -0.5f * t3 + t2 - 0.5f * t;
                    w[1] = 1.5f * t3 - 2.5f * t2 + 1.f;
                    w[2] = -1.5f * t3 + 2.f * t2 + 0.5f * t;
                    w[3] = 0.5f * t3 - 0.5f * t2;
                };
                weights(tx, wx);
                weights(ty, wy);
                float acc[4] = {0, 0, 0, 0};
                for (int j = 0; j < 4; ++j) {
                    for (int i = 0; i < 4; ++i) {
                        bool outside = false;
                        const float *p = fetch(ix - 1 + i, iy - 1 + j, outside);
                        const float w = wx[i] * wy[j];
                        if (outside && !pin) {   // beyond the edge reads as transparent
                            continue;
                        }
                        acc[0] += w * p[0]; acc[1] += w * p[1]; acc[2] += w * p[2]; acc[3] += w * p[3];
                    }
                }
                const float a = qBound(0.f, acc[3], 65535.f);
                out.at(3, x, y) = quint16(a + 0.5f);
                for (int c = 0; c < 3; ++c) {
                    const float v = a > 0.5f ? acc[c] * 65535.f / a : 0.f;
                    out.at(c, x, y) = quint16(qBound(0.f, v, 65535.f) + 0.5f);
                }
            }
        }
    }, 16);
}
