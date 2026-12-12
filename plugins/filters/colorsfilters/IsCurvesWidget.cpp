/*
 * ImageStudio: Photoshop-style Curves settings.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "IsCurvesWidget.h"

#include <QApplication>
#include <QComboBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSpinBox>
#include <QSvgRenderer>
#include <QTabletEvent>
#include <QToolButton>
#include <QVBoxLayout>
#include <QtMath>

#include <klocalizedstring.h>

#include <KoColor.h>
#include <KoColorSpace.h>
#include <KoColorModelStandardIds.h>
#include <KisGlobalResourcesInterface.h>
#include <KisViewManager.h>
#include <canvas/kis_canvas2.h>
#include <canvas/kis_coordinates_converter.h>
#include <kis_sequential_iterator.h>
#include <kis_signals_blocker.h>

#include "kis_multichannel_utils.h"
#include "kis_perchannel_filter.h"

namespace {

// ---------------------------------------------------------------- icons
// 20x20 line icons in our own style; CURRENT is the text color.

const char *kOnImage =
    "<svg viewBox='0 0 20 20' fill='none' stroke='CURRENT' stroke-width='1.4' stroke-linecap='round' stroke-linejoin='round'>"
    "<path d='M7 9V4.5a1.2 1.2 0 0 1 2.4 0V9m0-1.5V3.5a1.2 1.2 0 0 1 2.4 0V9m0-1v-3a1.2 1.2 0 0 1 2.4 0v6.5c0 3-2 5.5-5 5.5c-2.2 0-3.4-1-4.6-2.8L2.8 11.5a1.2 1.2 0 0 1 2-1.3L7 12.5'/>"
    "<path d='M15.5 4.5l2-2m0 0v1.6m0-1.6h-1.6M15.5 9.5l2 2m0 0v-1.6m0 1.6h-1.6'/></svg>";
const char *kDropper =
    "<svg viewBox='0 0 20 20' fill='none' stroke='CURRENT' stroke-width='1.3' stroke-linejoin='round'>"
    "<path d='M11 5l4 4l-8 8H3v-4z' fill='FILL'/><path d='M12.5 2.5c1-1 3-1 4 0s1 3 0 4l-1.5 1.5l-4-4z' fill='CURRENT'/></svg>";
const char *kPointMode =
    "<svg viewBox='0 0 20 20' fill='none' stroke='CURRENT' stroke-width='1.4' stroke-linecap='round'>"
    "<path d='M2 13c2.5-5 5-5 8-3s5 2 8-4'/><rect x='8.6' y='8.4' width='2.8' height='2.8' fill='CURRENT' stroke='none'/></svg>";
const char *kPencil =
    "<svg viewBox='0 0 20 20' fill='none' stroke='CURRENT' stroke-width='1.4' stroke-linejoin='round'>"
    "<path d='M4 16l1-4L14 3l3 3l-9 9z'/><path d='M12 5l3 3'/></svg>";
const char *kSmooth =
    "<svg viewBox='0 0 20 20' fill='none' stroke='CURRENT' stroke-width='1.4' stroke-linecap='round'>"
    "<path d='M2 12c3 0 3-5 6-5s3 6 6 6s3-4 4-4'/><path d='M3 5h3M14 15h3'/></svg>";
const char *kClipWarning =
    "<svg viewBox='0 0 20 20' fill='none' stroke='CURRENT' stroke-width='1.3' stroke-linejoin='round'>"
    "<path d='M1.5 16V9l2 2l2-4l2 3l1.5-2V16z' fill='CURRENT' stroke-width='0.8'/><path d='M14 4l5 12H9z'/><path d='M14 9v3.2M14 14.2v.2' stroke-linecap='round'/></svg>";

QIcon svgIcon(QByteArray svg, const QPalette &pal, const QColor &fill = QColor())
{
    QIcon icon;
    for (QPalette::ColorGroup g : {QPalette::Active, QPalette::Disabled}) {
        QByteArray s = svg;
        s.replace("CURRENT", pal.color(g, QPalette::WindowText).name().toLatin1());
        if (fill.isValid()) s.replace("FILL", fill.name().toLatin1());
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

// ---------------------------------------------------------------- presets
// Points are 0..255 input/output pairs. A preset either sets the composite
// curve, or (per channel) the color channels in display order.

struct Preset {
    QString name;
    QList<QList<QPointF>> curves;  // 1 entry: composite; 3 entries: R, G, B
};

QList<QPointF> pts(std::initializer_list<qreal> v)
{
    QList<QPointF> r;
    for (auto it = v.begin(); it != v.end(); it += 2) r << QPointF(*it / 255.0, *(it + 1) / 255.0);
    return r;
}

QList<Preset> presets()
{
    return {
        {i18n("Color Negative"), {pts({0, 255, 255, 0}),
                                        pts({0, 255, 255, 30}),
                                        pts({0, 255, 255, 50})}},
        {i18n("Cross Process"), {pts({0, 0, 64, 42, 191, 212, 255, 255}),
                                       pts({0, 0, 64, 50, 191, 207, 255, 255}),
                                       pts({0, 28, 255, 222})}},
        {i18n("Darker"), {pts({0, 0, 140, 110, 255, 255})}},
        {i18n("Increase Contrast"), {pts({0, 0, 64, 52, 191, 203, 255, 255})}},
        {i18n("Lighter"), {pts({0, 0, 110, 140, 255, 255})}},
        {i18n("Linear Contrast"), {pts({0, 0, 64, 48, 191, 207, 255, 255})}},
        {i18n("Medium Contrast"), {pts({0, 0, 64, 56, 191, 199, 255, 255})}},
        {i18n("Negative"), {pts({0, 255, 255, 0})}},
        {i18n("Strong Contrast"), {pts({0, 0, 64, 40, 191, 215, 255, 255})}},
    };
}

constexpr int kPresetDefault = 0;
constexpr int kPresetCustom = 1;
constexpr int kPresetFirst = 3;  // after a separator

} // namespace

// =================================================================== graph

IsCurveGraph::IsCurveGraph(QWidget *parent)
    : QWidget(parent)
{
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

QRectF IsCurveGraph::plotRect() const
{
    // the largest square that fits, centered left to right
    const qreal side = qMax<qreal>(10, qMin<qreal>(width() - kLeftMargin - kRightMargin, height() - 1 - kBottomMargin));
    const qreal left = qFloor((width() - side - kLeftMargin - kRightMargin) / 2.0) + kLeftMargin;
    return QRectF(left, 1, side, side);
}

// ============================================================ graph area

IsCurveGraphArea::IsCurveGraphArea(IsCurveGraph *graph, QWidget *io, QWidget *parent)
    : QWidget(parent)
    , m_graph(graph)
    , m_io(io)
{
    m_graph->setParent(this);
    m_io->setParent(this);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

QSize IsCurveGraphArea::sizeHint() const
{
    const QSize g = m_graph->sizeHint();
    return QSize(g.width(), g.height() + 4 + m_io->sizeHint().height());
}

QSize IsCurveGraphArea::minimumSizeHint() const
{
    const QSize g = m_graph->minimumSizeHint();
    const QSize io = m_io->sizeHint();
    return QSize(qMax(g.width(), io.width()), g.height() + 4 + io.height());
}

void IsCurveGraphArea::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    place();
}

void IsCurveGraphArea::place()
{
    const int ioH = m_io->sizeHint().height();
    const int side = qMax(IsCurveGraph::kMinSide / 2,
                          qMin(width() - IsCurveGraph::kLeftMargin - IsCurveGraph::kRightMargin,
                               height() - 1 - IsCurveGraph::kBottomMargin - 4 - ioH));
    const int graphH = side + 1 + IsCurveGraph::kBottomMargin;
    // the graph widget spans the width (the plot centers itself in it), so
    // clicks just beside the plot still reach the sliders
    m_graph->setGeometry(0, 0, width(), graphH);
    const int ioW = qMin(width(), m_io->sizeHint().width());
    m_io->setGeometry((width() - ioW) / 2, graphH + 4, ioW, ioH);
}

QPointF IsCurveGraph::toPlot(const QPointF &u) const
{
    const QRectF r = plotRect();
    return QPointF(r.left() + u.x() * r.width(), r.bottom() - u.y() * r.height());
}

QPointF IsCurveGraph::toUnit(const QPointF &p) const
{
    const QRectF r = plotRect();
    return QPointF((p.x() - r.left()) / r.width(), (r.bottom() - p.y()) / r.height());
}

QPolygonF IsCurveGraph::sliderTriangle(bool white) const
{
    const QRectF r = plotRect();
    const auto pts = m_curve.curvePoints();
    const qreal x = pts.isEmpty() ? (white ? 1.0 : 0.0) : (white ? pts.last().x() : pts.first().x());
    const qreal cx = r.left() + x * r.width();
    const qreal top = r.bottom() + 9;
    QPolygonF tri;
    tri << QPointF(cx, top) << QPointF(cx + 5, top + 9) << QPointF(cx - 5, top + 9);
    return tri;
}

void IsCurveGraph::setCurve(const KisCubicCurve &curve)
{
    m_curve = curve;
    if (m_selected >= m_curve.curvePoints().size()) m_selected = -1;
    m_pencil.clear();
    update();
}

void IsCurveGraph::setHistogram(const QVector<int> &bins)
{
    m_hist = bins;
    update();
}

void IsCurveGraph::setMode(Mode mode)
{
    if (m_mode == mode) return;
    if (m_mode == PencilMode && !m_pencil.isEmpty()) {
        pencilToCurve();
    }
    m_mode = mode;
    m_selected = -1;
    if (mode == PencilMode) {
        m_pencil.fill(-1.0, 256);
        for (int i = 0; i < 256; ++i) m_pencil[i] = qBound(0.0, m_curve.value(i / 255.0), 1.0);
    } else {
        m_pencil.clear();
    }
    Q_EMIT selectionChanged();
    update();
}

void IsCurveGraph::setSelectedPoint(int index)
{
    m_selected = index;
    Q_EMIT selectionChanged();
    update();
}

void IsCurveGraph::setMarker(qreal x)
{
    m_marker = x;
    update();
}

void IsCurveGraph::moveSelectedPoint(qreal x, qreal y)
{
    const auto pts = m_curve.curvePoints();
    if (m_selected < 0 || m_selected >= pts.size()) return;
    // keep the order: a point can't pass its neighbours
    const qreal lo = m_selected > 0 ? pts[m_selected - 1].x() + 1.0 / 255 : 0.0;
    const qreal hi = m_selected < pts.size() - 1 ? pts[m_selected + 1].x() - 1.0 / 255 : 1.0;
    m_curve.setPointPosition(m_selected, QPointF(qBound(lo, x, hi), qBound(0.0, y, 1.0)));
    Q_EMIT curveChanged();
    update();
}

int IsCurveGraph::pointAt(const QPointF &pos) const
{
    const auto pts = m_curve.curvePoints();
    int best = -1;
    qreal bestDist = 7.0;
    for (int i = 0; i < pts.size(); ++i) {
        const qreal d = QLineF(toPlot(pts[i].position()), pos).length();
        if (d < bestDist) {
            bestDist = d;
            best = i;
        }
    }
    return best;
}

void IsCurveGraph::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = plotRect();
    const QPalette pal = palette();
    const QColor base = pal.color(QPalette::Base).darker(108);
    const QColor text = pal.color(QPalette::Text);

    p.fillRect(r, base);

    // histogram of the layers below, in the active channel
    if (!m_hist.isEmpty()) {
        int highest = 1;
        for (int v : m_hist) highest = qMax(highest, v);
        QPainterPath hp;
        hp.moveTo(r.bottomLeft());
        const int n = m_hist.size();
        for (int i = 0; i < n; ++i) {
            const qreal x = r.left() + (i + 0.5) * r.width() / n;
            const qreal h = qMin(1.0, qreal(m_hist[i]) / highest) * r.height() * 0.95;
            hp.lineTo(x, r.bottom() - h);
        }
        hp.lineTo(r.bottomRight());
        hp.closeSubpath();
        QColor hc = text;
        hc.setAlpha(70);
        p.fillPath(hp, hc);
    }

    // 4x4 grid, like the default in the classic editor
    QColor grid = pal.color(QPalette::Window).darker(140);
    p.setPen(QPen(grid, 1));
    for (int k = 1; k < 4; ++k) {
        p.drawLine(QPointF(r.left() + r.width() * k / 4, r.top()), QPointF(r.left() + r.width() * k / 4, r.bottom()));
        p.drawLine(QPointF(r.left(), r.top() + r.height() * k / 4), QPointF(r.right(), r.top() + r.height() * k / 4));
    }
    // the identity line, faint
    QColor diag = text;
    diag.setAlpha(45);
    p.setPen(QPen(diag, 1));
    p.drawLine(r.bottomLeft(), r.topRight());
    p.setPen(QPen(grid, 1));
    p.setBrush(Qt::NoBrush);
    p.drawRect(r);

    // gradients: output on the left, input below
    QLinearGradient vg(QPointF(0, r.bottom()), QPointF(0, r.top()));
    vg.setColorAt(0, Qt::black);
    vg.setColorAt(1, Qt::white);
    p.fillRect(QRectF(r.left() - kLeftMargin, r.top(), 5, r.height()), vg);
    QLinearGradient hg(QPointF(r.left(), 0), QPointF(r.right(), 0));
    hg.setColorAt(0, Qt::black);
    hg.setColorAt(1, Qt::white);
    p.fillRect(QRectF(r.left(), r.bottom() + 2, r.width(), 5), hg);

    // black and white point sliders
    p.setPen(QPen(text, 1));
    p.setBrush(Qt::NoBrush);
    p.drawPolygon(sliderTriangle(false));
    p.setBrush(text);
    p.drawPolygon(sliderTriangle(true));

    // the curve
    p.save();
    p.setClipRect(r.adjusted(-1, -1, 1, 1));
    QPainterPath cp;
    if (m_mode == PencilMode && !m_pencil.isEmpty()) {
        bool started = false;
        for (int i = 0; i < 256; ++i) {
            if (m_pencil[i] < 0) { started = false; continue; }
            const QPointF pt = toPlot(QPointF(i / 255.0, m_pencil[i]));
            if (!started) { cp.moveTo(pt); started = true; } else { cp.lineTo(pt); }
        }
    } else {
        const int steps = qMax(64, int(r.width()));
        for (int i = 0; i <= steps; ++i) {
            const qreal x = qreal(i) / steps;
            const QPointF pt = toPlot(QPointF(x, qBound(0.0, m_curve.value(x), 1.0)));
            if (i == 0) cp.moveTo(pt); else cp.lineTo(pt);
        }
    }
    p.setPen(QPen(text.lighter(120), 1.6));
    p.setBrush(Qt::NoBrush);
    p.drawPath(cp);
    p.restore();

    // points: hollow squares, the selected one filled
    if (m_mode == PointMode) {
        const auto pts = m_curve.curvePoints();
        for (int i = 0; i < pts.size(); ++i) {
            const QPointF c = toPlot(pts[i].position());
            const QRectF box(c.x() - 3.5, c.y() - 3.5, 7, 7);
            p.setPen(QPen(text, 1));
            p.setBrush(i == m_selected ? QBrush(text) : QBrush(base));
            p.drawRect(box);
        }
    }

    // on-image adjust: where the color under the pointer sits
    if (m_marker >= 0.0) {
        const QPointF c = toPlot(QPointF(m_marker, qBound(0.0, m_curve.value(m_marker), 1.0)));
        p.setPen(QPen(text, 1.2));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(c, 4.5, 4.5);
    }
}

void IsCurveGraph::mousePressEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton) return;
    const QPointF pos = e->position();

    // black / white point sliders
    if (sliderTriangle(false).boundingRect().adjusted(-3, -3, 3, 3).contains(pos)) {
        m_draggingSlider = 1;
        return;
    }
    if (sliderTriangle(true).boundingRect().adjusted(-3, -3, 3, 3).contains(pos)) {
        m_draggingSlider = 2;
        return;
    }

    if (m_mode == PencilMode) {
        if (m_pencil.isEmpty()) m_pencil.fill(-1.0, 256);
        m_pencilActive = true;
        m_lastPencil = toUnit(pos);
        pencilTo(m_lastPencil);
        return;
    }

    int idx = pointAt(pos);
    if (idx < 0 && plotRect().adjusted(-4, -4, 4, 4).contains(pos)) {
        // a click on or near the curve adds a point there
        const QPointF u = toUnit(pos);
        const qreal x = qBound(0.0, u.x(), 1.0);
        const auto pts = m_curve.curvePoints();
        for (const auto &cp : pts) {
            if (qAbs(cp.x() - x) < 2.0 / 255) return;
        }
        idx = m_curve.addPoint(QPointF(x, qBound(0.0, u.y(), 1.0)));
        Q_EMIT curveChanged();
    }
    m_selected = idx;
    m_dragging = idx;
    m_dragRemoves = false;
    Q_EMIT selectionChanged();
    update();
}

void IsCurveGraph::mouseMoveEvent(QMouseEvent *e)
{
    const QPointF pos = e->position();
    const QPointF u = toUnit(pos);

    if (m_draggingSlider) {
        const auto pts = m_curve.curvePoints();
        if (pts.size() < 2) return;
        if (m_draggingSlider == 1) {
            const qreal hi = pts[1].x() - 1.0 / 255;
            m_curve.setPointPosition(0, QPointF(qBound(0.0, u.x(), hi), pts[0].y()));
            m_selected = 0;
        } else {
            const int last = pts.size() - 1;
            const qreal lo = pts[last - 1].x() + 1.0 / 255;
            m_curve.setPointPosition(last, QPointF(qBound(lo, u.x(), 1.0), pts[last].y()));
            m_selected = last;
        }
        Q_EMIT curveChanged();
        Q_EMIT selectionChanged();
        update();
        return;
    }

    if (m_mode == PencilMode && m_pencilActive) {
        pencilTo(u);
        return;
    }

    if (m_dragging >= 0) {
        const auto pts = m_curve.curvePoints();
        const bool endPoint = m_dragging == 0 || m_dragging == pts.size() - 1;
        // dragging a middle point out of the graph removes it, as in PS
        const bool outside = !plotRect().adjusted(-12, -12, 12, 12).contains(pos);
        if (outside && !endPoint && pts.size() > 2) {
            m_dragRemoves = true;
            update();
            return;
        }
        m_dragRemoves = false;
        m_selected = m_dragging;
        moveSelectedPoint(u.x(), u.y());
        Q_EMIT selectionChanged();
    }
}

void IsCurveGraph::mouseReleaseEvent(QMouseEvent *)
{
    if (m_dragging >= 0 && m_dragRemoves) {
        m_curve.removePoint(m_dragging);
        m_selected = -1;
        Q_EMIT curveChanged();
        Q_EMIT selectionChanged();
    }
    if (m_pencilActive) {
        m_pencilActive = false;
        // the freehand line becomes the curve right away, so the image
        // follows the pencil
        pencilToCurve();
    }
    m_dragging = -1;
    m_draggingSlider = 0;
    m_dragRemoves = false;
    update();
}

void IsCurveGraph::keyPressEvent(QKeyEvent *e)
{
    const auto pts = m_curve.curvePoints();
    if ((e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace) &&
        m_selected > 0 && m_selected < pts.size() - 1) {
        m_curve.removePoint(m_selected);
        m_selected = -1;
        Q_EMIT curveChanged();
        Q_EMIT selectionChanged();
        update();
        return;
    }
    if (m_selected >= 0 && m_selected < pts.size()) {
        const qreal step = (e->modifiers() & Qt::ShiftModifier) ? 10.0 / 255 : 1.0 / 255;
        QPointF p = pts[m_selected].position();
        switch (e->key()) {
        case Qt::Key_Up: p.ry() += step; break;
        case Qt::Key_Down: p.ry() -= step; break;
        case Qt::Key_Left: p.rx() -= step; break;
        case Qt::Key_Right: p.rx() += step; break;
        default: QWidget::keyPressEvent(e); return;
        }
        moveSelectedPoint(p.x(), p.y());
        Q_EMIT selectionChanged();
        return;
    }
    QWidget::keyPressEvent(e);
}

void IsCurveGraph::pencilTo(const QPointF &u)
{
    const int x0 = qBound(0, qRound(m_lastPencil.x() * 255), 255);
    const int x1 = qBound(0, qRound(u.x() * 255), 255);
    const qreal y0 = qBound(0.0, m_lastPencil.y(), 1.0);
    const qreal y1 = qBound(0.0, u.y(), 1.0);
    if (x0 == x1) {
        m_pencil[x1] = y1;
    } else {
        const int step = x1 > x0 ? 1 : -1;
        for (int x = x0; x != x1 + step; x += step) {
            const qreal t = qreal(x - x0) / (x1 - x0);
            m_pencil[x] = y0 + (y1 - y0) * t;
        }
    }
    m_lastPencil = u;
    update();
}

void IsCurveGraph::pencilToCurve()
{
    if (m_pencil.size() != 256) return;
    // fill gaps from the current curve, then sample every 8 levels: dense
    // enough to follow the drawing, few enough to edit later
    QVector<qreal> v = m_pencil;
    for (int i = 0; i < 256; ++i) {
        if (v[i] < 0) v[i] = qBound(0.0, m_curve.value(i / 255.0), 1.0);
    }
    QList<QPointF> pts;
    for (int i = 0; i < 256; i += 8) pts << QPointF(i / 255.0, v[i]);
    pts << QPointF(1.0, v[255]);
    m_curve.setPoints(pts);
    m_pencil = v;
    Q_EMIT curveChanged();
}

void IsCurveGraph::smoothPencil()
{
    if (m_mode != PencilMode) return;
    if (m_pencil.size() != 256) {
        m_pencil.resize(256);
        for (int i = 0; i < 256; ++i) m_pencil[i] = qBound(0.0, m_curve.value(i / 255.0), 1.0);
    }
    QVector<qreal> v = m_pencil;
    for (int i = 0; i < 256; ++i) if (v[i] < 0) v[i] = qBound(0.0, m_curve.value(i / 255.0), 1.0);
    QVector<qreal> s(256);
    const int radius = 6;
    for (int i = 0; i < 256; ++i) {
        qreal sum = 0;
        int n = 0;
        for (int k = qMax(0, i - radius); k <= qMin(255, i + radius); ++k) { sum += v[k]; ++n; }
        s[i] = sum / n;
    }
    m_pencil = s;
    pencilToCurve();
    update();
}

// ================================================================== widget

IsCurvesConfigWidget::IsCurvesConfigWidget(QWidget *parent, KisPaintDeviceSP dev)
    : KisConfigWidget(parent)
    , m_dev(dev)
{
    m_virtualChannels = KisMultiChannelFilter::getVirtualChannels(dev->compositionSourceColorSpace());
    for (int i = 0; i < m_virtualChannels.size(); ++i) {
        if (m_virtualChannels[i].type() == VirtualChannelInfo::ALL_COLORS) m_allColorsVChannel = i;
    }

    QVBoxLayout *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(6);

    // Preset
    QHBoxLayout *presetRow = new QHBoxLayout();
    presetRow->setSpacing(6);
    presetRow->addWidget(new QLabel(i18n("Preset:"), this));
    m_preset = new QComboBox(this);
    m_preset->addItem(i18n("Default"));
    m_preset->addItem(i18n("Custom"));
    m_preset->insertSeparator(2);
    Q_FOREACH (const Preset &pr, presets()) m_preset->addItem(pr.name);
    presetRow->addWidget(m_preset, 1);
    v->addLayout(presetRow);

    // on-image adjust, channel, Auto
    QHBoxLayout *channelRow = new QHBoxLayout();
    channelRow->setSpacing(6);
    m_onImage = toolButton(kOnImage, i18n("Click and drag in image to modify the curve"), true);
    m_channel = new QComboBox(this);
    QPushButton *autoButton = new QPushButton(i18n("Auto"), this);
    channelRow->addWidget(m_onImage);
    channelRow->addWidget(m_channel, 1);
    channelRow->addWidget(autoButton);
    v->addLayout(channelRow);

    // tool column + graph
    QHBoxLayout *body = new QHBoxLayout();
    body->setSpacing(6);
    QVBoxLayout *tools = new QVBoxLayout();
    tools->setSpacing(2);
    const QPalette pal = palette();
    m_dropBlack = toolButton(kDropper, i18n("Sample in image to set black point"), true);
    m_dropBlack->setIcon(svgIcon(kDropper, pal, Qt::black));
    m_dropGray = toolButton(kDropper, i18n("Sample in image to set gray point"), true);
    m_dropGray->setIcon(svgIcon(kDropper, pal, QColor(128, 128, 128)));
    m_dropWhite = toolButton(kDropper, i18n("Sample in image to set white point"), true);
    m_dropWhite->setIcon(svgIcon(kDropper, pal, Qt::white));
    m_pointMode = toolButton(kPointMode, i18n("Edit points to modify the curve"), true);
    m_pencilMode = toolButton(kPencil, i18n("Draw to modify the curve"), true);
    m_smooth = toolButton(kSmooth, i18n("Smooth the curve values"), false);
    m_clipWarning = toolButton(kClipWarning, i18n("Show clipping for black/white points"), true);
    // the warning needs a canvas overlay the engine doesn't have yet
    m_clipWarning->setEnabled(false);
    m_pointMode->setChecked(true);
    m_smooth->setEnabled(false);
    for (QToolButton *b : {m_dropBlack, m_dropGray, m_dropWhite}) tools->addWidget(b);
    tools->addSpacing(8);
    for (QToolButton *b : {m_pointMode, m_pencilMode, m_smooth}) tools->addWidget(b);
    // PS keeps the clipping toggle only a little apart from the curve tools
    tools->addSpacing(3);
    tools->addWidget(m_clipWarning);
    tools->addStretch(1);
    body->addLayout(tools);

    m_graph = new IsCurveGraph(this);

    // Input / Output of the selected point, right under the graph
    QWidget *ioBox = new QWidget(this);
    QHBoxLayout *io = new QHBoxLayout(ioBox);
    io->setContentsMargins(0, 0, 0, 0);
    io->setSpacing(6);
    io->addWidget(new QLabel(i18n("Input:"), ioBox));
    m_input = new QSpinBox(ioBox);
    m_input->setRange(0, 255);
    io->addWidget(m_input);
    io->addSpacing(12);
    io->addWidget(new QLabel(i18n("Output:"), ioBox));
    m_output = new QSpinBox(ioBox);
    m_output->setRange(0, 255);
    io->addWidget(m_output);

    body->addWidget(new IsCurveGraphArea(m_graph, ioBox, this), 1);
    v->addLayout(body, 1);
    // like PS the settings fill the Properties panel's height; the graph
    // shrinks to fit instead of scrolling
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
    for (QSpinBox *s : {m_input, m_output}) {
        s->setButtonSymbols(QAbstractSpinBox::NoButtons);
        s->setFixedWidth(46);
        s->setEnabled(false);
        s->setSpecialValueText(QString());
    }

    buildChannelList();
    computeHistograms();
    resetToDefaults();

    connect(m_channel, SIGNAL(activated(int)), SLOT(slotChannelChanged(int)));
    connect(m_preset, SIGNAL(activated(int)), SLOT(slotPresetChanged(int)));
    connect(m_graph, SIGNAL(curveChanged()), SLOT(slotCurveChanged()));
    connect(m_graph, SIGNAL(selectionChanged()), SLOT(slotSelectionChanged()));
    connect(m_input, SIGNAL(editingFinished()), SLOT(slotInputOutputEdited()));
    connect(m_output, SIGNAL(editingFinished()), SLOT(slotInputOutputEdited()));
    connect(autoButton, SIGNAL(clicked()), SLOT(slotAuto()));
    connect(m_smooth, &QToolButton::clicked, m_graph, &IsCurveGraph::smoothPencil);
    connect(m_pointMode, &QToolButton::clicked, this, [this]() {
        m_pointMode->setChecked(true);
        m_pencilMode->setChecked(false);
        m_smooth->setEnabled(false);
        m_graph->setMode(IsCurveGraph::PointMode);
    });
    connect(m_pencilMode, &QToolButton::clicked, this, [this]() {
        m_pencilMode->setChecked(true);
        m_pointMode->setChecked(false);
        m_smooth->setEnabled(true);
        m_graph->setMode(IsCurveGraph::PencilMode);
    });
    for (QToolButton *b : {m_onImage, m_dropBlack, m_dropGray, m_dropWhite}) {
        connect(b, SIGNAL(toggled(bool)), SLOT(slotPickToolToggled(bool)));
    }
}

IsCurvesConfigWidget::~IsCurvesConfigWidget()
{
    setCanvasFilter(false);
}

QToolButton *IsCurvesConfigWidget::toolButton(const QString &svg, const QString &tip, bool checkable)
{
    QToolButton *b = new QToolButton(this);
    b->setAutoRaise(true);
    b->setCheckable(checkable);
    b->setFixedSize(28, 28);
    b->setIconSize(QSize(20, 20));
    b->setStyleSheet(QStringLiteral(
        "QToolButton { border: 1px solid transparent; border-radius: 2px; background: transparent; padding: 0px; }"
        "QToolButton:checked { border: 1px solid rgba(0,0,0,70); background: rgba(0,0,0,45); }"
        "QToolButton:hover:!checked { border: 1px solid rgba(255,255,255,25); }"));
    b->setIcon(svgIcon(svg.toLatin1(), palette()));
    b->setToolTip(tip);
    return b;
}

void IsCurvesConfigWidget::buildChannelList()
{
    // like PS: the composite first ("RGB", "CMYK", ...), then each color
    // channel; alpha and Krita's hue/saturation/lightness curves are kept in
    // the configuration but not listed
    const KoColorSpace *cs = m_dev->compositionSourceColorSpace();
    QString composite = cs->colorModelId().name();
    if (cs->colorModelId() == RGBAColorModelID) composite = i18n("RGB");
    else if (cs->colorModelId() == CMYKAColorModelID) composite = i18n("CMYK");
    else if (cs->colorModelId() == LABAColorModelID) composite = i18n("Lab");

    m_channel->clear();
    m_comboToVChannel.clear();
    if (m_allColorsVChannel >= 0) {
        m_channel->addItem(composite);
        m_comboToVChannel << m_allColorsVChannel;
    }
    for (int i = 0; i < m_virtualChannels.size(); ++i) {
        const VirtualChannelInfo &info = m_virtualChannels[i];
        if (info.type() != VirtualChannelInfo::REAL || info.isAlpha()) continue;
        m_channel->addItem(info.name());
        m_comboToVChannel << i;
    }
    if (m_comboToVChannel.isEmpty()) {
        for (int i = 0; i < m_virtualChannels.size(); ++i) {
            m_channel->addItem(m_virtualChannels[i].name());
            m_comboToVChannel << i;
        }
    }
    m_activeVChannel = m_comboToVChannel.value(0, 0);
}

void IsCurvesConfigWidget::computeHistograms()
{
    m_histograms = QVector<QVector<int>>(m_virtualChannels.size(), QVector<int>(256, 0));
    const QRect bounds = m_dev->exactBounds();
    if (bounds.isEmpty()) return;

    // a downscaled copy is plenty for a 256-bin histogram
    const qreal scale = qMin(1.0, 512.0 / qMax(bounds.width(), bounds.height()));
    KisPaintDeviceSP src = m_dev;
    QRect rect = bounds;
    if (scale < 1.0) {
        const int w = qMax(1, qRound(bounds.width() * scale));
        const int h = qMax(1, qRound(bounds.height() * scale));
        src = m_dev->createThumbnailDevice(w, h, bounds);
        rect = QRect(0, 0, w, h);
    }
    const KoColorSpace *cs = src->colorSpace();
    QVector<float> vals(cs->channelCount());

    QVector<int> colorIdx;
    int alphaIdx = -1;
    for (const VirtualChannelInfo &info : m_virtualChannels) {
        if (info.type() != VirtualChannelInfo::REAL) continue;
        if (info.isAlpha()) alphaIdx = info.pixelIndex();
        else colorIdx << info.pixelIndex();
    }

    KisSequentialConstIterator it(src, rect);
    while (it.nextPixel()) {
        cs->normalisedChannelsValue(it.rawDataConst(), vals);
        if (alphaIdx >= 0 && vals[alphaIdx] < 0.5f) continue;
        float sum = 0;
        for (int i = 0; i < m_virtualChannels.size(); ++i) {
            const VirtualChannelInfo &info = m_virtualChannels[i];
            if (info.type() != VirtualChannelInfo::REAL) continue;
            const int bin = qBound(0, int(vals[info.pixelIndex()] * 255.0f + 0.5f), 255);
            m_histograms[i][bin]++;
        }
        for (int ci : colorIdx) sum += vals[ci];
        if (m_allColorsVChannel >= 0 && !colorIdx.isEmpty()) {
            const int bin = qBound(0, int(sum / colorIdx.size() * 255.0f + 0.5f), 255);
            m_histograms[m_allColorsVChannel][bin]++;
        }
    }
}

void IsCurvesConfigWidget::resetToDefaults()
{
    KisPerChannelFilterConfiguration def(m_virtualChannels.size(), KisGlobalResourcesInterface::instance());
    QList<KisCubicCurve> curves = def.curves();
    for (int i = 0; i < curves.size() && i < m_virtualChannels.size(); ++i) curves[i].setName(m_virtualChannels[i].name());
    m_curves = curves;
    showChannel(m_activeVChannel);
}

void IsCurvesConfigWidget::showChannel(int vchannel)
{
    if (vchannel < 0 || vchannel >= m_curves.size()) return;
    m_activeVChannel = vchannel;
    {
        KisSignalsBlocker b(m_graph, m_channel);
        m_graph->setCurve(m_curves[vchannel]);
        m_graph->setHistogram(m_histograms.value(vchannel));
        m_channel->setCurrentIndex(qMax(0, m_comboToVChannel.indexOf(vchannel)));
    }
    slotSelectionChanged();
}

int IsCurvesConfigWidget::activeComboVChannel() const
{
    return m_comboToVChannel.value(m_channel->currentIndex(), m_activeVChannel);
}

void IsCurvesConfigWidget::setConfiguration(const KisPropertiesConfigurationSP config)
{
    const KisMultiChannelFilterConfiguration *cfg =
        dynamic_cast<const KisMultiChannelFilterConfiguration *>(config.data());
    if (!cfg) return;

    KisPerChannelFilterConfiguration def(m_virtualChannels.size(), KisGlobalResourcesInterface::instance());
    QList<KisCubicCurve> curves = def.curves();

    if (cfg->curves().size() == m_virtualChannels.size()) {
        curves = cfg->curves();
    } else if (!cfg->curves().isEmpty() && cfg->curves().size() < m_virtualChannels.size()) {
        // a configuration from an older version, with fewer channels: map
        // each channel it has onto ours, the rest stay at their defaults
        const KoColorSpace *cs = m_dev->compositionSourceColorSpace();
        const QVector<VirtualChannelInfo> detected =
            KisMultiChannelUtils::getVirtualChannels(cs, cfg->curves().size());
        for (int s = 0; s < detected.size() && s < cfg->curves().size(); ++s) {
            for (int d = 0; d < m_virtualChannels.size(); ++d) {
                const VirtualChannelInfo &a = detected[s];
                const VirtualChannelInfo &b = m_virtualChannels[d];
                if (a.type() == b.type() && (a.type() != VirtualChannelInfo::REAL || a.pixelIndex() == b.pixelIndex())) {
                    curves[d] = cfg->curves()[s];
                    break;
                }
            }
        }
    }
    for (int i = 0; i < curves.size() && i < m_virtualChannels.size(); ++i) curves[i].setName(m_virtualChannels[i].name());
    m_curves = curves;

    int active = config->hasProperty("activeCurve") ? config->getInt("activeCurve") : m_comboToVChannel.value(0, 0);
    if (!m_comboToVChannel.contains(active)) active = m_comboToVChannel.value(0, 0);
    showChannel(active);

    // which preset this matches, if any
    KisSignalsBlocker b(m_preset);
    bool isDefault = true;
    for (int i = 0; i < m_curves.size(); ++i) {
        if (!(m_curves[i] == def.curves()[i])) { isDefault = false; break; }
    }
    m_preset->setCurrentIndex(isDefault ? kPresetDefault : kPresetCustom);
}

KisPropertiesConfigurationSP IsCurvesConfigWidget::configuration() const
{
    KisPerChannelFilterConfiguration *cfg =
        new KisPerChannelFilterConfiguration(m_virtualChannels.size(), KisGlobalResourcesInterface::instance());
    QList<KisCubicCurve> curves = m_curves;
    cfg->setCurves(curves);
    cfg->setActiveCurve(m_activeVChannel);
    return cfg;
}

void IsCurvesConfigWidget::setCurves(const QList<KisCubicCurve> &curves)
{
    m_curves = curves;
    showChannel(m_activeVChannel);
    Q_EMIT sigConfigurationItemChanged();
}

void IsCurvesConfigWidget::markCustom()
{
    if (m_blockPreset) return;
    KisSignalsBlocker b(m_preset);
    m_preset->setCurrentIndex(kPresetCustom);
}

void IsCurvesConfigWidget::slotChannelChanged(int index)
{
    showChannel(m_comboToVChannel.value(index, m_activeVChannel));
    Q_EMIT sigConfigurationItemChanged();  // the active curve is saved too
}

void IsCurvesConfigWidget::slotPresetChanged(int index)
{
    KisPerChannelFilterConfiguration def(m_virtualChannels.size(), KisGlobalResourcesInterface::instance());
    QList<KisCubicCurve> curves = def.curves();
    for (int i = 0; i < curves.size() && i < m_virtualChannels.size(); ++i) curves[i].setName(m_virtualChannels[i].name());

    if (index == kPresetCustom) return;
    if (index >= kPresetFirst) {
        const QList<Preset> list = presets();
        const int pi = index - kPresetFirst;
        if (pi < 0 || pi >= list.size()) return;
        const Preset &pr = list[pi];
        if (pr.curves.size() == 1 && m_allColorsVChannel >= 0) {
            curves[m_allColorsVChannel] = KisCubicCurve(pr.curves[0]);
        } else {
            // per channel: the color channels in display order (R, G, B)
            for (int c = 0; c < pr.curves.size() && c + 1 < m_comboToVChannel.size(); ++c) {
                curves[m_comboToVChannel[c + 1]] = KisCubicCurve(pr.curves[c]);
            }
        }
    }
    m_blockPreset = true;
    setCurves(curves);
    m_blockPreset = false;
}

void IsCurvesConfigWidget::slotCurveChanged()
{
    if (m_activeVChannel >= 0 && m_activeVChannel < m_curves.size()) {
        m_curves[m_activeVChannel] = m_graph->curve();
    }
    markCustom();
    slotSelectionChanged();
    Q_EMIT sigConfigurationItemChanged();
}

void IsCurvesConfigWidget::slotSelectionChanged()
{
    const int sel = m_graph->selectedPoint();
    const auto pts = m_graph->curve().curvePoints();
    const bool has = sel >= 0 && sel < pts.size();
    KisSignalsBlocker b(m_input, m_output);
    m_input->setEnabled(has);
    m_output->setEnabled(has);
    if (has) {
        m_input->setValue(qRound(pts[sel].x() * 255));
        m_output->setValue(qRound(pts[sel].y() * 255));
    } else {
        m_input->clear();
        m_output->clear();
    }
}

void IsCurvesConfigWidget::slotInputOutputEdited()
{
    if (m_graph->selectedPoint() < 0) return;
    m_graph->moveSelectedPoint(m_input->value() / 255.0, m_output->value() / 255.0);
}

void IsCurvesConfigWidget::slotAuto()
{
    // like the default "Enhance Per Channel Contrast": each color channel's
    // black and white points go to where 0.1% of the pixels clip
    KisPerChannelFilterConfiguration def(m_virtualChannels.size(), KisGlobalResourcesInterface::instance());
    QList<KisCubicCurve> curves = def.curves();
    for (int i = 0; i < curves.size() && i < m_virtualChannels.size(); ++i) curves[i].setName(m_virtualChannels[i].name());

    for (int combo = 1; combo < m_comboToVChannel.size(); ++combo) {
        const int vc = m_comboToVChannel[combo];
        const QVector<int> &h = m_histograms.value(vc);
        if (h.size() != 256) continue;
        qint64 total = 0;
        for (int n : h) total += n;
        if (total == 0) continue;
        const qint64 clip = qMax<qint64>(1, total / 1000);
        int lo = 0, hi = 255;
        qint64 acc = 0;
        while (lo < 255 && (acc += h[lo]) < clip) ++lo;
        acc = 0;
        while (hi > 0 && (acc += h[hi]) < clip) --hi;
        if (hi - lo < 8) continue;
        curves[vc] = KisCubicCurve(QList<QPointF>{QPointF(lo / 255.0, 0.0), QPointF(hi / 255.0, 1.0)});
    }
    setCurves(curves);
    markCustom();
}

// ---------------------------------------------------------- canvas picking

void IsCurvesConfigWidget::setView(KisViewManager *view)
{
    setCanvasFilter(false);
    m_view = view;
    if (m_pick != NoPick) setCanvasFilter(true);
}

void IsCurvesConfigWidget::setCanvasFilter(bool on)
{
    if (m_canvasWidget) {
        m_canvasWidget->removeEventFilter(this);
        m_canvasWidget = nullptr;
    }
    if (on && m_view && m_view->canvasBase()) {
        m_canvasWidget = m_view->canvasBase()->canvasWidget();
        if (m_canvasWidget) m_canvasWidget->installEventFilter(this);
    }
    m_graph->setMarker(-1.0);
}

void IsCurvesConfigWidget::slotPickToolToggled(bool on)
{
    QToolButton *src = qobject_cast<QToolButton *>(sender());
    if (on) {
        // one picking tool at a time
        for (QToolButton *b : {m_onImage, m_dropBlack, m_dropGray, m_dropWhite}) {
            if (b != src && b->isChecked()) {
                KisSignalsBlocker bl(b);
                b->setChecked(false);
            }
        }
        m_pick = src == m_onImage ? PickOnImage : src == m_dropBlack ? PickBlack
               : src == m_dropGray ? PickGray : PickWhite;
        setCanvasFilter(true);
    } else if ((src == m_onImage && m_pick == PickOnImage) || (src == m_dropBlack && m_pick == PickBlack) ||
               (src == m_dropGray && m_pick == PickGray) || (src == m_dropWhite && m_pick == PickWhite)) {
        m_pick = NoPick;
        setCanvasFilter(false);
    }
}

bool IsCurvesConfigWidget::sampleAt(const QPointF &widgetPos, QVector<float> &values) const
{
    if (!m_view || !m_view->canvasBase()) return false;
    const QPointF imagePos = m_view->canvasBase()->coordinatesConverter()->widgetToImage(widgetPos);
    KoColor color(m_dev->colorSpace());
    if (!m_dev->pixel(qFloor(imagePos.x()), qFloor(imagePos.y()), &color)) return false;
    values.resize(color.colorSpace()->channelCount());
    color.colorSpace()->normalisedChannelsValue(color.data(), values);
    return true;
}

void IsCurvesConfigWidget::applyPick(Pick pick, const QVector<float> &values)
{
    // black / gray / white points: each color channel's curve maps the
    // sampled value to 0, its average, or 1, as in PS
    float avg = 0;
    int n = 0;
    for (int combo = 1; combo < m_comboToVChannel.size(); ++combo) {
        avg += values.value(m_virtualChannels[m_comboToVChannel[combo]].pixelIndex());
        ++n;
    }
    if (n == 0) return;
    avg /= n;

    QList<KisCubicCurve> curves = m_curves;
    for (int combo = 1; combo < m_comboToVChannel.size(); ++combo) {
        const int vc = m_comboToVChannel[combo];
        const qreal x = qBound(0.0, qreal(values.value(m_virtualChannels[vc].pixelIndex())), 1.0);
        KisCubicCurve &c = curves[vc];
        QList<QPointF> pts;
        Q_FOREACH (const KisCubicCurvePoint &p, c.curvePoints()) pts << p.position();
        if (pick == PickBlack) {
            pts.erase(std::remove_if(pts.begin(), pts.end(), [x](const QPointF &p) { return p.x() <= x; }), pts.end());
            pts.prepend(QPointF(x, 0.0));
            if (pts.size() < 2) pts << QPointF(1.0, 1.0);
        } else if (pick == PickWhite) {
            pts.erase(std::remove_if(pts.begin(), pts.end(), [x](const QPointF &p) { return p.x() >= x; }), pts.end());
            pts.append(QPointF(x, 1.0));
            if (pts.size() < 2) pts.prepend(QPointF(0.0, 0.0));
        } else if (pick == PickGray) {
            if (x <= 0.0 || x >= 1.0) continue;
            pts.erase(std::remove_if(pts.begin(), pts.end(), [x](const QPointF &p) {
                return p.x() > 0.0 && p.x() < 1.0 && qAbs(p.x() - x) < 0.02; }), pts.end());
            pts << QPointF(x, avg);
            std::sort(pts.begin(), pts.end(), [](const QPointF &a, const QPointF &b) { return a.x() < b.x(); });
        }
        c.setPoints(pts);
    }
    setCurves(curves);
    markCustom();
}

bool IsCurvesConfigWidget::eventFilter(QObject *watched, QEvent *event)
{
    if (watched != m_canvasWidget || m_pick == NoPick) return KisConfigWidget::eventFilter(watched, event);

    QPointF pos;
    enum { None, Press, Move, Release } kind = None;
    bool leftDown = false;
    switch (event->type()) {
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonDblClick: {
        QMouseEvent *e = static_cast<QMouseEvent *>(event);
        if (e->button() != Qt::LeftButton) return false;
        pos = e->position(); kind = Press; break;
    }
    case QEvent::MouseMove: {
        QMouseEvent *e = static_cast<QMouseEvent *>(event);
        pos = e->position(); kind = Move; leftDown = e->buttons() & Qt::LeftButton; break;
    }
    case QEvent::MouseButtonRelease: {
        QMouseEvent *e = static_cast<QMouseEvent *>(event);
        if (e->button() != Qt::LeftButton) return false;
        pos = e->position(); kind = Release; break;
    }
    case QEvent::TabletPress: {
        QTabletEvent *e = static_cast<QTabletEvent *>(event);
        pos = e->position(); kind = Press; break;
    }
    case QEvent::TabletMove: {
        QTabletEvent *e = static_cast<QTabletEvent *>(event);
        pos = e->position(); kind = Move; leftDown = e->buttons() & Qt::LeftButton; break;
    }
    case QEvent::TabletRelease: {
        QTabletEvent *e = static_cast<QTabletEvent *>(event);
        pos = e->position(); kind = Release; break;
    }
    default:
        return KisConfigWidget::eventFilter(watched, event);
    }

    QVector<float> values;
    const bool sampled = sampleAt(pos, values);

    // where the color sits on the active curve
    auto curveX = [&]() -> qreal {
        const VirtualChannelInfo &info = m_virtualChannels[m_activeVChannel];
        if (info.type() == VirtualChannelInfo::REAL) return qBound(0.0, qreal(values.value(info.pixelIndex())), 1.0);
        float sum = 0;
        int n = 0;
        for (int combo = 1; combo < m_comboToVChannel.size(); ++combo) {
            sum += values.value(m_virtualChannels[m_comboToVChannel[combo]].pixelIndex());
            ++n;
        }
        return n ? qBound(0.0, qreal(sum / n), 1.0) : 0.0;
    };

    if (m_pick == PickOnImage) {
        if (kind == Press && sampled) {
            const qreal x = curveX();
            KisCubicCurve c = m_curves[m_activeVChannel];
            int idx = -1;
            const auto pts = c.curvePoints();
            for (int i = 0; i < pts.size(); ++i) {
                if (qAbs(pts[i].x() - x) < 3.0 / 255) { idx = i; break; }
            }
            if (idx < 0) idx = c.addPoint(QPointF(x, qBound(0.0, c.value(x), 1.0)));
            m_curves[m_activeVChannel] = c;
            m_graph->setCurve(c);
            m_graph->setSelectedPoint(idx);
            m_onImagePoint = idx;
            m_onImageStartY = c.curvePoints()[idx].y();
            m_onImagePressPos = pos;
            m_onImageDragging = true;
            slotCurveChanged();
            event->accept();
            return true;
        }
        if (kind == Move) {
            if (m_onImageDragging && leftDown) {
                // up brightens, down darkens
                const qreal dy = (m_onImagePressPos.y() - pos.y()) / 300.0;
                const auto pts = m_graph->curve().curvePoints();
                if (m_onImagePoint >= 0 && m_onImagePoint < pts.size()) {
                    m_graph->setSelectedPoint(m_onImagePoint);
                    m_graph->moveSelectedPoint(pts[m_onImagePoint].x(), m_onImageStartY + dy);
                }
                event->accept();
                return true;
            }
            m_graph->setMarker(sampled ? curveX() : -1.0);
            return false;
        }
        if (kind == Release && m_onImageDragging) {
            m_onImageDragging = false;
            event->accept();
            return true;
        }
        return false;
    }

    // eyedroppers
    if (kind == Press) {
        if (sampled) applyPick(m_pick, values);
        event->accept();
        return true;
    }
    if (kind == Release) {
        event->accept();
        return true;
    }
    if (kind == Move) {
        m_graph->setMarker(sampled ? curveX() : -1.0);
        return leftDown;
    }
    return false;
}
