/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "IsFilterPreviewBox.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QTabletEvent>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QtMath>

#include <klocalizedstring.h>

#include <KoColorSpace.h>
#include <filter/kis_filter_category_ids.h>
#include <filter/kis_filter_configuration.h>
#include <kis_image.h>
#include <kis_node.h>
#include <kis_paint_device.h>
#include <kis_selection.h>

#include "KisViewManager.h"
#include "canvas/kis_canvas2.h"
#include "canvas/kis_coordinates_converter.h"
#include "canvas/kis_display_color_converter.h"

namespace {
// PS's preview box zoom steps
const qreal kZooms[] = {0.0625, 0.125, 0.25, 0.3333, 0.5, 0.6667, 1.0,
                        2.0, 3.0, 4.0, 6.0, 8.0, 12.0, 16.0};
const int kZoomCount = int(sizeof(kZooms) / sizeof(kZooms[0]));
const int kZoom100 = 6;
const int kBoxSize = 220;   // logical px, square

QImage readImage(KisViewManager *view, KisPaintDeviceSP dev, const QRect &rc)
{
    if (rc.isEmpty()) return QImage();
    const KoColorSpace *cs = dev->colorSpace();
    QByteArray buf;
    buf.resize(int(cs->pixelSize()) * rc.width() * rc.height());
    dev->readBytes(reinterpret_cast<quint8 *>(buf.data()), rc);
    if (view && view->canvasBase()) {
        return view->canvasBase()->displayColorConverter()->toQImage(
            cs, reinterpret_cast<const quint8 *>(buf.constData()), rc.size());
    }
    return dev->convertToQImage(nullptr, rc.x(), rc.y(), rc.width(), rc.height());
}
}

class IsFilterPreviewBox::View : public QWidget
{
public:
    explicit View(IsFilterPreviewBox *owner)
        : QWidget(owner), q(owner)
    {
        setFixedSize(kBoxSize, kBoxSize);
        setCursor(Qt::OpenHandCursor);
        setToolTip(i18n("Drag to see another part of the image. Hold the mouse down to see the original."));
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(rect(), palette().color(QPalette::Base));
        const QImage &img = q->m_showOriginal ? q->m_original : q->m_filtered;
        if (!img.isNull()) {
            // transparent areas over the usual checkerboard
            const int s = 8;
            for (int y = 0; y < height(); y += s)
                for (int x = 0; x < width(); x += s)
                    p.fillRect(x, y, s, s, ((x / s + y / s) % 2) ? QColor(204, 204, 204) : Qt::white);
            p.drawImage(rect(), img);
        }
        p.setPen(palette().color(QPalette::Mid));
        p.drawRect(rect().adjusted(0, 0, -1, -1));
    }

    void mousePressEvent(QMouseEvent *e) override
    {
        if (e->button() != Qt::LeftButton) return;
        m_last = e->position();
        setCursor(Qt::ClosedHandCursor);
        q->m_showOriginal = true;
        update();
    }

    void mouseMoveEvent(QMouseEvent *e) override
    {
        if (!(e->buttons() & Qt::LeftButton)) return;
        const QPointF d = e->position() - m_last;
        m_last = e->position();
        const qreal z = kZooms[q->m_zoomIndex] / devicePixelRatioF();
        q->m_center -= d / z;
        // while dragging only the original is redrawn (cheap), like PS
        const QRect rc = q->sourceRect();
        q->m_original = readImage(q->m_view, q->m_source, rc);
        update();
    }

    void mouseReleaseEvent(QMouseEvent *e) override
    {
        if (e->button() != Qt::LeftButton) return;
        setCursor(Qt::OpenHandCursor);
        q->m_showOriginal = false;
        q->schedule();
        update();
    }

private:
    IsFilterPreviewBox *q;
    QPointF m_last;
};

IsFilterPreviewBox::IsFilterPreviewBox(KisViewManager *view, KisNodeSP node, QWidget *parent)
    : QWidget(parent)
    , m_view(view)
    , m_zoomIndex(kZoom100)
{
    if (node && node->paintDevice()) {
        // a snapshot: the on-canvas preview writes into the layer itself
        m_source = new KisPaintDevice(*node->paintDevice());
    }

    QRect start;
    if (view && view->selection()) start = view->selection()->selectedExactRect();
    if (start.isEmpty() && m_source) start = m_source->exactBounds();
    if (node && node->image()) {
        const QRect img = node->image()->bounds();
        start = start.isEmpty() ? img : (start & img);
        if (start.isEmpty()) start = img;
    }
    m_center = QRectF(start).center();

    QVBoxLayout *l = new QVBoxLayout(this);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(4);
    m_box = new View(this);
    l->addWidget(m_box, 0, Qt::AlignHCenter);

    QHBoxLayout *zoom = new QHBoxLayout();
    zoom->setSpacing(10);
    m_minus = new QToolButton(this);
    m_minus->setText(QStringLiteral("−"));
    m_minus->setToolTip(i18n("Zoom out"));
    m_plus = new QToolButton(this);
    m_plus->setText(QStringLiteral("+"));
    m_plus->setToolTip(i18n("Zoom in"));
    for (QToolButton *b : {m_minus, m_plus}) {
        b->setAutoRaise(true);
        b->setFixedSize(22, 20);
    }
    m_zoomLabel = new QLabel(this);
    m_zoomLabel->setAlignment(Qt::AlignCenter);
    m_zoomLabel->setMinimumWidth(48);
    zoom->addStretch(1);
    zoom->addWidget(m_minus);
    zoom->addWidget(m_zoomLabel);
    zoom->addWidget(m_plus);
    zoom->addStretch(1);
    l->addLayout(zoom);

    connect(m_minus, &QToolButton::clicked, this, [this]() { zoomBy(-1); });
    connect(m_plus, &QToolButton::clicked, this, [this]() { zoomBy(+1); });

    m_timer = new QTimer(this);
    m_timer->setSingleShot(true);
    m_timer->setInterval(120);
    connect(m_timer, &QTimer::timeout, this, &IsFilterPreviewBox::render);

    // a click on the document centres the box there (PS)
    if (view && view->canvasBase() && view->canvasBase()->canvasWidget()) {
        m_canvasWidget = view->canvasBase()->canvasWidget();
        m_canvasWidget->installEventFilter(this);
    }
    updateZoomLabel();
}

IsFilterPreviewBox::~IsFilterPreviewBox()
{
    if (m_canvasWidget) m_canvasWidget->removeEventFilter(this);
}

bool IsFilterPreviewBox::wantsPreviewBox(KisFilterSP filter)
{
    if (!filter) return false;
    // PS shows no preview box on these (Preview checkbox only, or their own view)
    static const QStringList noBox = {"is_offset", "halftone", "lens blur", "phongbumpmap", "is_radial_blur",
                                       "is_tiles", "is_deinterlace", "is_hsb_hsl", "is_lens_flare", "is_lighting_effects",
                                       "is_field_blur", "is_iris_blur", "is_tilt_shift", "is_path_blur", "is_spin_blur"};
    if (noBox.contains(filter->id())) return false;
    const QString cat = filter->menuCategory().id();
    return cat != FiltersCategoryAdjustId.id() && cat != FiltersCategoryColorId.id();
}

void IsFilterPreviewBox::setFilter(KisFilterSP filter, KisFilterConfigurationSP config)
{
    m_filter = filter;
    m_config = config;
    schedule();
}

void IsFilterPreviewBox::setConfiguration(KisFilterConfigurationSP config)
{
    m_config = config;
    schedule();
}

void IsFilterPreviewBox::schedule()
{
    m_timer->start();
}

QRect IsFilterPreviewBox::sourceRect() const
{
    const qreal dpr = m_box->devicePixelRatioF();
    const qreal z = kZooms[m_zoomIndex];
    const QSizeF sz(kBoxSize * dpr / z, kBoxSize * dpr / z);
    const QPointF tl = m_center - QPointF(sz.width() / 2, sz.height() / 2);
    return QRect(qFloor(tl.x()), qFloor(tl.y()), qCeil(sz.width()), qCeil(sz.height()));
}

void IsFilterPreviewBox::zoomBy(int step)
{
    m_zoomIndex = qBound(0, m_zoomIndex + step, kZoomCount - 1);
    updateZoomLabel();
    render();
}

void IsFilterPreviewBox::updateZoomLabel()
{
    const qreal pct = kZooms[m_zoomIndex] * 100.0;
    m_zoomLabel->setText(pct < 10 ? QString::number(pct, 'f', 2) + QLatin1Char('%')
                                  : QString::number(qRound(pct)) + QLatin1Char('%'));
    m_minus->setEnabled(m_zoomIndex > 0);
    m_plus->setEnabled(m_zoomIndex < kZoomCount - 1);
}

void IsFilterPreviewBox::render()
{
    if (!m_source) {
        m_original = m_filtered = QImage();
        m_box->update();
        return;
    }
    const QRect rc = sourceRect();
    m_original = readImage(m_view, m_source, rc);

    if (m_filter && m_config) {
        KisPaintDeviceSP dst = new KisPaintDevice(*m_source);
        KisFilterConfigurationSP cfg = m_config->hasLocalResourcesSnapshot()
            ? m_config : m_config->cloneWithResourcesSnapshot();
        m_filter->process(m_source, dst, KisSelectionSP(), rc, cfg);
        m_filtered = readImage(m_view, dst, rc);
    } else {
        m_filtered = m_original;
    }

    // upscaled pixels stay crisp, downscaled ones are smoothed
    const QSize target = QSize(kBoxSize, kBoxSize) * m_box->devicePixelRatioF();
    const Qt::TransformationMode mode =
        kZooms[m_zoomIndex] > 1.0 ? Qt::FastTransformation : Qt::SmoothTransformation;
    for (QImage *img : {&m_original, &m_filtered}) {
        if (!img->isNull() && img->size() != target) {
            *img = img->scaled(target, Qt::IgnoreAspectRatio, mode);
        }
        img->setDevicePixelRatio(m_box->devicePixelRatioF());
    }
    m_box->update();
}

bool IsFilterPreviewBox::eventFilter(QObject *o, QEvent *e)
{
    if (o == m_canvasWidget && isVisible() && m_view && m_view->canvasBase()) {
        QPointF pos;
        bool press = false;
        if (e->type() == QEvent::MouseButtonPress) {
            QMouseEvent *me = static_cast<QMouseEvent *>(e);
            press = me->button() == Qt::LeftButton;
            pos = me->position();
        } else if (e->type() == QEvent::TabletPress) {
            QTabletEvent *te = static_cast<QTabletEvent *>(e);
            press = te->button() == Qt::LeftButton;
            pos = te->position();
        }
        if (press) {
            m_center = m_view->canvasBase()->coordinatesConverter()->widgetToImage(pos);
            render();
            return true;
        }
    }
    return QWidget::eventFilter(o, e);
}
