/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "IsSaveForWebDialog.h"

#include <QActionGroup>
#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QCloseEvent>
#include <QColorDialog>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleValidator>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QIntValidator>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QProcess>
#include <QProgressDialog>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QSet>
#include <QHash>
#include <QSlider>
#include <QStandardPaths>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>
#include <cmath>

using namespace IsSfw;

// ===================================================================== icons

namespace {
enum IconKind {
    IcHand, IcSliceSelect, IcZoom, IcEyedropper, IcSlices, IcMinus, IcPlus, IcFlyout, IcInfo,
    IcLink, IcMapTransparent, IcWebShift, IcLock, IcNewColor, IcTrash,
    IcFirst, IcPrev, IcPlay, IcStop, IcNext, IcLast, IcBrowser
};

const QColor kIconColor(214, 214, 214);
const QColor kBg(83, 83, 83);
const QColor kDark(66, 66, 66);
const QColor kLine(110, 110, 110);
const QColor kText(222, 222, 222);
const QColor kDim(150, 150, 150);

QPixmap drawIcon(int kind, int size, const QColor &c)
{
    const qreal dpr = 2.0;
    QPixmap pm(QSize(size, size) * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    const qreal s = size / 20.0;   // icons are drawn on a 20 x 20 grid
    p.scale(s, s);
    QPen pen(c, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    switch (kind) {
    case IcHand: {
        QPainterPath h;
        // four fingers, thumb and palm, one outline
        h.moveTo(6.2, 11.5); h.lineTo(6.2, 5.0); h.cubicTo(6.2, 3.9, 7.8, 3.9, 7.8, 5.0);
        h.lineTo(7.8, 9.6); h.lineTo(7.8, 3.6); h.cubicTo(7.8, 2.5, 9.6, 2.5, 9.6, 3.6);
        h.lineTo(9.6, 9.4); h.lineTo(9.6, 4.1); h.cubicTo(9.6, 3.0, 11.4, 3.0, 11.4, 4.1);
        h.lineTo(11.4, 9.6); h.lineTo(11.4, 5.6); h.cubicTo(11.4, 4.6, 13.1, 4.6, 13.1, 5.6);
        h.lineTo(13.1, 12.6); h.lineTo(14.6, 10.6); h.cubicTo(15.3, 9.7, 16.6, 10.5, 16.0, 11.5);
        h.lineTo(13.0, 16.4); h.cubicTo(12.3, 17.4, 11.4, 17.8, 10.2, 17.8); h.lineTo(9.0, 17.8);
        h.cubicTo(7.3, 17.8, 6.2, 16.5, 6.2, 14.8); h.closeSubpath();
        p.setBrush(c);
        p.setPen(QPen(c.darker(260), 0.9));
        p.drawPath(h);
        break;
    }
    case IcSliceSelect: {
        QPainterPath a;   // arrow
        a.moveTo(3, 3); a.lineTo(3, 14); a.lineTo(6, 11); a.lineTo(8.5, 16); a.lineTo(10.3, 15.1); a.lineTo(7.9, 10.2);
        a.lineTo(12, 10.2); a.closeSubpath();
        p.setBrush(c); p.setPen(Qt::NoPen); p.drawPath(a);
        QPainterPath k;   // blade
        k.moveTo(11, 17); k.lineTo(18, 9.5); k.lineTo(18.6, 12); k.lineTo(13, 17.5); k.closeSubpath();
        p.drawPath(k);
        break;
    }
    case IcZoom:
        p.setPen(QPen(c, 1.8));
        p.drawEllipse(QPointF(8.5, 8.5), 5.2, 5.2);
        p.setPen(QPen(c, 2.6, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(12.4, 12.4), QPointF(17, 17));
        break;
    case IcEyedropper: {
        p.setPen(Qt::NoPen); p.setBrush(c);
        QPainterPath bulb; bulb.addRoundedRect(QRectF(12.2, 2.0, 5.5, 4.2), 2, 2);
        p.save(); p.translate(15, 5); p.rotate(45); p.translate(-15, -5); p.drawPath(bulb); p.restore();
        p.setPen(QPen(c, 1.5, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(4, 16), QPointF(12.5, 7.5));
        p.drawLine(QPointF(10.2, 5.6), QPointF(14.4, 9.8));
        p.setPen(QPen(c, 2.2, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(3.4, 16.6), QPointF(4.4, 15.6));
        break;
    }
    case IcSlices:
        p.drawRect(QRectF(2.8, 4.2, 14.4, 11.6));
        p.drawLine(QPointF(2.8, 8.2), QPointF(17.2, 8.2));
        p.drawLine(QPointF(9.4, 8.2), QPointF(9.4, 15.8));
        break;
    case IcMinus:
    case IcPlus:
        p.setPen(QPen(c, 1.0));
        p.drawRect(QRectF(3.5, 3.5, 13, 13));
        p.setPen(QPen(c, 1.3));
        p.drawLine(QPointF(6.5, 10), QPointF(13.5, 10));
        if (kind == IcPlus) p.drawLine(QPointF(10, 6.5), QPointF(10, 13.5));
        break;
    case IcFlyout: {
        p.setPen(Qt::NoPen); p.setBrush(c);
        QPolygonF tri; tri << QPointF(2.5, 8.2) << QPointF(7, 8.2) << QPointF(4.75, 10.8); p.drawPolygon(tri);
        for (int i = 0; i < 4; ++i) p.drawRect(QRectF(9, 5.5 + i * 3.0, 8.5, 1.2));
        break;
    }
    case IcInfo:
        p.setPen(QPen(c, 1.2));
        p.drawEllipse(QPointF(10, 10), 7.5, 7.5);
        p.setPen(QPen(c, 1.7, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(10, 9), QPointF(10, 14));
        p.drawPoint(QPointF(10, 6.2));
        break;
    case IcLink:
        p.setPen(QPen(c, 1.3));
        p.drawRoundedRect(QRectF(7.2, 3.2, 5.6, 7.2), 2.8, 2.8);
        p.drawRoundedRect(QRectF(7.2, 9.6, 5.6, 7.2), 2.8, 2.8);
        break;
    case IcMapTransparent:
        p.setPen(QPen(c, 1.0));
        p.drawRect(QRectF(4, 4, 12, 12));
        p.setPen(Qt::NoPen); p.setBrush(c);
        for (int y = 0; y < 4; ++y)
            for (int x = 0; x < 4; ++x)
                if ((x + y) % 2 == 0) p.drawRect(QRectF(4 + x * 3, 4 + y * 3, 3, 3));
        break;
    case IcWebShift: {
        QPolygonF top; top << QPointF(10, 3) << QPointF(16.5, 6.5) << QPointF(10, 10) << QPointF(3.5, 6.5);
        p.drawPolygon(top);
        p.drawLine(QPointF(3.5, 6.5), QPointF(3.5, 13.5)); p.drawLine(QPointF(16.5, 6.5), QPointF(16.5, 13.5));
        p.drawLine(QPointF(10, 10), QPointF(10, 17)); p.drawLine(QPointF(3.5, 13.5), QPointF(10, 17));
        p.drawLine(QPointF(16.5, 13.5), QPointF(10, 17));
        break;
    }
    case IcLock:
        p.drawRoundedRect(QRectF(5, 9, 10, 8), 1.2, 1.2);
        p.drawArc(QRectF(6.8, 3.6, 6.4, 9), 0, 180 * 16);
        p.setPen(QPen(c, 1.6, Qt::SolidLine, Qt::RoundCap));
        p.drawPoint(QPointF(10, 13));
        break;
    case IcNewColor: {
        QPainterPath pg; pg.moveTo(5, 4); pg.lineTo(12, 4); pg.lineTo(15, 7); pg.lineTo(15, 16); pg.lineTo(5, 16); pg.closeSubpath();
        p.drawPath(pg);
        p.drawLine(QPointF(12, 4), QPointF(12, 7)); p.drawLine(QPointF(12, 7), QPointF(15, 7));
        break;
    }
    case IcTrash:
        p.drawLine(QPointF(4, 5.5), QPointF(16, 5.5));
        p.drawRect(QRectF(8, 3, 4, 2.5));
        p.drawRoundedRect(QRectF(5.5, 5.5, 9, 11.5), 1, 1);
        p.drawLine(QPointF(8.3, 8), QPointF(8.3, 14.5)); p.drawLine(QPointF(11.7, 8), QPointF(11.7, 14.5));
        break;
    case IcFirst:
    case IcLast:
    case IcPrev:
    case IcNext: {
        p.setPen(Qt::NoPen); p.setBrush(c);
        const bool right = kind == IcLast || kind == IcNext;
        auto tri = [&](qreal x) {
            QPolygonF t;
            if (right) t << QPointF(x, 6) << QPointF(x + 4.5, 10) << QPointF(x, 14);
            else t << QPointF(x + 4.5, 6) << QPointF(x, 10) << QPointF(x + 4.5, 14);
            p.drawPolygon(t);
        };
        if (kind == IcFirst || kind == IcLast) { tri(5.2); tri(10.2); }
        else if (kind == IcPrev) { p.drawRect(QRectF(5.5, 6, 1.3, 8)); tri(8.5); }
        else { tri(7); p.drawRect(QRectF(13.2, 6, 1.3, 8)); }
        break;
    }
    case IcPlay: {
        p.setPen(Qt::NoPen); p.setBrush(c);
        QPolygonF t; t << QPointF(7, 5) << QPointF(15, 10) << QPointF(7, 15); p.drawPolygon(t);
        break;
    }
    case IcStop:
        p.setPen(Qt::NoPen); p.setBrush(c);
        p.drawRect(QRectF(6, 6, 8, 8));
        break;
    case IcBrowser: {
        p.setPen(QPen(c, 1.3));
        p.drawEllipse(QPointF(8, 10), 5.6, 5.6);
        p.drawEllipse(QRectF(5.8, 4.4, 4.4, 11.2));
        p.drawLine(QPointF(2.4, 10), QPointF(13.6, 10));
        p.setBrush(c);
        p.drawEllipse(QPointF(14.6, 12.8), 3.6, 3.6);
        p.setPen(QPen(QColor(60, 60, 60), 1.2));
        QFont f; f.setPixelSize(6); f.setBold(true); p.setFont(f);
        p.drawText(QRectF(11, 9.2, 7.2, 7.2), Qt::AlignCenter, QStringLiteral("?"));
        break;
    }
    default:
        break;
    }
    return pm;
}

QIcon makeIcon(int kind, int size = 20)
{
    QIcon icon;
    icon.addPixmap(drawIcon(kind, size, kIconColor), QIcon::Normal);
    icon.addPixmap(drawIcon(kind, size, QColor(120, 120, 120)), QIcon::Disabled);
    icon.addPixmap(drawIcon(kind, size, Qt::white), QIcon::Active);
    return icon;
}

QToolButton *iconButton(int kind, const QString &tip, QWidget *parent, int size = 22, int icon = 18)
{
    auto *b = new QToolButton(parent);
    b->setIcon(makeIcon(kind, icon));
    b->setIconSize(QSize(icon, icon));
    b->setFixedSize(size, size);
    b->setAutoRaise(true);
    b->setToolTip(tip);
    b->setFocusPolicy(Qt::NoFocus);
    return b;
}

void drawChecker(QPainter &p, const QRect &r, int cell = 8)
{
    p.save();
    p.setClipRect(r);
    p.fillRect(r, Qt::white);
    for (int y = r.top(); y < r.bottom(); y += cell)
        for (int x = r.left(); x < r.right(); x += cell)
            if (((x - r.left()) / cell + (y - r.top()) / cell) % 2) p.fillRect(QRect(x, y, cell, cell), QColor(204, 204, 204));
    p.restore();
}
}

// ============================================================ percent field

/**
 * "100%" field with a drop arrow that opens a slider, as the classic
 * optimizing settings use for Dither, Amount, Web Snap, Lossy, Quality and Blur.
 */
class IsSfwPercentField : public QWidget
{
public:
    IsSfwPercentField(double minimum, double maximum, int decimals, const QString &suffix, QWidget *parent)
        : QWidget(parent), m_min(minimum), m_max(maximum), m_decimals(decimals), m_suffix(suffix)
    {
        auto *l = new QHBoxLayout(this);
        l->setContentsMargins(0, 0, 0, 0);
        l->setSpacing(0);
        m_edit = new QLineEdit(this);
        m_edit->setFixedHeight(22);
        m_arrow = new QToolButton(this);
        m_arrow->setArrowType(Qt::DownArrow);
        m_arrow->setFixedSize(22, 22);
        m_arrow->setFocusPolicy(Qt::NoFocus);
        m_arrow->setObjectName(QStringLiteral("sfwFieldArrow"));
        l->addWidget(m_edit, 1);
        l->addWidget(m_arrow);
        setFixedWidth(88);
        QObject::connect(m_edit, &QLineEdit::editingFinished, this, [this]() {
            QString t = m_edit->text();
            t.remove(m_suffix.trimmed());
            bool ok = false;
            const double v = t.trimmed().toDouble(&ok);
            setValue(ok ? v : m_value);
            if (onChanged) onChanged();
        });
        QObject::connect(m_arrow, &QToolButton::clicked, this, [this]() { popup(); });
        setValue(minimum);
    }

    void setValue(double v)
    {
        m_value = qBound(m_min, v, m_max);
        m_edit->setText(QString::number(m_value, 'f', m_decimals) + m_suffix);
    }
    double value() const { return m_value; }
    std::function<void()> onChanged;

private:
    void popup()
    {
        auto *frame = new QFrame(this, Qt::Popup);
        frame->setAttribute(Qt::WA_DeleteOnClose);
        frame->setFrameShape(QFrame::StyledPanel);
        auto *l = new QHBoxLayout(frame);
        l->setContentsMargins(8, 6, 8, 6);
        auto *slider = new QSlider(Qt::Horizontal, frame);
        const double scale = std::pow(10.0, m_decimals);
        slider->setRange(int(m_min * scale), int(m_max * scale));
        slider->setValue(int(std::lround(m_value * scale)));
        slider->setFixedWidth(150);
        l->addWidget(slider);
        QObject::connect(slider, &QSlider::valueChanged, this, [this, scale](int v) {
            setValue(v / scale);
            if (onChanged) onChanged();
        });
        frame->adjustSize();
        frame->move(mapToGlobal(QPoint(width() - frame->width(), height())));
        frame->show();
        slider->setFocus();
    }

    QLineEdit *m_edit {nullptr};
    QToolButton *m_arrow {nullptr};
    double m_min, m_max;
    int m_decimals;
    QString m_suffix;
    double m_value {0};
};

// ============================================================= matte field

/// Matte: a colour field with a menu (None, Eyedropper Color, White, Black, Other...)
class IsSfwSwatchField : public QWidget
{
public:
    explicit IsSfwSwatchField(QWidget *parent) : QWidget(parent)
    {
        setFixedSize(88, 22);
        setCursor(Qt::PointingHandCursor);
        setToolTip(QStringLiteral("Matte"));
    }
    void setColor(const QColor &c) { m_color = c; update(); }
    QColor color() const { return m_color; }
    std::function<void()> onChanged;
    std::function<QColor()> eyedropperColor;
    std::function<QColor(const QColor &)> pick;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        const QRect field(0, 0, width() - 22, height());
        p.fillRect(rect(), kDark);
        if (m_color.isValid()) {
            p.fillRect(field.adjusted(2, 2, -2, -2), m_color);
        } else {
            drawChecker(p, field.adjusted(2, 2, -2, -2), 5);
            p.setPen(QPen(QColor(200, 40, 40), 1.4));
            p.drawLine(field.adjusted(2, 2, -2, -2).bottomLeft(), field.adjusted(2, 2, -2, -2).topRight());
        }
        p.setPen(kLine);
        p.drawRect(rect().adjusted(0, 0, -1, -1));
        p.drawLine(width() - 22, 0, width() - 22, height());
        p.setPen(Qt::NoPen);
        p.setBrush(isEnabled() ? kIconColor : kDim);
        const QPointF c(width() - 11, height() / 2.0 + 1);
        QPolygonF tri; tri << c + QPointF(-4, -2.5) << c + QPointF(4, -2.5) << c + QPointF(0, 2);
        p.drawPolygon(tri);
    }
    void mousePressEvent(QMouseEvent *e) override
    {
        if (e->button() != Qt::LeftButton) return;
        QMenu menu(this);
        QAction *none = menu.addAction(QStringLiteral("None"));
        QAction *eye = menu.addAction(QStringLiteral("Eyedropper Color"));
        QAction *white = menu.addAction(QStringLiteral("White"));
        QAction *black = menu.addAction(QStringLiteral("Black"));
        menu.addSeparator();
        QAction *other = menu.addAction(QStringLiteral("Other..."));
        QAction *chosen = menu.exec(mapToGlobal(QPoint(0, height())));
        if (!chosen) return;
        QColor c = m_color;
        if (chosen == none) c = QColor();
        else if (chosen == eye) c = eyedropperColor ? eyedropperColor() : QColor(Qt::black);
        else if (chosen == white) c = Qt::white;
        else if (chosen == black) c = Qt::black;
        else if (chosen == other) {
            const QColor picked = pick ? pick(m_color.isValid() ? m_color : QColor(Qt::white)) : QColor();
            if (!picked.isValid()) return;
            c = picked;
        }
        m_color = c;
        update();
        if (onChanged) onChanged();
    }

private:
    QColor m_color {Qt::white};
};

// ============================================================= color table

/**
 * The Color Table: 16 swatches a row. Web-safe colours carry a small
 * diamond, locked ones a white square in the corner, colours mapped to
 * transparent a checker half. Click / Shift / Ctrl select.
 */
class IsSfwColorTable : public QWidget
{
public:
    explicit IsSfwColorTable(QWidget *parent) : QWidget(parent)
    {
        setFixedSize(columns * cell + 1, rows * cell + 1);
    }
    static constexpr int columns = 16;
    static constexpr int rows = 16;
    static constexpr int cell = 15;

    void setTable(const QVector<QRgb> &table, const QVector<QRgb> &locked, const QVector<QRgb> &transparent)
    {
        if (table != m_table) m_selected.clear();
        m_table = table;
        m_locked = locked;
        m_transparent = transparent;
        update();
    }
    QVector<QRgb> table() const { return m_table; }
    QVector<int> selection() const
    {
        QVector<int> s = m_selected.values().toVector();
        std::sort(s.begin(), s.end());
        return s;
    }
    void select(const QVector<int> &indices)
    {
        m_selected.clear();
        for (int i : indices) m_selected.insert(i);
        update();
        if (onSelectionChanged) onSelectionChanged();
    }
    std::function<void()> onSelectionChanged;
    std::function<void(int)> onDoubleClicked;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        for (int i = 0; i < m_table.size() && i < columns * rows; ++i) {
            const QRect r((i % columns) * cell, (i / columns) * cell, cell, cell);
            const QRgb c = m_table[i];
            const QRgb solid = qRgb(qRed(c), qGreen(c), qBlue(c));
            if (qAlpha(c) == 0) {
                drawChecker(p, r.adjusted(1, 1, 0, 0), 4);
            } else {
                p.fillRect(r.adjusted(1, 1, 0, 0), QColor(solid));
                if (m_transparent.contains(solid)) {
                    QPolygon half; half << r.topRight() + QPoint(0, 1) << r.bottomRight() << r.bottomLeft() + QPoint(1, 0);
                    p.save(); p.setClipRegion(QRegion(half)); drawChecker(p, r.adjusted(1, 1, 0, 0), 4); p.restore();
                }
            }
            const QColor mark = qGray(solid) > 140 ? Qt::black : Qt::white;
            if (qAlpha(c) != 0 && isWebSafe(solid)) {
                p.setPen(Qt::NoPen); p.setBrush(mark);
                const QPointF m = QRectF(r).center() + QPointF(0.5, 0.5);
                QPolygonF d; d << m + QPointF(0, -2) << m + QPointF(2, 0) << m + QPointF(0, 2) << m + QPointF(-2, 0);
                p.drawPolygon(d);
            }
            if (m_locked.contains(solid)) {
                p.fillRect(QRect(r.right() - 4, r.bottom() - 4, 4, 4), mark);
            }
            if (m_selected.contains(i)) {
                p.setPen(QPen(Qt::white, 1));
                p.setBrush(Qt::NoBrush);
                p.drawRect(r.adjusted(0, 0, 0, 0));
                p.setPen(QPen(Qt::black, 1));
                p.drawRect(r.adjusted(1, 1, -1, -1));
            }
        }
        p.setPen(QPen(QColor(60, 60, 60)));
        p.setBrush(Qt::NoBrush);
        if (!m_table.isEmpty()) {
            const int used = std::min(int(m_table.size()), columns * rows);
            const int fullRows = used / columns;
            for (int y = 0; y <= fullRows; ++y) p.drawLine(0, y * cell, (y < fullRows ? columns : used % columns) * cell, y * cell);
        }
    }
    void mousePressEvent(QMouseEvent *e) override
    {
        const int i = indexAt(e->pos());
        if (i < 0) {
            m_selected.clear();
        } else if (e->modifiers() & Qt::ControlModifier) {
            if (m_selected.contains(i)) m_selected.remove(i); else m_selected.insert(i);
        } else if ((e->modifiers() & Qt::ShiftModifier) && m_anchor >= 0) {
            m_selected.clear();
            for (int k = std::min(m_anchor, i); k <= std::max(m_anchor, i); ++k) m_selected.insert(k);
        } else {
            m_selected.clear();
            m_selected.insert(i);
            m_anchor = i;
        }
        update();
        if (onSelectionChanged) onSelectionChanged();
    }
    void mouseDoubleClickEvent(QMouseEvent *e) override
    {
        const int i = indexAt(e->pos());
        if (i >= 0 && onDoubleClicked) onDoubleClicked(i);
    }

private:
    int indexAt(const QPoint &pos) const
    {
        const int i = (pos.y() / cell) * columns + pos.x() / cell;
        return (pos.x() >= 0 && pos.y() >= 0 && pos.x() < columns * cell && i < m_table.size()) ? i : -1;
    }
    QVector<QRgb> m_table, m_locked, m_transparent;
    QSet<int> m_selected;
    int m_anchor {-1};
};

// =================================================================== views

/**
 * The Original / Optimized / 2-Up / 4-Up area. Pane 0 is the original,
 * 1..3 the optimized views. All panes pan and zoom together.
 */
class IsSfwView : public QWidget
{
public:
    enum Tool { HandTool = 0, SliceTool, ZoomTool, EyedropperTool };

    explicit IsSfwView(QWidget *parent) : QWidget(parent)
    {
        setMouseTracking(true);
        setMinimumSize(320, 240);
        setFocusPolicy(Qt::StrongFocus);
    }

    void setPanes(const QVector<int> &panes) { m_panes = panes; m_scaled.clear(); fitIfNeeded(); update(); }
    QVector<int> panes() const { return m_panes; }
    void setImage(int pane, const QImage &img)
    {
        m_images[pane] = img;
        m_scaled.remove(pane);
        if (img.size() != m_imageSize && !img.isNull()) {
            const bool first = m_imageSize.isEmpty();
            m_imageSize = img.size();
            m_center = QPointF(m_imageSize.width() / 2.0, m_imageSize.height() / 2.0);
            if (first || m_fit) m_needFit = true;
        }
        fitIfNeeded();
        update();
    }
    QImage image(int pane) const { return m_images.value(pane); }
    void setInfo(int pane, const QStringList &left, const QStringList &right, bool busy)
    {
        m_infoLeft[pane] = left;
        m_infoRight[pane] = right;
        m_busy[pane] = busy;
        update();
    }
    void setSelected(int pane) { m_selected = pane; update(); }
    int selected() const { return m_selected; }
    void setTool(int tool) { m_tool = tool; updateCursor(); }
    void setSpaceHand(bool on) { m_spaceHand = on; updateCursor(); }

    double zoom() const { return m_zoom; }
    void setZoom(double z, const QPointF &anchorWidget = QPointF(-1, -1))
    {
        z = qBound(0.01, z, 32.0);
        m_fit = false;
        if (anchorWidget.x() >= 0) {
            // keep the image point under the cursor in place
            const int pane = paneAt(anchorWidget.toPoint());
            if (pane >= 0) {
                const QRect ir = imageRect(paneRect(m_panes.indexOf(pane)));
                const QPointF d = anchorWidget - QPointF(ir.center());
                const QPointF imgPt = m_center + d / m_zoom;
                m_center = imgPt - d / z;
            }
        }
        m_zoom = z;
        m_scaled.clear();
        clampCenter();
        update();
        if (onZoomChanged) onZoomChanged();
    }
    void fit()
    {
        if (m_imageSize.isEmpty() || m_panes.isEmpty()) return;
        const QRect ir = imageRect(paneRect(0));
        const double z = std::min(1.0, std::min((ir.width() - 8.0) / m_imageSize.width(), (ir.height() - 8.0) / m_imageSize.height()));
        m_zoom = std::max(0.01, z);
        m_center = QPointF(m_imageSize.width() / 2.0, m_imageSize.height() / 2.0);
        m_fit = true;
        m_scaled.clear();
        update();
        if (onZoomChanged) onZoomChanged();
    }

    std::function<void(int)> onPaneSelected;
    std::function<void(int, const QPoint &)> onHover;
    std::function<void(const QColor &)> onSample;
    std::function<void(int, const QPoint &)> onInfoMenu;
    std::function<void()> onZoomChanged;

protected:
    void resizeEvent(QResizeEvent *) override
    {
        m_scaled.clear();
        if (m_fit) m_needFit = true;
        fitIfNeeded();
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(rect(), kBg);
        for (int i = 0; i < m_panes.size(); ++i) {
            const int pane = m_panes[i];
            const QRect pr = paneRect(i);
            const QRect ir = imageRect(pr);
            // pane frame
            p.fillRect(pr, kBg);
            p.save();
            p.setClipRect(ir);
            const QImage &img = m_images.value(pane);
            if (!img.isNull()) {
                const QSizeF shown(img.width() * m_zoom, img.height() * m_zoom);
                const QPointF topLeft = QPointF(ir.center()) + QPointF(0.5, 0.5) - m_center * m_zoom;
                const QRectF target(topLeft, shown);
                if (img.hasAlphaChannel()) drawChecker(p, target.toAlignedRect().intersected(ir), 8);
                if (m_zoom < 1.0) {
                    QImage &sc = m_scaled[pane];
                    if (sc.isNull()) sc = img.scaled(target.size().toSize().expandedTo(QSize(1, 1)), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
                    p.drawImage(target.topLeft(), sc);
                } else {
                    // only the visible part, nearest neighbour like the classic window
                    const QRectF visible = QRectF(ir).intersected(target);
                    const QRectF src((visible.left() - topLeft.x()) / m_zoom, (visible.top() - topLeft.y()) / m_zoom,
                                     visible.width() / m_zoom, visible.height() / m_zoom);
                    const QRect srcI = src.toAlignedRect().intersected(img.rect());
                    const QRectF dst(topLeft + QPointF(srcI.left(), srcI.top()) * m_zoom, QSizeF(srcI.size()) * m_zoom);
                    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
                    p.drawImage(dst, img, srcI);
                }
            }
            p.restore();
            // frame line: lighter around the selected pane
            const bool sel = m_panes.size() > 1 && pane == m_selected;
            p.setPen(QPen(sel ? QColor(235, 235, 235) : QColor(150, 150, 150), sel ? 2 : 1));
            p.setBrush(Qt::NoBrush);
            p.drawRect(QRectF(pr).adjusted(0.5, 0.5, -0.5, -0.5));
            p.setPen(QPen(QColor(150, 150, 150), 1));
            p.drawLine(ir.left(), ir.bottom() + 1, ir.right(), ir.bottom() + 1);
            // info strip
            QFont f = font();
            f.setPixelSize(11);
            p.setFont(f);
            p.setPen(kText);
            const QRect info(pr.left() + 6, ir.bottom() + 4, pr.width() - 12, pr.bottom() - ir.bottom() - 6);
            const QStringList left = m_busy.value(pane) ? QStringList{m_infoLeft.value(pane).value(0), QStringLiteral("Optimizing...")}
                                                        : m_infoLeft.value(pane);
            const int lh = 13;
            for (int l = 0; l < left.size(); ++l) p.drawText(QRect(info.left(), info.top() + l * lh, info.width() / 2, lh), Qt::AlignLeft | Qt::AlignVCenter, left[l]);
            const QStringList right = m_infoRight.value(pane);
            for (int l = 0; l < right.size(); ++l) p.drawText(QRect(info.left() + info.width() / 2, info.top() + l * lh, info.width() / 2, lh), Qt::AlignRight | Qt::AlignVCenter, right[l]);
            if (pane != 0 && !left.isEmpty()) {
                const QFontMetrics fm(f);
                const int x = info.left() + fm.horizontalAdvance(left.last()) + 16;
                const QRect menuRect(x, info.top() + (left.size() - 1) * lh - 2, 18, 16);
                m_menuRects[pane] = menuRect;
                p.drawPixmap(menuRect.topLeft(), drawIcon(IcFlyout, 16, kIconColor));
            }
        }
    }

    void mousePressEvent(QMouseEvent *e) override
    {
        const int pane = paneAt(e->pos());
        if (pane > 0 && m_menuRects.value(pane).contains(e->pos())) {
            if (onInfoMenu) onInfoMenu(pane, mapToGlobal(m_menuRects.value(pane).bottomLeft()));
            return;
        }
        if (pane >= 0 && pane != m_selected && pane != 0) {
            m_selected = pane;
            update();
            if (onPaneSelected) onPaneSelected(pane);
        }
        const int tool = m_spaceHand ? HandTool : m_tool;
        if (e->button() == Qt::LeftButton) {
            if (tool == HandTool || tool == SliceTool) {
                m_dragging = true;
                m_dragStart = e->pos();
                m_centerStart = m_center;
                setCursor(Qt::ClosedHandCursor);
            } else if (tool == ZoomTool) {
                zoomStep((e->modifiers() & Qt::AltModifier) ? -1 : 1, e->pos());
            } else if (tool == EyedropperTool) {
                sample(e->pos());
            }
        }
    }
    void mouseMoveEvent(QMouseEvent *e) override
    {
        if (m_dragging) {
            m_center = m_centerStart - QPointF(e->pos() - m_dragStart) / m_zoom;
            clampCenter();
            update();
        } else if ((e->buttons() & Qt::LeftButton) && m_tool == EyedropperTool && !m_spaceHand) {
            sample(e->pos());
        }
        const int pane = paneAt(e->pos());
        if (onHover) onHover(pane, pane >= 0 ? imagePoint(pane, e->pos()) : QPoint(-1, -1));
    }
    void mouseReleaseEvent(QMouseEvent *) override
    {
        m_dragging = false;
        updateCursor();
    }
    void leaveEvent(QEvent *) override
    {
        if (onHover) onHover(-1, QPoint(-1, -1));
    }
    void wheelEvent(QWheelEvent *e) override
    {
        if (e->modifiers() & (Qt::ControlModifier | Qt::AltModifier)) {
            zoomStep(e->angleDelta().y() > 0 ? 1 : -1, e->position().toPoint());
        } else {
            m_center -= QPointF(e->angleDelta().x(), e->angleDelta().y()) / (2.0 * m_zoom);
            clampCenter();
            update();
        }
    }

public:
    void zoomStep(int dir, const QPoint &at = QPoint(-1, -1))
    {
        static const double levels[] = {0.0625, 0.125, 0.25, 1.0 / 3, 0.5, 2.0 / 3, 1, 2, 3, 4, 8, 16};
        double next = m_zoom;
        if (dir > 0) {
            for (double l : levels) { if (l > m_zoom + 1e-6) { next = l; break; } }
        } else {
            for (int i = int(sizeof(levels) / sizeof(levels[0])) - 1; i >= 0; --i) { if (levels[i] < m_zoom - 1e-6) { next = levels[i]; break; } }
        }
        setZoom(next, at.x() >= 0 ? QPointF(at) : QPointF(-1, -1));
    }

private:
    QRect paneRect(int i) const
    {
        const QRect r = rect().adjusted(4, 4, -4, -4);
        const int n = std::max(1, int(m_panes.size()));
        if (n == 1) return r;
        const int gap = 6;
        if (n == 2) {
            // a wide image stacks the two views, a tall one puts them side by side
            const double imgAspect = m_imageSize.isEmpty() ? 1.0 : double(m_imageSize.width()) / m_imageSize.height();
            const bool stack = imgAspect > double(r.width()) / r.height();
            if (stack) {
                const int h = (r.height() - gap) / 2;
                return QRect(r.left(), r.top() + i * (h + gap), r.width(), h);
            }
            const int w = (r.width() - gap) / 2;
            return QRect(r.left() + i * (w + gap), r.top(), w, r.height());
        }
        const int w = (r.width() - gap) / 2, h = (r.height() - gap) / 2;
        return QRect(r.left() + (i % 2) * (w + gap), r.top() + (i / 2) * (h + gap), w, h);
    }
    static QRect imageRect(const QRect &pane) { return pane.adjusted(1, 1, -1, -48); }
    int paneAt(const QPoint &pos) const
    {
        for (int i = 0; i < m_panes.size(); ++i) {
            if (paneRect(i).contains(pos)) return m_panes[i];
        }
        return -1;
    }
    QPoint imagePoint(int pane, const QPoint &pos) const
    {
        const QRect ir = imageRect(paneRect(m_panes.indexOf(pane)));
        if (!ir.contains(pos)) return QPoint(-1, -1);
        const QPointF pt = m_center + (QPointF(pos) - QPointF(ir.center()) - QPointF(0.5, 0.5)) / m_zoom;
        const QPoint ip(int(std::floor(pt.x())), int(std::floor(pt.y())));
        return QRect(QPoint(0, 0), m_imageSize).contains(ip) ? ip : QPoint(-1, -1);
    }
    void sample(const QPoint &pos)
    {
        const int pane = paneAt(pos);
        if (pane < 0) return;
        const QPoint ip = imagePoint(pane, pos);
        const QImage img = m_images.value(pane);
        if (ip.x() < 0 || img.isNull() || !img.rect().contains(ip)) return;
        if (onSample) onSample(QColor::fromRgba(img.pixel(ip)));
    }
    void clampCenter()
    {
        m_center.setX(qBound(0.0, m_center.x(), double(m_imageSize.width())));
        m_center.setY(qBound(0.0, m_center.y(), double(m_imageSize.height())));
    }
    void fitIfNeeded()
    {
        if (m_needFit && !m_imageSize.isEmpty() && width() > 50) {
            m_needFit = false;
            fit();
        }
    }
    void updateCursor()
    {
        const int tool = m_spaceHand ? HandTool : m_tool;
        switch (tool) {
        case HandTool: setCursor(Qt::OpenHandCursor); break;
        case ZoomTool: setCursor(Qt::CrossCursor); break;
        case EyedropperTool: setCursor(Qt::CrossCursor); break;
        default: setCursor(Qt::ArrowCursor); break;
        }
    }

    QVector<int> m_panes {1};
    QHash<int, QImage> m_images;
    QHash<int, QImage> m_scaled;
    QHash<int, QStringList> m_infoLeft, m_infoRight;
    QHash<int, bool> m_busy;
    mutable QHash<int, QRect> m_menuRects;
    QSize m_imageSize;
    QPointF m_center;
    double m_zoom {1.0};
    bool m_fit {true};
    bool m_needFit {true};
    int m_selected {1};
    int m_tool {HandTool};
    bool m_spaceHand {false};
    bool m_dragging {false};
    QPoint m_dragStart;
    QPointF m_centerStart;
};

// ================================================================= dialog

namespace {
const char *kTip = "Tip: Use File > Export > Export As...  or right click on a layer for a faster way to export assets";

QLabel *rightLabel(const QString &text, QWidget *parent)
{
    auto *l = new QLabel(text, parent);
    l->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    return l;
}

QComboBox *combo(const QStringList &items, QWidget *parent, int width = -1)
{
    auto *c = new QComboBox(parent);
    c->addItems(items);
    c->setFixedHeight(22);
    // long entries ("Internet Standard RGB (No Color Management)") must not widen the panel
    c->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    c->setMinimumContentsLength(6);
    if (width > 0) c->setFixedWidth(width);
    return c;
}

/// a framed group like the classic window's settings boxes, with an optional title
QFrame *groupFrame(QWidget *parent)
{
    auto *f = new QFrame(parent);
    f->setObjectName(QStringLiteral("sfwGroup"));
    return f;
}

QVector<Frame> qtResize(const QVector<Frame> &frames, const QSize &size, int resample)
{
    QVector<Frame> out;
    for (const Frame &f : frames) {
        Frame g = f;
        if (f.image.size() != size) {
            g.image = f.image.scaled(size, Qt::IgnoreAspectRatio,
                                     resample == NearestNeighbor ? Qt::FastTransformation : Qt::SmoothTransformation)
                          .convertToFormat(QImage::Format_ARGB32);
        }
        out.append(g);
    }
    return out;
}
}

IsSaveForWebDialog::IsSaveForWebDialog(const Source &source, QWidget *parent)
    : QDialog(parent)
    , m_source(source)
{
    setWindowTitle(QStringLiteral("Save for Web (100%)"));
    setObjectName(QStringLiteral("IsSaveForWebDialog"));
    setSizeGripEnabled(true);
    for (Frame &f : m_source.frames) f.image = f.image.convertToFormat(QImage::Format_ARGB32);
    m_frames = m_source.frames;
    m_outputSize = m_frames.isEmpty() ? QSize() : m_frames.first().image.size();

    // 4-Up starts as: optimized, then the same at lower quality
    for (int i = 1; i < 4; ++i) m_paneSettings[i] = Settings();

    m_optimizeTimer = new QTimer(this);
    m_optimizeTimer->setSingleShot(true);
    m_optimizeTimer->setInterval(120);
    connect(m_optimizeTimer, &QTimer::timeout, this, &IsSaveForWebDialog::slotOptimizeNow);
    m_playTimer = new QTimer(this);
    m_playTimer->setSingleShot(true);
    connect(m_playTimer, &QTimer::timeout, this, &IsSaveForWebDialog::slotPlayTick);

    for (int i = 1; i < 4; ++i) {
        m_watchers[i] = new QFutureWatcher<Result>(this);
        connect(m_watchers[i], &QFutureWatcher<Result>::finished, this, [this, i]() {
            const int gen = m_watchers[i]->property("generation").toInt();
            if (gen != m_paneGeneration[i]) return;
            m_paneResults[i] = m_watchers[i]->result();
            m_paneDirty[i] = false;
            m_view->setImage(i, previewTransform(m_paneResults[i].preview.value(std::min(m_frameIndex, int(m_paneResults[i].preview.size()) - 1)),
                                                 m_paneSettings[i].preview));
            updatePaneInfo(i);
            if (i == m_currentPane) updateColorTable();
        });
    }
    m_resizeWatcher = new QFutureWatcher<QVector<Frame>>(this);
    connect(m_resizeWatcher, &QFutureWatcher<QVector<Frame>>::finished, this, [this]() {
        if (m_resizeWatcher->property("generation").toInt() != m_resizeGeneration) return;
        m_frames = m_resizeWatcher->result();
        m_view->setImage(0, m_frames.value(std::min(m_frameIndex, int(m_frames.size()) - 1)).image);
        updatePaneInfo(0);
        for (int i = 1; i < 4; ++i) m_paneDirty[i] = true;
        slotOptimizeNow();
    });

    buildUi();
    repopulateViews();
    showSettings(m_paneSettings[1]);
    m_view->setImage(0, m_frames.value(0).image);
    updatePaneInfo(0);
    updateAnimationControls();
    m_tabs->setCurrentIndex(1);
    slotTabChanged(1);
    if (!m_outputSize.isEmpty()) {
        m_width->setText(QString::number(m_outputSize.width()));
        m_height->setText(QString::number(m_outputSize.height()));
        m_percent->setText(QStringLiteral("100"));
    }
    resize(1280, 860);
    slotOptimizeNow();
}

IsSaveForWebDialog::~IsSaveForWebDialog()
{
    for (int i = 1; i < 4; ++i) {
        if (m_watchers[i]) m_watchers[i]->waitForFinished();
    }
    if (m_resizeWatcher) m_resizeWatcher->waitForFinished();
}

// ------------------------------------------------------------------ layout

void IsSaveForWebDialog::buildUi()
{
    setStyleSheet(QStringLiteral(
        "#IsSaveForWebDialog QFrame#sfwGroup { border: 1px solid #6e6e6e; border-radius: 3px; }"
        "#IsSaveForWebDialog QLabel#sfwSection { color: #e0e0e0; padding-left: 2px; }"
        "#IsSaveForWebDialog QFrame#sfwSectionLine { background: #6e6e6e; max-height: 1px; min-height: 1px; }"
        "#IsSaveForWebDialog QPushButton#sfwPill { border: 1px solid #c8c8c8; border-radius: 13px; min-height: 24px;"
        "  min-width: 116px; padding: 0 12px; background: transparent; color: #f0f0f0; }"
        "#IsSaveForWebDialog QPushButton#sfwPill:hover { background: #5f5f5f; }"
        "#IsSaveForWebDialog QPushButton#sfwPill:pressed { background: #474747; }"
        "#IsSaveForWebDialog QPushButton#sfwPill:default { border: 2px solid #e8e8e8; }"
        "#IsSaveForWebDialog QPushButton#sfwFlat { border: none; background: #454545; color: #f0f0f0; min-height: 26px;"
        "  padding: 0 14px; }"
        "#IsSaveForWebDialog QPushButton#sfwFlat:hover { background: #4e4e4e; }"
        "#IsSaveForWebDialog QTabBar::tab { background: #424242; color: #a8a8a8; padding: 5px 18px; border: none;"
        "  border-right: 1px solid #383838; min-width: 50px; }"
        "#IsSaveForWebDialog QTabBar::tab:selected { background: #535353; color: #f0f0f0; }"
        "#IsSaveForWebDialog QToolButton#sfwTool { border: none; border-radius: 2px; }"
        "#IsSaveForWebDialog QToolButton#sfwTool:checked { background: #3c3c3c; }"
        "#IsSaveForWebDialog QFrame#sfwReadout { border: 1px solid #484848; background: #4b4b4b; }"
        "#IsSaveForWebDialog QFrame#sfwTabBack { background: #424242; }"));

    auto *outer = new QHBoxLayout(this);
    outer->setContentsMargins(6, 6, 6, 6);
    outer->setSpacing(0);
    outer->addWidget(buildToolColumn());

    auto *centre = new QVBoxLayout;
    centre->setContentsMargins(4, 0, 0, 0);
    centre->setSpacing(4);
    centre->addWidget(buildTipBar());

    auto *body = new QHBoxLayout;
    body->setSpacing(8);
    auto *viewColumn = new QVBoxLayout;
    viewColumn->setSpacing(0);
    auto *tabBack = new QFrame(this);
    tabBack->setObjectName(QStringLiteral("sfwTabBack"));
    auto *tabLayout = new QHBoxLayout(tabBack);
    tabLayout->setContentsMargins(0, 0, 0, 0);
    m_tabs = new QTabBar(tabBack);
    m_tabs->setDrawBase(false);
    m_tabs->setExpanding(false);
    m_tabs->setFocusPolicy(Qt::NoFocus);
    m_tabs->addTab(QStringLiteral("Original"));
    m_tabs->addTab(QStringLiteral("Optimized"));
    m_tabs->addTab(QStringLiteral("2-Up"));
    m_tabs->addTab(QStringLiteral("4-Up"));
    m_tabs->setTabToolTip(0, QStringLiteral("Show the original image"));
    m_tabs->setTabToolTip(1, QStringLiteral("Show the optimized image"));
    m_tabs->setTabToolTip(2, QStringLiteral("Show the original and one optimized version side by side"));
    m_tabs->setTabToolTip(3, QStringLiteral("Show the original and three optimized versions"));
    tabLayout->addWidget(m_tabs);
    tabLayout->addStretch(1);
    viewColumn->addWidget(tabBack);
    m_view = new IsSfwView(this);
    viewColumn->addWidget(m_view, 1);
    viewColumn->addSpacing(4);
    viewColumn->addWidget(buildBottomBar());
    body->addLayout(viewColumn, 1);
    body->addWidget(buildSettingsPanel());
    centre->addLayout(body, 1);

    // Preview... / browser, Save... / Cancel / Done
    auto *buttons = new QHBoxLayout;
    buttons->setContentsMargins(0, 6, 4, 2);
    auto *previewBtn = new QPushButton(QStringLiteral("Preview..."), this);
    previewBtn->setObjectName(QStringLiteral("sfwFlat"));
    previewBtn->setToolTip(QStringLiteral("Preview the optimized image in a web browser"));
    connect(previewBtn, &QPushButton::clicked, this, &IsSaveForWebDialog::slotPreviewInBrowser);
    auto *browserBtn = new QToolButton(this);
    browserBtn->setIcon(makeIcon(IcBrowser, 20));
    browserBtn->setIconSize(QSize(20, 20));
    browserBtn->setPopupMode(QToolButton::MenuButtonPopup);
    browserBtn->setFixedHeight(28);
    browserBtn->setToolTip(QStringLiteral("Preview in the default browser"));
    auto *browserMenu = new QMenu(browserBtn);
    QAction *defaultBrowser = browserMenu->addAction(QStringLiteral("Default Browser"));
    defaultBrowser->setCheckable(true);
    defaultBrowser->setChecked(true);
    QAction *otherBrowser = browserMenu->addAction(QStringLiteral("Other..."));
    connect(browserMenu, &QMenu::aboutToShow, this, [this, defaultBrowser]() { defaultBrowser->setChecked(m_browser.isEmpty()); });
    connect(defaultBrowser, &QAction::triggered, this, [this]() { m_browser.clear(); });
    connect(otherBrowser, &QAction::triggered, this, [this]() {
        const QString exe = QFileDialog::getOpenFileName(this, QStringLiteral("Choose a Browser"));
        if (!exe.isEmpty()) m_browser = exe;
    });
    browserBtn->setMenu(browserMenu);
    connect(browserBtn, &QToolButton::clicked, this, &IsSaveForWebDialog::slotPreviewInBrowser);
    buttons->addWidget(previewBtn);
    buttons->addSpacing(12);
    buttons->addWidget(browserBtn);
    buttons->addStretch(1);
    auto *save = new QPushButton(QStringLiteral("Save..."), this);
    auto *cancel = new QPushButton(QStringLiteral("Cancel"), this);
    auto *done = new QPushButton(QStringLiteral("Done"), this);
    for (QPushButton *b : {save, cancel, done}) {
        b->setObjectName(QStringLiteral("sfwPill"));
        b->setAutoDefault(false);
        buttons->addWidget(b);
        buttons->addSpacing(16);
    }
    save->setDefault(true);
    save->setToolTip(QStringLiteral("Save the optimized image"));
    done->setToolTip(QStringLiteral("Keep these settings and close without saving"));
    connect(save, &QPushButton::clicked, this, &IsSaveForWebDialog::slotSave);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(done, &QPushButton::clicked, this, &IsSaveForWebDialog::slotDone);
    centre->addLayout(buttons);
    outer->addLayout(centre, 1);

    connect(m_tabs, &QTabBar::currentChanged, this, &IsSaveForWebDialog::slotTabChanged);
    m_view->onPaneSelected = [this](int pane) { slotPaneSelected(pane); };
    m_view->onHover = [this](int pane, const QPoint &pt) { slotHover(pane, pt); };
    m_view->onSample = [this](const QColor &c) { slotSampled(c); };
    m_view->onZoomChanged = [this]() { updateZoomBox(); };
    m_view->onInfoMenu = [this](int pane, const QPoint &global) {
        QMenu menu(this);
        QAction *dither = menu.addAction(QStringLiteral("Browser Dither"));
        dither->setCheckable(true);
        dither->setChecked(m_browserDither);
        menu.addSeparator();
        static const char *names[] = {"14.4 Kbps Modem", "28.8 Kbps Modem", "56.6 Kbps Modem", "128 Kbps ISDN",
                                      "256 Kbps Cable/DSL", "384 Kbps Cable/DSL", "512 Kbps Cable/DSL",
                                      "768 Kbps Cable/DSL", "1 Mbps Cable/DSL", "1.5 Mbps Cable/DSL", "2 Mbps Cable/DSL"};
        const QVector<double> speeds = connectionSpeeds();
        auto *group = new QActionGroup(&menu);
        for (int i = 0; i < speeds.size(); ++i) {
            QAction *a = menu.addAction(QStringLiteral("Size/Download Time (%1)").arg(QString::fromLatin1(names[i])));
            a->setCheckable(true);
            a->setChecked(qFuzzyCompare(speeds[i], m_kbps));
            a->setData(speeds[i]);
            group->addAction(a);
        }
        QAction *chosen = menu.exec(global);
        Q_UNUSED(pane);
        if (!chosen) return;
        if (chosen == dither) {
            m_browserDither = dither->isChecked();
            for (int i = 1; i < 4; ++i) {
                if (m_paneResults[i].preview.isEmpty()) continue;
                QImage img = m_paneResults[i].preview.value(std::min(m_frameIndex, int(m_paneResults[i].preview.size()) - 1));
                if (m_browserDither) {
                    Settings web;
                    web.format = GIF;
                    web.reduction = Restrictive;
                    web.dither = Pattern;
                    web.transparency = img.hasAlphaChannel();
                    const Result r = optimize({Frame{img, 0}}, web);
                    if (!r.preview.isEmpty()) img = r.preview.first();
                }
                m_view->setImage(i, previewTransform(img, m_paneSettings[i].preview));
            }
            return;
        }
        m_kbps = chosen->data().toDouble();
        for (int i = 1; i < 4; ++i) updatePaneInfo(i);
    };
}

QWidget *IsSaveForWebDialog::buildToolColumn()
{
    auto *w = new QWidget(this);
    w->setFixedWidth(34);
    auto *l = new QVBoxLayout(w);
    l->setContentsMargins(2, 0, 2, 0);
    l->setSpacing(4);
    m_tools = new QButtonGroup(this);
    m_tools->setExclusive(true);
    const struct { int icon; const char *tip; } tools[] = {
        {IcHand, "Hand Tool (H)"}, {IcSliceSelect, "Slice Select Tool (C)"},
        {IcZoom, "Zoom Tool (Z)"}, {IcEyedropper, "Eyedropper Tool (I)"}};
    for (int i = 0; i < 4; ++i) {
        QToolButton *b = iconButton(tools[i].icon, QString::fromLatin1(tools[i].tip), w, 30, 20);
        b->setObjectName(QStringLiteral("sfwTool"));
        b->setCheckable(true);
        b->setAutoRaise(false);
        m_tools->addButton(b, i);
        l->addWidget(b);
    }
    m_tools->button(0)->setChecked(true);
    connect(m_tools, &QButtonGroup::idClicked, this, [this](int id) { m_view->setTool(id); });
    l->addSpacing(10);
    m_eyedropperSwatch = new QToolButton(w);
    m_eyedropperSwatch->setFixedSize(30, 30);
    m_eyedropperSwatch->setAutoRaise(true);
    m_eyedropperSwatch->setFocusPolicy(Qt::NoFocus);
    m_eyedropperSwatch->setToolTip(QStringLiteral("Eyedropper Color"));
    auto paintSwatch = [this]() {
        QPixmap pm(QSize(22, 22) * 2);
        pm.setDevicePixelRatio(2);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.fillRect(QRect(1, 1, 20, 20), m_source.eyedropperColor);
        p.setPen(QColor(30, 30, 30));
        p.drawRect(QRectF(0.5, 0.5, 21, 21));
        p.end();
        m_eyedropperSwatch->setIcon(QIcon(pm));
        m_eyedropperSwatch->setIconSize(QSize(22, 22));
    };
    paintSwatch();
    connect(m_eyedropperSwatch, &QToolButton::clicked, this, [this, paintSwatch]() {
        const QColor c = pickColor(m_source.eyedropperColor, QStringLiteral("Eyedropper Color"));
        if (c.isValid()) { m_source.eyedropperColor = c; paintSwatch(); }
    });
    l->addWidget(m_eyedropperSwatch);
    l->addSpacing(4);
    m_sliceToggle = iconButton(IcSlices, QStringLiteral("Toggle Slices Visibility (Q)"), w, 30, 20);
    m_sliceToggle->setObjectName(QStringLiteral("sfwTool"));
    m_sliceToggle->setCheckable(true);
    m_sliceToggle->setAutoRaise(false);
    l->addWidget(m_sliceToggle);
    l->addStretch(1);
    m_repaintSwatch = paintSwatch;
    return w;
}

QWidget *IsSaveForWebDialog::buildTipBar()
{
    auto *w = new QWidget(this);
    w->setFixedHeight(34);
    auto *l = new QHBoxLayout(w);
    l->setContentsMargins(4, 0, 0, 0);
    l->setSpacing(6);
    auto *info = new QLabel(w);
    info->setPixmap(drawIcon(IcInfo, 20, kIconColor));
    l->addWidget(info);
    auto *tip = new QLabel(QString::fromLatin1(kTip), w);
    l->addWidget(tip);
    l->addSpacing(8);
    auto *learn = new QPushButton(QStringLiteral("Learn More"), w);
    learn->setObjectName(QStringLiteral("sfwFlat"));
    learn->setMinimumWidth(140);
    learn->setToolTip(QStringLiteral("Open Export As"));
    connect(learn, &QPushButton::clicked, this, [this]() { Q_EMIT learnMoreRequested(); });
    l->addWidget(learn);
    l->addStretch(1);
    return w;
}

QWidget *IsSaveForWebDialog::buildBottomBar()
{
    auto *bar = new QFrame(this);
    bar->setObjectName(QStringLiteral("sfwReadoutRow"));
    auto *l = new QHBoxLayout(bar);
    l->setContentsMargins(6, 0, 0, 0);
    l->setSpacing(2);
    m_zoomOut = iconButton(IcMinus, QStringLiteral("Zoom Out"), bar, 20, 16);
    m_zoomIn = iconButton(IcPlus, QStringLiteral("Zoom In"), bar, 20, 16);
    connect(m_zoomOut, &QToolButton::clicked, this, [this]() { m_view->zoomStep(-1); });
    connect(m_zoomIn, &QToolButton::clicked, this, [this]() { m_view->zoomStep(1); });
    l->addWidget(m_zoomOut);
    l->addWidget(m_zoomIn);
    l->addSpacing(4);
    m_zoomBox = new QComboBox(bar);
    m_zoomBox->setEditable(true);
    m_zoomBox->setFixedSize(92, 22);
    m_zoomBox->addItems({QStringLiteral("12.5%"), QStringLiteral("25%"), QStringLiteral("33.3%"), QStringLiteral("50%"),
                         QStringLiteral("66.7%"), QStringLiteral("100%"), QStringLiteral("200%"), QStringLiteral("300%"),
                         QStringLiteral("400%"), QStringLiteral("800%"), QStringLiteral("1600%"), QStringLiteral("Fit on Screen")});
    m_zoomBox->setInsertPolicy(QComboBox::NoInsert);
    connect(m_zoomBox, QOverload<int>::of(&QComboBox::activated), this, [this](int) { slotZoomEdited(); });
    connect(m_zoomBox->lineEdit(), &QLineEdit::editingFinished, this, &IsSaveForWebDialog::slotZoomEdited);
    l->addWidget(m_zoomBox);
    l->addSpacing(6);

    auto *readout = new QFrame(bar);
    readout->setObjectName(QStringLiteral("sfwReadout"));
    readout->setFixedHeight(28);
    auto *rl = new QHBoxLayout(readout);
    rl->setContentsMargins(10, 0, 10, 0);
    rl->setSpacing(0);
    rl->addStretch(1);
    const char *names[6] = {"R", "G", "B", "Alpha", "Hex", "Index"};
    for (int i = 0; i < 6; ++i) {
        m_readout[i] = new QLabel(readout);
        m_readout[i]->setMinimumWidth(i < 3 ? 62 : (i == 3 ? 84 : 92));
        m_readout[i]->setProperty("name", QString::fromLatin1(names[i]));
        m_readout[i]->setText(QString::fromLatin1(names[i]) + QStringLiteral(": --"));
        rl->addWidget(m_readout[i]);
        if (i == 2) {
            auto *sep = new QFrame(readout);
            sep->setFrameShape(QFrame::VLine);
            sep->setStyleSheet(QStringLiteral("color: #6a6a6a;"));
            rl->addWidget(sep);
            rl->addSpacing(18);
        }
    }
    l->addWidget(readout, 1);
    return bar;
}

QWidget *IsSaveForWebDialog::buildSettingsPanel()
{
    auto *scroll = new QScrollArea(this);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setFixedWidth(356);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    auto *panel = new QWidget(scroll);
    auto *v = new QVBoxLayout(panel);
    v->setContentsMargins(0, 0, 4, 0);
    v->setSpacing(6);

    // --- Preset + format settings + sRGB / Preview / Metadata, one group
    auto *top = groupFrame(panel);
    auto *tv = new QVBoxLayout(top);
    tv->setContentsMargins(6, 6, 6, 8);
    tv->setSpacing(6);
    auto *presetRow = new QHBoxLayout;
    presetRow->setSpacing(6);
    presetRow->addWidget(new QLabel(QStringLiteral("Preset:"), top));
    m_preset = combo({}, top);
    presetRow->addWidget(m_preset, 1);
    auto *presetMenuBtn = iconButton(IcFlyout, QStringLiteral("Optimize menu"), top, 24, 18);
    presetRow->addSpacing(16);
    presetRow->addWidget(presetMenuBtn);
    tv->addLayout(presetRow);
    connect(m_preset, QOverload<int>::of(&QComboBox::activated), this, &IsSaveForWebDialog::slotPresetChosen);
    connect(presetMenuBtn, &QToolButton::clicked, this, [this, presetMenuBtn]() {
        QMenu menu(this);
        QAction *saveSet = menu.addAction(QStringLiteral("Save Settings..."));
        QAction *delSet = menu.addAction(QStringLiteral("Delete Settings"));
        delSet->setEnabled(m_userPresets.contains(m_preset->currentText()));
        menu.addSeparator();
        QAction *toSize = menu.addAction(QStringLiteral("Optimize to File Size..."));
        QAction *repop = menu.addAction(QStringLiteral("Repopulate Views"));
        repop->setEnabled(m_tabs->currentIndex() == 3);
        menu.addSeparator();
        QAction *link = menu.addAction(QStringLiteral("Link Slices"));
        link->setEnabled(false);
        QAction *unlink = menu.addAction(QStringLiteral("Unlink Slice"));
        unlink->setEnabled(false);
        QAction *chosen = menu.exec(presetMenuBtn->mapToGlobal(QPoint(0, presetMenuBtn->height())));
        if (chosen == saveSet) saveSettingsAs();
        else if (chosen == delSet) deleteSettings();
        else if (chosen == toSize) optimizeToFileSize();
        else if (chosen == repop) { repopulateViews(); for (int i = 2; i < 4; ++i) startOptimize(i); }
    });

    auto *fmt = groupFrame(top);
    auto *grid = new QGridLayout(fmt);
    grid->setContentsMargins(6, 6, 6, 8);
    grid->setHorizontalSpacing(4);
    grid->setVerticalSpacing(8);
    fmt->setProperty("sfwGrid", QVariant::fromValue<void *>(grid));
    m_format = combo(formatNames(), fmt, 150);
    m_format->setToolTip(QStringLiteral("Optimized file format"));
    m_reduction = combo(reductionNames(), fmt);
    m_reduction->setToolTip(QStringLiteral("Color reduction algorithm"));
    m_colors = combo({QStringLiteral("2"), QStringLiteral("4"), QStringLiteral("8"), QStringLiteral("16"), QStringLiteral("32"),
                      QStringLiteral("64"), QStringLiteral("128"), QStringLiteral("256")}, fmt, 88);
    m_colors->setEditable(true);
    m_colors->lineEdit()->setValidator(new QIntValidator(2, 256, m_colors));
    m_colors->setToolTip(QStringLiteral("Maximum number of colors in the color table"));
    m_dither = combo(ditherNames(), fmt);
    m_dither->setToolTip(QStringLiteral("Dither algorithm"));
    m_ditherAmount = new IsSfwPercentField(0, 100, 0, QStringLiteral("%"), fmt);
    m_ditherAmount->setToolTip(QStringLiteral("Dither amount"));
    m_transparency = new QCheckBox(QStringLiteral("Transparency"), fmt);
    m_matte = new IsSfwSwatchField(fmt);
    m_transDither = combo(transparencyDitherNames(), fmt);
    m_transDither->setToolTip(QStringLiteral("Transparency dither algorithm"));
    m_transAmount = new IsSfwPercentField(0, 100, 0, QStringLiteral("%"), fmt);
    m_interlaced = new QCheckBox(QStringLiteral("Interlaced"), fmt);
    m_webSnap = new IsSfwPercentField(0, 100, 0, QStringLiteral("%"), fmt);
    m_webSnap->setToolTip(QStringLiteral("Shift colors this close to web-safe colors onto them"));
    m_lossy = new IsSfwPercentField(0, 100, 0, QString(), fmt);
    m_lossy->setToolTip(QStringLiteral("Lossy: smaller files for some loss of quality"));
    m_jpegLevel = combo(jpegLevelNames(), fmt);
    m_quality = new IsSfwPercentField(0, 100, 0, QString(), fmt);
    m_progressive = new QCheckBox(QStringLiteral("Progressive"), fmt);
    m_blur = new IsSfwPercentField(0, 2, 2, QString(), fmt);
    m_optimized = new QCheckBox(QStringLiteral("Optimized"), fmt);
    m_embedProfile = new QCheckBox(QStringLiteral("Embed Color Profile"), fmt);
    const char *labels[8] = {"Colors:", "Dither:", "Matte:", "Amount:", "Web Snap:", "Lossy:", "Quality:", "Blur:"};
    for (int i = 0; i < 8; ++i) m_labels[i] = rightLabel(QString::fromLatin1(labels[i]), fmt);
    grid->addWidget(m_format, 0, 0, 1, 3, Qt::AlignLeft);
    grid->setColumnStretch(0, 1);
    tv->addWidget(fmt);

    m_srgb = new QCheckBox(QStringLiteral("Convert to sRGB"), top);
    m_srgb->setToolTip(QStringLiteral("Convert the image colors to sRGB"));
    tv->addWidget(m_srgb);
    auto *pm = new QGridLayout;
    pm->setHorizontalSpacing(6);
    pm->setVerticalSpacing(8);
    pm->addWidget(new QLabel(QStringLiteral("Preview:"), top), 0, 0);
    m_previewMode = combo(previewNames(), top);
    m_previewMode->setToolTip(QStringLiteral("How the preview simulates other displays"));
    pm->addWidget(m_previewMode, 0, 1);
    pm->addWidget(new QLabel(QStringLiteral("Metadata:"), top), 1, 0);
    m_metadata = combo(metadataNames(), top);
    m_metadata->setToolTip(QStringLiteral("Metadata to save with the file"));
    pm->addWidget(m_metadata, 1, 1);
    pm->setColumnStretch(1, 1);
    tv->addLayout(pm);
    v->addWidget(top);

    // --- Color Table
    auto *ct = groupFrame(panel);
    auto *cv = new QVBoxLayout(ct);
    cv->setContentsMargins(8, 4, 8, 6);
    cv->setSpacing(4);
    auto *ctHead = new QHBoxLayout;
    auto *ctTitle = new QLabel(QStringLiteral("Color Table"), ct);
    ctTitle->setObjectName(QStringLiteral("sfwSection"));
    ctHead->addWidget(ctTitle);
    ctHead->addStretch(1);
    auto *ctMenuBtn = iconButton(IcFlyout, QStringLiteral("Color Table menu"), ct, 24, 18);
    ctHead->addWidget(ctMenuBtn);
    cv->addLayout(ctHead);
    m_table = new IsSfwColorTable(ct);
    cv->addWidget(m_table, 0, Qt::AlignHCenter);
    auto *ctFoot = new QHBoxLayout;
    ctFoot->setSpacing(4);
    ctFoot->addStretch(1);
    m_tableCount = new QLabel(QStringLiteral("0"), ct);
    m_tableCount->setMinimumWidth(34);
    m_tableCount->setAlignment(Qt::AlignCenter);
    ctFoot->addWidget(m_tableCount);
    const struct { int icon; const char *tip; } tb[5] = {
        {IcMapTransparent, "Maps selected colors to transparent"},
        {IcWebShift, "Shifts/unshifts selected colors to web palette"},
        {IcLock, "Locks selected colors to prevent being dropped"},
        {IcNewColor, "Adds eyedropper color to palette"},
        {IcTrash, "Deletes all selected colors"}};
    for (int i = 0; i < 5; ++i) {
        m_tableButtons[i] = iconButton(tb[i].icon, QString::fromLatin1(tb[i].tip), ct, 24, 18);
        if (i == 3) ctFoot->addSpacing(28);
        ctFoot->addWidget(m_tableButtons[i]);
        connect(m_tableButtons[i], &QToolButton::clicked, this, [this, i]() { editColorTable(i); });
    }
    ctFoot->addStretch(1);
    cv->addLayout(ctFoot);
    v->addWidget(ct);
    connect(ctMenuBtn, &QToolButton::clicked, this, [this, ctMenuBtn]() {
        QMenu menu(this);
        colorTableMenu(&menu);
        menu.exec(ctMenuBtn->mapToGlobal(QPoint(0, ctMenuBtn->height())));
    });
    m_table->onSelectionChanged = [this]() { updateColorTable(); };
    m_table->onDoubleClicked = [this](int index) {
        const QVector<QRgb> t = m_table->table();
        if (index < 0 || index >= t.size() || qAlpha(t[index]) == 0) return;
        const QColor c = pickColor(QColor::fromRgb(t[index]), QStringLiteral("Color Table"));
        if (!c.isValid()) return;
        Settings s = m_paneSettings[m_currentPane];
        QVector<QRgb> custom;
        for (int i = 0; i < t.size(); ++i) {
            if (qAlpha(t[i]) == 0) continue;
            custom.append(i == index ? c.rgb() : t[i]);
        }
        s.customTable = custom;
        s.reduction = Custom;
        if (!s.lockedColors.contains(c.rgb())) s.lockedColors.append(c.rgb());
        m_paneSettings[m_currentPane] = s;
        showSettings(s);
        startOptimize(m_currentPane);
    };

    // --- Image Size
    auto *is = groupFrame(panel);
    auto *iv = new QVBoxLayout(is);
    iv->setContentsMargins(8, 4, 8, 8);
    iv->setSpacing(6);
    auto *isTitle = new QLabel(QStringLiteral("Image Size"), is);
    isTitle->setObjectName(QStringLiteral("sfwSection"));
    iv->addWidget(isTitle);
    auto *ig = new QGridLayout;
    ig->setHorizontalSpacing(4);
    ig->setVerticalSpacing(6);
    m_width = new QLineEdit(is);
    m_height = new QLineEdit(is);
    m_percent = new QLineEdit(is);
    for (QLineEdit *e : {m_width, m_height, m_percent}) e->setFixedHeight(22);
    m_width->setValidator(new QIntValidator(1, 300000, m_width));
    m_height->setValidator(new QIntValidator(1, 300000, m_height));
    m_percent->setValidator(new QDoubleValidator(0.1, 10000, 2, m_percent));
    m_width->setFixedWidth(84);
    m_height->setFixedWidth(84);
    ig->addWidget(new QLabel(QStringLiteral("W:"), is), 0, 0);
    ig->addWidget(m_width, 0, 1);
    ig->addWidget(new QLabel(QStringLiteral("px"), is), 0, 2);
    ig->addWidget(new QLabel(QStringLiteral("H:"), is), 1, 0);
    ig->addWidget(m_height, 1, 1);
    ig->addWidget(new QLabel(QStringLiteral("px"), is), 1, 2);
    m_linkSize = iconButton(IcLink, QStringLiteral("Constrain proportions"), is, 22, 20);
    m_linkSize->setCheckable(true);
    m_linkSize->setChecked(true);
    m_linkSize->setFixedHeight(48);
    ig->addWidget(m_linkSize, 0, 3, 2, 1);
    ig->addWidget(rightLabel(QStringLiteral("Percent:"), is), 0, 4);
    ig->addWidget(m_percent, 0, 5);
    ig->addWidget(new QLabel(QStringLiteral("%"), is), 0, 6);
    ig->addWidget(rightLabel(QStringLiteral("Quality:"), is), 1, 4);
    m_resampleBox = combo(resampleNames(), is);
    m_resampleBox->setCurrentIndex(Bicubic);
    m_resampleBox->setToolTip(QStringLiteral("Resampling method"));
    ig->addWidget(m_resampleBox, 1, 5, 1, 2);
    ig->setColumnStretch(5, 1);
    iv->addLayout(ig);
    v->addWidget(is);
    connect(m_width, &QLineEdit::editingFinished, this, [this]() { slotSizeEdited(0); });
    connect(m_height, &QLineEdit::editingFinished, this, [this]() { slotSizeEdited(1); });
    connect(m_percent, &QLineEdit::editingFinished, this, [this]() { slotSizeEdited(2); });
    connect(m_resampleBox, QOverload<int>::of(&QComboBox::activated), this, [this](int i) { m_resample = i; startResize(); });

    // --- Animation
    auto *an = groupFrame(panel);
    auto *av = new QVBoxLayout(an);
    av->setContentsMargins(8, 4, 8, 8);
    av->setSpacing(6);
    auto *anTitle = new QLabel(QStringLiteral("Animation"), an);
    anTitle->setObjectName(QStringLiteral("sfwSection"));
    av->addWidget(anTitle);
    auto *loopRow = new QHBoxLayout;
    m_loopingLabel = new QLabel(QStringLiteral("Looping Options:"), an);
    loopRow->addWidget(m_loopingLabel);
    m_looping = combo(loopingNames(), an);
    m_looping->setCurrentIndex(LoopForever);
    loopRow->addWidget(m_looping, 1);
    av->addLayout(loopRow);
    connect(m_looping, QOverload<int>::of(&QComboBox::activated), this, [this](int i) {
        if (i == LoopOnce) m_loops = 1;
        else if (i == LoopForever) m_loops = 0;
        else {
            bool ok = false;
            const int n = QInputDialog::getInt(this, QStringLiteral("Animation Loop Options"), QStringLiteral("Play:"),
                                               std::max(2, m_loops), 1, 65535, 1, &ok);
            if (ok) m_loops = n;
        }
        setLoops(m_loops);
        for (int p = 1; p < 4; ++p) startOptimize(p);
    });
    auto *frameRow = new QFrame(an);
    frameRow->setObjectName(QStringLiteral("sfwReadout"));
    auto *fr = new QHBoxLayout(frameRow);
    fr->setContentsMargins(6, 1, 2, 1);
    fr->setSpacing(2);
    m_frameLabel = new QLabel(QStringLiteral("1 of 1"), frameRow);
    m_frameLabel->setAlignment(Qt::AlignCenter);
    fr->addWidget(m_frameLabel, 1);
    const struct { int icon; const char *tip; } ab[5] = {
        {IcFirst, "Selects first frame"}, {IcPrev, "Selects previous frame"}, {IcPlay, "Plays animation"},
        {IcNext, "Selects next frame"}, {IcLast, "Selects last frame"}};
    for (int i = 0; i < 5; ++i) {
        m_animButtons[i] = iconButton(ab[i].icon, QString::fromLatin1(ab[i].tip), frameRow, 34, 18);
        m_animButtons[i]->setFixedHeight(22);
        fr->addWidget(m_animButtons[i]);
        connect(m_animButtons[i], &QToolButton::clicked, this, [this, i]() { slotAnimationStep(i); });
    }
    av->addWidget(frameRow);
    v->addWidget(an);
    v->addStretch(1);

    // edits -> settings
    auto edited = [this]() { slotSettingsEdited(); };
    for (QComboBox *c : {m_reduction, m_dither, m_transDither, m_previewMode, m_metadata}) {
        connect(c, QOverload<int>::of(&QComboBox::activated), this, edited);
    }
    connect(m_format, QOverload<int>::of(&QComboBox::activated), this, &IsSaveForWebDialog::slotFormatChanged);
    connect(m_colors, QOverload<int>::of(&QComboBox::activated), this, edited);
    connect(m_colors->lineEdit(), &QLineEdit::editingFinished, this, edited);
    connect(m_jpegLevel, QOverload<int>::of(&QComboBox::activated), this, [this](int level) {
        m_quality->setValue(jpegLevelQuality(level));
        slotSettingsEdited();
    });
    for (QCheckBox *c : {m_transparency, m_interlaced, m_progressive, m_optimized, m_embedProfile, m_srgb}) {
        connect(c, &QCheckBox::toggled, this, edited);
    }
    for (IsSfwPercentField *f : {m_ditherAmount, m_transAmount, m_webSnap, m_lossy, m_quality, m_blur}) {
        f->onChanged = edited;
    }
    m_matte->onChanged = edited;
    m_matte->eyedropperColor = [this]() { return m_source.eyedropperColor; };
    m_matte->pick = [this](const QColor &c) { return pickColor(c, QStringLiteral("Matte")); };

    scroll->setWidget(panel);
    return scroll;
}

// ---------------------------------------------------------- settings <-> UI

void IsSaveForWebDialog::showSettings(const Settings &s)
{
    m_updatingUi = true;
    m_format->setCurrentIndex(s.format);
    m_reduction->setCurrentIndex(s.reduction);
    m_colors->setEditText(QString::number(s.colors));
    m_dither->setCurrentIndex(s.dither);
    m_ditherAmount->setValue(s.ditherAmount);
    m_transparency->setChecked(s.transparency);
    m_matte->setColor(s.matte);
    m_transDither->setCurrentIndex(s.transparencyDither);
    m_transAmount->setValue(s.transparencyDitherAmount);
    m_interlaced->setChecked(s.interlaced);
    m_webSnap->setValue(s.webSnap);
    m_lossy->setValue(s.lossy);
    m_jpegLevel->setCurrentIndex(jpegLevelFor(s.jpegQuality));
    m_quality->setValue(s.jpegQuality);
    m_progressive->setChecked(s.progressive);
    m_blur->setValue(s.blur);
    m_optimized->setChecked(s.optimized);
    m_embedProfile->setChecked(s.embedProfile);
    m_srgb->setChecked(s.convertToSrgb);
    m_previewMode->setCurrentIndex(s.preview);
    m_metadata->setCurrentIndex(s.metadata);
    m_updatingUi = false;
    updateVisibility();
    updatePresetLabel();
    updateColorTable();
}

Settings IsSaveForWebDialog::readSettings() const
{
    Settings s = m_paneSettings[m_currentPane];
    s.format = m_format->currentIndex();
    s.reduction = m_reduction->currentIndex();
    s.colors = qBound(2, m_colors->currentText().toInt(), 256);
    s.dither = m_dither->currentIndex();
    s.ditherAmount = int(m_ditherAmount->value());
    s.transparency = m_transparency->isChecked();
    s.matte = m_matte->color();
    s.transparencyDither = m_transDither->currentIndex();
    s.transparencyDitherAmount = int(m_transAmount->value());
    s.interlaced = m_interlaced->isChecked();
    s.webSnap = int(m_webSnap->value());
    s.lossy = int(m_lossy->value());
    s.jpegQuality = int(m_quality->value());
    s.progressive = m_progressive->isChecked();
    s.blur = m_blur->value();
    s.optimized = m_optimized->isChecked();
    s.embedProfile = m_embedProfile->isChecked();
    s.convertToSrgb = m_srgb->isChecked();
    s.preview = m_previewMode->currentIndex();
    s.metadata = m_metadata->currentIndex();
    if (s.reduction != Custom) s.customTable.clear();
    return s;
}

void IsSaveForWebDialog::updateVisibility()
{
    auto *grid = static_cast<QGridLayout *>(m_format->parentWidget()->property("sfwGrid").value<void *>());
    if (!grid) return;
    // take every settings widget out, then put back the rows of this format
    QList<QWidget *> all = {m_reduction, m_colors, m_dither, m_ditherAmount, m_transparency, m_matte, m_transDither,
                            m_transAmount, m_interlaced, m_webSnap, m_lossy, m_jpegLevel, m_quality, m_progressive,
                            m_blur, m_optimized, m_embedProfile};
    for (int i = 0; i < 8; ++i) all << m_labels[i];
    for (QWidget *w : all) { grid->removeWidget(w); w->hide(); }
    struct Row { QWidget *left; QLabel *label; QWidget *field; };
    QVector<Row> rows;
    const int f = m_format->currentIndex();
    if (f == GIF || f == PNG8) {
        rows = {{m_reduction, m_labels[0], m_colors}, {m_dither, m_labels[1], m_ditherAmount},
                {m_transparency, m_labels[2], m_matte}, {m_transDither, m_labels[3], m_transAmount},
                {m_interlaced, m_labels[4], m_webSnap}};
        if (f == GIF) rows.append({nullptr, m_labels[5], m_lossy});
    } else if (f == JPEG) {
        rows = {{m_jpegLevel, m_labels[6], m_quality}, {m_progressive, m_labels[7], m_blur},
                {m_optimized, m_labels[2], m_matte}, {m_embedProfile, nullptr, nullptr}};
    } else if (f == PNG24) {
        rows = {{m_transparency, m_labels[2], m_matte}, {m_interlaced, nullptr, nullptr}};
    } else {
        rows = {{m_dither, m_labels[1], m_ditherAmount}};
    }
    for (int r = 0; r < rows.size(); ++r) {
        if (rows[r].left) { grid->addWidget(rows[r].left, r + 1, 0); rows[r].left->show(); }
        if (rows[r].label) { grid->addWidget(rows[r].label, r + 1, 1); rows[r].label->show(); }
        if (rows[r].field) { grid->addWidget(rows[r].field, r + 1, 2); rows[r].field->show(); }
    }
    for (QComboBox *c : {m_reduction, m_dither, m_transDither, m_jpegLevel}) c->setFixedWidth(164);

    const bool dithered = m_dither->currentIndex() != NoDither;
    m_ditherAmount->setEnabled(dithered);
    m_labels[1]->setEnabled(dithered);
    const bool transp = m_transparency->isChecked();
    m_transDither->setEnabled(transp);
    const bool tAmount = transp && m_transDither->currentIndex() != NoDither;
    m_transAmount->setEnabled(tAmount);
    m_labels[3]->setEnabled(tAmount);
    m_colors->setEnabled(m_reduction->currentIndex() != BlackWhite);
    m_embedProfile->setEnabled(m_srgb->isChecked());
}

void IsSaveForWebDialog::updatePresetLabel()
{
    const Settings cur = m_paneSettings[m_currentPane];
    m_preset->blockSignals(true);
    m_preset->clear();
    m_preset->addItem(QStringLiteral("[Unnamed]"));
    const QStringList builtIn = Settings::presetNames();
    int match = 0;
    for (int i = 0; i < builtIn.size(); ++i) {
        m_preset->addItem(builtIn[i]);
        Settings p = Settings::preset(i);
        p.convertToSrgb = cur.convertToSrgb;
        p.preview = cur.preview;
        p.metadata = cur.metadata;
        p.matte = cur.matte;
        if (p == cur) match = m_preset->count() - 1;
    }
    for (auto it = m_userPresets.constBegin(); it != m_userPresets.constEnd(); ++it) {
        m_preset->addItem(it.key());
        if (Settings::fromString(it.value()) == cur) match = m_preset->count() - 1;
    }
    m_preset->setCurrentIndex(match);
    m_preset->blockSignals(false);
}

// ----------------------------------------------------------------- slots

void IsSaveForWebDialog::slotSettingsEdited()
{
    if (m_updatingUi) return;
    m_paneSettings[m_currentPane] = readSettings();
    if (m_paneSettings[m_currentPane].convertToSrgb != m_framesSrgb && m_source.resizer) {
        // the pixels come again from the document, in sRGB or its own profile
        for (int i = 1; i < 4; ++i) m_paneSettings[i].convertToSrgb = m_paneSettings[m_currentPane].convertToSrgb;
        startResize();
    }
    updateVisibility();
    updatePresetLabel();
    m_paneDirty[m_currentPane] = true;
    updatePaneInfo(m_currentPane);
    updateAnimationControls();
    m_optimizeTimer->start();
}

void IsSaveForWebDialog::slotFormatChanged()
{
    slotSettingsEdited();
}

void IsSaveForWebDialog::slotPresetChosen(int index)
{
    if (index <= 0) return;
    const Settings cur = m_paneSettings[m_currentPane];
    Settings s;
    const int builtIn = Settings::presetNames().size();
    if (index - 1 < builtIn) {
        s = Settings::preset(index - 1);
        s.convertToSrgb = cur.convertToSrgb;
        s.preview = cur.preview;
        s.metadata = cur.metadata;
        s.matte = cur.matte;
    } else {
        s = Settings::fromString(m_userPresets.value(m_preset->itemText(index)));
    }
    m_paneSettings[m_currentPane] = s;
    showSettings(s);
    startOptimize(m_currentPane);
}

void IsSaveForWebDialog::slotOptimizeNow()
{
    for (int i = 1; i < 4; ++i) {
        if (m_paneDirty[i] || m_paneResults[i].data.isEmpty()) startOptimize(i);
    }
}

void IsSaveForWebDialog::startOptimize(int pane)
{
    if (pane < 1 || pane > 3 || m_frames.isEmpty()) return;
    // only the panes on screen are worked on; the rest wait until shown
    if (!m_view->panes().contains(pane) && !(pane == m_currentPane)) {
        m_paneDirty[pane] = true;
        return;
    }
    const int gen = ++m_paneGeneration[pane];
    m_paneDirty[pane] = true;
    updatePaneInfo(pane);
    const QVector<Frame> frames = (m_paneSettings[pane].format == GIF) ? m_frames : QVector<Frame>{m_frames.value(m_frameIndex)};
    const Settings s = m_paneSettings[pane];
    const QMap<QString, QString> meta = m_source.metadata;
    const int loops = m_loops;
    m_watchers[pane]->setProperty("generation", gen);
    m_watchers[pane]->setFuture(QtConcurrent::run([frames, s, meta, loops]() { return optimize(frames, s, meta, loops); }));
}

void IsSaveForWebDialog::startResize()
{
    if (m_source.frames.isEmpty() || m_outputSize.isEmpty()) return;
    const int gen = ++m_resizeGeneration;
    const QVector<Frame> src = m_source.frames;
    const QSize size = m_outputSize;
    const int resample = m_resample;
    const Resizer resizer = m_source.resizer;
    const bool srgb = m_paneSettings[m_currentPane].convertToSrgb;
    m_framesSrgb = srgb;
    for (int i = 1; i < 4; ++i) { m_paneDirty[i] = true; updatePaneInfo(i); }
    m_resizeWatcher->setProperty("generation", gen);
    m_resizeWatcher->setFuture(QtConcurrent::run([src, size, resample, resizer, srgb]() {
        if (src.first().image.size() == size && (srgb || !resizer)) return src;
        return resizer ? resizer(size, resample, srgb) : qtResize(src, size, resample);
    }));
    m_width->setText(QString::number(size.width()));
    m_height->setText(QString::number(size.height()));
    const QSize native = m_source.frames.first().image.size();
    m_percent->setText(QString::number(100.0 * size.width() / native.width(), 'g', 4));
}

void IsSaveForWebDialog::slotTabChanged(int tab)
{
    QVector<int> panes;
    switch (tab) {
    case 0: panes = {0}; break;
    case 2: panes = {0, 1}; break;
    case 3: panes = {0, 1, 2, 3}; break;
    default: panes = {1}; break;
    }
    if (tab != 3 && m_currentPane != 1) slotPaneSelected(1);
    m_view->setPanes(panes);
    m_view->setSelected(m_currentPane);
    slotOptimizeNow();
}

void IsSaveForWebDialog::slotPaneSelected(int pane)
{
    if (pane < 1 || pane > 3) return;
    m_currentPane = pane;
    m_view->setSelected(pane);
    showSettings(m_paneSettings[pane]);
}

void IsSaveForWebDialog::slotHover(int pane, const QPoint &pt)
{
    const QImage img = pane >= 0 ? m_view->image(pane) : QImage();
    if (pane < 0 || pt.x() < 0 || img.isNull() || !img.rect().contains(pt)) {
        for (int i = 0; i < 6; ++i) m_readout[i]->setText(m_readout[i]->property("name").toString() + QStringLiteral(": --"));
        return;
    }
    const QRgb c = img.pixel(pt);
    m_readout[0]->setText(QStringLiteral("R: %1").arg(qRed(c)));
    m_readout[1]->setText(QStringLiteral("G: %1").arg(qGreen(c)));
    m_readout[2]->setText(QStringLiteral("B: %1").arg(qBlue(c)));
    m_readout[3]->setText(QStringLiteral("Alpha: %1").arg(qAlpha(c)));
    m_readout[4]->setText(QStringLiteral("Hex: %1").arg(QString::asprintf("%02X%02X%02X", qRed(c), qGreen(c), qBlue(c))));
    const QImage &ix = pane > 0 ? m_paneResults[pane].indexed : QImage();
    if (!ix.isNull() && ix.rect().contains(pt) && m_frameIndex == 0) m_readout[5]->setText(QStringLiteral("Index: %1").arg(ix.pixelIndex(pt)));
    else m_readout[5]->setText(QStringLiteral("Index: --"));
}

void IsSaveForWebDialog::slotSampled(const QColor &color)
{
    m_source.eyedropperColor = QColor(color.red(), color.green(), color.blue());
    if (m_repaintSwatch) m_repaintSwatch();
    // a sampled colour in an optimized view selects it in the Color Table
    const QVector<QRgb> t = m_table->table();
    for (int i = 0; i < t.size(); ++i) {
        if (qAlpha(t[i]) != 0 && (t[i] & 0xffffff) == (color.rgb() & 0xffffff)) { m_table->select({i}); break; }
    }
}

void IsSaveForWebDialog::slotZoomEdited()
{
    const QString t = m_zoomBox->currentText();
    if (t.startsWith(QLatin1String("Fit"))) { m_view->fit(); return; }
    QString n = t;
    n.remove(QLatin1Char('%'));
    bool ok = false;
    const double v = n.trimmed().toDouble(&ok);
    if (ok && v > 0) m_view->setZoom(v / 100.0);
    updateZoomBox();
}

void IsSaveForWebDialog::updateZoomBox()
{
    const double z = m_view->zoom() * 100.0;
    const QString text = QString::number(z, 'f', z < 10 ? 2 : (std::fabs(z - std::round(z)) < 0.05 ? 0 : 1)) + QLatin1Char('%');
    m_zoomBox->blockSignals(true);
    m_zoomBox->setEditText(text);
    m_zoomBox->blockSignals(false);
    setWindowTitle(QStringLiteral("Save for Web (%1)").arg(text));
}

void IsSaveForWebDialog::slotSizeEdited(int which)
{
    if (m_source.frames.isEmpty()) return;
    const QSize native = m_source.frames.first().image.size();
    QSize size = m_outputSize;
    const double aspect = double(native.width()) / native.height();
    if (which == 0) {
        size.setWidth(std::max(1, m_width->text().toInt()));
        if (m_linkSize->isChecked()) size.setHeight(std::max(1, int(std::lround(size.width() / aspect))));
    } else if (which == 1) {
        size.setHeight(std::max(1, m_height->text().toInt()));
        if (m_linkSize->isChecked()) size.setWidth(std::max(1, int(std::lround(size.height() * aspect))));
    } else {
        const double pct = m_percent->text().toDouble();
        if (pct <= 0) return;
        size = QSize(std::max(1, int(std::lround(native.width() * pct / 100.0))),
                     std::max(1, int(std::lround(native.height() * pct / 100.0))));
    }
    if (size == m_outputSize) {
        m_width->setText(QString::number(size.width()));
        m_height->setText(QString::number(size.height()));
        return;
    }
    m_outputSize = size;
    startResize();
}

// ------------------------------------------------------------- pane info

void IsSaveForWebDialog::updatePaneInfo(int pane)
{
    if (pane == 0) {
        const QSize sz = m_frames.isEmpty() ? QSize() : m_frames.first().image.size();
        const qint64 raw = qint64(sz.width()) * sz.height() * 3;
        m_view->setInfo(0, {QStringLiteral("Original: \"%1\"").arg(m_source.documentName), shortSize(raw)}, {}, false);
        return;
    }
    const Settings &s = m_paneSettings[pane];
    const Result &r = m_paneResults[pane];
    const bool busy = m_paneDirty[pane];
    QStringList left{formatNames().value(s.format)};
    QStringList right;
    if (!r.data.isEmpty()) {
        left << shortSize(r.data.size())
             << QStringLiteral("%1 sec @ %2").arg(downloadSeconds(r.data.size(), m_kbps)).arg(speedLabel(m_kbps));
    } else if (!r.error.isEmpty()) {
        left << r.error;
    }
    if (s.format == GIF || s.format == PNG8) {
        right << (s.dither == NoDither ? QStringLiteral("No dither") : QStringLiteral("%1% dither").arg(s.ditherAmount))
              << QStringLiteral("%1 palette").arg(reductionNames().value(s.reduction))
              << QStringLiteral("%1 colors").arg(r.colorTable.size());
    } else if (s.format == JPEG) {
        right << QStringLiteral("%1 quality").arg(s.jpegQuality);
    } else if (s.format == WBMP) {
        right << (s.dither == NoDither ? QStringLiteral("No dither") : QStringLiteral("%1% dither").arg(s.ditherAmount));
    }
    m_view->setInfo(pane, left, right, busy);
}

// ----------------------------------------------------------- color table

void IsSaveForWebDialog::updateColorTable()
{
    const Settings &s = m_paneSettings[m_currentPane];
    const bool indexed = s.format == GIF || s.format == PNG8 || s.format == WBMP;
    const QVector<QRgb> table = indexed ? m_paneResults[m_currentPane].colorTable : QVector<QRgb>();
    m_table->setTable(table, s.lockedColors, s.transparentColors);
    m_tableCount->setText(table.isEmpty() ? QString() : QString::number(table.size()));
    const bool sel = !m_table->selection().isEmpty() && indexed && s.format != WBMP;
    for (int i = 0; i < 5; ++i) m_tableButtons[i]->setEnabled(i == 3 ? (indexed && s.format != WBMP && table.size() < 256) : sel);
}

void IsSaveForWebDialog::editColorTable(int action)
{
    Settings s = m_paneSettings[m_currentPane];
    const QVector<QRgb> t = m_table->table();
    const QVector<int> sel = m_table->selection();
    auto solid = [](QRgb c) { return qRgb(qRed(c), qGreen(c), qBlue(c)); };
    auto toCustom = [&](const QVector<QRgb> &table) {
        QVector<QRgb> custom;
        for (QRgb c : table) {
            if (qAlpha(c) != 0) custom.append(solid(c));
        }
        s.customTable = custom;
        s.reduction = Custom;
    };
    switch (action) {
    case 0: {   // map to transparent (toggle)
        for (int i : sel) {
            const QRgb c = solid(t.value(i));
            if (qAlpha(t.value(i)) == 0) continue;
            if (s.transparentColors.contains(c)) s.transparentColors.removeAll(c);
            else s.transparentColors.append(c);
        }
        break;
    }
    case 1: {   // web shift
        QVector<QRgb> nt = t;
        for (int i : sel) {
            if (qAlpha(nt[i]) == 0) continue;
            const QRgb shifted = webShift(nt[i]);
            if (s.lockedColors.contains(solid(nt[i]))) {
                s.lockedColors.removeAll(solid(nt[i]));
                s.lockedColors.append(solid(shifted));
            }
            nt[i] = shifted;
        }
        toCustom(nt);
        break;
    }
    case 2: {   // lock (toggle)
        for (int i : sel) {
            const QRgb c = solid(t.value(i));
            if (qAlpha(t.value(i)) == 0) continue;
            if (s.lockedColors.contains(c)) s.lockedColors.removeAll(c);
            else s.lockedColors.append(c);
        }
        break;
    }
    case 3: {   // new colour from the eyedropper, locked
        QVector<QRgb> nt = t;
        const QRgb c = m_source.eyedropperColor.rgb();
        if (!nt.contains(c)) nt.append(c);
        if (!s.lockedColors.contains(c)) s.lockedColors.append(c);
        toCustom(nt);
        break;
    }
    case 4: {   // delete
        QVector<QRgb> nt;
        for (int i = 0; i < t.size(); ++i) {
            if (!sel.contains(i)) nt.append(t[i]);
            else s.lockedColors.removeAll(solid(t[i]));
        }
        toCustom(nt);
        break;
    }
    default:
        break;
    }
    m_paneSettings[m_currentPane] = s;
    showSettings(s);
    startOptimize(m_currentPane);
}

void IsSaveForWebDialog::colorTableMenu(QMenu *menu)
{
    const Settings &s = m_paneSettings[m_currentPane];
    const bool indexed = s.format == GIF || s.format == PNG8;
    const QVector<QRgb> t = m_table->table();
    const bool sel = !m_table->selection().isEmpty();
    auto add = [menu, indexed](const QString &text, bool enabled = true) {
        QAction *a = menu->addAction(text);
        a->setEnabled(indexed && enabled);
        return a;
    };
    QAction *newColor = add(QStringLiteral("New Color"), t.size() < 256);
    QAction *delColor = add(QStringLiteral("Delete Color"), sel);
    menu->addSeparator();
    QAction *selAll = add(QStringLiteral("Select All Colors"));
    QAction *selWeb = add(QStringLiteral("Select All Web Safe Colors"));
    QAction *selNonWeb = add(QStringLiteral("Select All Non-Web Safe Colors"));
    QAction *deselect = add(QStringLiteral("Deselect All Colors"), sel);
    menu->addSeparator();
    QAction *mapTrans = add(QStringLiteral("Map Selected Colors to/from Transparent"), sel);
    QAction *unmapAll = add(QStringLiteral("Unmap All Transparent Colors"), !s.transparentColors.isEmpty());
    menu->addSeparator();
    QAction *lockSel = add(QStringLiteral("Lock/Unlock Selected Colors"), sel);
    QAction *unlockAll = add(QStringLiteral("Unlock All Colors"), !s.lockedColors.isEmpty());
    menu->addSeparator();
    QAction *shiftSel = add(QStringLiteral("Shift/Unshift Selected Colors to Web Palette"), sel);
    QAction *unshiftAll = add(QStringLiteral("Unshift All Colors"), s.reduction == Custom);
    menu->addSeparator();
    QAction *sortHue = add(QStringLiteral("Sort by Hue"));
    QAction *sortLum = add(QStringLiteral("Sort by Luminance"));
    QAction *sortPop = add(QStringLiteral("Sort by Popularity"));
    menu->addSeparator();
    QAction *load = add(QStringLiteral("Load Color Table..."));
    QAction *save = add(QStringLiteral("Save Color Table..."), !t.isEmpty());

    connect(newColor, &QAction::triggered, this, [this]() { editColorTable(3); });
    connect(delColor, &QAction::triggered, this, [this]() { editColorTable(4); });
    connect(mapTrans, &QAction::triggered, this, [this]() { editColorTable(0); });
    connect(lockSel, &QAction::triggered, this, [this]() { editColorTable(2); });
    connect(shiftSel, &QAction::triggered, this, [this]() { editColorTable(1); });
    connect(selAll, &QAction::triggered, this, [this, t]() {
        QVector<int> all;
        for (int i = 0; i < t.size(); ++i) all.append(i);
        m_table->select(all);
    });
    connect(selWeb, &QAction::triggered, this, [this, t]() {
        QVector<int> l;
        for (int i = 0; i < t.size(); ++i) if (qAlpha(t[i]) && isWebSafe(t[i])) l.append(i);
        m_table->select(l);
    });
    connect(selNonWeb, &QAction::triggered, this, [this, t]() {
        QVector<int> l;
        for (int i = 0; i < t.size(); ++i) if (qAlpha(t[i]) && !isWebSafe(t[i])) l.append(i);
        m_table->select(l);
    });
    connect(deselect, &QAction::triggered, this, [this]() { m_table->select({}); });
    auto apply = [this](const Settings &s) {
        m_paneSettings[m_currentPane] = s;
        showSettings(s);
        startOptimize(m_currentPane);
    };
    connect(unmapAll, &QAction::triggered, this, [this, apply]() {
        Settings s = m_paneSettings[m_currentPane];
        s.transparentColors.clear();
        apply(s);
    });
    connect(unlockAll, &QAction::triggered, this, [this, apply]() {
        Settings s = m_paneSettings[m_currentPane];
        s.lockedColors.clear();
        apply(s);
    });
    connect(unshiftAll, &QAction::triggered, this, [this, apply]() {
        Settings s = m_paneSettings[m_currentPane];
        s.reduction = Selective;
        s.customTable.clear();
        apply(s);
    });
    auto sortBy = [this, apply, t](int how) {
        Settings s = m_paneSettings[m_currentPane];
        QVector<QRgb> solid;
        for (QRgb c : t) if (qAlpha(c)) solid.append(qRgb(qRed(c), qGreen(c), qBlue(c)));
        if (how == 0) {
            std::stable_sort(solid.begin(), solid.end(), [](QRgb a, QRgb b) {
                return QColor(a).hsvHueF() < QColor(b).hsvHueF();
            });
        } else if (how == 1) {
            std::stable_sort(solid.begin(), solid.end(), [](QRgb a, QRgb b) { return qGray(a) < qGray(b); });
        } else {
            // popularity: how many pixels of the optimized frame use each entry
            const QImage &ix = m_paneResults[m_currentPane].indexed;
            QVector<qint64> use(t.size(), 0);
            for (int y = 0; y < ix.height(); ++y) {
                const uchar *l = ix.constScanLine(y);
                for (int x = 0; x < ix.width(); ++x) if (l[x] < use.size()) use[l[x]]++;
            }
            QVector<int> order;
            for (int i = 0; i < t.size(); ++i) if (qAlpha(t[i])) order.append(i);
            std::stable_sort(order.begin(), order.end(), [&use](int a, int b) { return use[a] > use[b]; });
            solid.clear();
            for (int i : order) solid.append(qRgb(qRed(t[i]), qGreen(t[i]), qBlue(t[i])));
        }
        s.customTable = solid;
        s.reduction = Custom;
        apply(s);
    };
    connect(sortHue, &QAction::triggered, this, [sortBy]() { sortBy(0); });
    connect(sortLum, &QAction::triggered, this, [sortBy]() { sortBy(1); });
    connect(sortPop, &QAction::triggered, this, [sortBy]() { sortBy(2); });
    connect(load, &QAction::triggered, this, [this, apply]() {
        const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("Load Color Table"), m_directory,
                                                          QStringLiteral("Color Tables (*.act);;GIF Images (*.gif)"));
        if (path.isEmpty()) return;
        QVector<QRgb> table;
        if (path.endsWith(QLatin1String(".gif"), Qt::CaseInsensitive)) {
            QImage g(path);
            g = g.convertToFormat(QImage::Format_Indexed8);
            for (QRgb c : g.colorTable()) if (qAlpha(c)) table.append(qRgb(qRed(c), qGreen(c), qBlue(c)));
        } else {
            QFile f(path);
            if (!f.open(QIODevice::ReadOnly)) return;
            const QByteArray d = f.readAll();
            // 768 bytes of RGB, optionally followed by a 2-byte count and 2-byte transparent index
            int count = std::min(256, int(d.size() / 3));
            if (d.size() >= 772) count = qBound(1, (quint8(d[768]) << 8) | quint8(d[769]), 256);
            for (int i = 0; i < count; ++i) table.append(qRgb(quint8(d[i * 3]), quint8(d[i * 3 + 1]), quint8(d[i * 3 + 2])));
        }
        if (table.isEmpty()) return;
        Settings s = m_paneSettings[m_currentPane];
        s.customTable = table;
        s.reduction = Custom;
        s.colors = std::max(s.colors, int(table.size()));
        apply(s);
    });
    connect(save, &QAction::triggered, this, [this, t]() {
        QString path = QFileDialog::getSaveFileName(this, QStringLiteral("Save Color Table"), m_directory,
                                                    QStringLiteral("Color Tables (*.act)"));
        if (path.isEmpty()) return;
        if (!path.endsWith(QLatin1String(".act"), Qt::CaseInsensitive)) path += QStringLiteral(".act");
        QByteArray d(772, 0);
        int transparent = 0xffff;
        for (int i = 0; i < t.size() && i < 256; ++i) {
            d[i * 3] = char(qRed(t[i]));
            d[i * 3 + 1] = char(qGreen(t[i]));
            d[i * 3 + 2] = char(qBlue(t[i]));
            if (qAlpha(t[i]) == 0) transparent = i;
        }
        d[768] = char((t.size() >> 8) & 0xff);
        d[769] = char(t.size() & 0xff);
        d[770] = char((transparent >> 8) & 0xff);
        d[771] = char(transparent & 0xff);
        QFile f(path);
        if (f.open(QIODevice::WriteOnly)) f.write(d);
    });
}

// ------------------------------------------------------------- animation

void IsSaveForWebDialog::updateAnimationControls()
{
    const int n = m_frames.size();
    const bool anim = n > 1 && m_paneSettings[m_currentPane].format == GIF;
    m_looping->setEnabled(anim);
    m_loopingLabel->setEnabled(anim);
    m_frameLabel->setEnabled(anim);
    for (QToolButton *b : m_animButtons) b->setEnabled(anim);
    m_frameLabel->setText(QStringLiteral("%1 of %2").arg(std::min(m_frameIndex + 1, std::max(1, n))).arg(std::max(1, n)));
    m_animButtons[2]->setIcon(makeIcon(m_playTimer->isActive() ? IcStop : IcPlay, 18));
}

void IsSaveForWebDialog::slotAnimationStep(int how)
{
    const int n = m_frames.size();
    if (n < 2) return;
    if (how == 2) {
        if (m_playTimer->isActive()) m_playTimer->stop();
        else m_playTimer->start(std::max(20, m_frames.value(m_frameIndex).delayMs));
        updateAnimationControls();
        return;
    }
    m_playTimer->stop();
    if (how == 0) m_frameIndex = 0;
    else if (how == 1) m_frameIndex = (m_frameIndex + n - 1) % n;
    else if (how == 3) m_frameIndex = (m_frameIndex + 1) % n;
    else m_frameIndex = n - 1;
    m_view->setImage(0, m_frames.value(m_frameIndex).image);
    for (int i = 1; i < 4; ++i) {
        const QVector<QImage> &pv = m_paneResults[i].preview;
        if (!pv.isEmpty()) m_view->setImage(i, previewTransform(pv.value(std::min(m_frameIndex, int(pv.size()) - 1)), m_paneSettings[i].preview));
    }
    updateAnimationControls();
}

void IsSaveForWebDialog::slotPlayTick()
{
    const int n = m_frames.size();
    if (n < 2) return;
    const bool wrapped = m_frameIndex + 1 >= n;
    slotAnimationStep(3);
    if (wrapped && m_loops == 1) { updateAnimationControls(); return; }
    m_playTimer->start(std::max(20, m_frames.value(m_frameIndex).delayMs));
    updateAnimationControls();
}

// ------------------------------------------------------------ 4-Up, presets

void IsSaveForWebDialog::repopulateViews()
{
    // views 2 and 3 show the selected settings at lower quality
    const Settings base = m_paneSettings[m_currentPane == 1 ? 1 : m_currentPane];
    for (int k = 0; k < 2; ++k) {
        Settings s = base;
        if (s.format == JPEG) s.jpegQuality = std::max(1, base.jpegQuality / (k == 0 ? 2 : 4));
        else if (s.format == GIF || s.format == PNG8) s.colors = std::max(2, base.colors / (k == 0 ? 2 : 4));
        else if (s.format == PNG24) { s.format = PNG8; s.colors = k == 0 ? 128 : 64; }
        const int pane = m_currentPane == 1 ? 2 + k : (k == 0 ? 1 : (m_currentPane == 2 ? 3 : 2));
        m_paneSettings[pane] = s;
        m_paneDirty[pane] = true;
    }
}

void IsSaveForWebDialog::saveSettingsAs()
{
    bool ok = false;
    const QString name = QInputDialog::getText(this, QStringLiteral("Save Optimization Settings"), QStringLiteral("Name:"),
                                               QLineEdit::Normal, QStringLiteral("My Settings"), &ok).trimmed();
    if (!ok || name.isEmpty()) return;
    m_userPresets.insert(name, m_paneSettings[m_currentPane].toString());
    updatePresetLabel();
}

void IsSaveForWebDialog::deleteSettings()
{
    m_userPresets.remove(m_preset->currentText());
    updatePresetLabel();
}

void IsSaveForWebDialog::optimizeToFileSize()
{
    QDialog d(this);
    d.setWindowTitle(QStringLiteral("Optimize To File Size"));
    auto *v = new QVBoxLayout(&d);
    auto *row = new QHBoxLayout;
    row->addWidget(new QLabel(QStringLiteral("Desired File Size:"), &d));
    auto *size = new QLineEdit(QString::number(std::max<qint64>(1, m_paneResults[m_currentPane].data.size() / 2048)), &d);
    size->setValidator(new QIntValidator(1, 10000000, size));
    size->setFixedWidth(90);
    row->addWidget(size);
    row->addWidget(new QLabel(QStringLiteral("K"), &d));
    row->addStretch(1);
    v->addLayout(row);
    auto *startGroup = new QFrame(&d);
    startGroup->setObjectName(QStringLiteral("sfwGroup"));
    auto *sv = new QVBoxLayout(startGroup);
    sv->addWidget(new QLabel(QStringLiteral("Start With"), startGroup));
    auto *current = new QRadioButton(QStringLiteral("Current Settings"), startGroup);
    auto *autoSel = new QRadioButton(QStringLiteral("Auto Select GIF/JPEG"), startGroup);
    current->setChecked(true);
    sv->addWidget(current);
    sv->addWidget(autoSel);
    v->addWidget(startGroup);
    auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &d);
    connect(bb, &QDialogButtonBox::accepted, &d, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    v->addWidget(bb);
    if (d.exec() != QDialog::Accepted) return;

    const qint64 target = qint64(size->text().toLongLong()) * 1024;
    Settings s = m_paneSettings[m_currentPane];
    const QVector<Frame> frames = m_frames;
    if (autoSel->isChecked()) {
        // many colours: a photo, JPEG; few colours or transparency: GIF
        const QImage img = frames.value(0).image;
        QSet<QRgb> colours;
        bool alpha = false;
        for (int y = 0; y < img.height() && colours.size() <= 256; y += 2) {
            const QRgb *l = reinterpret_cast<const QRgb *>(img.constScanLine(y));
            for (int x = 0; x < img.width(); x += 2) { colours.insert(l[x]); alpha |= qAlpha(l[x]) < 255; }
        }
        s.format = (colours.size() > 256 && !alpha) ? JPEG : GIF;
    }
    if (s.format == PNG24 || s.format == WBMP) s.format = PNG8;
    QProgressDialog progress(QStringLiteral("Optimizing to file size..."), QStringLiteral("Cancel"), 0, 8, this);
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(200);
    const bool jpeg = s.format == JPEG;
    int lo = jpeg ? 0 : 2, hi = jpeg ? 100 : 256, best = lo;
    for (int step = 0; step < 8 && lo <= hi; ++step) {
        progress.setValue(step);
        if (progress.wasCanceled()) return;
        const int mid = (lo + hi) / 2;
        Settings t = s;
        if (jpeg) t.jpegQuality = mid; else t.colors = mid;
        const qint64 bytes = optimize(jpeg ? QVector<Frame>{frames.value(0)} : frames, t, m_source.metadata, m_loops).data.size();
        if (bytes <= target) { best = mid; lo = mid + 1; } else { hi = mid - 1; }
    }
    progress.setValue(8);
    if (jpeg) s.jpegQuality = best; else s.colors = best;
    m_paneSettings[m_currentPane] = s;
    showSettings(s);
    startOptimize(m_currentPane);
}

// ------------------------------------------------------------ save / done

QVector<Frame> IsSaveForWebDialog::currentFrames() const
{
    return m_frames;
}

Result IsSaveForWebDialog::resultFor(int pane) const
{
    if (!m_paneDirty[pane] && !m_paneResults[pane].data.isEmpty()) return m_paneResults[pane];
    const Settings &s = m_paneSettings[pane];
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const Result r = optimize(s.format == GIF ? m_frames : QVector<Frame>{m_frames.value(0)}, s, m_source.metadata, m_loops);
    QApplication::restoreOverrideCursor();
    return r;
}

void IsSaveForWebDialog::slotSave()
{
    const Settings &s = m_paneSettings[m_currentPane];
    const QString base = QFileInfo(m_source.documentName).completeBaseName().isEmpty()
        ? QStringLiteral("Untitled-1") : QFileInfo(m_source.documentName).completeBaseName();
    const QString ext = extension(s.format);
    const QString imagesOnly = QStringLiteral("Images Only (*.%1)").arg(ext);
    const QString htmlAndImages = QStringLiteral("HTML and Images (*.html)");
    QString filter = imagesOnly;
    QString path = QFileDialog::getSaveFileName(this, QStringLiteral("Save Optimized As"),
                                                QDir(m_directory.isEmpty() ? QDir::homePath() : m_directory).filePath(base + QLatin1Char('.') + ext),
                                                imagesOnly + QStringLiteral(";;") + htmlAndImages, &filter);
    if (path.isEmpty()) return;
    const Result r = resultFor(m_currentPane);
    if (r.data.isEmpty()) {
        QMessageBox::warning(this, windowTitle(), r.error.isEmpty() ? QStringLiteral("The image could not be optimized.") : r.error);
        return;
    }
    const QFileInfo fi(path);
    QString imagePath = path;
    if (filter == htmlAndImages) {
        if (fi.suffix().compare(QLatin1String("html"), Qt::CaseInsensitive) != 0) path = fi.absolutePath() + QLatin1Char('/') + fi.completeBaseName() + QStringLiteral(".html");
        QDir(fi.absolutePath()).mkpath(QStringLiteral("images"));
        imagePath = fi.absolutePath() + QStringLiteral("/images/") + fi.completeBaseName() + QLatin1Char('.') + ext;
        const QSize sz = m_frames.value(0).image.size();
        const QString html = QStringLiteral(
            "<html>\n<head>\n<title>%1</title>\n<meta http-equiv=\"Content-Type\" content=\"text/html; charset=utf-8\">\n</head>\n"
            "<body bgcolor=\"#FFFFFF\" leftmargin=\"0\" topmargin=\"0\" marginwidth=\"0\" marginheight=\"0\">\n"
            "<img src=\"images/%2\" width=\"%3\" height=\"%4\" alt=\"\">\n</body>\n</html>\n")
            .arg(fi.completeBaseName().toHtmlEscaped(), QFileInfo(imagePath).fileName().toHtmlEscaped())
            .arg(sz.width()).arg(sz.height());
        QFile hf(path);
        if (!hf.open(QIODevice::WriteOnly) || hf.write(html.toUtf8()) < 0) {
            QMessageBox::warning(this, windowTitle(), QStringLiteral("Could not write %1.").arg(path));
            return;
        }
    } else if (fi.suffix().isEmpty()) {
        imagePath += QLatin1Char('.') + ext;
    }
    QFile f(imagePath);
    if (!f.open(QIODevice::WriteOnly) || f.write(r.data) != r.data.size()) {
        QMessageBox::warning(this, windowTitle(), QStringLiteral("Could not write %1.").arg(imagePath));
        return;
    }
    f.close();
    m_savedFile = imagePath;
    m_directory = QFileInfo(path).absolutePath();
    accept();
}

void IsSaveForWebDialog::slotDone()
{
    accept();
}

void IsSaveForWebDialog::slotPreviewInBrowser()
{
    const Result r = resultFor(m_currentPane);
    if (r.data.isEmpty()) return;
    const Settings &s = m_paneSettings[m_currentPane];
    const QString dirPath = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation)).filePath(QStringLiteral("imagestudio-web-preview"));
    QDir().mkpath(dirPath);
    const QString base = QFileInfo(m_source.documentName).completeBaseName().isEmpty() ? QStringLiteral("preview")
                                                                                       : QFileInfo(m_source.documentName).completeBaseName();
    const QString imageName = base + QLatin1Char('.') + extension(s.format);
    QFile img(QDir(dirPath).filePath(imageName));
    if (!img.open(QIODevice::WriteOnly)) return;
    img.write(r.data);
    img.close();
    const QSize sz = m_frames.value(0).image.size();
    QString settingsText = formatNames().value(s.format);
    if (s.format == JPEG) settingsText += QStringLiteral(", %1 quality").arg(s.jpegQuality);
    else if (s.format == GIF || s.format == PNG8) settingsText += QStringLiteral(", %1, %2 colors, %3").arg(reductionNames().value(s.reduction)).arg(r.colorTable.size()).arg(s.dither == NoDither ? QStringLiteral("No dither") : QStringLiteral("%1% %2").arg(s.ditherAmount).arg(ditherNames().value(s.dither)));
    const QString html = QStringLiteral(
        "<html><head><title>%1</title><meta charset=\"utf-8\"></head><body style=\"background:#fff;font:12px sans-serif\">"
        "<img src=\"%2\" width=\"%3\" height=\"%4\"><p>%5<br>Dimensions: %3w x %4h<br>Size: %6<br>Settings: %7</p></body></html>")
        .arg(base.toHtmlEscaped(), imageName.toHtmlEscaped()).arg(sz.width()).arg(sz.height())
        .arg(formatNames().value(s.format), shortSize(r.data.size()), settingsText.toHtmlEscaped());
    const QString htmlPath = QDir(dirPath).filePath(base + QStringLiteral(".html"));
    QFile hf(htmlPath);
    if (!hf.open(QIODevice::WriteOnly)) return;
    hf.write(html.toUtf8());
    hf.close();
    if (m_browser.isEmpty() || !QProcess::startDetached(m_browser, {htmlPath})) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(htmlPath));
    }
}

QColor IsSaveForWebDialog::pickColor(const QColor &start, const QString &title)
{
    if (m_colorPicker) return m_colorPicker(start, title, this);
    return QColorDialog::getColor(start, this, title);
}

// ------------------------------------------------------------- keys etc.

void IsSaveForWebDialog::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Space && !e->isAutoRepeat() && !qobject_cast<QLineEdit *>(focusWidget())) {
        m_view->setSpaceHand(true);
        return;
    }
    if (!qobject_cast<QLineEdit *>(focusWidget()) && e->modifiers() == Qt::NoModifier) {
        int tool = -1;
        switch (e->key()) {
        case Qt::Key_H: tool = IsSfwView::HandTool; break;
        case Qt::Key_C: tool = IsSfwView::SliceTool; break;
        case Qt::Key_Z: tool = IsSfwView::ZoomTool; break;
        case Qt::Key_I: tool = IsSfwView::EyedropperTool; break;
        case Qt::Key_Q: m_sliceToggle->toggle(); return;
        default: break;
        }
        if (tool >= 0) {
            m_tools->button(tool)->setChecked(true);
            m_view->setTool(tool);
            return;
        }
    }
    if (e->modifiers() & Qt::ControlModifier) {
        if (e->key() == Qt::Key_Plus || e->key() == Qt::Key_Equal) { m_view->zoomStep(1); return; }
        if (e->key() == Qt::Key_Minus) { m_view->zoomStep(-1); return; }
        if (e->key() == Qt::Key_0) { m_view->fit(); return; }
        if (e->key() == Qt::Key_1) { m_view->setZoom(1.0); return; }
    }
    QDialog::keyPressEvent(e);
}

void IsSaveForWebDialog::keyReleaseEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Space && !e->isAutoRepeat()) {
        m_view->setSpaceHand(false);
        return;
    }
    QDialog::keyReleaseEvent(e);
}

void IsSaveForWebDialog::closeEvent(QCloseEvent *e)
{
    m_playTimer->stop();
    QDialog::closeEvent(e);
}

// ------------------------------------------------------------- accessors

void IsSaveForWebDialog::setColorPicker(ColorPicker picker)
{
    m_colorPicker = std::move(picker);
}

void IsSaveForWebDialog::setSettings(const Settings &settings)
{
    m_paneSettings[1] = settings;
    m_currentPane = 1;
    repopulateViews();
    showSettings(settings);
    updateAnimationControls();
    for (int i = 1; i < 4; ++i) m_paneDirty[i] = true;
    slotOptimizeNow();
}

Settings IsSaveForWebDialog::settings() const
{
    return m_paneSettings[m_currentPane];
}

void IsSaveForWebDialog::setUserPresets(const QMap<QString, QString> &presets)
{
    m_userPresets = presets;
    updatePresetLabel();
}

QMap<QString, QString> IsSaveForWebDialog::userPresets() const
{
    return m_userPresets;
}

void IsSaveForWebDialog::setLoops(int loops)
{
    m_loops = std::max(0, loops);
    m_looping->setCurrentIndex(m_loops == 0 ? LoopForever : (m_loops == 1 ? LoopOnce : LoopOther));
    if (m_loops > 1) m_looping->setItemText(LoopOther, QStringLiteral("%1 times").arg(m_loops));
    else m_looping->setItemText(LoopOther, QStringLiteral("Other..."));
}

int IsSaveForWebDialog::loops() const
{
    return m_loops;
}

void IsSaveForWebDialog::setDirectory(const QString &dir)
{
    m_directory = dir;
}

QString IsSaveForWebDialog::directory() const
{
    return m_directory;
}

void IsSaveForWebDialog::setConnectionSpeed(double kbps)
{
    if (kbps > 0) m_kbps = kbps;
    for (int i = 1; i < 4; ++i) updatePaneInfo(i);
}

void IsSaveForWebDialog::setBrowser(const QString &path)
{
    m_browser = path;
}

void IsSaveForWebDialog::setViewTab(int tab)
{
    m_tabs->setCurrentIndex(qBound(0, tab, 3));
}

int IsSaveForWebDialog::viewTab() const
{
    return m_tabs->currentIndex();
}

void IsSaveForWebDialog::setZoomPercent(double percent)
{
    if (percent <= 0) m_view->fit();
    else m_view->setZoom(percent / 100.0);
}

void IsSaveForWebDialog::selectPane(int pane)
{
    slotPaneSelected(pane);
}

bool IsSaveForWebDialog::isBusy() const
{
    for (int i = 1; i < 4; ++i) {
        if (m_watchers[i] && m_watchers[i]->isRunning()) return true;
    }
    return m_resizeWatcher && m_resizeWatcher->isRunning();
}
