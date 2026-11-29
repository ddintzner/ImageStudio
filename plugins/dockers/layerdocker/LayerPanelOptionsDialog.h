/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef LAYER_PANEL_OPTIONS_DIALOG_H
#define LAYER_PANEL_OPTIONS_DIALOG_H

#include <QDialog>

class QRadioButton;
class QCheckBox;

/**
 * "Layers Panel Options", laid out like the classic desktop editor's dialog:
 * Thumbnail Size, Thumbnail Contents, then a column of check boxes, with
 * OK and Cancel on the right.
 *
 * Plain Qt; LayerBox reads and writes the settings. Options the engine
 * can't honour yet are shown greyed out so the layout is complete.
 */
class LayerPanelOptionsDialog : public QDialog
{
public:
    /// Thumbnail sizes in pixels for the Small, Medium and Large choices
    static constexpr int SmallThumbnail = 32;
    static constexpr int MediumThumbnail = 48;
    static constexpr int LargeThumbnail = 80;

    explicit LayerPanelOptionsDialog(QWidget *parent = nullptr);

    void setThumbnailSize(int px);
    int thumbnailSize() const;

private:
    QRadioButton *m_none {nullptr};
    QRadioButton *m_small {nullptr};
    QRadioButton *m_medium {nullptr};
    QRadioButton *m_large {nullptr};
    QRadioButton *m_layerBounds {nullptr};
    QRadioButton *m_entireDocument {nullptr};
    QCheckBox *m_defaultMasks {nullptr};
    QCheckBox *m_expandEffects {nullptr};
    QCheckBox *m_addCopy {nullptr};
    QCheckBox *m_previewReorder {nullptr};
    QCheckBox *m_maskBadges {nullptr};
};

#endif
