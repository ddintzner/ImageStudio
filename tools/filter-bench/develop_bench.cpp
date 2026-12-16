// Raw Develop engine bench (no Qt/Krita).
// Build: g++ -O2 -std=c++17 -pthread -DIS_DEVELOP_STANDALONE -I libs/ui/dialogs
//        tools/filter-bench/develop_bench.cpp libs/ui/dialogs/IsDevelopEngine.cpp -o /tmp/develop_bench
// Input: raw BGRA 16-bit file with an 8-byte header (int32 w, int32 h).
// Usage: develop_bench in.bgra16 out.rgb8 scale [key=value ...]
//   scale < 1 renders a downscaled copy (like the workspace preview).
#include "IsDevelopEngine.h"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace IsDevelop;

int main(int argc, char **argv)
{
    if (argc < 4) { std::fprintf(stderr, "usage\n"); return 1; }
    FILE *f = std::fopen(argv[1], "rb");
    if (!f) return 1;
    int wh[2];
    if (std::fread(wh, 4, 2, f) != 2) return 1;
    const int W = wh[0], H = wh[1];
    std::vector<uint16_t> px(size_t(W) * H * 4);
    if (std::fread(px.data(), 2, px.size(), f) != px.size()) return 1;
    std::fclose(f);
    const double scale = std::atof(argv[3]);

    // scaled copy (nearest; the workspace uses area averaging)
    const int w = std::max(1, int(W * scale)), h = std::max(1, int(H * scale));
    std::vector<uint16_t> sp(size_t(w) * h * 4);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const int sx = std::min(W - 1, int(x / scale)), sy = std::min(H - 1, int(y / scale));
            std::memcpy(&sp[(size_t(y) * w + x) * 4], &px[(size_t(sy) * W + sx) * 4], 8);
        }
    auto view = [](const std::vector<uint16_t> &d, int ww, int hh) {
        SourceView v;
        v.w = ww; v.h = hh;
        for (int c = 0; c < 4; ++c) v.ch[c] = d.data() + c;
        v.pixStep = 4;
        v.rowStride = (long long)ww * 4;
        return v;
    };
    const SourceView full = view(px, W, H), small = view(sp, w, h);

    Settings s(false);
    std::map<std::string, std::string> m;
    for (int i = 4; i < argc; ++i) {
        std::string kv = argv[i];
        const size_t e = kv.find('=');
        if (e != std::string::npos) m[kv.substr(0, e)] = kv.substr(e + 1);
    }
    s = Settings::fromMap(m, false);

    auto t0 = std::chrono::steady_clock::now();
    Analysis a = analyse(full);
    auto t1 = std::chrono::steady_clock::now();
    Prepared p = prepare(s, a);
    auto t2 = std::chrono::steady_clock::now();
    Frame fr{double(W), double(H), scale};
    std::vector<uint8_t> out(size_t(w) * h * 3);
    const SourceView &src = scale < 1 ? small : full;
    auto sink = [&](int y, const float *row, int n) {
        for (int x = 0; x < n; ++x)
            for (int c = 0; c < 3; ++c) out[(size_t(y) * w + x) * 3 + c] = uint8_t(row[x * 4 + c] * 255.f + 0.5f);
    };
    render(src, a, p, fr, 0, 0, w, h, sink);
    auto t3 = std::chrono::steady_clock::now();
    // second render = a slider move
    p = prepare(s, a);
    render(src, a, p, fr, 0, 0, w, h, sink);
    auto t4 = std::chrono::steady_clock::now();
    auto ms = [](auto a2, auto b) { return std::chrono::duration<double, std::milli>(b - a2).count(); };
    std::printf("%dx%d -> %dx%d  analyse %.1f ms  prepare %.2f ms  render %.1f ms  slider move %.1f ms  CA r=%.5f b=%.5f\n",
                W, H, w, h, ms(t0, t1), ms(t1, t2), ms(t2, t3), ms(t3, t4), a.caRed, a.caBlue);
    FILE *o = std::fopen(argv[2], "wb");
    std::fwrite(&w, 4, 1, o); std::fwrite(&h, 4, 1, o);
    std::fwrite(out.data(), 1, out.size(), o);
    std::fclose(o);
    return 0;
}
