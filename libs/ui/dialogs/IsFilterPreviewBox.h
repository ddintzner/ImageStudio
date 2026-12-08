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

#include <kis_types.h>
#include <filter/kis_filter.h>

class QLabel;
class QToolButton;
class QTimer;
class KisViewManager;

/**
 * Photoshop-style preview box for Filter menu dialogs: a square view of
 * the layer with the filter applied, zoom -/+ with a percentage under it,
 * drag to pan (the original shows while the mouse is down), and a click on
 * the document while the dialog is open centres the box there.
 *
 * It filters a snapshot of the layer taken when the dialog opened, so the
 * on-canvas preview (which writes into the layer) never feeds back into it.
 */
class IsFilterPreviewBox : public QWidget
{
    Q_OBJECT
public:
    IsFilterPreviewBox(KisViewManager *view, KisNodeSP node, QWidget *parent = nullptr);
    ~IsFilterPreviewBox() override;

    //! Filter menu items get the box; Image > Adjustments items don't (PS).
    static bool wantsPreviewBox(KisFilterSP filter);

    void setFilter(KisFilterSP filter, KisFilterConfigurationSP config);
    void setConfiguration(KisFilterConfigurationSP config);

protected:
    bool eventFilter(QObject *o, QEvent *e) override;

private Q_SLOTS:
    void render();

private:
    class View;
    friend class View;
    void zoomBy(int step);
    void updateZoomLabel();
    void schedule();
    QRect sourceRect() const;

    KisViewManager *m_view;
    KisPaintDeviceSP m_source;
    KisFilterSP m_filter;
    KisFilterConfigurationSP m_config;
    QPointF m_center;
    int m_zoomIndex;
    View *m_box;
    QToolButton *m_minus;
    QToolButton *m_plus;
    QLabel *m_zoomLabel;
    QTimer *m_timer;
    QPointer<QWidget> m_canvasWidget;
    QImage m_original;
    QImage m_filtered;
    bool m_showOriginal = false;
};

#endif
