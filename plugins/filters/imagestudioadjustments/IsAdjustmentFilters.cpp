/*
 * ImageStudio: Photoshop-style adjustment filters.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "IsAdjustmentFilters.h"
#include "IsAdjustmentConfigWidget.h"
#include "IsColorMath.h"

#include <kpluginfactory.h>
#include <klocalizedstring.h>

#include <KoColor.h>
#include <KoColorSpace.h>
#include <KoColorProfile.h>
#include <KoColorModelStandardIds.h>
#include <KoColorTransformation.h>
#include <KoChannelInfo.h>

#include <filter/kis_filter_category_ids.h>
#include <filter/kis_filter_configuration.h>
#include <filter/kis_filter_registry.h>

#include <memory>

using namespace IsColorMath;

K_PLUGIN_FACTORY_WITH_JSON(KritaImageStudioAdjustmentsFactory,
                           "kritaimagestudioadjustments.json",
                           registerPlugin<KritaImageStudioAdjustments>();)

KritaImageStudioAdjustments::KritaImageStudioAdjustments(QObject *parent, const QVariantList &)
    : QObject(parent)
{
    KisFilterRegistry *r = KisFilterRegistry::instance();
    r->add(KisFilterSP(new IsBrightnessContrastFilter()));
    r->add(KisFilterSP(new IsExposureFilter()));
    r->add(KisFilterSP(new IsVibranceFilter()));
    r->add(KisFilterSP(new IsBlackWhiteFilter()));
    r->add(KisFilterSP(new IsPhotoFilterFilter()));
    r->add(KisFilterSP(new IsChannelMixerFilter()));
    r->add(KisFilterSP(new IsColorLookupFilter()));
    r->add(KisFilterSP(new IsSelectiveColorFilter()));
}

KritaImageStudioAdjustments::~KritaImageStudioAdjustments()
{
}

// ---------------------------------------------------------------- IsParam

IsParam IsParam::intParam(const QString &key, const QString &label, int min, int max, int def, const QString &suffix, int page)
{
    IsParam p;
    p.type = Int; p.key = key; p.label = label; p.min = min; p.max = max; p.def = def; p.suffix = suffix; p.page = page;
    return p;
}

IsParam IsParam::doubleParam(const QString &key, const QString &label, double min, double max, double def, int decimals, int page)
{
    IsParam p;
    p.type = Double; p.key = key; p.label = label; p.min = min; p.max = max; p.def = def; p.decimals = decimals; p.page = page;
    return p;
}

IsParam IsParam::boolParam(const QString &key, const QString &label, bool def, int page)
{
    IsParam p;
    p.type = Bool; p.key = key; p.label = label; p.def = def ? 1 : 0; p.page = page;
    return p;
}

IsParam IsParam::comboParam(const QString &key, const QString &label, const QStringList &items, int def, int page)
{
    IsParam p;
    p.type = Combo; p.key = key; p.label = label; p.items = items; p.def = def; p.page = page;
    return p;
}

IsParam IsParam::colorParam(const QString &key, const QString &label, const QColor &def, int page)
{
    IsParam p;
    p.type = Color; p.key = key; p.label = label; p.defColor = def; p.page = page;
    return p;
}

IsParam IsParam::fileParam(const QString &key, const QString &label, const QString &nameFilter, int page)
{
    IsParam p;
    p.type = File; p.key = key; p.label = label; p.items = QStringList() << nameFilter; p.page = page;
    return p;
}

IsParam IsParam::header(const QString &label, int page)
{
    IsParam p;
    p.type = Header; p.label = label; p.page = page;
    return p;
}

// ------------------------------------------------------- transformation

namespace {

class IsTransformation : public KoColorTransformation
{
public:
    IsTransformation(const KoColorSpace *cs, IsAdjustmentFilter::PixelOp *op)
        : m_cs(cs), m_op(op)
    {
        m_isRgb = cs->colorModelId() == RGBAColorModelID;
        m_linear = cs->profile() && cs->profile()->isLinear();
        m_isFloat = cs->colorDepthId() == Float16BitsColorDepthID
                 || cs->colorDepthId() == Float32BitsColorDepthID
                 || cs->colorDepthId() == Float64BitsColorDepthID;
        m_alphaPos = cs->alphaPos();
        const QList<KoChannelInfo *> channels = cs->channels();
        for (int i = 0; i < channels.size(); i++) {
            const int dp = channels[i]->displayPosition();
            if (channels[i]->channelType() != KoChannelInfo::COLOR) continue;
            if (dp == 0) m_r = i;
            else if (dp == 1) m_g = i;
            else if (dp == 2) m_b = i;
        }
        if (m_r < 0 || m_g < 0 || m_b < 0) m_isRgb = false;
    }

    void transform(const quint8 *src, quint8 *dst, qint32 nPixels) const override
    {
        if (m_isRgb) {
            QVector<float> n(m_cs->channelCount());
            const quint32 ps = m_cs->pixelSize();
            while (nPixels--) {
                m_cs->normalisedChannelsValue(src, n);
                float r = n[m_r], g = n[m_g], b = n[m_b];
                m_op->process(r, g, b, m_linear && m_isFloat);
                if (!m_isFloat) {
                    r = clamp01(r); g = clamp01(g); b = clamp01(b);
                }
                n[m_r] = r; n[m_g] = g; n[m_b] = b;
                m_cs->fromNormalisedChannelsValue(dst, n);
                src += ps;
                dst += ps;
            }
            return;
        }

        // Other colour models (CMYK, Lab, Gray...): round-trip through 16-bit RGBA.
        QVector<quint16> buf(nPixels * 4);
        m_cs->toRgbA16(src, reinterpret_cast<quint8 *>(buf.data()), nPixels);
        quint16 *p = buf.data();
        for (qint32 i = 0; i < nPixels; i++, p += 4) {
            // KoBgrU16Traits memory order: B, G, R, A
            float b = p[0] / 65535.f, g = p[1] / 65535.f, r = p[2] / 65535.f;
            m_op->process(r, g, b, false);
            p[0] = quint16(clamp01(b) * 65535.f + 0.5f);
            p[1] = quint16(clamp01(g) * 65535.f + 0.5f);
            p[2] = quint16(clamp01(r) * 65535.f + 0.5f);
        }
        m_cs->fromRgbA16(reinterpret_cast<const quint8 *>(buf.data()), dst, nPixels);
    }

private:
    const KoColorSpace *m_cs;
    std::unique_ptr<IsAdjustmentFilter::PixelOp> m_op;
    bool m_isRgb = false;
    bool m_linear = false;
    bool m_isFloat = false;
    int m_alphaPos = -1;
    int m_r = -1, m_g = -1, m_b = -1;
};

} // namespace

IsAdjustmentFilter::IsAdjustmentFilter(const KoID &id, const QString &menuEntry)
    : KisColorTransformationFilter(id, FiltersCategoryAdjustId, menuEntry)
{
    setSupportsPainting(true);
    setSupportsAdjustmentLayers(true);
    setSupportsLevelOfDetail(true);
    setSupportsThreading(true);
    setColorSpaceIndependence(FULLY_INDEPENDENT);
    setShowConfigurationWidget(true);
}

KoColorTransformation *IsAdjustmentFilter::createTransformation(const KoColorSpace *cs, const KisFilterConfigurationSP config) const
{
    return new IsTransformation(cs, createOp(config));
}

KisConfigWidget *IsAdjustmentFilter::createConfigurationWidget(QWidget *parent, const KisPaintDeviceSP, bool) const
{
    return new IsAdjustmentConfigWidget(parent, this);
}

KisFilterConfigurationSP IsAdjustmentFilter::defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const
{
    KisFilterConfigurationSP config = factoryConfiguration(resourcesInterface);
    Q_FOREACH (const IsParam &p, params()) {
        switch (p.type) {
        case IsParam::Int:
        case IsParam::Combo:
            config->setProperty(p.key, int(p.def));
            break;
        case IsParam::Double:
            config->setProperty(p.key, p.def);
            break;
        case IsParam::Bool:
            config->setProperty(p.key, p.def != 0);
            break;
        case IsParam::Color: {
            KoColor c;
            c.fromQColor(p.defColor);
            QVariant v;
            v.setValue(c);
            config->setProperty(p.key, v);
            break;
        }
        case IsParam::File:
            config->setProperty(p.key, QString());
            break;
        case IsParam::Header:
            break;
        }
    }
    return config;
}

static QColor configColor(const KisFilterConfigurationSP config, const QString &key, const QColor &def)
{
    KoColor d;
    d.fromQColor(def);
    KoColor c = config->getColor(key, d);
    QColor q;
    c.toQColor(&q);
    return q;
}

#define IS_NO_PAGES(ClassName) \
    QStringList ClassName::pages() const { return QStringList(); } \
    QString ClassName::pagesLabel() const { return QString(); }

// ------------------------------------------------- Brightness/Contrast

KoID IsBrightnessContrastFilter::id() { return KoID("is_brightness_contrast", i18n("Brightness/Contrast")); }
IsBrightnessContrastFilter::IsBrightnessContrastFilter() : IsAdjustmentFilter(id(), i18n("&Brightness/Contrast...")) {}
IS_NO_PAGES(IsBrightnessContrastFilter)

QVector<IsParam> IsBrightnessContrastFilter::params() const
{
    return {
        IsParam::intParam("brightness", i18n("Brightness:"), -150, 150, 0),
        IsParam::intParam("contrast", i18n("Contrast:"), -50, 100, 0),
        IsParam::boolParam("legacy", i18n("Use Legacy"), false),
    };
}

namespace {
class BrightnessContrastOp : public IsAdjustmentFilter::PixelOp
{
public:
    float br, ct;
    bool legacy;
    float gamma, factor;
    BrightnessContrastOp(float b, float c, bool l) : br(b), ct(c), legacy(l)
    {
        // Non-legacy: brightness bends the midtones without clipping,
        // contrast is an S-free linear stretch around mid grey.
        gamma = std::pow(2.f, -br / 150.f * 1.4f);
        const float c01 = ct / 100.f;
        factor = c01 >= 0.f ? 1.f / qMax(0.02f, 1.f - c01 * 0.75f) : 1.f + c01;
    }
    float one(float v) const
    {
        if (legacy) {
            v = v + br / 255.f;
            const float f = ct >= 0 ? 1.f / qMax(0.01f, 1.f - ct / 100.f) : 1.f + ct / 100.f;
            return (v - 0.5f) * f + 0.5f;
        }
        v = std::pow(clamp01(v), gamma);
        return (v - 0.5f) * factor + 0.5f;
    }
    void process(float &r, float &g, float &b, bool linear) const override
    {
        if (linear) { r = linearToSrgb(r); g = linearToSrgb(g); b = linearToSrgb(b); }
        r = one(r); g = one(g); b = one(b);
        if (linear) { r = srgbToLinear(clamp01(r)); g = srgbToLinear(clamp01(g)); b = srgbToLinear(clamp01(b)); }
    }
};
}

IsAdjustmentFilter::PixelOp *IsBrightnessContrastFilter::createOp(const KisFilterConfigurationSP c) const
{
    return new BrightnessContrastOp(c->getInt("brightness", 0), c->getInt("contrast", 0), c->getBool("legacy", false));
}

// --------------------------------------------------------------- Exposure

KoID IsExposureFilter::id() { return KoID("is_exposure", i18n("Exposure")); }
IsExposureFilter::IsExposureFilter() : IsAdjustmentFilter(id(), i18n("E&xposure...")) {}
IS_NO_PAGES(IsExposureFilter)

QVector<IsParam> IsExposureFilter::params() const
{
    return {
        IsParam::doubleParam("exposure", i18n("Exposure:"), -20.0, 20.0, 0.0, 2),
        IsParam::doubleParam("offset", i18n("Offset:"), -0.5, 0.5, 0.0, 4),
        IsParam::doubleParam("gamma", i18n("Gamma Correction:"), 0.01, 9.99, 1.0, 2),
    };
}

namespace {
class ExposureOp : public IsAdjustmentFilter::PixelOp
{
public:
    float mul, offset, invGamma;
    ExposureOp(float e, float o, float g) : mul(std::pow(2.f, e)), offset(o), invGamma(1.f / qMax(0.01f, g)) {}
    float one(float v, bool linear) const
    {
        float lin = linear ? v : srgbToLinear(v);
        lin = lin * mul + offset;
        float out = linear ? lin : linearToSrgb(lin);
        if (out > 0.f) out = std::pow(out, invGamma);
        return out;
    }
    void process(float &r, float &g, float &b, bool linear) const override
    {
        r = one(r, linear); g = one(g, linear); b = one(b, linear);
    }
};
}

IsAdjustmentFilter::PixelOp *IsExposureFilter::createOp(const KisFilterConfigurationSP c) const
{
    return new ExposureOp(c->getDouble("exposure", 0.0), c->getDouble("offset", 0.0), c->getDouble("gamma", 1.0));
}

// --------------------------------------------------------------- Vibrance

KoID IsVibranceFilter::id() { return KoID("is_vibrance", i18n("Vibrance")); }
IsVibranceFilter::IsVibranceFilter() : IsAdjustmentFilter(id(), i18n("&Vibrance...")) {}
IS_NO_PAGES(IsVibranceFilter)

QVector<IsParam> IsVibranceFilter::params() const
{
    return {
        IsParam::intParam("vibrance", i18n("Vibrance:"), -100, 100, 0),
        IsParam::intParam("saturation", i18n("Saturation:"), -100, 100, 0),
    };
}

namespace {
class VibranceOp : public IsAdjustmentFilter::PixelOp
{
public:
    float vib, sat;
    VibranceOp(float v, float s) : vib(v / 100.f), sat(s / 100.f) {}
    void process(float &r, float &g, float &b, bool) const override
    {
        const float mx = qMax(r, qMax(g, b));
        const float mn = qMin(r, qMin(g, b));
        const float l = luma(r, g, b);
        const float s = mx > 0.f ? (mx - mn) / mx : 0.f;
        // Vibrance: strong on dull colours, weak on saturated ones; skin
        // tones (red highest, then green) are protected a little.
        float amount = vib * (1.f - s);
        if (r >= g && g >= b) amount *= 0.6f + 0.4f * s;
        float k = 1.f + amount + sat;
        if (k < 0.f) k = 0.f;
        r = l + (r - l) * k;
        g = l + (g - l) * k;
        b = l + (b - l) * k;
    }
};
}

IsAdjustmentFilter::PixelOp *IsVibranceFilter::createOp(const KisFilterConfigurationSP c) const
{
    return new VibranceOp(c->getInt("vibrance", 0), c->getInt("saturation", 0));
}

// ---------------------------------------------------------- Black & White

KoID IsBlackWhiteFilter::id() { return KoID("is_black_white", i18n("Black & White")); }
IsBlackWhiteFilter::IsBlackWhiteFilter() : IsAdjustmentFilter(id(), i18n("Black && &White...")) {}
IS_NO_PAGES(IsBlackWhiteFilter)

QVector<IsParam> IsBlackWhiteFilter::params() const
{
    return {
        IsParam::boolParam("tint", i18n("Tint"), false),
        IsParam::intParam("reds", i18n("Reds:"), -200, 300, 40, "%"),
        IsParam::intParam("yellows", i18n("Yellows:"), -200, 300, 60, "%"),
        IsParam::intParam("greens", i18n("Greens:"), -200, 300, 40, "%"),
        IsParam::intParam("cyans", i18n("Cyans:"), -200, 300, 60, "%"),
        IsParam::intParam("blues", i18n("Blues:"), -200, 300, 20, "%"),
        IsParam::intParam("magentas", i18n("Magentas:"), -200, 300, 80, "%"),
        IsParam::intParam("tintHue", i18n("Tint hue:"), 0, 360, 42, QString::fromUtf8("°")),
        IsParam::intParam("tintSaturation", i18n("Tint saturation:"), 0, 100, 20, "%"),
    };
}

namespace {
class BlackWhiteOp : public IsAdjustmentFilter::PixelOp
{
public:
    float w[6]; // R Y G C B M
    bool tint;
    float tintH, tintS;
    void process(float &r, float &g, float &b, bool linear) const override
    {
        if (linear) { r = linearToSrgb(r); g = linearToSrgb(g); b = linearToSrgb(b); }
        // Sort channels. gray = min + (mid-min)*secondary + (max-mid)*primary
        float c[3] = {r, g, b};
        int iMax = 0, iMin = 0;
        for (int i = 1; i < 3; i++) {
            if (c[i] > c[iMax]) iMax = i;
            if (c[i] < c[iMin]) iMin = i;
        }
        if (iMax == iMin) iMin = (iMax + 1) % 3;
        const int iMid = 3 - iMax - iMin;
        const float mx = c[iMax], md = c[iMid], mn = c[iMin];
        static const int primary[3] = {0, 2, 4};         // R, G, B
        // secondary from the two highest channels: R+G=Y, G+B=C, R+B=M
        int secondary;
        if ((iMax == 0 && iMid == 1) || (iMax == 1 && iMid == 0)) secondary = 1;
        else if ((iMax == 1 && iMid == 2) || (iMax == 2 && iMid == 1)) secondary = 3;
        else secondary = 5;
        float gray = mn + (md - mn) * w[secondary] + (mx - md) * w[primary[iMax]];
        gray = clamp01(gray);
        if (tint) {
            IsColorMath::hslToRgb(tintH, tintS, 0.5f, r, g, b);
            // keep gray as the luminosity of the tinted result
            IsColorMath::setLuminosity(r, g, b, gray);
        } else {
            r = g = b = gray;
        }
        if (linear) { r = srgbToLinear(clamp01(r)); g = srgbToLinear(clamp01(g)); b = srgbToLinear(clamp01(b)); }
    }
};
}

IsAdjustmentFilter::PixelOp *IsBlackWhiteFilter::createOp(const KisFilterConfigurationSP c) const
{
    BlackWhiteOp *op = new BlackWhiteOp;
    op->w[0] = c->getInt("reds", 40) / 100.f;
    op->w[1] = c->getInt("yellows", 60) / 100.f;
    op->w[2] = c->getInt("greens", 40) / 100.f;
    op->w[3] = c->getInt("cyans", 60) / 100.f;
    op->w[4] = c->getInt("blues", 20) / 100.f;
    op->w[5] = c->getInt("magentas", 80) / 100.f;
    op->tint = c->getBool("tint", false);
    op->tintH = c->getInt("tintHue", 42) / 360.f;
    op->tintS = c->getInt("tintSaturation", 20) / 100.f;
    return op;
}

// ----------------------------------------------------------- Photo Filter

KoID IsPhotoFilterFilter::id() { return KoID("is_photo_filter", i18n("Photo Filter")); }
IsPhotoFilterFilter::IsPhotoFilterFilter() : IsAdjustmentFilter(id(), i18n("&Photo Filter...")) {}
IS_NO_PAGES(IsPhotoFilterFilter)

QVector<IsParam> IsPhotoFilterFilter::params() const
{
    return {
        IsParam::comboParam("preset", i18n("Filter:"),
                            QStringList() << i18n("Warming Filter (85)") << i18n("Warming Filter (LBA)") << i18n("Warming Filter (81)")
                                          << i18n("Cooling Filter (80)") << i18n("Cooling Filter (LBB)") << i18n("Cooling Filter (82)")
                                          << i18n("Red") << i18n("Orange") << i18n("Yellow") << i18n("Green") << i18n("Cyan")
                                          << i18n("Blue") << i18n("Violet") << i18n("Magenta") << i18n("Sepia")
                                          << i18n("Deep Red") << i18n("Deep Blue") << i18n("Deep Emerald") << i18n("Deep Yellow")
                                          << i18n("Underwater") << i18n("Custom color"),
                            0),
        IsParam::colorParam("color", i18n("Color:"), QColor(236, 138, 0)),
        IsParam::intParam("density", i18n("Density:"), 1, 100, 25, "%"),
        IsParam::boolParam("preserveLuminosity", i18n("Preserve Luminosity"), true),
    };
}

static QColor photoFilterPresetColor(int preset, const QColor &custom)
{
    static const QColor presets[] = {
        QColor(236, 138, 0), QColor(250, 150, 0), QColor(235, 177, 19),
        QColor(0, 109, 255), QColor(0, 93, 255), QColor(0, 181, 255),
        QColor(234, 26, 26), QColor(243, 132, 23), QColor(249, 227, 28), QColor(25, 201, 25), QColor(29, 203, 234),
        QColor(29, 53, 234), QColor(155, 18, 187), QColor(227, 24, 227), QColor(172, 122, 51),
        QColor(255, 0, 0), QColor(0, 34, 205), QColor(0, 140, 0), QColor(255, 213, 0),
        QColor(0, 194, 177)};
    const int n = int(sizeof(presets) / sizeof(presets[0]));
    if (preset >= 0 && preset < n) return presets[preset];
    return custom;
}

namespace {
class PhotoFilterOp : public IsAdjustmentFilter::PixelOp
{
public:
    float fr, fg, fb, density;
    bool preserve;
    void process(float &r, float &g, float &b, bool linear) const override
    {
        if (linear) { r = linearToSrgb(r); g = linearToSrgb(g); b = linearToSrgb(b); }
        const float l = luma(r, g, b);
        // Multiply with the filter colour, mixed in by density.
        float nr = r * (1.f - density) + r * fr * density;
        float ng = g * (1.f - density) + g * fg * density;
        float nb = b * (1.f - density) + b * fb * density;
        if (preserve) IsColorMath::setLuminosity(nr, ng, nb, l);
        r = nr; g = ng; b = nb;
        if (linear) { r = srgbToLinear(clamp01(r)); g = srgbToLinear(clamp01(g)); b = srgbToLinear(clamp01(b)); }
    }
};
}

IsAdjustmentFilter::PixelOp *IsPhotoFilterFilter::createOp(const KisFilterConfigurationSP c) const
{
    PhotoFilterOp *op = new PhotoFilterOp;
    const int preset = c->getInt("preset", 0);
    const QColor col = photoFilterPresetColor(preset, configColor(c, "color", QColor(236, 138, 0)));
    op->fr = col.redF(); op->fg = col.greenF(); op->fb = col.blueF();
    op->density = c->getInt("density", 25) / 100.f;
    op->preserve = c->getBool("preserveLuminosity", true);
    return op;
}

// ---------------------------------------------------------- Channel Mixer

KoID IsChannelMixerFilter::id() { return KoID("is_channel_mixer", i18n("Channel Mixer")); }
IsChannelMixerFilter::IsChannelMixerFilter() : IsAdjustmentFilter(id(), i18n("Channel &Mixer...")) {}

QStringList IsChannelMixerFilter::pages() const
{
    return QStringList() << i18n("Red") << i18n("Green") << i18n("Blue");
}
QString IsChannelMixerFilter::pagesLabel() const { return i18n("Output Channel:"); }

QVector<IsParam> IsChannelMixerFilter::params() const
{
    QVector<IsParam> p;
    p << IsParam::boolParam("monochrome", i18n("Monochrome"), false);
    const char *out[3] = {"r", "g", "b"};
    for (int o = 0; o < 3; o++) {
        const QString k = QString::fromLatin1(out[o]);
        p << IsParam::intParam(k + "_red", i18n("Red:"), -200, 200, o == 0 ? 100 : 0, "%", o);
        p << IsParam::intParam(k + "_green", i18n("Green:"), -200, 200, o == 1 ? 100 : 0, "%", o);
        p << IsParam::intParam(k + "_blue", i18n("Blue:"), -200, 200, o == 2 ? 100 : 0, "%", o);
        p << IsParam::intParam(k + "_constant", i18n("Constant:"), -200, 200, 0, "%", o);
    }
    return p;
}

namespace {
class ChannelMixerOp : public IsAdjustmentFilter::PixelOp
{
public:
    float m[3][4];
    bool mono;
    void process(float &r, float &g, float &b, bool) const override
    {
        if (mono) {
            const float v = r * m[0][0] + g * m[0][1] + b * m[0][2] + m[0][3];
            r = g = b = v;
            return;
        }
        const float nr = r * m[0][0] + g * m[0][1] + b * m[0][2] + m[0][3];
        const float ng = r * m[1][0] + g * m[1][1] + b * m[1][2] + m[1][3];
        const float nb = r * m[2][0] + g * m[2][1] + b * m[2][2] + m[2][3];
        r = nr; g = ng; b = nb;
    }
};
}

IsAdjustmentFilter::PixelOp *IsChannelMixerFilter::createOp(const KisFilterConfigurationSP c) const
{
    ChannelMixerOp *op = new ChannelMixerOp;
    const char *out[3] = {"r", "g", "b"};
    for (int o = 0; o < 3; o++) {
        const QString k = QString::fromLatin1(out[o]);
        op->m[o][0] = c->getInt(k + "_red", o == 0 ? 100 : 0) / 100.f;
        op->m[o][1] = c->getInt(k + "_green", o == 1 ? 100 : 0) / 100.f;
        op->m[o][2] = c->getInt(k + "_blue", o == 2 ? 100 : 0) / 100.f;
        op->m[o][3] = c->getInt(k + "_constant", 0) / 100.f;
    }
    op->mono = c->getBool("monochrome", false);
    return op;
}

// ----------------------------------------------------------- Color Lookup

KoID IsColorLookupFilter::id() { return KoID("is_color_lookup", i18n("Color Lookup")); }
IsColorLookupFilter::IsColorLookupFilter() : IsAdjustmentFilter(id(), i18n("Color &Lookup...")) {}
IS_NO_PAGES(IsColorLookupFilter)

QVector<IsParam> IsColorLookupFilter::params() const
{
    return {
        IsParam::fileParam("lutFile", i18n("3DLUT File:"), i18n("3D LUT files (*.cube *.CUBE)")),
        IsParam::boolParam("dither", i18n("Dither"), false),
    };
}

namespace {
class ColorLookupOp : public IsAdjustmentFilter::PixelOp
{
public:
    IsColorMath::Lut3D lut;
    void process(float &r, float &g, float &b, bool linear) const override
    {
        if (!lut.isValid()) return;
        if (linear) { r = linearToSrgb(r); g = linearToSrgb(g); b = linearToSrgb(b); }
        lut.apply(r, g, b);
        if (linear) { r = srgbToLinear(clamp01(r)); g = srgbToLinear(clamp01(g)); b = srgbToLinear(clamp01(b)); }
    }
};
}

IsAdjustmentFilter::PixelOp *IsColorLookupFilter::createOp(const KisFilterConfigurationSP c) const
{
    ColorLookupOp *op = new ColorLookupOp;
    const QString path = c->getString("lutFile");
    if (!path.isEmpty()) op->lut.load(path);
    return op;
}

// -------------------------------------------------------- Selective Color

KoID IsSelectiveColorFilter::id() { return KoID("is_selective_color", i18n("Selective Color")); }
IsSelectiveColorFilter::IsSelectiveColorFilter() : IsAdjustmentFilter(id(), i18n("&Selective Color...")) {}

static const char *const kSelectiveRanges[9] = {"reds", "yellows", "greens", "cyans", "blues", "magentas", "whites", "neutrals", "blacks"};

QStringList IsSelectiveColorFilter::pages() const
{
    return QStringList() << i18n("Reds") << i18n("Yellows") << i18n("Greens") << i18n("Cyans") << i18n("Blues")
                         << i18n("Magentas") << i18n("Whites") << i18n("Neutrals") << i18n("Blacks");
}
QString IsSelectiveColorFilter::pagesLabel() const { return i18n("Colors:"); }

QVector<IsParam> IsSelectiveColorFilter::params() const
{
    QVector<IsParam> p;
    for (int i = 0; i < 9; i++) {
        const QString k = QString::fromLatin1(kSelectiveRanges[i]);
        p << IsParam::intParam(k + "_cyan", i18n("Cyan:"), -100, 100, 0, "%", i);
        p << IsParam::intParam(k + "_magenta", i18n("Magenta:"), -100, 100, 0, "%", i);
        p << IsParam::intParam(k + "_yellow", i18n("Yellow:"), -100, 100, 0, "%", i);
        p << IsParam::intParam(k + "_black", i18n("Black:"), -100, 100, 0, "%", i);
    }
    p << IsParam::comboParam("method", i18n("Method:"), QStringList() << i18n("Relative") << i18n("Absolute"), 0);
    return p;
}

namespace {
class SelectiveColorOp : public IsAdjustmentFilter::PixelOp
{
public:
    float adj[9][4]; // c m y k, -1..1
    bool any[9];
    bool relative;
    void process(float &r, float &g, float &b, bool linear) const override
    {
        if (linear) { r = linearToSrgb(r); g = linearToSrgb(g); b = linearToSrgb(b); }
        const float mx = qMax(r, qMax(g, b));
        const float mn = qMin(r, qMin(g, b));
        const float md = r + g + b - mx - mn;
        float w[9] = {0};
        if (r == mx) w[0] = mx - md;            // reds
        if (b == mn) w[1] = md - mn;            // yellows
        if (g == mx) w[2] = mx - md;            // greens
        if (r == mn) w[3] = md - mn;            // cyans
        if (b == mx) w[4] = mx - md;            // blues
        if (g == mn) w[5] = md - mn;            // magentas
        if (mn > 0.5f) w[6] = (mn - 0.5f) * 2.f; // whites
        w[7] = qMax(0.f, 1.f - (std::fabs(mx - 0.5f) + std::fabs(mn - 0.5f))); // neutrals
        if (mx < 0.5f) w[8] = (0.5f - mx) * 2.f; // blacks

        float c = 1.f - r, m = 1.f - g, y = 1.f - b;
        float dc = 0.f, dm = 0.f, dy = 0.f;
        for (int i = 0; i < 9; i++) {
            if (!any[i] || w[i] <= 0.f) continue;
            const float k = adj[i][3];
            const float bc = relative ? c : 1.f;
            const float bm = relative ? m : 1.f;
            const float by = relative ? y : 1.f;
            dc += w[i] * bc * (adj[i][0] + k);
            dm += w[i] * bm * (adj[i][1] + k);
            dy += w[i] * by * (adj[i][2] + k);
        }
        c = clamp01(c + dc);
        m = clamp01(m + dm);
        y = clamp01(y + dy);
        r = 1.f - c; g = 1.f - m; b = 1.f - y;
        if (linear) { r = srgbToLinear(r); g = srgbToLinear(g); b = srgbToLinear(b); }
    }
};
}

IsAdjustmentFilter::PixelOp *IsSelectiveColorFilter::createOp(const KisFilterConfigurationSP c) const
{
    SelectiveColorOp *op = new SelectiveColorOp;
    const char *comp[4] = {"_cyan", "_magenta", "_yellow", "_black"};
    for (int i = 0; i < 9; i++) {
        op->any[i] = false;
        for (int j = 0; j < 4; j++) {
            op->adj[i][j] = c->getInt(QString::fromLatin1(kSelectiveRanges[i]) + QString::fromLatin1(comp[j]), 0) / 100.f;
            if (op->adj[i][j] != 0.f) op->any[i] = true;
        }
    }
    op->relative = c->getInt("method", 0) == 0;
    return op;
}

#include "IsAdjustmentFilters.moc"
