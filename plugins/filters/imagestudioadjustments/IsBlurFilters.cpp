/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "IsBlurFilters.h"
#include "IsFieldsWidget.h"
#include "IsBlurKernels.h"

#include <QButtonGroup>
#include <QGroupBox>
#include <QHash>
#include <QImage>
#include <QMouseEvent>
#include <QMutex>
#include <QPainter>
#include <QPainterPath>
#include <QRadioButton>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <mutex>

#include <filter/kis_filter_category_ids.h>
#include <kis_lod_transform.h>

#include <KisShapeLayerUtils.h>
#include <widgets/KisShapeStylePopups.h>

using namespace IsFields;
using Planes = IsPlaneFilter::Planes;

namespace {

inline double lodScaled(double v)
{
    KisLodTransformScalar t(IsPlaneFilter::context().lod);
    return t.scale(v);
}

inline int lodRadius(const KisFilterConfigurationSP config, const char *key, double def, int lod, double minimum = 1.0)
{
    KisLodTransformScalar t(lod);
    const double r = config ? config->getDouble(key, def) : def;
    return std::max(int(minimum), int(std::lround(t.scale(r))));
}

} // namespace

// ================================================================== Average

IsAverageFilter::IsAverageFilter()
    : IsPlaneFilter(id(), FiltersCategoryBlurId, i18n("&Average"))
{
    setShowConfigurationWidget(false);
    // the whole selected area at once
    setSupportsThreading(false);
}

void IsAverageFilter::run(const Planes &in, Planes &out, int, const KisFilterConfigurationSP) const
{
    const RunContext &ctx = context();
    const bool masked = !ctx.mask.empty() && ctx.maskRect == QRect(out.ox, out.oy, out.w, out.h);
    IsBlurKernels::average(in, out, masked ? ctx.mask.data() : nullptr);
}

// ================================================================== Box Blur

IsBoxBlurFilter::IsBoxBlurFilter()
    : IsPlaneFilter(id(), FiltersCategoryBlurId, i18n("Bo&x Blur..."))
{
    // one job split over the cores: the border is read once, not per tile
    setSupportsThreading(false);
}

KisFilterConfigurationSP IsBoxBlurFilter::defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const
{
    KisFilterConfigurationSP config = factoryConfiguration(resourcesInterface);
    config->setProperty("radius", 10);
    return config;
}

KisConfigWidget *IsBoxBlurFilter::createConfigurationWidget(QWidget *parent, const KisPaintDeviceSP, bool) const
{
    return new IsFieldsWidget(parent, id().id(),
        {{"radius", i18n("Radius:"), i18n("Pixels"), 1, 2000, 0, 3.0, 10, true}});
}

int IsBoxBlurFilter::border(const KisFilterConfigurationSP config) const
{
    return borderAt(config, 0);
}

int IsBoxBlurFilter::borderAt(const KisFilterConfigurationSP config, int lod) const
{
    return lodRadius(config, "radius", 10, lod, 0);
}

void IsBoxBlurFilter::run(const Planes &in, Planes &out, int, const KisFilterConfigurationSP config) const
{
    IsBlurKernels::boxBlur(in, out, lodRadius(config, "radius", 10, context().lod, 0));
}

// ================================================================== Radial Blur

namespace {

class IsBlurCenterBox : public QWidget
{
public:
    explicit IsBlurCenterBox(QWidget *parent)
        : QWidget(parent)
    {
        setFixedSize(120, 120);
        setCursor(Qt::CrossCursor);
        setToolTip(i18n("Drag to move the blur centre"));
    }

    QPointF center() const { return m_center; }
    void setCenter(const QPointF &c)
    {
        m_center = QPointF(qBound(0.0, c.x(), 1.0), qBound(0.0, c.y(), 1.0));
        update();
    }
    void setZoom(bool zoom) { m_zoom = zoom; update(); }
    std::function<void()> changed;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.fillRect(rect(), QColor(58, 58, 58));
        p.setPen(QPen(QColor(154, 154, 154), 1));
        const QPointF c(m_center.x() * width(), m_center.y() * height());
        if (m_zoom) {
            for (int i = 0; i < 24; ++i) {
                const qreal a = i * M_PI / 12.0;
                p.drawLine(c + QPointF(std::cos(a), std::sin(a)) * 6, c + QPointF(std::cos(a), std::sin(a)) * 200);
            }
        } else {
            for (int i = 1; i < 18; ++i) p.drawEllipse(c, 6.0 * i, 6.0 * i);
        }
        p.setPen(QPen(QColor(40, 40, 40), 1));
        p.setBrush(Qt::NoBrush);
        p.drawRect(rect().adjusted(0, 0, -1, -1));
    }
    void mousePressEvent(QMouseEvent *e) override { move(e->position()); }
    void mouseMoveEvent(QMouseEvent *e) override { if (e->buttons() & Qt::LeftButton) move(e->position()); }

private:
    void move(const QPointF &pos)
    {
        setCenter(QPointF(pos.x() / width(), pos.y() / height()));
        if (changed) changed();
    }
    QPointF m_center {0.5, 0.5};
    bool m_zoom = false;
};

class IsRadialBlurWidget : public KisConfigWidget
{
public:
    explicit IsRadialBlurWidget(QWidget *parent)
        : KisConfigWidget(parent)
    {
        QHBoxLayout *top = new QHBoxLayout(this);
        top->setContentsMargins(0, 0, 0, 0);
        top->setSpacing(16);

        QVBoxLayout *left = new QVBoxLayout();
        left->setSpacing(12);
        m_amount = new IsPsValueField(i18n("Amount"), QString(), 1, 100, 0, 1.0, this);
        m_amount->setValue(10);
        m_amount->setLabelWidth(56);
        left->addWidget(m_amount);
        connect(m_amount, &IsPsValueField::valueChanged, this, &KisConfigWidget::sigConfigurationItemChanged);

        m_method = new QButtonGroup(this);
        left->addWidget(radioBox(i18n("Blur Method:"), {i18n("Spin"), i18n("Zoom")}, m_method));
        m_quality = new QButtonGroup(this);
        left->addWidget(radioBox(i18n("Quality:"), {i18n("Draft"), i18n("Good"), i18n("Best")}, m_quality));
        m_method->button(0)->setChecked(true);
        m_quality->button(1)->setChecked(true);
        left->addStretch(1);
        top->addLayout(left);

        QVBoxLayout *right = new QVBoxLayout();
        right->setSpacing(4);
        QLabel *cap = new QLabel(i18n("Blur Center"), this);
        cap->setAlignment(Qt::AlignHCenter);
        right->addWidget(cap);
        m_center = new IsBlurCenterBox(this);
        m_center->changed = [this]() { Q_EMIT sigConfigurationItemChanged(); };
        right->addWidget(m_center, 0, Qt::AlignHCenter);
        right->addStretch(1);
        top->addLayout(right);

        connect(m_method, &QButtonGroup::idClicked, this, [this](int id) {
            m_center->setZoom(id == 1);
            Q_EMIT sigConfigurationItemChanged();
        });
        connect(m_quality, &QButtonGroup::idClicked, this, [this](int) { Q_EMIT sigConfigurationItemChanged(); });
    }

    void setConfiguration(const KisPropertiesConfigurationSP config) override
    {
        m_amount->setValue(config->getInt("amount", 10));
        const int method = qBound(0, config->getInt("method", 0), 1);
        m_method->button(method)->setChecked(true);
        m_center->setZoom(method == 1);
        m_quality->button(qBound(0, config->getInt("quality", 1), 2))->setChecked(true);
        m_center->setCenter(QPointF(config->getDouble("center_x", 0.5), config->getDouble("center_y", 0.5)));
    }

    KisPropertiesConfigurationSP configuration() const override
    {
        KisFilterConfigurationSP config = new KisFilterConfiguration(IsRadialBlurFilter::id().id(), 1, KisGlobalResourcesInterface::instance());
        config->setProperty("amount", qRound(m_amount->value()));
        config->setProperty("method", m_method->checkedId());
        config->setProperty("quality", m_quality->checkedId());
        config->setProperty("center_x", m_center->center().x());
        config->setProperty("center_y", m_center->center().y());
        return config;
    }

private:
    QGroupBox *radioBox(const QString &title, const QStringList &items, QButtonGroup *group)
    {
        QGroupBox *box = new QGroupBox(title, this);
        QVBoxLayout *l = new QVBoxLayout(box);
        l->setSpacing(4);
        for (int i = 0; i < items.size(); ++i) {
            QRadioButton *b = new QRadioButton(items[i], box);
            group->addButton(b, i);
            l->addWidget(b);
        }
        return box;
    }

    IsPsValueField *m_amount;
    QButtonGroup *m_method;
    QButtonGroup *m_quality;
    IsBlurCenterBox *m_center;
};

} // namespace

IsRadialBlurFilter::IsRadialBlurFilter()
    : IsPlaneFilter(id(), FiltersCategoryBlurId, i18n("&Radial Blur..."))
{
    // pixels come from far away and the centre is relative to the whole
    // selection: one job, split over the cores internally
    setSupportsThreading(false);
}

KisFilterConfigurationSP IsRadialBlurFilter::defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const
{
    KisFilterConfigurationSP config = factoryConfiguration(resourcesInterface);
    config->setProperty("amount", 10);
    config->setProperty("method", 0);    // 0 Spin, 1 Zoom
    config->setProperty("quality", 1);   // 0 Draft, 1 Good, 2 Best
    config->setProperty("center_x", 0.5);
    config->setProperty("center_y", 0.5);
    return config;
}

KisConfigWidget *IsRadialBlurFilter::createConfigurationWidget(QWidget *parent, const KisPaintDeviceSP, bool) const
{
    return new IsRadialBlurWidget(parent);
}

QRect IsRadialBlurFilter::inputRect(const QRect &applyRect, const QRect &canvas, const KisFilterConfigurationSP, int) const
{
    // the whole image can contribute; outside the canvas the edge repeats
    return canvas.isEmpty() ? applyRect.adjusted(-256, -256, 256, 256) : (canvas | applyRect);
}

void IsRadialBlurFilter::run(const Planes &in, Planes &out, int, const KisFilterConfigurationSP config) const
{
    const RunContext &ctx = context();
    const double amount = qBound(1, config ? config->getInt("amount", 10) : 10, 100);
    const bool zoom = config && config->getInt("method", 0) == 1;
    const int quality = qBound(0, config ? config->getInt("quality", 1) : 1, 2);
    const double cxr = config ? config->getDouble("center_x", 0.5) : 0.5;
    const double cyr = config ? config->getDouble("center_y", 0.5) : 0.5;

    // the centre is relative to the selection, else the image
    const QRect ref = !ctx.selectionRect.isEmpty() ? ctx.selectionRect
                    : !ctx.canvas.isEmpty() ? ctx.canvas
                    : QRect(out.ox, out.oy, out.w, out.h);
    const double cx = ref.x() + cxr * ref.width() - in.ox - 0.5;
    const double cy = ref.y() + cyr * ref.height() - in.oy - 0.5;
    IsBlurKernels::radialBlur(in, out, amount, zoom, quality, cx, cy);
}

// ================================================================== Shape Blur

namespace {

using IsBlurKernels::KernelRun;

/// the shape as row runs, radius \p r (diameter 2r + 1), cached
std::vector<KernelRun> shapeKernel(const QString &shapeId, int r)
{
    static QMutex mutex;
    static QHash<QString, std::vector<KernelRun>> cache;
    const QString key = shapeId + QLatin1Char('@') + QString::number(r);
    {
        QMutexLocker l(&mutex);
        auto it = cache.constFind(key);
        if (it != cache.constEnd()) return it.value();
    }
    const int d = 2 * r + 1;
    QImage img(d, d, QImage::Format_Grayscale8);
    img.fill(0);
    {
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing);
        QPainterPath path = KisShapeLayerUtils::customShapePath(shapeId, QRectF(0, 0, d, d));
        if (path.isEmpty()) path.addEllipse(QRectF(0, 0, d, d));
        p.fillPath(path, Qt::white);
    }
    std::vector<KernelRun> runs;
    for (int y = 0; y < d; ++y) {
        const uchar *row = img.constScanLine(y);
        int x = 0;
        while (x < d) {
            while (x < d && row[x] < 128) ++x;
            if (x >= d) break;
            const int s = x;
            while (x < d && row[x] >= 128) ++x;
            runs.push_back({y - r, s - r, x - 1 - r});
        }
    }
    if (runs.empty()) runs.push_back({0, 0, 0});
    QMutexLocker l(&mutex);
    if (cache.size() > 64) cache.clear();
    cache.insert(key, runs);
    return runs;
}


class IsShapeBlurWidget : public KisConfigWidget
{
public:
    explicit IsShapeBlurWidget(QWidget *parent)
        : KisConfigWidget(parent)
    {
        QVBoxLayout *l = new QVBoxLayout(this);
        l->setContentsMargins(0, 0, 0, 0);
        l->setSpacing(10);
        m_radius = new IsPsValueField(i18n("Radius:"), i18n("Pixels"), 5, 1000, 0, 2.5, this);
        m_radius->setValue(10);
        m_radius->setLabelWidth(56);
        l->addWidget(m_radius);
        m_shapes = new KisCustomShapePopup(this);
        l->addWidget(m_shapes);
        l->addStretch(1);
        connect(m_radius, &IsPsValueField::valueChanged, this, &KisConfigWidget::sigConfigurationItemChanged);
        connect(m_shapes, &KisCustomShapePopup::picked, this, [this](const QString &id) {
            m_shape = id;
            m_shapes->setCurrent(id);
            Q_EMIT sigConfigurationItemChanged();
        });
        m_shapes->setCurrent(m_shape);
    }

    void setConfiguration(const KisPropertiesConfigurationSP config) override
    {
        m_radius->setValue(config->getInt("radius", 10));
        m_shape = config->getString("shape", QStringLiteral("star5"));
        m_shapes->setCurrent(m_shape);
    }

    KisPropertiesConfigurationSP configuration() const override
    {
        KisFilterConfigurationSP config = new KisFilterConfiguration(IsShapeBlurFilter::id().id(), 1, KisGlobalResourcesInterface::instance());
        config->setProperty("radius", qRound(m_radius->value()));
        config->setProperty("shape", m_shape);
        return config;
    }

private:
    IsPsValueField *m_radius;
    KisCustomShapePopup *m_shapes;
    QString m_shape = QStringLiteral("star5");
};

} // namespace

IsShapeBlurFilter::IsShapeBlurFilter()
    : IsPlaneFilter(id(), FiltersCategoryBlurId, i18n("S&hape Blur..."))
{
    setSupportsThreading(false);
}

KisFilterConfigurationSP IsShapeBlurFilter::defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const
{
    KisFilterConfigurationSP config = factoryConfiguration(resourcesInterface);
    config->setProperty("radius", 10);
    config->setProperty("shape", QStringLiteral("star5"));
    return config;
}

KisConfigWidget *IsShapeBlurFilter::createConfigurationWidget(QWidget *parent, const KisPaintDeviceSP, bool) const
{
    return new IsShapeBlurWidget(parent);
}

int IsShapeBlurFilter::border(const KisFilterConfigurationSP config) const
{
    return borderAt(config, 0);
}

int IsShapeBlurFilter::borderAt(const KisFilterConfigurationSP config, int lod) const
{
    const int r = lodRadius(config, "radius", 10, lod);
    return r + 2 * IsBlurKernels::shapeStep(r) + 1;
}

void IsShapeBlurFilter::run(const Planes &in, Planes &out, int, const KisFilterConfigurationSP config) const
{
    const int r = lodRadius(config, "radius", 10, context().lod);
    const QString shape = config ? config->getString("shape", QStringLiteral("star5")) : QStringLiteral("star5");
    const int s = IsBlurKernels::shapeStep(r);
    const int rs = std::max(1, int(std::lround(double(r) / s)));
    IsBlurKernels::shapeBlur(in, out, s, shapeKernel(shape, rs));
}

// ================================================================== Smart Blur

IsSmartBlurFilter::IsSmartBlurFilter()
    : IsPlaneFilter(id(), FiltersCategoryBlurId, i18n("&Smart Blur..."))
{
}

KisFilterConfigurationSP IsSmartBlurFilter::defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const
{
    KisFilterConfigurationSP config = factoryConfiguration(resourcesInterface);
    config->setProperty("radius", 3.0);
    config->setProperty("threshold", 25.0);
    config->setProperty("quality", 0);   // Low, Medium, High
    config->setProperty("mode", 0);      // Normal, Edge Only, Overlay Edge
    return config;
}

KisConfigWidget *IsSmartBlurFilter::createConfigurationWidget(QWidget *parent, const KisPaintDeviceSP, bool) const
{
    return new IsFieldsWidget(parent, id().id(),
        {{"radius", i18n("Radius"), QString(), 0.1, 100, 1, 2.0, 3.0, true},
         {"threshold", i18n("Threshold"), QString(), 0.1, 100, 1, 1.5, 25.0, true}},
        {{"quality", i18n("Quality:"), {i18n("Low"), i18n("Medium"), i18n("High")}, 0},
         {"mode", i18n("Mode:"), {i18n("Normal"), i18n("Edge Only"), i18n("Overlay Edge")}, 0}});
}

int IsSmartBlurFilter::border(const KisFilterConfigurationSP config) const
{
    return borderAt(config, 0);
}

int IsSmartBlurFilter::borderAt(const KisFilterConfigurationSP config, int lod) const
{
    return lodRadius(config, "radius", 3.0, lod) + 1;
}

void IsSmartBlurFilter::run(const Planes &in, Planes &out, int b, const KisFilterConfigurationSP config) const
{
    const int r = std::max(1, int(std::lround(lodScaled(config ? config->getDouble("radius", 3.0) : 3.0))));
    const double thr = (config ? config->getDouble("threshold", 25.0) : 25.0) * 257.0;
    const int quality = qBound(0, config ? config->getInt("quality", 0) : 0, 2);
    const int mode = qBound(0, config ? config->getInt("mode", 0) : 0, 2);
    IsBlurKernels::smartBlur(in, out, b, r, thr, quality, mode);
}

// ================================================================== Surface Blur

IsSurfaceBlurFilter::IsSurfaceBlurFilter()
    : IsPlaneFilter(id(), FiltersCategoryBlurId, i18n("Sur&face Blur..."))
{
}

KisFilterConfigurationSP IsSurfaceBlurFilter::defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const
{
    KisFilterConfigurationSP config = factoryConfiguration(resourcesInterface);
    config->setProperty("radius", 5);
    config->setProperty("threshold", 15);
    return config;
}

KisConfigWidget *IsSurfaceBlurFilter::createConfigurationWidget(QWidget *parent, const KisPaintDeviceSP, bool) const
{
    return new IsFieldsWidget(parent, id().id(),
        {{"radius", i18n("Radius:"), i18n("Pixels"), 1, 100, 0, 2.0, 5, true},
         {"threshold", i18n("Threshold:"), i18n("levels"), 2, 255, 0, 1.5, 15, true}});
}

int IsSurfaceBlurFilter::border(const KisFilterConfigurationSP config) const
{
    return borderAt(config, 0);
}

int IsSurfaceBlurFilter::borderAt(const KisFilterConfigurationSP config, int lod) const
{
    return lodRadius(config, "radius", 5, lod);
}

void IsSurfaceBlurFilter::run(const Planes &in, Planes &out, int b, const KisFilterConfigurationSP config) const
{
    // PS weighting: w = max(0, 1 - |v - centre| / (2.5 * threshold)), in 8-bit levels
    const int r = std::max(1, int(std::lround(lodScaled(config ? config->getDouble("radius", 5) : 5))));
    const double fall = 2.5 * qBound(2, config ? config->getInt("threshold", 15) : 15, 255);
    IsBlurKernels::surfaceBlur(in, out, b, r, fall);
}
