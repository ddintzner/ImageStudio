/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisSmartSelect.h"

#include "KisSelectAndMaskRefiner.h"

#include <QPainter>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <deque>
#include <limits>
#include <random>
#include <vector>

namespace KisSmartSelect {

namespace {

// ---------------------------------------------------------------------------
// Max-flow / min-cut on a sparse graph, after Boykov and Kolmogorov's
// augmenting-path algorithm with two search trees that are reused between
// augmentations ("An Experimental Comparison of Min-Cut/Max-Flow Algorithms
// for Energy Minimization in Vision", PAMI 2004). Written for grids, where
// it is several times faster than push-relabel.
// ---------------------------------------------------------------------------
class MaxFlow
{
public:
    explicit MaxFlow(int nodeCount, int edgeHint = 0)
        : m_nodes(size_t(nodeCount))
    {
        m_arcs.reserve(size_t(edgeHint) * 2);
    }

    /// capacity from the source (selected) and to the sink (not selected)
    void addTWeights(int i, float toSource, float toSink)
    {
        Node &n = m_nodes[size_t(i)];
        float delta = n.tr;
        if (delta > 0) toSource += delta; else toSink -= delta;
        m_flow += std::min(toSource, toSink);
        n.tr = toSource - toSink;
    }

    void addEdge(int i, int j, float cap, float revCap)
    {
        const int a = int(m_arcs.size());
        m_arcs.push_back({j, m_nodes[size_t(i)].first, cap});
        m_nodes[size_t(i)].first = a;
        m_arcs.push_back({i, m_nodes[size_t(j)].first, revCap});
        m_nodes[size_t(j)].first = a + 1;
    }

    double maxflow()
    {
        init();
        int current = -1;
        while (true) {
            int i = current;
            if (i >= 0) {
                m_nodes[size_t(i)].active = false;   // re-added below if still useful
                if (m_nodes[size_t(i)].parent == NONE) i = -1;
            }
            if (i < 0) {
                i = nextActive();
                if (i < 0) break;
            }

            // grow the tree of i until it touches the other tree
            int found = -1;
            Node &ni = m_nodes[size_t(i)];
            if (!ni.sink) {
                for (int a = ni.first; a >= 0; a = m_arcs[size_t(a)].next) {
                    if (m_arcs[size_t(a)].cap <= 0) continue;
                    const int j = m_arcs[size_t(a)].head;
                    Node &nj = m_nodes[size_t(j)];
                    if (nj.parent == NONE) {
                        nj.sink = false;
                        nj.parent = a ^ 1;
                        nj.ts = ni.ts;
                        nj.dist = ni.dist + 1;
                        setActive(j);
                    } else if (nj.sink) {
                        found = a;
                        break;
                    } else if (nj.ts <= ni.ts && nj.dist > ni.dist) {
                        nj.parent = a ^ 1;
                        nj.ts = ni.ts;
                        nj.dist = ni.dist + 1;
                    }
                }
            } else {
                for (int a = ni.first; a >= 0; a = m_arcs[size_t(a)].next) {
                    if (m_arcs[size_t(a ^ 1)].cap <= 0) continue;
                    const int j = m_arcs[size_t(a)].head;
                    Node &nj = m_nodes[size_t(j)];
                    if (nj.parent == NONE) {
                        nj.sink = true;
                        nj.parent = a ^ 1;
                        nj.ts = ni.ts;
                        nj.dist = ni.dist + 1;
                        setActive(j);
                    } else if (!nj.sink) {
                        found = a ^ 1;
                        break;
                    } else if (nj.ts <= ni.ts && nj.dist > ni.dist) {
                        nj.parent = a ^ 1;
                        nj.ts = ni.ts;
                        nj.dist = ni.dist + 1;
                    }
                }
            }

            m_time++;
            if (found >= 0) {
                setActive(i);    // i may still have unexplored neighbours
                current = i;
                augment(found);
                while (!m_orphans.empty()) {
                    const int o = m_orphans.front();
                    m_orphans.pop_front();
                    if (m_nodes[size_t(o)].sink) processSinkOrphan(o); else processSourceOrphan(o);
                }
            } else {
                current = -1;
            }
        }
        return m_flow;
    }

    /// true when the node ends on the source (selected) side of the cut
    bool isSource(int i) const
    {
        const Node &n = m_nodes[size_t(i)];
        return n.parent != NONE && !n.sink;
    }

private:
    static constexpr int NONE = -1;
    static constexpr int TERMINAL = -2;
    static constexpr int ORPHAN = -3;
    static constexpr int INFINITE_D = 1000000000;

    struct Node {
        int first {-1};
        int parent {NONE};
        int ts {0};
        int dist {0};
        float tr {0};
        bool sink {false};
        bool active {false};
    };
    struct Arc {
        int head;
        int next;
        float cap;
    };

    void init()
    {
        m_time = 0;
        m_queue.clear();
        m_orphans.clear();
        for (int i = 0; i < int(m_nodes.size()); ++i) {
            Node &n = m_nodes[size_t(i)];
            n.active = false;
            n.ts = 0;
            if (n.tr > 0) {
                n.sink = false;
                n.parent = TERMINAL;
                n.dist = 1;
                setActive(i);
            } else if (n.tr < 0) {
                n.sink = true;
                n.parent = TERMINAL;
                n.dist = 1;
                setActive(i);
            } else {
                n.parent = NONE;
            }
        }
    }

    void setActive(int i)
    {
        Node &n = m_nodes[size_t(i)];
        if (!n.active) {
            n.active = true;
            m_queue.push_back(i);
        }
    }

    int nextActive()
    {
        while (!m_queue.empty()) {
            const int i = m_queue.front();
            m_queue.pop_front();
            Node &n = m_nodes[size_t(i)];
            if (!n.active) continue;
            n.active = false;
            if (n.parent != NONE) return i;
        }
        return -1;
    }

    void augment(int middle)
    {
        // bottleneck
        float b = m_arcs[size_t(middle)].cap;
        int i = m_arcs[size_t(middle ^ 1)].head;          // source side
        while (true) {
            const int a = m_nodes[size_t(i)].parent;
            if (a == TERMINAL) break;
            b = std::min(b, m_arcs[size_t(a ^ 1)].cap);
            i = m_arcs[size_t(a)].head;
        }
        b = std::min(b, m_nodes[size_t(i)].tr);
        i = m_arcs[size_t(middle)].head;                  // sink side
        while (true) {
            const int a = m_nodes[size_t(i)].parent;
            if (a == TERMINAL) break;
            b = std::min(b, m_arcs[size_t(a)].cap);
            i = m_arcs[size_t(a)].head;
        }
        b = std::min(b, -m_nodes[size_t(i)].tr);

        // push
        m_arcs[size_t(middle ^ 1)].cap += b;
        m_arcs[size_t(middle)].cap -= b;
        i = m_arcs[size_t(middle ^ 1)].head;
        while (true) {
            const int a = m_nodes[size_t(i)].parent;
            if (a == TERMINAL) break;
            m_arcs[size_t(a)].cap += b;
            m_arcs[size_t(a ^ 1)].cap -= b;
            if (m_arcs[size_t(a ^ 1)].cap <= 0) {
                m_arcs[size_t(a ^ 1)].cap = 0;
                setOrphanFront(i);
            }
            i = m_arcs[size_t(a)].head;
        }
        m_nodes[size_t(i)].tr -= b;
        if (m_nodes[size_t(i)].tr <= 0) {
            m_nodes[size_t(i)].tr = 0;
            setOrphanFront(i);
        }
        i = m_arcs[size_t(middle)].head;
        while (true) {
            const int a = m_nodes[size_t(i)].parent;
            if (a == TERMINAL) break;
            m_arcs[size_t(a ^ 1)].cap += b;
            m_arcs[size_t(a)].cap -= b;
            if (m_arcs[size_t(a)].cap <= 0) {
                m_arcs[size_t(a)].cap = 0;
                setOrphanFront(i);
            }
            i = m_arcs[size_t(a)].head;
        }
        m_nodes[size_t(i)].tr += b;
        if (m_nodes[size_t(i)].tr >= 0) {
            m_nodes[size_t(i)].tr = 0;
            setOrphanFront(i);
        }
        m_flow += b;
    }

    void setOrphanFront(int i)
    {
        m_nodes[size_t(i)].parent = ORPHAN;
        m_orphans.push_front(i);
    }

    void setOrphanRear(int i)
    {
        m_nodes[size_t(i)].parent = ORPHAN;
        m_orphans.push_back(i);
    }

    // distance from j to its terminal through valid parents, or INFINITE_D
    int originDistance(int j)
    {
        int d = 0;
        int k = j;
        while (true) {
            Node &nk = m_nodes[size_t(k)];
            if (nk.ts == m_time) {
                d += nk.dist;
                break;
            }
            const int a = nk.parent;
            d++;
            if (a == TERMINAL) {
                nk.ts = m_time;
                nk.dist = 1;
                break;
            }
            if (a == ORPHAN || a == NONE) return INFINITE_D;
            k = m_arcs[size_t(a)].head;
        }
        // mark the path so later searches stop early
        k = j;
        int dd = d;
        while (m_nodes[size_t(k)].ts != m_time) {
            Node &nk = m_nodes[size_t(k)];
            nk.ts = m_time;
            nk.dist = dd--;
            k = m_arcs[size_t(nk.parent)].head;
        }
        return d;
    }

    void processSourceOrphan(int i) { processOrphan(i, false); }
    void processSinkOrphan(int i) { processOrphan(i, true); }

    void processOrphan(int i, bool sinkTree)
    {
        int bestArc = -1;
        int bestD = INFINITE_D;
        for (int a = m_nodes[size_t(i)].first; a >= 0; a = m_arcs[size_t(a)].next) {
            const float c = sinkTree ? m_arcs[size_t(a)].cap : m_arcs[size_t(a ^ 1)].cap;
            if (c <= 0) continue;
            const int j = m_arcs[size_t(a)].head;
            const Node &nj = m_nodes[size_t(j)];
            if (nj.parent == NONE || nj.sink != sinkTree) continue;
            const int d = originDistance(j);
            if (d < bestD) {
                bestD = d;
                bestArc = a;
            }
        }

        Node &ni = m_nodes[size_t(i)];
        if (bestArc >= 0) {
            ni.parent = bestArc;
            ni.ts = m_time;
            ni.dist = bestD + 1;
            return;
        }

        // no valid parent: i becomes free, its children become orphans
        ni.parent = NONE;
        for (int a = ni.first; a >= 0; a = m_arcs[size_t(a)].next) {
            const int j = m_arcs[size_t(a)].head;
            Node &nj = m_nodes[size_t(j)];
            if (nj.parent == NONE || nj.sink != sinkTree) continue;
            const float c = sinkTree ? m_arcs[size_t(a)].cap : m_arcs[size_t(a ^ 1)].cap;
            if (c > 0) setActive(j);
            const int pa = nj.parent;
            if (pa != TERMINAL && pa != ORPHAN && m_arcs[size_t(pa)].head == i) {
                setOrphanRear(j);
            }
        }
    }

    std::vector<Node> m_nodes;
    std::vector<Arc> m_arcs;
    std::deque<int> m_queue;
    std::deque<int> m_orphans;
    double m_flow {0};
    int m_time {0};
};

// ---------------------------------------------------------------------------
// Gaussian mixture colour model (5 full-covariance components in RGB)
// ---------------------------------------------------------------------------
struct Rgb {
    float c[3];
};

class Gmm
{
public:
    static constexpr int K = 5;

    bool isEmpty() const { return m_empty; }

    /// k-means initialisation followed by one learning pass
    void fit(const std::vector<Rgb> &samples, quint32 seed = 7)
    {
        m_empty = samples.empty();
        if (m_empty) return;
        std::mt19937 rng(seed);
        std::vector<Rgb> sub;
        const size_t maxSamples = 6000;
        if (samples.size() > maxSamples) {
            sub.reserve(maxSamples);
            std::uniform_int_distribution<size_t> pick(0, samples.size() - 1);
            for (size_t i = 0; i < maxSamples; ++i) sub.push_back(samples[pick(rng)]);
        } else {
            sub = samples;
        }

        // k-means++ seeding
        float centers[K][3];
        {
            std::uniform_int_distribution<size_t> pick(0, sub.size() - 1);
            const Rgb &first = sub[pick(rng)];
            std::copy(first.c, first.c + 3, centers[0]);
            std::vector<float> d2(sub.size());
            for (int k = 1; k < K; ++k) {
                double total = 0;
                for (size_t i = 0; i < sub.size(); ++i) {
                    float best = std::numeric_limits<float>::max();
                    for (int m = 0; m < k; ++m) best = std::min(best, dist2(sub[i].c, centers[m]));
                    d2[i] = best;
                    total += best;
                }
                size_t chosen = 0;
                if (total > 0) {
                    std::uniform_real_distribution<double> u(0, total);
                    double r = u(rng);
                    for (; chosen + 1 < sub.size(); ++chosen) {
                        r -= d2[chosen];
                        if (r <= 0) break;
                    }
                } else {
                    chosen = pick(rng);
                }
                std::copy(sub[chosen].c, sub[chosen].c + 3, centers[k]);
            }
        }
        std::vector<int> label(sub.size(), 0);
        for (int iter = 0; iter < 8; ++iter) {
            double sum[K][3] = {};
            int count[K] = {};
            for (size_t i = 0; i < sub.size(); ++i) {
                int best = 0;
                float bestD = std::numeric_limits<float>::max();
                for (int k = 0; k < K; ++k) {
                    const float d = dist2(sub[i].c, centers[k]);
                    if (d < bestD) { bestD = d; best = k; }
                }
                label[i] = best;
                count[best]++;
                for (int c = 0; c < 3; ++c) sum[best][c] += sub[i].c[c];
            }
            for (int k = 0; k < K; ++k) {
                if (!count[k]) continue;
                for (int c = 0; c < 3; ++c) centers[k][c] = float(sum[k][c] / count[k]);
            }
        }
        learn(sub, label);
    }

    /// one EM-style refit: assign every sample to its likeliest component, relearn
    void refit(const std::vector<Rgb> &samples)
    {
        m_empty = samples.empty();
        if (m_empty) return;
        std::vector<int> label(samples.size());
        for (size_t i = 0; i < samples.size(); ++i) label[i] = likeliestComponent(samples[i].c);
        learn(samples, label);
    }

    /// -log p(colour), clamped. Cached on a 6-bit-per-channel grid
    /// (the variance floor makes the model smooth at that step).
    float cost(const float c[3]) const
    {
        if (m_empty) return 0;
        const int r = qBound(0, int(c[0]) >> 2, 63), g = qBound(0, int(c[1]) >> 2, 63),
                  b = qBound(0, int(c[2]) >> 2, 63);
        const int key = (r << 12) | (g << 6) | b;
        if (m_cache.empty()) m_cache.assign(size_t(1) << 18, -1.0f);
        float &v = m_cache[size_t(key)];
        if (v < 0) {
            const float q[3] = {r * 4.0f + 1.5f, g * 4.0f + 1.5f, b * 4.0f + 1.5f};
            v = exactCost(q);
        }
        return v;
    }

    float exactCost(const float c[3]) const
    {
        // log-sum-exp over the components
        double terms[K];
        double best = -std::numeric_limits<double>::max();
        for (int k = 0; k < K; ++k) {
            terms[k] = m_w[k] > 0 ? m_logw[k] - 0.5 * mahalanobis2(k, c) : -std::numeric_limits<double>::max();
            best = std::max(best, terms[k]);
        }
        double sum = 0;
        for (int k = 0; k < K; ++k) {
            const double t = terms[k] - best;
            if (t > -30) sum += std::exp(t);
        }
        return float(qBound(0.0, -(best + std::log(sum)), 60.0));
    }

    /// smallest squared Mahalanobis distance to any component
    float nearest2(const float c[3]) const
    {
        double best = std::numeric_limits<double>::max();
        for (int k = 0; k < K; ++k) {
            if (m_w[k] <= 0) continue;
            best = std::min(best, mahalanobis2(k, c));
        }
        return float(best);
    }

private:
    static float dist2(const float *a, const float *b)
    {
        const float d0 = a[0] - b[0], d1 = a[1] - b[1], d2 = a[2] - b[2];
        return d0 * d0 + d1 * d1 + d2 * d2;
    }

    double mahalanobis2(int k, const float c[3]) const
    {
        const double d0 = c[0] - m_mean[k][0], d1 = c[1] - m_mean[k][1], d2 = c[2] - m_mean[k][2];
        const double *v = m_inv[k];
        return d0 * (d0 * v[0] + d1 * v[3] + d2 * v[6])
             + d1 * (d0 * v[1] + d1 * v[4] + d2 * v[7])
             + d2 * (d0 * v[2] + d1 * v[5] + d2 * v[8]);
    }

    int likeliestComponent(const float c[3]) const
    {
        int best = 0;
        double bestP = -1;
        for (int k = 0; k < K; ++k) {
            if (m_w[k] <= 0) continue;
            const double p = m_w[k] * m_norm[k] * std::exp(-0.5 * mahalanobis2(k, c));
            if (p > bestP) { bestP = p; best = k; }
        }
        return best;
    }

    void learn(const std::vector<Rgb> &samples, const std::vector<int> &label)
    {
        double sum[K][3] = {};
        double prod[K][9] = {};
        int count[K] = {};
        for (size_t i = 0; i < samples.size(); ++i) {
            const int k = label[i];
            const float *c = samples[i].c;
            count[k]++;
            for (int a = 0; a < 3; ++a) {
                sum[k][a] += c[a];
                for (int b = 0; b < 3; ++b) prod[k][a * 3 + b] += double(c[a]) * c[b];
            }
        }
        const double total = double(samples.size());
        for (int k = 0; k < K; ++k) {
            m_w[k] = count[k] / total;
            if (!count[k]) continue;
            double cov[9];
            for (int a = 0; a < 3; ++a) m_mean[k][a] = sum[k][a] / count[k];
            for (int a = 0; a < 3; ++a) {
                for (int b = 0; b < 3; ++b) {
                    cov[a * 3 + b] = prod[k][a * 3 + b] / count[k] - m_mean[k][a] * m_mean[k][b];
                }
            }
            // a floor on the variance keeps flat colours (graphics, noise-free
            // renders) from becoming infinitely confident
            for (int a = 0; a < 3; ++a) cov[a * 4] += VarianceFloor;
            const double det = cov[0] * (cov[4] * cov[8] - cov[5] * cov[7])
                             - cov[1] * (cov[3] * cov[8] - cov[5] * cov[6])
                             + cov[2] * (cov[3] * cov[7] - cov[4] * cov[6]);
            const double inv = 1.0 / std::max(det, 1e-12);
            double *v = m_inv[k];
            v[0] = (cov[4] * cov[8] - cov[5] * cov[7]) * inv;
            v[1] = -(cov[1] * cov[8] - cov[2] * cov[7]) * inv;
            v[2] = (cov[1] * cov[5] - cov[2] * cov[4]) * inv;
            v[3] = -(cov[3] * cov[8] - cov[5] * cov[6]) * inv;
            v[4] = (cov[0] * cov[8] - cov[2] * cov[6]) * inv;
            v[5] = -(cov[0] * cov[5] - cov[2] * cov[3]) * inv;
            v[6] = (cov[3] * cov[7] - cov[4] * cov[6]) * inv;
            v[7] = -(cov[0] * cov[7] - cov[1] * cov[6]) * inv;
            v[8] = (cov[0] * cov[4] - cov[1] * cov[3]) * inv;
            m_norm[k] = 1.0 / std::sqrt(std::max(det, 1e-12));
            m_logw[k] = std::log(m_w[k] * m_norm[k]);
        }
        m_cache.clear();
    }

    static constexpr double VarianceFloor = 16.0;   // (4 levels of 255)^2

    bool m_empty {true};
    double m_w[K] {};
    double m_mean[K][3] {};
    double m_inv[K][9] {};
    double m_norm[K] {};
    double m_logw[K] {};
    mutable std::vector<float> m_cache;
};

// ---------------------------------------------------------------------------
// Helpers on working-size images
// ---------------------------------------------------------------------------
enum Hard : quint8 { Free = 0, HardFg = 1, HardBg = 2 };

constexpr float Infinite = 1e7f;

struct Work {
    int w {0}, h {0};
    std::vector<Rgb> px;
};

Work toWork(const QImage &image)
{
    const QImage img = image.format() == QImage::Format_ARGB32 || image.format() == QImage::Format_RGB32
        ? image : image.convertToFormat(QImage::Format_ARGB32);
    Work w;
    w.w = img.width();
    w.h = img.height();
    w.px.resize(size_t(w.w) * w.h);
    const bool alpha = img.hasAlphaChannel();
    for (int y = 0; y < w.h; ++y) {
        const QRgb *s = reinterpret_cast<const QRgb *>(img.constScanLine(y));
        Rgb *d = w.px.data() + size_t(y) * w.w;
        for (int x = 0; x < w.w; ++x) {
            // transparent pixels read as a neutral grey so empty areas form one region
            const float a = alpha ? qAlpha(s[x]) / 255.0f : 1.0f;
            d[x].c[0] = qRed(s[x]) * a + 128.0f * (1 - a);
            d[x].c[1] = qGreen(s[x]) * a + 128.0f * (1 - a);
            d[x].c[2] = qBlue(s[x]) * a + 128.0f * (1 - a);
        }
    }
    return w;
}

inline float diff2(const Rgb &a, const Rgb &b)
{
    const float d0 = a.c[0] - b.c[0], d1 = a.c[1] - b.c[1], d2 = a.c[2] - b.c[2];
    return d0 * d0 + d1 * d1 + d2 * d2;
}

/**
 * Solves the cut. @p hard marks forced pixels; Free pixels follow the
 * colour models. Returns 1 for selected (source side) per pixel.
 */
std::vector<quint8> cut(const Work &work, const std::vector<quint8> &hard,
                        const Gmm &fg, const Gmm &bg, float gamma = 50.0f)
{
    const int w = work.w, h = work.h;
    const size_t n = size_t(w) * h;

    // beta from the mean colour difference of neighbours
    double sum = 0;
    size_t count = 0;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const Rgb &p = work.px[size_t(y) * w + x];
            if (x + 1 < w) { sum += diff2(p, work.px[size_t(y) * w + x + 1]); count++; }
            if (y + 1 < h) { sum += diff2(p, work.px[size_t(y + 1) * w + x]); count++; }
            if (x + 1 < w && y + 1 < h) { sum += diff2(p, work.px[size_t(y + 1) * w + x + 1]); count++; }
            if (x > 0 && y + 1 < h) { sum += diff2(p, work.px[size_t(y + 1) * w + x - 1]); count++; }
        }
    }
    const float beta = sum > 0 ? float(count / (2.0 * sum)) : 0.0f;
    const float diag = gamma / std::sqrt(2.0f);

    MaxFlow graph(int(n), int(n) * 4);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const int i = y * w + x;
            const Rgb &p = work.px[size_t(i)];
            if (hard[size_t(i)] == HardFg) {
                graph.addTWeights(i, Infinite, 0);
            } else if (hard[size_t(i)] == HardBg) {
                graph.addTWeights(i, 0, Infinite);
            } else {
                // cost of each label: from source = cost of NOT selecting it
                graph.addTWeights(i, bg.cost(p.c), fg.cost(p.c));
            }
            auto link = [&](int j, float weight) {
                // exp() of a large negative number lands in denormals,
                // which are very slow to compute with: cut them to zero
                const float e = beta * diff2(p, work.px[size_t(j)]);
                const float c = e < 20.0f ? weight * std::exp(-e) : 0.0f;
                graph.addEdge(i, j, c, c);
            };
            if (x + 1 < w) link(i + 1, gamma);
            if (y + 1 < h) link(i + w, gamma);
            if (x + 1 < w && y + 1 < h) link(i + w + 1, diag);
            if (x > 0 && y + 1 < h) link(i + w - 1, diag);
        }
    }
    graph.maxflow();

    std::vector<quint8> out(n);
    for (size_t i = 0; i < n; ++i) out[i] = graph.isSource(int(i)) ? 1 : 0;
    return out;
}

/// keeps only the selected pixels 4-connected to a pixel where @p seed is set
void keepConnected(std::vector<quint8> &label, const std::vector<quint8> &seed, int w, int h)
{
    std::vector<quint8> keep(label.size(), 0);
    std::vector<int> stack;
    for (size_t i = 0; i < label.size(); ++i) {
        if (label[i] && seed[i] && !keep[i]) {
            keep[i] = 1;
            stack.push_back(int(i));
            while (!stack.empty()) {
                const int p = stack.back();
                stack.pop_back();
                const int x = p % w, y = p / w;
                const int nb[4] = {x > 0 ? p - 1 : -1, x + 1 < w ? p + 1 : -1,
                                   y > 0 ? p - w : -1, y + 1 < h ? p + w : -1};
                for (int q : nb) {
                    if (q >= 0 && label[size_t(q)] && !keep[size_t(q)]) {
                        keep[size_t(q)] = 1;
                        stack.push_back(q);
                    }
                }
            }
        }
    }
    label.swap(keep);
}

/// connected components of selected pixels; returns component id per pixel (-1 none) and sizes
std::vector<int> components(const std::vector<quint8> &label, int w, int h, std::vector<int> &sizes, quint8 value = 1)
{
    std::vector<int> comp(label.size(), -1);
    std::vector<int> stack;
    sizes.clear();
    for (size_t i = 0; i < label.size(); ++i) {
        if (label[i] != value || comp[i] >= 0) continue;
        const int id = int(sizes.size());
        int size = 0;
        comp[i] = id;
        stack.push_back(int(i));
        while (!stack.empty()) {
            const int p = stack.back();
            stack.pop_back();
            size++;
            const int x = p % w, y = p / w;
            const int nb[4] = {x > 0 ? p - 1 : -1, x + 1 < w ? p + 1 : -1,
                               y > 0 ? p - w : -1, y + 1 < h ? p + w : -1};
            for (int q : nb) {
                if (q >= 0 && label[size_t(q)] == value && comp[size_t(q)] < 0) {
                    comp[size_t(q)] = id;
                    stack.push_back(q);
                }
            }
        }
        sizes.push_back(size);
    }
    return comp;
}

/// fills holes (unselected areas not touching the border) smaller than @p maxHole
void fillSmallHoles(std::vector<quint8> &label, int w, int h, int maxHole)
{
    std::vector<int> sizes;
    std::vector<int> comp = components(label, w, h, sizes, 0);
    std::vector<quint8> touches(sizes.size(), 0);
    for (int x = 0; x < w; ++x) {
        if (comp[size_t(x)] >= 0) touches[size_t(comp[size_t(x)])] = 1;
        const size_t b = size_t(h - 1) * w + x;
        if (comp[b] >= 0) touches[size_t(comp[b])] = 1;
    }
    for (int y = 0; y < h; ++y) {
        const size_t l = size_t(y) * w, r = size_t(y) * w + w - 1;
        if (comp[l] >= 0) touches[size_t(comp[l])] = 1;
        if (comp[r] >= 0) touches[size_t(comp[r])] = 1;
    }
    for (size_t i = 0; i < label.size(); ++i) {
        const int c = comp[i];
        if (c >= 0 && !touches[size_t(c)] && sizes[size_t(c)] <= maxHole) label[i] = 1;
    }
}

QImage labelToMask(const std::vector<quint8> &label, int w, int h)
{
    QImage m(w, h, QImage::Format_Grayscale8);
    for (int y = 0; y < h; ++y) {
        uchar *d = m.scanLine(y);
        const quint8 *s = label.data() + size_t(y) * w;
        for (int x = 0; x < w; ++x) d[x] = s[x] ? 255 : 0;
    }
    return m;
}

QImage scaledMask(const QImage &mask, const QSize &size)
{
    if (mask.size() == size) return mask;
    return mask.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
        .convertToFormat(QImage::Format_Grayscale8);
}

/// a working-scale mask snapped to the full-size edges
QImage upscaleToEdges(const QImage &mask, const QImage &fullGuide, qreal scale)
{
    QImage up = scaledMask(mask, fullGuide.size());
    if (scale >= 0.999) return up;
    KisSelectAndMaskRefiner::Params p;
    p.radius = qMax<qreal>(2.0, 1.5 / scale);
    p.contrast = 40;
    return KisSelectAndMaskRefiner::refine(fullGuide, up, QImage(), p);
}

QImage threshold(const QImage &mask)
{
    QImage out = mask.convertToFormat(QImage::Format_Grayscale8);
    for (int y = 0; y < out.height(); ++y) {
        uchar *d = out.scanLine(y);
        for (int x = 0; x < out.width(); ++x) d[x] = d[x] >= 128 ? 255 : 0;
    }
    return out;
}

} // namespace

// ---------------------------------------------------------------------------
// Quick Selection
// ---------------------------------------------------------------------------
struct QuickSelectSession::Private {
    QSize imageSize;
    ReadPixels pixels;
    ReadMask mask;
    bool subtract {false};

    struct Dab {
        QPointF c;
        qreal r;
    };
    QVector<Dab> dabs;
    QRectF dabBounds;

    // a small copy of the whole image for the "everything else" colour model
    bool overviewReady {false};
    Work overview;
    qreal overviewScale {1};
    QImage overviewMask;

    QImage lastResult;
    QRect lastRect;
    qreal margin {0};

    void prepareOverview()
    {
        if (overviewReady) return;
        overviewReady = true;
        const int maxSide = 360;
        overviewScale = qMin<qreal>(1.0, qreal(maxSide) / qMax(imageSize.width(), imageSize.height()));
        const QSize size(qMax(1, qRound(imageSize.width() * overviewScale)),
                         qMax(1, qRound(imageSize.height() * overviewScale)));
        overview = toWork(pixels(QRect(QPoint(), imageSize), size));
        const QImage full = mask ? mask(QRect(QPoint(), imageSize)) : QImage();
        overviewMask = full.isNull() ? QImage() : scaledMask(full, size);
    }
};

QuickSelectSession::QuickSelectSession(const QSize &imageSize, ReadPixels pixels, ReadMask mask, bool subtract)
    : d(new Private)
{
    d->imageSize = imageSize;
    d->pixels = std::move(pixels);
    d->mask = std::move(mask);
    d->subtract = subtract;
}

QuickSelectSession::~QuickSelectSession()
{
}

void QuickSelectSession::addDab(const QPointF &center, qreal radius)
{
    radius = qMax<qreal>(0.5, radius);
    d->dabs.append({center, radius});
    d->dabBounds |= QRectF(center.x() - radius, center.y() - radius, 2 * radius, 2 * radius);
}

bool QuickSelectSession::hasDabs() const
{
    return !d->dabs.isEmpty();
}

QImage QuickSelectSession::result(QRect *rect) const
{
    if (rect) *rect = d->lastRect;
    return d->lastResult;
}

QImage QuickSelectSession::update(bool preview, QRect *rect)
{
    if (d->dabs.isEmpty()) {
        if (rect) *rect = QRect();
        return QImage();
    }
    d->prepareOverview();

    const QRect imageRect(QPoint(), d->imageSize);
    const QRect dabRect = d->dabBounds.toAlignedRect().intersected(imageRect);
    if (dabRect.isEmpty()) {
        if (rect) *rect = QRect();
        return QImage();
    }

    qreal maxRadius = 0;
    for (const Private::Dab &dab : d->dabs) maxRadius = qMax(maxRadius, dab.r);

    // ---- colour models -------------------------------------------------
    // The brushed pixels describe what to add (or remove). Everything else
    // comes from the overview, minus colours the brush already covers, so
    // a stroke in a sky spreads across the sky up to its edges.
    const Work &ov = d->overview;
    const qreal os = d->overviewScale;
    QImage brushOv(ov.w, ov.h, QImage::Format_Grayscale8);
    brushOv.fill(0);
    QImage nearOv(ov.w, ov.h, QImage::Format_Grayscale8);
    nearOv.fill(0);
    {
        QPainter p(&brushOv);
        p.setRenderHint(QPainter::Antialiasing, false);
        p.setPen(Qt::NoPen);
        p.setBrush(Qt::white);
        QPainter q(&nearOv);
        q.setPen(Qt::NoPen);
        q.setBrush(Qt::white);
        for (const Private::Dab &dab : d->dabs) {
            const qreal r = qMax<qreal>(0.7, dab.r * os);
            p.drawEllipse(dab.c * os, r, r);
            q.drawEllipse(dab.c * os, r * 2 + 2, r * 2 + 2);
        }
    }

    std::vector<Rgb> fgSamples;
    std::vector<Rgb> bgSamples;
    for (int y = 0; y < ov.h; ++y) {
        const uchar *b = brushOv.constScanLine(y);
        const uchar *nr = nearOv.constScanLine(y);
        const uchar *m = d->overviewMask.isNull() ? nullptr : d->overviewMask.constScanLine(y);
        for (int x = 0; x < ov.w; ++x) {
            const Rgb &c = ov.px[size_t(y) * ov.w + x];
            const bool selected = m && m[x] >= 128;
            if (b[x]) {
                fgSamples.push_back(c);
            } else if (!nr[x] && (d->subtract ? selected : !selected)) {
                bgSamples.push_back(c);
            }
        }
    }

    // the brushed pixels at full size are better than the overview's when
    // the brush is small: read them directly
    {
        const QImage dabPixels = d->pixels(dabRect, dabRect.size());
        const Work dw = toWork(dabPixels);
        QImage dm(dabRect.size(), QImage::Format_Grayscale8);
        dm.fill(0);
        QPainter p(&dm);
        p.setPen(Qt::NoPen);
        p.setBrush(Qt::white);
        for (const Private::Dab &dab : d->dabs) p.drawEllipse(dab.c - dabRect.topLeft(), dab.r, dab.r);
        p.end();
        const int step = qMax(1, int(std::sqrt(qreal(dabRect.width()) * dabRect.height() / 4000.0)));
        for (int y = 0; y < dw.h; y += step) {
            const uchar *s = dm.constScanLine(y);
            for (int x = 0; x < dw.w; x += step) {
                if (s[x]) fgSamples.push_back(dw.px[size_t(y) * dw.w + x]);
            }
        }
    }

    Gmm fg;
    fg.fit(fgSamples, 11);
    {
        // drop background samples the brush colours already explain
        std::vector<Rgb> kept;
        kept.reserve(bgSamples.size());
        for (const Rgb &c : bgSamples) {
            if (fg.nearest2(c.c) > 6.0f) kept.push_back(c);
        }
        if (kept.size() >= 50) bgSamples.swap(kept);
    }
    Gmm bg;
    bg.fit(bgSamples, 13);

    // ---- cut in a window around the stroke, grown while the result
    //      reaches the window's edge ----------------------------------------
    const qreal budget = preview ? 50000.0 : 250000.0;
    const int rounds = preview ? 2 : 5;
    // start from the window the last update needed, so a long drag
    // does not grow it again from the stroke each time
    qreal margin = qMax<qreal>(d->margin, qMax<qreal>(3 * maxRadius, 48));

    QRect roi;
    qreal scale = 1;
    std::vector<quint8> label;
    QImage roiExisting;
    int ww = 0, wh = 0;

    for (int round = 0; round < rounds; ++round) {
        const int m = qCeil(margin);
        roi = dabRect.adjusted(-m, -m, m, m).intersected(imageRect);
        scale = qMin<qreal>(1.0, std::sqrt(budget / (qreal(roi.width()) * roi.height())));
        ww = qMax(1, qRound(roi.width() * scale));
        wh = qMax(1, qRound(roi.height() * scale));
        const qreal sx = qreal(ww) / roi.width();
        const qreal sy = qreal(wh) / roi.height();

        const Work work = toWork(d->pixels(roi, QSize(ww, wh)));
        roiExisting = d->mask ? d->mask(roi) : QImage();
        const QImage existingSmall = roiExisting.isNull() ? QImage() : threshold(scaledMask(roiExisting, QSize(ww, wh)));

        QImage seed(ww, wh, QImage::Format_Grayscale8);
        seed.fill(0);
        {
            QPainter p(&seed);
            p.setPen(Qt::NoPen);
            p.setBrush(Qt::white);
            p.scale(sx, sy);
            p.translate(-roi.topLeft());
            for (const Private::Dab &dab : d->dabs) {
                const qreal r = qMax<qreal>(dab.r, 0.75 / qMin(sx, sy));
                p.drawEllipse(dab.c, r, r);
            }
        }

        std::vector<quint8> hard(size_t(ww) * wh, Free);
        std::vector<quint8> seedFlags(hard.size(), 0);
        for (int y = 0; y < wh; ++y) {
            const uchar *s = seed.constScanLine(y);
            const uchar *e = existingSmall.isNull() ? nullptr : existingSmall.constScanLine(y);
            for (int x = 0; x < ww; ++x) {
                const size_t i = size_t(y) * ww + x;
                const bool brushed = s[x];
                const bool selected = e && e[x];
                // Subtract: "foreground" is the part to take away; pixels
                // that are not selected cost nothing to take away
                const bool forced = brushed || (d->subtract ? !selected : selected);
                if (forced) hard[i] = HardFg;
                if (brushed || (!d->subtract && selected)) seedFlags[i] = 1;
                if (d->subtract && !selected) seedFlags[i] = 1;
            }
        }

        label = cut(work, hard, fg, bg);
        keepConnected(label, seedFlags, ww, wh);

        // did the result run into a side of the window that is not the image edge?
        int touching = 0;
        auto check = [&](int x, int y) {
            const size_t i = size_t(y) * ww + x;
            if (label[i] && hard[i] == Free) touching++;
        };
        if (roi.left() > 0) for (int y = 0; y < wh; ++y) check(0, y);
        if (roi.right() < imageRect.right()) for (int y = 0; y < wh; ++y) check(ww - 1, y);
        if (roi.top() > 0) for (int x = 0; x < ww; ++x) check(x, 0);
        if (roi.bottom() < imageRect.bottom()) for (int x = 0; x < ww; ++x) check(x, wh - 1);
        if (touching < 3 || roi == imageRect) break;
        margin *= 2.5;
    }
    d->margin = margin;

    // ---- back to full size --------------------------------------------------
    QImage newMask = labelToMask(label, ww, wh);
    if (preview) {
        newMask = threshold(scaledMask(newMask, roi.size()));
    } else {
        newMask = upscaleToEdges(newMask, d->pixels(roi, roi.size()), scale);
    }

    QImage out(roi.size(), QImage::Format_Grayscale8);
    for (int y = 0; y < roi.height(); ++y) {
        const uchar *n = newMask.constScanLine(y);
        const uchar *e = roiExisting.isNull() ? nullptr : roiExisting.constScanLine(y);
        uchar *o = out.scanLine(y);
        for (int x = 0; x < roi.width(); ++x) {
            const int existing = e ? e[x] : 0;
            o[x] = d->subtract ? uchar(qMin(existing, 255 - n[x])) : uchar(qMax(existing, int(n[x])));
        }
    }
    d->lastResult = out;
    d->lastRect = roi;
    if (rect) *rect = roi;
    return out;
}

// ---------------------------------------------------------------------------
// Object Selection (an iterated graph cut seeded by the drawn region,
// after Rother, Kolmogorov and Blake, "GrabCut", SIGGRAPH 2004)
// ---------------------------------------------------------------------------
QImage objectSelect(const QSize &imageSize, const ReadPixels &pixels, const QPolygonF &region, QRect *rect)
{
    const QRect imageRect(QPoint(), imageSize);
    const QRect bounds = region.boundingRect().toAlignedRect().intersected(imageRect);
    if (bounds.width() < 2 || bounds.height() < 2) {
        if (rect) *rect = QRect();
        return QImage();
    }
    const int m = qMax(16, qRound(0.12 * qMax(bounds.width(), bounds.height())));
    const QRect roi = bounds.adjusted(-m, -m, m, m).intersected(imageRect);
    const qreal scale = qMin<qreal>(1.0, std::sqrt(250000.0 / (qreal(roi.width()) * roi.height())));
    const int ww = qMax(1, qRound(roi.width() * scale));
    const int wh = qMax(1, qRound(roi.height() * scale));
    const qreal sx = qreal(ww) / roi.width(), sy = qreal(wh) / roi.height();

    const Work work = toWork(pixels(roi, QSize(ww, wh)));

    QImage inside(ww, wh, QImage::Format_Grayscale8);
    inside.fill(0);
    {
        QPainter p(&inside);
        p.setPen(Qt::NoPen);
        p.setBrush(Qt::white);
        p.scale(sx, sy);
        p.translate(-roi.topLeft());
        p.drawPolygon(region);
    }

    const size_t n = size_t(ww) * wh;
    std::vector<quint8> hard(n, Free);
    std::vector<quint8> label(n, 0);
    size_t outsideCount = 0;
    for (int y = 0; y < wh; ++y) {
        const uchar *s = inside.constScanLine(y);
        for (int x = 0; x < ww; ++x) {
            const size_t i = size_t(y) * ww + x;
            if (s[x]) label[i] = 1; else { hard[i] = HardBg; outsideCount++; }
        }
    }

    // A region drawn over (nearly) the whole image leaves no outside to
    // learn the background from: use a thin band along its inner edge.
    std::vector<quint8> initBg(n, 0);
    for (size_t i = 0; i < n; ++i) initBg[i] = hard[i] == HardBg;
    if (outsideCount < n / 20) {
        const int bx = qMax(2, ww / 25), by = qMax(2, wh / 25);
        for (int y = 0; y < wh; ++y) {
            for (int x = 0; x < ww; ++x) {
                if (x < bx || y < by || x >= ww - bx || y >= wh - by) initBg[size_t(y) * ww + x] = 1;
            }
        }
    }

    std::vector<Rgb> fgS, bgS;
    for (size_t i = 0; i < n; ++i) {
        if (initBg[i]) bgS.push_back(work.px[i]);
        else if (label[i]) fgS.push_back(work.px[i]);
    }
    if (fgS.empty() || bgS.empty()) {
        if (rect) *rect = QRect();
        return QImage();
    }
    Gmm fg, bg;
    fg.fit(fgS, 3);
    bg.fit(bgS, 5);

    for (int iter = 0; iter < 4; ++iter) {
        std::vector<quint8> next = cut(work, hard, fg, bg);
        bool changed = false;
        for (size_t i = 0; i < n; ++i) changed |= next[i] != label[i];
        label.swap(next);
        if (!changed && iter > 0) break;
        if (iter == 3) break;
        fgS.clear();
        bgS.clear();
        for (size_t i = 0; i < n; ++i) {
            if (label[i]) fgS.push_back(work.px[i]); else bgS.push_back(work.px[i]);
        }
        if (fgS.size() < 20) break;
        fg.refit(fgS);
        bg.refit(bgS);
    }

    // The object: the largest piece plus any piece at least a fifth its size
    std::vector<int> sizes;
    std::vector<int> comp = components(label, ww, wh, sizes);
    int largest = 0;
    for (int s : sizes) largest = qMax(largest, s);
    for (size_t i = 0; i < n; ++i) {
        if (label[i] && sizes[size_t(comp[i])] * 5 < largest) label[i] = 0;
    }
    // objects seldom have large see-through holes: fill enclosed gaps up
    // to a tenth of the region (the inside of a cup, a window in a car)
    fillSmallHoles(label, ww, wh, qMax(16, int(n / 10)));

    QImage mask = labelToMask(label, ww, wh);
    mask = upscaleToEdges(mask, pixels(roi, roi.size()), scale);
    if (rect) *rect = roi;
    return mask;
}

QImage autoEnhance(const QImage &guide, const QImage &mask)
{
    KisSelectAndMaskRefiner::Params p;
    p.radius = 3;
    p.smooth = 8;
    p.contrast = 25;
    return KisSelectAndMaskRefiner::refine(guide, mask, QImage(), p);
}

QPainterPath outline(const QImage &mask)
{
    // Boundary segments between selected and unselected pixels, merged
    // into runs. Good enough for the outline shown while dragging; the
    // committed selection draws its own.
    QPainterPath path;
    const int w = mask.width(), h = mask.height();
    auto on = [&](int x, int y) {
        return x >= 0 && y >= 0 && x < w && y < h && mask.constScanLine(y)[x] >= 128;
    };
    for (int y = 0; y <= h; ++y) {
        int start = -1;
        for (int x = 0; x <= w; ++x) {
            const bool edge = x < w && on(x, y - 1) != on(x, y);
            if (edge && start < 0) start = x;
            if (!edge && start >= 0) {
                path.moveTo(start, y);
                path.lineTo(x, y);
                start = -1;
            }
        }
    }
    for (int x = 0; x <= w; ++x) {
        int start = -1;
        for (int y = 0; y <= h; ++y) {
            const bool edge = y < h && on(x - 1, y) != on(x, y);
            if (edge && start < 0) start = y;
            if (!edge && start >= 0) {
                path.moveTo(x, start);
                path.lineTo(x, y);
                start = -1;
            }
        }
    }
    return path;
}

bool selfTest(int seed)
{
    // random graph, max flow checked against Edmonds-Karp
    std::mt19937 rng{quint32(seed)};
    const int n = 6 + int(rng() % 40);
    std::uniform_real_distribution<float> cap(0, 10);
    MaxFlow g(n);
    std::vector<std::vector<double>> c(size_t(n) + 2, std::vector<double>(size_t(n) + 2, 0));
    const int S = n, T = n + 1;
    for (int i = 0; i < n; ++i) {
        const int kind = int(rng() % 3);
        float a = kind == 1 ? 0 : cap(rng), b = kind == 2 ? 0 : cap(rng);
        g.addTWeights(i, a, b);
        c[size_t(S)][size_t(i)] += a;
        c[size_t(i)][size_t(T)] += b;
    }
    for (int e = 0; e < n * 3; ++e) {
        const int i = int(rng() % n), j = int(rng() % n);
        if (i == j) continue;
        const float a = cap(rng), b = (rng() % 2) ? cap(rng) : 0;
        g.addEdge(i, j, a, b);
        c[size_t(i)][size_t(j)] += a;
        c[size_t(j)][size_t(i)] += b;
    }
    const double fast = g.maxflow();

    double slow = 0;
    const int N = n + 2;
    while (true) {
        std::vector<int> prev(size_t(N), -1);
        prev[size_t(S)] = S;
        std::deque<int> q{S};
        while (!q.empty() && prev[size_t(T)] < 0) {
            const int u = q.front();
            q.pop_front();
            for (int v = 0; v < N; ++v) {
                if (prev[size_t(v)] < 0 && c[size_t(u)][size_t(v)] > 1e-9) {
                    prev[size_t(v)] = u;
                    q.push_back(v);
                }
            }
        }
        if (prev[size_t(T)] < 0) break;
        double b = 1e18;
        for (int v = T; v != S; v = prev[size_t(v)]) b = std::min(b, c[size_t(prev[size_t(v)])][size_t(v)]);
        for (int v = T; v != S; v = prev[size_t(v)]) {
            c[size_t(prev[size_t(v)])][size_t(v)] -= b;
            c[size_t(v)][size_t(prev[size_t(v)])] += b;
        }
        slow += b;
    }
    return std::abs(fast - slow) < 1e-3 * std::max(1.0, slow);
}

} // namespace KisSmartSelect
