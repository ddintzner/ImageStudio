/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisOptionsBarWidgets.h"
#include "KisPopupSliderField.h"

#include <QHBoxLayout>
#include <QPainter>
#include <QStyle>
#include <QStyleOptionToolButton>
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
{
    QHBoxLayout *l = new QHBoxLayout(this);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(4);

    m_field = new KisPopupSliderField(this);
    m_field->setSuffix(suffix);
    m_field->setFieldHeight(KisOptionsBar::FieldHeight);
    m_field->setFieldWidth(KisOptionsBar::FieldWidth);
    m_field->setRange(m_min, m_max, m_decimals);

    if (!label.isEmpty()) {
        m_label = new QLabel(label, this);
        l->addWidget(m_label);
        m_field->setScrubLabel(m_label);
    }
    l->addWidget(m_field);

    QObject::connect(m_field, &KisPopupSliderField::valueChanged, this, [this](qreal v) {
        if (m_settingValue) return;
        // the field repeats its value when a drag ends; report changes only
        if (qFuzzyCompare(1.0 + v, 1.0 + m_lastValue)) return;
        m_lastValue = v;
        if (onValueChanged) onValueChanged(v);
    });
}

qreal KisOptionsBarField::value() const
{
    return m_field->value();
}

void KisOptionsBarField::setRange(qreal min, qreal max)
{
    m_min = min;
    m_max = max;
    m_settingValue = true;
    m_field->setRange(m_min, m_max, m_decimals);
    m_settingValue = false;
    m_lastValue = m_field->value();
}

void KisOptionsBarField::setDecimals(int decimals)
{
    m_decimals = decimals;
    setRange(m_min, m_max);
}

void KisOptionsBarField::setValue(qreal value)
{
    m_settingValue = true;
    m_field->setValue(value);
    m_settingValue = false;
    m_lastValue = m_field->value();
}

void KisOptionsBarField::setFieldWidth(int px)
{
    m_field->setFieldWidth(px);
}

void KisOptionsBarField::setChevronVisible(bool visible)
{
    m_field->setChevronVisible(visible);
}

void KisOptionsBarField::setScrubLabel(QLabel *label)
{
    m_field->setScrubLabel(label);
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
        // keep high-DPI tips sharp: scale in device pixels
        const qreal dpr = qMax<qreal>(1.0, thumbnail.devicePixelRatio());
        QImage img = thumbnail.scaled(tip.size() * dpr, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        img.setDevicePixelRatio(dpr);
        const QSizeF logical = QSizeF(img.size()) / dpr;
        p.drawImage(QPointF(tip.left() + (tip.width() - logical.width()) / 2.0,
                            tip.top() + (tip.height() - logical.height()) / 2.0), img);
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
