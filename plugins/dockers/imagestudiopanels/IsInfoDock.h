/*
 * ImageStudio: Photoshop-style Info panel.
 *
 * Shows the colour under the pointer in two readouts, the pointer
 * position, the size of the selection and document status, laid out
 * like Photoshop's Info panel, with the same eyedropper and units
 * pop-up menus and a Panel Options dialog.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef IS_INFO_DOCK_H
#define IS_INFO_DOCK_H

#include <QDockWidget>
#include <QPointer>
#include <QPointF>
#include <QTimer>

#include <kis_mainwindow_observer.h>
#include <kis_canvas2.h>
#include <kis_types.h>

class QLabel;
class QMenu;
class QToolButton;
class KoColor;
class KisSignalAutoConnectionsStore;

class IsInfoDock : public QDockWidget, public KisMainwindowObserver
{
    Q_OBJECT
public:
    enum Readout { Actual = 0, Proof, Grayscale, RGB, Web, HSB, CMYK, Lab, TotalInk, Opacity };
    enum Units { Pixels = 0, Inches, Centimeters, Millimeters, Points, Picas, Percent };
    enum StatusItem {
        DocSizes = 0x1, DocProfile = 0x2, DocDimensions = 0x4, MeasurementScale = 0x8,
        ScratchSizes = 0x10, Efficiency = 0x20, Timing = 0x40, CurrentTool = 0x80
    };

    IsInfoDock();
    ~IsInfoDock() override;

    QString observerName() override { return "IsInfoDock"; }
    void setViewManager(KisViewManager *kisview) override;
    void setCanvas(KoCanvasBase *canvas) override;
    void unsetCanvas() override;

private Q_SLOTS:
    void slotPointerMoved(const QPointF &documentPos);
    void slotSelectionChanged();
    void slotImageChanged();
    void slotUpdateStatus();
    void slotToolChanged();
    void slotMarqueeChanged(const QRectF &imageRect);
    void slotPanelOptions();

protected:
    void showEvent(QShowEvent *event) override;

private:
    QMenu *createReadoutMenu(int which);
    QMenu *createUnitsMenu();
    void loadSettings();
    void saveSettings();
    void updateReadout(int which, const KoColor *color);
    void updateLabels();
    QString formatLength(double px, bool horizontal) const;
    QString unitSuffix() const;

    QPointer<KisCanvas2> m_canvas;
    KisViewManager *m_view = nullptr;

    QToolButton *m_readoutButton[2];
    QLabel *m_readoutLetters[2];
    QLabel *m_readoutValues[2];
    QLabel *m_bitsLabel;
    QToolButton *m_unitsButton;
    QLabel *m_xyValues;
    QLabel *m_whValues;
    QLabel *m_statusLabel;
    QLabel *m_hintLabel;
    QMenu *m_panelMenu;

    int m_readout[2] = {Actual, HSB};
    int m_bits = 8;
    int m_units = Pixels;
    int m_status = DocSizes;
    bool m_showHints = false;

    QPointF m_lastPos;
    bool m_hasPos = false;
    QMetaObject::Connection m_marqueeConnection;
    QTimer m_statusTimer;
    QTimer m_pointerTimer;
    QPointF m_pendingPos;
    QList<QMetaObject::Connection> m_canvasConnections;
};

#endif
