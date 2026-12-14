/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef KIS_LAYER_ALIGN_H
#define KIS_LAYER_ALIGN_H

#include <QObject>
#include <kritaui_export.h>

class KisViewManager;
class KisActionManager;

/**
 * ImageStudio: Layer > Align / Distribute and the Move tool's align
 * buttons, as in the classic editor.
 *
 * Align works on the selected layers: to the selection when there is one,
 * otherwise to the selected layers' combined bounds (two or more layers),
 * or to the canvas when "Align To: Canvas" is chosen. Distribute needs
 * three or more layers. Every command is one history step.
 */
class KRITAUI_EXPORT KisLayerAlign : public QObject
{
    Q_OBJECT
public:
    enum Edge { Left = 0, HCenter, Right, Top, VCenter, Bottom };

    explicit KisLayerAlign(KisViewManager *view, QObject *parent = nullptr);

    /// takes over the Layer > Align and Distribute menu items
    void setup(KisActionManager *actionManager);

    /// "Align To" in the Move bar's ... popup: selection/layers, or canvas
    static bool alignToCanvas();
    static void setAlignToCanvas(bool canvas);

public Q_SLOTS:
    void align(int edge);
    void distribute(int edge);
    /// equal gaps between the layers, left to right or top to bottom
    void distributeSpacing(bool horizontal);

private:
    KisViewManager *m_view;
};

#endif
