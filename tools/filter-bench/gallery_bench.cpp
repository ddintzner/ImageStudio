// Blur Gallery engine (IsGalleryKernels.h): blur-size calibration + 24 MP timings.
// Build: see build.sh next to this file. Not part of the app build.
#include "IsGalleryKernels.h"

#include <chrono>
#include <cstdio>
#include <random>

using namespace IsGallery;

static IsPlanes photo(int w, int h)
{
    IsPlanes p; p.resize(w, h);
    std::mt19937 rng(5);
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        for (int c = 0; c < 3; ++c) p.at(c, x, y) = quint16(((x * (c + 3) + y * 7) % 256) * 257 ^ (rng() & 0x3FF));
        p.at(3, x, y) = 65535;
    }
    return p;
}

template<class F> static double ms(F f) {
    auto t = std::chrono::steady_clock::now(); f();
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
}

int main()
{
    // 1. calibration: a white dot blurred by a Field pin of radius R spreads with sigma ~ R / 2
    for (double R : {3.0, 8.0, 20.0, 60.0, 200.0}) {
        const int n = 1025;
        IsPlanes in; in.resize(n, n);
        for (auto &v : in.c[3]) v = 65535;
        for (int y = n / 2 - 1; y <= n / 2 + 1; ++y) for (int x = n / 2 - 1; x <= n / 2 + 1; ++x)
            for (int c = 0; c < 3; ++c) in.at(c, x, y) = 65535;
        IsPlanes out; out.resize(n, n);
        Params p; p.pins.push_back({n / 2.0, n / 2.0, R});
        render(in, out, p);
        double s = 0, s2 = 0;
        for (int x = 0; x < n; ++x) { const double v = out.at(2, x, n / 2); s += v; s2 += v * (x + 0.5 - (n / 2 + 0.5)) * (x + 0.5 - (n / 2 + 0.5)); }
        std::printf("Field %5.0f px: measured sigma %.2f (target %.2f)\n", R, std::sqrt(s2 / s), std::sqrt(R / 2 * R / 2 + 1.0 * 1.0 * 9 / 12.0));
    }
    // 2. timings on 24 MP
    const int W = 6000, H = 4000;
    IsPlanes in = photo(W, H);
    IsPlanes out; out.resize(W, H);
    auto run = [&](const char *name, const Params &p) {
        std::printf("%-34s %7.0f ms\n", name, ms([&] { render(in, out, p); }));
    };
    { Params p; p.pins.push_back({3000, 2000, 15}); run("Field 1 pin 15 px", p); }
    { Params p; p.pins.push_back({3000, 2000, 500}); run("Field 1 pin 500 px", p); }
    { Params p; p.pins = {{1000, 1000, 0}, {5000, 1000, 80}, {3000, 3500, 30}}; run("Field 3 pins", p); }
    { Params p; p.irises.push_back({3000, 2000, 1500, 1000, 20, 0.6, 30}); run("Iris 30 px", p); }
    { Params p; p.irises.push_back({3000, 2000, 1500, 1000, 20, 0.6, 30}); p.bokeh = 0.5; p.bokehColor = 0.3; p.noise = 0.05; run("Iris 30 px + bokeh + noise", p); }
    { Params p; p.tilts.push_back({3000, 2000, 0, 400, 600, 15}); run("Tilt-Shift 15 px", p); }
    { Params p; p.spins.push_back({3000, 2000, 1200, 1200, 0, 0.8, 15}); run("Spin 15 deg r1200", p); }
    { Params p; Path a; a.pts = {{500, 2000}, {3000, 1500}, {5500, 2200}}; a.speed = 0.5; a.taper = 0; p.paths.push_back(a); run("Path speed 50%", p); }
    return 0;
}
