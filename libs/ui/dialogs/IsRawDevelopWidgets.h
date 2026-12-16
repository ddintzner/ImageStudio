/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef IS_RAW_DEVELOP_WIDGETS_H
#define IS_RAW_DEVELOP_WIDGETS_H

// Widgets of the Raw Develop workspace (IsRawDevelopDialog). Internal.

#include <QImage>
#include <QLinearGradient>
#include <QPointer>
#include <QVector>
#include <QWidget>

#include <array>
#include <functional>

#include "IsDevelopEngine.h"

class QLineEdit;

/// Camera-Raw style slider: label and value on one line, a thin
/// (optionally coloured) track with a triangle knob under them.
class IsDevSlider : public QWidget
{
    Q_OBJECT
public:
    IsDevSlider(const QString &label, double min, double max, double def, int decimals, QWidget *parent = nullptr);

    double value() const { return m_value; }
    void setValue(double v);            //!< no signal
    void setDefault(double d) { m_default = d; }
    void setTrack(const QLinearGradient &g);   //!< stops 0..1 across the track
    void setLabel(const QString &label);

Q_SIGNALS:
    void valueChanged(double value);    //!< while dragging too
    void dragStarted(bool alt);
    void dragFinished();

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    void changeEvent(QEvent *e) override;

private:
    QRect trackRect() const;
    double valueAt(int x) const;
    void commit(double v);
    QString text(double v) const;

    QString m_label;
    double m_min, m_max, m_default, m_value;
    int m_decimals;
    bool m_hasTrack = false;
    QLinearGradient m_track;
    bool m_dragging = false;
    QLineEdit *m_edit;
};

/// Two-knob slider (Defringe hue ranges).
class IsDevRangeSlider : public QWidget
{
    Q_OBJECT
public:
    IsDevRangeSlider(const QString &label, double min, double max, QWidget *parent = nullptr);
    void setValues(double lo, double hi);
    double low() const { return m_lo; }
    double high() const { return m_hi; }
    void setTrack(const QLinearGradient &g) { m_track = g; update(); }
Q_SIGNALS:
    void rangeChanged(double lo, double hi);
    void dragFinished();
protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
private:
    QRect trackRect() const;
    QString m_label;
    double m_min, m_max, m_lo = 0, m_hi = 100;
    int m_drag = -1;
    QLinearGradient m_track;
};

/// RGB histogram with the two clipping-warning triangles.
class IsDevHistogram : public QWidget
{
    Q_OBJECT
public:
    explicit IsDevHistogram(QWidget *parent = nullptr);
    void setData(const std::array<std::array<int, 256>, 3> &h);
    void setWarnings(bool shadows, bool highlights);
    bool shadowsOn() const { return m_shOn; }
    bool highlightsOn() const { return m_hiOn; }
Q_SIGNALS:
    void warningsToggled(bool shadows, bool highlights);
protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
private:
    std::array<std::array<int, 256>, 3> m_h{};
    bool m_shOn = false, m_hiOn = false;
    bool m_shClip = false, m_hiClip = false;
    QColor m_shColor, m_hiColor;
};

/// Tone curve graph: shows the parametric curve (with split handles) or edits a point curve.
class IsDevCurveWidget : public QWidget
{
    Q_OBJECT
public:
    explicit IsDevCurveWidget(bool editable, QWidget *parent = nullptr);
    void setCurve(const std::vector<float> &values);            //!< display (parametric)
    void setPoints(const IsDevelop::Curve &pts, const QColor &c);  //!< editable (point)
    IsDevelop::Curve points() const { return m_pts; }
    void setHistogram(const std::array<int, 256> &lum);
    void setSplits(double s1, double s2, double s3);
    void setRegionHighlight(int region);   //!< -1 none, 0 shadows .. 3 highlights
Q_SIGNALS:
    void pointsChanged();
    void pointsEdited();      //!< mouse released
    void splitsChanged(double s1, double s2, double s3);
    void hoverValue(int input, int output);
protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    QSize sizeHint() const override { return QSize(260, 290); }
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int w) const override { return w + (m_editable ? 0 : 18); }
private:
    QRect graphRect() const;
    QPointF toWidget(double x, double y) const;   // 0..255 -> widget
    QPointF fromWidget(const QPointF &p) const;   // widget -> 0..255
    bool m_editable;
    std::vector<float> m_values;
    IsDevelop::Curve m_pts;
    QColor m_color = QColor(230, 230, 230);
    std::array<int, 256> m_lum{};
    double m_split[3] = {25, 50, 75};
    int m_dragPoint = -1, m_dragSplit = -1, m_selected = -1;
    int m_region = -1;
};

/// The preview: one or two panes (Before/After), zoom, tools, overlays.
class IsDevView : public QWidget
{
    Q_OBJECT
public:
    enum Tool { Zoom, Hand, WhiteBalance, Sampler, Targeted };
    enum Layout { Single, SideBySide, TopBottom, SplitLeftRight, SplitTopBottom, LayoutCount };

    explicit IsDevView(QWidget *parent = nullptr);

    void setImageSize(const QSize &full);
    QSize imageSize() const { return m_full; }
    //! whole-image renders (any size; drawn scaled)
    void setAfter(const QImage &img, const QImage &clipOverlay);
    void setBefore(const QImage &img);
    //! a sharper render of an area (full-size coordinates) for zoomed views
    void setRegion(const QRectF &fullRect, const QImage &after, const QImage &before, const QImage &clipOverlay);
    void clearRegion();
    void setShowBeforeOnly(bool on) { m_beforeOnly = on; update(); }

    void setTool(Tool t);
    Tool tool() const { return m_tool; }
    void setTemporaryTool(int t);   //!< -1 = none
    void setLayout(Layout l);
    Layout layoutMode() const { return m_layout; }

    //! 0 = fit in view
    void setZoom(double z);
    double zoom() const;            //!< effective zoom (screen px per image px, device independent)
    bool isFit() const { return m_fit; }
    void zoomBy(double factor, const QPointF &anchor = QPointF(-1, -1));
    //! visible part of the image (full-size coordinates), for the after pane
    QRectF visibleImageRect() const;
    double devicePixelZoom() const { return zoom() * devicePixelRatioF(); }

    void setSamplers(const QVector<QPointF> &pts);
    void setClipWarnings(bool sh, bool hi) { m_clipSh = sh; m_clipHi = hi; update(); }

Q_SIGNALS:
    void viewChanged();
    void hovered(const QPointF &imagePos, bool inside);
    void whiteBalanceClicked(const QPointF &imagePos);
    void samplerClicked(const QPointF &imagePos);
    void targetedStarted(const QPointF &imagePos);
    void targetedDragged(double delta);
    void targetedFinished();

protected:
    void paintEvent(QPaintEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
    void leaveEvent(QEvent *e) override;

private:
    QVector<QRect> panes() const;
    double fitZoom() const;
    QPointF toImage(const QPointF &w, const QRect &pane) const;
    QPointF toWidget(const QPointF &img, const QRect &pane) const;
    int paneAt(const QPointF &p) const;
    void clampCenter();
    void updateCursor();
    void drawImage(QPainter &p, const QRect &pane, bool before, const QRect &clip);
    Tool activeTool() const;

    QSize m_full;
    QImage m_after, m_before, m_clip;
    QRectF m_regionRect;
    QImage m_regionAfter, m_regionBefore, m_regionClip;
    bool m_beforeOnly = false;
    Tool m_tool = Zoom;
    int m_tempTool = -1;
    Layout m_layout = Single;
    bool m_fit = true;
    double m_zoom = 1;
    QPointF m_center;      // image point at the pane centre
    QPointF m_pressPos;
    QPointF m_pressCenter;
    bool m_panning = false, m_targeting = false;
    double m_splitPos = 0.5;
    bool m_draggingSplit = false;
    QVector<QPointF> m_samplers;
    bool m_clipSh = false, m_clipHi = false;
};

//! an icon drawn from a small SVG path set (our own line art), in the given colour
QIcon isDevIcon(const QString &name, const QColor &color = QColor(210, 210, 210));

#endif
