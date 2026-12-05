/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "KisSelectionOptionsBar.h"

#include "KisOptionsBarWidgets.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QToolButton>

#include <kis_icon_utils.h>
#include <klocalizedstring.h>

KisSelectionOptionsBar::KisSelectionOptionsBar(QWidget *parent)
    : QWidget(parent)
{
    QHBoxLayout *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);

    auto separator = [this, layout]() {
        layout->addSpacing(4);
        layout->addWidget(KisOptionsBar::makeSeparator(this));
        layout->addSpacing(4);
    };

    // New / Add / Subtract / Intersect
    const char *icons[4] = {"optionsbar_sel_new", "optionsbar_sel_add",
                            "optionsbar_sel_subtract", "optionsbar_sel_intersect"};
    const QString tips[4] = {i18n("New selection"), i18n("Add to selection"),
                             i18n("Subtract from selection"), i18n("Intersect with selection")};
    QButtonGroup *group = new QButtonGroup(this);
    group->setExclusive(true);
    for (int i = 0; i < 4; i++) {
        m_modeButtons[i] = KisOptionsBar::makeButton(this, KisIconUtils::loadIcon(icons[i]), tips[i], true);
        group->addButton(m_modeButtons[i], i);
        layout->addWidget(m_modeButtons[i]);
    }
    m_modeButtons[New]->setChecked(true);
    connect(group, &QButtonGroup::idClicked, this, [this](int id) {
        m_mode = Mode(id);
        Q_EMIT modeChanged(id);
    });
    separator();

    // Magic Wand: Sample Size: [Point Sample v]  Tolerance: [32]
    m_wandSampleGroup = new QWidget(this);
    {
        QHBoxLayout *l = new QHBoxLayout(m_wandSampleGroup);
        l->setContentsMargins(0, 0, 0, 0);
        l->setSpacing(4);
        l->addWidget(new QLabel(i18n("Sample Size:"), m_wandSampleGroup));
        m_sampleSize = new QComboBox(m_wandSampleGroup);
        const int sizes[] = {1, 3, 5, 11, 31, 51, 101};
        for (int n : sizes) {
            m_sampleSize->addItem(n == 1 ? i18n("Point Sample") : i18n("%1 by %1 Average", n), n);
        }
        m_sampleSize->setFixedHeight(KisOptionsBar::ControlHeight - 2);
        m_sampleSize->setMinimumWidth(130);
        connect(m_sampleSize, qOverload<int>(&QComboBox::activated), this, [this](int index) {
            Q_EMIT sampleSizeChanged(m_sampleSize->itemData(index).toInt());
        });
        l->addWidget(m_sampleSize);
        l->addSpacing(6);
        m_tolerance = new KisOptionsBarField(i18n("Tolerance:"), QString(), m_wandSampleGroup);
        m_tolerance->setChevronVisible(false);
        m_tolerance->setRange(0, 255);
        m_tolerance->setDecimals(0);
        m_tolerance->setFieldWidth(44);
        m_tolerance->onValueChanged = [this](qreal v) { Q_EMIT toleranceChanged(qRound(v)); };
        l->addWidget(m_tolerance);
    }
    layout->addWidget(m_wandSampleGroup);
    m_wandSampleGroup->hide();

    m_feather = new KisOptionsBarField(i18n("Feather:"), i18n(" px"), this);
    m_feather->setRange(0, 250);
    m_feather->setChevronVisible(false);
    m_feather->onValueChanged = [this](qreal v) { Q_EMIT featherChanged(qRound(v)); };
    layout->addWidget(m_feather);
    layout->addSpacing(6);

    m_antiAlias = new QCheckBox(i18n("Anti-alias"), this);
    m_antiAlias->setChecked(true);
    connect(m_antiAlias, &QCheckBox::toggled, this, &KisSelectionOptionsBar::antiAliasChanged);
    layout->addWidget(m_antiAlias);

    m_wandChecks = new QWidget(this);
    {
        QHBoxLayout *l = new QHBoxLayout(m_wandChecks);
        l->setContentsMargins(0, 0, 0, 0);
        l->setSpacing(4);
        l->addSpacing(6);
        m_contiguous = new QCheckBox(i18n("Contiguous"), m_wandChecks);
        m_contiguous->setChecked(true);
        connect(m_contiguous, &QCheckBox::toggled, this, &KisSelectionOptionsBar::contiguousChanged);
        l->addWidget(m_contiguous);
        l->addSpacing(6);
        m_sampleAllLayers = new QCheckBox(i18n("Sample All Layers"), m_wandChecks);
        connect(m_sampleAllLayers, &QCheckBox::toggled, this, &KisSelectionOptionsBar::sampleAllLayersChanged);
        l->addWidget(m_sampleAllLayers);
        l->addSpacing(4);
        l->addWidget(KisOptionsBar::makeSeparator(m_wandChecks));
        l->addSpacing(4);
        // Select Subject needs a subject-detection model; not available yet
        m_selectSubject = new QPushButton(i18n("Select Subject"), m_wandChecks);
        m_selectSubject->setFixedHeight(KisOptionsBar::ControlHeight);
        m_selectSubject->setEnabled(false);
        m_selectSubject->setToolTip(i18n("Select Subject is not available yet"));
        l->addWidget(m_selectSubject);
        QToolButton *subjectMenu = new QToolButton(m_wandChecks);
        subjectMenu->setArrowType(Qt::DownArrow);
        subjectMenu->setFixedSize(KisOptionsBar::ControlHeight, KisOptionsBar::ControlHeight);
        subjectMenu->setEnabled(false);
        l->addWidget(subjectMenu);
    }
    layout->addWidget(m_wandChecks);
    m_wandChecks->hide();

    // Style: [Normal v]  Width: [ ] <-> Height: [ ]
    m_styleGroup = new QWidget(this);
    {
        QHBoxLayout *l = new QHBoxLayout(m_styleGroup);
        l->setContentsMargins(0, 0, 0, 0);
        l->setSpacing(4);
        l->addSpacing(4);
        l->addWidget(KisOptionsBar::makeSeparator(m_styleGroup));
        l->addSpacing(4);
        l->addWidget(new QLabel(i18n("Style:"), m_styleGroup));
        m_styleCombo = new QComboBox(m_styleGroup);
        m_styleCombo->addItem(i18n("Normal"));
        m_styleCombo->addItem(i18n("Fixed Ratio"));
        m_styleCombo->addItem(i18n("Fixed Size"));
        m_styleCombo->setFixedHeight(KisOptionsBar::ControlHeight - 2);
        m_styleCombo->setMinimumWidth(100);
        connect(m_styleCombo, qOverload<int>(&QComboBox::activated), this, [this](int index) {
            m_style = Style(index);
            updateStyleFields();
            emitStyle();
        });
        l->addWidget(m_styleCombo);
        l->addSpacing(6);

        m_width = new KisOptionsBarField(i18n("Width:"), QString(), m_styleGroup);
        m_width->setChevronVisible(false);
        m_width->setFieldWidth(52);
        m_width->onValueChanged = [this](qreal v) {
            (m_style == FixedSize ? m_size : m_ratio)[0] = v;
            emitStyle();
        };
        l->addWidget(m_width);

        m_swap = KisOptionsBar::makeButton(m_styleGroup, KisIconUtils::loadIcon("optionsbar_swap"),
                                           i18n("Swaps height and width"));
        connect(m_swap, &QToolButton::clicked, this, [this]() {
            qreal *pair = m_style == FixedSize ? m_size : m_ratio;
            std::swap(pair[0], pair[1]);
            updateStyleFields();
            emitStyle();
        });
        l->addWidget(m_swap);

        m_height = new KisOptionsBarField(i18n("Height:"), QString(), m_styleGroup);
        m_height->setChevronVisible(false);
        m_height->setFieldWidth(52);
        m_height->onValueChanged = [this](qreal v) {
            (m_style == FixedSize ? m_size : m_ratio)[1] = v;
            emitStyle();
        };
        l->addWidget(m_height);
    }
    layout->addWidget(m_styleGroup);
    separator();

    m_selectAndMask = new QPushButton(i18n("Select and Mask..."), this);
    m_selectAndMask->setFixedHeight(KisOptionsBar::ControlHeight);
    connect(m_selectAndMask, &QPushButton::clicked, this, &KisSelectionOptionsBar::selectAndMaskRequested);
    layout->addWidget(m_selectAndMask);

    updateStyleFields();
}

void KisSelectionOptionsBar::setMode(Mode mode)
{
    m_mode = mode;
    m_modeButtons[mode]->setChecked(true);
}

void KisSelectionOptionsBar::setFeather(int px)
{
    m_feather->setValue(px);
}

void KisSelectionOptionsBar::setAntiAlias(bool on)
{
    QSignalBlocker b(m_antiAlias);
    m_antiAlias->setChecked(on);
}

void KisSelectionOptionsBar::setStyle(Style style, qreal width, qreal height)
{
    m_style = style;
    if (style == FixedSize) {
        m_size[0] = width;
        m_size[1] = height;
    } else if (style == FixedRatio) {
        m_ratio[0] = width;
        m_ratio[1] = height;
    }
    m_styleCombo->setCurrentIndex(style);
    updateStyleFields();
}

void KisSelectionOptionsBar::setAntiAliasAvailable(bool available)
{
    m_antiAlias->setEnabled(available);
    if (!available) setAntiAlias(false);
}

void KisSelectionOptionsBar::setStyleVisible(bool visible)
{
    m_styleGroup->setVisible(visible);
}

void KisSelectionOptionsBar::setWandVisible(bool visible)
{
    m_wandSampleGroup->setVisible(visible);
    m_wandChecks->setVisible(visible);
    m_feather->setVisible(!visible);    // the wand bar has no Feather field
}

void KisSelectionOptionsBar::setWandOptions(int sampleSize, int tolerance, bool contiguous, bool sampleAllLayers)
{
    const QSignalBlocker b1(m_sampleSize), b2(m_contiguous), b3(m_sampleAllLayers);
    const int index = m_sampleSize->findData(sampleSize);
    m_sampleSize->setCurrentIndex(index >= 0 ? index : 0);
    m_tolerance->setValue(tolerance);
    m_contiguous->setChecked(contiguous);
    m_sampleAllLayers->setChecked(sampleAllLayers);
}

void KisSelectionOptionsBar::setSelectAndMaskAvailable(bool available)
{
    m_selectAndMask->setEnabled(available);
}

void KisSelectionOptionsBar::updateStyleFields()
{
    const bool on = m_style != Normal;
    m_width->setEnabled(on);
    m_height->setEnabled(on);
    m_swap->setEnabled(on);

    if (m_style == FixedSize) {
        m_width->setDecimals(0);
        m_height->setDecimals(0);
        m_width->setRange(1, 30000);
        m_height->setRange(1, 30000);
        m_width->setValue(m_size[0]);
        m_height->setValue(m_size[1]);
    } else {
        m_width->setDecimals(1);
        m_height->setDecimals(1);
        m_width->setRange(0.001, 1000);
        m_height->setRange(0.001, 1000);
        m_width->setValue(m_ratio[0]);
        m_height->setValue(m_ratio[1]);
    }
}

void KisSelectionOptionsBar::emitStyle()
{
    const qreal *pair = m_style == FixedSize ? m_size : m_ratio;
    Q_EMIT styleChanged(m_style, pair[0], pair[1]);
}
