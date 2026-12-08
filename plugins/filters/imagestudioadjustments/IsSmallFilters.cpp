/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "IsSmallFilters.h"
#include "IsBlurKernels.h"
#include "IsFieldsWidget.h"

#include <QDataStream>
#include <QFile>
#include <QFileDialog>
#include <QGridLayout>
#include <QIntValidator>
#include <QLineEdit>
#include <QPushButton>
#include <QRandomGenerator>
#include <QtMath>

#include <cmath>

#include <filter/kis_filter_category_ids.h>
#include <KisViewManager.h>
#include <kis_canvas_resource_provider.h>

using namespace IsFields;
using Planes = IsPlaneFilter::Planes;
using IsBlurKernels::clamp16;

namespace {

// ------------------------------------------------------------------ randomness

inline quint32 hash3(int x, int y, quint32 seed)
{
    quint32 h = seed * 0x9E3779B9u ^ quint32(x) * 0x85EBCA6Bu ^ quint32(y) * 0xC2B2AE35u;
    h ^= h >> 16; h *= 0x7FEB352Du;
    h ^= h >> 15; h *= 0x846CA68Bu;
    h ^= h >> 16;
    return h;
}

inline double unit(quint32 h) { return (h & 0xFFFFFFu) / double(0x1000000); }

inline int floorDiv(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }

/// gradient noise, about -0.7..0.7
inline double perlin(double x, double y, quint32 seed)
{
    static const double gx[8] = {1, -1, 0, 0, 0.7071, -0.7071, 0.7071, -0.7071};
    static const double gy[8] = {0, 0, 1, -1, 0.7071, 0.7071, -0.7071, -0.7071};
    const double fx = std::floor(x), fy = std::floor(y);
    const int ix = int(fx), iy = int(fy);
    const double dx = x - fx, dy = y - fy;
    auto g = [&](int cx, int cy, double ox, double oy) {
        const quint32 h = hash3(cx, cy, seed) & 7u;
        return gx[h] * ox + gy[h] * oy;
    };
    auto fade = [](double t) { return t * t * t * (t * (t * 6 - 15) + 10); };
    const double u = fade(dx), v = fade(dy);
    const double n00 = g(ix, iy, dx, dy), n10 = g(ix + 1, iy, dx - 1, dy);
    const double n01 = g(ix, iy + 1, dx, dy - 1), n11 = g(ix + 1, iy + 1, dx - 1, dy - 1);
    const double a = n00 + u * (n10 - n00);
    const double b = n01 + u * (n11 - n01);
    return a + v * (b - a);
}

inline double fbm(double x, double y, int octaves, quint32 seed)
{
    double sum = 0, amp = 1, norm = 0;
    for (int o = 0; o < octaves; ++o) {
        sum += amp * perlin(x, y, seed + quint32(o) * 1013u);
        norm += amp;
        amp *= 0.5;
        x *= 2.0;
        y *= 2.0;
    }
    return sum / norm;
}

// ------------------------------------------------------------------ colours

struct Rgb16 { quint16 b, g, r; };

inline Rgb16 colorOf(const KisFilterConfigurationSP config, const char *key, const QColor &def)
{
    QColor c(config ? config->getString(key, def.name()) : def.name());
    if (!c.isValid()) c = def;
    const QRgba64 v = c.rgba64();
    return {v.blue(), v.green(), v.red()};
}

inline double lum(const Planes &p, size_t i)
{
    return 0.299 * p.c[2][i] + 0.587 * p.c[1][i] + 0.114 * p.c[0][i];
}

inline void copyPixel(const Planes &in, size_t si, Planes &out, size_t oi)
{
    for (int c = 0; c < 4; ++c) out.c[c][oi] = in.c[c][si];
}

void rgbToHsv(double r, double g, double b, double &h, double &s, double &v)
{
    const double mx = std::max({r, g, b}), mn = std::min({r, g, b}), d = mx - mn;
    v = mx;
    s = mx > 0 ? d / mx : 0;
    if (d <= 0) { h = 0; return; }
    if (mx == r) h = std::fmod((g - b) / d + 6.0, 6.0);
    else if (mx == g) h = (b - r) / d + 2.0;
    else h = (r - g) / d + 4.0;
    h /= 6.0;
}

void hsvToRgb(double h, double s, double v, double &r, double &g, double &b)
{
    h = std::fmod(h, 1.0) * 6.0;
    const int i = int(h) % 6;
    const double f = h - std::floor(h);
    const double p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f));
    switch (i) {
    case 0: r = v; g = t; b = p; break;
    case 1: r = q; g = v; b = p; break;
    case 2: r = p; g = v; b = t; break;
    case 3: r = p; g = q; b = v; break;
    case 4: r = t; g = p; b = v; break;
    default: r = v; g = p; b = q; break;
    }
}

void rgbToHsl(double r, double g, double b, double &h, double &s, double &l)
{
    double sv, v;
    rgbToHsv(r, g, b, h, sv, v);
    const double mx = std::max({r, g, b}), mn = std::min({r, g, b});
    l = (mx + mn) / 2.0;
    const double d = mx - mn;
    s = (d <= 0) ? 0 : d / (1.0 - std::abs(2.0 * l - 1.0));
}

void hslToRgb(double h, double s, double l, double &r, double &g, double &b)
{
    const double v = l + s * std::min(l, 1.0 - l);
    const double sv = v > 0 ? 2.0 * (1.0 - l / v) : 0;
    hsvToRgb(h, sv, v, r, g, b);
}

// ------------------------------------------------------------------ dialogs

/// Fibers: Variance, Strength and Randomize; paints with the canvas colours
class IsFibersWidget : public IsFieldsWidget
{
public:
    IsFibersWidget(QWidget *parent, const QString &filterId)
        : IsFieldsWidget(parent, filterId,
              {{"variance", i18n("Variance"), QString(), 1, 64, 0, 1.0, 16, true},
               {"strength", i18n("Strength"), QString(), 1, 64, 0, 1.0, 4, true}})
    {
        QPushButton *randomize = new QPushButton(i18n("Randomize"), this);
        // the PS dialog shell puts it in the button column
        randomize->setProperty("imagestudioDialogButton", true);
        mainLayout()->insertWidget(mainLayout()->count() - 1, randomize);
        connect(randomize, &QPushButton::clicked, this, [this]() {
            m_seed = int(QRandomGenerator::global()->bounded(1, 1 << 30));
            Q_EMIT sigConfigurationItemChanged();
        });
    }

    void setView(KisViewManager *view) override { m_view = view; }

    void setConfiguration(const KisPropertiesConfigurationSP config) override
    {
        IsFieldsWidget::setConfiguration(config);
        m_seed = config->getInt("seed", m_seed);
    }

    KisPropertiesConfigurationSP configuration() const override
    {
        KisPropertiesConfigurationSP config = IsFieldsWidget::configuration();
        config->setProperty("seed", m_seed);
        if (m_view && m_view->canvasResourceProvider()) {
            config->setProperty("is_fg", m_view->canvasResourceProvider()->fgColor().toQColor().name());
            config->setProperty("is_bg", m_view->canvasResourceProvider()->bgColor().toQColor().name());
        }
        return config;
    }

private:
    KisViewManager *m_view = nullptr;
    int m_seed = 1;
};

/// Custom: 5 x 5 kernel, Scale, Offset, Load... / Save... (.acf like PS)
class IsCustomKernelWidget : public KisConfigWidget
{
public:
    IsCustomKernelWidget(QWidget *parent, const QString &filterId)
        : KisConfigWidget(parent)
        , m_filterId(filterId)
    {
        QVBoxLayout *l = new QVBoxLayout(this);
        l->setContentsMargins(0, 0, 0, 0);
        l->setSpacing(8);
        QGridLayout *grid = new QGridLayout();
        grid->setSpacing(3);
        for (int i = 0; i < 25; ++i) {
            QLineEdit *e = new QLineEdit(this);
            e->setValidator(new QIntValidator(-999, 999, e));
            e->setAlignment(Qt::AlignRight);
            e->setFixedWidth(44);
            grid->addWidget(e, i / 5, i % 5);
            m_cells << e;
            connect(e, &QLineEdit::textEdited, this, [this]() { Q_EMIT sigConfigurationItemChanged(); });
        }
        l->addLayout(grid);
        auto row = [this, l](const QString &label, QLineEdit *&edit, int lo, int hi) {
            QHBoxLayout *r = new QHBoxLayout();
            QLabel *lab = new QLabel(label, this);
            lab->setMinimumWidth(50);
            lab->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
            edit = new QLineEdit(this);
            edit->setValidator(new QIntValidator(lo, hi, edit));
            edit->setAlignment(Qt::AlignRight);
            edit->setFixedWidth(60);
            lab->setBuddy(edit);
            r->addWidget(lab);
            r->addWidget(edit);
            r->addStretch(1);
            l->addLayout(r);
            connect(edit, &QLineEdit::textEdited, this, [this]() { Q_EMIT sigConfigurationItemChanged(); });
        };
        row(i18n("Scale:"), m_scale, 1, 9999);
        row(i18n("Offset:"), m_offset, -9999, 9999);
        QPushButton *load = new QPushButton(i18n("Load..."), this);
        QPushButton *save = new QPushButton(i18n("Save..."), this);
        load->setProperty("imagestudioDialogButton", true);
        save->setProperty("imagestudioDialogButton", true);
        l->addWidget(load);
        l->addWidget(save);
        l->addStretch(1);
        connect(load, &QPushButton::clicked, this, &IsCustomKernelWidget::loadAcf);
        connect(save, &QPushButton::clicked, this, &IsCustomKernelWidget::saveAcf);
    }

    void setConfiguration(const KisPropertiesConfigurationSP config) override
    {
        for (int i = 0; i < 25; ++i) {
            const int v = config->getInt(QString("k%1").arg(i), 0);
            m_cells[i]->setText(v ? QString::number(v) : QString());
        }
        m_scale->setText(QString::number(config->getInt("scale", 1)));
        const int off = config->getInt("offset", 0);
        m_offset->setText(off ? QString::number(off) : QString());
    }

    KisPropertiesConfigurationSP configuration() const override
    {
        KisFilterConfigurationSP config = new KisFilterConfiguration(m_filterId, 1, KisGlobalResourcesInterface::instance());
        for (int i = 0; i < 25; ++i) config->setProperty(QString("k%1").arg(i), m_cells[i]->text().toInt());
        config->setProperty("scale", qMax(1, m_scale->text().toInt()));
        config->setProperty("offset", m_offset->text().toInt());
        return config;
    }

private:
    // PS .acf: 25 kernel values, scale, offset; 16-bit big-endian
    void loadAcf()
    {
        const QString path = QFileDialog::getOpenFileName(this, i18n("Load"), QString(), i18n("Custom Filter (*.acf)"));
        if (path.isEmpty()) return;
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) return;
        QDataStream ds(&f);
        ds.setByteOrder(QDataStream::BigEndian);
        qint16 v[27] = {};
        for (int i = 0; i < 27 && !ds.atEnd(); ++i) ds >> v[i];
        for (int i = 0; i < 25; ++i) m_cells[i]->setText(v[i] ? QString::number(v[i]) : QString());
        m_scale->setText(QString::number(qMax<qint16>(1, v[25])));
        m_offset->setText(v[26] ? QString::number(v[26]) : QString());
        Q_EMIT sigConfigurationItemChanged();
    }

    void saveAcf()
    {
        QString path = QFileDialog::getSaveFileName(this, i18n("Save"), QString(), i18n("Custom Filter (*.acf)"));
        if (path.isEmpty()) return;
        if (!path.endsWith(QLatin1String(".acf"), Qt::CaseInsensitive)) path += QLatin1String(".acf");
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly)) return;
        QDataStream ds(&f);
        ds.setByteOrder(QDataStream::BigEndian);
        for (int i = 0; i < 25; ++i) ds << qint16(m_cells[i]->text().toInt());
        ds << qint16(qMax(1, m_scale->text().toInt())) << qint16(m_offset->text().toInt());
    }

    QString m_filterId;
    QList<QLineEdit *> m_cells;
    QLineEdit *m_scale = nullptr;
    QLineEdit *m_offset = nullptr;
};

inline int lodScale() { return 1 << IsPlaneFilter::context().lod; }

} // namespace

// ================================================================== registration

KoID IsSmallFilter::idFor(Kind kind)
{
    switch (kind) {
    case Despeckle: return KoID("is_despeckle", i18n("Despeckle"));
    case Facet: return KoID("is_facet", i18n("Facet"));
    case Fragment: return KoID("is_fragment", i18n("Fragment"));
    case Mezzotint: return KoID("is_mezzotint", i18n("Mezzotint"));
    case Clouds: return KoID("is_clouds", i18n("Clouds"));
    case DifferenceClouds: return KoID("is_difference_clouds", i18n("Difference Clouds"));
    case Fibers: return KoID("is_fibers", i18n("Fibers"));
    case Diffuse: return KoID("is_diffuse", i18n("Diffuse"));
    case Solarize: return KoID("is_solarize", i18n("Solarize"));
    case Tiles: return KoID("is_tiles", i18n("Tiles"));
    case TraceContour: return KoID("is_trace_contour", i18n("Trace Contour"));
    case Wind: return KoID("is_wind", i18n("Wind"));
    case DeInterlace: return KoID("is_deinterlace", i18n("De-Interlace"));
    case NtscColors: return KoID("is_ntsc_colors", i18n("NTSC Colors"));
    case Custom: return KoID("is_custom", i18n("Custom"));
    case HsbHsl: return KoID("is_hsb_hsl", i18n("HSB/HSL"));
    }
    return KoID();
}

QList<IsSmallFilter::Kind> IsSmallFilter::all()
{
    return {Despeckle, Facet, Fragment, Mezzotint, Clouds, DifferenceClouds, Fibers,
            Diffuse, Solarize, Tiles, TraceContour, Wind, DeInterlace, NtscColors, Custom, HsbHsl};
}

namespace {
QString entryFor(IsSmallFilter::Kind k)
{
    switch (k) {
    case IsSmallFilter::Despeckle: return i18n("D&especkle");
    case IsSmallFilter::Facet: return i18n("&Facet");
    case IsSmallFilter::Fragment: return i18n("F&ragment");
    case IsSmallFilter::Mezzotint: return i18n("M&ezzotint...");
    case IsSmallFilter::Clouds: return i18n("&Clouds");
    case IsSmallFilter::DifferenceClouds: return i18n("&Difference Clouds");
    case IsSmallFilter::Fibers: return i18n("F&ibers...");
    case IsSmallFilter::Diffuse: return i18n("&Diffuse...");
    case IsSmallFilter::Solarize: return i18n("&Solarize");
    case IsSmallFilter::Tiles: return i18n("&Tiles...");
    case IsSmallFilter::TraceContour: return i18n("T&race Contour...");
    case IsSmallFilter::Wind: return i18n("&Wind...");
    case IsSmallFilter::DeInterlace: return i18n("&De-Interlace...");
    case IsSmallFilter::NtscColors: return i18n("&NTSC Colors");
    case IsSmallFilter::Custom: return i18n("&Custom...");
    case IsSmallFilter::HsbHsl: return i18n("&HSB/HSL...");
    }
    return QString();
}

KoID categoryFor(IsSmallFilter::Kind k)
{
    switch (k) {
    case IsSmallFilter::Despeckle: return FiltersCategoryEnhanceId;
    case IsSmallFilter::Clouds:
    case IsSmallFilter::DifferenceClouds:
    case IsSmallFilter::Fibers: return FiltersCategoryMapId;
    case IsSmallFilter::TraceContour: return FiltersCategoryEdgeDetectionId;
    case IsSmallFilter::NtscColors:
    case IsSmallFilter::DeInterlace:
    case IsSmallFilter::Custom:
    case IsSmallFilter::HsbHsl: return FiltersCategoryOtherId;
    default: return FiltersCategoryArtisticId;
    }
}
} // namespace

IsSmallFilter::IsSmallFilter(Kind kind)
    : IsPlaneFilter(idFor(kind), categoryFor(kind), entryFor(kind))
    , m_kind(kind)
{
    switch (kind) {
    case Despeckle: case Facet: case Fragment: case Clouds: case DifferenceClouds:
    case Solarize: case NtscColors:
        setShowConfigurationWidget(false);
        break;
    default:
        break;
    }
    if (kind == Tiles) {
        // tile size and placement depend on the whole image
        setSupportsThreading(false);
    }
}

KisFilterConfigurationSP IsSmallFilter::defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const
{
    KisFilterConfigurationSP config = factoryConfiguration(resourcesInterface);
    switch (m_kind) {
    case Mezzotint: config->setProperty("type", 0); break;
    case Fibers: config->setProperty("variance", 16); config->setProperty("strength", 4); config->setProperty("seed", 1); break;
    case Diffuse: config->setProperty("mode", 0); break;
    case Tiles: config->setProperty("tiles", 10); config->setProperty("offset", 10); config->setProperty("fill", 0); break;
    case TraceContour: config->setProperty("level", 128); config->setProperty("edge", 0); break;
    case Wind: config->setProperty("method", 0); config->setProperty("direction", 0); break;
    case DeInterlace: config->setProperty("eliminate", 0); config->setProperty("create", 1); break;
    case Custom: {
        static const int def[25] = {0, 0, 0, 0, 0, 0, 0, -1, 0, 0, 0, -1, 5, -1, 0, 0, 0, -1, 0, 0, 0, 0, 0, 0, 0};
        for (int i = 0; i < 25; ++i) config->setProperty(QString("k%1").arg(i), def[i]);
        config->setProperty("scale", 1);
        config->setProperty("offset", 0);
        break;
    }
    case HsbHsl: config->setProperty("input", 0); config->setProperty("order", 1); break;
    default: break;
    }
    return config;
}

KisConfigWidget *IsSmallFilter::createConfigurationWidget(QWidget *parent, const KisPaintDeviceSP, bool) const
{
    const QString id = this->id();
    switch (m_kind) {
    case Mezzotint:
        return new IsFieldsWidget(parent, id, {},
            {{"type", i18n("Type:"), {i18n("Fine Dots"), i18n("Medium Dots"), i18n("Grainy Dots"), i18n("Coarse Dots"),
                                      i18n("Short Lines"), i18n("Medium Lines"), i18n("Long Lines"),
                                      i18n("Short Strokes"), i18n("Medium Strokes"), i18n("Long Strokes")}, 0}});
    case Fibers:
        return new IsFibersWidget(parent, id);
    case Diffuse:
        return new IsFieldsWidget(parent, id, {},
            {{"mode", i18n("Mode"), {i18n("Normal"), i18n("Darken Only"), i18n("Lighten Only"), i18n("Anisotropic")}, 0, true}});
    case Tiles:
        return new IsFieldsWidget(parent, id,
            {{"tiles", i18n("Number Of Tiles:"), QString(), 1, 99, 0, 1.0, 10, false},
             {"offset", i18n("Maximum Offset:"), i18n("%"), 1, 99, 0, 1.0, 10, false}},
            {{"fill", i18n("Fill Empty Area With:"), {i18n("Background Color"), i18n("Foreground Color"),
                                                      i18n("Inverse Image"), i18n("Unaltered Image")}, 0, true}});
    case TraceContour:
        return new IsFieldsWidget(parent, id,
            {{"level", i18n("Level:"), QString(), 0, 255, 0, 1.0, 128, true}},
            {{"edge", i18n("Edge"), {i18n("Lower"), i18n("Upper")}, 0, true}});
    case Wind:
        return new IsFieldsWidget(parent, id, {},
            {{"method", i18n("Method"), {i18n("Wind"), i18n("Blast"), i18n("Stagger")}, 0, true},
             {"direction", i18n("Direction"), {i18n("From the Right"), i18n("From the Left")}, 0, true}});
    case DeInterlace:
        return new IsFieldsWidget(parent, id, {},
            {{"eliminate", i18n("Eliminate:"), {i18n("Odd Fields"), i18n("Even Fields")}, 0, true},
             {"create", i18n("Create New Fields by:"), {i18n("Duplication"), i18n("Interpolation")}, 1, true}});
    case Custom:
        return new IsCustomKernelWidget(parent, id);
    case HsbHsl:
        return new IsFieldsWidget(parent, id, {},
            {{"input", i18n("Input Mode:"), {i18n("RGB"), i18n("HSB"), i18n("HSL")}, 0, true},
             {"order", i18n("Row Order:"), {i18n("RGB"), i18n("HSB"), i18n("HSL")}, 1, true}});
    default:
        return nullptr;
    }
}

bool IsSmallFilter::needsTransparentPixels(const KisFilterConfigurationSP, const KoColorSpace *) const
{
    // generators fill empty layers too
    return m_kind == Clouds || m_kind == DifferenceClouds || m_kind == Fibers;
}

bool IsSmallFilter::supportsLevelOfDetail(const KisFilterConfigurationSP, int) const
{
    switch (m_kind) {
    case Solarize: case NtscColors: case HsbHsl: case Clouds: case DifferenceClouds: case Fibers:
        return true;
    default:
        return false;
    }
}

int IsSmallFilter::border(const KisFilterConfigurationSP config) const
{
    switch (m_kind) {
    case Despeckle: case Facet: case Custom: return 2;
    case Fragment: return 4;
    case Diffuse: case TraceContour: case DeInterlace: return 1;
    case Wind: return config && config->getInt("method", 0) == 1 ? 41 : 31;
    case Tiles: return 1024;   // read as the whole image (one job)
    default: return 0;
    }
}

QRect IsSmallFilter::inputRect(const QRect &applyRect, const QRect &canvas, const KisFilterConfigurationSP config, int lod) const
{
    if (m_kind == Tiles) {
        // tiles move pixels by up to a tile: read the image (edges repeat)
        return canvas.isEmpty() ? applyRect.adjusted(-256, -256, 256, 256) : (canvas | applyRect);
    }
    return IsPlaneFilter::inputRect(applyRect, canvas, config, lod);
}

// ================================================================== the pixels

void IsSmallFilter::run(const Planes &in, Planes &out, int b, const KisFilterConfigurationSP config) const
{
    const RunContext &ctx = context();
    const int W = out.w, H = out.h;
    // in-plane index of out pixel (x, y), and a neighbour (dx, dy) of it
    const int bx = out.ox - in.ox, by = out.oy - in.oy;
    auto ii = [&](int x, int y, int dx = 0, int dy = 0) {
        return size_t(y + by + dy) * in.w + (x + bx + dx);
    };
    auto oi = [&](int x, int y) { return size_t(y) * W + x; };

    switch (m_kind) {

    case Despeckle:
        IsBlurKernels::surfaceBlur(in, out, b, 2, 2.5 * 12);
        return;

    case Facet: {
        // Kuwahara: the mean of the calmest of four 3 x 3 quadrants
        static const int qx[4] = {-2, 0, -2, 0}, qy[4] = {-2, -2, 0, 0};
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x < W; ++x) {
                double best = 1e300, mean[4] = {0, 0, 0, 0};
                for (int q = 0; q < 4; ++q) {
                    double s[4] = {0, 0, 0, 0}, sl = 0, sl2 = 0;
                    for (int dy = 0; dy < 3; ++dy) {
                        for (int dx = 0; dx < 3; ++dx) {
                            const size_t i = ii(x, y, qx[q] + dx, qy[q] + dy);
                            for (int c = 0; c < 4; ++c) s[c] += in.c[c][i];
                            const double L = lum(in, i);
                            sl += L;
                            sl2 += L * L;
                        }
                    }
                    const double var = sl2 / 9.0 - (sl / 9.0) * (sl / 9.0);
                    if (var < best) {
                        best = var;
                        for (int c = 0; c < 4; ++c) mean[c] = s[c] / 9.0;
                    }
                }
                for (int c = 0; c < 4; ++c) out.c[c][oi(x, y)] = clamp16(mean[c]);
            }
        }
        return;
    }

    case Fragment: {
        static const int ox[4] = {-4, 4, -4, 4}, oy[4] = {-4, -4, 4, 4};
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x < W; ++x) {
                double s[3] = {0, 0, 0}, sa = 0;
                for (int k = 0; k < 4; ++k) {
                    const size_t i = ii(x, y, ox[k], oy[k]);
                    const double a = in.c[3][i];
                    for (int c = 0; c < 3; ++c) s[c] += in.c[c][i] * a;
                    sa += a;
                }
                const size_t o = oi(x, y);
                for (int c = 0; c < 3; ++c) out.c[c][o] = sa > 0 ? clamp16(s[c] / sa) : 0;
                out.c[3][o] = clamp16(sa / 4.0);
            }
        }
        return;
    }

    case Mezzotint: {
        const int type = qBound(0, config ? config->getInt("type", 0) : 0, 9);
        for (int y = 0; y < H; ++y) {
            const int Y = out.oy + y;
            for (int x = 0; x < W; ++x) {
                const int X = out.ox + x;
                double n;
                switch (type) {
                case 0: n = unit(hash3(X, Y, 11)); break;
                case 1: n = unit(hash3(floorDiv(X, 2), floorDiv(Y, 2), 12)); break;
                case 2: n = 0.5 * (unit(hash3(X, Y, 13)) + unit(hash3(floorDiv(X, 2), floorDiv(Y, 2), 14))); break;
                case 3: n = unit(hash3(floorDiv(X, 3), floorDiv(Y, 3), 15)); break;
                case 4: case 5: case 6: {
                    const int L = type == 4 ? 4 : type == 5 ? 8 : 16;
                    const int shift = int(hash3(0, Y, 16) % quint32(L));
                    n = unit(hash3(floorDiv(X + shift, L), Y, 17));
                    break;
                }
                default: {
                    const int L = type == 7 ? 4 : type == 8 ? 8 : 16;
                    const int u = X + Y, v = X - Y;
                    const int shift = int(hash3(v, 0, 18) % quint32(L));
                    n = unit(hash3(floorDiv(u + shift, L), v, 19));
                    break;
                }
                }
                const size_t i = ii(x, y), o = oi(x, y);
                const double t = n * 65535.0;
                for (int c = 0; c < 3; ++c) out.c[c][o] = in.c[c][i] > t ? 65535 : 0;
                out.c[3][o] = in.c[3][i];
            }
        }
        return;
    }

    case Clouds:
    case DifferenceClouds:
    case Fibers: {
        const Rgb16 fg = colorOf(config, "is_fg", Qt::black);
        const Rgb16 bg = colorOf(config, "is_bg", Qt::white);
        const quint32 seed = quint32(config ? config->getInt(m_kind == Fibers ? "seed" : "is_seed", 1) : 1);
        const bool strong = config && config->getBool("is_alt", false);
        const double ls = lodScale();
        const double variance = config ? config->getInt("variance", 16) : 16;
        const double strength = config ? config->getInt("strength", 4) : 4;
        for (int y = 0; y < H; ++y) {
            const double Y = (out.oy + y + 0.5) * ls;
            for (int x = 0; x < W; ++x) {
                const double X = (out.ox + x + 0.5) * ls;
                double v;
                if (m_kind == Fibers) {
                    // thin threads across, long or short streaks down (Variance), contrast (Strength)
                    const double f = fbm(X / 3.0, Y * variance / 2400.0, 3, seed);
                    const double weave = fbm(X / 40.0, Y / 40.0, 2, seed + 77);
                    v = 0.5 + (f * 1.6 + weave * 0.4) * (0.5 + strength / 10.0);
                } else {
                    v = 0.5 + fbm(X / 256.0, Y / 256.0, 8, seed) * 1.3;
                    if (strong) v = 0.5 + (v - 0.5) * 2.2;
                }
                v = qBound(0.0, v, 1.0);
                const quint16 cb = clamp16(fg.b + (double(bg.b) - fg.b) * v);
                const quint16 cg = clamp16(fg.g + (double(bg.g) - fg.g) * v);
                const quint16 cr = clamp16(fg.r + (double(bg.r) - fg.r) * v);
                const size_t o = oi(x, y);
                if (m_kind == DifferenceClouds) {
                    const size_t i = ii(x, y);
                    if (in.c[3][i] == 0) {
                        // nothing to blend with: the clouds themselves
                        out.c[0][o] = cb; out.c[1][o] = cg; out.c[2][o] = cr; out.c[3][o] = 65535;
                    } else {
                        out.c[0][o] = quint16(std::abs(int(in.c[0][i]) - cb));
                        out.c[1][o] = quint16(std::abs(int(in.c[1][i]) - cg));
                        out.c[2][o] = quint16(std::abs(int(in.c[2][i]) - cr));
                        out.c[3][o] = in.c[3][i];
                    }
                } else {
                    out.c[0][o] = cb; out.c[1][o] = cg; out.c[2][o] = cr; out.c[3][o] = 65535;
                }
            }
        }
        return;
    }

    case Diffuse: {
        const int mode = qBound(0, config ? config->getInt("mode", 0) : 0, 3);
        static const int nx[8] = {-1, 0, 1, -1, 1, -1, 0, 1}, ny[8] = {-1, -1, -1, 0, 0, 1, 1, 1};
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x < W; ++x) {
                const size_t i = ii(x, y), o = oi(x, y);
                const quint32 h = hash3(out.ox + x, out.oy + y, 21);
                size_t src = i;
                if (mode == 3) {
                    // Anisotropic: the neighbour that differs least (random among ties)
                    double best = 1e300;
                    for (int k = 0; k < 8; ++k) {
                        const int kk = (k + int(h & 7)) & 7;
                        const size_t j = ii(x, y, nx[kk], ny[kk]);
                        double d = 0;
                        for (int c = 0; c < 3; ++c) d += std::abs(int(in.c[c][j]) - int(in.c[c][i]));
                        if (d < best) { best = d; src = j; }
                    }
                } else {
                    const int k = int(h % 9u);
                    const size_t j = k == 8 ? i : ii(x, y, nx[k], ny[k]);
                    if (mode == 0 || (mode == 1 && lum(in, j) < lum(in, i)) || (mode == 2 && lum(in, j) > lum(in, i))) src = j;
                }
                copyPixel(in, src, out, o);
            }
        }
        return;
    }

    case Solarize:
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x < W; ++x) {
                const size_t i = ii(x, y), o = oi(x, y);
                for (int c = 0; c < 3; ++c) {
                    const quint16 v = in.c[c][i];
                    out.c[c][o] = v > 32767 ? quint16(65535 - v) : v;
                }
                out.c[3][o] = in.c[3][i];
            }
        }
        return;

    case Tiles: {
        const QRect canvas = !ctx.canvas.isEmpty() ? ctx.canvas : QRect(in.ox, in.oy, in.w, in.h);
        const int n = qBound(1, config ? config->getInt("tiles", 10) : 10, 99);
        const double tile = std::max(1.0, std::min(canvas.width(), canvas.height()) / double(n));
        const double maxShift = tile * qBound(1, config ? config->getInt("offset", 10) : 10, 99) / 100.0;
        const int fill = qBound(0, config ? config->getInt("fill", 0) : 0, 3);
        const Rgb16 fillColor = colorOf(config, fill == 1 ? "is_fg" : "is_bg", fill == 1 ? Qt::black : Qt::white);
        auto edge = [&](int t, int origin) { return origin + int(std::floor(t * tile)); };
        IsPlaneFilter::parallelFor(H, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                const int Y = out.oy + y;
                for (int x = 0; x < W; ++x) {
                    const int X = out.ox + x;
                    const int tx = int(std::floor((X - canvas.x()) / tile));
                    const int ty = int(std::floor((Y - canvas.y()) / tile));
                    bool hit = false;
                    int sx = 0, sy = 0;
                    // later tiles (row by row) lie on top, like PS
                    for (int j = ty - 1; j <= ty + 1; ++j) {
                        for (int k = tx - 1; k <= tx + 1; ++k) {
                            const int dx = int(std::lround((unit(hash3(k, j, 31)) * 2 - 1) * maxShift));
                            const int dy = int(std::lround((unit(hash3(k, j, 32)) * 2 - 1) * maxShift));
                            const int l = edge(k, canvas.x()) + dx, r = edge(k + 1, canvas.x()) + dx;
                            const int t = edge(j, canvas.y()) + dy, bt = edge(j + 1, canvas.y()) + dy;
                            if (X >= l && X < r && Y >= t && Y < bt) {
                                hit = true;
                                sx = X - dx;
                                sy = Y - dy;
                            }
                        }
                    }
                    const size_t o = oi(x, y);
                    if (hit) {
                        sx = qBound(in.ox, sx, in.ox + in.w - 1);
                        sy = qBound(in.oy, sy, in.oy + in.h - 1);
                        copyPixel(in, size_t(sy - in.oy) * in.w + (sx - in.ox), out, o);
                    } else if (fill <= 1) {
                        out.c[0][o] = fillColor.b; out.c[1][o] = fillColor.g; out.c[2][o] = fillColor.r; out.c[3][o] = 65535;
                    } else {
                        const size_t i = ii(x, y);
                        for (int c = 0; c < 3; ++c) out.c[c][o] = fill == 2 ? quint16(65535 - in.c[c][i]) : in.c[c][i];
                        out.c[3][o] = in.c[3][i];
                    }
                }
            }
        }, 16);
        return;
    }

    case TraceContour: {
        const int L = qBound(0, config ? config->getInt("level", 128) : 128, 255) * 257;
        const bool upper = config && config->getInt("edge", 0) == 1;
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x < W; ++x) {
                const size_t i = ii(x, y), r = ii(x, y, 1, 0), d = ii(x, y, 0, 1), o = oi(x, y);
                for (int c = 0; c < 3; ++c) {
                    const int v = in.c[c][i];
                    const bool mark = upper ? (v >= L && (in.c[c][r] < L || in.c[c][d] < L))
                                            : (v < L && (in.c[c][r] >= L || in.c[c][d] >= L));
                    out.c[c][o] = mark ? 0 : 65535;
                }
                out.c[3][o] = in.c[3][i];
            }
        }
        return;
    }

    case Wind: {
        const int method = qBound(0, config ? config->getInt("method", 0) : 0, 2);
        const int dir = (config && config->getInt("direction", 0) == 1) ? -1 : 1;   // upwind side
        const int maxLen = method == 1 ? 40 : 30;
        for (int y = 0; y < H; ++y) {
            const int Y = out.oy + y;
            for (int x = 0; x < W; ++x) {
                const size_t i = ii(x, y), o = oi(x, y);
                if (method == 2) {
                    // Stagger: rows broken into segments, each pushed along
                    const int X = out.ox + x;
                    const int seg = floorDiv(X, 24);
                    const int shift = int(hash3(seg, Y, 41) % 24u);
                    copyPixel(in, ii(x, y, -dir * shift, 0), out, o);
                    continue;
                }
                double px[4] = {double(in.c[0][i]), double(in.c[1][i]), double(in.c[2][i]), double(in.c[3][i])};
                double pl = lum(in, i);
                const double thr = method == 1 ? 2600 : 5200;
                for (int k = 1; k < maxLen; ++k) {
                    const size_t s = ii(x, y, dir * k, 0);
                    const size_t s2 = ii(x, y, dir * (k + 1), 0);
                    const double ls = lum(in, s);
                    if (std::abs(ls - lum(in, s2)) < thr || ls <= pl) continue;
                    // a brighter edge upwind blows a streak this way
                    const int len = (method == 1 ? 12 : 4) + int(hash3(out.ox + x + dir * k, Y, 42) % quint32(maxLen - (method == 1 ? 12 : 4)));
                    if (k > len) continue;
                    const double t = 1.0 - double(k) / len;
                    for (int c = 0; c < 4; ++c) px[c] += (in.c[c][s] - px[c]) * t;
                    pl = 0.299 * px[2] + 0.587 * px[1] + 0.114 * px[0];
                }
                for (int c = 0; c < 4; ++c) out.c[c][o] = clamp16(px[c]);
            }
        }
        return;
    }

    case DeInterlace: {
        const bool odd = !(config && config->getInt("eliminate", 0) == 1);
        const bool interp = !(config && config->getInt("create", 1) == 0);
        for (int y = 0; y < H; ++y) {
            const int Y = out.oy + y;
            // PS counts lines from 1: odd lines are rows 0, 2, 4...
            const bool drop = odd ? (Y % 2 == 0) : (Y % 2 != 0);
            for (int x = 0; x < W; ++x) {
                const size_t i = ii(x, y), o = oi(x, y);
                if (!drop) { copyPixel(in, i, out, o); continue; }
                const size_t up = ii(x, y, 0, -1), dn = ii(x, y, 0, 1);
                if (!interp) { copyPixel(in, Y == 0 ? dn : up, out, o); continue; }
                const double a0 = in.c[3][up], a1 = in.c[3][dn], sa = a0 + a1;
                for (int c = 0; c < 3; ++c) out.c[c][o] = sa > 0 ? clamp16((in.c[c][up] * a0 + in.c[c][dn] * a1) / sa) : 0;
                out.c[3][o] = clamp16(sa / 2.0);
            }
        }
        return;
    }

    case NtscColors:
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x < W; ++x) {
                const size_t i = ii(x, y), o = oi(x, y);
                const double r = in.c[2][i] / 65535.0, g = in.c[1][i] / 65535.0, bb = in.c[0][i] / 65535.0;
                const double Yl = 0.299 * r + 0.587 * g + 0.114 * bb;
                double I = 0.596 * r - 0.274 * g - 0.322 * bb;
                double Q = 0.211 * r - 0.523 * g + 0.312 * bb;
                const double C = std::sqrt(I * I + Q * Q);
                // keep the composite signal inside the broadcast range
                const double limit = 1.0;
                if (C > 0 && Yl + C > limit) {
                    const double k = std::max(0.0, (limit - Yl) / C);
                    I *= k;
                    Q *= k;
                }
                out.c[2][o] = clamp16((Yl + 0.956 * I + 0.621 * Q) * 65535.0);
                out.c[1][o] = clamp16((Yl - 0.272 * I - 0.647 * Q) * 65535.0);
                out.c[0][o] = clamp16((Yl - 1.106 * I + 1.703 * Q) * 65535.0);
                out.c[3][o] = in.c[3][i];
            }
        }
        return;

    case Custom: {
        int k[25];
        for (int j = 0; j < 25; ++j) k[j] = config ? config->getInt(QString("k%1").arg(j), j == 12 ? 1 : 0) : (j == 12 ? 1 : 0);
        const double scale = qMax(1, config ? config->getInt("scale", 1) : 1);
        const double offset = (config ? config->getInt("offset", 0) : 0) * 257.0;
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x < W; ++x) {
                const size_t o = oi(x, y);
                double s[3] = {0, 0, 0};
                for (int j = 0; j < 25; ++j) {
                    if (!k[j]) continue;
                    const size_t n = ii(x, y, j % 5 - 2, j / 5 - 2);
                    for (int c = 0; c < 3; ++c) s[c] += k[j] * double(in.c[c][n]);
                }
                for (int c = 0; c < 3; ++c) out.c[c][o] = clamp16(s[c] / scale + offset);
                out.c[3][o] = in.c[3][ii(x, y)];
            }
        }
        return;
    }

    case HsbHsl: {
        const int input = qBound(0, config ? config->getInt("input", 0) : 0, 2);
        const int order = qBound(0, config ? config->getInt("order", 1) : 1, 2);
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x < W; ++x) {
                const size_t i = ii(x, y), o = oi(x, y);
                const double c0 = in.c[2][i] / 65535.0, c1 = in.c[1][i] / 65535.0, c2 = in.c[0][i] / 65535.0;
                double r = c0, g = c1, bb = c2;
                if (input == 1) hsvToRgb(c0, c1, c2, r, g, bb);
                else if (input == 2) hslToRgb(c0, c1, c2, r, g, bb);
                double a = r, m = g, z = bb;
                if (order == 1) rgbToHsv(r, g, bb, a, m, z);
                else if (order == 2) rgbToHsl(r, g, bb, a, m, z);
                out.c[2][o] = clamp16(a * 65535.0);
                out.c[1][o] = clamp16(m * 65535.0);
                out.c[0][o] = clamp16(z * 65535.0);
                out.c[3][o] = in.c[3][i];
            }
        }
        return;
    }
    }
}
