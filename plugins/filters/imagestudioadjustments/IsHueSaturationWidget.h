/*
 * ImageStudio: Photoshop-style Hue/Saturation settings (dialog and
 * Properties panel share this widget).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef IS_HUE_SATURATION_WIDGET_H
#define IS_HUE_SATURATION_WIDGET_H

#include <QPointer>
#include <QWidget>

#include <kis_config_widget.h>
#include <kis_types.h>

#include "IsAdjustmentFilters.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QToolButton;
class IsPsSlider;
class KisViewManager;

/// One H/S/L setting and, for colour ranges, its four hue points.
struct IsHueSatRange {
    int hue = 0;
    int saturation = 0;
    int lightness = 0;
    int pts[4] = {0, 0, 0, 0};
};

/**
 * The two colour bars (before on top, after below) and, when a colour
 * range is picked, the range slider between them: two bars set the range,
 * two triangles set the fall-off, the middle moves it all.
 */
class IsHueSatBars : public QWidget
{
    Q_OBJECT
public:
    explicit IsHueSatBars(QWidget *parent);

    void setState(const IsHueSatRange *ranges, int current, bool colorize, int cHue, int cSat, int cLight);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

Q_SIGNALS:
    void pointsChanged(int p0, int p1, int p2, int p3);

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;

private:
    qreal xForHue(qreal deg) const;      // left edge is cyan (180), red in the middle
    qreal degPerPixel() const;
    QRectF barRect(int which) const;     // 0 top, 1 bottom
    IsAdjustmentFilter::PixelOp *makeOp() const;

    IsHueSatRange m_ranges[IsHueSat::RangeCount];
    int m_current = 0;
    bool m_colorize = false;
    int m_cHue = 0, m_cSat = 25, m_cLight = 0;

    int m_drag = -1;                    // 0..3 a point, 4 whole range
    qreal m_pressX = 0;
    int m_pressPts[4] = {0, 0, 0, 0};
};

class IsHueSaturationWidget : public KisConfigWidget
{
    Q_OBJECT
public:
    IsHueSaturationWidget(QWidget *parent, KisPaintDeviceSP dev);
    ~IsHueSaturationWidget() override;

    void setConfiguration(const KisPropertiesConfigurationSP config) override;
    KisPropertiesConfigurationSP configuration() const override;
    void setView(KisViewManager *view) override;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void keyPressEvent(QKeyEvent *e) override;

private Q_SLOTS:
    void slotRangeChanged(int index);
    void slotSliderChanged();
    void slotColorizeToggled(bool on);
    void slotPointsChanged(int p0, int p1, int p2, int p3);
    void slotPickToolToggled(bool on);
    void slotPresetChanged(int index);

private:
    void syncControls();
    void markCustom();
    void setCanvasFilter(bool on);
    bool sampleHue(const QPointF &widgetPos, qreal *hueDeg, qreal *chroma) const;
    void pickRange(qreal hue, int mode); // 0 set, 1 add, 2 subtract

    KisPaintDeviceSP m_dev;
    QPointer<KisViewManager> m_view;
    QPointer<QWidget> m_canvasWidget;

    IsHueSatRange m_ranges[IsHueSat::RangeCount];
    int m_current = 0;
    bool m_colorize = false;
    int m_cHue = 0, m_cSat = 25, m_cLight = 0;

    QComboBox *m_preset = nullptr;
    QToolButton *m_onImage = nullptr;
    QComboBox *m_range = nullptr;
    IsPsSlider *m_hue = nullptr;
    IsPsSlider *m_sat = nullptr;
    IsPsSlider *m_light = nullptr;
    QCheckBox *m_colorizeBox = nullptr;
    QLabel *m_readoutLeft = nullptr;
    QLabel *m_readoutRight = nullptr;
    QToolButton *m_drop = nullptr;
    QToolButton *m_dropAdd = nullptr;
    QToolButton *m_dropSub = nullptr;
    IsHueSatBars *m_bars = nullptr;

    enum Pick { NoPick, PickOnImage, PickSet, PickAdd, PickSub };
    Pick m_pick = NoPick;
    bool m_onImageDragging = false;
    QPointF m_onImagePress;
    int m_onImageStart = 0;
    bool m_onImageHue = false;
};

#endif
