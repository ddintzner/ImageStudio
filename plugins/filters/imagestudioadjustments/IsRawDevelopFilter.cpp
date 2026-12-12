/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "IsRawDevelopFilter.h"

#include <algorithm>
#include <cmath>

#include <filter/kis_filter_category_ids.h>
#include <filter/kis_filter_configuration.h>
#include <KisGlobalResourcesInterface.h>

#include <dialogs/IsDevelopEngine.h>
#include <dialogs/IsRawDevelopDialog.h>

IsRawDevelopFilter::IsRawDevelopFilter()
    : IsPlaneFilter(id(), FiltersCategoryAdjustId, i18n("Raw &Develop Filter..."))
{
    // the analysis (local tone bases, haze, auto statistics) is made once
    // for the whole layer, so the layer is filtered in one piece
    setSupportsThreading(false);
    setSupportsPainting(false);
    setSupportsAdjustmentLayers(false);
}

KisFilterConfigurationSP IsRawDevelopFilter::defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const
{
    KisFilterConfigurationSP c = factoryConfiguration(resourcesInterface);
    IsRawDevelopDialog::toConfiguration(IsDevelop::Settings(false), c.data());
    return c;
}

KisFilterConfigurationSP IsRawDevelopFilter::execWorkspace(WorkspaceContext &context) const
{
    // starts from the last settings used on this filter (Ctrl+Alt+F), else the saved defaults
    IsDevelop::Settings settings = context.lastConfiguration
        ? IsRawDevelopDialog::fromConfiguration(context.lastConfiguration.data())
        : IsRawDevelopDialog::savedDefaults(false);
    if (!IsRawDevelopDialog::runFilter(context.parent, context.device, context.imageBounds, settings)) {
        return KisFilterConfigurationSP();
    }
    KisFilterConfigurationSP config = factoryConfiguration(KisGlobalResourcesInterface::instance());
    IsRawDevelopDialog::toConfiguration(settings, config.data());
    return config;
}

QRect IsRawDevelopFilter::inputRect(const QRect &applyRect, const QRect &canvas, const KisFilterConfigurationSP, int) const
{
    return canvas.isEmpty() ? applyRect : (canvas | applyRect);
}

void IsRawDevelopFilter::run(const Planes &in, Planes &out, int, const KisFilterConfigurationSP config) const
{
    using namespace IsDevelop;
    const QRect canvas = context().canvas.isEmpty() ? QRect(in.ox, in.oy, in.w, in.h) : context().canvas;
    const Settings s = IsRawDevelopDialog::fromConfiguration(config.data());

    // the input covers the canvas (plus any layer area outside it)
    SourceView whole;
    whole.w = in.w;
    whole.h = in.h;
    whole.ox = in.ox - canvas.x();
    whole.oy = in.oy - canvas.y();
    for (int c = 0; c < 4; ++c) whole.ch[c] = in.c[c].data();
    whole.pixStep = 1;
    whole.rowStride = in.w;

    // analyse the canvas area only, like the window's preview does
    SourceView canvasView = whole;
    const int cx = std::clamp(canvas.x() - in.ox, 0, in.w - 1);
    const int cy = std::clamp(canvas.y() - in.oy, 0, in.h - 1);
    canvasView.w = std::min(canvas.width(), in.w - cx);
    canvasView.h = std::min(canvas.height(), in.h - cy);
    canvasView.ox = 0;
    canvasView.oy = 0;
    for (int c = 0; c < 4; ++c) canvasView.ch[c] = in.c[c].data() + size_t(cy) * in.w + cx;

    const Analysis a = analyse(canvasView);
    const Prepared p = prepare(s, a);
    Frame f;
    f.imageW = canvas.width();
    f.imageH = canvas.height();
    f.scale = 1.0;

    const int x0 = out.ox - canvas.x();
    const int y0 = out.oy - canvas.y();
    auto clamp16 = [](float v) { return quint16(std::lround(std::clamp(v, 0.f, 1.f) * 65535.f)); };
    render(whole, a, p, f, x0, y0, x0 + out.w, y0 + out.h,
           [&](int y, const float *row, int n) {
               const int j = y - y0;
               if (j < 0 || j >= out.h) return;
               const size_t base = size_t(j) * out.w;
               const int cnt = std::min(n, out.w);
               for (int i = 0; i < cnt; ++i) {
                   out.c[2][base + i] = clamp16(row[i * 4 + 0]);
                   out.c[1][base + i] = clamp16(row[i * 4 + 1]);
                   out.c[0][base + i] = clamp16(row[i * 4 + 2]);
                   out.c[3][base + i] = clamp16(row[i * 4 + 3]);
               }
           });
}
