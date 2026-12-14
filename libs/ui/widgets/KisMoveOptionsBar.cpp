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
#include <QFrame>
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

    // "...": the Align and Distribute pop-up, laid out like the classic one
    QToolButton *more = iconButton(this, "optionsbar_more", i18n("Align and Distribute"));
    more->setPopupMode(QToolButton::InstantPopup);
    more->setStyleSheet(QStringLiteral("QToolButton::menu-indicator { image: none; width: 0; }"));
    {
        QMenu *menu = new QMenu(more);
        QWidget *panel = new QWidget(menu);
        QGridLayout *grid = new QGridLayout(panel);
        grid->setContentsMargins(10, 8, 10, 10);
        grid->setHorizontalSpacing(4);
        grid->setVerticalSpacing(6);
        auto rule = [panel]() {
            QFrame *f = new QFrame(panel);
            f->setFrameShape(QFrame::HLine);
            f->setFrameShadow(QFrame::Plain);
            f->setStyleSheet(QStringLiteral("color: palette(dark);"));
            return f;
        };
        auto buttonRow = [this, panel, menu](const char *const icons[6], const QString tips[6], bool distribute) {
            QHBoxLayout *h = new QHBoxLayout();
            h->setSpacing(10);
            for (int i = 0; i < 6; ++i) {
                if (i == 3) h->addSpacing(28);
                QToolButton *b = iconButton(panel, icons[i], tips[i]);
                // the edges, in KisLayerAlign order (left, centers, right, top, middles, bottom)
                const int edge = distribute ? (i < 3 ? i + 3 : i - 3) : i;
                connect(b, &QToolButton::clicked, this, [this, menu, edge, distribute]() {
                    menu->close();
                    if (distribute) Q_EMIT distributeRequested(edge); else Q_EMIT alignRequested(edge);
                });
                h->addWidget(b);
            }
            h->addStretch(1);
            return h;
        };

        grid->addWidget(new QLabel(i18n("Align:"), panel), 0, 0, 1, 2);
        grid->addLayout(buttonRow(AlignIcons, alignTips, false), 1, 0, 1, 2);
        grid->addWidget(rule(), 2, 0, 1, 2);

        // the classic pop-up lists the vertical edges first, then the horizontal ones
        const char *const distributeIcons[6] = {"optionsbar_distribute_top", "optionsbar_distribute_vcenter", "optionsbar_distribute_bottom",
                                                "optionsbar_distribute_left", "optionsbar_distribute_hcenter", "optionsbar_distribute_right"};
        const QString distributeTips[6] = {i18n("Distribute top edges"), i18n("Distribute vertical centers"), i18n("Distribute bottom edges"),
                                           i18n("Distribute left edges"), i18n("Distribute horizontal centers"), i18n("Distribute right edges")};
        grid->addWidget(new QLabel(i18n("Distribute:"), panel), 3, 0, 1, 2);
        grid->addLayout(buttonRow(distributeIcons, distributeTips, true), 4, 0, 1, 2);
        grid->addWidget(rule(), 5, 0, 1, 2);

        // Distribute Spacing on the left, Align To on the right
        grid->addWidget(new QLabel(i18n("Distribute Spacing:"), panel), 6, 0);
        grid->addWidget(new QLabel(i18n("Align To:"), panel), 6, 1);
        QHBoxLayout *spacingRow = new QHBoxLayout();
        spacingRow->setSpacing(10);
        QToolButton *spaceV = iconButton(panel, "optionsbar_distribute_vertical", i18n("Distribute vertical spacing"));
        connect(spaceV, &QToolButton::clicked, this, [this, menu]() { menu->close(); Q_EMIT distributeSpacingRequested(false); });
        spacingRow->addWidget(spaceV);
        QToolButton *spaceH = iconButton(panel, "optionsbar_distribute_horizontal", i18n("Distribute horizontal spacing"));
        connect(spaceH, &QToolButton::clicked, this, [this, menu]() { menu->close(); Q_EMIT distributeSpacingRequested(true); });
        spacingRow->addWidget(spaceH);
        spacingRow->addStretch(1);
        grid->addLayout(spacingRow, 7, 0);
        m_alignTo = new QComboBox(panel);
        m_alignTo->addItem(i18n("Selection"));
        m_alignTo->addItem(i18n("Canvas"));
        m_alignTo->setMinimumWidth(120);
        m_alignTo->setToolTip(i18n("With no selection, Selection lines the layers up with each other"));
        connect(m_alignTo, qOverload<int>(&QComboBox::activated), this, [this](int i) { Q_EMIT alignToCanvasChanged(i == 1); });
        grid->addWidget(m_alignTo, 7, 1);
        grid->setColumnMinimumWidth(0, 170);

        QWidgetAction *wa = new QWidgetAction(menu);
        wa->setDefaultWidget(panel);
        menu->addAction(wa);
        more->setMenu(menu);
    }
    layout->addWidget(more);

    separator();

    // gear: hover and click settings, as in the classic editor (all on)
    QToolButton *gear = iconButton(this, "optionsbar_settings", i18n("Set additional Move tool options"));
    gear->setPopupMode(QToolButton::InstantPopup);
    {
        QMenu *menu = new QMenu(gear);
        const QString texts[3] = {i18n("Show layer bounds on hover"), i18n("Expand layer group on click"),
                                  i18n("Show hover bounds from Layers")};
        for (int i = 0; i < 3; ++i) {
            QAction *a = menu->addAction(texts[i]);
            a->setCheckable(true);
            a->setChecked(true);
            connect(a, &QAction::triggered, this, [this, i](bool on) { Q_EMIT gearOptionChanged(i, on); });
            m_gearOptions[i] = a;
        }
        gear->setMenu(menu);
    }
    layout->addWidget(gear);
    layout->addStretch(1);

    KisOptionsBar::makeListsDropDown(this);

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

void KisMoveOptionsBar::setAlignToCanvas(bool canvas)
{
    if (m_alignTo) m_alignTo->setCurrentIndex(canvas ? 1 : 0);
}

void KisMoveOptionsBar::setShowTransformControls(bool on)
{
    m_transformControls->setChecked(on);
}

void KisMoveOptionsBar::setGearOption(int option, bool on)
{
    if (option >= 0 && option < 3 && m_gearOptions[option]) m_gearOptions[option]->setChecked(on);
}
