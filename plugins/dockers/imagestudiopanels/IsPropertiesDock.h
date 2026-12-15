/*
 * ImageStudio: Photoshop-style Properties panel.
 *
 * One panel whose contents follow the selection, like Photoshop's:
 *  - no layer selected: Document (canvas size, mode, rulers, guides)
 *  - a layer: Transform, Align and Distribute, Quick Actions
 *  - an adjustment layer: its settings and the clip / view previous /
 *    reset / visibility / delete bar (replaces Krita's filter dialog)
 *  - a mask: Density, Feather, Refine and the mask bar
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef IS_PROPERTIES_DOCK_H
#define IS_PROPERTIES_DOCK_H

#include <QDockWidget>
#include <QPointer>
#include <QTimer>

#include <kis_mainwindow_observer.h>
#include <kis_canvas2.h>
#include <kis_types.h>

class QLabel;
class QMenu;
class QScrollArea;
class QSpinBox;
class QComboBox;
class QToolButton;
class QVBoxLayout;
class KisConfigWidget;
class IsTypeProperties;
class IsShapeProperties;
class IsAngleField;

class IsPropertiesDock : public QDockWidget, public KisMainwindowObserver
{
    Q_OBJECT
public:
    IsPropertiesDock();
    ~IsPropertiesDock() override;

    QString observerName() override { return "IsPropertiesDock"; }
    void setViewManager(KisViewManager *kisview) override;
    void setCanvas(KoCanvasBase *canvas) override;
    void unsetCanvas() override;

private Q_SLOTS:
    void slotNodeActivated(KisNodeSP node);
    void slotRefreshValues();
    void slotRequestRefresh();
    void slotFilterConfigChanged();
    void slotCommitFilterChange();
    void slotTransformEdited();
    void slotCanvasSizeEdited();

protected:
    void showEvent(QShowEvent *event) override;

private:
    enum Context { NoImage, Document, Layer, Adjustment, Mask };

    void rebuild();
    QWidget *buildDocument(QWidget *parent);
    QWidget *buildLayer(QWidget *parent);
    /// ImageStudio: W/H/X/Y, preset and background of an artboard
    QWidget *buildArtboard(QWidget *parent);
    QWidget *buildAdjustment(QWidget *parent);
    QWidget *buildMask(QWidget *parent, bool adjustmentMask = false);
    QWidget *section(QWidget *parent, const QString &key, const QString &title, QWidget *body,
                     QWidget *headerExtra = nullptr);
    /// ImageStudio: the angle field (rotates a pixel layer, sets an object's angle)
    void applyAngle(qreal degrees);
    /// ImageStudio: Reset Transform of an Embedded Object
    void resetObjectTransform();
    /// ImageStudio: exact layer bounds measured off the UI thread
    void requestBounds(const KisNodeList &nodes);
    void applyBounds(const QRect &bounds, int generation);
    /// ImageStudio: same key = the panel's widgets can be reused for the node
    QString layoutKey(KisNodeSP node) const;
    QWidget *bottomBar(QWidget *parent, const QList<QToolButton *> &buttons);
    QToolButton *barButton(QWidget *parent, const QString &icon, const QString &tip);
    void setHeader(const QString &icon, const QString &title);
    void setAdjustmentHeader(const QString &icon, const QString &title, bool maskActive);
    void setAdjustmentMaskActive(bool on);
    bool adjustmentMaskActive() const;
    bool eventFilter(QObject *watched, QEvent *event) override;
    void triggerAction(const QString &name);
    void align(int mode);
    void distribute(int mode);
    KisNodeList targetNodes() const;
    KisViewManager *view() const;

    QPointer<KisCanvas2> m_canvas;
    KisViewManager *m_viewManager = nullptr;
    KisNodeSP m_node;
    Context m_context = NoImage;

    QToolButton *m_headerIcon;
    QToolButton *m_headerMask;
    QLabel *m_headerTitle;
    QWidget *m_header;
    QScrollArea *m_scroll;
    QWidget *m_content = nullptr;
    QWidget *m_bottom = nullptr;
    QVBoxLayout *m_pageLayout;
    QMenu *m_panelMenu;

    // Layer: transform
    QSpinBox *m_w = nullptr, *m_h = nullptr, *m_x = nullptr, *m_y = nullptr;
    QToolButton *m_link = nullptr;
    IsAngleField *m_angle = nullptr;
    QToolButton *m_resetTransform = nullptr;
    int m_boundsGeneration = 0;
    QList<QToolButton *> m_alignButtons;

    // Type layer (ImageStudio)
    IsTypeProperties *m_type = nullptr;
    bool m_typeLayer = false;
    IsShapeProperties *m_shape = nullptr;
    bool m_shapeLayer = false;
    QRect m_bounds;

    // Document
    QSpinBox *m_canvasW = nullptr, *m_canvasH = nullptr;
    QLabel *m_resolution = nullptr;
    QComboBox *m_mode = nullptr, *m_depth = nullptr;

    // Adjustment
    KisConfigWidget *m_filterWidget = nullptr;
    KisFilterConfigurationSP m_configAtEditStart;
    KisFilterConfigurationSP m_previousConfig;
    QTimer m_commitTimer;
    QTimer m_refreshTimer;
    bool m_updating = false;
    QList<QMetaObject::Connection> m_imageConnections;
};

#endif
