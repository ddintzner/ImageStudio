/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef KIS_SELECTION_OPTIONS_BAR_H
#define KIS_SELECTION_OPTIONS_BAR_H

#include <QWidget>
#include <kritaui_export.h>

class QToolButton;
class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;
class KisOptionsBarField;

/**
 * ImageStudio: the options bar for the selection tools, laid out like the
 * classic editor's:
 *
 *   [New][Add][Subtract][Intersect] | Feather: [0 px] | [x] Anti-alias |
 *   Style: [Normal v] Width: [ ] <-> Height: [ ] | [Select and Mask...]
 *
 * and for the Magic Wand:
 *
 *   [modes] | Sample Size: [Point Sample v] Tolerance: [32] [x] Anti-alias
 *   [x] Contiguous [ ] Sample All Layers | [Select Subject][v] | [Select and Mask...]
 *
 * Plain Qt (plus the shared options bar fields) so a harness can preview
 * it. KisPaintopBox shows it in place of the painting controls while a
 * selection tool is active and wires it to the tool.
 */
class KRITAUI_EXPORT KisSelectionOptionsBar : public QWidget
{
    Q_OBJECT
public:
    enum Mode { New, Add, Subtract, Intersect };
    enum Style { Normal, FixedRatio, FixedSize };

    explicit KisSelectionOptionsBar(QWidget *parent = nullptr);

    void setMode(Mode mode);
    void setFeather(int px);
    void setAntiAlias(bool on);
    void setStyle(Style style, qreal width, qreal height);

    /// Anti-alias is greyed for the Rectangular Marquee, as in the classic editor
    void setAntiAliasAvailable(bool available);
    /// Style, Width and Height belong to the Rectangular and Elliptical Marquees
    void setStyleVisible(bool visible);
    void setSelectAndMaskAvailable(bool available);
    /// the Magic Wand's fields: Sample Size, Tolerance, Contiguous,
    /// Sample All Layers, Select Subject (Feather hides)
    void setWandVisible(bool visible);
    void setWandOptions(int sampleSize, int tolerance, bool contiguous, bool sampleAllLayers);

    Mode mode() const { return m_mode; }
    Style style() const { return m_style; }

Q_SIGNALS:
    void modeChanged(int mode);
    void featherChanged(int px);
    void antiAliasChanged(bool on);
    void styleChanged(int style, qreal width, qreal height);
    void selectAndMaskRequested();
    void sampleSizeChanged(int size);
    void toleranceChanged(int tolerance);
    void contiguousChanged(bool on);
    void sampleAllLayersChanged(bool on);

private:
    void updateStyleFields();
    void emitStyle();

    Mode m_mode {New};
    Style m_style {Normal};
    QToolButton *m_modeButtons[4];
    KisOptionsBarField *m_feather;
    QCheckBox *m_antiAlias;
    QWidget *m_styleGroup;
    QComboBox *m_styleCombo;
    KisOptionsBarField *m_width;
    KisOptionsBarField *m_height;
    QToolButton *m_swap;
    QPushButton *m_selectAndMask;
    QWidget *m_wandSampleGroup;
    QComboBox *m_sampleSize;
    KisOptionsBarField *m_tolerance;
    QWidget *m_wandChecks;
    QCheckBox *m_contiguous;
    QCheckBox *m_sampleAllLayers;
    QPushButton *m_selectSubject;
    qreal m_ratio[2] {1.0, 1.0};
    qreal m_size[2] {64.0, 64.0};
};

#endif
