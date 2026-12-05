/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_SELECT_AND_MASK_DIALOG_H
#define KIS_SELECT_AND_MASK_DIALOG_H

#include <QDialog>
#include <QImage>
#include <functional>

#include "KisSelectAndMaskRefiner.h"
#include "kritaui_export.h"

class QAbstractButton;
class QButtonGroup;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QSlider;
class QSpinBox;
class QTimer;
class QToolButton;
class KisSelectAndMaskCanvas;

/**
 * Select > Select and Mask (Ctrl+Alt+R): the workspace that takes over the
 * window, like the classic editor's. Tools on the left (Quick Selection and
 * Object Selection greyed until those tools exist, Refine Edge Brush, Brush,
 * Lasso, Hand, Zoom), the tool's options on top, Properties on the right.
 *
 * Works on a preview-sized copy of the layer; the caller renders the result
 * at full size from params() and edits().
 */
class KRITAUI_EXPORT KisSelectAndMaskDialog : public QDialog
{
    Q_OBJECT
public:
    enum ViewMode { OnionSkin = 0, MarchingAnts, Overlay, OnBlack, OnWhite, BlackAndWhite, OnLayers, ViewModeCount };
    enum Output { OutSelection = 0, OutLayerMask, OutNewLayer, OutNewLayerWithMask, OutNewDocument, OutNewDocumentWithMask };
    enum Tool { QuickSelection = 0, RefineEdgeBrush, Brush, ObjectSelection, Lasso, Hand, Zoom };

    struct Source {
        QSize imageSize;
        /// the layer (or all layers) scaled to fit @p maxDim
        std::function<QImage(int maxDim, bool allLayers)> guide;
        /// the starting selection scaled to fit @p maxDim (Grayscale8)
        std::function<QImage(int maxDim)> mask;
        QString title;
    };

    struct Settings {
        KisSelectAndMaskRefiner::Params params;
        ViewMode view {OnionSkin};
        int onionTransparency {50};
        int overlayOpacity {50};
        int blackWhiteOpacity {100};    ///< On Black / On White
        int layersTransparency {100};
        QColor overlayColor {255, 0, 0};
        bool highQuality {false};
        bool sampleAllLayers {false};
        Output output {OutSelection};
        bool remember {false};
        int brushSize {25};
    };

    KisSelectAndMaskDialog(const Source &source, const Settings &settings, QWidget *parent = nullptr);
    ~KisSelectAndMaskDialog() override;

    Settings settings() const;
    QVector<KisSelectAndMaskRefiner::Edit> edits() const { return m_edits; }

    /// for previews: draw this tool as active
    void setTool(Tool tool);

protected:
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;

private:
    QWidget *buildOptionsBar();
    QWidget *buildToolStrip();
    QWidget *buildProperties();
    void loadSource();
    void scheduleRefine();
    void refineNow();
    void recomposite();
    void setViewMode(ViewMode mode);
    void updateViewControls();
    void updateOutputItems();
    void addEdit(const KisSelectAndMaskRefiner::Edit &edit);
    void resetWorkspace();
    void applySettingsToWidgets(const Settings &s);
    KisSelectAndMaskRefiner::Params readParams() const;
    bool subtracting() const;

    struct SliderField;
    SliderField *addSlider(QWidget *parent, const QString &label, double min, double max, int decimals,
                           const QString &suffix, double value);

private:
    Source m_source;
    Settings m_initial;
    QVector<KisSelectAndMaskRefiner::Edit> m_edits;

    qreal m_scale {1.0};
    QImage m_guide;           // preview-scale layer pixels
    QImage m_baseMask;        // preview-scale starting selection
    QImage m_editedMask;      // after brush/lasso edits
    QImage m_area;            // Refine Edge Brush area
    QImage m_refined;
    QImage m_band;

    KisSelectAndMaskCanvas *m_canvas {nullptr};
    QTimer *m_refineTimer {nullptr};

    // options bar
    QToolButton *m_toolIcon {nullptr};
    QToolButton *m_addMode {nullptr};
    QToolButton *m_subMode {nullptr};
    QWidget *m_sizeBox {nullptr};
    QSpinBox *m_size {nullptr};
    QCheckBox *m_sampleAll {nullptr};
    QButtonGroup *m_tools {nullptr};
    Tool m_tool {RefineEdgeBrush};
    bool m_altHeld {false};
    bool m_viewsOff {false};

    // properties
    QToolButton *m_viewButton {nullptr};
    QCheckBox *m_showEdge {nullptr};
    QCheckBox *m_showOriginal {nullptr};
    QCheckBox *m_highQuality {nullptr};
    QWidget *m_overlayColorRow {nullptr};
    QToolButton *m_overlayColor {nullptr};
    SliderField *m_viewAmount {nullptr};
    SliderField *m_radius {nullptr};
    QCheckBox *m_smartRadius {nullptr};
    SliderField *m_smooth {nullptr};
    SliderField *m_feather {nullptr};
    SliderField *m_contrast {nullptr};
    SliderField *m_shiftEdge {nullptr};
    QCheckBox *m_decontaminate {nullptr};
    SliderField *m_amount {nullptr};
    QComboBox *m_output {nullptr};
    QCheckBox *m_remember {nullptr};
    ViewMode m_view {OnionSkin};
    int m_viewAmounts[ViewModeCount];
    QColor m_overlayColorValue {255, 0, 0};

    friend class KisSelectAndMaskCanvas;
};

#endif
