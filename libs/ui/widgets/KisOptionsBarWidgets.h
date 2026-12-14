/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_OPTIONS_BAR_WIDGETS_H
#define KIS_OPTIONS_BAR_WIDGETS_H

#include <functional>

#include <QFrame>
#include <QIcon>
#include <QLabel>
#include <QToolButton>
#include <QWidget>

#include "kritaui_export.h"

class KisPopupSliderField;
class QSlider;
class QMenu;
class QComboBox;
class QPainter;

/**
 * Building blocks of ImageStudio's options bar, the strip under the menus
 * that shows the active tool's settings, as in the classic desktop editor.
 * Plain Qt so they can be previewed without the rest of the app.
 */
namespace KisOptionsBar
{
/// Height of the bar's controls in pixels
constexpr int ControlHeight = 24;
/// Icon size for the bar's buttons
constexpr int IconSize = 20;
/// Value boxes (Opacity, Flow, ...): height, and width without the chevron
constexpr int FieldHeight = ControlHeight - 2;
constexpr int FieldWidth = 40;

/// A flat icon button; @p checkable buttons show a sunken frame when on
KRITAUI_EXPORT QToolButton *makeButton(QWidget *parent, const QIcon &icon, const QString &toolTip,
                                       bool checkable = false);

/// A thin vertical rule between groups of controls
KRITAUI_EXPORT QFrame *makeSeparator(QWidget *parent);

/**
 * Makes the drop-down lists under @p root open below their box, as in the
 * classic editor (above it only when there is no room below). Qt's Fusion
 * style instead pops the list up over the box so the current item sits on
 * it, which pushed a list whose current item is last (Auto-Select: Layer)
 * up over the menu bar. Safe to call again for lists added later.
 */
KRITAUI_EXPORT void makeListsDropDown(QWidget *root);

/// Paints the brush preset picker: tip thumbnail, size under it, chevron
KRITAUI_EXPORT void paintBrushTipButton(QPainter &p, QToolButton *button, const QImage &thumbnail, qreal size);

/// Size of the brush preset picker
constexpr int BrushTipWidth = 46;
constexpr int BrushTipHeight = ControlHeight + 10;
}

/**
 * "Label: [ value ][v]" as in the classic editor's options bar: a caption
 * that scrubs the value when dragged sideways, then the shared pop-up
 * slider field (KisPopupSliderField), the same one the Layers panel uses.
 * Fields the classic editor shows without a slider hide the chevron.
 */
class KRITAUI_EXPORT KisOptionsBarField : public QWidget
{
public:
    KisOptionsBarField(const QString &label, const QString &suffix, QWidget *parent = nullptr);

    void setRange(qreal min, qreal max);
    void setDecimals(int decimals);
    void setValue(qreal value);    ///< does not call onValueChanged
    qreal value() const;
    void setFieldWidth(int px);
    void setChevronVisible(bool visible);

    /// makes another widget (an icon in front of the field) scrub the value
    void setScrubLabel(QLabel *label);

    KisPopupSliderField *field() const { return m_field; }

    /// Called when the user changes the value
    std::function<void(qreal)> onValueChanged;

private:
    QLabel *m_label {nullptr};
    KisPopupSliderField *m_field {nullptr};
    qreal m_min {0};
    qreal m_max {100};
    int m_decimals {0};
    qreal m_lastValue {0};
    bool m_settingValue {false};
};

/**
 * The brush preset picker: the brush tip thumbnail with its size in pixels
 * under it and a chevron, as in the classic editor's options bar.
 */
class KRITAUI_EXPORT KisOptionsBarBrushTip : public QToolButton
{
public:
    explicit KisOptionsBarBrushTip(QWidget *parent = nullptr);

    void setThumbnail(const QImage &image);
    void setBrushSize(qreal px);

    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QImage m_thumbnail;
    qreal m_size {0};
};

#endif
