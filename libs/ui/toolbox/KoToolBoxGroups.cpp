/*
 * SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */
#include "KoToolBoxGroups_p.h"

#include <QHash>
#include <QSet>

#include <kconfiggroup.h>
#include <klocalizedstring.h>
#include <ksharedconfig.h>

namespace KoToolBoxGroups
{

namespace
{
// Krita tool ids, gathered here so the layout below reads like the toolbox.
const QString MOVE = QStringLiteral("KritaTransform/KisToolMove");
const QString TRANSFORM = QStringLiteral("KisToolTransform");
const QString RECT_SEL = QStringLiteral("KisToolSelectRectangular");
const QString ELLIPSE_SEL = QStringLiteral("KisToolSelectElliptical");
const QString ROW_SEL = QStringLiteral("KisToolSelectSingleRow");
const QString COLUMN_SEL = QStringLiteral("KisToolSelectSingleColumn");
const QString LASSO = QStringLiteral("KisToolSelectOutline");
const QString POLY_LASSO = QStringLiteral("KisToolSelectPolygonal");
const QString MAG_LASSO = QStringLiteral("KisToolSelectMagnetic");
const QString BEZIER_SEL = QStringLiteral("KisToolSelectPath");
const QString OBJECT_SEL = QStringLiteral("KisToolSelectObject");
const QString QUICK_SEL = QStringLiteral("KisToolSelectQuick");
const QString WAND = QStringLiteral("KisToolSelectContiguous");
const QString SIMILAR_SEL = QStringLiteral("KisToolSelectSimilar");
const QString CROP = QStringLiteral("KisToolCrop");
const QString ARTBOARD = QStringLiteral("ImageStudioArtboardTool");
const QString FRAME = QStringLiteral("ImageStudioFrameTool");
const QString SAMPLER = QStringLiteral("KritaSelected/KisToolColorSampler");
const QString MEASURE = QStringLiteral("KritaShape/KisToolMeasure");
const QString HEAL = QStringLiteral("KritaShape/KisToolSmartPatch");
const QString BRUSH = QStringLiteral("KritaShape/KisToolBrush");
const QString DYNA = QStringLiteral("KritaShape/KisToolDyna");
const QString MULTI = QStringLiteral("KritaShape/KisToolMultiBrush");
const QString ERASER = QStringLiteral("ImageStudioEraserTool");
const QString MAGIC_ERASER = QStringLiteral("ImageStudioMagicEraserTool");
const QString PENCIL = QStringLiteral("ImageStudioPencilTool");
const QString COLOR_REPLACE = QStringLiteral("ImageStudioColorReplacementTool");
const QString MIXER = QStringLiteral("ImageStudioMixerBrushTool");
const QString HISTORY_BRUSH = QStringLiteral("ImageStudioHistoryBrushTool");
const QString CLONE_STAMP = QStringLiteral("ImageStudioCloneStampTool");
const QString PATTERN_STAMP = QStringLiteral("ImageStudioPatternStampTool");
const QString BLUR = QStringLiteral("ImageStudioBlurTool");
const QString SHARPEN = QStringLiteral("ImageStudioSharpenTool");
const QString SMUDGE = QStringLiteral("ImageStudioSmudgeTool");
const QString DODGE = QStringLiteral("ImageStudioDodgeTool");
const QString BURN = QStringLiteral("ImageStudioBurnTool");
const QString SPONGE = QStringLiteral("ImageStudioSpongeTool");
const QString GRADIENT = QStringLiteral("KritaFill/KisToolGradient");
const QString FILL = QStringLiteral("KritaFill/KisToolFill");
const QString ENCLOSE = QStringLiteral("KisToolEncloseAndFill");
const QString COLORIZE = QStringLiteral("KritaShape/KisToolLazyBrush");
const QString PEN = QStringLiteral("KisToolPath");
const QString FREEFORM_PEN = QStringLiteral("KisToolPencil");
const QString CALLIGRAPHY = QStringLiteral("KarbonCalligraphyTool");
const QString ADD_ANCHOR = QStringLiteral("PathAddAnchorTool");
const QString DELETE_ANCHOR = QStringLiteral("PathDeleteAnchorTool");
const QString CONVERT_POINT = QStringLiteral("PathConvertPointTool");
const QString KNIFE = QStringLiteral("KritaShape/KisToolKnife");
const QString TEXT = QStringLiteral("SvgTextTool");
const QString SHAPE_SEL = QStringLiteral("InteractionTool");
const QString DIRECT_SEL = QStringLiteral("PathTool");
const QString RECT = QStringLiteral("KritaShape/KisToolRectangle");
const QString ELLIPSE = QStringLiteral("KritaShape/KisToolEllipse");
const QString POLYGON = QStringLiteral("ImageStudioPolygonTool");
const QString CUSTOM_SHAPE = QStringLiteral("ImageStudioCustomShapeTool");
const QString LINE = QStringLiteral("KritaShape/KisToolLine");
const QString POLYLINE = QStringLiteral("KisToolPolyline");
const QString ASSISTANT = QStringLiteral("KisAssistantTool");
const QString REFERENCE = QStringLiteral("ToolReferenceImages");
const QString HAND = QStringLiteral("PanTool");
const QString ZOOM = QStringLiteral("ZoomTool");
const QString ROTATE_VIEW = QStringLiteral("ImageStudioRotateViewTool");

const QChar BLOCK_SEP('|');
const QChar GROUP_SEP(';');
const QChar TOOL_SEP(',');
// Bump when the default layout gains tools, so saved layouts are reset and
// the new tools show up in their groups. 2: single row/column marquee and
// the anchor point tools. 3: the Eraser tool. 4: Assistant and Reference
// Images as two buttons so their block fills a two-column row. 5: Clone
// Stamp. 6: Free Transform leaves the Move group. 7: Blur, Sharpen, Smudge,
// Dodge, Burn and Sponge; Rotate View under the Hand. 8: Pencil, Color
// Replacement, Mixer Brush, History Brush and Magic Eraser (merged with 7).
// 9: the classic Polygon and the Custom Shape tool in the shape tools.
// 10: Object Selection and Quick Selection in front of the Magic Wand.
// 11: the Artboard Tool under Move and the Frame Tool after Crop.
const int LAYOUT_VERSION = 11;
}

const QList<Family> &families()
{
    // Default letters follow the classic desktop editor layout. Tools that
    // have no letter there (single row/column marquee, the anchor point
    // tools, knife, assistants, reference images) have none here either;
    // they can still be given one in the shortcut settings.
    static const QList<Family> list = {
        {"move",       i18n("Move Tools"),             'V', {MOVE, ARTBOARD}},
        {"marquee",    i18n("Marquee Tools"),          'M', {RECT_SEL, ELLIPSE_SEL}},
        {"lasso",      i18n("Lasso Tools"),            'L', {LASSO, POLY_LASSO, MAG_LASSO, BEZIER_SEL}},
        {"wand",       i18n("Object Selection Tools"), 'W', {OBJECT_SEL, QUICK_SEL, WAND, SIMILAR_SEL}},
        {"crop",       i18n("Crop Tools"),             'C', {CROP}},
        {"frame",      i18n("Frame Tool"),             'K', {FRAME}},
        {"eyedropper", i18n("Eyedropper Tools"),       'I', {SAMPLER, MEASURE}},
        {"healing",    i18n("Healing Tools"),          'J', {HEAL}},
        {"brush",      i18n("Brush Tools"),            'B', {BRUSH, PENCIL, COLOR_REPLACE, MIXER, DYNA, MULTI}},
        {"stamp",      i18n("Stamp Tools"),            'S', {CLONE_STAMP, PATTERN_STAMP}},
        {"history",    i18n("History Brush Tools"),    'Y', {HISTORY_BRUSH}},
        {"eraser",     i18n("Eraser Tools"),           'E', {ERASER, MAGIC_ERASER}},
        {"gradient",   i18n("Gradient and Fill Tools"),'G', {GRADIENT, FILL, ENCLOSE, COLORIZE}},
        {"blur",       i18n("Blur Tools"),             QChar(), {BLUR, SHARPEN, SMUDGE}},
        {"dodge",      i18n("Dodge Tools"),            'O', {DODGE, BURN, SPONGE}},
        {"pen",        i18n("Pen Tools"),              'P', {PEN, FREEFORM_PEN, CALLIGRAPHY}},
        {"type",       i18n("Type Tools"),             'T', {TEXT}},
        {"pathselect", i18n("Path Selection Tools"),   'A', {SHAPE_SEL, DIRECT_SEL}},
        {"shape",      i18n("Shape Tools"),            'U', {RECT, ELLIPSE, POLYGON, LINE, CUSTOM_SHAPE, POLYLINE}},
        {"hand",       i18n("Hand Tool"),              'H', {HAND}},
        {"rotateview", i18n("Rotate View Tool"),       'R', {ROTATE_VIEW}},
        {"zoom",       i18n("Zoom Tool"),              'Z', {ZOOM}},
    };
    return list;
}

QString displayName(const QString &toolId)
{
    // Names shown in the toolbox flyouts and tooltips. They follow the
    // plain tool names of the classic desktop editor, so users find tools
    // where they expect them. Tools Krita adds keep their own names.
    static const QHash<QString, QString> names = {
        {MOVE,          i18n("Move Tool")},
        {ARTBOARD,      i18n("Artboard Tool")},
        {FRAME,         i18n("Frame Tool")},
        {RECT_SEL,      i18n("Rectangular Marquee Tool")},
        {ELLIPSE_SEL,   i18n("Elliptical Marquee Tool")},
        {ROW_SEL,       i18n("Single Row Marquee Tool")},
        {COLUMN_SEL,    i18n("Single Column Marquee Tool")},
        {LASSO,         i18n("Lasso Tool")},
        {POLY_LASSO,    i18n("Polygonal Lasso Tool")},
        {MAG_LASSO,     i18n("Magnetic Lasso Tool")},
        {OBJECT_SEL,    i18n("Object Selection Tool")},
        {QUICK_SEL,     i18n("Quick Selection Tool")},
        {WAND,          i18n("Magic Wand Tool")},
        {CROP,          i18n("Crop Tool")},
        {SAMPLER,       i18n("Eyedropper Tool")},
        {MEASURE,       i18n("Ruler Tool")},
        {BRUSH,         i18n("Brush Tool")},
        {CLONE_STAMP,   i18n("Clone Stamp Tool")},
        {PATTERN_STAMP, i18n("Pattern Stamp Tool")},
        {ERASER,        i18n("Eraser Tool")},
        {MAGIC_ERASER,  i18n("Magic Eraser Tool")},
        {PENCIL,        i18n("Pencil Tool")},
        {COLOR_REPLACE, i18n("Color Replacement Tool")},
        {MIXER,         i18n("Mixer Brush Tool")},
        {HISTORY_BRUSH, i18n("History Brush Tool")},
        {GRADIENT,      i18n("Gradient Tool")},
        {BLUR,          i18n("Blur Tool")},
        {SHARPEN,       i18n("Sharpen Tool")},
        {SMUDGE,        i18n("Smudge Tool")},
        {DODGE,         i18n("Dodge Tool")},
        {BURN,          i18n("Burn Tool")},
        {SPONGE,        i18n("Sponge Tool")},
        {FILL,          i18n("Paint Bucket Tool")},
        {PEN,           i18n("Pen Tool")},
        {FREEFORM_PEN,  i18n("Freeform Pen Tool")},
        {ADD_ANCHOR,    i18n("Add Anchor Point Tool")},
        {DELETE_ANCHOR, i18n("Delete Anchor Point Tool")},
        {CONVERT_POINT, i18n("Convert Point Tool")},
        {TEXT,          i18n("Horizontal Type Tool")},
        {SHAPE_SEL,     i18n("Path Selection Tool")},
        {DIRECT_SEL,    i18n("Direct Selection Tool")},
        {RECT,          i18n("Rectangle Tool")},
        {ELLIPSE,       i18n("Ellipse Tool")},
        {POLYGON,       i18n("Polygon Tool")},
        {LINE,          i18n("Line Tool")},
        {CUSTOM_SHAPE,  i18n("Custom Shape Tool")},
        {HAND,          i18n("Hand Tool")},
        {ZOOM,          i18n("Zoom Tool")},
        {ROTATE_VIEW,   i18n("Rotate View Tool")},
    };
    return names.value(toolId);
}

const Family *familyOfTool(const QString &toolId)
{
    for (const Family &f : families()) {
        if (f.tools.contains(toolId)) {
            return &f;
        }
    }
    return nullptr;
}

bool Layout::operator==(const Layout &other) const
{
    return blocks == other.blocks
        && extraTools == other.extraTools
        && showEditButton == other.showEditButton
        && showColorSwatches == other.showColorSwatches
        && showQuickMask == other.showQuickMask
        && showScreenMode == other.showScreenMode;
}

QStringList Layout::allTools() const
{
    QStringList result;
    for (const Block &block : blocks) {
        for (const Group &group : block) {
            result << group;
        }
    }
    result << extraTools;
    return result;
}

Layout defaultLayout()
{
    Layout l;
    l.blocks = {
        // selection and navigation of pixels
        // Free Transform is a mode of the Move tool (Ctrl+T, or dragging a
        // handle of the Move tool's box), not a tool of its own.
        {{MOVE, ARTBOARD},
         {RECT_SEL, ELLIPSE_SEL, ROW_SEL, COLUMN_SEL},
         {LASSO, POLY_LASSO, MAG_LASSO, BEZIER_SEL},
         {OBJECT_SEL, QUICK_SEL, WAND, SIMILAR_SEL},
         {CROP},
         {FRAME},
         {SAMPLER, MEASURE}},
        // painting and retouching
        {{HEAL},
         {BRUSH, PENCIL, COLOR_REPLACE, MIXER, DYNA, MULTI},
         {CLONE_STAMP, PATTERN_STAMP},
         {HISTORY_BRUSH},
         {ERASER, MAGIC_ERASER},
         {GRADIENT, FILL, ENCLOSE, COLORIZE},
         {BLUR, SHARPEN, SMUDGE},
         {DODGE, BURN, SPONGE}},
        // vectors and type
        {{PEN, FREEFORM_PEN, CALLIGRAPHY, ADD_ANCHOR, DELETE_ANCHOR, CONVERT_POINT, KNIFE},
         {TEXT},
         {SHAPE_SEL, DIRECT_SEL},
         {RECT, ELLIPSE, POLYGON, LINE, CUSTOM_SHAPE, POLYLINE}},
        // drawing aids kept from Krita
        {{ASSISTANT},
         {REFERENCE}},
        // view
        {{HAND, ROTATE_VIEW},
         {ZOOM}},
    };
    return l;
}

Layout normalized(const Layout &layout, const QStringList &installedTools)
{
    const QSet<QString> installed(installedTools.begin(), installedTools.end());
    QSet<QString> seen;

    // Free Transform is reached through the Move tool and Ctrl+T, never
    // through a toolbox button.
    seen.insert(TRANSFORM);

    auto keep = [&](const QString &id) {
        if (!installed.contains(id) || seen.contains(id)) {
            return false;
        }
        seen.insert(id);
        return true;
    };

    Layout result = layout;
    result.blocks.clear();
    result.extraTools.clear();

    for (const Block &block : layout.blocks) {
        Block newBlock;
        for (const Group &group : block) {
            Group newGroup;
            for (const QString &id : group) {
                if (keep(id)) {
                    newGroup << id;
                }
            }
            if (!newGroup.isEmpty()) {
                newBlock << newGroup;
            }
        }
        if (!newBlock.isEmpty()) {
            result.blocks << newBlock;
        }
    }

    for (const QString &id : layout.extraTools) {
        if (keep(id)) {
            result.extraTools << id;
        }
    }

    // Anything we do not know about yet goes at the end of the toolbox.
    Block unknown;
    for (const QString &id : installedTools) {
        if (!seen.contains(id)) {
            seen.insert(id);
            unknown << Group{id};
        }
    }
    if (!unknown.isEmpty()) {
        result.blocks << unknown;
    }

    return result;
}

QString serialize(const Layout &layout)
{
    QStringList blocks;
    for (const Block &block : layout.blocks) {
        QStringList groups;
        for (const Group &group : block) {
            groups << group.join(TOOL_SEP);
        }
        blocks << groups.join(GROUP_SEP);
    }
    return blocks.join(BLOCK_SEP);
}

Layout deserialize(const QString &blocksString, const QStringList &extras)
{
    Layout l;
    const QStringList blocks = blocksString.split(BLOCK_SEP, Qt::SkipEmptyParts);
    for (const QString &blockString : blocks) {
        Block block;
        const QStringList groups = blockString.split(GROUP_SEP, Qt::SkipEmptyParts);
        for (const QString &groupString : groups) {
            const Group group = groupString.split(TOOL_SEP, Qt::SkipEmptyParts);
            if (!group.isEmpty()) {
                block << group;
            }
        }
        if (!block.isEmpty()) {
            l.blocks << block;
        }
    }
    l.extraTools = extras;
    return l;
}

Layout loadLayout()
{
    KConfigGroup cfg = KSharedConfig::openConfig()->group("KoToolBox");
    Layout l;
    if (cfg.readEntry("layoutVersion", 0) == LAYOUT_VERSION && cfg.hasKey("layout")) {
        l = deserialize(cfg.readEntry("layout", QString()), cfg.readEntry("extraTools", QStringList()));
    } else {
        l = defaultLayout();
    }
    l.showEditButton = cfg.readEntry("showEditButton", true);
    l.showColorSwatches = cfg.readEntry("showColorSwatches", true);
    l.showQuickMask = cfg.readEntry("showQuickMask", true);
    l.showScreenMode = cfg.readEntry("showScreenMode", true);
    return l;
}

void saveLayout(const Layout &layout)
{
    KConfigGroup cfg = KSharedConfig::openConfig()->group("KoToolBox");
    cfg.writeEntry("layoutVersion", LAYOUT_VERSION);
    cfg.writeEntry("layout", serialize(layout));
    cfg.writeEntry("extraTools", layout.extraTools);
    cfg.writeEntry("showEditButton", layout.showEditButton);
    cfg.writeEntry("showColorSwatches", layout.showColorSwatches);
    cfg.writeEntry("showQuickMask", layout.showQuickMask);
    cfg.writeEntry("showScreenMode", layout.showScreenMode);
}

}
