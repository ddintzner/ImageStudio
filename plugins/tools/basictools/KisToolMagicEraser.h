/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_TOOL_MAGIC_ERASER_H
#define KIS_TOOL_MAGIC_ERASER_H

#include <KoToolFactoryBase.h>
#include <kis_icon.h>
#include <kis_tool.h>
#include <klocalizedstring.h>

class QCheckBox;
class KisSliderSpinBox;

/**
 * ImageStudio: the classic editor's Magic Eraser (E group). A click erases
 * the pixels of the active layer that are similar to the clicked one:
 * Tolerance, Anti-alias, Contiguous and Sample All Layers in the options bar.
 */
class KisToolMagicEraser : public KisTool
{
    Q_OBJECT
public:
    KisToolMagicEraser(KoCanvasBase *canvas);

    void beginPrimaryAction(KoPointerEvent *event) override;
    void paint(QPainter &painter, const KoViewConverter &converter) override;
    QWidget *createOptionWidget() override;

private:
    void saveOptions();

    int m_tolerance {32};
    bool m_antiAlias {true};
    bool m_contiguous {true};
    bool m_sampleAllLayers {false};
    QWidget *m_optionsWidget {nullptr};
};

class KisToolMagicEraserFactory : public KoToolFactoryBase
{
public:
    KisToolMagicEraserFactory()
        : KoToolFactoryBase("ImageStudioMagicEraserTool")
    {
        setToolTip(i18n("Magic Eraser Tool"));
        setSection(ToolBoxSection::Shape);
        setIconName(koIconNameCStr("tool_magic_eraser"));
        setPriority(2);
        setActivationShapeId(KRITA_TOOL_ACTIVATION_ID);
    }
    KoToolBase *createTool(KoCanvasBase *canvas) override { return new KisToolMagicEraser(canvas); }
};

#endif
