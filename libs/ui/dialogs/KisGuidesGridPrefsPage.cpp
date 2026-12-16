/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "KisGuidesGridPrefsPage.h"

#include <QComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QPainter>
#include <QPixmap>
#include <QSpinBox>
#include <QVBoxLayout>

#include <klocalizedstring.h>

#include <KoColor.h>
#include <KoColorSpaceRegistry.h>
#include <kis_color_button.h>
#include <kis_signals_blocker.h>

#include "KisDocument.h"
#include "KisPart.h"
#include "kis_config.h"
#include "canvas/kis_grid_config.h"
#include "canvas/kis_guides_config.h"

namespace {
QIcon swatchIcon(const QColor &c)
{
    QPixmap pm(14, 14);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.fillRect(QRect(0, 0, 14, 14), QColor(0, 0, 0, 160));
    p.fillRect(QRect(1, 1, 12, 12), c);
    return QIcon(pm);
}
}

QList<KisGuidesGridPrefsPage::Preset> KisGuidesGridPrefsPage::guidePresets()
{
    // Same list and order as the classic desktop editor's guide colors.
    return {
        {i18n("Light Blue"),  QColor(98, 172, 255)},
        {i18n("Light Red"),   QColor(255, 104, 104)},
        {i18n("Green"),       QColor(74, 255, 74)},
        {i18n("Medium Blue"), QColor(41, 98, 255)},
        {i18n("Yellow"),      QColor(255, 255, 0)},
        {i18n("Magenta"),     QColor(255, 0, 255)},
        {i18n("Cyan"),        KisConfig::defaultGuidesColor()},
        {i18n("Light Gray"),  QColor(192, 192, 192)},
        {i18n("Black"),       QColor(0, 0, 0)},
    };
}

KisGuidesGridPrefsPage::ColorRow KisGuidesGridPrefsPage::makeColorRow(QWidget *parent)
{
    ColorRow row;
    row.preset = new QComboBox(parent);
    Q_FOREACH (const Preset &p, guidePresets()) {
        row.preset->addItem(swatchIcon(p.color), p.name, p.color);
    }
    row.preset->addItem(i18nc("guide color preset", "Custom..."));

    row.swatch = new KisColorButton(parent);
    row.swatch->setFixedSize(40, 22);

    const ColorRow r = row;
    connect(row.preset, qOverload<int>(&QComboBox::activated), this, [r](int index) {
        const QVariant v = r.preset->itemData(index);
        if (v.isValid()) {
            KisSignalsBlocker b(r.swatch);
            r.swatch->setColor(KoColor(v.value<QColor>(), KoColorSpaceRegistry::instance()->rgb8()));
        } else {
            r.swatch->click(); // "Custom..." opens the color picker
        }
    });
    connect(row.swatch, &KisColorButton::changed, this, [r](const KoColor &c) {
        setRowColor(r, c.toQColor());
    });
    return row;
}

void KisGuidesGridPrefsPage::setRowColor(const ColorRow &row, const QColor &color)
{
    KisSignalsBlocker b(row.preset, row.swatch);
    int index = row.preset->count() - 1; // Custom
    for (int i = 0; i < row.preset->count() - 1; ++i) {
        if (row.preset->itemData(i).value<QColor>().rgb() == color.rgb()) {
            index = i;
            break;
        }
    }
    row.preset->setCurrentIndex(index);
    row.swatch->setColor(KoColor(color, KoColorSpaceRegistry::instance()->rgb8()));
}

QColor KisGuidesGridPrefsPage::rowColor(const ColorRow &row)
{
    return row.swatch->color().toQColor();
}

static QHBoxLayout *hbox(QWidget *a, QWidget *b)
{
    QHBoxLayout *l = new QHBoxLayout();
    l->setContentsMargins(0, 0, 0, 0);
    l->addWidget(a);
    if (b) l->addWidget(b);
    l->addStretch(1);
    return l;
}

KisGuidesGridPrefsPage::KisGuidesGridPrefsPage(QWidget *parent)
    : QWidget(parent)
{
    QVBoxLayout *layout = new QVBoxLayout(this);

    // Guides
    QGroupBox *guidesBox = new QGroupBox(i18n("Guides"), this);
    QFormLayout *gf = new QFormLayout(guidesBox);
    m_guides = makeColorRow(guidesBox);
    m_guidesStyle = new QComboBox(guidesBox);
    m_guidesStyle->addItem(i18n("Lines"), int(KisGuidesConfig::LINE_SOLID));
    m_guidesStyle->addItem(i18n("Dashed Lines"), int(KisGuidesConfig::LINE_DASHED));
    gf->addRow(i18n("Color:"), hbox(m_guides.preset, m_guides.swatch));
    gf->addRow(i18n("Style:"), hbox(m_guidesStyle, nullptr));
    layout->addWidget(guidesBox);

    // Smart Guides
    QGroupBox *smartBox = new QGroupBox(i18n("Smart Guides"), this);
    QFormLayout *sf = new QFormLayout(smartBox);
    m_smartGuides = makeColorRow(smartBox);
    sf->addRow(i18n("Color:"), hbox(m_smartGuides.preset, m_smartGuides.swatch));
    layout->addWidget(smartBox);

    // Grid
    QGroupBox *gridBox = new QGroupBox(i18n("Grid"), this);
    QFormLayout *rf = new QFormLayout(gridBox);
    m_grid = makeColorRow(gridBox);
    m_gridStyle = new QComboBox(gridBox);
    m_gridStyle->addItem(i18n("Lines"), int(KisGridConfig::LINE_SOLID));
    m_gridStyle->addItem(i18n("Dashed Lines"), int(KisGridConfig::LINE_DASHED));
    m_gridStyle->addItem(i18n("Dots"), int(KisGridConfig::LINE_DOTTED));
    m_gridEvery = new QSpinBox(gridBox);
    m_gridEvery->setRange(2, 10000);
    m_gridEvery->setSuffix(i18n(" px"));
    m_gridSubdivisions = new QSpinBox(gridBox);
    m_gridSubdivisions->setRange(1, 100);
    rf->addRow(i18n("Color:"), hbox(m_grid.preset, m_grid.swatch));
    rf->addRow(i18n("Style:"), hbox(m_gridStyle, nullptr));
    rf->addRow(i18n("Gridline Every:"), hbox(m_gridEvery, nullptr));
    rf->addRow(i18n("Subdivisions:"), hbox(m_gridSubdivisions, nullptr));
    layout->addWidget(gridBox);

    layout->addStretch(1);

    load();
}

void KisGuidesGridPrefsPage::load(bool defaults)
{
    KisConfig cfg(true);

    setRowColor(m_guides, cfg.guidesColor(defaults));
    m_guidesStyle->setCurrentIndex(qMax(0, m_guidesStyle->findData(int(cfg.guidesLineStyle(defaults)))));
    setRowColor(m_smartGuides, cfg.smartGuidesColor(defaults));

    QColor grid = cfg.getGridMainColor(defaults);
    grid.setAlpha(255);
    setRowColor(m_grid, grid);
    m_gridStyle->setCurrentIndex(qMax(0, m_gridStyle->findData(int(cfg.getGridMainStyle(defaults)))));

    const int subdivisions = cfg.defaultGridSubdivision(defaults);
    const QPoint cell = cfg.getDefaultGridSpacing(defaults);
    m_gridSubdivisions->setValue(subdivisions);
    m_gridEvery->setValue(qMax(2, cell.x() * subdivisions));
}

void KisGuidesGridPrefsPage::apply()
{
    KisConfig cfg(false);

    const QColor guides = rowColor(m_guides);
    const int guidesStyle = m_guidesStyle->currentData().toInt();
    cfg.setGuidesColor(guides);
    cfg.setGuidesLineStyle(guidesStyle);
    cfg.setSmartGuidesColor(rowColor(m_smartGuides));

    QColor gridMain = rowColor(m_grid);
    QColor gridSub = gridMain;
    gridSub.setAlpha(110); // subdivisions are drawn fainter in the same color
    const int gridStyle = m_gridStyle->currentData().toInt();
    cfg.setGridMainColor(gridMain);
    cfg.setGridSubdivisionColor(gridSub);
    cfg.setGridMainStyle(gridStyle);
    cfg.setGridSubdivisionStyle(gridStyle);

    const int subdivisions = m_gridSubdivisions->value();
    const int cell = qMax(1, m_gridEvery->value() / subdivisions);
    cfg.setDefaultGridSubdivision(subdivisions);
    cfg.setDefaultGridSpacing(QPoint(cell, cell));

    // These are application preferences, so every open document follows them.
    Q_FOREACH (QPointer<KisDocument> doc, KisPart::instance()->documents()) {
        if (!doc) continue;

        KisGuidesConfig guidesConfig = doc->guidesConfig();
        guidesConfig.setGuidesColor(guides);
        guidesConfig.setGuidesLineType(KisGuidesConfig::LineTypeInternal(guidesStyle));
        doc->setGuidesConfig(guidesConfig);

        KisGridConfig gridConfig = doc->gridConfig();
        gridConfig.setColorMain(gridMain);
        gridConfig.setColorSubdivision(gridSub);
        gridConfig.setLineTypeMain(KisGridConfig::LineTypeInternal(gridStyle));
        gridConfig.setLineTypeSubdivision(KisGridConfig::LineTypeInternal(gridStyle));
        gridConfig.setSpacing(QPoint(cell, cell));
        gridConfig.setSubdivision(subdivisions);
        doc->setGridConfig(gridConfig);
    }
}
