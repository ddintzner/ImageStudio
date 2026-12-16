// Correctness + timing for the PS blur kernels (plugins/filters/imagestudioadjustments/IsBlurKernels.h).
// Build: see build.sh next to this file. Not part of the app build.
#include "IsBlurKernels.h"

#include <chrono>
#include <cstdio>
#include <random>

using namespace IsBlurKernels;

static IsPlanes randomPlanes(int w, int h, unsigned seed, bool smooth)
{
    IsPlanes p; p.resize(w, h);
    std::mt19937 rng(seed);
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        for (int c = 0; c < 3; ++c)
            p.at(c, x, y) = smooth ? quint16(((x * (c + 3) + y * 7) % 256) * 257 + (rng() % 2000)) : quint16(rng());
        p.at(3, x, y) = (x / 37 + y / 23) % 3 == 0 ? 0 : (x / 37 + y / 23) % 3 == 1 ? 65535 : quint16(rng());
    }
    return p;
}

static IsPlanes outFor(const IsPlanes &in, int b)
{
    IsPlanes o; o.resize(in.w - 2 * b, in.h - 2 * b); o.ox = b; o.oy = b; return o;
}

// reference: straight colour = sum(c*a*w)/sum(a*w), alpha = sum(a*w)/sum(w)
static void refConv(const IsPlanes &in, IsPlanes &out, const std::vector<std::pair<int,int>> &taps)
{
    for (int y = 0; y < out.h; ++y) for (int x = 0; x < out.w; ++x) {
        double s[3] = {0,0,0}, sa = 0;
        for (auto t : taps) {
            const int xx = x + out.ox + t.first, yy = y + out.oy + t.second;
            const double a = in.at(3, xx, yy);
            for (int c = 0; c < 3; ++c) s[c] += double(in.at(c, xx, yy)) * a / 65535.0;
            sa += a;
        }
        for (int c = 0; c < 3; ++c) out.at(c, x, y) = sa > 0 ? clamp16(s[c] * 65535.0 / sa) : 0;
        out.at(3, x, y) = clamp16(sa / taps.size());
    }
}

static void compare(const char *name, const IsPlanes &a, const IsPlanes &b, double tolColour)
{
    double maxA = 0, maxC = 0, sumC = 0; long n = 0;
    for (int y = 0; y < a.h; ++y) for (int x = 0; x < a.w; ++x) {
        maxA = std::max(maxA, std::abs(double(a.at(3,x,y)) - b.at(3,x,y)));
        if (a.at(3,x,y) < 2000) continue;   // colour of nearly transparent pixels is noise
        for (int c = 0; c < 3; ++c) { const double d = std::abs(double(a.at(c,x,y)) - b.at(c,x,y)); maxC = std::max(maxC, d); sumC += d; ++n; }
    }
    std::printf("%-28s max alpha diff %6.0f  max colour diff %6.0f  mean %7.2f (of 65535)  %s\n",
                name, maxA, maxC, n ? sumC / n : 0.0, (maxC <= tolColour && maxA <= tolColour) ? "OK" : "CHECK");
}

template <typename F> static double ms(F f) { auto t0 = std::chrono::steady_clock::now(); f(); return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); }

int main()
{
    // --- Box vs brute force
    { const int r = 7; IsPlanes in = randomPlanes(160 + 2*r, 120 + 2*r, 1, false), o = outFor(in, r), ref = outFor(in, r);
      boxBlur(in, o, r);
      std::vector<std::pair<int,int>> taps; for (int dy=-r;dy<=r;++dy) for (int dx=-r;dx<=r;++dx) taps.push_back({dx,dy});
      refConv(in, ref, taps); compare("Box r=7", o, ref, 40); }
    // --- Shape (disc runs at s=1) vs brute force
    { const int r = 6; IsPlanes in = randomPlanes(140 + 2*(r+3), 100 + 2*(r+3), 2, false), o = outFor(in, r+3), ref = outFor(in, r+3);
      std::vector<KernelRun> runs; std::vector<std::pair<int,int>> taps;
      for (int dy=-r;dy<=r;++dy){ int w = int(std::sqrt(double(r*r-dy*dy))); runs.push_back({dy,-w,w}); for(int dx=-w;dx<=w;++dx) taps.push_back({dx,dy}); }
      shapeBlur(in, o, 1, runs); refConv(in, ref, taps); compare("Shape disc r=6 (s=1)", o, ref, 40); }
    // --- Surface: histogram path vs direct formula
    { const int r = 9; IsPlanes in = randomPlanes(150 + 2*r, 110 + 2*r, 3, true), o = outFor(in, r), ref = outFor(in, r);
      for (int i=0;i<(int)in.c[3].size();++i) in.c[3][i] = 65535;
      const double fall = 2.5 * 15; surfaceBlur(in, o, r, r, fall);
      for (int c = 0; c < 3; ++c) for (int y = 0; y < ref.h; ++y) for (int x = 0; x < ref.w; ++x) {
          const double v0 = in.at(c, x + r, y + r) / 257.0; double num = 0, den = 0;
          for (int dy=-r;dy<=r;++dy) for (int dx=-r;dx<=r;++dx){ const double v = in.at(c,x+r+dx,y+r+dy); const double w = 1.0 - std::abs(v/257.0 - v0)/fall; if (w<=0) continue; num+=w*v; den+=w; }
          ref.at(c,x,y) = clamp16(num/den); }
      for (int y=0;y<ref.h;++y) for(int x=0;x<ref.w;++x) ref.at(3,x,y)=65535;
      compare("Surface r=9 t=15 (hist)", o, ref, 400); }
    // --- Average
    { IsPlanes in = randomPlanes(200, 150, 4, false), o = outFor(in, 0);
      average(in, o, nullptr);
      double s[3]={0,0,0}, sw=0; for (int i=0;i<200*150;++i){ sw+=in.c[3][i]; for(int c=0;c<3;++c) s[c]+=double(in.c[c][i])*in.c[3][i]; }
      std::printf("%-28s mean R %.1f vs %.1f  %s\n", "Average", double(o.c[2][0]), s[2]/sw, std::abs(o.c[2][0]-s[2]/sw)<1?"OK":"CHECK"); }
    // --- Radial: Best (3 x 8) vs one pass of 512 samples
    { IsPlanes in = randomPlanes(240, 180, 5, true); for (auto &a : in.c[3]) a = 65535;
      IsPlanes o = outFor(in, 0), ref = outFor(in, 0);
      radialBlur(in, o, 20, false, 2, 120, 90);
      // reference: N=512 single pass by brute force
      const double span = 20 * 0.75 * M_PI / 180.0; const int N = 512;
      for (int y=0;y<ref.h;++y) for(int x=0;x<ref.w;++x){ double acc[4]={0,0,0,0}; for(int j=0;j<N;++j){ const double t=(j-(N-1)*0.5)*span/N; const double vx=x-120, vy=y-90; sampleBilinear(in, 120+vx*std::cos(t)-vy*std::sin(t), 90+vx*std::sin(t)+vy*std::cos(t), acc);} for(int c=0;c<4;++c) ref.at(c,x,y)=clamp16(acc[c]/N); }
      // the passes repeat the image edge at each step, so compare away from it
      IsPlanes oc, rc; oc.resize(160, 100); rc.resize(160, 100);
      for (int y=0;y<100;++y) for(int x=0;x<160;++x) for(int c=0;c<4;++c){ oc.at(c,x,y)=o.at(c,x+40,y+40); rc.at(c,x,y)=ref.at(c,x+40,y+40); }
      compare("Radial spin Best vs 512 (mean)", oc, rc, 1e9); }
    // --- Smart: flat stays flat, hard edge kept
    { IsPlanes in; in.resize(60, 40); for (int y=0;y<40;++y) for(int x=0;x<60;++x){ const quint16 v = x < 30 ? 10000 : 50000; for(int c=0;c<3;++c) in.at(c,x,y)=v; in.at(3,x,y)=65535; }
      IsPlanes o = outFor(in, 5); smartBlur(in, o, 5, 4, 25*257.0, 2, 0);
      std::printf("%-28s left %d right %d (want 10000 / 50000)  %s\n", "Smart edge kept", o.at(0, 10, 10), o.at(0, 30, 10), (o.at(0,10,10)==10000 && o.at(0,30,10)==50000)?"OK":"CHECK"); }

    // --- timing, 6000 x 4000 (24 MP) like a camera photo
    std::printf("\nTiming on 6000 x 4000, %u threads:\n", std::thread::hardware_concurrency());
    const int W = 6000, H = 4000;
    auto big = [&](int b) { return randomPlanes(W + 2*b, H + 2*b, 9, true); };
    { IsPlanes in = big(0), o = outFor(in, 0); std::printf("  Average                     %8.0f ms\n", ms([&]{ average(in, o, nullptr); })); }
    for (int r : {10, 100, 1000}) { IsPlanes in = big(r), o = outFor(in, r); std::printf("  Box r=%-4d                  %8.0f ms\n", r, ms([&]{ boxBlur(in, o, r); })); }
    for (int r : {10, 100, 1000}) { const int s = shapeStep(r), rs = std::max(1, int(std::lround(double(r)/s))); std::vector<KernelRun> runs; for (int dy=-rs;dy<=rs;++dy){ int w=int(std::sqrt(double(rs*rs-dy*dy))); runs.push_back({dy,-w,w}); }
      const int b = r + 2*s + 1; IsPlanes in = big(b), o = outFor(in, b); std::printf("  Shape r=%-4d                %8.0f ms\n", r, ms([&]{ shapeBlur(in, o, s, runs); })); }
    for (int q : {0, 1, 2}) { IsPlanes in = big(0), o = outFor(in, 0); std::printf("  Radial spin 10 q=%d          %8.0f ms\n", q, ms([&]{ radialBlur(in, o, 10, false, q, W/2.0, H/2.0); })); }
    // Smart / Surface run per 512 px tile in the app (one tile per core): time one tile, scale
    const int T = 512; const unsigned cores = std::max(1u, std::thread::hardware_concurrency()); const double tiles = std::ceil(W/double(T))*std::ceil(H/double(T));
    for (int r : {3, 10, 50}) { IsPlanes in = randomPlanes(T + 2*(r+1), T + 2*(r+1), 7, true), o = outFor(in, r+1); const double t = ms([&]{ smartBlur(in, o, r+1, r, 25*257.0, 0, 0); });
      std::printf("  Smart r=%-3d Low (tile %.1f ms) ~%8.0f ms whole photo\n", r, t, t * tiles / cores); }
    for (int r : {5, 20, 100}) { IsPlanes in = randomPlanes(T + 2*r, T + 2*r, 8, true), o = outFor(in, r); const double t = ms([&]{ surfaceBlur(in, o, r, r, 2.5*15); });
      std::printf("  Surface r=%-3d t=15 (tile %.1f ms) ~%8.0f ms whole photo\n", r, t, t * tiles / cores); }
    return 0;
}
