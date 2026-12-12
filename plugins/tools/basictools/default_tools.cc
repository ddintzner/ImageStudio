/*
 * default_tools.cc -- Part of Krita
 *
 * SPDX-FileCopyrightText: 2004 Boudewijn Rempt (boud@valdyas.org)
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "default_tools.h"

#include <kis_debug.h>
#include <kpluginfactory.h>

#include <kis_tool.h>
#include <KoToolRegistry.h>

#include "kis_paint_device.h"
#include "kis_tool_fill.h"
#include "kis_tool_brush.h"
#include "kis_tool_multihand.h"
#include "kis_tool_freehand.h"
#include "kis_tool_gradient.h"
#include "kis_tool_rectangle.h"
#include "kis_tool_colorsampler.h"
#include "kis_tool_line.h"
#include "kis_tool_ellipse.h"
#include "kis_tool_measure.h"
#include "kis_tool_path.h"
#include "kis_tool_move.h"
#include "kis_tool_pencil.h"
#include "kis_tool_pan.h"
#include "kis_tool_rotate_view.h"
#include "kis_tool_artboard.h"
#include "KisToolMagicEraser.h"
#include "kis_tool_ps_shapes.h"

K_PLUGIN_FACTORY_WITH_JSON(DefaultToolsFactory, "kritadefaulttools.json", registerPlugin<DefaultTools>();)


DefaultTools::DefaultTools(QObject *parent, const QVariantList &)
        : QObject(parent)
{
    KoToolRegistry::instance()->add(new KisToolFillFactory());
    KoToolRegistry::instance()->add(new KisToolGradientFactory());
    KoToolRegistry::instance()->add(new KisToolBrushFactory());
    KoToolRegistry::instance()->add(new KisToolEraserFactory());
    KoToolRegistry::instance()->add(new KisToolPencilPaintFactory());
    KoToolRegistry::instance()->add(new KisToolHistoryBrushFactory());
    KoToolRegistry::instance()->add(new KisToolMixerBrushFactory());
    KoToolRegistry::instance()->add(new KisToolColorReplacementFactory());
    KoToolRegistry::instance()->add(new KisToolMagicEraserFactory());
    KoToolRegistry::instance()->add(new KisToolCloneStampFactory());
    KoToolRegistry::instance()->add(new KisToolPatternStampFactory());
    // ImageStudio retouching tools; the options bar gives each its preset
    KoToolRegistry::instance()->add(new KisToolRetouchFactory("ImageStudioBlurTool", i18n("Blur Tool"), "tool_blur", 4));
    KoToolRegistry::instance()->add(new KisToolRetouchFactory("ImageStudioSharpenTool", i18n("Sharpen Tool"), "tool_sharpen", 5));
    KoToolRegistry::instance()->add(new KisToolRetouchFactory("ImageStudioSmudgeTool", i18n("Smudge Tool"), "tool_smudge", 6));
    KoToolRegistry::instance()->add(new KisToolRetouchFactory("ImageStudioDodgeTool", i18n("Dodge Tool"), "tool_dodge", 7));
    KoToolRegistry::instance()->add(new KisToolRetouchFactory("ImageStudioBurnTool", i18n("Burn Tool"), "tool_burn", 8));
    KoToolRegistry::instance()->add(new KisToolRetouchFactory("ImageStudioSpongeTool", i18n("Sponge Tool"), "tool_sponge", 9));
    KoToolRegistry::instance()->add(new KisToolColorSamplerFactory());
    KoToolRegistry::instance()->add(new KisToolLineFactory());
    KoToolRegistry::instance()->add(new KisToolEllipseFactory());
    KoToolRegistry::instance()->add(new KisToolRectangleFactory());
    KoToolRegistry::instance()->add(new ImageStudioPolygonToolFactory());
    KoToolRegistry::instance()->add(new ImageStudioCustomShapeToolFactory());
    KoToolRegistry::instance()->add(new KisToolMeasureFactory());
    KoToolRegistry::instance()->add(new KisToolPathFactory());
    KoToolRegistry::instance()->add(new KisToolMoveFactory());
    KoToolRegistry::instance()->add(new KisToolMultiBrushFactory());
    KoToolRegistry::instance()->add(new KisToolPencilFactory());
    KoToolRegistry::instance()->add(new KisToolPanFactory());
    KoToolRegistry::instance()->add(new KisToolRotateViewFactory());
    KoToolRegistry::instance()->add(new KisToolArtboardFactory());
    KoToolRegistry::instance()->add(new KisToolFrameFactory());
}

DefaultTools::~DefaultTools()
{
}

#include "default_tools.moc"
