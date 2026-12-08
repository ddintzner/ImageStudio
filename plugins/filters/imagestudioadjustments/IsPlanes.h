/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef IS_PLANES_H
#define IS_PLANES_H

#include <QtGlobal>

#include <algorithm>
#include <functional>
#include <thread>
#include <vector>

/// 16-bit RGBA image planes (B, G, R, A order) of an area of a layer.
struct IsPlanes {
    int w = 0;
    int h = 0;
    int ox = 0;   // image position of the top-left pixel
    int oy = 0;
    std::vector<quint16> c[4];
    void resize(int width, int height)
    {
        w = width;
        h = height;
        for (auto &p : c) p.assign(size_t(width) * height, 0);
    }
    inline quint16 &at(int ch, int x, int y) { return c[ch][size_t(y) * w + x]; }
    inline quint16 at(int ch, int x, int y) const { return c[ch][size_t(y) * w + x]; }
};

/// Runs fn(begin, end) over [0, n) on all cores (plain call when n is small).
inline void isParallelFor(int n, const std::function<void(int, int)> &fn, int grain = 8)
{
    if (n <= 0) return;
    int threads = int(std::max(1u, std::thread::hardware_concurrency()));
    threads = std::min(threads, std::max(1, n / std::max(1, grain)));
    if (threads <= 1) {
        fn(0, n);
        return;
    }
    const int step = (n + threads - 1) / threads;
    std::vector<std::thread> pool;
    pool.reserve(size_t(threads));
    for (int t = 1; t < threads; ++t) {
        const int b = t * step;
        const int e = std::min(n, b + step);
        if (b < e) pool.emplace_back(fn, b, e);
    }
    fn(0, std::min(n, step));
    for (std::thread &th : pool) th.join();
}

#endif
