/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_DLG_NEW_LAYER_H
#define KIS_DLG_NEW_LAYER_H

#include <QColor>
#include <QDialog>
#include <QString>

#include "kritaui_export.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class KisPopupSliderField;

/**
 * Layer > New > Layer... (Shift+Ctrl+N), the Layers panel menu's
 * New Layer... and Alt-click on the New Layer button, laid out like the
 * classic editor's New Layer dialog:
 *
 *   Name  [Layer 1          ]  Color [x None   v]   [  OK  ]
 *         [ ] Use previous layer to create clipping mask   [Cancel]
 *   Mode  [Normal       v]  Opacity [100 %][v]
 *         [ ] Fill with neutral color  [ ]
 *
 * The fill check box names the mode and the color when the mode has a
 * neutral color ("Fill with Multiply-neutral color (white)") and is
 * greyed out for the modes that have none. Sizes are in the UI spec
 * ("New Layer dialog").
 */
class KRITAUI_EXPORT KisDlgNewLayer : public QDialog
{
    Q_OBJECT
public:
    KisDlgNewLayer(const QString &defaultName, bool canClip, QWidget *parent = nullptr);

    QString layerName() const;
    /// the layer color label index used by the Layers panel (0 = None)
    int colorLabelIndex() const;
    bool useAsClippingMask() const;
    /// composite op id (COMPOSITE_OVER for Normal)
    QString compositeOpId() const;
    /// 0..100
    qreal opacityPercent() const;
    /// true when the layer should be filled with neutralColor()
    bool fillWithNeutralColor() const;
    QColor neutralColor() const;

    /// the neutral color for a mode, or an invalid QColor when the mode has
    /// none (Normal, Dissolve, Hard Mix, Hue, Saturation, Color, Luminosity)
    static QColor neutralColorForMode(const QString &compositeOpId);

    /// for previews and tests
    void setModeById(const QString &compositeOpId);
    void setColorLabelIndex(int index);
    QComboBox *modeBox() const { return m_mode; }
    QComboBox *colorBox() const { return m_color; }

private Q_SLOTS:
    void slotModeChanged();

private:
    QLineEdit *m_name {nullptr};
    QComboBox *m_color {nullptr};
    QCheckBox *m_clip {nullptr};
    QComboBox *m_mode {nullptr};
    KisPopupSliderField *m_opacity {nullptr};
    QCheckBox *m_fill {nullptr};
    QLabel *m_fillSwatch {nullptr};
};

#endif // KIS_DLG_NEW_LAYER_H
