/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef IS_FILTER_PREVIEW_BOX_H
#define IS_FILTER_PREVIEW_BOX_H

#include <QWidget>
#include <QImage>
#include <QPointer>

#include <memory>

#include <kis_types.h>
#include <filter/kis_filter.h>

class QLabel;
class QToolButton;
template <typename T> class QFutureWatcher;
class KisViewManager;

namespace IsFilterPreview {
struct State;
struct Result;
}

/**
 * Photoshop-style preview box for Filter menu dialogs: a square view of
 * the layer with the filter applied, zoom -/+ with a percentage under it,
 * drag to pan (the original shows while the mouse is down), and a click on
 * the document while the dialog is open centres the box there.
 *
 * Speed (Dec 2026): the box filters a private snapshot of the layer, never
 * the canvas, on a background thread, so dragging a slider never waits for
 * it. When it is zoomed out it filters a scaled-down copy of the snapshot
 * (built once, 1/2, 1/4, ... like the canvas's Instant Preview) instead of
 * the full-size layer, so a fit-to-box Twirl of a 24 MP photo warps about
 * 100k pixels per tick, not 24 million. Big full-size renders show a
 * quarter-size pass first.
 */
class IsFilterPreviewBox : public QWidget
{
    Q_OBJECT
public:
    IsFilterPreviewBox(KisViewManager *view, KisNodeSP node, QWidget *parent = nullptr);
    ~IsFilterPreviewBox() override;

    //! Filter menu items get the box; Image > Adjustments items don't (PS).
    static bool wantsPreviewBox(KisFilterSP filter);

    /**
     * PS's legacy filters that preview only in this box: no Preview
     * checkbox, nothing happens on the layer until OK (Distort, Pixelate,
     * Diffuse / Trace Contour / Wind, Fibers).
     */
    static bool previewsInDialogOnly(KisFilterSP filter);

    //! PS opens these zoomed to show the whole image (Twirl, Pinch, ...)
    static bool opensFitToBox(KisFilterSP filter);

    void setFilter(KisFilterSP filter, KisFilterConfigurationSP config);
    void setConfiguration(KisFilterConfigurationSP config);
    //! box-only filters get a wider box (Dk 2026-12-11); others stay PS-square
    void setWide(bool wide);

protected:
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    class View;
    friend class View;
    void zoomBy(int step);
    void setFit();
    void updateZoomLabel();
    void schedule();
    void pump();
    void onRenderDone();
    qreal zoom() const;
    //! the full-size image area the box shows (fractional)
    QRectF viewRect() const;
    int lodForZoom() const;
    void showOriginalNow();

    KisViewManager *m_view;
    std::shared_ptr<IsFilterPreview::State> m_state;
    KisFilterSP m_filter;
    KisFilterConfigurationSP m_config;
    QRect m_imageRect;
    QPointF m_center;
    int m_zoomIndex;
    bool m_fit = false;
    View *m_box;
    QToolButton *m_minus;
    QToolButton *m_plus;
    QLabel *m_zoomLabel;
    QPointer<QWidget> m_canvasWidget;

    // what is on screen: images cover m_shownRect (full-size coords)
    QImage m_original;
    QImage m_filtered;
    QRectF m_shownRect;
    bool m_showOriginal = false;

    // background rendering: newest request wins
    QFutureWatcher<IsFilterPreview::Result> *m_watcher;
    int m_generation = 0;
    int m_shownGeneration = -1;
    bool m_shownExact = false;
    bool m_running = false;
};

/**
 * The little picture PS draws next to Twirl, Pinch, Spherize and ZigZag:
 * a grid with the current settings applied, redrawn as the sliders move.
 */
class IsFilterDiagram : public QWidget
{
    Q_OBJECT
public:
    explicit IsFilterDiagram(QWidget *parent = nullptr);

    static bool wantsDiagram(KisFilterSP filter);

    void setFilter(KisFilterSP filter, KisFilterConfigurationSP config);

protected:
    void paintEvent(QPaintEvent *e) override;

private:
    void render();

    KisFilterSP m_filter;
    KisFilterConfigurationSP m_config;
    QImage m_image;
};

#endif
