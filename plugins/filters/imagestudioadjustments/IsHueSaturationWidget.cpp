/*
 * ImageStudio: Photoshop-style Hue/Saturation settings.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "IsHueSaturationWidget.h"
#include "IsAdjustmentConfigWidget.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QSvgRenderer>
#include <QTabletEvent>
#include <QToolButton>
#include <QVBoxLayout>
#include <QtMath>

#include <klocalizedstring.h>

#include <KoColor.h>
#include <KoColorSpace.h>
#include <KisGlobalResourcesInterface.h>
#include <KisViewManager.h>
#include <kis_canvas_resource_provider.h>
#include <canvas/kis_canvas2.h>
#include <canvas/kis_coordinates_converter.h>
#include <filter/kis_filter_configuration.h>
#include <filter/kis_filter_registry.h>
#include <kis_paint_device.h>
#include <kis_signals_blocker.h>

namespace {

// 20x20 line icons in our own style (same drawings as Curves); CURRENT = text colour
const char *kOnImage =
    "<svg viewBox='0 0 20 20' fill='none' stroke='CURRENT' stroke-width='1.4' stroke-linecap='round' stroke-linejoin='round'>"
    "<path d='M7 9V4.5a1.2 1.2 0 0 1 2.4 0V9m0-1.5V3.5a1.2 1.2 0 0 1 2.4 0V9m0-1v-3a1.2 1.2 0 0 1 2.4 0v6.5c0 3-2 5.5-5 5.5c-2.2 0-3.4-1-4.6-2.8L2.8 11.5a1.2 1.2 0 0 1 2-1.3L7 12.5'/>"
    "<path d='M15.5 4.5l2-2m0 0v1.6m0-1.6h-1.6M15.5 9.5l2 2m0 0v-1.6m0 1.6h-1.6'/></svg>";
const char *kDropper =
    "<svg viewBox='0 0 20 20' fill='none' stroke='CURRENT' stroke-width='1.3' stroke-linejoin='round'>"
    "<path d='M11 5l4 4l-8 8H3v-4z'/><path d='M12.5 2.5c1-1 3-1 4 0s1 3 0 4l-1.5 1.5l-4-4z' fill='CURRENT'/></svg>";
const char *kDropperAdd =
    "<svg viewBox='0 0 20 20' fill='none' stroke='CURRENT' stroke-width='1.3' stroke-linejoin='round'>"
    "<path d='M11 5l4 4l-8 8H3v-4z'/><path d='M12.5 2.5c1-1 3-1 4 0s1 3 0 4l-1.5 1.5l-4-4z' fill='CURRENT'/>"
    "<path d='M14 14.5h5M16.5 12v5' stroke-width='1.5' stroke-linecap='round'/></svg>";
const char *kDropperSub =
    "<svg viewBox='0 0 20 20' fill='none' stroke='CURRENT' stroke-width='1.3' stroke-linejoin='round'>"
    "<path d='M11 5l4 4l-8 8H3v-4z'/><path d='M12.5 2.5c1-1 3-1 4 0s1 3 0 4l-1.5 1.5l-4-4z' fill='CURRENT'/>"
    "<path d='M14 14.5h5' stroke-width='1.5' stroke-linecap='round'/></svg>";

QIcon svgIcon(QByteArray svg, const QPalette &pal)
{
    QIcon icon;
    for (QPalette::ColorGroup g : {QPalette::Active, QPalette::Disabled}) {
        QByteArray s = svg;
        s.replace("CURRENT", pal.color(g, QPalette::WindowText).name().toLatin1());
        QSvgRenderer r(s);
        const qreal dpr = qApp ? qApp->devicePixelRatio() : 1.0;
        for (int size : {16, 20}) {
            QPixmap pm(QSize(size, size) * dpr);
            pm.fill(Qt::transparent);
            QPainter p(&pm);
            p.setRenderHint(QPainter::Antialiasing);
            r.render(&p, QRectF(QPointF(), QSizeF(pm.size())));
            p.end();
            pm.setDevicePixelRatio(dpr);
            icon.addPixmap(pm, g == QPalette::Active ? QIcon::Normal : QIcon::Disabled);
        }
    }
    return icon;
}

QColor hueColor(qreal deg) { return QColor::fromHslF(std::fmod(deg + 720.0, 360.0) / 360.0, 1.0, 0.5); }

QVector<QColor> rainbow()
{
    QVector<QColor> c;
    for (int i = 0; i <= 6; ++i) c << hueColor(i * 60);
    return c;
}

int wrap360(int d) { return ((d % 360) + 360) % 360; }

// Built-in presets in the spirit of PS's list (our own values).
struct HsPreset { const char *name; int range; int h, s, l; bool colorize; };
const HsPreset kPresets[] = {
    {"Cyanotype", 0, 205, 25, 0, true},
    {"Increase Saturation", 0, 0, 25, 0, false},
    {"Increase Saturation More", 0, 0, 50, 0, false},
    {"Old Style", 0, 0, -40, 5, false},
    {"Red Boost", 1, 0, 40, 0, false},
    {"Sepia", 0, 35, 25, 0, true},
    {"Strong Saturation", 0, 0, 65, 0, false},
    {"Yellow Boost", 2, 0, 40, 0, false},
};

} // namespace

// ================================================================ bars

static constexpr int kBarH = 8;
static constexpr int kSliderH = 10;

IsHueSatBars::IsHueSatBars(QWidget *parent)
    : QWidget(parent)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setMouseTracking(true);
}

QSize IsHueSatBars::sizeHint() const { return QSize(300, kBarH * 2 + kSliderH + 2); }
QSize IsHueSatBars::minimumSizeHint() const { return QSize(160, kBarH * 2 + kSliderH + 2); }

void IsHueSatBars::setState(const IsHueSatRange *ranges, int current, bool colorize, int cHue, int cSat, int cLight)
{
    for (int i = 0; i < IsHueSat::RangeCount; ++i) m_ranges[i] = ranges[i];
    m_current = current;
    m_colorize = colorize;
    m_cHue = cHue;
    m_cSat = cSat;
    m_cLight = cLight;
    update();
}

QRectF IsHueSatBars::barRect(int which) const
{
    const qreal y = which == 0 ? 0 : kBarH + kSliderH + 2;
    return QRectF(0, y, width(), kBarH);
}

qreal IsHueSatBars::degPerPixel() const { return 360.0 / qMax(1, width()); }

qreal IsHueSatBars::xForHue(qreal deg) const
{
    // cyan (180) at both ends, red (0) in the middle, as in PS
    const qreal t = std::fmod(deg - 180.0 + 720.0, 360.0) / 360.0;
    return t * width();
}

IsAdjustmentFilter::PixelOp *IsHueSatBars::makeOp() const
{
    // the current settings as a pixel op, for PS's lower "after" bar
    KisFilterSP f = KisFilterRegistry::instance()->get(IsHueSaturationFilter::id().id());
    if (!f) return nullptr;
    KisFilterConfigurationSP cfg = f->defaultConfiguration(KisGlobalResourcesInterface::instance());
    for (int i = 0; i < IsHueSat::RangeCount; ++i) {
        const QString k = IsHueSat::rangeKey(i);
        cfg->setProperty(k + "_hue", m_ranges[i].hue);
        cfg->setProperty(k + "_saturation", m_ranges[i].saturation);
        cfg->setProperty(k + "_lightness", m_ranges[i].lightness);
        if (i > 0) for (int j = 0; j < 4; ++j) cfg->setProperty(k + QString("_p%1").arg(j), m_ranges[i].pts[j]);
    }
    cfg->setProperty("colorize", m_colorize);
    cfg->setProperty("colorize_hue", m_cHue);
    cfg->setProperty("colorize_saturation", m_cSat);
    cfg->setProperty("colorize_lightness", m_cLight);
    return static_cast<IsAdjustmentFilter *>(f.data())->createOp(cfg);
}

void IsHueSatBars::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const int w = width();
    const QRectF top = barRect(0), bottom = barRect(1);

    if (m_colorize) {
        // colorize: grey ramp above, tinted ramp below
        QLinearGradient g0(top.topLeft(), top.topRight());
        g0.setColorAt(0, Qt::black);
        g0.setColorAt(1, Qt::white);
        p.fillRect(top, g0);
        QLinearGradient g1(bottom.topLeft(), bottom.topRight());
        for (int i = 0; i <= 8; ++i) {
            qreal l = i / 8.0;
            if (m_cLight > 0) l += (1 - l) * m_cLight / 100.0;
            else l *= 1 + m_cLight / 100.0;
            g1.setColorAt(i / 8.0, QColor::fromHslF(m_cHue / 360.0, m_cSat / 100.0, qBound(0.0, l, 1.0)));
        }
        p.fillRect(bottom, g1);
        return;
    }

    QScopedPointer<IsAdjustmentFilter::PixelOp> op(makeOp());
    for (int x = 0; x < w; ++x) {
        const qreal deg = 180.0 + (x + 0.5) * degPerPixel();
        const QColor c = hueColor(deg);
        p.fillRect(QRectF(x, top.top(), 1, kBarH), c);
        float r = c.redF(), g = c.greenF(), b = c.blueF();
        if (op) op->process(r, g, b, false);
        p.fillRect(QRectF(x, bottom.top(), 1, kBarH), QColor::fromRgbF(qBound(0.f, r, 1.f), qBound(0.f, g, 1.f), qBound(0.f, b, 1.f)));
    }

    if (m_current <= 0) return;

    // range slider between the bars
    const int *pt = m_ranges[m_current].pts;
    const qreal y = kBarH + 1;
    auto band = [&](int a, int b, const QColor &c) {
        // may wrap past the ends: draw in up to two pieces
        qreal xa = xForHue(a), xb = xForHue(b);
        if (b - a >= 360) { p.fillRect(QRectF(0, y, w, kSliderH), c); return; }
        if (xb >= xa) p.fillRect(QRectF(xa, y, xb - xa, kSliderH), c);
        else { p.fillRect(QRectF(xa, y, w - xa, kSliderH), c); p.fillRect(QRectF(0, y, xb, kSliderH), c); }
    };
    band(pt[0], pt[3], QColor(122, 122, 122));
    band(pt[1], pt[2], QColor(169, 169, 169));
    p.setRenderHint(QPainter::Antialiasing);
    for (int j : {1, 2}) {
        const qreal x = xForHue(pt[j]);
        p.fillRect(QRectF(x - 1, y - 1, 2, kSliderH + 2), Qt::white);
    }
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::white);
    for (int j : {0, 3}) {
        const qreal x = xForHue(pt[j]);
        QPolygonF tri;
        tri << QPointF(x, y + 1) << QPointF(x + 5, y + kSliderH - 1) << QPointF(x - 5, y + kSliderH - 1);
        p.drawPolygon(tri);
    }
}

void IsHueSatBars::mousePressEvent(QMouseEvent *e)
{
    if (m_colorize || m_current <= 0 || e->button() != Qt::LeftButton) return;
    const int *pt = m_ranges[m_current].pts;
    const qreal x = e->position().x();
    // nearest handle within 6 px, otherwise inside the range moves all of it
    m_drag = -1;
    qreal best = 7;
    for (int j = 0; j < 4; ++j) {
        const qreal d = qAbs(xForHue(pt[j]) - x);
        if (d < best) { best = d; m_drag = j; }
    }
    if (m_drag < 0 && IsHueSat::rangeWeight(180.0 + x * degPerPixel(), pt) > 0.f) m_drag = 4;
    m_pressX = x;
    for (int j = 0; j < 4; ++j) m_pressPts[j] = pt[j];
}

void IsHueSatBars::mouseMoveEvent(QMouseEvent *e)
{
    if (m_drag < 0) return;
    const int d = qRound((e->position().x() - m_pressX) * degPerPixel());
    int n[4] = {m_pressPts[0], m_pressPts[1], m_pressPts[2], m_pressPts[3]};
    if (m_drag == 4) {
        for (int j = 0; j < 4; ++j) n[j] += d;
    } else if (m_drag == 0 || m_drag == 3) {
        // triangles: fall-off only
        n[m_drag] += d;
        n[0] = qMin(n[0], n[1]);
        n[3] = qMax(n[3], n[2]);
    } else if (m_drag == 1) {
        // range edge drags its fall-off triangle with it (PS: area between bar and triangle)
        n[1] = qBound(n[0], n[1] + d, n[2]);
    } else {
        n[2] = qBound(n[1], n[2] + d, n[3]);
    }
    if (n[3] - n[0] > 359) return;
    // keep pts[0] in 0..359 so the config stays tidy
    const int shift = wrap360(n[0]) - n[0];
    for (int j = 0; j < 4; ++j) n[j] += shift;
    Q_EMIT pointsChanged(n[0], n[1], n[2], n[3]);
}

void IsHueSatBars::mouseReleaseEvent(QMouseEvent *)
{
    m_drag = -1;
}

// ================================================================ widget

IsHueSaturationWidget::IsHueSaturationWidget(QWidget *parent, KisPaintDeviceSP dev)
    : KisConfigWidget(parent)
    , m_dev(dev)
{
    for (int i = 1; i < IsHueSat::RangeCount; ++i) IsHueSat::defaultPoints(i, m_ranges[i].pts);

    const QPalette pal = palette();
    auto toolButton = [&](const char *svg, const QString &tip) {
        QToolButton *b = new QToolButton(this);
        b->setIcon(svgIcon(svg, pal));
        b->setIconSize(QSize(20, 20));
        b->setFixedSize(28, 28);
        b->setAutoRaise(true);
        b->setCheckable(true);
        b->setToolTip(tip);
        return b;
    };

    QVBoxLayout *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(8);

    QHBoxLayout *presetRow = new QHBoxLayout();
    presetRow->setSpacing(6);
    presetRow->addWidget(new QLabel(i18n("Preset:"), this));
    m_preset = new QComboBox(this);
    m_preset->addItem(i18n("Default"));
    m_preset->addItem(i18n("Custom"));
    m_preset->insertSeparator(2);
    for (const HsPreset &pr : kPresets) m_preset->addItem(i18n(pr.name));
    presetRow->addWidget(m_preset, 1);
    // the PS-style filter dialog puts its gear menu beside this row
    m_preset->setProperty("imagestudioPresetCombo", true);
    v->addLayout(presetRow);

    QHBoxLayout *rangeRow = new QHBoxLayout();
    rangeRow->setSpacing(6);
    m_onImage = toolButton(kOnImage, i18n("Click and drag in image to modify saturation. Ctrl-click and drag to modify hue."));
    m_range = new QComboBox(this);
    m_range->addItems(QStringList() << i18n("Master") << i18n("Reds") << i18n("Yellows") << i18n("Greens")
                                    << i18n("Cyans") << i18n("Blues") << i18n("Magentas"));
    m_range->setMinimumWidth(130);
    rangeRow->addWidget(m_onImage);
    rangeRow->addWidget(m_range);
    rangeRow->addStretch(1);
    v->addLayout(rangeRow);

    m_hue = new IsPsSlider(i18n("Hue:"), -180, 180, 0, QString(), rainbow(), this);
    m_sat = new IsPsSlider(i18n("Saturation:"), -100, 100, 0, QString(), {QColor(127, 127, 127), QColor(255, 26, 26)}, this);
    m_light = new IsPsSlider(i18n("Lightness:"), -100, 100, 0, QString(), {Qt::black, Qt::white}, this);
    for (IsPsSlider *s : {m_hue, m_sat, m_light}) {
        s->setValue(0);
        v->addWidget(s);
        connect(s, SIGNAL(valueChanged(double)), SLOT(slotSliderChanged()));
    }

    QHBoxLayout *pickRow = new QHBoxLayout();
    pickRow->setSpacing(4);
    m_colorizeBox = new QCheckBox(i18n("Colorize"), this);
    // the PS-style filter dialog moves this into its right-hand column
    m_colorizeBox->setProperty("imagestudioDialogSideColumn", true);
    m_readoutLeft = new QLabel(this);
    m_readoutRight = new QLabel(this);
    m_drop = toolButton(kDropper, i18n("Sample in image to pick a color range"));
    m_dropAdd = toolButton(kDropperAdd, i18n("Add to sample"));
    m_dropSub = toolButton(kDropperSub, i18n("Subtract from sample"));
    pickRow->addWidget(m_colorizeBox);
    pickRow->addSpacing(8);
    pickRow->addWidget(m_readoutLeft);
    pickRow->addSpacing(16);
    pickRow->addWidget(m_readoutRight);
    pickRow->addStretch(1);
    pickRow->addWidget(m_drop);
    pickRow->addWidget(m_dropAdd);
    pickRow->addWidget(m_dropSub);
    v->addLayout(pickRow);

    m_bars = new IsHueSatBars(this);
    v->addWidget(m_bars);
    v->addStretch(1);

    connect(m_range, SIGNAL(activated(int)), SLOT(slotRangeChanged(int)));
    connect(m_preset, SIGNAL(activated(int)), SLOT(slotPresetChanged(int)));
    connect(m_colorizeBox, SIGNAL(toggled(bool)), SLOT(slotColorizeToggled(bool)));
    connect(m_bars, SIGNAL(pointsChanged(int,int,int,int)), SLOT(slotPointsChanged(int,int,int,int)));
    for (QToolButton *b : {m_onImage, m_drop, m_dropAdd, m_dropSub}) {
        connect(b, SIGNAL(toggled(bool)), SLOT(slotPickToolToggled(bool)));
    }

    syncControls();
}

IsHueSaturationWidget::~IsHueSaturationWidget()
{
    setCanvasFilter(false);
}

void IsHueSaturationWidget::syncControls()
{
    const bool rangeOn = !m_colorize && m_current > 0;
    {
        KisSignalsBlocker b(m_hue, m_sat, m_light, m_range, m_colorizeBox);
        m_colorizeBox->setChecked(m_colorize);
        m_range->setCurrentIndex(m_colorize ? 0 : m_current);
        m_range->setEnabled(!m_colorize);
        if (m_colorize) {
            m_hue->setRange(0, 360);
            m_sat->setRange(0, 100);
            m_hue->setValue(m_cHue);
            m_sat->setValue(m_cSat);
            m_light->setValue(m_cLight);
            m_sat->setTrack({QColor(127, 127, 127), hueColor(m_cHue)});
        } else {
            m_hue->setRange(-180, 180);
            m_sat->setRange(-100, 100);
            const IsHueSatRange &r = m_ranges[m_current];
            m_hue->setValue(r.hue);
            m_sat->setValue(r.saturation);
            m_light->setValue(r.lightness);
            m_sat->setTrack({QColor(127, 127, 127), QColor(255, 26, 26)});
        }
    }
    for (QToolButton *b : {m_drop, m_dropAdd, m_dropSub}) {
        if (!rangeOn && b->isChecked()) b->setChecked(false);
        b->setEnabled(rangeOn);
    }
    if (rangeOn) {
        const int *p = m_ranges[m_current].pts;
        m_readoutLeft->setText(QString::fromUtf8("%1°/%2°").arg(wrap360(p[0])).arg(wrap360(p[1])));
        m_readoutRight->setText(QString::fromUtf8("%1°\\%2°").arg(wrap360(p[2])).arg(wrap360(p[3])));
    } else {
        m_readoutLeft->clear();
        m_readoutRight->clear();
    }
    m_bars->setState(m_ranges, m_colorize ? 0 : m_current, m_colorize, m_cHue, m_cSat, m_cLight);
}

void IsHueSaturationWidget::markCustom()
{
    KisSignalsBlocker b(m_preset);
    m_preset->setCurrentIndex(1);
}

void IsHueSaturationWidget::slotPresetChanged(int index)
{
    if (index == 1) return; // Custom: keep the current values
    for (int i = 0; i < IsHueSat::RangeCount; ++i) {
        m_ranges[i].hue = m_ranges[i].saturation = m_ranges[i].lightness = 0;
        if (i > 0) IsHueSat::defaultPoints(i, m_ranges[i].pts);
    }
    m_colorize = false;
    m_cHue = 0; m_cSat = 25; m_cLight = 0;
    m_current = 0;
    const int pi = index - 3;
    if (pi >= 0 && pi < int(sizeof(kPresets) / sizeof(kPresets[0]))) {
        const HsPreset &pr = kPresets[pi];
        if (pr.colorize) {
            m_colorize = true;
            m_cHue = pr.h; m_cSat = pr.s; m_cLight = pr.l;
        } else {
            m_ranges[pr.range].hue = pr.h;
            m_ranges[pr.range].saturation = pr.s;
            m_ranges[pr.range].lightness = pr.l;
            m_current = pr.range;
        }
    }
    syncControls();
    Q_EMIT sigConfigurationItemChanged();
}

void IsHueSaturationWidget::slotRangeChanged(int index)
{
    m_current = qBound(0, index, IsHueSat::RangeCount - 1);
    syncControls();
}

void IsHueSaturationWidget::slotSliderChanged()
{
    if (m_colorize) {
        m_cHue = qRound(m_hue->value());
        m_cSat = qRound(m_sat->value());
        m_cLight = qRound(m_light->value());
    } else {
        IsHueSatRange &r = m_ranges[m_current];
        r.hue = qRound(m_hue->value());
        r.saturation = qRound(m_sat->value());
        r.lightness = qRound(m_light->value());
    }
    markCustom();
    syncControls();
    Q_EMIT sigConfigurationItemChanged();
}

void IsHueSaturationWidget::slotColorizeToggled(bool on)
{
    m_colorize = on;
    if (on) {
        // PS: start from the foreground colour's hue, or red when it is black/white/grey
        m_cHue = 0;
        m_cSat = 25;
        m_cLight = 0;
        if (m_view && m_view->canvasResourceProvider()) {
            QColor fg;
            m_view->canvasResourceProvider()->fgColor().toQColor(&fg);
            if (fg.hslSaturation() > 0 && fg.hslHue() >= 0) m_cHue = fg.hslHue();
        }
    }
    markCustom();
    syncControls();
    Q_EMIT sigConfigurationItemChanged();
}

void IsHueSaturationWidget::slotPointsChanged(int p0, int p1, int p2, int p3)
{
    if (m_current <= 0) return;
    int *p = m_ranges[m_current].pts;
    p[0] = p0; p[1] = p1; p[2] = p2; p[3] = p3;
    markCustom();
    syncControls();
    Q_EMIT sigConfigurationItemChanged();
}

void IsHueSaturationWidget::keyPressEvent(QKeyEvent *e)
{
    // PS: Alt+2 Master, Alt+3..Alt+8 Reds..Magentas
    if (e->modifiers() == Qt::AltModifier && e->key() >= Qt::Key_2 && e->key() <= Qt::Key_8 && !m_colorize) {
        slotRangeChanged(e->key() - Qt::Key_2);
        return;
    }
    KisConfigWidget::keyPressEvent(e);
}

void IsHueSaturationWidget::setConfiguration(const KisPropertiesConfigurationSP config)
{
    if (!config) return;
    for (int i = 0; i < IsHueSat::RangeCount; ++i) {
        const QString k = IsHueSat::rangeKey(i);
        m_ranges[i].hue = config->getInt(k + "_hue", 0);
        m_ranges[i].saturation = config->getInt(k + "_saturation", 0);
        m_ranges[i].lightness = config->getInt(k + "_lightness", 0);
        if (i > 0) {
            int def[4];
            IsHueSat::defaultPoints(i, def);
            for (int j = 0; j < 4; ++j) m_ranges[i].pts[j] = config->getInt(k + QString("_p%1").arg(j), def[j]);
        }
    }
    m_colorize = config->getBool("colorize", false);
    m_cHue = config->getInt("colorize_hue", 0);
    m_cSat = config->getInt("colorize_saturation", 25);
    m_cLight = config->getInt("colorize_lightness", 0);
    bool isDefault = !m_colorize;
    for (int i = 0; i < IsHueSat::RangeCount && isDefault; ++i) {
        isDefault = !m_ranges[i].hue && !m_ranges[i].saturation && !m_ranges[i].lightness;
    }
    {
        KisSignalsBlocker b(m_preset);
        if (isDefault) m_preset->setCurrentIndex(0);
        else if (m_preset->currentIndex() == 0) m_preset->setCurrentIndex(1);
    }
    syncControls();
}

KisPropertiesConfigurationSP IsHueSaturationWidget::configuration() const
{
    KisFilterSP filter = KisFilterRegistry::instance()->get(IsHueSaturationFilter::id().id());
    KisFilterConfigurationSP config = filter
        ? filter->factoryConfiguration(KisGlobalResourcesInterface::instance())
        : KisFilterConfigurationSP(new KisFilterConfiguration(IsHueSaturationFilter::id().id(), 0, KisGlobalResourcesInterface::instance()));
    for (int i = 0; i < IsHueSat::RangeCount; ++i) {
        const QString k = IsHueSat::rangeKey(i);
        config->setProperty(k + "_hue", m_ranges[i].hue);
        config->setProperty(k + "_saturation", m_ranges[i].saturation);
        config->setProperty(k + "_lightness", m_ranges[i].lightness);
        if (i > 0) for (int j = 0; j < 4; ++j) config->setProperty(k + QString("_p%1").arg(j), m_ranges[i].pts[j]);
    }
    config->setProperty("colorize", m_colorize);
    config->setProperty("colorize_hue", m_cHue);
    config->setProperty("colorize_saturation", m_cSat);
    config->setProperty("colorize_lightness", m_cLight);
    return config;
}

// ------------------------------------------------------- canvas picking

void IsHueSaturationWidget::setView(KisViewManager *view)
{
    setCanvasFilter(false);
    m_view = view;
    if (m_pick != NoPick) setCanvasFilter(true);
}

void IsHueSaturationWidget::setCanvasFilter(bool on)
{
    if (m_canvasWidget) {
        m_canvasWidget->removeEventFilter(this);
        m_canvasWidget = nullptr;
    }
    if (on && m_view && m_view->canvasBase()) {
        m_canvasWidget = m_view->canvasBase()->canvasWidget();
        if (m_canvasWidget) m_canvasWidget->installEventFilter(this);
    }
}

void IsHueSaturationWidget::slotPickToolToggled(bool on)
{
    QToolButton *src = qobject_cast<QToolButton *>(sender());
    const Pick mine = src == m_onImage ? PickOnImage : src == m_drop ? PickSet : src == m_dropAdd ? PickAdd : PickSub;
    if (on) {
        for (QToolButton *b : {m_onImage, m_drop, m_dropAdd, m_dropSub}) {
            if (b != src && b->isChecked()) {
                KisSignalsBlocker bl(b);
                b->setChecked(false);
            }
        }
        m_pick = mine;
        setCanvasFilter(true);
    } else if (m_pick == mine) {
        m_pick = NoPick;
        setCanvasFilter(false);
    }
}

bool IsHueSaturationWidget::sampleHue(const QPointF &widgetPos, qreal *hueDeg, qreal *chroma) const
{
    if (!m_view || !m_view->canvasBase() || !m_dev) return false;
    const QPointF imagePos = m_view->canvasBase()->coordinatesConverter()->widgetToImage(widgetPos);
    KoColor color(m_dev->colorSpace());
    if (!m_dev->pixel(qFloor(imagePos.x()), qFloor(imagePos.y()), &color)) return false;
    QColor c;
    color.toQColor(&c);
    *chroma = qMax(c.redF(), qMax(c.greenF(), c.blueF())) - qMin(c.redF(), qMin(c.greenF(), c.blueF()));
    *hueDeg = qMax(0.0, c.hslHueF()) * 360.0;
    return true;
}

void IsHueSaturationWidget::pickRange(qreal hue, int mode)
{
    if (m_current <= 0) return;
    int *p = m_ranges[m_current].pts;
    const int h = qRound(hue);
    if (mode == 0) {
        // centre the range on the sampled hue, keeping its widths
        const int mid = (p[1] + p[2]) / 2;
        int d = wrap360(h - mid);
        if (d > 180) d -= 360;
        for (int j = 0; j < 4; ++j) p[j] += d;
    } else if (IsHueSat::rangeWeight(h, p) < 1.f || mode == 2) {
        // distance from each inner edge, going outwards
        const int toLeft = wrap360(p[1] - h);
        const int toRight = wrap360(h - p[2]);
        if (mode == 1) {
            if (toLeft <= toRight) { p[0] -= toLeft; p[1] -= toLeft; }
            else { p[2] += toRight; p[3] += toRight; }
        } else {
            // subtract: pull the nearer inner edge past the sample
            const int inLeft = wrap360(h - p[1]);
            const int inRight = wrap360(p[2] - h);
            if (inLeft + inRight > p[2] - p[1] + 1) return; // sample is not inside the range
            if (inLeft <= inRight) { p[1] = qMin(p[2], p[1] + inLeft + 1); }
            else { p[2] = qMax(p[1], p[2] - inRight - 1); }
        }
    }
    const int shift = wrap360(p[0]) - p[0];
    for (int j = 0; j < 4; ++j) p[j] += shift;
    markCustom();
    syncControls();
    Q_EMIT sigConfigurationItemChanged();
}

bool IsHueSaturationWidget::eventFilter(QObject *watched, QEvent *event)
{
    if (watched != m_canvasWidget || m_pick == NoPick) return KisConfigWidget::eventFilter(watched, event);

    QPointF pos;
    Qt::KeyboardModifiers mods = Qt::NoModifier;
    enum { None, Press, Move, Release } kind = None;
    bool leftDown = false;
    switch (event->type()) {
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonDblClick: {
        QMouseEvent *e = static_cast<QMouseEvent *>(event);
        if (e->button() != Qt::LeftButton) return false;
        pos = e->position(); mods = e->modifiers(); kind = Press; break;
    }
    case QEvent::MouseMove: {
        QMouseEvent *e = static_cast<QMouseEvent *>(event);
        pos = e->position(); mods = e->modifiers(); kind = Move; leftDown = e->buttons() & Qt::LeftButton; break;
    }
    case QEvent::MouseButtonRelease: {
        QMouseEvent *e = static_cast<QMouseEvent *>(event);
        if (e->button() != Qt::LeftButton) return false;
        pos = e->position(); kind = Release; break;
    }
    case QEvent::TabletPress: {
        QTabletEvent *e = static_cast<QTabletEvent *>(event);
        pos = e->position(); mods = e->modifiers(); kind = Press; break;
    }
    case QEvent::TabletMove: {
        QTabletEvent *e = static_cast<QTabletEvent *>(event);
        pos = e->position(); mods = e->modifiers(); kind = Move; leftDown = e->buttons() & Qt::LeftButton; break;
    }
    case QEvent::TabletRelease: {
        QTabletEvent *e = static_cast<QTabletEvent *>(event);
        pos = e->position(); kind = Release; break;
    }
    default:
        return KisConfigWidget::eventFilter(watched, event);
    }

    if (m_pick == PickOnImage) {
        if (kind == Press) {
            qreal hue = 0, chroma = 0;
            if (!m_colorize && sampleHue(pos, &hue, &chroma) && chroma > 0.05) {
                // the range whose centre is nearest the sampled colour
                const int range = 1 + (qRound(hue / 60.0) % 6);
                m_current = range;
                pickRange(hue, 0);
            }
            m_onImageHue = mods & Qt::ControlModifier;
            m_onImagePress = pos;
            m_onImageStart = m_colorize ? (m_onImageHue ? m_cHue : m_cSat)
                                        : (m_onImageHue ? m_ranges[m_current].hue : m_ranges[m_current].saturation);
            m_onImageDragging = true;
            syncControls();
            return true;
        }
        if (kind == Move && m_onImageDragging && leftDown) {
            const int d = qRound((pos.x() - m_onImagePress.x()) / 2.0);
            IsPsSlider *s = m_onImageHue ? m_hue : m_sat;
            s->setValue(m_onImageStart + d);
            slotSliderChanged();
            return true;
        }
        if (kind == Release) {
            m_onImageDragging = false;
            return true;
        }
        return false;
    }

    // eyedroppers; Shift adds and Alt subtracts while any of them is active
    if (kind == Press || (kind == Move && leftDown)) {
        qreal hue = 0, chroma = 0;
        if (sampleHue(pos, &hue, &chroma) && chroma > 0.02) {
            int mode = m_pick == PickAdd ? 1 : m_pick == PickSub ? 2 : 0;
            if (mods & Qt::ShiftModifier) mode = 1;
            if (mods & Qt::AltModifier) mode = 2;
            if (kind == Move && mode == 0) mode = 1; // dragging grows the sample, as in PS
            pickRange(hue, mode);
        }
        return true;
    }
    return kind == Release;
}
