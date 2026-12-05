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
class KisOptionsBarBrushTip;
class QFrame;
class QSlider;
class QSpinBox;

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
 * for the Quick Selection tool:
 *
 *   [New][Add][Subtract] | [brush v] | [ ] Sample All Layers [ ] Auto-Enhance |
 *   [Select Subject][v] | [Select and Mask...]
 *
 * and for the Object Selection tool:
 *
 *   [modes] | Mode: [Rectangle v] | [ ] Sample All Layers [x] Auto-Enhance
 *   [x] Object Subtract | [Select Subject][v] | [Select and Mask...]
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

    /// Quick Selection: brush picker, Sample All Layers, Auto-Enhance
    /// (New, Add and Subtract only; no Feather or Anti-alias)
    void setQuickVisible(bool visible);
    /// @p sizeControl 0 = Off, 1 = Pen Pressure, 2 = Stylus Wheel
    void setQuickOptions(qreal brushSize, int hardness, int spacing, int sizeControl,
                         bool sampleAllLayers, bool autoEnhance);
    /// Object Selection: Mode (Rectangle/Lasso), Sample All Layers,
    /// Auto-Enhance, Object Subtract
    void setObjectVisible(bool visible);
    void setObjectOptions(int objectMode, bool sampleAllLayers, bool autoEnhance, bool objectSubtract);
    /// shows the brush picker's pop-up (for previews)
    void showBrushPopup();

public Q_SLOTS:
    /// the Quick Selection brush size changed elsewhere ([ and ])
    void setQuickBrushSize(qreal px);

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
    void brushSizeChanged(qreal px);
    /// hardness and spacing in %, size control 0 Off / 1 Pen Pressure / 2 Stylus Wheel
    void brushSettingsChanged(int hardness, int spacing, int sizeControl);
    void autoEnhanceChanged(bool on);
    void objectModeChanged(int mode);   ///< 0 Rectangle, 1 Lasso
    void objectSubtractChanged(bool on);

private:
    void updateStyleFields();
    void emitStyle();
    void updateSmartGroup();
    void updateBrushTip();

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
    // Quick Selection and Object Selection
    bool m_quick {false};
    bool m_object {false};
    QWidget *m_smartGroup;
    KisOptionsBarBrushTip *m_brushTip;
    QFrame *m_brushPopup;
    QSlider *m_sizeSlider;
    QSpinBox *m_sizeSpin;
    QSlider *m_hardnessSlider;
    QSpinBox *m_hardnessSpin;
    QSlider *m_spacingSlider;
    QSpinBox *m_spacingSpin;
    QComboBox *m_sizeControl;
    QWidget *m_objectModeGroup;
    QComboBox *m_objectMode;
    QCheckBox *m_smartSampleAll;
    QCheckBox *m_autoEnhance;
    QCheckBox *m_objectSubtract;
    qreal m_ratio[2] {1.0, 1.0};
    qreal m_size[2] {64.0, 64.0};
};

#endif
