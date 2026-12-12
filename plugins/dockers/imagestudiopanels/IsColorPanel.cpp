/*
 * ImageStudio: the Photoshop-style Color panel.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "IsColorPanel.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QClipboard>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QRegularExpressionValidator>
#include <QSpinBox>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <QtMath>

#ifdef IS_COLOR_PANEL_STANDALONE
#define i18n(text) QString::fromUtf8(text)
#define i18nc(ctx, text) QString::fromUtf8(text)
#else
#include <klocalizedstring.h>
#endif

namespace {

// Sizes in logical pixels (see the UI Spec, Color panel).
const int kChip = 26;          // foreground / background boxes
const int kChipOffset = 14;    // background box offset from the foreground box
const int kChipColumn = 50;    // width of the column holding the boxes
const int kStrip = 14;         // hue / brightness strip width in the cube views
const int kStripGap = 8;
const int kTrackHeight = 10;   // slider gradient bar
const int kThumb = 6;          // slider triangle half width
const int kRampHeight = 28;

qreal clamp01(qreal v) { return qBound<qreal>(0.0, v, 1.0); }

QColor webSafe(const QColor &c)
{
    auto q = [](int v) { return qBound(0, int(qRound(v / 51.0) * 51), 255); };
    return QColor(q(c.red()), q(c.green()), q(c.blue()));
}

bool isWebSafe(const QColor &c) { return webSafe(c) == QColor(c.red(), c.green(), c.blue()); }

// ---- naive CMYK and sRGB <-> CIE Lab (D65), enough for the panel readout.

void toCmyk(const QColor &c, qreal &C, qreal &M, qreal &Y, qreal &K)
{
    const qreal r = c.redF(), g = c.greenF(), b = c.blueF();
    K = 1.0 - qMax(r, qMax(g, b));
    if (K >= 1.0 - 1e-9) { C = M = Y = 0; K = 1; return; }
    C = (1.0 - r - K) / (1.0 - K);
    M = (1.0 - g - K) / (1.0 - K);
    Y = (1.0 - b - K) / (1.0 - K);
}

QColor fromCmyk(qreal C, qreal M, qreal Y, qreal K)
{
    return QColor::fromRgbF(float((1 - C) * (1 - K)), float((1 - M) * (1 - K)), float((1 - Y) * (1 - K)));
}

qreal lin(qreal v) { return v <= 0.04045 ? v / 12.92 : qPow((v + 0.055) / 1.055, 2.4); }
qreal gam(qreal v) { v = clamp01(v); return v <= 0.0031308 ? v * 12.92 : 1.055 * qPow(v, 1 / 2.4) - 0.055; }
const qreal Xn = 0.95047, Yn = 1.0, Zn = 1.08883;
qreal fLab(qreal t) { return t > 216.0 / 24389 ? qPow(t, 1.0 / 3) : (24389.0 / 27 * t + 16) / 116; }
qreal fLabInv(qreal t) { return t * t * t > 216.0 / 24389 ? t * t * t : (116 * t - 16) / (24389.0 / 27); }

void toLab(const QColor &c, qreal &L, qreal &a, qreal &b)
{
    const qreal r = lin(c.redF()), g = lin(c.greenF()), bl = lin(c.blueF());
    const qreal X = 0.4124 * r + 0.3576 * g + 0.1805 * bl;
    const qreal Yv = 0.2126 * r + 0.7152 * g + 0.0722 * bl;
    const qreal Z = 0.0193 * r + 0.1192 * g + 0.9505 * bl;
    const qreal fx = fLab(X / Xn), fy = fLab(Yv / Yn), fz = fLab(Z / Zn);
    L = 116 * fy - 16;
    a = 500 * (fx - fy);
    b = 200 * (fy - fz);
}

QColor fromLab(qreal L, qreal a, qreal b)
{
    const qreal fy = (L + 16) / 116, fx = fy + a / 500, fz = fy - b / 200;
    const qreal X = Xn * fLabInv(fx), Yv = Yn * fLabInv(fy), Z = Zn * fLabInv(fz);
    const qreal r = 3.2406 * X - 1.5372 * Yv - 0.4986 * Z;
    const qreal g = -0.9689 * X + 1.8758 * Yv + 0.0415 * Z;
    const qreal bl = 0.0557 * X - 0.2040 * Yv + 1.0570 * Z;
    return QColor::fromRgbF(float(gam(r)), float(gam(g)), float(gam(bl)));
}

int grayK(const QColor &c)
{
    const qreal l = 0.299 * c.redF() + 0.587 * c.greenF() + 0.114 * c.blueF();
    return qRound((1.0 - l) * 100.0);
}

QColor hsb(qreal h, qreal s, qreal v)
{
    h = std::fmod(h, 360.0);
    if (h < 0) h += 360.0;
    return QColor::fromHsvF(float(h / 360.0), float(clamp01(s)), float(clamp01(v)));
}

void drawFrame(QPainter &p, const QRectF &r)
{
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(0, 0, 0, 160), 1));
    p.drawRect(r.adjusted(0.5, 0.5, -0.5, -0.5));
}

} // namespace

// ---------------------------------------------------------------- chips

class IsColorChips : public QWidget
{
public:
    explicit IsColorChips(IsColorPanel *panel) : QWidget(panel), m_panel(panel)
    {
        setFixedSize(kChipColumn, kChip + kChipOffset + 4);
        setToolTip(i18n("Click a box to make it active. Click the active box to open the Color Picker."));
    }

    QRect fgRect() const { return QRect(4, 2, kChip, kChip); }
    QRect bgRect() const { return QRect(4 + kChipOffset, 2 + kChipOffset, kChip, kChip); }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        drawChip(p, bgRect(), m_panel->m_color[1], m_panel->m_active == 1);
        drawChip(p, fgRect(), m_panel->m_color[0], m_panel->m_active == 0);
    }

    void drawChip(QPainter &p, const QRect &r, const QColor &c, bool active)
    {
        p.fillRect(r, c);
        if (active) {
            // Photoshop outlines the active box: a dark ring with a light
            // ring inside it, readable on any color and on the dark theme.
            p.setPen(QPen(QColor(0, 0, 0), 1));
            p.setBrush(Qt::NoBrush);
            p.drawRect(QRectF(r).adjusted(0.5, 0.5, -0.5, -0.5));
            p.setPen(QPen(QColor(255, 255, 255), 1));
            p.drawRect(QRectF(r).adjusted(1.5, 1.5, -1.5, -1.5));
            p.setPen(QPen(QColor(0, 0, 0), 1));
            p.drawRect(QRectF(r).adjusted(2.5, 2.5, -2.5, -2.5));
        } else {
            p.setPen(QPen(QColor(0, 0, 0, 170), 1));
            p.setBrush(Qt::NoBrush);
            p.drawRect(QRectF(r).adjusted(0.5, 0.5, -0.5, -0.5));
        }
    }

    void mousePressEvent(QMouseEvent *e) override
    {
        if (e->button() != Qt::LeftButton) return;
        int hit = -1;
        if (fgRect().contains(e->pos())) hit = 0;
        else if (bgRect().contains(e->pos())) hit = 1;
        if (hit < 0) return;
        if (hit == m_panel->m_active) {
            Q_EMIT m_panel->pickerRequested(hit == 1);
        } else {
            m_panel->setBackgroundActive(hit == 1);
        }
    }

private:
    IsColorPanel *m_panel;
};

// ---------------------------------------------------------------- cube / wheel field

class IsColorField : public QWidget
{
public:
    explicit IsColorField(IsColorPanel *panel) : QWidget(panel), m_panel(panel)
    {
        setMinimumSize(120, 96);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        setCursor(Qt::CrossCursor);
    }

    void setMode(int view) { m_mode = view; update(); }

protected:
    QRect fieldRect() const
    {
        if (m_mode == IsColorPanel::ColorWheel) return rect();
        return QRect(0, 4, width() - kStrip - kStripGap, height() - 8);
    }
    // Inset top and bottom so the strip's pointer isn't cut off at the ends.
    QRect stripRect() const { return QRect(width() - kStrip, 4, kStrip, height() - 8); }

    // The wheel: a hue ring around a saturation / brightness square.
    QPointF wheelCenter() const { return QRectF(rect()).center(); }
    qreal wheelOuter() const { return qMin(width(), height()) / 2.0 - 2; }
    qreal wheelInner() const { return wheelOuter() * 0.80; }
    QRectF wheelSquare() const
    {
        const qreal half = wheelInner() / qSqrt(2.0) - 3;
        return QRectF(wheelCenter() - QPointF(half, half), QSizeF(2 * half, 2 * half));
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const qreal h = m_panel->hue(), s = m_panel->sat(), v = m_panel->val();

        if (m_mode == IsColorPanel::ColorWheel) {
            const QPointF c = wheelCenter();
            const qreal ro = wheelOuter(), ri = wheelInner();
            QConicalGradient cg(c, 90);
            for (int i = 0; i <= 12; i++) {
                cg.setColorAt(i / 12.0, hsb(360.0 * i / 12.0, 1, 1));
            }
            QPainterPath ring;
            ring.addEllipse(c, ro, ro);
            ring.addEllipse(c, ri, ri);
            p.fillPath(ring, cg);
            const QRectF sq = wheelSquare();
            p.drawImage(sq, svImage(sq.size().toSize(), h));
            drawFrame(p, sq);

            // hue marker on the ring
            const qreal ang = qDegreesToRadians(h + 90);
            const qreal rm = (ro + ri) / 2;
            drawMarker(p, c + QPointF(rm * qCos(ang), -rm * qSin(ang)), hsb(h, 1, 1));
            drawMarker(p, QPointF(sq.left() + s * sq.width(), sq.top() + (1 - v) * sq.height()), m_panel->activeColor());
            return;
        }

        const QRect f = fieldRect();
        const QRect st = stripRect();
        if (m_mode == IsColorPanel::HueCube) {
            p.drawImage(f, svImage(f.size(), h));
            for (int y = 0; y < st.height(); y++) {
                p.fillRect(QRect(st.left(), st.top() + y, st.width(), 1), hsb(360.0 * (1.0 - y / qreal(qMax(1, st.height() - 1))), 1, 1));
            }
            drawMarker(p, QPointF(f.left() + s * (f.width() - 1), f.top() + (1 - v) * (f.height() - 1)), m_panel->activeColor());
            drawStripMarker(p, st, h <= 0.0 ? 0.0 : 1.0 - h / 360.0);
        } else { // BrightCube: hue across, saturation up, brightness strip
            p.drawImage(f, hsImage(f.size(), v));
            for (int y = 0; y < st.height(); y++) {
                p.fillRect(QRect(st.left(), st.top() + y, st.width(), 1), hsb(h, s, 1.0 - y / qreal(qMax(1, st.height() - 1))));
            }
            drawMarker(p, QPointF(f.left() + (h / 360.0) * (f.width() - 1), f.top() + (1 - s) * (f.height() - 1)), m_panel->activeColor());
            drawStripMarker(p, st, 1.0 - v);
        }
        drawFrame(p, f);
        drawFrame(p, st);
    }

    QImage svImage(const QSize &sz, qreal h) const
    {
        QImage img(qMax(1, sz.width()), qMax(1, sz.height()), QImage::Format_RGB32);
        for (int y = 0; y < img.height(); y++) {
            QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
            const qreal v = 1.0 - y / qreal(qMax(1, img.height() - 1));
            for (int x = 0; x < img.width(); x++) {
                line[x] = hsb(h, x / qreal(qMax(1, img.width() - 1)), v).rgb();
            }
        }
        return img;
    }

    QImage hsImage(const QSize &sz, qreal v) const
    {
        QImage img(qMax(1, sz.width()), qMax(1, sz.height()), QImage::Format_RGB32);
        for (int y = 0; y < img.height(); y++) {
            QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
            const qreal s = 1.0 - y / qreal(qMax(1, img.height() - 1));
            for (int x = 0; x < img.width(); x++) {
                line[x] = hsb(360.0 * x / qreal(qMax(1, img.width() - 1)), s, v).rgb();
            }
        }
        return img;
    }

    void drawMarker(QPainter &p, const QPointF &pt, const QColor &c)
    {
        const bool light = c.lightnessF() > 0.55;
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(light ? QColor(0, 0, 0) : QColor(255, 255, 255), 1.5));
        p.drawEllipse(pt, 5, 5);
    }

    void drawStripMarker(QPainter &p, const QRect &st, qreal t)
    {
        const qreal y = st.top() + t * (st.height() - 1);
        p.setPen(Qt::NoPen);
        p.setBrush(palette().color(QPalette::WindowText));
        QPolygonF left, right;
        left << QPointF(st.left() - 1, y) << QPointF(st.left() - 6, y - 4) << QPointF(st.left() - 6, y + 4);
        p.drawPolygon(left);
        p.setPen(QPen(QColor(255, 255, 255), 1));
        p.setBrush(Qt::NoBrush);
        p.drawLine(QPointF(st.left() + 1, y), QPointF(st.right() - 1, y));
    }

    void mousePressEvent(QMouseEvent *e) override
    {
        if (e->button() != Qt::LeftButton) return;
        m_dragPart = partAt(e->position());
        apply(e->position());
    }
    void mouseMoveEvent(QMouseEvent *e) override
    {
        if (e->buttons() & Qt::LeftButton) apply(e->position());
    }

    int partAt(const QPointF &pos) const
    {
        if (m_mode == IsColorPanel::ColorWheel) {
            const QPointF d = pos - wheelCenter();
            const qreal r = qSqrt(d.x() * d.x() + d.y() * d.y());
            return r >= wheelInner() - 2 ? 1 : 0;
        }
        return pos.x() >= stripRect().left() - kStripGap / 2 ? 1 : 0;
    }

    void apply(const QPointF &pos)
    {
        qreal h = m_panel->hue(), s = m_panel->sat(), v = m_panel->val();
        if (m_mode == IsColorPanel::ColorWheel) {
            if (m_dragPart == 1) {
                const QPointF d = pos - wheelCenter();
                h = std::fmod(qRadiansToDegrees(qAtan2(-d.y(), d.x())) - 90 + 720, 360.0);
            } else {
                const QRectF sq = wheelSquare();
                s = clamp01((pos.x() - sq.left()) / sq.width());
                v = clamp01(1.0 - (pos.y() - sq.top()) / sq.height());
            }
        } else {
            const QRect f = fieldRect();
            const QRect st = stripRect();
            const qreal ty = clamp01((pos.y() - st.top()) / qreal(qMax(1, st.height() - 1)));
            if (m_mode == IsColorPanel::HueCube) {
                if (m_dragPart == 1) h = 360.0 * (1.0 - ty);
                else {
                    s = clamp01((pos.x() - f.left()) / qreal(qMax(1, f.width() - 1)));
                    v = clamp01(1.0 - (pos.y() - f.top()) / qreal(qMax(1, f.height() - 1)));
                }
            } else {
                if (m_dragPart == 1) v = 1.0 - ty;
                else {
                    h = 360.0 * clamp01((pos.x() - f.left()) / qreal(qMax(1, f.width() - 1)));
                    s = clamp01(1.0 - (pos.y() - f.top()) / qreal(qMax(1, f.height() - 1)));
                }
            }
        }
        m_panel->setActiveHsv(h, s, v);
    }

private:
    IsColorPanel *m_panel;
    int m_mode = IsColorPanel::HueCube;
    int m_dragPart = 0;
};

// ---------------------------------------------------------------- slider track

class IsColorSliderTrack : public QWidget
{
public:
    IsColorSliderTrack(IsColorPanel *panel, int row) : QWidget(panel), m_panel(panel), m_row(row)
    {
        setFixedHeight(kTrackHeight + kThumb + 4);
        setMinimumWidth(60);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }

protected:
    QRectF bar() const { return QRectF(kThumb, 1, width() - 2 * kThumb, kTrackHeight); }

    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF b = bar();
        const qreal mn = m_panel->rowMin(m_row), mx = m_panel->rowMax(m_row);
        QLinearGradient g(b.topLeft(), b.topRight());
        const int steps = 24;
        for (int i = 0; i <= steps; i++) {
            g.setColorAt(i / qreal(steps), m_panel->rowColorAt(m_row, mn + (mx - mn) * i / steps));
        }
        p.fillRect(b, g);
        drawFrame(p, b);

        const qreal t = (m_panel->rowValue(m_row) - mn) / (mx - mn);
        const qreal x = b.left() + clamp01(t) * b.width();
        QPolygonF tri;
        tri << QPointF(x, b.bottom() + 1) << QPointF(x - kThumb, b.bottom() + 1 + kThumb + 1) << QPointF(x + kThumb, b.bottom() + 1 + kThumb + 1);
        p.setPen(QPen(QColor(0, 0, 0, 200), 1));
        p.setBrush(QColor(235, 235, 235));
        p.drawPolygon(tri);
    }

    void mousePressEvent(QMouseEvent *e) override { if (e->button() == Qt::LeftButton) apply(e->position().x()); }
    void mouseMoveEvent(QMouseEvent *e) override { if (e->buttons() & Qt::LeftButton) apply(e->position().x()); }

    void apply(qreal x)
    {
        const QRectF b = bar();
        const qreal mn = m_panel->rowMin(m_row), mx = m_panel->rowMax(m_row);
        m_panel->setChannel(m_row, mn + clamp01((x - b.left()) / b.width()) * (mx - mn));
    }

private:
    IsColorPanel *m_panel;
    int m_row;
};

// ---------------------------------------------------------------- color ramp

class IsColorRamp : public QWidget
{
public:
    explicit IsColorRamp(IsColorPanel *panel) : QWidget(panel), m_panel(panel)
    {
        setFixedHeight(kRampHeight);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setCursor(Qt::CrossCursor);
        setToolTip(i18n("Click to pick a color. Alt-click sets the other color box. Shift-click changes the ramp."));
    }

    void invalidate() { m_cache = QImage(); update(); }

protected:
    QRect spectrumRect() const
    {
        // RGB and CMYK spectra end in a white over black pair, as in Photoshop.
        const bool pair = m_panel->ramp() == IsColorPanel::RGBSpectrum || m_panel->ramp() == IsColorPanel::CMYKSpectrum;
        return QRect(0, 0, width() - (pair ? 12 : 0), height());
    }

    QImage render()
    {
        if (!m_cache.isNull() && m_cache.size() == size() && m_cacheFg == m_panel->foreground()
            && m_cacheBg == m_panel->background()) {
            return m_cache;
        }
        QImage img(size(), QImage::Format_RGB32);
        img.fill(Qt::black);
        const QRect sr = spectrumRect();
        const int w = qMax(1, sr.width()), h = qMax(1, sr.height());
        for (int y = 0; y < h; y++) {
            QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
            const qreal ty = y / qreal(qMax(1, h - 1));
            for (int x = 0; x < w; x++) {
                const qreal tx = x / qreal(qMax(1, w - 1));
                QColor c;
                switch (m_panel->ramp()) {
                case IsColorPanel::RGBSpectrum:
                case IsColorPanel::CMYKSpectrum: {
                    // full hues across; white at the top, black at the bottom
                    const QColor full = hsb(360.0 * tx, 1, 1);
                    if (ty < 0.5) {
                        const qreal k = ty * 2;
                        c = QColor::fromRgbF(float(1 - k + k * full.redF()), float(1 - k + k * full.greenF()), float(1 - k + k * full.blueF()));
                    } else {
                        const qreal k = (1 - ty) * 2;
                        c = QColor::fromRgbF(float(k * full.redF()), float(k * full.greenF()), float(k * full.blueF()));
                    }
                    if (m_panel->ramp() == IsColorPanel::CMYKSpectrum) {
                        // the softer range of process inks
                        qreal C, M, Y, K;
                        toCmyk(c, C, M, Y, K);
                        c = fromCmyk(C * 0.85, M * 0.85, Y * 0.85, K * 0.92);
                    }
                    break;
                }
                case IsColorPanel::GrayscaleRamp:
                    c = QColor::fromRgbF(float(tx), float(tx), float(tx));
                    break;
                case IsColorPanel::CurrentColors: {
                    const QColor a = m_panel->foreground(), b = m_panel->background();
                    c = QColor::fromRgbF(float(a.redF() + (b.redF() - a.redF()) * tx),
                                         float(a.greenF() + (b.greenF() - a.greenF()) * tx),
                                         float(a.blueF() + (b.blueF() - a.blueF()) * tx));
                    break;
                }
                }
                if (m_panel->webSafeRamp()) c = webSafe(c);
                line[x] = c.rgb();
            }
        }
        if (sr.width() < width()) {
            QPainter p(&img);
            p.fillRect(QRect(sr.right() + 1, 0, width() - sr.width(), height() / 2), Qt::white);
            p.fillRect(QRect(sr.right() + 1, height() / 2, width() - sr.width(), height() - height() / 2), Qt::black);
        }
        m_cache = img;
        m_cacheFg = m_panel->foreground();
        m_cacheBg = m_panel->background();
        return img;
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.drawImage(0, 0, render());
        drawFrame(p, rect());
    }

    void resizeEvent(QResizeEvent *) override { m_cache = QImage(); }

    void mousePressEvent(QMouseEvent *e) override
    {
        if (e->button() != Qt::LeftButton) return;
        if (e->modifiers() & Qt::ShiftModifier) {
            m_panel->setRamp((m_panel->ramp() + 1) % 4);
            return;
        }
        m_alt = e->modifiers() & Qt::AltModifier;
        sample(e->pos());
    }
    void mouseMoveEvent(QMouseEvent *e) override
    {
        if (e->buttons() & Qt::LeftButton) sample(e->pos());
    }

    void sample(QPoint pt)
    {
        const QImage img = render();
        pt.setX(qBound(0, pt.x(), img.width() - 1));
        pt.setY(qBound(0, pt.y(), img.height() - 1));
        const QColor c = QColor::fromRgb(img.pixel(pt));
        const int target = m_alt ? 1 - (m_panel->backgroundActive() ? 1 : 0) : (m_panel->backgroundActive() ? 1 : 0);
        m_panel->setColorAt(target, c);
    }

private:
    IsColorPanel *m_panel;
    QImage m_cache;
    QColor m_cacheFg, m_cacheBg;
    bool m_alt = false;
};

// ---------------------------------------------------------------- panel

IsColorPanel::IsColorPanel(QWidget *parent)
    : QWidget(parent)
{
    QVBoxLayout *v = new QVBoxLayout(this);
    v->setContentsMargins(10, 10, 10, 10);
    v->setSpacing(10);

    QHBoxLayout *top = new QHBoxLayout();
    top->setContentsMargins(0, 0, 0, 0);
    top->setSpacing(6);

    QVBoxLayout *chipCol = new QVBoxLayout();
    chipCol->setContentsMargins(0, 0, 0, 0);
    chipCol->setSpacing(6);
    m_chips = new IsColorChips(this);
    chipCol->addWidget(m_chips);
    m_webWarning = new QLabel(this);
    m_webWarning->setToolTip(i18n("Not a web-safe color. Click to use the nearest web-safe color."));
    m_webWarning->setCursor(Qt::PointingHandCursor);
    {
        QPixmap pm(QSize(16, 16) * qApp->devicePixelRatio());
        pm.setDevicePixelRatio(qApp->devicePixelRatio());
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        // a small cube
        const QColor ink = palette().color(QPalette::WindowText);
        QPolygonF topFace, leftFace, rightFace;
        topFace << QPointF(8, 1.5) << QPointF(14, 4.5) << QPointF(8, 7.5) << QPointF(2, 4.5);
        leftFace << QPointF(2, 4.5) << QPointF(8, 7.5) << QPointF(8, 14.5) << QPointF(2, 11.5);
        rightFace << QPointF(8, 7.5) << QPointF(14, 4.5) << QPointF(14, 11.5) << QPointF(8, 14.5);
        p.setPen(QPen(ink, 1));
        p.setBrush(ink.lighter(160));
        p.drawPolygon(topFace);
        p.setBrush(ink);
        p.drawPolygon(leftFace);
        p.setBrush(ink.darker(150));
        p.drawPolygon(rightFace);
        p.end();
        m_webWarning->setPixmap(pm);
    }
    m_webWarning->installEventFilter(this);
    chipCol->addWidget(m_webWarning, 0, Qt::AlignLeft);
    chipCol->addStretch(1);
    top->addLayout(chipCol);

    m_stack = new QStackedWidget(this);
    m_field = new IsColorField(this);
    m_stack->addWidget(m_field);
    m_sliderPage = new QWidget(this);
    m_sliderGrid = new QGridLayout(m_sliderPage);
    m_sliderGrid->setContentsMargins(0, 0, 0, 0);
    m_sliderGrid->setHorizontalSpacing(6);
    m_sliderGrid->setVerticalSpacing(4);
    m_stack->addWidget(m_sliderPage);
    top->addWidget(m_stack, 1);
    v->addLayout(top, 1);

    m_rampWidget = new IsColorRamp(this);
    v->addWidget(m_rampWidget);

    buildSliders();
    buildMenu();
    syncFromColor();
    updateLayout();
}

void IsColorPanel::buildSliders()
{
    for (int i = 0; i < 4; i++) {
        Row r;
        r.label = new QLabel(m_sliderPage);
        r.label->setMinimumWidth(12);
        r.track = new IsColorSliderTrack(this, i);
        r.track->setParent(m_sliderPage);
        r.spin = new QSpinBox(m_sliderPage);
        r.spin->setButtonSymbols(QAbstractSpinBox::NoButtons);
        r.spin->setAlignment(Qt::AlignRight);
        r.spin->setFixedWidth(44);
        r.spin->setKeyboardTracking(false);
        r.hex = new QLineEdit(m_sliderPage);
        r.hex->setFixedWidth(44);
        r.hex->setMaxLength(2);
        r.hex->setAlignment(Qt::AlignRight);
        r.hex->setValidator(new QRegularExpressionValidator(QRegularExpression(QStringLiteral("[0-9A-Fa-f]{1,2}")), r.hex));
        r.unit = new QLabel(m_sliderPage);
        r.unit->setMinimumWidth(12);
        m_sliderGrid->addWidget(r.label, i, 0, Qt::AlignVCenter);
        m_sliderGrid->addWidget(r.track, i, 1, Qt::AlignTop);
        m_sliderGrid->addWidget(r.spin, i, 2);
        m_sliderGrid->addWidget(r.hex, i, 2);
        m_sliderGrid->addWidget(r.unit, i, 3);
        connect(r.spin, qOverload<int>(&QSpinBox::valueChanged), this, [this, i](int value) {
            if (!m_updating) setChannel(i, value);
        });
        connect(r.hex, &QLineEdit::editingFinished, this, [this, i]() {
            bool ok = false;
            const int value = m_rows[i].hex->text().toInt(&ok, 16);
            if (ok && !m_updating) setChannel(i, value);
        });
        m_rows << r;
    }
    m_sliderGrid->setColumnStretch(1, 1);
    m_sliderGrid->setRowStretch(4, 1);
}

void IsColorPanel::buildMenu()
{
    m_menu = new QMenu(this);
    QActionGroup *views = new QActionGroup(this);
    const char *viewNames[] = {
        "Hue Cube", "Bright Cube", "Color Wheel",
        "Grayscale Slider", "RGB Sliders", "HSB Sliders", "CMYK Sliders", "Lab Sliders", "Web Color Sliders",
    };
    for (int i = 0; i <= WebSliders; i++) {
        if (i == GraySlider) m_menu->addSeparator();
        QAction *a = m_menu->addAction(i18n(viewNames[i]));
        a->setCheckable(true);
        a->setActionGroup(views);
        connect(a, &QAction::triggered, this, [this, i]() { setView(i); });
        m_viewActions << a;
    }
    m_menu->addSeparator();
    m_menu->addAction(i18n("Copy Color as HTML"), this, [this]() { copyHex(true); });
    m_menu->addAction(i18n("Copy Color's Hex Code"), this, [this]() { copyHex(false); });
    m_menu->addSeparator();
    QActionGroup *ramps = new QActionGroup(this);
    const char *rampNames[] = {"RGB Spectrum", "CMYK Spectrum", "Grayscale Ramp", "Current Colors"};
    for (int i = 0; i <= CurrentColors; i++) {
        QAction *a = m_menu->addAction(i18n(rampNames[i]));
        a->setCheckable(true);
        a->setActionGroup(ramps);
        connect(a, &QAction::triggered, this, [this, i]() { setRamp(i); });
        m_rampActions << a;
    }
    m_menu->addSeparator();
    m_webSafeAction = m_menu->addAction(i18n("Make Ramp Web Safe"));
    m_webSafeAction->setCheckable(true);
    connect(m_webSafeAction, &QAction::toggled, this, &IsColorPanel::setWebSafeRamp);
}

bool IsColorPanel::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_webWarning && event->type() == QEvent::MouseButtonPress) {
        setActiveColor(webSafe(activeColor()));
        return true;
    }
    return QWidget::eventFilter(watched, event);
}

void IsColorPanel::copyHex(bool html)
{
    const QString hex = activeColor().name(QColor::HexRgb).mid(1).toUpper();
    QApplication::clipboard()->setText(html ? QStringLiteral("color=\"#%1\"").arg(hex) : hex);
}

void IsColorPanel::updateLayout()
{
    const bool cube = m_view <= ColorWheel;
    m_stack->setCurrentIndex(cube ? 0 : 1);
    m_field->setMode(m_view);
    // The ramp belongs to the slider views; the cubes and wheel fill the panel.
    m_rampWidget->setVisible(!cube);
    m_webWarning->setVisible(m_view == WebSliders && !isWebSafe(activeColor()));
    rebuildSliderRows();
    for (int i = 0; i < m_viewActions.size(); i++) m_viewActions[i]->setChecked(i == m_view);
    for (int i = 0; i < m_rampActions.size(); i++) {
        m_rampActions[i]->setChecked(i == m_ramp);
    }
    {
        QSignalBlocker b(m_webSafeAction);
        m_webSafeAction->setChecked(m_webSafe);
    }
}

void IsColorPanel::rebuildSliderRows()
{
    const int n = rowCount();
    m_updating = true;
    for (int i = 0; i < m_rows.size(); i++) {
        Row &r = m_rows[i];
        const bool on = i < n;
        const bool web = m_view == WebSliders;
        r.label->setVisible(on);
        r.track->setVisible(on);
        r.spin->setVisible(on && !web);
        r.hex->setVisible(on && web);
        r.unit->setVisible(on);
        if (!on) continue;
        r.label->setText(rowLabel(i));
        r.unit->setText(rowUnit(i));
        r.spin->setRange(int(rowMin(i)), int(rowMax(i)));
    }
    m_updating = false;
    syncSliders();
}

void IsColorPanel::syncSliders()
{
    m_updating = true;
    for (int i = 0; i < qMin(rowCount(), int(m_rows.size())); i++) {
        const qreal v = rowValue(i);
        m_rows[i].spin->setValue(qRound(v));
        m_rows[i].hex->setText(QStringLiteral("%1").arg(qRound(v), 2, 16, QLatin1Char('0')).toUpper());
        m_rows[i].track->update();
    }
    m_updating = false;
}

void IsColorPanel::syncFromColor()
{
    const QColor c = activeColor();
    qreal h, s, v;
    float hf, sf, vf;
    c.getHsvF(&hf, &sf, &vf);
    h = hf * 360.0;
    s = sf;
    v = vf;
    m_val = v;
    if (v > 0) m_sat = s;
    if (hf >= 0 && s > 0 && v > 0) m_hue = h;
    syncSliders();
    m_chips->update();
    m_field->update();
    m_rampWidget->invalidate();
    m_webWarning->setVisible(m_view == WebSliders && !isWebSafe(c));
}

void IsColorPanel::setForeground(const QColor &c)
{
    if (c == m_color[0]) return;
    m_color[0] = c;
    if (m_active == 0) syncFromColor();
    else { m_chips->update(); m_rampWidget->invalidate(); }
}

void IsColorPanel::setBackground(const QColor &c)
{
    if (c == m_color[1]) return;
    m_color[1] = c;
    if (m_active == 1) syncFromColor();
    else { m_chips->update(); m_rampWidget->invalidate(); }
}

void IsColorPanel::setBackgroundActive(bool on)
{
    const int a = on ? 1 : 0;
    if (a == m_active) return;
    m_active = a;
    syncFromColor();
    Q_EMIT settingsChanged();
}

void IsColorPanel::setView(int view)
{
    view = qBound(0, view, int(WebSliders));
    m_view = View(view);
    updateLayout();
    m_field->update();
    Q_EMIT settingsChanged();
}

void IsColorPanel::setRamp(int ramp)
{
    m_ramp = Ramp(qBound(0, ramp, int(CurrentColors)));
    updateLayout();
    m_rampWidget->invalidate();
    Q_EMIT settingsChanged();
}

void IsColorPanel::setWebSafeRamp(bool on)
{
    if (on == m_webSafe) return;
    m_webSafe = on;
    updateLayout();
    m_rampWidget->invalidate();
    Q_EMIT settingsChanged();
}

void IsColorPanel::setColorAt(int which, const QColor &c)
{
    if (which == m_active) {
        setActiveColor(c);
        return;
    }
    if (m_color[which] == c) return;
    m_color[which] = c;
    m_chips->update();
    m_rampWidget->invalidate();
    if (which == 0) Q_EMIT foregroundChanged(c);
    else Q_EMIT backgroundChanged(c);
}

void IsColorPanel::setActiveColor(const QColor &c, bool fromHsv)
{
    QColor col = c;
    if (m_view == WebSliders) col = webSafe(col);
    const bool changed = col != m_color[m_active];
    m_color[m_active] = col;
    if (!fromHsv) syncFromColor();
    else {
        syncSliders();
        m_chips->update();
        m_field->update();
        m_rampWidget->invalidate();
        m_webWarning->setVisible(m_view == WebSliders && !isWebSafe(col));
    }
    if (!changed) return;
    if (m_active == 0) Q_EMIT foregroundChanged(col);
    else Q_EMIT backgroundChanged(col);
}

void IsColorPanel::setActiveHsv(qreal h, qreal s, qreal v)
{
    m_hue = h;
    m_sat = s;
    m_val = v;
    setActiveColor(hsb(h, s, v), true);
}

int IsColorPanel::rowCount() const
{
    switch (m_view) {
    case GraySlider: return 1;
    case CMYKSliders: return 4;
    case RGBSliders: case HSBSliders: case LabSliders: case WebSliders: return 3;
    default: return 0;
    }
}

QString IsColorPanel::rowLabel(int row) const
{
    switch (m_view) {
    case GraySlider: return QStringLiteral("K");
    case RGBSliders: case WebSliders: return QStringList({"R", "G", "B"}).value(row);
    case HSBSliders: return QStringList({"H", "S", "B"}).value(row);
    case CMYKSliders: return QStringList({"C", "M", "Y", "K"}).value(row);
    case LabSliders: return QStringList({"L", "a", "b"}).value(row);
    default: return QString();
    }
}

QString IsColorPanel::rowUnit(int row) const
{
    switch (m_view) {
    case GraySlider: case CMYKSliders: return QStringLiteral("%");
    case HSBSliders: return row == 0 ? QStringLiteral("°") : QStringLiteral("%");
    default: return QString();
    }
}

qreal IsColorPanel::rowMin(int row) const
{
    if (m_view == LabSliders && row > 0) return -128;
    return 0;
}

qreal IsColorPanel::rowMax(int row) const
{
    switch (m_view) {
    case RGBSliders: case WebSliders: return 255;
    case HSBSliders: return row == 0 ? 360 : 100;
    case LabSliders: return row == 0 ? 100 : 127;
    default: return 100;
    }
}

qreal IsColorPanel::rowValue(int row) const
{
    const QColor c = activeColor();
    switch (m_view) {
    case GraySlider: return grayK(c);
    case RGBSliders: case WebSliders: return row == 0 ? c.red() : row == 1 ? c.green() : c.blue();
    case HSBSliders: return row == 0 ? qRound(m_hue) % 360 : row == 1 ? m_sat * 100 : m_val * 100;
    case CMYKSliders: {
        qreal C, M, Y, K;
        toCmyk(c, C, M, Y, K);
        return 100 * (row == 0 ? C : row == 1 ? M : row == 2 ? Y : K);
    }
    case LabSliders: {
        qreal L, a, b;
        toLab(c, L, a, b);
        return row == 0 ? L : row == 1 ? a : b;
    }
    default: return 0;
    }
}

QColor IsColorPanel::rowColorAt(int row, qreal value) const
{
    const QColor c = activeColor();
    switch (m_view) {
    case GraySlider: {
        const qreal g = 1.0 - value / 100.0;
        return QColor::fromRgbF(float(g), float(g), float(g));
    }
    case RGBSliders: case WebSliders: {
        QColor r = c;
        const int v = qBound(0, qRound(value), 255);
        if (row == 0) r.setRed(v); else if (row == 1) r.setGreen(v); else r.setBlue(v);
        return r;
    }
    case HSBSliders:
        // Photoshop's dynamic sliders: the hue slider shows full hues.
        if (row == 0) return hsb(value, m_sat, m_val);
        if (row == 1) return hsb(m_hue, value / 100.0, m_val);
        return hsb(m_hue, m_sat, value / 100.0);
    case CMYKSliders: {
        qreal k[4];
        toCmyk(c, k[0], k[1], k[2], k[3]);
        k[row] = value / 100.0;
        return fromCmyk(k[0], k[1], k[2], k[3]);
    }
    case LabSliders: {
        qreal k[3];
        toLab(c, k[0], k[1], k[2]);
        k[row] = value;
        return fromLab(k[0], k[1], k[2]);
    }
    default: return c;
    }
}

void IsColorPanel::setChannel(int row, qreal value)
{
    if (m_view == HSBSliders) {
        qreal h = m_hue, s = m_sat, v = m_val;
        if (row == 0) h = qBound<qreal>(0, value, 360);
        else if (row == 1) s = clamp01(value / 100.0);
        else v = clamp01(value / 100.0);
        if (h >= 360) h = 359.999;
        setActiveHsv(h, s, v);
        return;
    }
    if (m_view == WebSliders) {
        value = qRound(value / 51.0) * 51;
    }
    setActiveColor(rowColorAt(row, value));
}

