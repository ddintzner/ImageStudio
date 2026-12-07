/*
 * ImageStudio: generic settings widget for the Photoshop-style adjustments.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef IS_ADJUSTMENT_CONFIG_WIDGET_H
#define IS_ADJUSTMENT_CONFIG_WIDGET_H

#include <kis_config_widget.h>
#include <QHash>
#include <QVector>

#include "IsAdjustmentFilters.h"

class QComboBox;
class QWidget;
class QDoubleSpinBox;

/**
 * Photoshop's adjustment slider row: the label on the left and the value
 * box on the right, with a thin track under them and a triangle handle.
 * The track can show a gradient (e.g. black to red for Reds).
 */
class IsPsSlider : public QWidget
{
    Q_OBJECT
public:
    IsPsSlider(const QString &label, double min, double max, int decimals,
               const QString &suffix, const QVector<QColor> &track, QWidget *parent);

    double value() const { return m_value; }
    void setValue(double v);
    void setRange(double min, double max);
    void setTrack(const QVector<QColor> &track);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

Q_SIGNALS:
    void valueChanged(double value);

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;

private:
    QRectF trackRect() const;
    void setFromX(qreal x);

    QString m_label;
    double m_min, m_max, m_value;
    QVector<QColor> m_track;
    QDoubleSpinBox *m_box;
    bool m_dragging = false;
};


class IsAdjustmentConfigWidget : public KisConfigWidget
{
    Q_OBJECT
public:
    IsAdjustmentConfigWidget(QWidget *parent, const IsAdjustmentFilter *filter);
    ~IsAdjustmentConfigWidget() override;

    void setConfiguration(const KisPropertiesConfigurationSP config) override;
    KisPropertiesConfigurationSP configuration() const override;

private Q_SLOTS:
    void slotPageChanged(int page);
    void slotBrowse();

private:
    struct Row {
        IsParam param;
        QWidget *editor = nullptr;
        QList<QWidget *> widgets; // everything on the row, for page switching
    };

    QString m_filterId;
    QVector<IsParam> m_params;
    QVector<Row> m_rows;
    QComboBox *m_pageCombo = nullptr;
    bool m_blockSignals = false;
};

#endif
