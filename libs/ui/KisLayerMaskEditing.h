/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_LAYER_MASK_EDITING_H
#define KIS_LAYER_MASK_EDITING_H

#include <QObject>
#include <QPointer>

#include <KoColor.h>
#include <kundo2magicstring.h>

#include "kritaui_export.h"
#include "kis_types.h"

class KisViewManager;
class KoCanvasResourceProvider;

/**
 * ImageStudio: editing a layer mask like the classic editor. While a mask
 * is targeted (its thumbnail clicked), the edit commands that work on the
 * selected Layers-panel rows go to the mask instead, in greys.
 */
namespace KisLayerMaskEditing {

/// true if \p node is a layer mask (or an adjustment layer whose own mask
/// thumbnail is framed), so colours become greys
KRITAUI_EXPORT bool isMaskTarget(KisNodeSP node);

/// the grey (0-255) a colour turns into on a mask
KRITAUI_EXPORT quint8 greyOf(const KoColor &color);

/// \p color as an 8-bit RGB grey
KRITAUI_EXPORT KoColor greyColor(const KoColor &color);

/**
 * Edit > Copy / Cut with a layer mask targeted: the mask's greys inside the
 * selection go to the clipboard as a grey image; Cut then fills the
 * selection in the mask with the background grey. Returns false when the
 * active node is not a layer mask (the normal layer copy runs).
 */
KRITAUI_EXPORT bool copyFromMask(KisViewManager *view, bool cut);

/**
 * Delete / Backspace with a layer mask targeted: fills the selection (the
 * whole mask without one) with \p fillColor as a grey, one undo step.
 */
KRITAUI_EXPORT bool fillMask(KisImageSP image, KisNodeSP mask, KisSelectionSP selection,
                             const KoColor &fillColor, const KUndo2MagicString &name,
                             bool deselectAfter = false);

/**
 * Edit > Paste with a layer mask targeted: the clipboard image's greys go
 * into the mask at \p topLeft (the clip keeps its own position when it is
 * already placed). Returns false when nothing was pasted.
 */
KRITAUI_EXPORT bool pasteIntoMask(KisImageSP image, KisNodeSP mask, KisPaintDeviceSP clip);

/**
 * Turns the toolbox colour swatches into greys while a mask is targeted and
 * gives the previous colours back when the layer's pixels are targeted
 * again. Colours picked while on the mask are turned into greys. One per
 * window (KisViewManager).
 */
class KRITAUI_EXPORT GreySwatches : public QObject
{
    Q_OBJECT
public:
    GreySwatches(KisViewManager *view, KoCanvasResourceProvider *resources, QObject *parent = nullptr);

    bool active() const { return m_active; }

    /// D: white over black on a mask (black over white on a layer)
    bool resetForMask();

public Q_SLOTS:
    /// re-reads the active node (after a node switch or a thumbnail click)
    void update();

Q_SIGNALS:
    /// the Color panel shows the single grey slider while this is on
    void sigActiveChanged(bool active);

private Q_SLOTS:
    void slotResourceChanged(int key, const QVariant &value);

private:
    void setColors(const KoColor &fg, const KoColor &bg);

    QPointer<KisViewManager> m_view;
    KoCanvasResourceProvider *m_resources {nullptr};
    bool m_active {false};
    bool m_updating {false};
    bool m_haveSaved {false};
    KoColor m_savedFg;
    KoColor m_savedBg;
};

/// emitted when the framed thumbnail of an adjustment layer changes (the
/// active node stays the same then)
class KRITAUI_EXPORT Notifier : public QObject
{
    Q_OBJECT
public:
    static Notifier *instance();
Q_SIGNALS:
    void sigEditTargetChanged();
};

}

#endif
