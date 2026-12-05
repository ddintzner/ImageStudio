/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "KisMoveOptionsBar.h"

#include "KisOptionsBarWidgets.h"

#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>

#include <klocalizedstring.h>

namespace {
// the target list, in the classic editor's order
enum Target { TargetGroup = 0, TargetLayer = 1 };
}

KisMoveOptionsBar::KisMoveOptionsBar(QWidget *parent)
    : QWidget(parent)
{
    QHBoxLayout *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);

    m_autoSelect = new QCheckBox(i18n("Auto-Select:"), this);
    m_autoSelect->setToolTip(i18n("Pick the layer or group under the cursor when you start dragging"));
    layout->addWidget(m_autoSelect);

    m_target = new QComboBox(this);
    m_target->addItem(i18n("Group"));
    m_target->addItem(i18n("Layer"));
    m_target->setCurrentIndex(TargetLayer);
    m_target->setFixedHeight(KisOptionsBar::ControlHeight - 2);
    m_target->setMinimumWidth(80);
    layout->addWidget(m_target);

    layout->addSpacing(4);
    layout->addWidget(KisOptionsBar::makeSeparator(this));
    layout->addSpacing(4);

    m_transformControls = new QCheckBox(i18n("Show Transform Controls"), this);
    m_transformControls->setToolTip(i18n("Show a box with handles around the active layer's content. "
                                         "Drag a handle to transform it."));
    m_transformControls->setChecked(true);
    layout->addWidget(m_transformControls);
    layout->addStretch(1);

    auto emitMode = [this]() { Q_EMIT moveModeChanged(moveMode()); };
    connect(m_autoSelect, &QCheckBox::clicked, this, emitMode);
    connect(m_target, qOverload<int>(&QComboBox::activated), this, emitMode);
    connect(m_transformControls, &QCheckBox::clicked, this, &KisMoveOptionsBar::showTransformControlsChanged);
}

int KisMoveOptionsBar::moveMode() const
{
    if (!m_autoSelect->isChecked()) return CurrentLayer;
    return m_target->currentIndex() == TargetGroup ? GroupUnderCursor : LayerUnderCursor;
}

void KisMoveOptionsBar::setMoveMode(int mode)
{
    // the target list keeps its last choice while Auto-Select is off
    m_autoSelect->setChecked(mode != CurrentLayer);
    if (mode == GroupUnderCursor) m_target->setCurrentIndex(TargetGroup);
    if (mode == LayerUnderCursor) m_target->setCurrentIndex(TargetLayer);
}

bool KisMoveOptionsBar::groupTarget() const
{
    return m_target->currentIndex() == TargetGroup;
}

void KisMoveOptionsBar::setGroupTarget(bool group)
{
    m_target->setCurrentIndex(group ? TargetGroup : TargetLayer);
}

void KisMoveOptionsBar::setShowTransformControls(bool on)
{
    m_transformControls->setChecked(on);
}
