/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef IS_FIELDS_WIDGET_H
#define IS_FIELDS_WIDGET_H

#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QVBoxLayout>

#include <KisGlobalResourcesInterface.h>
#include <filter/kis_filter_configuration.h>
#include <kis_config_widget.h>
#include <widgets/IsPsValueField.h>

/// Shared by the PS filter dialogs of this plugin (IsPsFilters, IsBlurFilters).
namespace IsFields {


struct FieldSpec {
    QString key;
    QString label;
    QString unit;
    double min;
    double max;
    int decimals;
    double exponent;
    double def;
    bool slider;
};

struct ChoiceSpec {
    QString key;
    QString label;
    QStringList items;
    int def;
};

/// A PS filter dialog body made of value rows and an optional menu row.
class IsFieldsWidget : public KisConfigWidget
{
public:
    IsFieldsWidget(QWidget *parent, const QString &filterId,
                   const QList<FieldSpec> &fields, const QList<ChoiceSpec> &choices = {})
        : KisConfigWidget(parent)
        , m_filterId(filterId)
        , m_specs(fields)
        , m_choiceSpecs(choices)
    {
        QVBoxLayout *l = new QVBoxLayout(this);
        l->setContentsMargins(0, 0, 0, 0);
        l->setSpacing(10);
        for (const FieldSpec &f : fields) {
            IsPsValueField *w = new IsPsValueField(f.label, f.unit, f.min, f.max, f.decimals, f.exponent, this);
            w->setValue(f.def);
            w->setSliderVisible(f.slider);
            w->setLabelWidth(70);
            l->addWidget(w);
            m_fields << w;
            connect(w, &IsPsValueField::valueChanged, this, &KisConfigWidget::sigConfigurationItemChanged);
        }
        for (const ChoiceSpec &c : choices) {
            QHBoxLayout *row = new QHBoxLayout();
            QLabel *lab = new QLabel(c.label, this);
            lab->setMinimumWidth(70);
            lab->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
            QComboBox *combo = new QComboBox(this);
            combo->addItems(c.items);
            combo->setCurrentIndex(c.def);
            lab->setBuddy(combo);
            row->addWidget(lab);
            row->addWidget(combo);
            row->addStretch(1);
            l->addLayout(row);
            m_choices << combo;
            connect(combo, qOverload<int>(&QComboBox::currentIndexChanged), this,
                    [this](int) { Q_EMIT sigConfigurationItemChanged(); });
        }
        l->addStretch(1);
    }

    void setConfiguration(const KisPropertiesConfigurationSP config) override
    {
        for (int i = 0; i < m_specs.size(); ++i) {
            m_fields[i]->setValue(config->getDouble(m_specs[i].key, m_specs[i].def));
        }
        for (int i = 0; i < m_choiceSpecs.size(); ++i) {
            m_choices[i]->setCurrentIndex(config->getInt(m_choiceSpecs[i].key, m_choiceSpecs[i].def));
        }
    }

    KisPropertiesConfigurationSP configuration() const override
    {
        KisFilterConfigurationSP config = new KisFilterConfiguration(m_filterId, 1, KisGlobalResourcesInterface::instance());
        for (int i = 0; i < m_specs.size(); ++i) {
            const double v = m_fields[i]->value();
            if (m_specs[i].decimals == 0) config->setProperty(m_specs[i].key, qRound(v));
            else config->setProperty(m_specs[i].key, v);
        }
        for (int i = 0; i < m_choiceSpecs.size(); ++i) {
            config->setProperty(m_choiceSpecs[i].key, m_choices[i]->currentIndex());
        }
        return config;
    }

private:
    QString m_filterId;
    QList<FieldSpec> m_specs;
    QList<ChoiceSpec> m_choiceSpecs;
    QList<IsPsValueField *> m_fields;
    QList<QComboBox *> m_choices;
};

} // namespace IsFields

#endif
