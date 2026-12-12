/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "IsFilterPreviewBox.h"

#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QMutex>
#include <QMutexLocker>
#include <QPainter>
#include <QPainterPath>
#include <QTabletEvent>
#include <QToolButton>
#include <QVBoxLayout>
#include <QtConcurrent>
#include <QtMath>

#include <algorithm>
#include <vector>

#include <klocalizedstring.h>

#include <KoColorSpace.h>
#include <KoColorSpaceRegistry.h>
#include <KoMixColorsOp.h>
#include <KoUpdater.h>
#include <KisImageResolutionProxy.h>
#include <filter/kis_filter_category_ids.h>
#include <filter/kis_filter_configuration.h>
#include <kis_default_bounds_base.h>
#include <kis_image.h>
#include <kis_node.h>
#include <kis_paint_device.h>
#include <kis_painter.h>
#include <kis_pixel_selection.h>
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
const int kBoxSize = 220;   // logical px, square (PS)
const int kWideBoxWidth = 380;   // box-only filters: the box fills the dialog's width
const int kMaxLevel = 8;    // 1/256

inline int floorShift(int v, int lod) { return v >> lod; }   // arithmetic shift = floor

QRect levelRect(const QRect &full, int lod)
{
    if (full.isEmpty() || lod <= 0) return full;
    return QRect(QPoint(floorShift(full.left(), lod), floorShift(full.top(), lod)),
                 QPoint(floorShift(full.right(), lod), floorShift(full.bottom(), lod)));
}

/**
 * Default bounds for the box's private devices. The layer's own bounds
 * follow the image, whose level of detail flips to 1/4 or 1/8 while the
 * canvas runs an Instant Preview job; read through them from the GUI
 * thread, a copy of the layer returns its (empty) low-res plane. That is
 * why the old box showed a bare checkerboard when the canvas was zoomed
 * out. These bounds are fixed: one level, one rect.
 */
class IsPreviewBounds : public KisDefaultBoundsBase
{
public:
    IsPreviewBounds(const QRect &bounds, int lod) : m_bounds(bounds), m_lod(lod) {}
    QRect bounds() const override { return m_bounds; }
    bool wrapAroundMode() const override { return false; }
    WrapAroundAxis wrapAroundModeAxis() const override { return WRAPAROUND_BOTH; }
    int currentLevelOfDetail() const override { return m_lod; }
    int currentTime() const override { return 0; }
    bool externalFrameActive() const override { return false; }
    void *sourceCookie() const override { return nullptr; }
private:
    QRect m_bounds;
    int m_lod;
};

/// a copy of \p src over \p rect that lives on bounds \p b
KisPaintDeviceSP copyOnto(KisPaintDeviceSP src, const QRect &rect, KisDefaultBoundsBaseSP b)
{
    KisPaintDeviceSP dst = new KisPaintDevice(src->colorSpace());
    dst->setDefaultBounds(b);
    dst->setDefaultPixel(src->defaultPixel());
    if (!rect.isEmpty()) {
        std::vector<quint8> buf(size_t(rect.width()) * rect.height() * src->pixelSize());
        src->readBytes(buf.data(), rect);
        dst->writeBytes(buf.data(), rect);
    }
    return dst;
}

/// one level down: every pixel is the mean of a 2x2 block (edges repeat)
KisPaintDeviceSP halve(KisPaintDeviceSP src, const QRect &srcRect, KisDefaultBoundsBaseSP b, const QRect &dstRect)
{
    const KoColorSpace *cs = src->colorSpace();
    const int ps = int(cs->pixelSize());
    KisPaintDeviceSP dst = new KisPaintDevice(cs);
    dst->setDefaultBounds(b);
    dst->setDefaultPixel(src->defaultPixel());
    if (srcRect.isEmpty() || dstRect.isEmpty()) return dst;

    const KoMixColorsOp *mix = cs->mixColorsOp();
    const int strip = 64;   // destination rows per read, keeps memory small
    std::vector<quint8> in, out, four(size_t(4) * ps);
    for (int y0 = dstRect.top(); y0 <= dstRect.bottom(); y0 += strip) {
        const int y1 = std::min(dstRect.bottom(), y0 + strip - 1);
        const QRect read = QRect(srcRect.left(), y0 * 2, srcRect.width(), (y1 - y0 + 1) * 2) & srcRect;
        if (read.isEmpty()) continue;
        in.resize(size_t(read.width()) * read.height() * ps);
        src->readBytes(in.data(), read);
        out.resize(size_t(dstRect.width()) * (y1 - y0 + 1) * ps);
        for (int y = y0; y <= y1; ++y) {
            const int sy0 = qBound(read.top(), y * 2, read.bottom()) - read.top();
            const int sy1 = qBound(read.top(), y * 2 + 1, read.bottom()) - read.top();
            quint8 *o = out.data() + size_t(y - y0) * dstRect.width() * ps;
            for (int x = dstRect.left(); x <= dstRect.right(); ++x, o += ps) {
                const int sx0 = qBound(read.left(), x * 2, read.right()) - read.left();
                const int sx1 = qBound(read.left(), x * 2 + 1, read.right()) - read.left();
                const int sxs[2] = {sx0, sx1}, sys[2] = {sy0, sy1};
                int k = 0;
                for (int j = 0; j < 2; ++j)
                    for (int i = 0; i < 2; ++i, ++k)
                        memcpy(four.data() + size_t(k) * ps,
                               in.data() + (size_t(sys[j]) * read.width() + sxs[i]) * ps, size_t(ps));
                mix->mixColors(four.data(), 4, o);
            }
        }
        dst->writeBytes(out.data(), QRect(dstRect.left(), y0, dstRect.width(), y1 - y0 + 1));
    }
    return dst;
}
} // namespace

namespace IsFilterPreview {

/// The snapshot, its scaled-down copies, and the selection at each level.
struct State {
    QRect imageRect;
    QMutex lock;
    KisPaintDeviceSP levels[kMaxLevel + 1];
    KisSelectionSP selections[kMaxLevel + 1];
    bool hasSelection = false;

    QRect rectAt(int lod) const { return levelRect(imageRect, lod); }

    KisPaintDeviceSP level(int lod)
    {
        QMutexLocker l(&lock);
        return levelLocked(qBound(0, lod, kMaxLevel));
    }
    KisSelectionSP selection(int lod)
    {
        QMutexLocker l(&lock);
        if (!hasSelection) return KisSelectionSP();
        return selectionLocked(qBound(0, lod, kMaxLevel));
    }

private:
    KisPaintDeviceSP levelLocked(int lod)
    {
        if (!levels[lod] && lod > 0) {
            KisPaintDeviceSP prev = levelLocked(lod - 1);
            if (!prev) return prev;
            levels[lod] = halve(prev, rectAt(lod - 1), new IsPreviewBounds(rectAt(lod), lod), rectAt(lod));
        }
        return levels[lod];
    }
    KisSelectionSP selectionLocked(int lod)
    {
        if (!selections[lod] && lod > 0) {
            KisSelectionSP prev = selectionLocked(lod - 1);
            if (!prev) return prev;
            KisDefaultBoundsBaseSP b = new IsPreviewBounds(rectAt(lod), lod);
            KisPaintDeviceSP prevPx = prev->pixelSelection();
            KisPaintDeviceSP px = halve(prevPx, rectAt(lod - 1), b, rectAt(lod));
            KisSelectionSP s = new KisSelection(b, KisImageResolutionProxy::identity());
            const QRect r = rectAt(lod);
            std::vector<quint8> buf(size_t(r.width()) * r.height());
            px->readBytes(buf.data(), r);
            s->pixelSelection()->writeBytes(buf.data(), r);
            selections[lod] = s;
        }
        return selections[lod];
    }
};

struct Job {
    int generation = 0;
    int lod = 0;
    bool coarse = false;
    QRect rect;   //!< at \c lod
    KisFilterSP filter;
    KisFilterConfigurationSP config;
};

struct Result {
    int generation = -1;
    int lod = 0;
    bool coarse = false;
    QRect rect;
    const KoColorSpace *cs = nullptr;
    QByteArray original;
    QByteArray filtered;
};

Result runJob(std::shared_ptr<State> st, Job job)
{
    Result r;
    r.generation = job.generation;
    r.lod = job.lod;
    r.coarse = job.coarse;
    r.rect = job.rect;
    KisPaintDeviceSP src = st->level(job.lod);
    if (!src || job.rect.isEmpty()) return r;
    r.cs = src->colorSpace();
    const int bytes = int(src->pixelSize()) * job.rect.width() * job.rect.height();
    r.original.resize(bytes);
    src->readBytes(reinterpret_cast<quint8 *>(r.original.data()), job.rect);

    if (!job.filter || !job.config) {
        r.filtered = r.original;
        return r;
    }

    // a private working copy: what the filter reads (its neighbourhood)
    // plus the area shown. Level 0 shares tiles with the snapshot.
    KisPaintDeviceSP work;
    if (job.lod == 0) {
        work = new KisPaintDevice(*src);
    } else {
        work = copyOnto(src, st->rectAt(job.lod), src->defaultBounds());
    }
    KisSelectionSP sel = st->selection(job.lod);
    try {
        KoDummyUpdaterHolder updater;
        job.filter->processWithSelection(work, job.rect, sel, job.config, updater.updater());
    } catch (const std::bad_alloc &) {
        r.filtered = r.original;
        return r;
    }
    if (sel) {
        // only the selected area changes, as on OK
        KisPaintDeviceSP merged = copyOnto(src, job.rect, src->defaultBounds());
        KisPainter::copyAreaOptimized(job.rect.topLeft(), work, merged, job.rect, sel);
        work = merged;
    }
    r.filtered.resize(bytes);
    work->readBytes(reinterpret_cast<quint8 *>(r.filtered.data()), job.rect);
    return r;
}

} // namespace IsFilterPreview

using namespace IsFilterPreview;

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
        const QRectF view = q->viewRect();
        const qreal sx = width() / view.width(), sy = height() / view.height();
        auto toWidget = [&](const QRectF &r) {
            return QRectF((r.left() - view.left()) * sx, (r.top() - view.top()) * sy, r.width() * sx, r.height() * sy);
        };
        // the image area (PS: grey around it when zoomed out past it)
        const QRectF img = toWidget(QRectF(q->m_imageRect)) & QRectF(rect());
        if (!img.isEmpty()) {
            p.save();
            p.setClipRect(img);
            const int s = 8;
            for (int y = 0; y < height(); y += s)
                for (int x = 0; x < width(); x += s)
                    p.fillRect(x, y, s, s, ((x / s + y / s) % 2) ? QColor(204, 204, 204) : Qt::white);
            const QImage &im = q->m_showOriginal ? q->m_original : q->m_filtered;
            if (!im.isNull() && !q->m_shownRect.isEmpty()) {
                const qreal zoom = q->zoom();
                p.setRenderHint(QPainter::SmoothPixmapTransform, zoom < 1.0);
                const qreal kx = im.width() / q->m_shownRect.width();
                const qreal ky = im.height() / q->m_shownRect.height();
                const QRectF src((view.left() - q->m_shownRect.left()) * kx, (view.top() - q->m_shownRect.top()) * ky,
                                 view.width() * kx, view.height() * ky);
                p.drawImage(QRectF(rect()), im, src);
            }
            p.restore();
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
        const qreal z = q->zoom() / devicePixelRatioF();
        q->m_center -= d / z;
        // while dragging only the original is redrawn (cheap, scaled copy), like PS
        q->showOriginalNow();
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
    , m_state(std::make_shared<State>())
    , m_zoomIndex(kZoom100)
    , m_watcher(new QFutureWatcher<Result>(this))
{
    if (node && node->image()) m_imageRect = node->image()->bounds();
    if (m_imageRect.isEmpty() && node && node->paintDevice()) m_imageRect = node->paintDevice()->exactBounds();
    m_state->imageRect = m_imageRect;

    if (node && node->paintDevice()) {
        // a snapshot on fixed bounds: the on-canvas preview writes into the
        // layer itself, and the layer's bounds change level under us
        KisPaintDeviceSP snap = new KisPaintDevice(*node->paintDevice());
        snap->setDefaultBounds(new IsPreviewBounds(m_imageRect, 0));
        m_state->levels[0] = snap;
    }
    KisSelectionSP viewSel = view ? view->selection() : KisSelectionSP();
    QRect start;
    if (viewSel && viewSel->pixelSelection()) {
        KisDefaultBoundsBaseSP b0 = new IsPreviewBounds(m_imageRect, 0);
        KisPaintDeviceSP px = new KisPaintDevice(*viewSel->pixelSelection());
        px->setDefaultBounds(b0);
        KisSelectionSP s = new KisSelection(b0, KisImageResolutionProxy::identity());
        const QRect r = px->exactBounds() & m_imageRect;
        if (!r.isEmpty()) {
            std::vector<quint8> buf(size_t(r.width()) * r.height());
            px->readBytes(buf.data(), r);
            s->pixelSelection()->writeBytes(buf.data(), r);
            m_state->selections[0] = s;
            m_state->hasSelection = true;
            start = r;
        }
    }
    if (start.isEmpty() && m_state->levels[0]) start = m_state->levels[0]->exactBounds() & m_imageRect;
    if (start.isEmpty()) start = m_imageRect;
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
    connect(m_watcher, &QFutureWatcher<Result>::finished, this, &IsFilterPreviewBox::onRenderDone);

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
    // a running render keeps its own reference to the snapshot and ends on its own
    m_watcher->disconnect(this);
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

bool IsFilterPreviewBox::previewsInDialogOnly(KisFilterSP filter)
{
    if (!filter) return false;
    static const QStringList ids = {
        // Distort
        "is_pinch", "is_polar_coordinates", "is_ripple", "is_shear", "is_spherize", "is_twirl", "is_wave", "is_zigzag",
        // Pixelate (Mosaic is Krita's pixelize)
        "is_crystallize", "is_mezzotint", "pixelize", "is_pointillize",
        // Stylize
        "is_diffuse", "is_trace_contour", "is_wind",
        // Render
        "is_fibers"};
    return ids.contains(filter->id());
}

bool IsFilterPreviewBox::opensFitToBox(KisFilterSP filter)
{
    if (!filter) return false;
    static const QStringList ids = {"is_pinch", "is_polar_coordinates", "is_shear", "is_spherize",
                                    "is_twirl", "is_wave", "is_zigzag"};
    return ids.contains(filter->id());
}

void IsFilterPreviewBox::setFilter(KisFilterSP filter, KisFilterConfigurationSP config)
{
    const bool changed = filter != m_filter;
    m_filter = filter;
    m_config = config;
    if (changed && opensFitToBox(filter)) {
        m_fit = true;
        m_center = QRectF(m_imageRect).center();
        updateZoomLabel();
    }
    schedule();
}

void IsFilterPreviewBox::setWide(bool wide)
{
    const int w = wide ? kWideBoxWidth : kBoxSize;
    if (m_box->width() == w) return;
    m_box->setFixedSize(w, kBoxSize);
    updateZoomLabel();
    schedule();
}

void IsFilterPreviewBox::setConfiguration(KisFilterConfigurationSP config)
{
    m_config = config;
    schedule();
}

qreal IsFilterPreviewBox::zoom() const
{
    if (m_fit && !m_imageRect.isEmpty()) {
        const qreal dpr = m_box->devicePixelRatioF();
        return std::min(m_box->width() * dpr / m_imageRect.width(), m_box->height() * dpr / m_imageRect.height());
    }
    return kZooms[m_zoomIndex];
}

QRectF IsFilterPreviewBox::viewRect() const
{
    const qreal dpr = m_box->devicePixelRatioF();
    const qreal z = zoom();
    const QSizeF sz(m_box->width() * dpr / z, m_box->height() * dpr / z);
    return QRectF(m_center - QPointF(sz.width() / 2, sz.height() / 2), sz);
}

int IsFilterPreviewBox::lodForZoom() const
{
    return qBound(0, qFloor(std::log2(1.0 / zoom()) + 1e-6), kMaxLevel);
}

void IsFilterPreviewBox::setFit()
{
    m_fit = true;
    m_center = QRectF(m_imageRect).center();
}

void IsFilterPreviewBox::zoomBy(int step)
{
    if (m_fit) {
        // from fit, go to the next PS step in that direction
        const qreal z = zoom();
        int i = step > 0 ? 0 : kZoomCount - 1;
        if (step > 0) { while (i < kZoomCount - 1 && kZooms[i] <= z + 1e-6) ++i; }
        else { while (i > 0 && kZooms[i] >= z - 1e-6) --i; }
        m_zoomIndex = i;
        m_fit = false;
    } else {
        m_zoomIndex = qBound(0, m_zoomIndex + step, kZoomCount - 1);
    }
    updateZoomLabel();
    schedule();
}

void IsFilterPreviewBox::updateZoomLabel()
{
    const qreal pct = zoom() * 100.0;
    // PS: "6.3%", "33%", "100%"
    m_zoomLabel->setText(pct < 10 ? QString::number(pct, 'f', 1) + QLatin1Char('%')
                                  : QString::number(qRound(pct)) + QLatin1Char('%'));
    m_minus->setEnabled(m_fit ? zoom() > kZooms[0] + 1e-6 : m_zoomIndex > 0);
    m_plus->setEnabled(m_fit ? zoom() < kZooms[kZoomCount - 1] - 1e-6 : m_zoomIndex < kZoomCount - 1);
}

void IsFilterPreviewBox::showOriginalNow()
{
    // the scaled-down copy for this zoom: a few hundred pixels to read
    const int lod = lodForZoom();
    KisPaintDeviceSP dev = m_state->level(lod);
    if (!dev) return;
    const QRectF view = viewRect();
    const QRect full = view.toAlignedRect() & m_imageRect;
    const QRect rc = levelRect(full, lod);
    if (rc.isEmpty()) { m_box->update(); return; }
    QByteArray buf(int(dev->pixelSize()) * rc.width() * rc.height(), Qt::Uninitialized);
    dev->readBytes(reinterpret_cast<quint8 *>(buf.data()), rc);
    QImage img = (m_view && m_view->canvasBase())
        ? m_view->canvasBase()->displayColorConverter()->toQImage(dev->colorSpace(), reinterpret_cast<const quint8 *>(buf.constData()), rc.size())
        : dev->convertToQImage(nullptr, rc.x(), rc.y(), rc.width(), rc.height());
    const qreal s = qreal(1 << lod);
    m_original = img;
    m_filtered = img;
    m_shownRect = QRectF(rc.x() * s, rc.y() * s, rc.width() * s, rc.height() * s);
    m_shownGeneration = -1;
    m_box->update();
}

void IsFilterPreviewBox::schedule()
{
    ++m_generation;
    pump();
}

void IsFilterPreviewBox::pump()
{
    if (m_running || !m_state->levels[0]) return;
    if (m_shownGeneration == m_generation && m_shownExact) return;

    const int lod = lodForZoom();
    KisFilterSP filter = m_filter;
    KisFilterConfigurationSP config;
    if (filter && m_config) {
        config = m_config->hasLocalResourcesSnapshot() ? m_config->clone() : m_config->cloneWithResourcesSnapshot();
    }

    Job job;
    job.generation = m_generation;
    job.filter = filter;
    job.config = config;
    job.lod = lod;
    // filters that can't work on a scaled copy get the full-size area
    if (filter && config && lod > 0 && !filter->supportsLevelOfDetail(config, lod)) job.lod = 0;
    // a full-size render can take a while: show a quarter-size one first
    if (m_shownGeneration != m_generation && job.lod <= 1 && filter && config
            && filter->supportsLevelOfDetail(config, job.lod + 2)) {
        job.lod += 2;
        job.coarse = true;
    }
    // what the box shows, at that level, plus a pixel for smoothing
    const QRect full = viewRect().toAlignedRect() & m_imageRect;
    job.rect = levelRect(full, job.lod).adjusted(-1, -1, 1, 1) & m_state->rectAt(job.lod);
    if (job.rect.isEmpty()) {
        m_original = m_filtered = QImage();
        m_shownGeneration = m_generation;
        m_shownExact = true;
        m_box->update();
        return;
    }

    m_running = true;
    m_watcher->setFuture(QtConcurrent::run(&IsFilterPreview::runJob, m_state, job));
}

void IsFilterPreviewBox::onRenderDone()
{
    m_running = false;
    const Result r = m_watcher->result();
    // only newer than what is shown (a coarse pass never replaces an exact one of the same settings)
    const bool newer = r.generation > m_shownGeneration || (r.generation == m_shownGeneration && !r.coarse && !m_shownExact);
    if (newer && r.cs && !r.rect.isEmpty()) {
        auto toImage = [this, &r](const QByteArray &bytes) {
            if (m_view && m_view->canvasBase()) {
                return m_view->canvasBase()->displayColorConverter()->toQImage(
                    r.cs, reinterpret_cast<const quint8 *>(bytes.constData()), r.rect.size());
            }
            KisPaintDeviceSP tmp = new KisPaintDevice(r.cs);
            tmp->writeBytes(reinterpret_cast<const quint8 *>(bytes.constData()), r.rect);
            return tmp->convertToQImage(nullptr, r.rect.x(), r.rect.y(), r.rect.width(), r.rect.height());
        };
        if (!m_showOriginal || m_original.isNull()) m_original = toImage(r.original);
        m_filtered = toImage(r.filtered);
        const qreal s = qreal(1 << r.lod);
        m_shownRect = QRectF(r.rect.x() * s, r.rect.y() * s, r.rect.width() * s, r.rect.height() * s);
        m_shownGeneration = r.generation;
        m_shownExact = !r.coarse;
        m_box->update();
    }
    pump();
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
            schedule();
            return true;
        }
    }
    return QWidget::eventFilter(o, e);
}

// ------------------------------------------------------------------ diagram

namespace {
const int kDiagramSize = 104;   // logical px, like PS's
}

IsFilterDiagram::IsFilterDiagram(QWidget *parent)
    : QWidget(parent)
{
    setFixedSize(kDiagramSize, kDiagramSize);
}

bool IsFilterDiagram::wantsDiagram(KisFilterSP filter)
{
    if (!filter) return false;
    static const QStringList ids = {"is_twirl", "is_pinch", "is_spherize", "is_zigzag"};
    return ids.contains(filter->id());
}

void IsFilterDiagram::setFilter(KisFilterSP filter, KisFilterConfigurationSP config)
{
    m_filter = filter;
    m_config = config;
    render();
    update();
}

void IsFilterDiagram::render()
{
    // the same filter, run on a small grid picture (a few ms on the GUI thread)
    const qreal dpr = devicePixelRatioF();
    const int n = qRound(kDiagramSize * dpr);
    QImage grid(n, n, QImage::Format_ARGB32);
    grid.fill(Qt::white);
    {
        QPainter p(&grid);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(Qt::black, 1.2 * dpr));
        const int cells = 8;
        for (int i = 1; i < cells; ++i) {
            const qreal v = qreal(i) * n / cells;
            p.drawLine(QPointF(v, 0), QPointF(v, n));
            p.drawLine(QPointF(0, v), QPointF(n, v));
        }
    }
    m_image = grid;
    if (!m_filter || !m_config) return;

    const QRect rc(0, 0, n, n);
    KisDefaultBoundsBaseSP b = new IsPreviewBounds(rc, 0);
    KisPaintDeviceSP dev = new KisPaintDevice(KoColorSpaceRegistry::instance()->rgb8());
    dev->setDefaultBounds(b);
    dev->convertFromQImage(grid, nullptr, 0, 0);
    KisFilterConfigurationSP cfg = m_config->hasLocalResourcesSnapshot() ? m_config : m_config->cloneWithResourcesSnapshot();
    KoDummyUpdaterHolder updater;
    m_filter->processWithSelection(dev, rc, KisSelectionSP(), cfg, updater.updater());
    m_image = dev->convertToQImage(nullptr, 0, 0, n, n);
}

void IsFilterDiagram::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    if (!m_image.isNull()) {
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.drawImage(QRectF(rect()), m_image);
    }
    p.setPen(palette().color(QPalette::Mid));
    p.drawRect(rect().adjusted(0, 0, -1, -1));
}
