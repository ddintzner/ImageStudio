/*
 *  SPDX-FileCopyrightText: 2023 Dmitry Kazakov <dimula73@gmail.com>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KISLAYERTHUMBNAILCACHE_H
#define KISLAYERTHUMBNAILCACHE_H

#include <kritaui_export.h>
#include <QScopedPointer>
#include <QObject>

#include "kis_types.h"

class KisIdleTasksManager;


class KRITAUI_EXPORT KisLayerThumbnailCache : public QObject
{
    Q_OBJECT
public:
    KisLayerThumbnailCache();
    ~KisLayerThumbnailCache();

    void setImage(KisImageSP image);
    void setIdleTaskManager(KisIdleTasksManager *manager);
    void setImage(KisImageSP image, KisIdleTasksManager *manager);
    void setMaxSize(int maxSize);
    int maxSize() const;

    QImage thumbnail(KisNodeSP node) const;

    void notifyNodeAdded(KisNodeSP node);
    void notifyNodeRemoved(KisNodeSP node);

    void startThumbnailsUpdate();

    void clear();

    /**
     * ImageStudio: the Layers thumbnail of a layer or mask follows a filter
     * dialog's preview, like the classic editor. With Instant Preview the
     * preview only changes the low-resolution copy; the full-resolution
     * pixels change after OK. Between Started and Ended the rows of \p node
     * show the thumbnail of the latest finished preview, and nothing reads
     * the pixels while the filter is writing them (that made the mask
     * thumbnail flicker, shrink into a corner and jump back).
     *
     * Started and Ended are called on the GUI thread (filter manager),
     * PreviewReady from the filter stroke's barrier job, when the preview
     * is complete and nothing else writes the pixels.
     */
    static void notifyFilterPreviewStarted(KisNodeSP node);
    static void notifyFilterPreviewReady(KisNodeSP node, int levelOfDetail);
    static void notifyFilterPreviewEnded(KisNodeSP node, bool committed);

    /// the preview thumbnail of an adjustment layer's own mask, or a null image
    QImage filterPreviewMaskThumbnail(KisNodeSP node) const;

Q_SIGNALS:
    void sigLayerThumbnailUpdated(KisNodeSP node);

private Q_SLOTS:
    void slotThumbnailGenerated(KisNodeSP node, int seqNo, int maxSize, const QImage &thumb);
    void slotFastUpdate();
    void slotPreviewStarted(KisNodeSP node);
    void slotPreviewThumbnail(KisNodeSP node, int levelOfDetail, int seqNo, const QImage &thumb);
    void slotPreviewEnded(KisNodeSP node, bool committed);
private:
    void releasePreview(KisNodeSP node);

    void setIdleTaskManagerImpl(KisIdleTasksManager *manager);

private:
    struct Private;
    QScopedPointer<Private> m_d;
};

#endif // KISLAYERTHUMBNAILCACHE_H
