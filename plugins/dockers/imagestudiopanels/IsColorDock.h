/*
 * ImageStudio: dock for the Photoshop-style Color panel (Window > Color).
 * Keeps the panel in step with the canvas foreground and background
 * colors, and opens the color picker from the active color box.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef IS_COLOR_DOCK_H
#define IS_COLOR_DOCK_H

#include <QDockWidget>
#include <QPointer>

#include <kis_mainwindow_observer.h>
#include <kis_canvas2.h>

class IsColorPanel;
class KoColor;

class IsColorDock : public QDockWidget, public KisMainwindowObserver
{
    Q_OBJECT
public:
    IsColorDock();

    QString observerName() override { return "IsColorDock"; }
    void setViewManager(KisViewManager *kisview) override;
    void setCanvas(KoCanvasBase *canvas) override;
    void unsetCanvas() override;

private Q_SLOTS:
    void slotFgFromCanvas(const KoColor &c);
    void slotBgFromCanvas(const KoColor &c);
    void slotFgFromPanel(const QColor &c);
    void slotBgFromPanel(const QColor &c);
    void slotOpenPicker(bool background);
    void slotSaveSettings();
    void slotMaskTargeted(bool on);

private:
    QColor toQColor(const KoColor &c) const;
    KoColor fromQColor(const QColor &c) const;

    IsColorPanel *m_panel;
    QPointer<KisCanvas2> m_canvas;
    KisViewManager *m_view = nullptr;
    bool m_updating = false;
    // ImageStudio: the grey slider while a layer mask is targeted; the
    // user's own view comes back afterwards and is what gets saved
    bool m_maskView = false;
    int m_viewBeforeMask = 0;
};

#endif
