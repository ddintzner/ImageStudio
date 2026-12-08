/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "IsPsValueField.h"

#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QLabel>
#include <QSlider>
#include <QtMath>

namespace {
const int kSteps = 1000;
}

IsPsValueField::IsPsValueField(const QString &label, const QString &unit,
                               double min, double max, int decimals,
                               double exponent, QWidget *parent)
    : QWidget(parent)
    , m_min(min)
    , m_max(max)
    , m_exponent(qMax(0.1, exponent))
{
    QGridLayout *g = new QGridLayout(this);
    g->setContentsMargins(0, 0, 0, 0);
    g->setHorizontalSpacing(6);
    g->setVerticalSpacing(2);

    m_label = new QLabel(label, this);
    m_label->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_spin = new QDoubleSpinBox(this);
    m_spin->setButtonSymbols(QAbstractSpinBox::NoButtons);
    m_spin->setAlignment(Qt::AlignRight);
    m_spin->setDecimals(decimals);
    m_spin->setRange(min, max);
    m_spin->setKeyboardTracking(false);
    m_spin->setFixedWidth(decimals > 0 ? 64 : 52);
    m_label->setBuddy(m_spin);
    m_unit = new QLabel(unit, this);

    m_slider = new QSlider(Qt::Horizontal, this);
    m_slider->setRange(0, kSteps);
    m_slider->setMinimumWidth(240);

    g->addWidget(m_label, 0, 0);
    g->addWidget(m_spin, 0, 1);
    g->addWidget(m_unit, 0, 2);
    g->setColumnStretch(3, 1);
    g->addWidget(m_slider, 1, 0, 1, 4);

    connect(m_spin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double v) {
        if (m_syncing) return;
        m_syncing = true;
        m_slider->setValue(toSlider(v));
        m_syncing = false;
        Q_EMIT valueChanged(v);
    });
    connect(m_slider, &QSlider::valueChanged, this, [this](int s) {
        if (m_syncing) return;
        m_syncing = true;
        m_spin->setValue(fromSlider(s));
        m_syncing = false;
        Q_EMIT valueChanged(m_spin->value());
    });
}

double IsPsValueField::value() const
{
    return m_spin->value();
}

void IsPsValueField::setValue(double v)
{
    m_syncing = true;
    m_spin->setValue(v);
    m_slider->setValue(toSlider(m_spin->value()));
    m_syncing = false;
}

void IsPsValueField::setRange(double min, double max)
{
    m_min = min;
    m_max = max;
    m_syncing = true;
    m_spin->setRange(min, max);
    m_slider->setValue(toSlider(m_spin->value()));
    m_syncing = false;
}

void IsPsValueField::setLabelWidth(int w)
{
    m_label->setMinimumWidth(w);
}

QLabel *IsPsValueField::label() const
{
    return m_label;
}

void IsPsValueField::setSliderVisible(bool visible)
{
    m_slider->setVisible(visible);
}

int IsPsValueField::toSlider(double v) const
{
    if (m_max <= m_min) return 0;
    const double t = qBound(0.0, (v - m_min) / (m_max - m_min), 1.0);
    return qRound(qPow(t, 1.0 / m_exponent) * kSteps);
}

double IsPsValueField::fromSlider(int s) const
{
    const double t = qPow(double(s) / kSteps, m_exponent);
    return m_min + t * (m_max - m_min);
}
