/*
 * ImageStudio: Photoshop-style adjustment filters.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef IS_COLOR_MATH_H
#define IS_COLOR_MATH_H

#include <QString>
#include <QVector>
#include <QtGlobal>
#include <cmath>

namespace IsColorMath {

inline float clamp01(float v) { return v < 0.f ? 0.f : (v > 1.f ? 1.f : v); }

inline float srgbToLinear(float c)
{
    return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

inline float linearToSrgb(float c)
{
    if (c <= 0.f) return 0.f;
    return c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1.f / 2.4f) - 0.055f;
}

inline float luma(float r, float g, float b)
{
    return 0.299f * r + 0.587f * g + 0.114f * b;
}

/// HSL (h in 0..1) to RGB
void hslToRgb(float h, float s, float l, float &r, float &g, float &b);

/// Sets the luminosity of (r,g,b) to lum, keeping hue and saturation
/// (the "Luminosity" blend mode rule).
void setLuminosity(float &r, float &g, float &b, float lum);

/**
 * A 3D lookup table loaded from a .cube file (the common LUT text format).
 */
class Lut3D
{
public:
    bool load(const QString &path, QString *error = nullptr);
    bool isValid() const { return m_size > 1; }
    void apply(float &r, float &g, float &b) const;

private:
    int m_size = 0;
    float m_domainMin[3] = {0.f, 0.f, 0.f};
    float m_domainMax[3] = {1.f, 1.f, 1.f};
    QVector<float> m_table; // r fastest, then g, then b; 3 floats per entry
};

} // namespace IsColorMath

#endif
