/*
 * ImageStudio: Photoshop-style Adjustments panel.
 *
 * "Add an adjustment" with the 16 adjustment icons in Photoshop's
 * rows. One click adds an adjustment layer with default settings and
 * shows its settings in the Properties panel.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef IS_ADJUSTMENTS_DOCK_H
#define IS_ADJUSTMENTS_DOCK_H

#include <QDockWidget>
#include <QPointer>

#include <kis_mainwindow_observer.h>
#include <kis_canvas2.h>

class QMenu;
class QLabel;

class IsAdjustmentsDock : public QDockWidget, public KisMainwindowObserver
{
    Q_OBJECT
public:
    IsAdjustmentsDock();

    QString observerName() override { return "IsAdjustmentsDock"; }
    void setViewManager(KisViewManager *kisview) override;
    void setCanvas(KoCanvasBase *canvas) override;
    void unsetCanvas() override;

private:
    void addAdjustment(const QString &filterId);

    KisViewManager *m_view = nullptr;
    QPointer<KisCanvas2> m_canvas;
    QMenu *m_panelMenu;
    QLabel *m_title;
    bool m_addMaskByDefault = true;
};

#endif
