/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "KisMoveOptionsBar.h"

#include "KisOptionsBarWidgets.h"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidgetAction>

#include <klocalizedstring.h>
#include <kis_icon_utils.h>

namespace {
// the target list, in the classic editor's order
enum Target { TargetGroup = 0, TargetLayer = 1 };

QToolButton *iconButton(QWidget *parent, const char *icon, const QString &tip)
{
    return KisOptionsBar::makeButton(parent, KisIconUtils::loadIcon(QLatin1String(icon)), tip);
}

const char *const AlignIcons[6] = {"optionsbar_align_left", "optionsbar_align_hcenter", "optionsbar_align_right",
                                   "optionsbar_align_top", "optionsbar_align_vcenter", "optionsbar_align_bottom"};
}

KisMoveOptionsBar::KisMoveOptionsBar(QWidget *parent)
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

    separator();

    m_transformControls = new QCheckBox(i18n("Show Transform Controls"), this);
    m_transformControls->setToolTip(i18n("Show a box with handles around the active layer's content. "
                                         "Drag a handle or an edge to scale, drag just outside to rotate."));
    m_transformControls->setChecked(true);
    layout->addWidget(m_transformControls);

    separator();

    // align left, horizontal centers, right, then distribute vertically
    const QString alignTips[6] = {i18n("Align left edges"), i18n("Align horizontal centers"), i18n("Align right edges"),
                                  i18n("Align top edges"), i18n("Align vertical centers"), i18n("Align bottom edges")};
    for (int i = 0; i < 3; ++i) {
        QToolButton *b = iconButton(this, AlignIcons[i], alignTips[i]);
        connect(b, &QToolButton::clicked, this, [this, i]() { Q_EMIT alignRequested(i); });
        layout->addWidget(b);
    }
    layout->addSpacing(6);
    QToolButton *distV = iconButton(this, "optionsbar_distribute_vertical", i18n("Distribute vertically"));
    connect(distV, &QToolButton::clicked, this, [this]() { Q_EMIT distributeSpacingRequested(false); });
    layout->addWidget(distV);

    separator();

    for (int i = 3; i < 6; ++i) {
        QToolButton *b = iconButton(this, AlignIcons[i], alignTips[i]);
        connect(b, &QToolButton::clicked, this, [this, i]() { Q_EMIT alignRequested(i); });
        layout->addWidget(b);
    }
    layout->addSpacing(6);
    QToolButton *distH = iconButton(this, "optionsbar_distribute_horizontal", i18n("Distribute horizontally"));
    connect(distH, &QToolButton::clicked, this, [this]() { Q_EMIT distributeSpacingRequested(true); });
    layout->addWidget(distH);

    separator();

    // "...": the Align and Distribute pop-up
    QToolButton *more = iconButton(this, "optionsbar_more", i18n("Align and Distribute"));
    more->setPopupMode(QToolButton::InstantPopup);
    more->setStyleSheet(QStringLiteral("QToolButton::menu-indicator { image: none; width: 0; }"));
    {
        QMenu *menu = new QMenu(more);
        QWidget *panel = new QWidget(menu);
        QVBoxLayout *v = new QVBoxLayout(panel);
        v->setContentsMargins(12, 10, 12, 10);
        v->setSpacing(6);
        auto row = [panel, v](const QString &title) {
            QLabel *label = new QLabel(title, panel);
            v->addWidget(label);
            QHBoxLayout *h = new QHBoxLayout();
            h->setSpacing(2);
            v->addLayout(h);
            return h;
        };
        QHBoxLayout *alignRow = row(i18n("Align:"));
        for (int i = 0; i < 6; ++i) {
            if (i == 3) alignRow->addSpacing(10);
            QToolButton *b = iconButton(panel, AlignIcons[i], alignTips[i]);
            connect(b, &QToolButton::clicked, this, [this, menu, i]() { menu->close(); Q_EMIT alignRequested(i); });
            alignRow->addWidget(b);
        }
        alignRow->addStretch(1);

        // the classic pop-up lists vertical edges first, then horizontal
        const int distributeOrder[6] = {3, 4, 5, 0, 1, 2};
        const QString distributeTips[6] = {i18n("Distribute left edges"), i18n("Distribute horizontal centers"),
                                           i18n("Distribute right edges"), i18n("Distribute top edges"),
                                           i18n("Distribute vertical centers"), i18n("Distribute bottom edges")};
        QHBoxLayout *distRow = row(i18n("Distribute:"));
        for (int k = 0; k < 6; ++k) {
            const int i = distributeOrder[k];
            if (k == 3) distRow->addSpacing(10);
            QToolButton *b = iconButton(panel, AlignIcons[i], distributeTips[i]);
            connect(b, &QToolButton::clicked, this, [this, menu, i]() { menu->close(); Q_EMIT distributeRequested(i); });
            distRow->addWidget(b);
        }
        distRow->addStretch(1);

        QHBoxLayout *spacingRow = row(i18n("Distribute Spacing:"));
        QToolButton *spaceV = iconButton(panel, "optionsbar_distribute_vertical", i18n("Distribute vertical spacing"));
        connect(spaceV, &QToolButton::clicked, this, [this, menu]() { menu->close(); Q_EMIT distributeSpacingRequested(false); });
        spacingRow->addWidget(spaceV);
        QToolButton *spaceH = iconButton(panel, "optionsbar_distribute_horizontal", i18n("Distribute horizontal spacing"));
        connect(spaceH, &QToolButton::clicked, this, [this, menu]() { menu->close(); Q_EMIT distributeSpacingRequested(true); });
        spacingRow->addWidget(spaceH);
        spacingRow->addStretch(1);

        QHBoxLayout *toRow = new QHBoxLayout();
        toRow->addWidget(new QLabel(i18n("Align To:"), panel));
        m_alignTo = new QComboBox(panel);
        m_alignTo->addItem(i18n("Selection"));
        m_alignTo->addItem(i18n("Canvas"));
        m_alignTo->setToolTip(i18n("With no selection, Selection lines the layers up with each other"));
        connect(m_alignTo, qOverload<int>(&QComboBox::activated), this, [this](int i) { Q_EMIT alignToCanvasChanged(i == 1); });
        toRow->addWidget(m_alignTo);
        toRow->addStretch(1);
        v->addSpacing(4);
        v->addLayout(toRow);

        QWidgetAction *wa = new QWidgetAction(menu);
        wa->setDefaultWidget(panel);
        menu->addAction(wa);
        more->setMenu(menu);
    }
    layout->addWidget(more);

    separator();

    // gear: more Move tool settings
    QToolButton *gear = iconButton(this, "optionsbar_settings", i18n("Set additional Move tool options"));
    gear->setPopupMode(QToolButton::InstantPopup);
    {
        QMenu *menu = new QMenu(gear);
        m_gearTransformControls = menu->addAction(i18n("Show Transform Controls"));
        m_gearTransformControls->setCheckable(true);
        m_gearTransformControls->setChecked(true);
        connect(m_gearTransformControls, &QAction::triggered, this, [this](bool on) {
            m_transformControls->setChecked(on);
            Q_EMIT showTransformControlsChanged(on);
        });
        QAction *hover = menu->addAction(i18n("Highlight Layer on Hover"));
        hover->setCheckable(true);
        hover->setEnabled(false);
        hover->setToolTip(i18n("Not available yet"));
        gear->setMenu(menu);
    }
    layout->addWidget(gear);
    layout->addStretch(1);

    KisOptionsBar::makeListsDropDown(this);

    auto emitMode = [this]() { Q_EMIT moveModeChanged(moveMode()); };
    connect(m_autoSelect, &QCheckBox::clicked, this, emitMode);
    connect(m_target, qOverload<int>(&QComboBox::activated), this, emitMode);
    connect(m_transformControls, &QCheckBox::clicked, this, [this](bool on) {
        m_gearTransformControls->setChecked(on);
        Q_EMIT showTransformControlsChanged(on);
    });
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

void KisMoveOptionsBar::setAlignToCanvas(bool canvas)
{
    if (m_alignTo) m_alignTo->setCurrentIndex(canvas ? 1 : 0);
}

void KisMoveOptionsBar::setShowTransformControls(bool on)
{
    m_transformControls->setChecked(on);
    if (m_gearTransformControls) m_gearTransformControls->setChecked(on);
}
