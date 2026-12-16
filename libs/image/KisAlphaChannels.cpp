/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisAlphaChannels.h"

#include <QRegularExpression>
#include <QSet>

#include <klocalizedstring.h>

#include "kis_group_layer.h"
#include "kis_image.h"
#include "kis_pixel_selection.h"
#include "kis_selection.h"
#include "kis_selection_mask.h"

namespace KisAlphaChannels {

QList<KisSelectionMaskSP> channels(KisImageSP image)
{
    QList<KisSelectionMaskSP> result;
    if (!image) return result;
    for (KisNodeSP node = image->root()->firstChild(); node; node = node->nextSibling()) {
        if (isAlphaChannel(node)) {
            result << KisSelectionMaskSP(dynamic_cast<KisSelectionMask *>(node.data()));
        }
    }
    return result;
}

bool isAlphaChannel(KisNodeSP node)
{
    KisSelectionMask *mask = node ? dynamic_cast<KisSelectionMask *>(node.data()) : nullptr;
    if (!mask || mask->active()) return false;
    KisNodeSP parent = node->parent();
    return parent && !parent->parent();
}

QString nextName(KisImageSP image)
{
    QSet<QString> used;
    Q_FOREACH (KisSelectionMaskSP mask, channels(image)) {
        used.insert(mask->name());
    }
    for (int i = 1;; ++i) {
        const QString name = i18nc("default name of a saved selection channel", "Alpha %1", i);
        if (!used.contains(name)) return name;
    }
}

KisSelectionMaskSP create(KisImageSP image, const QString &name, KisPixelSelectionSP selection)
{
    KisSelectionMaskSP mask = new KisSelectionMask(image, name);
    // a snapshot of the pixels, kept with its default pixel (inverted selections)
    mask->initSelection(KisPaintDeviceSP(selection.data()), image->rootLayer());
    mask->selection()->updateProjection();

    mask->setActive(false);
    mask->setVisible(false);
    return mask;
}

}
