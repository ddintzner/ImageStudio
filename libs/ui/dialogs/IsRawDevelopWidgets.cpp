/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "IsRawDevelopWidgets.h"

#include <QApplication>
#include <QDoubleValidator>
#include <QHash>
#include <QIcon>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QSvgRenderer>
#include <QWheelEvent>
#include <QtMath>

#include <klocalizedstring.h>

#include <cmath>

namespace {
const QColor kText(214, 214, 214);
const QColor kDim(140, 140, 140);
const QColor kTrack(38, 38, 38);
const QColor kKnob(214, 214, 214);
}

// ============================================================================ icons

QIcon isDevIcon(const QString &name, const QColor &color)
{
    static const QHash<QString, QString> paths = {
        {"zoom", "<circle cx='8' cy='8' r='5'/><path d='M12 12l5 5'/>"},
        {"hand", "<path d='M6 16V8a1.2 1.2 0 012.4 0V7a1.2 1.2 0 012.4 0v1a1.2 1.2 0 012.4 0v1a1.2 1.2 0 012.4 0v4c0 3-2 5-5 5H9c-1.5 0-2.3-.8-3-2l-2-3.5a1.2 1.2 0 012-1.2z'/>"},
        {"wb", "<path d='M4 16l7-7'/><path d='M10 6l4 4'/><path d='M12 4l4 4-2 2-4-4z'/><path d='M3 17l2-1'/>"},
        {"sampler", "<path d='M4 16l7-7'/><path d='M10 6l4 4'/><path d='M12 4l4 4-2 2-4-4z'/><circle cx='15.5' cy='15.5' r='2.2'/>"},
        {"target", "<circle cx='9' cy='9' r='5.5'/><circle cx='9' cy='9' r='1.2'/><path d='M9 1v3M9 14v3M1 9h3M14 9h3'/>"},
        {"transform", "<path d='M3 15L6 4h7l2 11z'/><path d='M9 4v11'/>"},
        {"spot", "<circle cx='9' cy='9' r='5'/><path d='M5.5 12.5l7-7'/>"},
        {"brush", "<path d='M14 3l2 2-7 7-2-2z'/><path d='M7 10c-2 0-3 1.5-3 3s-1 2-2 2c2 1.5 6 1 6-2.5z'/>"},
        {"grad", "<rect x='2.5' y='3.5' width='13' height='11'/><path d='M2.5 7h13M2.5 11h13' stroke-dasharray='2 1.5'/>"},
        {"radial", "<ellipse cx='9' cy='9' rx='7' ry='5'/><circle cx='9' cy='9' r='1'/>"},
        {"redeye", "<ellipse cx='9' cy='9' rx='7' ry='4.5'/><circle cx='9' cy='9' r='2.2' fill='COLOR'/>"},
        {"prefs", "<path d='M3 5h12M3 9h12M3 13h12'/><circle cx='6' cy='5' r='1.6'/><circle cx='12' cy='9' r='1.6'/><circle cx='8' cy='13' r='1.6'/>"},
        {"full", "<path d='M3 7V3h4M11 3h4v4M15 11v4h-4M7 15H3v-4'/>"},
        {"basic", "<circle cx='9' cy='9' r='6'/><path d='M9 3a6 6 0 000 12z' fill='COLOR'/>"},
        {"curve", "<rect x='2.5' y='2.5' width='13' height='13'/><path d='M3 15C8 14 9 4 15 3'/>"},
        {"detail", "<path d='M3 15l4-7 3 4 2-3 3 6z'/><path d='M12 3l3 3'/>"},
        {"hsl", "<rect x='3' y='9' width='2.4' height='6'/><rect x='7.8' y='4' width='2.4' height='11'/><rect x='12.6' y='7' width='2.4' height='8'/>"},
        {"split", "<rect x='2.5' y='2.5' width='13' height='13'/><path d='M2.5 15.5l13-13v13z' fill='COLOR'/>"},
        {"lens", "<circle cx='9' cy='9' r='6.5'/><circle cx='9' cy='9' r='3'/>"},
        {"xform", "<path d='M4 15l2-11h6l2 11z'/><path d='M2 9h14' stroke-dasharray='2 1.5'/>"},
        {"fx", "<rect x='2.5' y='2.5' width='13' height='13' rx='1'/><circle cx='9' cy='9' r='4' stroke-dasharray='1.5 1.5'/>"},
        {"calib", "<circle cx='6.5' cy='7' r='3.5'/><circle cx='11.5' cy='7' r='3.5'/><circle cx='9' cy='11.5' r='3.5'/>"},
        {"presets", "<path d='M3 4h12v3H3zM3 8.5h12v3H3zM3 13h12v2H3z'/>"},
        {"snap", "<rect x='2.5' y='5' width='13' height='10' rx='1'/><circle cx='9' cy='10' r='2.8'/><path d='M6.5 5l1-2h3l1 2'/>"},
        {"menu", "<path d='M3 5h12M3 9h12M3 13h12'/>"},
        {"views", "<rect x='2.5' y='4' width='13' height='10'/><path d='M9 4v10'/><path d='M9 4h6.5v10H9z' fill='COLOR'/>"},
        {"swap", "<path d='M3 6h11l-3-3M15 12H4l3 3'/>"},
        {"copy", "<path d='M3 9h10l-3-3M13 9l-3 3'/><path d='M16 4v10'/>"},
        {"default", "<path d='M4 9a5 5 0 105-5H6'/><path d='M8 2L6 4l2 2'/>"},
    };
    const QString body = paths.value(name);
    QIcon icon;
    for (int scale : {1, 2}) {
        const int px = 18 * scale;
        QString svg = QStringLiteral("<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 18 18' fill='none' stroke='COLOR' "
                                     "stroke-width='1.3' stroke-linecap='round' stroke-linejoin='round'>%1</svg>").arg(body);
        svg.replace(QLatin1String("COLOR"), color.name());
        QSvgRenderer r(svg.toUtf8());
        QPixmap pm(px, px);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        r.render(&p);
        p.end();
        pm.setDevicePixelRatio(scale);
        icon.addPixmap(pm);
    }
    return icon;
}

// ============================================================================ slider

IsDevSlider::IsDevSlider(const QString &label, double min, double max, double def, int decimals, QWidget *parent)
    : QWidget(parent), m_label(label), m_min(min), m_max(max), m_default(def), m_value(def), m_decimals(decimals)
{
    setMinimumHeight(38);
    setFocusPolicy(Qt::NoFocus);
    m_edit = new QLineEdit(this);
    m_edit->setAlignment(Qt::AlignRight);
    m_edit->setFrame(false);
    m_edit->setFixedWidth(52);
    m_edit->setStyleSheet(QStringLiteral("QLineEdit{background:transparent;color:#d6d6d6;border:none;}"
                                         "QLineEdit:focus{background:#262626;border:1px solid #5f86b5;}"));
    m_edit->setText(text(m_value));
    connect(m_edit, &QLineEdit::editingFinished, this, [this]() {
        bool ok = false;
        const double v = m_edit->text().trimmed().replace(QLatin1Char('+'), QString()).toDouble(&ok);
        if (ok) { commit(v); Q_EMIT dragFinished(); }
        else m_edit->setText(text(m_value));
    });
}

QString IsDevSlider::text(double v) const
{
    const QString s = QString::number(v, 'f', m_decimals);
    // centre-zero sliders show a + like PS
    if (m_min < 0 && v > 0) return QLatin1Char('+') + s;
    return s;
}

void IsDevSlider::setLabel(const QString &label) { m_label = label; update(); }

void IsDevSlider::setValue(double v)
{
    v = qBound(m_min, v, m_max);
    m_value = v;
    if (!m_edit->hasFocus()) m_edit->setText(text(v));
    update();
}

void IsDevSlider::setTrack(const QLinearGradient &g)
{
    m_track = g;
    m_hasTrack = true;
    update();
}

void IsDevSlider::commit(double v)
{
    if (m_decimals == 0) v = std::round(v);
    else v = std::round(v * std::pow(10, m_decimals)) / std::pow(10, m_decimals);
    v = qBound(m_min, v, m_max);
    if (v == m_value) { m_edit->setText(text(v)); return; }
    m_value = v;
    m_edit->setText(text(v));
    update();
    Q_EMIT valueChanged(v);
}

QRect IsDevSlider::trackRect() const { return QRect(6, height() - 12, width() - 12, 3); }

double IsDevSlider::valueAt(int x) const
{
    const QRect t = trackRect();
    const double f = qBound(0.0, double(x - t.left()) / qMax(1, t.width()), 1.0);
    return m_min + f * (m_max - m_min);
}

void IsDevSlider::resizeEvent(QResizeEvent *)
{
    m_edit->move(width() - m_edit->width() - 2, 0);
    m_edit->resize(m_edit->width(), 20);
}

void IsDevSlider::changeEvent(QEvent *e)
{
    if (e->type() == QEvent::EnabledChange) m_edit->setEnabled(isEnabled());
    QWidget::changeEvent(e);
}

void IsDevSlider::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const bool en = isEnabled();
    p.setPen(en ? kText : kDim);
    p.drawText(QRect(6, 0, width() - 64, 20), Qt::AlignLeft | Qt::AlignVCenter, m_label);
    const QRect t = trackRect();
    if (m_hasTrack && en) {
        QLinearGradient g = m_track;
        g.setStart(t.left(), 0);
        g.setFinalStop(t.right(), 0);
        p.fillRect(t, g);
    } else {
        p.fillRect(t, kTrack);
    }
    const double f = (m_value - m_min) / (m_max - m_min);
    const qreal x = t.left() + f * t.width();
    QPainterPath tri;
    tri.moveTo(x, t.bottom() + 1);
    tri.lineTo(x - 6, t.bottom() + 10);
    tri.lineTo(x + 6, t.bottom() + 10);
    tri.closeSubpath();
    p.setPen(Qt::NoPen);
    p.setBrush(en ? kKnob : kDim);
    p.drawPath(tri);
}

void IsDevSlider::mousePressEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton || !isEnabled()) return;
    if (e->position().y() < 20) return;   // the label line is not a drag target
    m_dragging = true;
    Q_EMIT dragStarted(e->modifiers() & Qt::AltModifier);
    commit(valueAt(int(e->position().x())));
}

void IsDevSlider::mouseMoveEvent(QMouseEvent *e)
{
    if (m_dragging) commit(valueAt(int(e->position().x())));
}

void IsDevSlider::mouseReleaseEvent(QMouseEvent *)
{
    if (!m_dragging) return;
    m_dragging = false;
    Q_EMIT dragFinished();
}

void IsDevSlider::mouseDoubleClickEvent(QMouseEvent *)
{
    // double-click resets, like PS
    if (!isEnabled()) return;
    commit(m_default);
    Q_EMIT dragFinished();
}

// ============================================================================ range slider

IsDevRangeSlider::IsDevRangeSlider(const QString &label, double min, double max, QWidget *parent)
    : QWidget(parent), m_label(label), m_min(min), m_max(max), m_lo(min), m_hi(max)
{
    setMinimumHeight(38);
}

void IsDevRangeSlider::setValues(double lo, double hi)
{
    m_lo = qBound(m_min, lo, m_max);
    m_hi = qBound(m_lo, hi, m_max);
    update();
}

QRect IsDevRangeSlider::trackRect() const { return QRect(6, height() - 12, width() - 12, 3); }

void IsDevRangeSlider::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const bool en = isEnabled();
    p.setPen(en ? kText : kDim);
    p.drawText(QRect(6, 0, width() - 12, 20), Qt::AlignLeft | Qt::AlignVCenter, m_label);
    p.drawText(QRect(6, 0, width() - 8, 20), Qt::AlignRight | Qt::AlignVCenter,
               QStringLiteral("%1 / %2").arg(int(m_lo)).arg(int(m_hi)));
    const QRect t = trackRect();
    QLinearGradient g = m_track;
    g.setStart(t.left(), 0);
    g.setFinalStop(t.right(), 0);
    p.fillRect(t, en ? QBrush(g) : QBrush(kTrack));
    for (double v : {m_lo, m_hi}) {
        const qreal x = t.left() + (v - m_min) / (m_max - m_min) * t.width();
        QPainterPath tri;
        tri.moveTo(x, t.bottom() + 1);
        tri.lineTo(x - 6, t.bottom() + 10);
        tri.lineTo(x + 6, t.bottom() + 10);
        tri.closeSubpath();
        p.setPen(Qt::NoPen);
        p.setBrush(en ? kKnob : kDim);
        p.drawPath(tri);
    }
}

void IsDevRangeSlider::mousePressEvent(QMouseEvent *e)
{
    if (!isEnabled()) return;
    const QRect t = trackRect();
    const double v = m_min + qBound(0.0, (e->position().x() - t.left()) / qMax(1, t.width()), 1.0) * (m_max - m_min);
    m_drag = std::abs(v - m_lo) <= std::abs(v - m_hi) ? 0 : 1;
    mouseMoveEvent(e);
}

void IsDevRangeSlider::mouseMoveEvent(QMouseEvent *e)
{
    if (m_drag < 0) return;
    const QRect t = trackRect();
    const double v = std::round(m_min + qBound(0.0, (e->position().x() - t.left()) / qMax(1, t.width()), 1.0) * (m_max - m_min));
    // PS keeps the two at least 10 apart
    if (m_drag == 0) m_lo = qBound(m_min, v, m_hi - 10);
    else m_hi = qBound(m_lo + 10, v, m_max);
    update();
    Q_EMIT rangeChanged(m_lo, m_hi);
}

void IsDevRangeSlider::mouseReleaseEvent(QMouseEvent *)
{
    if (m_drag >= 0) Q_EMIT dragFinished();
    m_drag = -1;
}

// ============================================================================ histogram

IsDevHistogram::IsDevHistogram(QWidget *parent) : QWidget(parent)
{
    setMinimumHeight(96);
    setToolTip(i18nc("raw develop", "Click the triangles to show clipped shadows (U) and highlights (O)"));
}

void IsDevHistogram::setData(const std::array<std::array<int, 256>, 3> &h)
{
    m_h = h;
    // clipping state for the triangles
    int lo[3], hi[3];
    for (int c = 0; c < 3; ++c) { lo[c] = h[size_t(c)][0]; hi[c] = h[size_t(c)][255]; }
    auto colorFor = [](const int v[3]) {
        const bool r = v[0] > 0, g = v[1] > 0, b = v[2] > 0;
        if (r && g && b) return QColor(255, 255, 255);
        return QColor(r ? 230 : 0, g ? 200 : 0, b ? 230 : 0);
    };
    m_shClip = lo[0] || lo[1] || lo[2];
    m_hiClip = hi[0] || hi[1] || hi[2];
    m_shColor = colorFor(lo);
    m_hiColor = colorFor(hi);
    update();
}

void IsDevHistogram::setWarnings(bool shadows, bool highlights)
{
    m_shOn = shadows;
    m_hiOn = highlights;
    update();
}

void IsDevHistogram::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), QColor(38, 38, 38));
    p.setPen(QColor(30, 30, 30));
    p.drawRect(rect().adjusted(0, 0, -1, -1));
    const QRect g = rect().adjusted(1, 14, -1, -1);
    int peak = 1;
    for (int c = 0; c < 3; ++c)
        for (int i = 1; i < 255; ++i) peak = qMax(peak, m_h[size_t(c)][size_t(i)]);
    const double sp = std::sqrt(double(peak));
    const QColor cols[3] = {QColor(217, 68, 58), QColor(63, 174, 76), QColor(61, 107, 214)};
    p.setCompositionMode(QPainter::CompositionMode_Plus);
    p.setRenderHint(QPainter::Antialiasing);
    for (int c = 0; c < 3; ++c) {
        QPainterPath path;
        path.moveTo(g.left(), g.bottom());
        for (int i = 0; i < 256; ++i) {
            const double v = std::min(1.0, std::sqrt(double(m_h[size_t(c)][size_t(i)])) / sp);
            path.lineTo(g.left() + i * g.width() / 255.0, g.bottom() - v * g.height());
        }
        path.lineTo(g.right(), g.bottom());
        path.closeSubpath();
        p.fillPath(path, cols[c]);
    }
    p.setCompositionMode(QPainter::CompositionMode_SourceOver);
    auto tri = [&](int x, bool on, bool clip, const QColor &col) {
        QPainterPath t;
        t.moveTo(x, 3);
        t.lineTo(x - 5, 11);
        t.lineTo(x + 5, 11);
        t.closeSubpath();
        p.fillPath(t, clip ? col : QColor(110, 110, 110));
        if (on) { p.setPen(QPen(QColor(240, 240, 240), 1)); p.drawRect(x - 7, 1, 14, 12); }
    };
    tri(9, m_shOn, m_shClip, m_shColor);
    tri(width() - 10, m_hiOn, m_hiClip, m_hiColor);
}

void IsDevHistogram::mousePressEvent(QMouseEvent *e)
{
    if (e->position().y() > 16) return;
    if (e->position().x() < 22) m_shOn = !m_shOn;
    else if (e->position().x() > width() - 22) m_hiOn = !m_hiOn;
    else return;
    update();
    Q_EMIT warningsToggled(m_shOn, m_hiOn);
}

// ============================================================================ curve

IsDevCurveWidget::IsDevCurveWidget(bool editable, QWidget *parent) : QWidget(parent), m_editable(editable)
{
    QSizePolicy sp(QSizePolicy::Expanding, QSizePolicy::Preferred);
    sp.setHeightForWidth(true);
    setSizePolicy(sp);
    setMinimumSize(200, 200);
    setMouseTracking(true);
    setFocusPolicy(editable ? Qt::ClickFocus : Qt::NoFocus);
    m_pts = {{0, 0}, {255, 255}};
}

void IsDevCurveWidget::setCurve(const std::vector<float> &values) { m_values = values; update(); }
void IsDevCurveWidget::setPoints(const IsDevelop::Curve &pts, const QColor &c) { m_pts = pts; m_color = c; m_values = IsDevelop::pointCurve(pts, 256); update(); }
void IsDevCurveWidget::setHistogram(const std::array<int, 256> &lum) { m_lum = lum; update(); }
void IsDevCurveWidget::setSplits(double s1, double s2, double s3) { m_split[0] = s1; m_split[1] = s2; m_split[2] = s3; update(); }
void IsDevCurveWidget::setRegionHighlight(int region) { m_region = region; update(); }

QRect IsDevCurveWidget::graphRect() const
{
    const int side = qMin(width() - 2, height() - (m_editable ? 2 : 20));
    return QRect((width() - side) / 2, 1, side, side);
}

QPointF IsDevCurveWidget::toWidget(double x, double y) const
{
    const QRect g = graphRect();
    return QPointF(g.left() + x / 255.0 * g.width(), g.bottom() - y / 255.0 * g.height());
}

QPointF IsDevCurveWidget::fromWidget(const QPointF &p) const
{
    const QRect g = graphRect();
    return QPointF(qBound(0.0, (p.x() - g.left()) / g.width() * 255.0, 255.0),
                   qBound(0.0, (g.bottom() - p.y()) / g.height() * 255.0, 255.0));
}

void IsDevCurveWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRect g = graphRect();
    p.fillRect(g, QColor(43, 43, 43));
    // histogram
    int peak = 1;
    for (int i = 1; i < 255; ++i) peak = qMax(peak, m_lum[size_t(i)]);
    QPainterPath hp;
    hp.moveTo(g.bottomLeft());
    for (int i = 0; i < 256; ++i)
        hp.lineTo(g.left() + i * g.width() / 255.0, g.bottom() - qMin(1.0, std::sqrt(double(m_lum[size_t(i)]) / peak)) * g.height() * 0.9);
    hp.lineTo(g.bottomRight());
    p.fillPath(hp, QColor(255, 255, 255, 22));
    // region shade (parametric)
    if (!m_editable && m_region >= 0) {
        const double e[5] = {0, m_split[0], m_split[1], m_split[2], 100};
        const int x0 = g.left() + int(e[m_region] / 100.0 * g.width()), x1 = g.left() + int(e[m_region + 1] / 100.0 * g.width());
        p.fillRect(QRect(x0, g.top(), x1 - x0, g.height()), QColor(255, 255, 255, 14));
    }
    p.setPen(QPen(QColor(70, 70, 70), 1));
    for (int i = 1; i < 4; ++i) {
        p.drawLine(QPointF(g.left() + g.width() * i / 4.0, g.top()), QPointF(g.left() + g.width() * i / 4.0, g.bottom()));
        p.drawLine(QPointF(g.left(), g.top() + g.height() * i / 4.0), QPointF(g.right(), g.top() + g.height() * i / 4.0));
    }
    p.setPen(QPen(QColor(110, 110, 110), 1, Qt::DashLine));
    p.drawLine(g.bottomLeft(), g.topRight());
    p.setPen(QColor(34, 34, 34));
    p.setBrush(Qt::NoBrush);
    p.drawRect(g);
    if (!m_values.empty()) {
        QPainterPath c;
        const int n = int(m_values.size());
        for (int i = 0; i < n; ++i) {
            const QPointF q = toWidget(i * 255.0 / (n - 1), m_values[size_t(i)] * 255.0);
            if (i == 0) c.moveTo(q); else c.lineTo(q);
        }
        p.setPen(QPen(m_color, 1.6));
        p.drawPath(c);
    }
    if (m_editable) {
        for (int i = 0; i < int(m_pts.size()); ++i) {
            const QPointF q = toWidget(m_pts[size_t(i)].first, m_pts[size_t(i)].second);
            p.setPen(QPen(QColor(230, 230, 230), 1));
            p.setBrush(i == m_selected ? QColor(230, 230, 230) : QColor(43, 43, 43));
            p.drawRect(QRectF(q.x() - 3.5, q.y() - 3.5, 7, 7));
        }
    } else {
        // split handles under the graph
        for (int i = 0; i < 3; ++i) {
            const qreal x = g.left() + m_split[i] / 100.0 * g.width();
            QPainterPath t;
            t.moveTo(x, g.bottom() + 4);
            t.lineTo(x - 5, g.bottom() + 13);
            t.lineTo(x + 5, g.bottom() + 13);
            t.closeSubpath();
            p.fillPath(t, QColor(190, 190, 190));
        }
    }
}

void IsDevCurveWidget::mousePressEvent(QMouseEvent *e)
{
    const QRect g = graphRect();
    if (!m_editable) {
        if (e->position().y() < g.bottom()) return;
        double best = 1e9;
        for (int i = 0; i < 3; ++i) {
            const double x = g.left() + m_split[i] / 100.0 * g.width();
            if (std::abs(x - e->position().x()) < best) { best = std::abs(x - e->position().x()); m_dragSplit = i; }
        }
        if (best > 10) m_dragSplit = -1;
        return;
    }
    const QPointF v = fromWidget(e->position());
    m_dragPoint = -1;
    for (int i = 0; i < int(m_pts.size()); ++i) {
        if (QLineF(toWidget(m_pts[size_t(i)].first, m_pts[size_t(i)].second), e->position()).length() < 7) { m_dragPoint = i; break; }
    }
    if (m_dragPoint < 0) {
        // add a point on the curve at this input
        const double x = std::round(v.x());
        const double y = std::round(m_values.empty() ? v.y() : m_values[size_t(qBound(0, int(x), 255))] * 255.0);
        m_pts.emplace_back(x, y);
        std::sort(m_pts.begin(), m_pts.end());
        for (int i = 0; i < int(m_pts.size()); ++i) if (m_pts[size_t(i)].first == x) m_dragPoint = i;
        m_values = IsDevelop::pointCurve(m_pts, 256);
        Q_EMIT pointsChanged();
    }
    m_selected = m_dragPoint;
    update();
}

void IsDevCurveWidget::mouseMoveEvent(QMouseEvent *e)
{
    const QRect g = graphRect();
    if (!m_editable) {
        if (m_dragSplit < 0) return;
        double v = std::round((e->position().x() - g.left()) / g.width() * 100.0);
        const double lo = m_dragSplit == 0 ? 10 : m_split[m_dragSplit - 1] + 5;
        const double hi = m_dragSplit == 2 ? 90 : m_split[m_dragSplit + 1] - 5;
        m_split[m_dragSplit] = qBound(lo, v, hi);
        update();
        Q_EMIT splitsChanged(m_split[0], m_split[1], m_split[2]);
        return;
    }
    const QPointF v = fromWidget(e->position());
    if (m_dragPoint < 0) {
        if (g.contains(e->position().toPoint()) && !m_values.empty())
            Q_EMIT hoverValue(int(v.x()), int(std::round(m_values[size_t(qBound(0, int(v.x()), 255))] * 255)));
        return;
    }
    // dragging a point far outside the graph removes it (not the end points)
    const bool end = m_dragPoint == 0 || m_dragPoint == int(m_pts.size()) - 1;
    if (!end && !g.adjusted(-20, -20, 20, 20).contains(e->position().toPoint())) {
        m_pts.erase(m_pts.begin() + m_dragPoint);
        m_dragPoint = -1;
        m_selected = -1;
    } else {
        double x = std::round(v.x());
        const double lo = m_dragPoint == 0 ? 0 : m_pts[size_t(m_dragPoint) - 1].first + 1;
        const double hi = m_dragPoint == int(m_pts.size()) - 1 ? 255 : m_pts[size_t(m_dragPoint) + 1].first - 1;
        x = qBound(lo, x, hi);
        m_pts[size_t(m_dragPoint)] = {x, std::round(v.y())};
        Q_EMIT hoverValue(int(x), int(std::round(v.y())));
    }
    m_values = IsDevelop::pointCurve(m_pts, 256);
    update();
    Q_EMIT pointsChanged();
}

void IsDevCurveWidget::mouseReleaseEvent(QMouseEvent *)
{
    if (m_dragPoint >= 0 || m_dragSplit >= 0 || m_editable) Q_EMIT pointsEdited();
    m_dragPoint = -1;
    m_dragSplit = -1;
}

void IsDevCurveWidget::keyPressEvent(QKeyEvent *e)
{
    if (!m_editable || m_selected < 0 || m_selected >= int(m_pts.size())) { QWidget::keyPressEvent(e); return; }
    const double step = (e->modifiers() & Qt::ShiftModifier) ? 10 : 1;
    auto &pt = m_pts[size_t(m_selected)];
    switch (e->key()) {
    case Qt::Key_Up: pt.second = qMin(255.0, pt.second + step); break;
    case Qt::Key_Down: pt.second = qMax(0.0, pt.second - step); break;
    case Qt::Key_Left: pt.first = qMax(m_selected == 0 ? 0.0 : m_pts[size_t(m_selected) - 1].first + 1, pt.first - step); break;
    case Qt::Key_Right: pt.first = qMin(m_selected == int(m_pts.size()) - 1 ? 255.0 : m_pts[size_t(m_selected) + 1].first - 1, pt.first + step); break;
    case Qt::Key_Delete:
    case Qt::Key_Backspace:
        if (m_selected > 0 && m_selected < int(m_pts.size()) - 1) { m_pts.erase(m_pts.begin() + m_selected); m_selected = -1; }
        break;
    default: QWidget::keyPressEvent(e); return;
    }
    m_values = IsDevelop::pointCurve(m_pts, 256);
    update();
    Q_EMIT pointsChanged();
    Q_EMIT pointsEdited();
}

// ============================================================================ view

IsDevView::IsDevView(QWidget *parent) : QWidget(parent)
{
    setMouseTracking(true);
    setMinimumSize(320, 240);
    setFocusPolicy(Qt::ClickFocus);
    updateCursor();
}

void IsDevView::setImageSize(const QSize &full)
{
    m_full = full;
    m_center = QPointF(full.width() / 2.0, full.height() / 2.0);
    update();
}

void IsDevView::setAfter(const QImage &img, const QImage &clipOverlay) { m_after = img; m_clip = clipOverlay; update(); }
void IsDevView::setBefore(const QImage &img) { m_before = img; update(); }

void IsDevView::setRegion(const QRectF &fullRect, const QImage &after, const QImage &before, const QImage &clipOverlay)
{
    m_regionRect = fullRect;
    m_regionAfter = after;
    m_regionBefore = before;
    m_regionClip = clipOverlay;
    update();
}

void IsDevView::clearRegion()
{
    m_regionRect = QRectF();
    m_regionAfter = m_regionBefore = m_regionClip = QImage();
    update();
}

void IsDevView::setTool(Tool t) { m_tool = t; updateCursor(); }
void IsDevView::setTemporaryTool(int t) { m_tempTool = t; updateCursor(); }
IsDevView::Tool IsDevView::activeTool() const { return m_tempTool >= 0 ? Tool(m_tempTool) : m_tool; }

void IsDevView::setLayout(Layout l)
{
    m_layout = l;
    clampCenter();
    update();
    Q_EMIT viewChanged();
}

QVector<QRect> IsDevView::panes() const
{
    const QRect r = rect().adjusted(12, 12, -12, -12);
    if (m_layout == SideBySide) return {QRect(r.left(), r.top(), r.width() / 2 - 3, r.height()), QRect(r.left() + r.width() / 2 + 3, r.top(), r.width() / 2 - 3, r.height())};
    if (m_layout == TopBottom) return {QRect(r.left(), r.top(), r.width(), r.height() / 2 - 3), QRect(r.left(), r.top() + r.height() / 2 + 3, r.width(), r.height() / 2 - 3)};
    return {r};
}

double IsDevView::fitZoom() const
{
    if (m_full.isEmpty()) return 1;
    const QRect p = panes().constFirst();
    return qMin(p.width() / double(m_full.width()), p.height() / double(m_full.height()));
}

double IsDevView::zoom() const { return m_fit ? fitZoom() : m_zoom; }

void IsDevView::setZoom(double z)
{
    if (z <= 0) { m_fit = true; m_center = QPointF(m_full.width() / 2.0, m_full.height() / 2.0); }
    else { m_fit = false; m_zoom = qBound(0.02, z, 16.0); }
    clampCenter();
    update();
    Q_EMIT viewChanged();
}

void IsDevView::zoomBy(double factor, const QPointF &anchor)
{
    // PS steps through fixed levels
    static const double levels[] = {0.0625, 0.083, 0.125, 0.167, 0.25, 0.333, 0.5, 0.667, 1, 2, 3, 4, 6, 8, 12, 16};
    const double cur = zoom();
    double next = cur;
    if (factor > 1) { for (double l : levels) if (l > cur * 1.001) { next = l; break; } }
    else { for (int i = int(sizeof(levels) / sizeof(double)) - 1; i >= 0; --i) if (levels[i] < cur * 0.999) { next = levels[i]; break; } }
    if (anchor.x() >= 0 && !panes().isEmpty()) {
        const QRect pane = panes()[qMax(0, paneAt(anchor))];
        const QPointF img = toImage(anchor, pane);
        m_fit = false;
        m_zoom = next;
        // keep the clicked image point under the mouse
        m_center = img - (anchor - QPointF(pane.center())) / next;
    } else {
        m_fit = false;
        m_zoom = next;
    }
    if (next <= fitZoom() * 1.0001 && factor < 1) { setZoom(0); return; }
    clampCenter();
    update();
    Q_EMIT viewChanged();
}

void IsDevView::clampCenter()
{
    const double z = zoom();
    const QRect p = panes().constFirst();
    const double hw = p.width() / 2.0 / z, hh = p.height() / 2.0 / z;
    if (hw * 2 >= m_full.width()) m_center.setX(m_full.width() / 2.0);
    else m_center.setX(qBound(hw, m_center.x(), m_full.width() - hw));
    if (hh * 2 >= m_full.height()) m_center.setY(m_full.height() / 2.0);
    else m_center.setY(qBound(hh, m_center.y(), m_full.height() - hh));
}

QPointF IsDevView::toImage(const QPointF &w, const QRect &pane) const
{
    return m_center + (w - QPointF(pane.center())) / zoom();
}

QPointF IsDevView::toWidget(const QPointF &img, const QRect &pane) const
{
    return QPointF(pane.center()) + (img - m_center) * zoom();
}

int IsDevView::paneAt(const QPointF &p) const
{
    const QVector<QRect> ps = panes();
    for (int i = 0; i < ps.size(); ++i) if (ps[i].contains(p.toPoint())) return i;
    return -1;
}

QRectF IsDevView::visibleImageRect() const
{
    const QRect pane = panes().constLast();
    const QPointF a = toImage(pane.topLeft(), pane), b = toImage(pane.bottomRight(), pane);
    return QRectF(a, b).intersected(QRectF(0, 0, m_full.width(), m_full.height()));
}

void IsDevView::setSamplers(const QVector<QPointF> &pts) { m_samplers = pts; update(); }

void IsDevView::drawImage(QPainter &p, const QRect &pane, bool before, const QRect &clip)
{
    p.save();
    p.setClipRect(clip);
    const QRectF target(toWidget(QPointF(0, 0), pane), toWidget(QPointF(m_full.width(), m_full.height()), pane));
    const QImage &whole = before ? m_before : m_after;
    p.setRenderHint(QPainter::SmoothPixmapTransform, zoom() < 1.0);
    if (!whole.isNull()) p.drawImage(target, whole);
    const QImage &reg = before ? m_regionBefore : m_regionAfter;
    if (!m_regionRect.isEmpty() && !reg.isNull()) {
        const QRectF rt(toWidget(m_regionRect.topLeft(), pane), toWidget(m_regionRect.bottomRight(), pane));
        p.drawImage(rt, reg);
    }
    if (!before && (m_clipSh || m_clipHi)) {
        if (!m_clip.isNull()) p.drawImage(target, m_clip);
        if (!m_regionRect.isEmpty() && !m_regionClip.isNull())
            p.drawImage(QRectF(toWidget(m_regionRect.topLeft(), pane), toWidget(m_regionRect.bottomRight(), pane)), m_regionClip);
    }
    p.setPen(QColor(17, 17, 17));
    p.setBrush(Qt::NoBrush);
    p.drawRect(target.adjusted(-0.5, -0.5, 0.5, 0.5));
    p.restore();
}

void IsDevView::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), QColor(42, 42, 42));
    if (m_full.isEmpty()) return;
    const QVector<QRect> ps = panes();
    auto tag = [&](const QRect &pane, const QString &t, bool right = false) {
        QFont f = font();
        p.setFont(f);
        const int w = p.fontMetrics().horizontalAdvance(t) + 16;
        const QRect r(right ? pane.right() - w - 8 : pane.left() + 8, pane.top() + 8, w, 22);
        p.fillRect(r, QColor(0, 0, 0, 170));
        p.setPen(QColor(230, 230, 230));
        p.drawText(r, Qt::AlignCenter, t);
    };
    if (m_layout == Single) {
        drawImage(p, ps[0], m_beforeOnly, ps[0]);
    } else if (m_layout == SideBySide || m_layout == TopBottom) {
        drawImage(p, ps[0], true, ps[0]);
        drawImage(p, ps[1], false, ps[1]);
        tag(ps[0], i18nc("raw develop", "Before"));
        tag(ps[1], i18nc("raw develop", "After"));
    } else {
        const QRect pane = ps[0];
        const bool lr = m_layout == SplitLeftRight;
        const int cut = lr ? pane.left() + int(pane.width() * m_splitPos) : pane.top() + int(pane.height() * m_splitPos);
        const QRect first = lr ? QRect(pane.left(), pane.top(), cut - pane.left(), pane.height())
                               : QRect(pane.left(), pane.top(), pane.width(), cut - pane.top());
        const QRect second = lr ? QRect(cut, pane.top(), pane.right() - cut + 1, pane.height())
                                : QRect(pane.left(), cut, pane.width(), pane.bottom() - cut + 1);
        drawImage(p, pane, true, first);
        drawImage(p, pane, false, second);
        p.setPen(QPen(QColor(240, 240, 240), 1));
        if (lr) p.drawLine(cut, pane.top(), cut, pane.bottom());
        else p.drawLine(pane.left(), cut, pane.right(), cut);
        tag(pane, i18nc("raw develop", "Before"));
        tag(pane, i18nc("raw develop", "After"), true);
    }
    // colour samplers
    const QRect pane = ps.constLast();
    for (int i = 0; i < m_samplers.size(); ++i) {
        const QPointF w = toWidget(m_samplers[i], pane);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(QColor(0, 0, 0), 3));
        p.drawEllipse(w, 5, 5);
        p.setPen(QPen(QColor(255, 255, 255), 1.2));
        p.drawEllipse(w, 5, 5);
        p.drawText(QRectF(w.x() + 7, w.y() - 2, 20, 14), QString::number(i + 1));
    }
}

void IsDevView::resizeEvent(QResizeEvent *)
{
    clampCenter();
    Q_EMIT viewChanged();
}

void IsDevView::updateCursor()
{
    switch (activeTool()) {
    case Hand: setCursor(m_panning ? Qt::ClosedHandCursor : Qt::OpenHandCursor); break;
    case Zoom: setCursor(Qt::CrossCursor); break;
    case WhiteBalance:
    case Sampler: setCursor(Qt::CrossCursor); break;
    case Targeted: setCursor(Qt::SizeVerCursor); break;
    }
}

void IsDevView::mousePressEvent(QMouseEvent *e)
{
    const int pi = paneAt(e->position());
    if (pi < 0) return;
    const QRect pane = panes()[pi];
    m_pressPos = e->position();
    m_pressCenter = m_center;
    // dragging the split line
    if (m_layout == SplitLeftRight || m_layout == SplitTopBottom) {
        const bool lr = m_layout == SplitLeftRight;
        const double cut = lr ? pane.left() + pane.width() * m_splitPos : pane.top() + pane.height() * m_splitPos;
        if (std::abs((lr ? e->position().x() : e->position().y()) - cut) < 5) { m_draggingSplit = true; return; }
    }
    const QPointF img = toImage(e->position(), pane);
    const bool inside = QRectF(0, 0, m_full.width(), m_full.height()).contains(img);
    if (e->button() == Qt::MiddleButton) { m_panning = true; updateCursor(); return; }
    if (e->button() != Qt::LeftButton) return;
    switch (activeTool()) {
    case Hand: m_panning = true; updateCursor(); break;
    case Zoom: zoomBy((e->modifiers() & Qt::AltModifier) ? 0.5 : 2, e->position()); break;
    case WhiteBalance: if (inside) Q_EMIT whiteBalanceClicked(img); break;
    case Sampler: if (inside) Q_EMIT samplerClicked(img); break;
    case Targeted: if (inside) { m_targeting = true; Q_EMIT targetedStarted(img); } break;
    }
}

void IsDevView::mouseMoveEvent(QMouseEvent *e)
{
    const int pi = paneAt(e->position());
    if (m_draggingSplit) {
        const QRect pane = panes()[0];
        m_splitPos = m_layout == SplitLeftRight ? qBound(0.0, (e->position().x() - pane.left()) / pane.width(), 1.0)
                                                : qBound(0.0, (e->position().y() - pane.top()) / pane.height(), 1.0);
        update();
        return;
    }
    if (m_panning) {
        m_center = m_pressCenter - (e->position() - m_pressPos) / zoom();
        m_fit = false;
        m_zoom = zoom();
        clampCenter();
        update();
        Q_EMIT viewChanged();
        return;
    }
    if (m_targeting) {
        Q_EMIT targetedDragged(-(e->position().y() - m_pressPos.y()) / 2.0);
        return;
    }
    if (pi >= 0) {
        const QPointF img = toImage(e->position(), panes()[pi]);
        Q_EMIT hovered(img, QRectF(0, 0, m_full.width(), m_full.height()).contains(img));
    }
}

void IsDevView::mouseReleaseEvent(QMouseEvent *)
{
    if (m_targeting) Q_EMIT targetedFinished();
    m_panning = m_targeting = m_draggingSplit = false;
    updateCursor();
}

void IsDevView::mouseDoubleClickEvent(QMouseEvent *e)
{
    // PS: double-click the Hand tool = fit, Zoom tool = 100% (handled by the buttons); in the view, Hand double-click fits
    if (activeTool() == Hand) setZoom(0);
    else QWidget::mouseDoubleClickEvent(e);
}

void IsDevView::wheelEvent(QWheelEvent *e)
{
    if (e->modifiers() & (Qt::ControlModifier | Qt::AltModifier)) {
        zoomBy(e->angleDelta().y() > 0 ? 2 : 0.5, e->position());
        return;
    }
    if (m_fit) return;
    const QPointF d = (e->modifiers() & Qt::ShiftModifier) ? QPointF(e->angleDelta().y(), 0) : QPointF(e->angleDelta().x(), e->angleDelta().y());
    m_center -= d / zoom() * 0.5;
    clampCenter();
    update();
    Q_EMIT viewChanged();
}

void IsDevView::leaveEvent(QEvent *) { Q_EMIT hovered(QPointF(), false); }
