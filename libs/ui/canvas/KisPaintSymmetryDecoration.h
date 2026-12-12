/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_PAINT_SYMMETRY_DECORATION_H
#define KIS_PAINT_SYMMETRY_DECORATION_H

#include "kis_canvas_decoration.h"
#include "tool/KisPaintSymmetry.h"

class KisImage;

/**
 * Draws the active paint symmetry as a thin blue guide over the canvas, and
 * runs Transform Symmetry: a box around the symmetry that moves (drag
 * inside), scales from the center (drag a handle) and rotates (drag outside,
 * Shift snaps to 15 degrees). Enter or a double-click commits, Esc cancels,
 * as do the options bar's Commit and Cancel buttons.
 */
class KRITAUI_EXPORT KisPaintSymmetryDecoration : public KisCanvasDecoration
{
    Q_OBJECT
public:
    static const QString Id;

    explicit KisPaintSymmetryDecoration(QPointer<KisView> view);
    ~KisPaintSymmetryDecoration() override;

    /// Transform Symmetry: put the box on the active symmetry
    void beginTransform();
    bool isTransforming() const { return m_transforming; }
    void endTransform(bool commit);

protected:
    void drawDecoration(QPainter &gc, const QRectF &updateArea,
                        const KisCoordinatesConverter *converter, KisCanvas2 *canvas) override;
    bool eventFilter(QObject *target, QEvent *event) override;

private:
    enum Drag { None, Move, Scale, Rotate };

    void reload();
    QPointF toImage(const QPointF &widgetPos) const;
    QPointF toWidget(const QPointF &imagePos) const;
    void requestUpdate();

    KisPaintSymmetry m_symmetry;      ///< what is drawn (the edited one while transforming)
    KisPaintSymmetry m_start;         ///< before the current drag
    bool m_hidden {false};
    bool m_transforming {false};
    Drag m_drag {None};
    QPointF m_pressImage;
};

#endif
