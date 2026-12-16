/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "IsExportPrefsPage.h"

#include <QCheckBox>
#include <QComboBox>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QRadioButton>
#include <QSpinBox>
#include <QVBoxLayout>

#include <klocalizedstring.h>

#include "IsExportActions.h"
#include "IsExportCore.h"

using namespace IsExport;

IsExportPrefsPage::IsExportPrefsPage(QWidget *parent)
    : QWidget(parent)
{
    QVBoxLayout *l = new QVBoxLayout(this);
    l->setContentsMargins(0, 0, 0, 0);
    QGroupBox *box = new QGroupBox(i18n("Quick Export"));
    QVBoxLayout *v = new QVBoxLayout(box);
    v->setSpacing(6);

    QHBoxLayout *formatRow = new QHBoxLayout();
    QLabel *fl = new QLabel(i18n("Quick Export Format:"));
    m_format = new QComboBox();
    for (int f = 0; f < FormatCount; ++f) m_format->addItem(formatName(f));
    m_format->setMinimumWidth(110);
    formatRow->addWidget(fl);
    formatRow->addWidget(m_format);
    formatRow->addStretch(1);
    v->addLayout(formatRow);

    m_transparency = new QCheckBox(i18n("Transparency"));
    m_smallerFile = new QCheckBox(i18n("Smaller File (8-bit)"));
    for (QCheckBox *c : {m_transparency, m_smallerFile}) {
        QHBoxLayout *h = new QHBoxLayout();
        h->addSpacing(24);
        h->addWidget(c);
        h->addStretch(1);
        v->addLayout(h);
    }
    m_qualityRow = new QWidget();
    QHBoxLayout *q = new QHBoxLayout(m_qualityRow);
    q->setContentsMargins(24, 0, 0, 0);
    q->addWidget(new QLabel(i18n("Quality:")));
    m_quality = new QSpinBox();
    m_quality->setRange(1, 100);
    m_quality->setSuffix(QStringLiteral("%"));
    q->addWidget(m_quality);
    q->addStretch(1);
    v->addWidget(m_qualityRow);

    m_ask = new QRadioButton(i18n("Ask where to export each time"));
    m_assets = new QRadioButton(i18n("Export files to an assets folder next to the current document"));
    m_assets->setToolTip(i18n("Files go in \"<document name>-assets\" beside the saved document. "
                              "Documents not saved yet still ask."));
    v->addWidget(m_ask);
    v->addWidget(m_assets);

    QHBoxLayout *metaRow = new QHBoxLayout();
    metaRow->addWidget(new QLabel(i18n("Metadata:")));
    m_metadata = new QComboBox();
    m_metadata->addItems({i18n("None"), i18n("Copyright and Contact Info")});
    metaRow->addWidget(m_metadata);
    metaRow->addStretch(1);
    v->addLayout(metaRow);

    m_srgb = new QCheckBox(i18n("Convert to sRGB"));
    v->addWidget(m_srgb);
    l->addWidget(box);

    connect(m_format, qOverload<int>(&QComboBox::currentIndexChanged), this, [this]() { updateVisibility(); });
    load();
}

void IsExportPrefsPage::updateVisibility()
{
    const int f = m_format->currentIndex();
    m_transparency->setVisible(f == PNG || f == GIF);
    m_smallerFile->setVisible(f == PNG);
    m_qualityRow->setVisible(f == JPG);
}

void IsExportPrefsPage::load(bool defaults)
{
    const IsExportActions::QuickExportPrefs p = defaults ? IsExportActions::QuickExportPrefs()
                                                         : IsExportActions::quickExportPrefs();
    m_format->setCurrentIndex(p.settings.format);
    m_transparency->setChecked(p.settings.transparency);
    m_smallerFile->setChecked(p.settings.smallerFile);
    m_quality->setValue(p.settings.quality);
    m_ask->setChecked(!p.assetsFolder);
    m_assets->setChecked(p.assetsFolder);
    m_metadata->setCurrentIndex(p.settings.copyrightMetadata ? 1 : 0);
    m_srgb->setChecked(p.settings.convertToSrgb);
    updateVisibility();
}

void IsExportPrefsPage::save()
{
    IsExportActions::QuickExportPrefs p;
    p.settings.format = m_format->currentIndex();
    p.settings.transparency = m_transparency->isChecked();
    p.settings.smallerFile = m_smallerFile->isChecked();
    p.settings.quality = m_quality->value();
    p.assetsFolder = m_assets->isChecked();
    p.settings.copyrightMetadata = m_metadata->currentIndex() == 1;
    p.settings.convertToSrgb = m_srgb->isChecked();
    IsExportActions::setQuickExportPrefs(p);
}
