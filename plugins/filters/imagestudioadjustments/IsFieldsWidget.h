/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef IS_FIELDS_WIDGET_H
#define IS_FIELDS_WIDGET_H

#include <QButtonGroup>
#include <QComboBox>
#include <QGroupBox>
#include <QRadioButton>

#include <functional>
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
    bool radio = false;   //!< PS-style group box of radio buttons instead of a menu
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
            if (c.radio) {
                QGroupBox *box = new QGroupBox(c.label, this);
                QVBoxLayout *bl = new QVBoxLayout(box);
                bl->setSpacing(4);
                QButtonGroup *group = new QButtonGroup(box);
                for (int i = 0; i < c.items.size(); ++i) {
                    QRadioButton *b = new QRadioButton(c.items[i], box);
                    group->addButton(b, i);
                    bl->addWidget(b);
                }
                if (group->button(c.def)) group->button(c.def)->setChecked(true);
                l->addWidget(box);
                m_get << [group]() { return group->checkedId(); };
                m_set << [group](int v) { if (group->button(v)) group->button(v)->setChecked(true); };
                connect(group, &QButtonGroup::idClicked, this, [this](int) { Q_EMIT sigConfigurationItemChanged(); });
                continue;
            }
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
            m_get << [combo]() { return combo->currentIndex(); };
            m_set << [combo](int v) { combo->setCurrentIndex(v); };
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
            m_set[i](config->getInt(m_choiceSpecs[i].key, m_choiceSpecs[i].def));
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
            config->setProperty(m_choiceSpecs[i].key, m_get[i]());
        }
        return config;
    }

protected:
    QVBoxLayout *mainLayout() const { return static_cast<QVBoxLayout *>(layout()); }

private:
    QString m_filterId;
    QList<FieldSpec> m_specs;
    QList<ChoiceSpec> m_choiceSpecs;
    QList<IsPsValueField *> m_fields;
    QList<std::function<int()>> m_get;
    QList<std::function<void(int)>> m_set;
};

} // namespace IsFields

#endif
