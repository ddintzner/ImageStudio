/*
 * ImageStudio: Photoshop-style Curves settings, used both in the Properties
 * panel (Curves adjustment layers) and in Image > Adjustments > Curves.
 *
 *  Preset:  [Default            v]
 *  [hand]   [RGB          v] [Auto]
 *  [black]  +-------------------------+
 *  [gray]   | histogram, grid, curve  |
 *  [white]  |                         |
 *  [point]  +-------------------------+
 *  [pencil]  ^ black / white point   ^
 *  [smooth]       Input: [  ]  Output: [  ]
 *  [clip]
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef IS_CURVES_WIDGET_H
#define IS_CURVES_WIDGET_H

#include <QPointer>
#include <QVector>
#include <QWidget>

#include <kis_config_widget.h>
#include <kis_cubic_curve.h>
#include <kis_paint_device.h>

#include "virtual_channel_info.h"

class QComboBox;
class QSpinBox;
class QToolButton;
class KisViewManager;

/// The graph: histogram behind a grid, the curve, its points, and the black
/// and white point sliders under the horizontal gradient.
class IsCurveGraph : public QWidget
{
    Q_OBJECT
public:
    enum Mode { PointMode, PencilMode };

    explicit IsCurveGraph(QWidget *parent = nullptr);

    void setCurve(const KisCubicCurve &curve);
    KisCubicCurve curve() const { return m_curve; }
    void setHistogram(const QVector<int> &bins);
    void setMode(Mode mode);
    Mode mode() const { return m_mode; }

    int selectedPoint() const { return m_selected; }
    void setSelectedPoint(int index);
    /// moves the selected point to x/y in 0..1; keeps the point order
    void moveSelectedPoint(qreal x, qreal y);
    /// shows where a sampled color falls on the curve (on-image adjust)
    void setMarker(qreal x);

    /// pencil mode: smooths the freehand curve
    void smoothPencil();

    /// the graph is a square fitted to the widget; these are the space it
    /// needs around the plot (gradient + gap on the left, the bottom
    /// gradient and the sliders below)
    static constexpr int kLeftMargin = 8;
    static constexpr int kRightMargin = 6;
    static constexpr int kBottomMargin = 24;
    static constexpr int kMinSide = 140;

    QSize sizeHint() const override { return QSize(270, 280); }
    QSize minimumSizeHint() const override
    {
        return QSize(kMinSide + kLeftMargin + kRightMargin, kMinSide + 1 + kBottomMargin);
    }

Q_SIGNALS:
    void curveChanged();
    void selectionChanged();

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;

private:
    QRectF plotRect() const;
    QPointF toPlot(const QPointF &unit) const;
    QPointF toUnit(const QPointF &widgetPos) const;
    int pointAt(const QPointF &widgetPos) const;
    QPolygonF sliderTriangle(bool white) const;
    void pencilTo(const QPointF &unit);
    void pencilToCurve();

    KisCubicCurve m_curve;
    QVector<int> m_hist;
    Mode m_mode = PointMode;
    int m_selected = -1;
    int m_dragging = -1;
    int m_draggingSlider = 0;  // 1 black, 2 white
    bool m_dragRemoves = false;
    qreal m_marker = -1.0;

    // pencil: 256 output values, -1 where not drawn yet
    QVector<qreal> m_pencil;
    QPointF m_lastPencil;
    bool m_pencilActive = false;
};

/// Lays out the graph and the Input/Output row under it like PS: the plot
/// is the largest square that fits the space (height or width, whichever
/// runs out first), centered, with Input/Output right under it.
class IsCurveGraphArea : public QWidget
{
public:
    IsCurveGraphArea(IsCurveGraph *graph, QWidget *io, QWidget *parent);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void resizeEvent(QResizeEvent *e) override;

private:
    void place();
    IsCurveGraph *m_graph;
    QWidget *m_io;
};

class IsCurvesConfigWidget : public KisConfigWidget
{
    Q_OBJECT
public:
    IsCurvesConfigWidget(QWidget *parent, KisPaintDeviceSP dev);
    ~IsCurvesConfigWidget() override;

    void setConfiguration(const KisPropertiesConfigurationSP config) override;
    KisPropertiesConfigurationSP configuration() const override;
    void setView(KisViewManager *view) override;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private Q_SLOTS:
    void slotChannelChanged(int index);
    void slotPresetChanged(int index);
    void slotCurveChanged();
    void slotSelectionChanged();
    void slotInputOutputEdited();
    void slotAuto();
    void slotPickToolToggled(bool on);

private:
    enum Pick { NoPick, PickBlack, PickGray, PickWhite, PickOnImage };

    QToolButton *toolButton(const QString &svg, const QString &tip, bool checkable);
    void buildChannelList();
    void computeHistograms();
    void showChannel(int vchannel);
    void resetToDefaults();
    void markCustom();
    void setCurves(const QList<KisCubicCurve> &curves);
    bool sampleAt(const QPointF &widgetPos, QVector<float> &values) const;
    void applyPick(Pick pick, const QVector<float> &values);
    void setCanvasFilter(bool on);
    int activeComboVChannel() const;

    KisPaintDeviceSP m_dev;
    QVector<VirtualChannelInfo> m_virtualChannels;
    QList<KisCubicCurve> m_curves;
    QVector<int> m_comboToVChannel;     // channel combo row -> virtual channel
    QVector<QVector<int>> m_histograms;  // per virtual channel
    int m_activeVChannel = 0;
    int m_allColorsVChannel = -1;
    bool m_blockPreset = false;

    QComboBox *m_preset;
    QComboBox *m_channel;
    IsCurveGraph *m_graph;
    QSpinBox *m_input;
    QSpinBox *m_output;
    QToolButton *m_onImage;
    QToolButton *m_dropBlack;
    QToolButton *m_dropGray;
    QToolButton *m_dropWhite;
    QToolButton *m_pointMode;
    QToolButton *m_pencilMode;
    QToolButton *m_smooth;
    QToolButton *m_clipWarning;

    KisViewManager *m_view = nullptr;
    QPointer<QWidget> m_canvasWidget;
    Pick m_pick = NoPick;
    bool m_onImageDragging = false;
    int m_onImagePoint = -1;
    qreal m_onImageStartY = 0.0;
    QPointF m_onImagePressPos;
};

#endif
