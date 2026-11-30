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
