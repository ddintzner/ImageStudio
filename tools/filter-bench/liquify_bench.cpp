// Liquify engine check + timings (tools/filter-bench/build.sh liquify).
// Usage: liquify_bench [image] [out.png]
#include "IsLiquifyEngine.h"

#include <QElapsedTimer>
#include <QGuiApplication>
#include <QImage>
#include <cstdio>

int main(int argc, char **argv)
{
    QImage src(argc > 1 ? argv[1] : "", nullptr);
    if (src.isNull()) {   // synthetic 6000x4000 checker
        src = QImage(6000, 4000, QImage::Format_ARGB32_Premultiplied);
        for (int y = 0; y < src.height(); ++y)
            for (int x = 0; x < src.width(); ++x)
                src.setPixel(x, y, ((x / 100 + y / 100) & 1) ? 0xffd0d0d0 : 0xff303070);
    }
    const int W = src.width(), H = src.height();
    QElapsedTimer t;

    t.start();
    IsLiquifyPyramid pyr;
    pyr.build(src);
    std::printf("image %dx%d, pyramid %d levels: %lld ms\n", W, H, pyr.levels(), t.elapsed());

    IsLiquifyEngine e;
    e.field.init(W, H, isLiquifyStepFor(W, H));
    std::printf("field step %d, %dx%d nodes\n", e.field.step, e.field.gw, e.field.gh);

    IsLiquifyBrush b;
    b.size = W / 8.0;
    // a push stroke of 60 dabs across the image
    t.restart();
    QPointF p(W * 0.3, H * 0.5);
    for (int i = 0; i < 60; ++i) {
        const QPointF m(W * 0.004, H * 0.001);
        e.dab(IsLiquifyTool::PushWarp, b, p, m, 0.016);
        p += m;
    }
    std::printf("60 push dabs (brush %.0f px): %.2f ms/dab\n", b.size, t.nsecsElapsed() / 1e6 / 60);
    t.restart();
    for (int i = 0; i < 30; ++i) e.dab(IsLiquifyTool::Bloat, b, QPointF(W * 0.7, H * 0.4), QPointF(), 0.03);
    std::printf("30 bloat dabs: %.2f ms/dab\n", t.nsecsElapsed() / 1e6 / 30);
    t.restart();
    for (int i = 0; i < 30; ++i) e.dab(IsLiquifyTool::TwirlCW, b, QPointF(W * 0.5, H * 0.75), QPointF(), 0.03);
    std::printf("30 twirl dabs: %.2f ms/dab\n", t.nsecsElapsed() / 1e6 / 30);
    t.restart();
    for (int i = 0; i < 10; ++i) e.dab(IsLiquifyTool::Smooth, b, QPointF(W * 0.45, H * 0.5), QPointF(), 0.03);
    std::printf("10 smooth dabs: %.2f ms/dab\n", t.nsecsElapsed() / 1e6 / 10);

    // full-window redraw at fit-to-screen (1600 px wide)
    const double scale = double(W) / 1600.0;
    QImage view(1600, int(H / scale), QImage::Format_ARGB32_Premultiplied);
    t.restart();
    for (int i = 0; i < 10; ++i) isLiquifyRender(e.field, pyr, view, QPointF(0, 0), scale, view.rect(), true);
    std::printf("full view redraw %dx%d: %.2f ms\n", view.width(), view.height(), t.nsecsElapsed() / 1e6 / 10);
    QImage dabView(view);
    t.restart();
    for (int i = 0; i < 10; ++i) isLiquifyRender(e.field, pyr, dabView, QPointF(0, 0), scale, QRect(500, 300, 250, 250), true);
    std::printf("brush-sized redraw: %.2f ms\n", t.nsecsElapsed() / 1e6 / 10);
    // 100% view of the centre
    QImage full(1600, 1000, QImage::Format_ARGB32_Premultiplied);
    t.restart();
    isLiquifyRender(e.field, pyr, full, QPointF(W / 2 - 800, H / 2 - 500), 1.0, full.rect(), true);
    std::printf("100%% view redraw 1600x1000: %.2f ms\n", t.nsecsElapsed() / 1e6);

    t.restart();
    const QByteArray bytes = e.field.toBytes(true);
    IsLiquifyField back;
    const bool ok = back.fromBytes(bytes);
    std::printf("serialise: %lld KB, round trip %s, %lld ms\n", (long long)bytes.size() / 1024, ok ? "ok" : "FAILED", t.elapsed());
    double err = 0;
    for (size_t i = 0; i < back.dx.size(); ++i) err = std::max(err, double(std::abs(back.dx[i] - e.field.dx[i])));
    std::printf("max round-trip error %.3f px\n", err);

    if (argc > 2) view.save(argv[2]);
    return 0;
}
