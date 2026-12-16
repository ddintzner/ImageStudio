/*
 * SPDX-FileCopyrightText: 2016 Wolthera van Hovell tot Westerflier <griffinvalley@gmail.com>
 * SPDX-FileCopyrightText: 2018 Michael Zhou <simeirxh@gmail.com>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef KISSCREENCOLORSAMPLERBASE_H
#define KISSCREENCOLORSAMPLERBASE_H
#include <QWidget>
#include "kritawidgets_export.h"
#include <QPoint>
#include <KoColor.h>

class KRITAWIDGETS_EXPORT KisScreenColorSamplerBase : public QWidget
{
    Q_OBJECT
public:
    KisScreenColorSamplerBase(QWidget *parent = 0) : QWidget(parent) { }
    virtual ~KisScreenColorSamplerBase() { }
    /// reloads icon(s) when theme is updated
    virtual void updateIcons() = 0;
    /// ImageStudio: the colour under a global screen point (the canvas
    /// pixel when the point is over a canvas). Returns false if not supported.
    virtual bool sampleColorAt(const QPoint &globalPos, KoColor *out) { Q_UNUSED(globalPos); Q_UNUSED(out); return false; }
Q_SIGNALS:
    void sigNewColorSampled(KoColor);
};

#endif // KISSCREENCOLORSAMPLERBASE_H
