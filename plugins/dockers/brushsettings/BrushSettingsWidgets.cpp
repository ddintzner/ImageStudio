/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "BrushSettingsWidgets.h"

#include <QComboBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPolygonF>
#include <QRadialGradient>
#include <QSlider>
#include <QSpinBox>
#include <QStandardItemModel>
#include <QtMath>

#include <klocalizedstring.h>

#include <KisResourceModel.h>
#include <KisResourceTypes.h>
#include <KisBrushSettingsModel.h>
#include <kis_brush.h>

namespace M = KisBrushSettingsModel;

// ---- BrushSettingsSlider ------------------------------------------------------

BrushSettingsSlider::BrushSettingsSlider(const QString &label, int minimum, int maximum, const QString &suffix, QWidget *parent)
    : QWidget(parent)
{
    m_label = new QLabel(label, this);

    m_spinBox = new QSpinBox(this);
    m_spinBox->setRange(minimum, maximum);
    m_spinBox->setSuffix(suffix);
    m_spinBox->setAlignment(Qt::AlignRight);
    m_spinBox->setButtonSymbols(QAbstractSpinBox::NoButtons);
    m_spinBox->setKeyboardTracking(false);
    m_spinBox->setMinimumWidth(64);

    m_slider = new QSlider(Qt::Horizontal, this);
    m_slider->setRange(minimum, maximum);

    QGridLayout *layout = new QGridLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setVerticalSpacing(1);
    layout->addWidget(m_label, 0, 0);
    layout->addWidget(m_spinBox, 0, 1, Qt::AlignRight);
    layout->addWidget(m_slider, 1, 0, 1, 2);
    layout->setColumnStretch(0, 1);

    connect(m_spinBox, qOverload<int>(&QSpinBox::valueChanged), this, [this](int value) {
        if (m_blocked) return;
        m_blocked = true;
        m_slider->setValue(valueToSlider(value));
        m_blocked = false;
        Q_EMIT valueChanged(value);
    });
    connect(m_slider, &QSlider::valueChanged, this, [this](int position) {
        if (m_blocked) return;
        const int value = sliderToValue(position);
        m_blocked = true;
        m_spinBox->setValue(value);
        m_blocked = false;
        Q_EMIT valueChanged(value);
    });
}

int BrushSettingsSlider::value() const
{
    return m_spinBox->value();
}

void BrushSettingsSlider::setValue(int value)
{
    m_blocked = true;
    m_spinBox->setValue(value);
    m_slider->setValue(valueToSlider(m_spinBox->value()));
    m_blocked = false;
}

void BrushSettingsSlider::setRange(int minimum, int maximum)
{
    m_blocked = true;
    m_spinBox->setRange(minimum, maximum);
    if (m_exponential) {
        m_slider->setRange(0, 1000);
    } else {
        m_slider->setRange(minimum, maximum);
    }
    m_slider->setValue(valueToSlider(m_spinBox->value()));
    m_blocked = false;
}

void BrushSettingsSlider::setExponential(bool exponential)
{
    m_exponential = exponential;
    setRange(m_spinBox->minimum(), m_spinBox->maximum());
}

int BrushSettingsSlider::sliderToValue(int position) const
{
    if (!m_exponential) return position;
    const qreal t = position / 1000.0;
    const qreal lo = qMax(1, m_spinBox->minimum());
    const qreal hi = qMax(lo + 1, qreal(m_spinBox->maximum()));
    return qRound(lo * qPow(hi / lo, t * t * 0.5 + t * 0.5));
}

int BrushSettingsSlider::valueToSlider(int value) const
{
    if (!m_exponential) return value;
    const qreal lo = qMax(1, m_spinBox->minimum());
    const qreal hi = qMax(lo + 1, qreal(m_spinBox->maximum()));
    const qreal e = qLn(qMax(lo, qreal(value)) / lo) / qLn(hi / lo);
    // solve t^2/2 + t/2 = e
    const qreal t = (-0.5 + qSqrt(0.25 + 2.0 * e)) ;
    return qBound(0, qRound(t * 1000.0), 1000);
}

// ---- BrushSettingsControl -------------------------------------------------------

BrushSettingsControl::BrushSettingsControl(Choices choices, QWidget *parent)
    : QWidget(parent)
{
    QLabel *label = new QLabel(i18n("Control:"), this);
    m_combo = new QComboBox(this);

    m_combo->addItem(i18n("Off"), int(M::ControlOff));
    m_combo->addItem(i18n("Fade"), int(M::ControlFade));
    m_combo->addItem(i18n("Pen Pressure"), int(M::ControlPenPressure));
    m_combo->addItem(i18n("Pen Tilt"), int(M::ControlPenTilt));
    m_combo->addItem(i18n("Stylus Wheel"), int(M::ControlStylusWheel));
    if (choices != Basic) {
        m_combo->addItem(i18n("Rotation"), int(M::ControlRotation));
    }
    if (choices == Angle) {
        m_combo->addItem(i18n("Initial Direction"), int(M::ControlInitialDirection));
        m_combo->addItem(i18n("Direction"), int(M::ControlDirection));
    }

    m_steps = new QSpinBox(this);
    m_steps->setRange(1, 9999);
    m_steps->setValue(25);
    m_steps->setButtonSymbols(QAbstractSpinBox::NoButtons);
    m_steps->setAlignment(Qt::AlignRight);
    m_steps->setMinimumWidth(48);
    m_steps->setToolTip(i18n("Fade steps"));
    m_steps->setVisible(false);

    QHBoxLayout *layout = new QHBoxLayout(this);
    layout->setContentsMargins(16, 0, 0, 0);
    layout->addWidget(label);
    layout->addWidget(m_combo, 1);
    layout->addWidget(m_steps);

    connect(m_combo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this]() {
        m_steps->setVisible(control() == M::ControlFade);
        emitChanged();
    });
    connect(m_steps, qOverload<int>(&QSpinBox::valueChanged), this, [this]() { emitChanged(); });
}

int BrushSettingsControl::control() const
{
    return m_combo->currentData().toInt();
}

int BrushSettingsControl::fadeSteps() const
{
    return m_steps->value();
}

void BrushSettingsControl::setControl(int control, int fadeSteps)
{
    m_blocked = true;
    int index = m_combo->findData(control);
    if (index < 0) {
        // Initial Rotation is not offered: it follows the rotation all along
        index = control == M::ControlInitialRotation ? m_combo->findData(int(M::ControlRotation)) : 0;
    }
    m_combo->setCurrentIndex(qMax(0, index));
    m_steps->setValue(qMax(1, fadeSteps));
    m_steps->setVisible(this->control() == M::ControlFade);
    m_blocked = false;
}

void BrushSettingsControl::emitChanged()
{
    if (m_blocked) return;
    Q_EMIT controlChanged(control(), fadeSteps());
}

// ---- BrushTipAngleWidget ----------------------------------------------------------

BrushTipAngleWidget::BrushTipAngleWidget(QWidget *parent)
    : QWidget(parent)
{
    setMinimumSize(80, 80);
    setCursor(Qt::CrossCursor);
    setToolTip(i18n("Drag the arrow to set the angle, drag the dots to set the roundness"));
}

void BrushTipAngleWidget::setAngle(qreal degrees)
{
    m_angle = degrees;
    update();
}

void BrushTipAngleWidget::setRoundness(qreal percent)
{
    m_roundness = qBound(0.0, percent, 100.0);
    update();
}

QSize BrushTipAngleWidget::sizeHint() const
{
    return QSize(88, 88);
}

QPointF BrushTipAngleWidget::center() const
{
    return QPointF(width() / 2.0, height() / 2.0);
}

qreal BrushTipAngleWidget::radius() const
{
    return qMin(width(), height()) / 2.0 - 8.0;
}

QPointF BrushTipAngleWidget::handle(int side) const
{
    // the dots sit on the short axis of the tip
    const qreal a = qDegreesToRadians(m_angle + 90.0);
    const qreal r = radius() * qMax(0.02, m_roundness / 100.0) * side;
    return center() + QPointF(qCos(a) * r, -qSin(a) * r);
}

void BrushTipAngleWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);

    const QPalette pal = palette();
    const QColor line = pal.color(QPalette::WindowText);
    const QColor accent = pal.color(QPalette::Highlight);
    const QPointF c = center();
    const qreal r = radius();

    // the frame: a circle and its axes
    QColor faint = line;
    faint.setAlphaF(0.35);
    p.setPen(QPen(faint, 1));
    p.drawEllipse(c, r, r);
    p.drawLine(QPointF(c.x() - r, c.y()), QPointF(c.x() + r, c.y()));
    p.drawLine(QPointF(c.x(), c.y() - r), QPointF(c.x(), c.y() + r));

    // the tip
    p.save();
    p.translate(c);
    p.rotate(-m_angle);
    QColor fill = line;
    fill.setAlphaF(0.85);
    p.setPen(Qt::NoPen);
    p.setBrush(fill);
    p.drawEllipse(QPointF(), r * 0.92, r * 0.92 * qMax(0.02, m_roundness / 100.0));

    // the arrow along the long axis
    p.setPen(QPen(accent, 1.5));
    p.drawLine(QPointF(0, 0), QPointF(r + 4, 0));
    QPolygonF head;
    head << QPointF(r + 6, 0) << QPointF(r - 2, -4) << QPointF(r - 2, 4);
    p.setBrush(accent);
    p.drawPolygon(head);
    p.restore();

    // the roundness handles
    p.setPen(QPen(accent, 1));
    p.setBrush(pal.color(QPalette::Base));
    p.drawEllipse(handle(1), 3.5, 3.5);
    p.drawEllipse(handle(-1), 3.5, 3.5);
}

void BrushTipAngleWidget::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton) return;

    const QPointF pos = event->position();
    const bool onHandle = QLineF(pos, handle(1)).length() < 7.0 || QLineF(pos, handle(-1)).length() < 7.0;
    m_drag = onHandle ? Roundness : Angle;
    updateFromMouse(pos);
}

void BrushTipAngleWidget::mouseMoveEvent(QMouseEvent *event)
{
    if (m_drag != None) {
        updateFromMouse(event->position());
    }
}

void BrushTipAngleWidget::mouseReleaseEvent(QMouseEvent *)
{
    m_drag = None;
}

void BrushTipAngleWidget::updateFromMouse(const QPointF &pos)
{
    const QPointF d = pos - center();

    if (m_drag == Angle) {
        qreal angle = qRadiansToDegrees(qAtan2(-d.y(), d.x()));
        angle = qRound(angle);
        if (angle > 180) angle -= 360;
        if (angle != m_angle) {
            m_angle = angle;
            update();
            Q_EMIT angleChanged(m_angle);
        }
    } else if (m_drag == Roundness) {
        // distance along the short axis
        const qreal a = qDegreesToRadians(m_angle + 90.0);
        const qreal along = qAbs(d.x() * qCos(a) - d.y() * qSin(a));
        const qreal roundness = qBound(0.0, qRound(along / radius() * 100.0) * 1.0, 100.0);
        if (roundness != m_roundness) {
            m_roundness = roundness;
            update();
            Q_EMIT roundnessChanged(m_roundness);
        }
    }
}

// ---- BrushTipGrid ----------------------------------------------------------------------

namespace
{

/// a tip thumbnail as light paint on transparent, as the panel shows tips
QImage lightTip(const QImage &source, const QColor &color)
{
    QImage image = source.convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < image.height(); y++) {
        QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x = 0; x < image.width(); x++) {
            // dark, opaque pixels are paint; light or clear ones are not
            const int alpha = qAlpha(line[x]) * (255 - qGray(line[x])) / 255;
            line[x] = qRgba(color.red(), color.green(), color.blue(), alpha);
        }
    }
    return image;
}

QImage roundTipImage(int diameter, bool hard, int size)
{
    QImage image(size, size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);

    const qreal r = qBound(1.5, diameter / 2.0 * size / 64.0, size / 2.0 - 1.0);
    const QPointF c(size / 2.0, size / 2.0);
    QRadialGradient g(c, r);
    g.setColorAt(0.0, Qt::black);
    g.setColorAt(hard ? 0.95 : 0.0, Qt::black);
    g.setColorAt(1.0, hard ? Qt::black : Qt::transparent);
    p.setPen(Qt::NoPen);
    p.setBrush(g);
    p.drawEllipse(c, r, r);
    return image;
}

}

BrushTipGrid::BrushTipGrid(QWidget *parent)
    : QListView(parent)
    , m_model(new QStandardItemModel(this))
{
    setViewMode(QListView::IconMode);
    setMovement(QListView::Static);
    setResizeMode(QListView::Adjust);
    setUniformItemSizes(true);
    // tiles of the approved preview: a tip over its size in pixels
    setIconSize(QSize(22, 20));
    setGridSize(QSize(33, 33));
    setSelectionMode(QAbstractItemView::SingleSelection);
    setModel(m_model);
    setMinimumHeight(110);

    m_brushes = new KisResourceModel(ResourceType::Brushes, this);
    connect(m_brushes, &QAbstractItemModel::modelReset, this, &BrushTipGrid::reload);
    connect(m_brushes, &QAbstractItemModel::rowsInserted, this, &BrushTipGrid::reload);
    connect(m_brushes, &QAbstractItemModel::rowsRemoved, this, &BrushTipGrid::reload);
    connect(this, &QListView::clicked, this, &BrushTipGrid::slotClicked);

    reload();
}

BrushTipGrid::~BrushTipGrid()
{
}

void BrushTipGrid::reload()
{
    m_model->clear();

    const QColor tipColor = palette().color(QPalette::Text);

    // the round tips every brush set starts with
    const QList<int> hard {1, 3, 5, 9, 13, 19, 30, 45, 65, 100};
    const QList<int> soft {9, 13, 17, 21, 27, 35, 45, 65, 100, 200, 300};
    auto addRound = [this, tipColor](int diameter, bool isHard) {
        QStandardItem *item = new QStandardItem(QIcon(QPixmap::fromImage(lightTip(roundTipImage(diameter, isHard, 32), tipColor))),
                                                QString::number(diameter));
        item->setToolTip(isHard ? i18n("Hard Round %1", diameter) : i18n("Soft Round %1", diameter));
        item->setData(M::computedTip(diameter, isHard ? 100.0 : 0.0), TipRole);
        item->setEditable(false);
        m_model->appendRow(item);
    };
    Q_FOREACH (int d, hard) addRound(d, true);
    Q_FOREACH (int d, soft) addRound(d, false);

    // every brush tip in the resources
    for (int row = 0; row < m_brushes->rowCount(); row++) {
        const QModelIndex index = m_brushes->index(row, 0);
        const QString name = index.data(Qt::UserRole + KisAbstractResourceModel::Name).toString();
        const QString filename = index.data(Qt::UserRole + KisAbstractResourceModel::Filename).toString();
        const QString md5 = index.data(Qt::UserRole + KisAbstractResourceModel::MD5).toString();
        const QImage thumbnail = index.data(Qt::UserRole + KisAbstractResourceModel::Thumbnail).value<QImage>();

        // the size under the tip, as in Photoshop
        const KoResourceSP resource = m_brushes->resourceForIndex(index);
        const KisBrushSP brush = resource.dynamicCast<KisBrush>();
        const QString size = brush ? QString::number(qMax(brush->width(), brush->height())) : QString();

        QStandardItem *item = new QStandardItem(QIcon(QPixmap::fromImage(lightTip(thumbnail, tipColor))), size);
        item->setToolTip(name);
        // the size is set from the tip image when it is picked
        item->setData(M::sampledTip(M::resourceId(md5, filename), 0.0), TipRole);
        item->setEditable(false);
        m_model->appendRow(item);
    }
}

void BrushTipGrid::selectTip(const QVariantMap &tip)
{
    const QString cls = tip.value("_class").toString();
    const QString sample = tip.value("sampledData").toString();
    const int diameter = qRound(tip.value("Dmtr").toDouble());
    const qreal hardness = tip.value("Hrdn").toDouble();

    QModelIndex found;
    for (int row = 0; row < m_model->rowCount() && !found.isValid(); row++) {
        const QModelIndex index = m_model->index(row, 0);
        const QVariantMap itemTip = index.data(TipRole).toMap();
        if (itemTip.value("_class").toString() != cls) continue;

        if (cls == "sampledBrush") {
            QString md5;
            QString itemMd5;
            M::parseResourceId(sample, &md5, nullptr);
            M::parseResourceId(itemTip.value("sampledData").toString(), &itemMd5, nullptr);
            if (!md5.isEmpty() && md5 == itemMd5) found = index;
        } else if (qRound(itemTip.value("Dmtr").toDouble()) == diameter &&
                   (itemTip.value("Hrdn").toDouble() > 50.0) == (hardness > 50.0)) {
            found = index;
        }
    }

    const QSignalBlocker blocker(selectionModel());
    if (found.isValid()) {
        setCurrentIndex(found);
        scrollTo(found);
    } else {
        clearSelection();
    }
}

void BrushTipGrid::slotClicked(const QModelIndex &index)
{
    const QVariantMap tip = index.data(TipRole).toMap();
    if (!tip.isEmpty()) {
        Q_EMIT tipActivated(tip);
    }
}

// ---- BrushPanelIcons ----------------------------------------------------------------

namespace BrushPanelIcons
{

void paint(QPainter *p, Kind kind, const QRectF &rect, const QColor &color)
{
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    // drawn on a 20 unit grid
    p->translate(rect.topLeft());
    p->scale(rect.width() / 20.0, rect.height() / 20.0);
    QPen pen(color, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p->setPen(pen);
    p->setBrush(Qt::NoBrush);

    auto brushHead = [&](qreal dx, qreal dy) {
        // a handle and a filled tip, leaning right
        p->drawLine(QPointF(15.5 + dx, 3.5 + dy), QPointF(9.5 + dx, 9.7 + dy));
        QPainterPath tip;
        tip.moveTo(9.5 + dx, 9.7 + dy);
        tip.cubicTo(7.9 + dx, 9.5 + dy, 6.7 + dx, 10.7 + dy, 6.5 + dx, 12.3 + dy);
        tip.cubicTo(8.1 + dx, 12.6 + dy, 9.5 + dx, 11.5 + dy, 9.5 + dx, 9.7 + dy);
        p->setBrush(color);
        p->drawPath(tip);
        p->setBrush(Qt::NoBrush);
    };

    switch (kind) {
    case ToggleSettings:
        brushHead(0, 0);
        p->drawLine(QPointF(3, 15.5), QPointF(10, 15.5));
        p->drawLine(QPointF(13, 15.5), QPointF(17, 15.5));
        p->drawLine(QPointF(11.5, 13.8), QPointF(11.5, 17.2));
        break;
    case NewGroup: {
        QPainterPath path;
        path.moveTo(3, 6.5);
        path.lineTo(8, 6.5);
        path.lineTo(9.5, 8);
        path.lineTo(17, 8);
        path.lineTo(17, 16);
        path.lineTo(3, 16);
        path.closeSubpath();
        p->drawPath(path);
        break;
    }
    case NewItem:
        p->drawRoundedRect(QRectF(3.5, 3.5, 13, 13), 1, 1);
        p->drawLine(QPointF(10, 7), QPointF(10, 13));
        p->drawLine(QPointF(7, 10), QPointF(13, 10));
        break;
    case Gear: {
        p->drawEllipse(QPointF(10, 10), 2.6, 2.6);
        p->drawEllipse(QPointF(10, 10), 5.2, 5.2);
        for (int i = 0; i < 8; i++) {
            const qreal a = i * M_PI / 4.0;
            p->drawLine(QPointF(10 + 5.2 * qCos(a), 10 + 5.2 * qSin(a)),
                        QPointF(10 + 7.4 * qCos(a), 10 + 7.4 * qSin(a)));
        }
        break;
    }
    case Delete:
        p->drawLine(QPointF(4.5, 6), QPointF(15.5, 6));
        p->drawPolyline(QPolygonF({QPointF(8, 6), QPointF(8, 4), QPointF(12, 4), QPointF(12, 6)}));
        p->drawPolyline(QPolygonF({QPointF(6, 6), QPointF(6.8, 16), QPointF(13.2, 16), QPointF(14, 6)}));
        break;
    case Search:
        p->drawEllipse(QPointF(8.5, 8.5), 5, 5);
        p->drawLine(QPointF(12.3, 12.3), QPointF(16.5, 16.5));
        break;
    case Folder: {
        QPainterPath path;
        path.moveTo(2, 5);
        path.lineTo(8, 5);
        path.lineTo(9.6, 6.6);
        path.lineTo(18, 6.6);
        path.lineTo(18, 16);
        path.lineTo(2, 16);
        path.closeSubpath();
        p->setPen(Qt::NoPen);
        p->setBrush(color);
        p->drawPath(path);
        break;
    }
    case BrushTool:
        brushHead(0, 2);
        break;
    case EraserTool: {
        QPainterPath path;
        path.moveTo(5, 13.5);
        path.lineTo(11, 7.5);
        path.lineTo(15, 11.5);
        path.lineTo(11, 15.5);
        path.lineTo(7, 15.5);
        path.closeSubpath();
        p->drawPath(path);
        p->drawLine(QPointF(10, 16.5), QPointF(16, 16.5));
        break;
    }
    case SmudgeTool: {
        // a finger tip
        QPainterPath path;
        path.moveTo(7.5, 16);
        path.cubicTo(7.5, 12.5, 11, 11, 11, 5);
        path.cubicTo(13.5, 7.5, 16, 10.5, 14.5, 13.5);
        path.cubicTo(13, 16, 9.5, 17.5, 7.5, 16);
        p->drawPath(path);
        break;
    }
    }
    p->restore();
}

QIcon icon(Kind kind, const QColor &color, int size)
{
    QIcon result;
    Q_FOREACH (qreal scale, QList<qreal>({1.0, 1.5, 2.0})) {
        QPixmap pixmap(qRound(size * scale), qRound(size * scale));
        pixmap.fill(Qt::transparent);
        QPainter p(&pixmap);
        paint(&p, kind, QRectF(0, 0, pixmap.width(), pixmap.height()), color);
        p.end();
        pixmap.setDevicePixelRatio(scale);
        result.addPixmap(pixmap);
    }
    return result;
}

}
