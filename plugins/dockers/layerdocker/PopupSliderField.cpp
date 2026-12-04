/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "PopupSliderField.h"

#include <QApplication>
#include <QDoubleSpinBox>
#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QScreen>
#include <QSlider>
#include <QToolButton>
#include <QtMath>

#include <kis_icon_utils.h>

namespace {
// popup metrics, in logical pixels, from the classic editor at 100% scale
constexpr int POPUP_WIDTH = 124;
constexpr int POPUP_HEIGHT = 24;
constexpr int ARROW_WIDTH = 16;
constexpr int EDIT_WIDTH = 40;
// one pixel of label drag changes the value by this many units
constexpr qreal SCRUB_STEP = 1.0;
}

PopupSliderField::PopupSliderField(QWidget *parent)
    : QWidget(parent)
{
    m_edit = new QDoubleSpinBox(this);
    m_edit->setButtonSymbols(QAbstractSpinBox::NoButtons);
    m_edit->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_edit->setDecimals(0);
    m_edit->setRange(0, 100);
    m_edit->setSuffix(QStringLiteral("%"));
    m_edit->setKeyboardTracking(false);
    m_edit->setFixedWidth(EDIT_WIDTH);
    m_edit->setAccelerated(true);

    m_arrow = new QToolButton(this);
    m_arrow->setFixedWidth(ARROW_WIDTH);
    m_arrow->setFocusPolicy(Qt::NoFocus);
    m_arrow->setIconSize(QSize(12, 12));

    QHBoxLayout *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(1);
    layout->addWidget(m_edit);
    layout->addWidget(m_arrow);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);

    m_popup = new QFrame(this, Qt::Popup);
    m_popup->setFrameShape(QFrame::Box);
    m_popup->setFrameShadow(QFrame::Plain);
    m_popup->setFixedSize(POPUP_WIDTH, POPUP_HEIGHT);
    QHBoxLayout *popupLayout = new QHBoxLayout(m_popup);
    popupLayout->setContentsMargins(8, 2, 8, 2);
    m_slider = new QSlider(Qt::Horizontal, m_popup);
    m_slider->setRange(0, 100);
    popupLayout->addWidget(m_slider);

    connect(m_edit, SIGNAL(valueChanged(double)), SLOT(slotEditValueChanged(double)));
    connect(m_arrow, SIGNAL(clicked()), SLOT(showPopup()));
    connect(m_slider, SIGNAL(valueChanged(int)), SLOT(slotSliderMoved(int)));

    updateIcons();
}

PopupSliderField::~PopupSliderField()
{
}

void PopupSliderField::setRange(qreal minimum, qreal maximum, int decimals)
{
    m_edit->setDecimals(decimals);
    m_edit->setRange(minimum, maximum);
    const qreal scale = qPow(10.0, decimals);
    m_slider->setRange(qRound(minimum * scale), qRound(maximum * scale));
    syncSlider();
}

void PopupSliderField::setSuffix(const QString &suffix)
{
    m_edit->setSuffix(suffix);
}

qreal PopupSliderField::value() const
{
    return m_edit->value();
}

bool PopupSliderField::isDragging() const
{
    return m_scrubbing || m_slider->isSliderDown() || m_popup->isVisible();
}

void PopupSliderField::setScrubLabel(QLabel *label)
{
    if (m_label) {
        m_label->removeEventFilter(this);
        m_label->unsetCursor();
    }
    m_label = label;
    if (m_label) {
        m_label->installEventFilter(this);
        m_label->setCursor(Qt::SizeHorCursor);
    }
}

void PopupSliderField::setFieldHeight(int height)
{
    m_edit->setFixedHeight(height);
    m_arrow->setFixedHeight(height);
}

void PopupSliderField::setValue(qreal value)
{
    // QDoubleSpinBox emits valueChanged, which is forwarded as ours
    m_edit->setValue(value);
    syncSlider();
}

void PopupSliderField::showPopup()
{
    if (!isEnabled()) return;

    syncSlider();
    // under the field, starting at the value box, like the classic editor
    QPoint pos = mapToGlobal(QPoint(m_edit->x() - 6, height() - 1));
    if (QScreen *screen = this->screen()) {
        const QRect avail = screen->availableGeometry();
        pos.setX(qBound(avail.left(), pos.x(), avail.right() - POPUP_WIDTH));
        if (pos.y() + POPUP_HEIGHT > avail.bottom()) {
            pos.setY(mapToGlobal(QPoint(0, 0)).y() - POPUP_HEIGHT + 1);
        }
    }
    m_popup->move(pos);
    m_popup->show();
    m_slider->setFocus();
}

bool PopupSliderField::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_label && isEnabled()) {
        switch (event->type()) {
        case QEvent::MouseButtonPress: {
            QMouseEvent *e = static_cast<QMouseEvent *>(event);
            if (e->button() == Qt::LeftButton) {
                m_scrubbing = true;
                m_scrubStartX = e->globalPosition().toPoint().x();
                m_scrubStartValue = value();
                return true;
            }
            break;
        }
        case QEvent::MouseMove: {
            if (m_scrubbing) {
                QMouseEvent *e = static_cast<QMouseEvent *>(event);
                const int dx = e->globalPosition().toPoint().x() - m_scrubStartX;
                setValue(qBound(m_edit->minimum(), m_scrubStartValue + dx * SCRUB_STEP, m_edit->maximum()));
                return true;
            }
            break;
        }
        case QEvent::MouseButtonRelease: {
            if (m_scrubbing) {
                m_scrubbing = false;
                // let listeners that skip updates while dragging catch up
                Q_EMIT valueChanged(value());
                return true;
            }
            break;
        }
        default:
            break;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void PopupSliderField::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange) {
        updateIcons();
    }
    if (event->type() == QEvent::EnabledChange && m_label) {
        m_label->setEnabled(isEnabled());
    }
    QWidget::changeEvent(event);
}

void PopupSliderField::slotEditValueChanged(double value)
{
    syncSlider();
    Q_EMIT valueChanged(value);
}

void PopupSliderField::slotSliderMoved(int sliderValue)
{
    const qreal scale = qPow(10.0, m_edit->decimals());
    const qreal newValue = sliderValue / scale;
    if (!qFuzzyCompare(newValue + 1.0, m_edit->value() + 1.0)) {
        m_edit->setValue(newValue);
    }
}

void PopupSliderField::syncSlider()
{
    const qreal scale = qPow(10.0, m_edit->decimals());
    const QSignalBlocker blocker(m_slider);
    m_slider->setValue(qRound(m_edit->value() * scale));
}

void PopupSliderField::updateIcons()
{
    m_arrow->setIcon(KisIconUtils::loadIcon("field_slider_popup"));
}
