/*
 *  widgets/kis_cmb_composite.h - part of KImageShop/Krayon/Krita
 *
 *  SPDX-FileCopyrightText: 2004 Boudewijn Rempt (boud@valdyas.org)
 *  SPDX-FileCopyrightText: 2011 Silvio Heinrich <plassy@web.de>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef KIS_COMPOSITEOP_WIDGETS_H_
#define KIS_COMPOSITEOP_WIDGETS_H_

#include <functional>

#include <KisSqueezedComboBox.h>
#include <kritaui_export.h>
#include "kis_categorized_list_view.h"

class KoID;
class KoColorSpace;
class KisSortedCompositeOpListModel;
class KisAction;
class KisActionManager;

class KRITAUI_EXPORT KisCompositeOpListWidget: public KisCategorizedListView
{
    Q_OBJECT
public:
     KisCompositeOpListWidget(QWidget* parent = 0);
     ~KisCompositeOpListWidget() override;

    KoID selectedCompositeOp() const;

public Q_SLOTS:
    void setCompositeOp(const KoID &id);

private:
    KisSortedCompositeOpListModel *m_model;
};


class KRITAUI_EXPORT KisCompositeOpComboBox: public KisSqueezedComboBox
{
    Q_OBJECT
public:
     KisCompositeOpComboBox(QWidget* parent = 0);
     KisCompositeOpComboBox(bool limitToLayerStyles, QWidget* parent = 0);

    /**
     * ImageStudio: the painting tools' Mode menu, as in the classic editor:
     * its modes in its order, with separators between the groups (Normal,
     * Dissolve, Behind, Clear | Darken ... | Lighten ... | Overlay ... |
     * Difference ... | Hue ...). A mode a brush brings that is not in the
     * list is added at the end.
     */
    enum PhotoshopPaintingModesTag { PhotoshopPaintingModes };
    explicit KisCompositeOpComboBox(PhotoshopPaintingModesTag, QWidget* parent = 0);

    /**
     * ImageStudio: the Layers panel / Layer Style mode list, as in the
     * classic editor: its 27 layer modes in its order with separators.
     * With @p moreModes the engine's extra modes are offered in a grouped
     * "More Modes" flyout at the end.
     */
    enum PhotoshopLayerModesTag { PhotoshopLayerModes };
    KisCompositeOpComboBox(PhotoshopLayerModesTag, bool moreModes, QWidget* parent = 0);
    ~KisCompositeOpComboBox() override;

    void showPopup() override;
    void hidePopup() override;

    /// ImageStudio: show "Pass Through" at the top (for groups). Its id is
    /// COMPOSITE_PASS_THROUGH; the caller maps it to the group property.
    void setPassThroughShown(bool shown);

    bool eventFilter(QObject *watched, QEvent *event) override;

    void validate(const KoColorSpace *cs);
    void selectCompositeOp(const KoID &op);
    KoID selectedCompositeOp() const;

    void connectBlendmodeActions(KisActionManager *manager);

    /**
     * ImageStudio: the blending mode keys (Shift+Alt+letter, Shift+plus and
     * Shift+minus) set the brush's mode only while a painting tool is
     * active; with any other tool they set the active layer's mode, as in
     * Photoshop. When set, the handler gets the mode the key asks for and
     * returns true if it applied it elsewhere.
     */
    void setBlendmodeActionHandler(std::function<bool(const KoID &)> handler);
    /// returns true while the blending mode keys should go to the handler
    void setBlendmodeActionRedirect(std::function<bool()> redirect);
    /// the mode after (down) or before @p op in this list, or @p op itself
    KoID neighbourOf(const KoID &op, bool down) const;

    void wheelEvent(QWheelEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;

Q_SIGNALS:
    /// ImageStudio: the list opened / closed (hover preview bracket)
    void sigPopupShown();
    void sigPopupHidden();
    /// ImageStudio: the pointer or keyboard is on @p op in the open list
    void sigPreviewCompositeOp(const KoID &op);

private Q_SLOTS:
    void slotCategoryToggled(const QModelIndex& index, bool toggled);
    void slotEntryChecked(const QModelIndex& index);

    void slotNextBlendingMode();
    void slotPreviousBlendingMode();
    void slotNormal();
    void slotDissolve();
    void slotBehind();
    void slotClear();
    void slotDarken();
    void slotMultiply();
    void slotColorBurn();
    void slotLinearBurn();
    void slotLighten();
    void slotScreen();
    void slotColorDodge();
    void slotLinearDodge();
    void slotOverlay();
    void slotHardOverlay();
    void slotSoftLight();
    void slotHardLight();
    void slotVividLight();
    void slotLinearLight();
    void slotPinLight();
    void slotHardMix();
    void slotDifference();
    void slotExclusion();
    void slotHue();
    void slotSaturation();
    void slotColor();
    void slotLuminosity();

private:
    void selectNeighbouringBlendMode(bool down);
    void selectFromAction(const KoID &op);

    bool entryAtRow(int row, KoID *op) const;
    int rowOf(const KoID &op);
    void buildPhotoshopModes();
    void showMoreModesMenu();
    int moreModesRow() const;
    void slotHighlighted(int row);

private:
    KisSortedCompositeOpListModel *m_model;
    KisCategorizedListView *m_view;
    bool m_allowToHidePopup;
    std::function<bool(const KoID &)> m_actionHandler;
    std::function<bool()> m_actionRedirect;
    class QStandardItemModel *m_psModel {nullptr};
    bool m_psPainting {false};
    bool m_moreModes {false};
    bool m_passThroughShown {false};
    class QMenu *m_moreMenu {nullptr};
    class QTimer *m_moreHoverTimer {nullptr};
    const KoColorSpace *m_validatedSpace {nullptr};
};

/**
 * ImageStudio: the Layers panel's mode list. Only the classic editor's
 * modes by default; the "More Modes" flyout with the engine's extra modes
 * appears when the ShowExtraBlendModes setting ([ImageStudio] group) is on.
 */
class KRITAUI_EXPORT KisLayerCompositeOpComboBox: public KisCompositeOpComboBox
{
public:
    KisLayerCompositeOpComboBox(QWidget* parent = 0);
    static bool showExtraBlendModes();
};

class KRITAUI_EXPORT KisLayerStyleCompositeOpComboBox: public KisCompositeOpComboBox
{
public:
    KisLayerStyleCompositeOpComboBox(QWidget* parent = 0);
};

#endif // KIS_COMPOSITEOP_WIDGETS_H_
