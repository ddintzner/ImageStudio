/*
 *  SPDX-FileCopyrightText: 2023 Dmitry Kazakov <dimula73@gmail.com>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisLayerThumbnailCache.h"

#include "kis_config.h"
#include "kis_image.h"
#include "KisIdleTasksManager.h"
#include "kis_layer_utils.h"
#include "kis_layer.h"
#include "kis_mask.h"
#include "kis_selection.h"
#include "kis_paint_device.h"
#include "kis_paint_layer.h"
#include "kis_signal_compressor.h"
#include "kis_signal_auto_connection.h"

#include <QElapsedTimer>
#include <QGlobalStatic>

#include "kis_selection_based_layer.h"
#include "kis_pixel_selection.h"
#include "kis_lod_transform.h"

#include "KisRunnableStrokeJobUtils.h"
#include "KisRunnableStrokeJobsInterface.h"


namespace {
struct ThumbnailRecord {
    QImage image;
    int seqNo = -1;
    int maxSize = 0;
};
} // namespace

namespace {
/**
 * ImageStudio: like the classic editor, every row thumbnail shows the whole
 * canvas: it has the canvas's aspect ratio and the layer's content sits where
 * it is on the canvas. Krita crops to the content's bounds, which made a
 * small layer fill its box and a reveal-all mask show as a white square.
 * A mask is drawn in grayscale, from black (hidden) to white (shown).
 */
KisPaintDeviceSP canvasThumbnailSource(KisNodeSP node)
{
    if (KisMask *mask = dynamic_cast<KisMask*>(node.data())) {
        KisSelectionSP selection = mask->selection();
        if (!selection) return KisPaintDeviceSP();
        return KisPaintDeviceSP(selection->projection());
    }
    if (KisLayer *layer = dynamic_cast<KisLayer*>(node.data())) {
        return layer->original();
    }
    return KisPaintDeviceSP();
}

QImage createCanvasThumbnail(KisNodeSP node, int maxSize, const QRect &canvasRect)
{
    KisPaintDeviceSP device = canvasThumbnailSource(node);
    // canvasRect is empty for "Clip Thumbnails to Layer Bounds"
    if (!device || canvasRect.isEmpty()) {
        return node->createPreferredThumbnail(maxSize, maxSize, Qt::KeepAspectRatio);
    }
    QSize size = canvasRect.size().scaled(maxSize, maxSize, Qt::KeepAspectRatio);
    size = size.expandedTo(QSize(1, 1));
    // ImageStudio: always the full-resolution pixels, see
    // KisPaintDevice::createThumbnailUncachedFullRes()
    return device->createThumbnailUncachedFullRes(size.width(), size.height(), canvasRect);
}

/**
 * The sequence number a thumbnail is made from. For a mask it is read from
 * the full-resolution pixels: the regular number belongs to whichever copy
 * (full or low resolution) the strokes are working on at that moment, so
 * it changed back and forth during an Instant Preview and every change
 * made a new, wrong thumbnail.
 */
int fullResSeqNo(KisNodeSP node)
{
    if (dynamic_cast<KisMask*>(node.data())) {
        KisPaintDeviceSP device = canvasThumbnailSource(node);
        return device ? device->fullResSequenceNumber() : -1;
    }
    return node->thumbnailSeqNo();
}

bool clipThumbnailsToDocument()
{
    return KisConfig(true).readEntry("ImageStudioLayerThumbnailClipToDocument", true);
}
} // namespace

/// GUI-thread hub for the filter preview notifications, see
/// KisLayerThumbnailCache::notifyFilterPreviewStarted()
class KisThumbnailPreviewNotifier : public QObject
{
    Q_OBJECT
public:
    void emitStarted(KisNodeSP node) { Q_EMIT sigStarted(node); }
    void emitThumbnail(KisNodeSP node, int lod, int seqNo, const QImage &thumb) { Q_EMIT sigThumbnail(node, lod, seqNo, thumb); }
    void emitEnded(KisNodeSP node, bool committed) { Q_EMIT sigEnded(node, committed); }
Q_SIGNALS:
    void sigStarted(KisNodeSP node);
    void sigThumbnail(KisNodeSP node, int lod, int seqNo, const QImage &thumb);
    void sigEnded(KisNodeSP node, bool committed);
};

Q_GLOBAL_STATIC(KisThumbnailPreviewNotifier, s_previewNotifier)

struct ThumbnailsStroke : KisIdleTaskStrokeStrategy
{
    Q_OBJECT
public:

    ThumbnailsStroke(KisImageSP image, int maxSize, const QMap<KisNodeWSP, ThumbnailRecord> &cache)
        : KisIdleTaskStrokeStrategy(QLatin1String("layer-thumbnails-stroke"), kundo2_i18n("Update layer thumbnails"))
        , m_root(image->root())
        , m_canvasRect(KisConfig(true).readEntry("ImageStudioLayerThumbnailClipToDocument", true) ? image->bounds() : QRect())
        , m_maxSize(maxSize)
        , m_cache(cache)
    {
        // thread-safety!
        m_cache.detach();
    }

    void initStrokeCallback() override
    {
        KisIdleTaskStrokeStrategy::initStrokeCallback();

        using KisLayerUtils::recursiveApplyNodes;
        using KritaUtils::addJobConcurrent;

        QVector<KisRunnableStrokeJobData*> jobs;
        recursiveApplyNodes(m_root, [&jobs, this] (KisNodeSP node) {


            if (!node->parent()) return;
            if (node->isFakeNode()) return;

            bool shouldRegenerateThumbnail = false;

            auto it = m_cache.find(node);

            if (it != m_cache.end()) {
                ThumbnailRecord rec = *it;

                if (rec.seqNo != fullResSeqNo(node) ||
                    rec.maxSize != m_maxSize) {

                    shouldRegenerateThumbnail = true;
                }
            } else {
                shouldRegenerateThumbnail = true;
            }

            if (shouldRegenerateThumbnail) {
                const int timeout = KisConfig(true).layerThumbnailGenerationTimeout();

                addJobConcurrent(jobs, [node, timeout, this] () mutable {
                    // ImageStudio: the sequence number is read before the
                    // pixels; read after, a change made meanwhile was marked
                    // as shown and the thumbnail stayed stale
                    const int seqNo = fullResSeqNo(node);
                    QElapsedTimer timer;
                    timer.start();
                    QImage image = createCanvasThumbnail(node, m_maxSize, m_canvasRect);
                    const int measuredTime = timer.elapsed();

                    if (node->preferredThumbnailBoundsMode() == KisThumbnailBoundsMode::Precise &&
                        measuredTime > timeout) {
                        warnUI << "WARNING: thumbnail generation for" << node->name() << "took longer than expected:" << measuredTime << "(timeout:" << timeout << ")";
                        warnUI << "         This layer's thumbnail will be rendered in imprecise mode from now on";
                        node->setPreferredThumbnailBoundsMode(KisThumbnailBoundsMode::Coarse);
                    }

                    this->sigThumbnailGenerated(node, seqNo, m_maxSize, image);
                });
            }
        });

        runnableJobsInterface()->addRunnableJobs(jobs);
    }

Q_SIGNALS:
    void sigThumbnailGenerated(KisNodeSP node, int maxSize, int seqNo, const QImage &thumb);
private:

    KisNodeSP m_root;
    QRect m_canvasRect;
    int m_maxSize;
    QMap<KisNodeWSP, ThumbnailRecord> m_cache;

};

struct KisLayerThumbnailCache::Private
{
    KisImageWSP image;

    KisIdleTasksManager::TaskGuard taskGuard;
    int maxSize = 32;
    QMap<KisNodeWSP, ThumbnailRecord> cache;
    QRect canvasRect; // canvas the cached thumbnails were made for

    // ImageStudio: thumbnails of pixel layers and masks are made right here
    // on the GUI thread, throttled, instead of only in the idle task. The
    // idle task waits until the whole image is recomposited (seconds for a
    // large document with layer styles), so a duplicated layer sat blank
    // and a painted one stayed stale. One canvas-shaped thumbnail is a
    // nearest-pixel sample of about 150x40 pixels, well under 1 ms.
    KisSignalCompressor fastUpdateCompressor {200, KisSignalCompressor::FIRST_ACTIVE};
    KisSignalAutoConnectionsStore imageConnections;
    QList<KisNodeSP> addedNodes; // not in the cache yet

    // ImageStudio: the nodes the Layers model shows, held strongly from
    // notifyNodeAdded() (or a row asking for its thumbnail) until
    // notifyNodeRemoved(). The GUI-thread pass used to revive the cache's
    // weak keys, but a KisWeakSharedPtr stays "valid" until ~KisShared, the
    // last base destructor: a layer removed by undo and being destroyed on
    // a stroke thread was revived here and deleted a second time (crash in
    // ~KisLayer after duplicate + undo). Nodes are never revived from weak
    // pointers on this pass now.
    QList<KisNodeSP> knownNodes;
    // the strong references above must not outlive the image: nodes whose
    // image is gone crash when they are deleted later (seen on document
    // close in the batch 18b speed test)
    QMetaObject::Connection imageDeletedConnection;
    void addKnown(KisNodeSP node) {
        if (node && !knownNodes.contains(node)) knownNodes << node;
    }

    // ImageStudio: nodes a filter dialog is previewing on, see
    // notifyFilterPreviewStarted()
    struct PreviewState {
        QImage image;          // adjustment layers: their mask's thumbnail
        bool committed = false;
        bool adjustmentMask = false;
    };
    QMap<KisNodeWSP, PreviewState> previews;

    void cleanupDeletedNodes();
    QRect currentCanvasRect(KisImageSP image) const;
};

QRect KisLayerThumbnailCache::Private::currentCanvasRect(KisImageSP image) const
{
    return KisConfig(true).readEntry("ImageStudioLayerThumbnailClipToDocument", true)
        ? image->bounds() : QRect();
}


KisLayerThumbnailCache::KisLayerThumbnailCache()
    : m_d(new Private())
{
    connect(&m_d->fastUpdateCompressor, SIGNAL(timeout()), SLOT(slotFastUpdate()));

    // the thumbnail comes from a stroke's worker thread: queued
    connect(s_previewNotifier, &KisThumbnailPreviewNotifier::sigStarted,
            this, &KisLayerThumbnailCache::slotPreviewStarted);
    connect(s_previewNotifier, &KisThumbnailPreviewNotifier::sigThumbnail,
            this, &KisLayerThumbnailCache::slotPreviewThumbnail, Qt::QueuedConnection);
    connect(s_previewNotifier, &KisThumbnailPreviewNotifier::sigEnded,
            this, &KisLayerThumbnailCache::slotPreviewEnded);
}

KisLayerThumbnailCache::~KisLayerThumbnailCache() = default;

void KisLayerThumbnailCache::setIdleTaskManagerImpl(KisIdleTasksManager *manager)
{
    if (manager) {
        m_d->taskGuard = manager->addIdleTaskWithGuard([this] (KisImageSP image) {
            const QRect canvasRect = m_d->currentCanvasRect(image);
            if (canvasRect != m_d->canvasRect) {
                // a resize or crop moves every layer within the canvas, and
                // the clip option changes every thumbnail
                m_d->cache.clear();
                m_d->canvasRect = canvasRect;
            }
            ThumbnailsStroke *stroke = new ThumbnailsStroke(image, m_d->maxSize, m_d->cache);
            connect(stroke, SIGNAL(sigThumbnailGenerated(KisNodeSP, int, int, QImage)), this, SLOT(slotThumbnailGenerated(KisNodeSP, int, int, QImage)));
            return stroke;
        });
    } else {
        m_d->taskGuard = KisIdleTasksManager::TaskGuard();
    }
}

void KisLayerThumbnailCache::setImage(KisImageSP image)
{
    m_d->image = image;
    m_d->cache.clear();
    m_d->addedNodes.clear();
    m_d->knownNodes.clear();
    m_d->previews.clear();

    m_d->imageConnections.clear();
    QObject::disconnect(m_d->imageDeletedConnection);
    m_d->fastUpdateCompressor.stop();
    if (image) {
        // emitted by KisDocument on the GUI thread before it deletes the image
        m_d->imageDeletedConnection = connect(image.data(), &KisImage::sigAboutToBeDeleted, this, [this]() {
            m_d->fastUpdateCompressor.stop();
            m_d->knownNodes.clear();
            m_d->addedNodes.clear();
            m_d->previews.clear();
            m_d->cache.clear();
        });
        // emitted from the updater threads, so this is a queued connection
        m_d->imageConnections.addConnection(image, SIGNAL(sigImageUpdated(QRect)),
                                            &m_d->fastUpdateCompressor, SLOT(start()));
    }

    if (m_d->image && m_d->taskGuard.isValid()) {
        m_d->taskGuard.trigger();
    }
}

void KisLayerThumbnailCache::setIdleTaskManager(KisIdleTasksManager *manager)
{
    setIdleTaskManagerImpl(manager);
    if (m_d->image && m_d->taskGuard.isValid()) {
        m_d->taskGuard.trigger();
    }
}

void KisLayerThumbnailCache::setImage(KisImageSP image, KisIdleTasksManager *manager)
{
    setIdleTaskManagerImpl(manager);
    setImage(image);
    // the update is triggered only by the second call, not the first one!
}

void KisLayerThumbnailCache::setMaxSize(int maxSize)
{
    m_d->maxSize = maxSize;
    if (m_d->image && m_d->taskGuard.isValid()) {
        m_d->taskGuard.trigger();
    }
}

int KisLayerThumbnailCache::maxSize() const
{
    return m_d->maxSize;
}

QImage KisLayerThumbnailCache::thumbnail(KisNodeSP node) const
{
    QImage image;

    auto it = m_d->cache.find(node);
    if (it != m_d->cache.end()) {
        image = it->image;

        if (it->maxSize > m_d->maxSize) {
            image = image.scaled(m_d->maxSize, m_d->maxSize, Qt::KeepAspectRatio);
        }
    } else {
        image = QImage(1, 1, QImage::Format_ARGB32);
        image.fill(0);

        /**
         * ImageStudio: the GUI-thread pass only looked at nodes already in
         * the cache. After the cache was emptied (document opened, canvas
         * resized or cropped) rows stayed blank, a 1x1 dot, until the idle
         * task got a quiet image, which with layer styles or a busy
         * document could take very long. A row asking for a missing
         * thumbnail now queues its node for the fast pass.
         */
        if (node && m_d->image && !m_d->addedNodes.contains(node)) {
            m_d->addKnown(node);
            m_d->addedNodes << node;
            m_d->fastUpdateCompressor.start();
        }
    }

    return image;
}

void KisLayerThumbnailCache::Private::cleanupDeletedNodes()
{
    for (auto it = cache.begin(); it != cache.end();) {
        if (!it.key()) {
            it = cache.erase(it);
        } else {
            ++it;
        }
    }
    for (auto it = previews.begin(); it != previews.end();) {
        if (!it.key()) {
            it = previews.erase(it);
        } else {
            ++it;
        }
    }
}

void KisLayerThumbnailCache::notifyNodeRemoved(KisNodeSP node)
{
    if (node) {
        m_d->knownNodes.removeAll(node);
        m_d->addedNodes.removeAll(node);
        m_d->cache.remove(KisNodeWSP(node));
        m_d->previews.remove(KisNodeWSP(node));
    }
    m_d->cleanupDeletedNodes();
}

void KisLayerThumbnailCache::notifyNodeAdded(KisNodeSP node)
{
    Q_UNUSED(node);
    m_d->cleanupDeletedNodes();

    // a duplicated or pasted layer already has its pixels: show them now
    if (node) {
        m_d->addKnown(node);
        m_d->addedNodes << node;
        m_d->fastUpdateCompressor.start();
    }

    if (m_d->image && m_d->taskGuard.isValid()) {
        m_d->taskGuard.trigger();
    }
}

void KisLayerThumbnailCache::clear()
{
    m_d->cache.clear();
    m_d->addedNodes.clear();
    m_d->knownNodes.clear();
    m_d->previews.clear();
}

void KisLayerThumbnailCache::slotThumbnailGenerated(KisNodeSP node, int seqNo, int maxSize, const QImage &thumb)
{
    if (node->image() != m_d->image) {
        qWarning() << "KisLayerThumbnailCache::slotThumbnailGenerated: node does not belong to the attached image anymore!" << ppVar(node) << ppVar(m_d->image);
        return;
    }

    // a filter preview owns this row's thumbnail until it ends
    if (m_d->previews.contains(node)) return;

    // the GUI-thread pass may already hold a newer thumbnail than this one,
    // which the idle task began making from an older copy of the cache
    auto it = m_d->cache.find(node);
    if (it != m_d->cache.end() && it->maxSize == maxSize && it->seqNo != seqNo &&
        it->seqNo == node->thumbnailSeqNo()) {
        return;
    }

    m_d->cache[node] = {thumb, seqNo, maxSize};
    Q_EMIT sigLayerThumbnailUpdated(node);
}

void KisLayerThumbnailCache::slotFastUpdate()
{
    KisImageSP image = m_d->image;
    if (!image) return;

    const QRect canvasRect = m_d->currentCanvasRect(image);
    // "Clip Thumbnails to Layer Bounds" needs exact bounds, which scan
    // pixels: leave that mode to the idle task
    if (canvasRect.isEmpty()) return;

    // Wait until the image has settled. While a stroke made at a lower
    // level of detail (Instant Preview) runs its jobs, every paint device
    // reads from its low-resolution copy: a thumbnail made then showed the
    // layer shrunk into a corner and carried another sequence number, so
    // during a Move every row was redrawn, back and forth, many times a
    // second. Waiting for the updates to finish also makes the thumbnail
    // appear once, after the move or brush stroke, as in the classic
    // editor, and keeps this pass from reading pixels a worker is moving.
    if (image->currentLevelOfDetail() != 0) {
        m_d->fastUpdateCompressor.start();
        return;
    }
    // ImageStudio: masks don't wait for the recompositing. After a cut on a
    // layer mask whose layer has effects, the effects take seconds to redraw
    // and the mask row kept showing the old mask all that time. A mask's
    // pixels don't depend on the recompositing; layers wait as before.
    const bool updatesRunning = image->hasUpdatesRunning();
    bool deferred = false;
    if (canvasRect != m_d->canvasRect) {
        m_d->cache.clear();
        m_d->canvasRect = canvasRect;
    }

    // a committed filter is done once all its strokes have run: the
    // full-resolution pixels are final, show them
    {
        KisNodeList released;
        bool waiting = false;
        Q_FOREACH (KisNodeSP node, m_d->knownNodes) {
            auto it = m_d->previews.constFind(KisNodeWSP(node));
            if (it == m_d->previews.constEnd() || !it->committed) continue;
            if (image->isIdle(true)) {
                released << node;
            } else {
                waiting = true;
            }
        }
        Q_FOREACH (KisNodeSP node, released) {
            releasePreview(node);
        }
        if (waiting) {
            m_d->fastUpdateCompressor.start();
        }
    }

    const int maxSize = m_d->maxSize;
    QElapsedTimer budget;
    budget.start();
    KisNodeList updated;

    // the nodes the model knows (the cache's keys and those just added),
    // not a walk of the image graph, which strokes may be changing on
    // other threads
    KisNodeList candidates;
    Q_FOREACH (KisNodeSP node, m_d->knownNodes) {
        if (m_d->cache.contains(KisNodeWSP(node))) candidates << node;
    }
    Q_FOREACH (KisNodeSP node, m_d->addedNodes) {
        if (node && !candidates.contains(node)) candidates << node;
    }
    m_d->addedNodes.clear();

    Q_FOREACH (KisNodeSP node, candidates) {
        if (!node->parent() || node->isFakeNode()) continue;
        if (node->image().toStrongRef() != image) continue;
        // groups and filter/adjustment layers show a projection that is
        // still being recomposited; the idle task makes those
        if (!dynamic_cast<KisPaintLayer*>(node.data()) && !dynamic_cast<KisMask*>(node.data())) continue;
        // a filter preview shows its own thumbnail; the pixels may be
        // half filtered right now
        if (m_d->previews.contains(node)) continue;
        if (updatesRunning && !dynamic_cast<KisMask*>(node.data())) {
            if (!m_d->cache.contains(node)) m_d->addedNodes << node;
            deferred = true;
            continue;
        }
        if (budget.elapsed() > 25) break; // the rest wait for the idle task

        const int seqNo = fullResSeqNo(node);
        auto it = m_d->cache.constFind(node);
        if (it != m_d->cache.constEnd() && it->seqNo == seqNo && it->maxSize == maxSize) continue;

        const QImage thumb = createCanvasThumbnail(node, maxSize, canvasRect);
        // a worker switched to the low-resolution copy, or changed the
        // pixels, while the thumbnail was being made: try again later
        if (image->currentLevelOfDetail() != 0 || fullResSeqNo(node) != seqNo) {
            m_d->fastUpdateCompressor.start();
            break;
        }
        m_d->cache[node] = {thumb, seqNo, maxSize};
        updated << node;
    }

    if (deferred) {
        m_d->fastUpdateCompressor.start();
    }

    Q_FOREACH (KisNodeSP node, updated) {
        Q_EMIT sigLayerThumbnailUpdated(node);
    }
}

void KisLayerThumbnailCache::notifyFilterPreviewStarted(KisNodeSP node)
{
    if (node) s_previewNotifier->emitStarted(node);
}

void KisLayerThumbnailCache::notifyFilterPreviewReady(KisNodeSP node, int levelOfDetail)
{
    if (!node) return;
    KisImageSP image = node->image().toStrongRef();
    if (!image || !clipThumbnailsToDocument()) return;

    // runs inside one of the filter stroke's jobs, so the accessors work on
    // the copy (full or low resolution) the stroke filtered
    if (image->currentLevelOfDetail() != levelOfDetail) return;

    KisPaintDeviceSP device;
    QSize size;
    const QRect canvasRect = image->bounds();
    if (KisSelectionBasedLayer *adj = dynamic_cast<KisSelectionBasedLayer*>(node.data())) {
        KisSelectionSP selection = adj->internalSelection();
        if (!selection) return;
        device = selection->pixelSelection();
        size = QSize(160, 96); // what KisNodeModel makes for these masks
    } else if (dynamic_cast<KisMask*>(node.data()) || dynamic_cast<KisPaintLayer*>(node.data())) {
        device = canvasThumbnailSource(node);
        size = canvasRect.size().scaled(256, 256, Qt::KeepAspectRatio).expandedTo(QSize(1, 1));
    }
    if (!device || canvasRect.isEmpty()) return;

    const QRect sourceRect = KisLodTransform(levelOfDetail).map(canvasRect);
    const QImage thumb = device->createThumbnailUncached(size.width(), size.height(), sourceRect);
    const int seqNo = levelOfDetail == 0 ? fullResSeqNo(node) : -1;

    s_previewNotifier->emitThumbnail(node, levelOfDetail, seqNo, thumb);
}

void KisLayerThumbnailCache::notifyFilterPreviewEnded(KisNodeSP node, bool committed)
{
    if (node) s_previewNotifier->emitEnded(node, committed);
}

QImage KisLayerThumbnailCache::filterPreviewMaskThumbnail(KisNodeSP node) const
{
    auto it = m_d->previews.constFind(node);
    if (it == m_d->previews.constEnd() || !it->adjustmentMask) return QImage();
    return it->image;
}

void KisLayerThumbnailCache::slotPreviewStarted(KisNodeSP node)
{
    KisImageSP image = m_d->image;
    if (!image || node->image().toStrongRef() != image) return;
    if (!clipThumbnailsToDocument()) return;

    auto it = m_d->previews.find(node);
    if (it == m_d->previews.end()) {
        Private::PreviewState state;
        state.adjustmentMask = bool(dynamic_cast<KisSelectionBasedLayer*>(node.data()));
        m_d->previews.insert(node, state);
    } else {
        // OK re-runs a partial preview on the whole layer
        it->committed = false;
    }
}

void KisLayerThumbnailCache::slotPreviewThumbnail(KisNodeSP node, int levelOfDetail, int seqNo, const QImage &thumb)
{
    auto it = m_d->previews.find(node);
    if (it == m_d->previews.end() || thumb.isNull()) return; // cancelled meanwhile

    if (it->adjustmentMask) {
        it->image = thumb;
    } else {
        const int maxSize = m_d->maxSize;
        QImage image = thumb;
        if (image.width() > maxSize || image.height() > maxSize) {
            image = image.scaled(maxSize, maxSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        }
        m_d->cache[node] = {image, levelOfDetail == 0 ? seqNo : -1, maxSize};
    }

    if (it->committed && levelOfDetail == 0) {
        // the full-resolution result of OK: from now on the regular
        // thumbnails show it
        m_d->previews.erase(it);
    }

    Q_EMIT sigLayerThumbnailUpdated(node);
}

void KisLayerThumbnailCache::slotPreviewEnded(KisNodeSP node, bool committed)
{
    auto it = m_d->previews.find(node);
    if (it == m_d->previews.end()) return;

    if (committed) {
        // with Instant Preview the full-resolution filter runs only now;
        // keep the preview until its result arrives (or all is done)
        it->committed = true;
        m_d->fastUpdateCompressor.start();
    } else {
        releasePreview(node);
    }
}

void KisLayerThumbnailCache::releasePreview(KisNodeSP node)
{
    m_d->previews.remove(node);

    // make the regular thumbnail again from the full-resolution pixels
    auto it = m_d->cache.find(node);
    if (it != m_d->cache.end()) {
        it->seqNo = -1;
    }
    if (node && !m_d->addedNodes.contains(node)) {
        m_d->addKnown(node);
        m_d->addedNodes << node;
    }
    m_d->fastUpdateCompressor.start();
    if (m_d->image && m_d->taskGuard.isValid()) {
        m_d->taskGuard.trigger();
    }

    Q_EMIT sigLayerThumbnailUpdated(node);
}

#include "KisLayerThumbnailCache.moc"
