/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisOptionsBarWidgets.h"

#include <QDoubleValidator>
#include <QEvent>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QSlider>
#include <QStyle>
#include <QStyleOptionToolButton>
#include <QWidgetAction>
#include <QtMath>

QToolButton *KisOptionsBar::makeButton(QWidget *parent, const QIcon &icon, const QString &toolTip, bool checkable)
{
    QToolButton *b = new QToolButton(parent);
    b->setAutoRaise(true);
    b->setIcon(icon);
    b->setIconSize(QSize(IconSize, IconSize));
    b->setFixedSize(ControlHeight + 6, ControlHeight + 6);
    b->setToolTip(toolTip);
    b->setCheckable(checkable);
    b->setFocusPolicy(Qt::NoFocus);
    return b;
}

QFrame *KisOptionsBar::makeSeparator(QWidget *parent)
{
    QFrame *f = new QFrame(parent);
    f->setFixedSize(9, ControlHeight);
    f->setFrameShape(QFrame::NoFrame);
    f->setAttribute(Qt::WA_TransparentForMouseEvents);
    // a 1px rule in the middle, drawn by the style sheet so it follows the theme
    f->setStyleSheet(QStringLiteral("QFrame { border: none; border-left: 1px solid palette(dark); margin-left: 4px; }"));
    return f;
}

KisOptionsBarField::KisOptionsBarField(const QString &label, const QString &suffix, QWidget *parent)
    : QWidget(parent)
    , m_suffix(suffix)
{
    QHBoxLayout *l = new QHBoxLayout(this);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(4);

    if (!label.isEmpty()) {
        m_label = new QLabel(label, this);
        m_label->setCursor(Qt::SizeHorCursor);
        m_label->setToolTip(QString());
        m_label->installEventFilter(this);
        l->addWidget(m_label);
    }

    QWidget *box = new QWidget(this);
    QHBoxLayout *bl = new QHBoxLayout(box);
    bl->setContentsMargins(0, 0, 0, 0);
    bl->setSpacing(0);

    m_edit = new QLineEdit(box);
    m_edit->setFixedHeight(KisOptionsBar::ControlHeight - 2);
    m_edit->setFixedWidth(46);
    m_edit->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_edit->installEventFilter(this);
    connect(m_edit, &QLineEdit::editingFinished, this, [this]() {
        QString t = m_edit->text().trimmed();
        if (!m_suffix.isEmpty() && t.endsWith(m_suffix)) t.chop(m_suffix.size());
        bool ok = false;
        const qreal v = t.trimmed().toDouble(&ok);
        if (ok) commit(v);
        else syncText();
    });
    bl->addWidget(m_edit);

    m_chevron = new QToolButton(box);
    m_chevron->setAutoRaise(true);
    m_chevron->setArrowType(Qt::DownArrow);
    m_chevron->setFixedSize(16, KisOptionsBar::ControlHeight - 2);
    m_chevron->setFocusPolicy(Qt::NoFocus);
    connect(m_chevron, &QToolButton::clicked, this, [this]() { showSlider(); });
    bl->addWidget(m_chevron);

    l->addWidget(box);
    syncText();
}

void KisOptionsBarField::setRange(qreal min, qreal max)
{
    m_min = min;
    m_max = max;
    m_value = qBound(m_min, m_value, m_max);
    syncText();
}

void KisOptionsBarField::setDecimals(int decimals)
{
    m_decimals = decimals;
    syncText();
}

void KisOptionsBarField::setValue(qreal value)
{
    m_value = qBound(m_min, value, m_max);
    syncText();
}

void KisOptionsBarField::setFieldWidth(int px)
{
    m_edit->setFixedWidth(px);
}

void KisOptionsBarField::commit(qreal value)
{
    value = qBound(m_min, value, m_max);
    const qreal step = qPow(10.0, -m_decimals);
    value = qRound64(value / step) * step;
    const bool changed = !qFuzzyCompare(1.0 + value, 1.0 + m_value);
    m_value = value;
    syncText();
    if (changed && onValueChanged) onValueChanged(m_value);
}

void KisOptionsBarField::syncText()
{
    if (!m_edit) return;
    m_edit->setText(QString::number(m_value, 'f', m_decimals) + m_suffix);
}

void KisOptionsBarField::scrubBy(int dx)
{
    // one unit per pixel for small ranges, faster for big ones, Shift for 10x
    const qreal range = m_max - m_min;
    qreal step = range > 400 ? range / 400.0 : (m_decimals > 0 ? qPow(10.0, -m_decimals) : 1.0);
    if (QGuiApplication::keyboardModifiers() & Qt::ShiftModifier) step *= 10;
    commit(m_value + dx * step);
}

bool KisOptionsBarField::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_label) {
        if (event->type() == QEvent::MouseButtonPress) {
            QMouseEvent *e = static_cast<QMouseEvent *>(event);
            if (e->button() == Qt::LeftButton) {
                m_scrubbing = true;
                m_scrubX = e->globalPosition().toPoint().x();
                return true;
            }
        } else if (event->type() == QEvent::MouseMove && m_scrubbing) {
            QMouseEvent *e = static_cast<QMouseEvent *>(event);
            const int x = e->globalPosition().toPoint().x();
            if (x != m_scrubX) {
                scrubBy(x - m_scrubX);
                m_scrubX = x;
            }
            return true;
        } else if (event->type() == QEvent::MouseButtonRelease && m_scrubbing) {
            m_scrubbing = false;
            return true;
        }
    } else if (watched == m_edit && event->type() == QEvent::KeyPress) {
        QKeyEvent *e = static_cast<QKeyEvent *>(event);
        const qreal step = (e->modifiers() & Qt::ShiftModifier) ? 10 : 1;
        if (e->key() == Qt::Key_Up) { commit(m_value + step); return true; }
        if (e->key() == Qt::Key_Down) { commit(m_value - step); return true; }
    }
    return QWidget::eventFilter(watched, event);
}

void KisOptionsBarField::showSlider()
{
    QMenu menu(this);
    QWidgetAction *wa = new QWidgetAction(&menu);
    QWidget *holder = new QWidget(&menu);
    QHBoxLayout *hl = new QHBoxLayout(holder);
    hl->setContentsMargins(10, 8, 10, 8);
    QSlider *slider = new QSlider(Qt::Horizontal, holder);
    slider->setFixedWidth(160);
    const int scale = qRound(qPow(10.0, m_decimals));
    slider->setRange(qRound(m_min * scale), qRound(m_max * scale));
    slider->setValue(qRound(m_value * scale));
    connect(slider, &QSlider::valueChanged, this, [this, scale](int v) { commit(qreal(v) / scale); });
    hl->addWidget(slider);
    wa->setDefaultWidget(holder);
    menu.addAction(wa);
    menu.exec(m_edit->mapToGlobal(QPoint(0, m_edit->height())));
}

KisOptionsBarBrushTip::KisOptionsBarBrushTip(QWidget *parent)
    : QToolButton(parent)
{
    setAutoRaise(true);
    setFocusPolicy(Qt::NoFocus);
    setFixedSize(sizeHint());
}

QSize KisOptionsBarBrushTip::sizeHint() const
{
    return QSize(KisOptionsBar::BrushTipWidth, KisOptionsBar::BrushTipHeight);
}

void KisOptionsBarBrushTip::setThumbnail(const QImage &image)
{
    m_thumbnail = image;
    update();
}

void KisOptionsBarBrushTip::setBrushSize(qreal px)
{
    m_size = px;
    update();
}

void KisOptionsBarBrushTip::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    KisOptionsBar::paintBrushTipButton(p, this, m_thumbnail, m_size);
}

void KisOptionsBar::paintBrushTipButton(QPainter &p, QToolButton *button, const QImage &thumbnail, qreal size)
{
    QStyleOptionToolButton opt;
    opt.initFrom(button);
    opt.rect = button->rect();
    if (button->isDown()) opt.state |= QStyle::State_Sunken;
    if (opt.state & (QStyle::State_MouseOver | QStyle::State_Sunken)) {
        opt.state |= QStyle::State_AutoRaise;
        button->style()->drawPrimitive(QStyle::PE_PanelButtonTool, &opt, &p, button);
    }

    // tip thumbnail, then the size under it, then a chevron on the right
    const QRect tip(4, 2, 26, 20);
    if (!thumbnail.isNull()) {
        const QImage img = thumbnail.scaled(tip.size(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
        p.drawImage(QPoint(tip.left() + (tip.width() - img.width()) / 2, tip.top() + (tip.height() - img.height()) / 2), img);
    } else {
        p.setRenderHint(QPainter::Antialiasing);
        QRadialGradient g(tip.center(), 9);
        g.setColorAt(0, button->palette().color(QPalette::Text));
        g.setColorAt(1, Qt::transparent);
        p.setBrush(g);
        p.setPen(Qt::NoPen);
        p.drawEllipse(tip.center(), 9, 9);
    }
    QFont f = button->font();
    f.setPixelSize(10);
    p.setFont(f);
    p.setPen(button->palette().color(QPalette::Text));
    p.drawText(QRect(0, button->height() - 13, 34, 12), Qt::AlignCenter, QString::number(qRound(size)));

    QStyleOption arrow;
    arrow.initFrom(button);
    arrow.rect = QRect(button->width() - 13, button->height() / 2 - 4, 9, 9);
    button->style()->drawPrimitive(QStyle::PE_IndicatorArrowDown, &arrow, &p, button);
}
