/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "IsArtboardDialog.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

#include <klocalizedstring.h>

#include "IsArtboards.h"
#include <kis_group_layer.h>

namespace {
QWidget *withUnit(QSpinBox *box, QWidget *parent)
{
    QWidget *w = new QWidget(parent);
    QHBoxLayout *l = new QHBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(6);
    l->addWidget(box);
    l->addWidget(new QLabel(i18nc("pixels unit", "px"), w));
    l->addStretch(1);
    return w;
}
}

IsArtboardDialog::IsArtboardDialog(Kind kind, const QString &name, const QSize &size, QWidget *parent)
    : QDialog(parent)
    , m_kind(kind)
{
    setWindowTitle(kind == Artboard ? i18n("New Artboard") : i18n("New Frame"));

    QHBoxLayout *outer = new QHBoxLayout(this);
    QFormLayout *form = new QFormLayout();
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);

    m_name = new QLineEdit(name, this);
    m_name->setMinimumWidth(170);
    form->addRow(i18n("Name:"), m_name);

    if (kind == Artboard) {
        m_preset = new QComboBox(this);
        Q_FOREACH (const IsArtboards::Preset &p, IsArtboards::presets()) {
            m_preset->addItem(p.name);
        }
        form->addRow(i18n("Set Artboard to Preset:"), m_preset);
    }

    m_width = new QSpinBox(this);
    m_height = new QSpinBox(this);
    for (QSpinBox *box : {m_width, m_height}) {
        box->setRange(1, 30000);
        box->setButtonSymbols(QAbstractSpinBox::NoButtons);
        box->setMinimumWidth(90);
    }
    m_width->setValue(qMax(1, size.width()));
    m_height->setValue(qMax(1, size.height()));
    form->addRow(i18n("Width:"), withUnit(m_width, this));
    form->addRow(i18n("Height:"), withUnit(m_height, this));
    outer->addLayout(form, 1);

    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                                     Qt::Vertical, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    outer->addWidget(buttons, 0, Qt::AlignTop);

    if (m_preset) {
        m_preset->setCurrentIndex(IsArtboards::presetIndex(QSize(m_width->value(), m_height->value())));
        connect(m_preset, qOverload<int>(&QComboBox::currentIndexChanged), this, &IsArtboardDialog::presetChosen);
        connect(m_width, qOverload<int>(&QSpinBox::valueChanged), this, &IsArtboardDialog::sizeEdited);
        connect(m_height, qOverload<int>(&QSpinBox::valueChanged), this, &IsArtboardDialog::sizeEdited);
    }
    m_name->selectAll();
    m_name->setFocus();
}

void IsArtboardDialog::presetChosen(int index)
{
    const IsArtboards::Preset p = IsArtboards::presets().value(index);
    if (p.width <= 0 || p.height <= 0) return;
    m_updating = true;
    m_width->setValue(p.width);
    m_height->setValue(p.height);
    m_updating = false;
}

void IsArtboardDialog::sizeEdited()
{
    if (m_updating || !m_preset) return;
    m_preset->blockSignals(true);
    m_preset->setCurrentIndex(IsArtboards::presetIndex(size()));
    m_preset->blockSignals(false);
}

QString IsArtboardDialog::name() const
{
    return m_name->text().trimmed();
}

QSize IsArtboardDialog::size() const
{
    return QSize(m_width->value(), m_height->value());
}

QString IsArtboardDialog::presetName() const
{
    if (!m_preset || m_preset->currentIndex() <= 0) return QString();
    return m_preset->currentText();
}
