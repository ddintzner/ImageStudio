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

class QLineEdit;
class QSlider;
class QMenu;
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

/// A flat icon button; @p checkable buttons show a sunken frame when on
KRITAUI_EXPORT QToolButton *makeButton(QWidget *parent, const QIcon &icon, const QString &toolTip,
                                       bool checkable = false);

/// A thin vertical rule between groups of controls
KRITAUI_EXPORT QFrame *makeSeparator(QWidget *parent);

/// Paints the brush preset picker: tip thumbnail, size under it, chevron
KRITAUI_EXPORT void paintBrushTipButton(QPainter &p, QToolButton *button, const QImage &thumbnail, qreal size);

/// Size of the brush preset picker
constexpr int BrushTipWidth = 46;
constexpr int BrushTipHeight = ControlHeight + 10;
}

/**
 * "Label: [ value ][v]" as in the classic editor's options bar: the label
 * scrubs the value when dragged sideways, the field takes typed values and
 * the chevron opens a pop-up slider.
 */
class KRITAUI_EXPORT KisOptionsBarField : public QWidget
{
public:
    KisOptionsBarField(const QString &label, const QString &suffix, QWidget *parent = nullptr);

    void setRange(qreal min, qreal max);
    void setDecimals(int decimals);
    void setValue(qreal value);    ///< does not call onValueChanged
    qreal value() const { return m_value; }
    void setFieldWidth(int px);

    /// Called when the user changes the value
    std::function<void(qreal)> onValueChanged;

    /// Called on the label when it is dragged, so the label can scrub
    void scrubBy(int dx);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void commit(qreal value);
    void syncText();
    void showSlider();

    QLabel *m_label {nullptr};
    QLineEdit *m_edit {nullptr};
    QToolButton *m_chevron {nullptr};
    QString m_suffix;
    qreal m_min {0};
    qreal m_max {100};
    qreal m_value {0};
    int m_decimals {0};
    int m_scrubX {0};
    bool m_scrubbing {false};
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
