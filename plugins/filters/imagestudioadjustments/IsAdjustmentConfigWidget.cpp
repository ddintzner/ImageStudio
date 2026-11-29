/*
 * ImageStudio: generic settings widget for the Photoshop-style adjustments.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "IsAdjustmentConfigWidget.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QToolButton>

#include <klocalizedstring.h>

#include <KoColor.h>
#include <KisGlobalResourcesInterface.h>
#include <filter/kis_filter_configuration.h>
#include <filter/kis_filter_registry.h>
#include <kis_color_button.h>
#include <kis_slider_spin_box.h>

IsAdjustmentConfigWidget::IsAdjustmentConfigWidget(QWidget *parent, const IsAdjustmentFilter *filter)
    : KisConfigWidget(parent)
    , m_filterId(filter->id())
    , m_params(filter->params())
{
    QGridLayout *grid = new QGridLayout(this);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(8);
    grid->setVerticalSpacing(10);
    grid->setColumnStretch(1, 1);
    int row = 0;

    const QStringList pages = filter->pages();
    if (!pages.isEmpty()) {
        QLabel *l = new QLabel(filter->pagesLabel(), this);
        m_pageCombo = new QComboBox(this);
        m_pageCombo->addItems(pages);
        grid->addWidget(l, row, 0);
        grid->addWidget(m_pageCombo, row, 1);
        row++;
        connect(m_pageCombo, SIGNAL(currentIndexChanged(int)), SLOT(slotPageChanged(int)));
    }

    Q_FOREACH (const IsParam &p, m_params) {
        Row r;
        r.param = p;
        switch (p.type) {
        case IsParam::Header: {
            QLabel *l = new QLabel(p.label, this);
            QFont f = l->font();
            f.setBold(true);
            l->setFont(f);
            grid->addWidget(l, row, 0, 1, 2);
            r.widgets << l;
            break;
        }
        case IsParam::Int: {
            QLabel *l = new QLabel(p.label, this);
            KisSliderSpinBox *s = new KisSliderSpinBox(this);
            s->setRange(int(p.min), int(p.max));
            s->setValue(int(p.def));
            if (!p.suffix.isEmpty()) s->setSuffix(p.suffix);
            grid->addWidget(l, row, 0);
            grid->addWidget(s, row, 1);
            connect(s, SIGNAL(valueChanged(int)), SIGNAL(sigConfigurationItemChanged()));
            r.editor = s;
            r.widgets << l << s;
            break;
        }
        case IsParam::Double: {
            QLabel *l = new QLabel(p.label, this);
            KisDoubleSliderSpinBox *s = new KisDoubleSliderSpinBox(this);
            s->setRange(p.min, p.max, p.decimals);
            s->setValue(p.def);
            grid->addWidget(l, row, 0);
            grid->addWidget(s, row, 1);
            connect(s, SIGNAL(valueChanged(double)), SIGNAL(sigConfigurationItemChanged()));
            r.editor = s;
            r.widgets << l << s;
            break;
        }
        case IsParam::Bool: {
            QCheckBox *c = new QCheckBox(p.label, this);
            c->setChecked(p.def != 0);
            grid->addWidget(c, row, 0, 1, 2);
            connect(c, SIGNAL(toggled(bool)), SIGNAL(sigConfigurationItemChanged()));
            r.editor = c;
            r.widgets << c;
            break;
        }
        case IsParam::Combo: {
            QLabel *l = new QLabel(p.label, this);
            QComboBox *c = new QComboBox(this);
            c->addItems(p.items);
            c->setCurrentIndex(int(p.def));
            grid->addWidget(l, row, 0);
            grid->addWidget(c, row, 1);
            connect(c, SIGNAL(currentIndexChanged(int)), SIGNAL(sigConfigurationItemChanged()));
            r.editor = c;
            r.widgets << l << c;
            break;
        }
        case IsParam::Color: {
            QLabel *l = new QLabel(p.label, this);
            KisColorButton *b = new KisColorButton(this);
            KoColor kc;
            kc.fromQColor(p.defColor);
            b->setColor(kc);
            grid->addWidget(l, row, 0);
            grid->addWidget(b, row, 1, Qt::AlignLeft);
            connect(b, SIGNAL(changed(KoColor)), SIGNAL(sigConfigurationItemChanged()));
            r.editor = b;
            r.widgets << l << b;
            break;
        }
        case IsParam::File: {
            QLabel *l = new QLabel(p.label, this);
            QWidget *box = new QWidget(this);
            QHBoxLayout *h = new QHBoxLayout(box);
            h->setContentsMargins(0, 0, 0, 0);
            QLineEdit *e = new QLineEdit(box);
            e->setPlaceholderText(i18n("Load 3D LUT..."));
            QToolButton *browse = new QToolButton(box);
            browse->setText(QStringLiteral("..."));
            browse->setProperty("isFilter", p.items.value(0));
            browse->setProperty("isEdit", QVariant::fromValue<QObject *>(e));
            h->addWidget(e, 1);
            h->addWidget(browse);
            grid->addWidget(l, row, 0);
            grid->addWidget(box, row, 1);
            connect(e, SIGNAL(editingFinished()), SIGNAL(sigConfigurationItemChanged()));
            connect(browse, SIGNAL(clicked()), SLOT(slotBrowse()));
            r.editor = e;
            r.widgets << l << box;
            break;
        }
        }
        m_rows << r;
        row++;
    }
    grid->setRowStretch(row, 1);

    if (m_pageCombo) slotPageChanged(0);
}

IsAdjustmentConfigWidget::~IsAdjustmentConfigWidget()
{
}

void IsAdjustmentConfigWidget::slotPageChanged(int page)
{
    for (const Row &r : qAsConst(m_rows)) {
        const bool visible = r.param.page < 0 || r.param.page == page;
        for (QWidget *w : r.widgets) w->setVisible(visible);
    }
}

void IsAdjustmentConfigWidget::slotBrowse()
{
    QObject *btn = sender();
    if (!btn) return;
    QLineEdit *e = qobject_cast<QLineEdit *>(btn->property("isEdit").value<QObject *>());
    if (!e) return;
    const QString file = QFileDialog::getOpenFileName(this, i18n("Load 3D LUT"),
                                                      QFileInfo(e->text()).absolutePath(),
                                                      btn->property("isFilter").toString());
    if (!file.isEmpty()) {
        e->setText(file);
        Q_EMIT sigConfigurationItemChanged();
    }
}

void IsAdjustmentConfigWidget::setConfiguration(const KisPropertiesConfigurationSP config)
{
    if (!config) return;
    for (const Row &r : qAsConst(m_rows)) {
        const IsParam &p = r.param;
        if (!r.editor) continue;
        r.editor->blockSignals(true);
        switch (p.type) {
        case IsParam::Int:
            static_cast<KisSliderSpinBox *>(r.editor)->setValue(config->getInt(p.key, int(p.def)));
            break;
        case IsParam::Double:
            static_cast<KisDoubleSliderSpinBox *>(r.editor)->setValue(config->getDouble(p.key, p.def));
            break;
        case IsParam::Bool:
            static_cast<QCheckBox *>(r.editor)->setChecked(config->getBool(p.key, p.def != 0));
            break;
        case IsParam::Combo:
            static_cast<QComboBox *>(r.editor)->setCurrentIndex(config->getInt(p.key, int(p.def)));
            break;
        case IsParam::Color: {
            KoColor d;
            d.fromQColor(p.defColor);
            static_cast<KisColorButton *>(r.editor)->setColor(config->getColor(p.key, d));
            break;
        }
        case IsParam::File:
            static_cast<QLineEdit *>(r.editor)->setText(config->getString(p.key));
            break;
        case IsParam::Header:
            break;
        }
        r.editor->blockSignals(false);
    }
}

KisPropertiesConfigurationSP IsAdjustmentConfigWidget::configuration() const
{
    KisFilterSP filter = KisFilterRegistry::instance()->get(m_filterId);
    KisFilterConfigurationSP config = filter
        ? filter->factoryConfiguration(KisGlobalResourcesInterface::instance())
        : KisFilterConfigurationSP(new KisFilterConfiguration(m_filterId, 0, KisGlobalResourcesInterface::instance()));

    for (const Row &r : qAsConst(m_rows)) {
        const IsParam &p = r.param;
        if (!r.editor) continue;
        switch (p.type) {
        case IsParam::Int:
            config->setProperty(p.key, static_cast<KisSliderSpinBox *>(r.editor)->value());
            break;
        case IsParam::Double:
            config->setProperty(p.key, static_cast<KisDoubleSliderSpinBox *>(r.editor)->value());
            break;
        case IsParam::Bool:
            config->setProperty(p.key, static_cast<QCheckBox *>(r.editor)->isChecked());
            break;
        case IsParam::Combo:
            config->setProperty(p.key, static_cast<QComboBox *>(r.editor)->currentIndex());
            break;
        case IsParam::Color: {
            QVariant v;
            v.setValue(static_cast<KisColorButton *>(r.editor)->color());
            config->setProperty(p.key, v);
            break;
        }
        case IsParam::File:
            config->setProperty(p.key, static_cast<QLineEdit *>(r.editor)->text());
            break;
        case IsParam::Header:
            break;
        }
    }
    return config;
}
