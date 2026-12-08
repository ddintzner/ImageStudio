/*
 * ImageStudio: generic settings widget for the Photoshop-style adjustments.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "IsAdjustmentConfigWidget.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QToolButton>
#include <QDoubleSpinBox>
#include <QtMath>
#include <QMouseEvent>
#include <QPainter>

#include <klocalizedstring.h>

#include <KoColor.h>
#include <KisGlobalResourcesInterface.h>
#include <filter/kis_filter_configuration.h>
#include <filter/kis_filter_registry.h>
#include <kis_color_button.h>
#include <kis_slider_spin_box.h>

// ------------------------------------------------------------ PS slider

static constexpr int kRowLabelH = 22;
static constexpr int kTrackH = 4;

IsPsSlider::IsPsSlider(const QString &label, double min, double max, int decimals,
                       const QString &suffix, const QVector<QColor> &track, QWidget *parent)
    : QWidget(parent)
    , m_label(label)
    , m_min(min)
    , m_max(max)
    , m_value(min)
    , m_track(track)
{
    m_box = new QDoubleSpinBox(this);
    m_box->setRange(min, max);
    m_box->setDecimals(decimals);
    m_box->setSuffix(suffix);
    m_box->setButtonSymbols(QAbstractSpinBox::NoButtons);
    m_box->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_box->setKeyboardTracking(false);
    m_box->setFixedWidth(decimals > 2 ? 70 : 54);
    connect(m_box, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double v) {
        if (qFuzzyCompare(v + 1.0, m_value + 1.0)) return;
        m_value = v;
        update();
        Q_EMIT valueChanged(v);
    });
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

QSize IsPsSlider::sizeHint() const { return QSize(240, kRowLabelH + 18); }
QSize IsPsSlider::minimumSizeHint() const { return QSize(140, kRowLabelH + 18); }

void IsPsSlider::resizeEvent(QResizeEvent *)
{
    m_box->setFixedHeight(kRowLabelH - 2);
    m_box->move(width() - m_box->width(), 0);
}

void IsPsSlider::setValue(double v)
{
    m_value = qBound(m_min, v, m_max);
    QSignalBlocker b(m_box);
    m_box->setValue(m_value);
    update();
}

void IsPsSlider::setRange(double min, double max)
{
    m_min = min;
    m_max = max;
    {
        QSignalBlocker b(m_box);
        m_box->setRange(min, max);
    }
    setValue(m_value);
}

void IsPsSlider::setTrack(const QVector<QColor> &track)
{
    m_track = track;
    update();
}

QRectF IsPsSlider::trackRect() const
{
    return QRectF(5, kRowLabelH + 3, width() - 10, kTrackH);
}

void IsPsSlider::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QPalette pal = palette();
    p.setPen(pal.color(isEnabled() ? QPalette::Active : QPalette::Disabled, QPalette::WindowText));
    p.drawText(QRect(0, 0, width() - m_box->width() - 6, kRowLabelH), Qt::AlignLeft | Qt::AlignVCenter, m_label);

    const QRectF tr = trackRect();
    if (m_track.size() >= 2) {
        QLinearGradient g(tr.topLeft(), tr.topRight());
        for (int i = 0; i < m_track.size(); ++i) g.setColorAt(qreal(i) / (m_track.size() - 1), m_track[i]);
        p.fillRect(tr, g);
    } else {
        p.fillRect(tr, pal.color(QPalette::Base).darker(120));
    }
    p.setPen(QPen(pal.color(QPalette::Window).darker(160), 1));
    p.setBrush(Qt::NoBrush);
    p.drawRect(tr);

    const qreal t = m_max > m_min ? (m_value - m_min) / (m_max - m_min) : 0.0;
    const qreal cx = tr.left() + t * tr.width();
    QPolygonF tri;
    tri << QPointF(cx, tr.bottom() + 1) << QPointF(cx + 5, tr.bottom() + 10) << QPointF(cx - 5, tr.bottom() + 10);
    p.setPen(Qt::NoPen);
    p.setBrush(pal.color(isEnabled() ? QPalette::Active : QPalette::Disabled, QPalette::WindowText));
    p.drawPolygon(tri);
}

void IsPsSlider::setFromX(qreal x)
{
    const QRectF tr = trackRect();
    const qreal t = qBound(0.0, (x - tr.left()) / tr.width(), 1.0);
    double v = m_min + t * (m_max - m_min);
    const double step = qPow(10.0, -m_box->decimals());
    v = qRound(v / step) * step;
    if (v == m_value) return;
    m_value = v;
    {
        QSignalBlocker b(m_box);
        m_box->setValue(v);
    }
    update();
    Q_EMIT valueChanged(v);
}

void IsPsSlider::mousePressEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton || e->position().y() < kRowLabelH - 2) return;
    m_dragging = true;
    setFromX(e->position().x());
}

void IsPsSlider::mouseMoveEvent(QMouseEvent *e)
{
    if (m_dragging) setFromX(e->position().x());
}

void IsPsSlider::mouseReleaseEvent(QMouseEvent *)
{
    m_dragging = false;
}

// Track colors for the sliders that have one in PS
static QVector<QColor> trackFor(const QString &key)
{
    const QColor gray(136, 136, 136), black(0, 0, 0);
    if (key == "vibrance" || key == "saturation") return {gray, QColor(214, 50, 50)};
    if (key == "reds") return {black, QColor(255, 60, 60)};
    if (key == "yellows") return {black, QColor(255, 255, 60)};
    if (key == "greens") return {black, QColor(60, 200, 60)};
    if (key == "cyans") return {black, QColor(60, 255, 255)};
    if (key == "blues") return {black, QColor(60, 60, 255)};
    if (key == "magentas") return {black, QColor(255, 60, 255)};
    return {};
}

IsAdjustmentConfigWidget::IsAdjustmentConfigWidget(QWidget *parent, const IsAdjustmentFilter *filter)
    : KisConfigWidget(parent)
    , m_filterId(filter->id())
    , m_params(filter->params())
{
    QGridLayout *grid = new QGridLayout(this);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(8);
    grid->setVerticalSpacing(10);
    grid->setColumnStretch(1, 1);
    int row = 0;

    const QStringList pages = filter->pages();
    if (!pages.isEmpty()) {
        QLabel *l = new QLabel(filter->pagesLabel(), this);
        m_pageCombo = new QComboBox(this);
        m_pageCombo->addItems(pages);
        grid->addWidget(l, row, 0);
        grid->addWidget(m_pageCombo, row, 1);
        row++;
        connect(m_pageCombo, SIGNAL(currentIndexChanged(int)), SLOT(slotPageChanged(int)));
    }

    Q_FOREACH (const IsParam &p, m_params) {
        if (p.hidden) continue; // edited by a filter's own widget
        Row r;
        r.param = p;
        switch (p.type) {
        case IsParam::Header: {
            QLabel *l = new QLabel(p.label, this);
            QFont f = l->font();
            f.setBold(true);
            l->setFont(f);
            grid->addWidget(l, row, 0, 1, 2);
            r.widgets << l;
            break;
        }
        case IsParam::Int:
        case IsParam::Double: {
            // Photoshop's row: label and value box above a thin track
            IsPsSlider *s = new IsPsSlider(p.label, p.min, p.max, p.type == IsParam::Int ? 0 : p.decimals,
                                           p.suffix, trackFor(p.key), this);
            s->setValue(p.def);
            grid->addWidget(s, row, 0, 1, 2);
            connect(s, SIGNAL(valueChanged(double)), SIGNAL(sigConfigurationItemChanged()));
            r.editor = s;
            r.widgets << s;
            break;
        }
        case IsParam::Bool: {
            QCheckBox *c = new QCheckBox(p.label, this);
            c->setChecked(p.def != 0);
            grid->addWidget(c, row, 0, 1, 2);
            connect(c, SIGNAL(toggled(bool)), SIGNAL(sigConfigurationItemChanged()));
            r.editor = c;
            r.widgets << c;
            break;
        }
        case IsParam::Combo: {
            QLabel *l = new QLabel(p.label, this);
            QComboBox *c = new QComboBox(this);
            c->addItems(p.items);
            c->setCurrentIndex(int(p.def));
            grid->addWidget(l, row, 0);
            grid->addWidget(c, row, 1);
            connect(c, SIGNAL(currentIndexChanged(int)), SIGNAL(sigConfigurationItemChanged()));
            r.editor = c;
            r.widgets << l << c;
            break;
        }
        case IsParam::Color: {
            QLabel *l = new QLabel(p.label, this);
            KisColorButton *b = new KisColorButton(this);
            KoColor kc;
            kc.fromQColor(p.defColor);
            b->setColor(kc);
            grid->addWidget(l, row, 0);
            grid->addWidget(b, row, 1, Qt::AlignLeft);
            connect(b, SIGNAL(changed(KoColor)), SIGNAL(sigConfigurationItemChanged()));
            r.editor = b;
            r.widgets << l << b;
            break;
        }
        case IsParam::File: {
            QLabel *l = new QLabel(p.label, this);
            QWidget *box = new QWidget(this);
            QHBoxLayout *h = new QHBoxLayout(box);
            h->setContentsMargins(0, 0, 0, 0);
            QLineEdit *e = new QLineEdit(box);
            e->setPlaceholderText(i18n("Load 3D LUT..."));
            QToolButton *browse = new QToolButton(box);
            browse->setText(QStringLiteral("..."));
            browse->setProperty("isFilter", p.items.value(0));
            browse->setProperty("isEdit", QVariant::fromValue<QObject *>(e));
            h->addWidget(e, 1);
            h->addWidget(browse);
            grid->addWidget(l, row, 0);
            grid->addWidget(box, row, 1);
            connect(e, SIGNAL(editingFinished()), SIGNAL(sigConfigurationItemChanged()));
            connect(browse, SIGNAL(clicked()), SLOT(slotBrowse()));
            r.editor = e;
            r.widgets << l << box;
            break;
        }
        }
        m_rows << r;
        row++;
    }
    grid->setRowStretch(row, 1);

    if (m_pageCombo) slotPageChanged(0);
}

IsAdjustmentConfigWidget::~IsAdjustmentConfigWidget()
{
}

void IsAdjustmentConfigWidget::slotPageChanged(int page)
{
    for (const Row &r : qAsConst(m_rows)) {
        const bool visible = r.param.page < 0 || r.param.page == page;
        for (QWidget *w : r.widgets) w->setVisible(visible);
    }
}

void IsAdjustmentConfigWidget::slotBrowse()
{
    QObject *btn = sender();
    if (!btn) return;
    QLineEdit *e = qobject_cast<QLineEdit *>(btn->property("isEdit").value<QObject *>());
    if (!e) return;
    const QString file = QFileDialog::getOpenFileName(this, i18n("Load 3D LUT"),
                                                      QFileInfo(e->text()).absolutePath(),
                                                      btn->property("isFilter").toString());
    if (!file.isEmpty()) {
        e->setText(file);
        Q_EMIT sigConfigurationItemChanged();
    }
}

void IsAdjustmentConfigWidget::setConfiguration(const KisPropertiesConfigurationSP config)
{
    if (!config) return;
    for (const Row &r : qAsConst(m_rows)) {
        const IsParam &p = r.param;
        if (!r.editor) continue;
        r.editor->blockSignals(true);
        switch (p.type) {
        case IsParam::Int:
            static_cast<IsPsSlider *>(r.editor)->setValue(config->getInt(p.key, int(p.def)));
            break;
        case IsParam::Double:
            static_cast<IsPsSlider *>(r.editor)->setValue(config->getDouble(p.key, p.def));
            break;
        case IsParam::Bool:
            static_cast<QCheckBox *>(r.editor)->setChecked(config->getBool(p.key, p.def != 0));
            break;
        case IsParam::Combo:
            static_cast<QComboBox *>(r.editor)->setCurrentIndex(config->getInt(p.key, int(p.def)));
            break;
        case IsParam::Color: {
            KoColor d;
            d.fromQColor(p.defColor);
            static_cast<KisColorButton *>(r.editor)->setColor(config->getColor(p.key, d));
            break;
        }
        case IsParam::File:
            static_cast<QLineEdit *>(r.editor)->setText(config->getString(p.key));
            break;
        case IsParam::Header:
            break;
        }
        r.editor->blockSignals(false);
    }
}

KisPropertiesConfigurationSP IsAdjustmentConfigWidget::configuration() const
{
    KisFilterSP filter = KisFilterRegistry::instance()->get(m_filterId);
    KisFilterConfigurationSP config = filter
        ? filter->factoryConfiguration(KisGlobalResourcesInterface::instance())
        : KisFilterConfigurationSP(new KisFilterConfiguration(m_filterId, 0, KisGlobalResourcesInterface::instance()));

    for (const Row &r : qAsConst(m_rows)) {
        const IsParam &p = r.param;
        if (!r.editor) continue;
        switch (p.type) {
        case IsParam::Int:
            config->setProperty(p.key, qRound(static_cast<IsPsSlider *>(r.editor)->value()));
            break;
        case IsParam::Double:
            config->setProperty(p.key, static_cast<IsPsSlider *>(r.editor)->value());
            break;
        case IsParam::Bool:
            config->setProperty(p.key, static_cast<QCheckBox *>(r.editor)->isChecked());
            break;
        case IsParam::Combo:
            config->setProperty(p.key, static_cast<QComboBox *>(r.editor)->currentIndex());
            break;
        case IsParam::Color: {
            QVariant v;
            v.setValue(static_cast<KisColorButton *>(r.editor)->color());
            config->setProperty(p.key, v);
            break;
        }
        case IsParam::File:
            config->setProperty(p.key, static_cast<QLineEdit *>(r.editor)->text());
            break;
        case IsParam::Header:
            break;
        }
    }
    return config;
}
