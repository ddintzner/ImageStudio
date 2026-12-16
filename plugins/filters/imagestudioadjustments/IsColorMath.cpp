/*
 * ImageStudio: Photoshop-style adjustment filters.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "IsColorMath.h"

#include <QFile>
#include <QRegularExpression>
#include <QStringList>
#include <QTextStream>

namespace IsColorMath {

static float hueToRgb(float p, float q, float t)
{
    if (t < 0.f) t += 1.f;
    if (t > 1.f) t -= 1.f;
    if (t < 1.f / 6.f) return p + (q - p) * 6.f * t;
    if (t < 0.5f) return q;
    if (t < 2.f / 3.f) return p + (q - p) * (2.f / 3.f - t) * 6.f;
    return p;
}

void hslToRgb(float h, float s, float l, float &r, float &g, float &b)
{
    if (s <= 0.f) {
        r = g = b = l;
        return;
    }
    const float q = l < 0.5f ? l * (1.f + s) : l + s - l * s;
    const float p = 2.f * l - q;
    r = hueToRgb(p, q, h + 1.f / 3.f);
    g = hueToRgb(p, q, h);
    b = hueToRgb(p, q, h - 1.f / 3.f);
}

void setLuminosity(float &r, float &g, float &b, float lum)
{
    const float d = lum - luma(r, g, b);
    r += d;
    g += d;
    b += d;
    const float l = luma(r, g, b);
    const float n = qMin(r, qMin(g, b));
    const float x = qMax(r, qMax(g, b));
    if (n < 0.f && l - n > 1e-6f) {
        r = l + (r - l) * l / (l - n);
        g = l + (g - l) * l / (l - n);
        b = l + (b - l) * l / (l - n);
    }
    if (x > 1.f && x - l > 1e-6f) {
        r = l + (r - l) * (1.f - l) / (x - l);
        g = l + (g - l) * (1.f - l) / (x - l);
        b = l + (b - l) * (1.f - l) / (x - l);
    }
}

bool Lut3D::load(const QString &path, QString *error)
{
    m_size = 0;
    m_table.clear();
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (error) *error = QStringLiteral("Cannot open file");
        return false;
    }
    QTextStream in(&f);
    int size = 0;
    QVector<float> values;
    while (!in.atEnd()) {
        const QString line = in.readLine().trimmed();
        if (line.isEmpty() || line.startsWith('#')) continue;
        const QStringList parts = line.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
        if (parts.isEmpty()) continue;
        const QString key = parts.first().toUpper();
        if (key == "TITLE") continue;
        if (key == "LUT_3D_SIZE" && parts.size() >= 2) {
            size = parts[1].toInt();
            values.reserve(size * size * size * 3);
            continue;
        }
        if (key == "LUT_1D_SIZE") {
            if (error) *error = QStringLiteral("1D lookup tables are not supported");
            return false;
        }
        if (key == "DOMAIN_MIN" && parts.size() >= 4) {
            for (int i = 0; i < 3; i++) m_domainMin[i] = parts[i + 1].toFloat();
            continue;
        }
        if (key == "DOMAIN_MAX" && parts.size() >= 4) {
            for (int i = 0; i < 3; i++) m_domainMax[i] = parts[i + 1].toFloat();
            continue;
        }
        if (parts.size() >= 3) {
            bool ok0, ok1, ok2;
            const float r = parts[0].toFloat(&ok0);
            const float g = parts[1].toFloat(&ok1);
            const float b = parts[2].toFloat(&ok2);
            if (ok0 && ok1 && ok2) {
                values << r << g << b;
            }
        }
    }
    if (size < 2 || values.size() != size * size * size * 3) {
        if (error) *error = QStringLiteral("Not a valid 3D .cube file");
        return false;
    }
    m_size = size;
    m_table = values;
    return true;
}

void Lut3D::apply(float &r, float &g, float &b) const
{
    if (!isValid()) return;
    float in[3] = {r, g, b};
    float idx[3];
    for (int i = 0; i < 3; i++) {
        const float span = m_domainMax[i] - m_domainMin[i];
        float t = span > 0.f ? (in[i] - m_domainMin[i]) / span : in[i];
        t = clamp01(t);
        idx[i] = t * (m_size - 1);
    }
    const int x0 = qMin(int(idx[0]), m_size - 2);
    const int y0 = qMin(int(idx[1]), m_size - 2);
    const int z0 = qMin(int(idx[2]), m_size - 2);
    const float fx = idx[0] - x0, fy = idx[1] - y0, fz = idx[2] - z0;
    auto at = [this](int x, int y, int z, int c) {
        return m_table[((z * m_size + y) * m_size + x) * 3 + c];
    };
    float out[3];
    for (int c = 0; c < 3; c++) {
        const float c00 = at(x0, y0, z0, c) * (1 - fx) + at(x0 + 1, y0, z0, c) * fx;
        const float c10 = at(x0, y0 + 1, z0, c) * (1 - fx) + at(x0 + 1, y0 + 1, z0, c) * fx;
        const float c01 = at(x0, y0, z0 + 1, c) * (1 - fx) + at(x0 + 1, y0, z0 + 1, c) * fx;
        const float c11 = at(x0, y0 + 1, z0 + 1, c) * (1 - fx) + at(x0 + 1, y0 + 1, z0 + 1, c) * fx;
        const float c0 = c00 * (1 - fy) + c10 * fy;
        const float c1 = c01 * (1 - fy) + c11 * fy;
        out[c] = c0 * (1 - fz) + c1 * fz;
    }
    r = out[0];
    g = out[1];
    b = out[2];
}

} // namespace IsColorMath
