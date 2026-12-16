/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisPopupSliderField.h"

#include <QApplication>
#include <QDoubleSpinBox>
#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QSlider>
#include <QStyle>
#include <QStyleOptionComboBox>
#include <QToolButton>
#include <QtMath>
#include <QApplication>
#include <IsPopupStyle.h>

#include <kis_icon_utils.h>

namespace {
// metrics in logical pixels, from the classic editor at 100% scale; the UI
// spec's "Pop-up slider fields" table records the same numbers
constexpr int POPUP_WIDTH = 124;
constexpr int POPUP_HEIGHT = 24;
constexpr int POPUP_MARGIN_X = 8;
constexpr int ARROW_WIDTH = 16;
constexpr int ARROW_ICON = 12;
constexpr int EDIT_WIDTH = 44;
constexpr int GAP = 1;
// the popup starts this far left of the value box
constexpr int POPUP_OFFSET_X = 6;
// a press on the chevron that moves further than this is a drag
constexpr int DRAG_THRESHOLD = 2;
// slider: half the handle's width, track thickness
constexpr int HANDLE_HALF = 5;
constexpr qreal TRACK = 2.5;

/**
 * The popup's slider, drawn as in the classic editor: a thin track and a
 * light, pointed handle. It works out values from its own geometry so a
 * press on the chevron can drive it before the slider sees the mouse.
 */
class PopupSlider : public QSlider
{
public:
    explicit PopupSlider(QWidget *parent)
        : QSlider(Qt::Horizontal, parent)
    {
        setFixedHeight(16);
        setFocusPolicy(Qt::StrongFocus);
    }

    int valueAt(int x) const
    {
        const int span = qMax(1, width() - 2 * HANDLE_HALF);
        return QStyle::sliderValueFromPosition(minimum(), maximum(), qBound(0, x - HANDLE_HALF, span), span);
    }

protected:
    void mousePressEvent(QMouseEvent *e) override
    {
        if (e->button() != Qt::LeftButton) return QSlider::mousePressEvent(e);
        setSliderDown(true);
        setValue(valueAt(e->position().toPoint().x()));
    }
    void mouseMoveEvent(QMouseEvent *e) override
    {
        if (isSliderDown()) setValue(valueAt(e->position().toPoint().x()));
    }
    void mouseReleaseEvent(QMouseEvent *e) override
    {
        if (isSliderDown()) {
            setValue(valueAt(e->position().toPoint().x()));
            setSliderDown(false);
        }
    }
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const int span = qMax(1, width() - 2 * HANDLE_HALF);
        const qreal cy = height() / 2.0;
        p.setPen(Qt::NoPen);
        p.setBrush(palette().color(QPalette::Disabled, QPalette::WindowText));
        p.drawRoundedRect(QRectF(HANDLE_HALF, cy - TRACK / 2, span, TRACK), 1, 1);

        const qreal hx = HANDLE_HALF + QStyle::sliderPositionFromValue(minimum(), maximum(), value(), span);
        QPainterPath handle;
        handle.moveTo(hx, cy - 6);
        handle.lineTo(hx + HANDLE_HALF, cy - 1);
        handle.lineTo(hx + HANDLE_HALF, cy + 5);
        handle.lineTo(hx - HANDLE_HALF, cy + 5);
        handle.lineTo(hx - HANDLE_HALF, cy - 1);
        handle.closeSubpath();
        p.setBrush(isEnabled() ? QColor(235, 235, 235) : QColor(150, 150, 150));
        p.setPen(QPen(palette().color(QPalette::Shadow), 1));
        p.drawPath(handle);
    }
};
}

KisPopupSliderField::KisPopupSliderField(QWidget *parent)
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
    m_edit->installEventFilter(this);

    m_arrow = new QToolButton(this);
    m_arrow->setFixedWidth(ARROW_WIDTH);
    m_arrow->setFocusPolicy(Qt::NoFocus);
    m_arrow->setIconSize(QSize(ARROW_ICON, ARROW_ICON));
    m_arrow->installEventFilter(this);

    // ImageStudio: the value and its chevron are one box with a divider,
    // as in the classic editor; this widget paints the box (paintEvent)
    // and the parts inside it are flat
    m_edit->setFrame(false);
    // a little room before the value, as in the classic editor
    if (QLineEdit *line = m_edit->findChild<QLineEdit *>()) {
        line->setTextMargins(4, 0, 0, 0);
    }
    m_arrow->setAutoRaise(true);

    QHBoxLayout *layout = new QHBoxLayout(this);
    layout->setContentsMargins(1, 1, 1, 1);
    layout->setSpacing(GAP);
    layout->addWidget(m_edit);
    layout->addWidget(m_arrow);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);

    m_popup = new QFrame(this, Qt::Popup);
    m_popup->setFrameShape(QFrame::Box);
    m_popup->setFrameShadow(QFrame::Plain);
    // a plain box in the panel color with a dark one-pixel border
    m_popup->setObjectName(QStringLiteral("KisPopupSliderFieldPopup"));
    m_popup->setStyleSheet(QStringLiteral("#KisPopupSliderFieldPopup { background: palette(window); border: 1px solid palette(shadow); }"));
    m_popup->setFixedSize(POPUP_WIDTH, POPUP_HEIGHT);
    m_popup->installEventFilter(this);
    QHBoxLayout *popupLayout = new QHBoxLayout(m_popup);
    popupLayout->setContentsMargins(POPUP_MARGIN_X, 2, POPUP_MARGIN_X, 2);
    m_slider = new PopupSlider(m_popup);
    m_slider->setRange(0, 100);
    m_slider->installEventFilter(this);
    popupLayout->addWidget(m_slider);

    connect(m_edit, SIGNAL(valueChanged(double)), SLOT(slotEditValueChanged(double)));
    connect(m_slider, SIGNAL(valueChanged(int)), SLOT(slotSliderMoved(int)));

    updateIcons();
}

KisPopupSliderField::~KisPopupSliderField()
{
}

void KisPopupSliderField::setRange(qreal minimum, qreal maximum, int decimals)
{
    m_edit->setDecimals(decimals);
    m_edit->setRange(minimum, maximum);
    const qreal scale = qPow(10.0, decimals);
    m_slider->setRange(qRound(minimum * scale), qRound(maximum * scale));
    syncSlider();
}

void KisPopupSliderField::setSuffix(const QString &suffix)
{
    m_edit->setSuffix(suffix);
}

qreal KisPopupSliderField::value() const
{
    return m_edit->value();
}

qreal KisPopupSliderField::minimum() const
{
    return m_edit->minimum();
}

qreal KisPopupSliderField::maximum() const
{
    return m_edit->maximum();
}

bool KisPopupSliderField::isDragging() const
{
    return m_scrubbing || m_pressOpened || m_slider->isSliderDown() || m_popup->isVisible();
}

void KisPopupSliderField::setScrubLabel(QLabel *label)
{
    if (m_label) {
        m_label->removeEventFilter(this);
        m_label->unsetCursor();
    }
    m_label = label;
    if (m_label) {
        m_label->installEventFilter(this);
        m_label->setCursor(Qt::SizeHorCursor);
        m_label->setEnabled(isEnabled());
    }
}

void KisPopupSliderField::setFieldHeight(int height)
{
    // the box's one-pixel border is outside the value and the chevron
    m_edit->setFixedHeight(qMax(1, height - 2));
    m_arrow->setFixedHeight(qMax(1, height - 2));
}

void KisPopupSliderField::setFieldWidth(int width)
{
    m_edit->setFixedWidth(width);
}

void KisPopupSliderField::setChevronVisible(bool visible)
{
    m_arrow->setVisible(visible);
    if (!visible) hidePopup();
}

bool KisPopupSliderField::isChevronVisible() const
{
    return !m_arrow->isHidden();
}

QWidget *KisPopupSliderField::popup() const
{
    return m_popup;
}

void KisPopupSliderField::setValue(qreal value)
{
    // QDoubleSpinBox emits valueChanged, which is forwarded as ours
    m_edit->setValue(value);
    syncSlider();
}

void KisPopupSliderField::showPopup()
{
    if (!isEnabled() || !isChevronVisible()) return;

    m_valueAtOpen = value();
    syncSlider();
    // under the field, starting just left of the value box
    QPoint pos = mapToGlobal(QPoint(m_edit->x() - POPUP_OFFSET_X, height() - 1));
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

void KisPopupSliderField::hidePopup()
{
    const bool wasOpen = m_popup->isVisible();
    m_pressOpened = false;
    m_pressMoved = false;
    m_popup->hide();
    if (wasOpen) {
        // let listeners that skip updates while dragging catch up
        Q_EMIT valueChanged(value());
    }
}

void KisPopupSliderField::stepBy(qreal units)
{
    const qreal unit = qPow(10.0, -m_edit->decimals());
    setValue(qBound(minimum(), value() + units * qMax<qreal>(unit, 1.0), maximum()));
}

void KisPopupSliderField::setSliderFromGlobalX(int globalX)
{
    PopupSlider *slider = static_cast<PopupSlider *>(m_slider);
    slider->setValue(slider->valueAt(slider->mapFromGlobal(QPoint(globalX, 0)).x()));
}

bool KisPopupSliderField::eventFilter(QObject *watched, QEvent *event)
{
    // ---- the caption scrubs the value ------------------------------------
    if (watched == m_label && isEnabled()) {
        switch (event->type()) {
        case QEvent::MouseButtonPress: {
            QMouseEvent *e = static_cast<QMouseEvent *>(event);
            if (e->button() == Qt::LeftButton) {
                m_scrubbing = true;
                m_scrubLastX = e->globalPosition().toPoint().x();
                return true;
            }
            break;
        }
        case QEvent::MouseMove: {
            if (m_scrubbing) {
                QMouseEvent *e = static_cast<QMouseEvent *>(event);
                const int x = e->globalPosition().toPoint().x();
                const int dx = x - m_scrubLastX;
                if (dx != 0) {
                    // one unit per pixel, faster for big ranges, Shift for 10x
                    const qreal range = maximum() - minimum();
                    qreal step = range > 400 ? range / 400.0 : qPow(10.0, -m_edit->decimals());
                    if (e->modifiers() & Qt::ShiftModifier) step *= 10;
                    setValue(qBound(minimum(), value() + dx * step, maximum()));
                    m_scrubLastX = x;
                }
                return true;
            }
            break;
        }
        case QEvent::MouseButtonRelease: {
            if (m_scrubbing) {
                m_scrubbing = false;
                Q_EMIT valueChanged(value());
                return true;
            }
            break;
        }
        default:
            break;
        }
    }

    // ---- the chevron: click opens, press-and-drag moves the slider --------
    if (watched == m_arrow && isEnabled()) {
        if (event->type() == QEvent::MouseButtonPress) {
            QMouseEvent *e = static_cast<QMouseEvent *>(event);
            if (e->button() == Qt::LeftButton) {
                if (m_popup->isVisible()) {
                    hidePopup();
                } else {
                    m_pressOpened = true;
                    m_pressMoved = false;
                    m_pressX = e->globalPosition().toPoint().x();
                    showPopup();
                }
                return true;
            }
        }
    }

    // while the mouse button that opened the popup is still down, Qt sends
    // the moves to the popup (or to the chevron on some platforms)
    if ((watched == m_popup || watched == m_slider || watched == m_arrow) && m_pressOpened) {
        if (event->type() == QEvent::MouseMove) {
            QMouseEvent *e = static_cast<QMouseEvent *>(event);
            if (e->buttons() & Qt::LeftButton) {
                const int x = e->globalPosition().toPoint().x();
                if (qAbs(x - m_pressX) > DRAG_THRESHOLD) m_pressMoved = true;
                if (m_pressMoved) setSliderFromGlobalX(x);
                return true;
            }
        } else if (event->type() == QEvent::MouseButtonRelease) {
            const bool moved = m_pressMoved;
            m_pressOpened = false;
            m_pressMoved = false;
            if (moved) hidePopup();
            // a plain click leaves the slider open
            return true;
        }
    }

    // ---- keys while the popup is open ------------------------------------
    if ((watched == m_popup || watched == m_slider) && event->type() == QEvent::KeyPress) {
        QKeyEvent *e = static_cast<QKeyEvent *>(event);
        const qreal step = (e->modifiers() & Qt::ShiftModifier) ? 10 : 1;
        switch (e->key()) {
        case Qt::Key_Up:
        case Qt::Key_Right:
            stepBy(step);
            return true;
        case Qt::Key_Down:
        case Qt::Key_Left:
            stepBy(-step);
            return true;
        case Qt::Key_Return:
        case Qt::Key_Enter:
            hidePopup();
            return true;
        case Qt::Key_Escape:
            setValue(m_valueAtOpen);
            hidePopup();
            return true;
        default:
            break;
        }
    }

    // ---- keys in the value box -------------------------------------------
    if (watched == m_edit && event->type() == QEvent::KeyPress) {
        QKeyEvent *e = static_cast<QKeyEvent *>(event);
        const qreal step = (e->modifiers() & Qt::ShiftModifier) ? 10 : 1;
        if (e->key() == Qt::Key_Up) { stepBy(step); return true; }
        if (e->key() == Qt::Key_Down) { stepBy(-step); return true; }
    }

    return QWidget::eventFilter(watched, event);
}

QColor KisPopupSliderField::fieldFillColor(const QPalette &palette)
{
    // classic editor: about 83% of the panel's brightness
    return palette.color(QPalette::Window).darker(125);
}

void KisPopupSliderField::paintFieldFrame(QPainter *painter, const QRect &rect, const QPalette &palette, int dividerX)
{
    const QColor window = palette.color(QPalette::Window);
    const QColor light = window.lighter(123);
    const QColor dark = window.lighter(113);

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, false);
    painter->fillRect(rect, fieldFillColor(palette));
    // cosmetic pens: one device pixel at any display scale
    const QRect r = rect.adjusted(0, 0, -1, -1);
    painter->setPen(QPen(light, 0));
    painter->drawLine(r.topLeft(), r.topRight());
    painter->drawLine(r.topLeft(), r.bottomLeft());
    painter->setPen(QPen(dark, 0));
    painter->drawLine(r.bottomLeft(), r.bottomRight());
    painter->drawLine(r.topRight(), r.bottomRight());
    if (dividerX >= 0) {
        painter->setPen(QPen(light, 0));
        painter->drawLine(QPoint(dividerX, r.top() + 1), QPoint(dividerX, r.bottom() - 1));
    }
    painter->restore();
}

void KisPopupSliderField::paintChevron(QPainter *painter, const QPoint &center, const QColor &color)
{
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(QPen(color, 1.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter->setBrush(Qt::NoBrush);
    const QPointF c(center.x() + 0.5, center.y() + 0.5);
    const QPointF pts[3] = {c + QPointF(-3, -1.5), c + QPointF(0, 1.5), c + QPointF(3, -1.5)};
    painter->drawPolyline(pts, 3);
    painter->restore();
}

void KisPopupSliderField::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const QRect box = m_edit->geometry().united(m_arrow->isVisible() ? m_arrow->geometry() : m_edit->geometry())
                          .adjusted(-1, -1, 1, 1);
    const int divider = m_arrow->isVisible() ? m_arrow->geometry().left() - 1 : -1;
    paintFieldFrame(&p, box, palette(), divider);
}

void KisPopupSliderField::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange) {
        updateIcons();
    }
    if (event->type() == QEvent::EnabledChange) {
        if (m_label) m_label->setEnabled(isEnabled());
        if (!isEnabled()) hidePopup();
    }
    QWidget::changeEvent(event);
}

void KisPopupSliderField::slotEditValueChanged(double value)
{
    syncSlider();
    Q_EMIT valueChanged(value);
}

void KisPopupSliderField::slotSliderMoved(int sliderValue)
{
    const qreal scale = qPow(10.0, m_edit->decimals());
    const qreal newValue = sliderValue / scale;
    if (!qFuzzyCompare(newValue + 1.0, m_edit->value() + 1.0)) {
        m_edit->setValue(newValue);
    }
}

void KisPopupSliderField::syncSlider()
{
    const qreal scale = qPow(10.0, m_edit->decimals());
    const QSignalBlocker blocker(m_slider);
    m_slider->setValue(qRound(m_edit->value() * scale));
}

void KisPopupSliderField::updateIcons()
{
    {
        QPalette pal = m_edit->palette();
        const QColor fill = fieldFillColor(palette());
        pal.setColor(QPalette::Base, fill);
        pal.setColor(QPalette::Button, fill);
        m_edit->setPalette(pal);
        m_arrow->setPalette(pal);
    }
    m_arrow->setIcon(KisIconUtils::loadIcon("field_slider_popup"));
}


// ---------------------------------------------------------------------------

KisPanelComboStyle::KisPanelComboStyle(QObject *parent)
    // on top of the app style (a bare QProxyStyle() would wrap the native
    // Windows style), so the drop-down list is the light list like the
    // rest of the app
    : QProxyStyle(IsPopupStyle::createWrapped(QApplication::style()->objectName()))
{
    setParent(parent);
}

void KisPanelComboStyle::drawComplexControl(ComplexControl control, const QStyleOptionComplex *option,
                                            QPainter *painter, const QWidget *widget) const
{
    const QStyleOptionComboBox *combo = qstyleoption_cast<const QStyleOptionComboBox *>(option);
    if (control != CC_ComboBox || !combo || combo->editable) {
        QProxyStyle::drawComplexControl(control, option, painter, widget);
        return;
    }
    KisPopupSliderField::paintFieldFrame(painter, combo->rect, combo->palette);
    const QRect arrow = subControlRect(CC_ComboBox, combo, SC_ComboBoxArrow, widget);
    const bool enabled = combo->state & State_Enabled;
    const QColor chevron = combo->palette.color(enabled ? QPalette::Active : QPalette::Disabled, QPalette::ButtonText);
    KisPopupSliderField::paintChevron(painter, arrow.center(), chevron);
}

QRect KisPanelComboStyle::subControlRect(ComplexControl control, const QStyleOptionComplex *option,
                                         SubControl subControl, const QWidget *widget) const
{
    if (control == CC_ComboBox) {
        const QRect r = option->rect;
        const int arrowWidth = 16;
        if (subControl == SC_ComboBoxArrow) {
            return QRect(r.right() - arrowWidth + 1, r.top(), arrowWidth, r.height());
        }
        if (subControl == SC_ComboBoxEditField) {
            return QRect(r.left() + 6, r.top() + 1, r.width() - arrowWidth - 7, r.height() - 2);
        }
        if (subControl == SC_ComboBoxFrame) {
            return r;
        }
    }
    return QProxyStyle::subControlRect(control, option, subControl, widget);
}
