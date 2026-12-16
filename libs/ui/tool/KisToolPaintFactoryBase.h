/*
 *  SPDX-FileCopyrightText: 2018 Boudewijn Rempt <boud@valdyas.org>
 *
 *  SPDX-License-Identifier: LGPL-2.0-or-later
 */
#ifndef KISTOOLPAINTFACTORYBASE_H
#define KISTOOLPAINTFACTORYBASE_H

#include <KoToolFactoryBase.h>

#include "kritaui_export.h"

class KRITAUI_EXPORT KisToolPaintFactoryBase : public KoToolFactoryBase
{
public:
    explicit KisToolPaintFactoryBase(const QString &id);
    ~KisToolPaintFactoryBase() override;
protected:
    QList<QAction *> createActionsImpl() override;

    /**
     * ImageStudio: true for tools that paint with a brush tip (Brush, Pencil,
     * Eraser, stamps, retouch tools...). Only those get the rotate-brush-tip
     * actions (Left/Right arrow, Shift for 15 degrees, as in the classic
     * editor), so the arrows stay free for nudging in Move, Transform and the
     * selection tools.
     */
    virtual bool hasBrushTipRotation() const { return false; }

};

#endif // KISTOOLPAINTFACTORYBASE_H
