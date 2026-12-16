/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef KIS_TOOL_SELECT_SINGLE_LINE_H
#define KIS_TOOL_SELECT_SINGLE_LINE_H

#include "KisSelectionToolFactoryBase.h"
#include "kis_tool_select_base.h"
#include <kis_icon.h>

/**
 * Single Row and Single Column Marquee: a click selects the one pixel high
 * row (or one pixel wide column) under the pointer, across the whole image.
 * While the button is held the line follows the pointer; it is selected
 * when the button is released. Shift adds, Alt subtracts, Shift+Alt
 * intersects, like the other selection tools.
 */
class KisToolSelectSingleLine : public KisToolSelect
{
    Q_OBJECT
public:
    KisToolSelectSingleLine(KoCanvasBase *canvas, Qt::Orientation orientation);
    ~KisToolSelectSingleLine() override;

    void paint(QPainter &painter, const KoViewConverter &converter) override;

    void beginPrimaryAction(KoPointerEvent *event) override;
    void continuePrimaryAction(KoPointerEvent *event) override;
    void endPrimaryAction(KoPointerEvent *event) override;

protected:
    bool wantsAutoScroll() const override { return false; }
    bool isPixelOnly() const override { return true; }

public Q_SLOTS:
    void deactivate() override;

private:
    QRect lineRect(const QPoint &pixel) const;
    void updatePreview(const QPoint &pixel);
    void clearPreview();

    Qt::Orientation m_orientation;
    bool m_previewActive {false};
    QRect m_previewRect;
};

class KisToolSelectSingleRowFactory : public KisSelectionToolFactoryBase
{
public:
    KisToolSelectSingleRowFactory()
        : KisSelectionToolFactoryBase("KisToolSelectSingleRow")
    {
        setToolTip(i18n("Single Row Selection Tool"));
        setSection(ToolBoxSection::Select);
        setActivationShapeId(KRITA_TOOL_ACTIVATION_ID);
        setIconName(koIconNameCStr("tool_single_row_selection"));
        setPriority(2);
    }

    KoToolBase *createTool(KoCanvasBase *canvas) override
    {
        return new KisToolSelectSingleLine(canvas, Qt::Horizontal);
    }
};

class KisToolSelectSingleColumnFactory : public KisSelectionToolFactoryBase
{
public:
    KisToolSelectSingleColumnFactory()
        : KisSelectionToolFactoryBase("KisToolSelectSingleColumn")
    {
        setToolTip(i18n("Single Column Selection Tool"));
        setSection(ToolBoxSection::Select);
        setActivationShapeId(KRITA_TOOL_ACTIVATION_ID);
        setIconName(koIconNameCStr("tool_single_column_selection"));
        setPriority(3);
    }

    KoToolBase *createTool(KoCanvasBase *canvas) override
    {
        return new KisToolSelectSingleLine(canvas, Qt::Vertical);
    }
};

#endif
