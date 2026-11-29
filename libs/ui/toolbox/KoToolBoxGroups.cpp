/*
 * SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */
#include "KoToolBoxGroups_p.h"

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
const QString LASSO = QStringLiteral("KisToolSelectOutline");
const QString POLY_LASSO = QStringLiteral("KisToolSelectPolygonal");
const QString MAG_LASSO = QStringLiteral("KisToolSelectMagnetic");
const QString BEZIER_SEL = QStringLiteral("KisToolSelectPath");
const QString WAND = QStringLiteral("KisToolSelectContiguous");
const QString SIMILAR_SEL = QStringLiteral("KisToolSelectSimilar");
const QString CROP = QStringLiteral("KisToolCrop");
const QString SAMPLER = QStringLiteral("KritaSelected/KisToolColorSampler");
const QString MEASURE = QStringLiteral("KritaShape/KisToolMeasure");
const QString HEAL = QStringLiteral("KritaShape/KisToolSmartPatch");
const QString BRUSH = QStringLiteral("KritaShape/KisToolBrush");
const QString DYNA = QStringLiteral("KritaShape/KisToolDyna");
const QString MULTI = QStringLiteral("KritaShape/KisToolMultiBrush");
const QString GRADIENT = QStringLiteral("KritaFill/KisToolGradient");
const QString FILL = QStringLiteral("KritaFill/KisToolFill");
const QString ENCLOSE = QStringLiteral("KisToolEncloseAndFill");
const QString COLORIZE = QStringLiteral("KritaShape/KisToolLazyBrush");
const QString PEN = QStringLiteral("KisToolPath");
const QString FREEFORM_PEN = QStringLiteral("KisToolPencil");
const QString CALLIGRAPHY = QStringLiteral("KarbonCalligraphyTool");
const QString KNIFE = QStringLiteral("KritaShape/KisToolKnife");
const QString TEXT = QStringLiteral("SvgTextTool");
const QString SHAPE_SEL = QStringLiteral("InteractionTool");
const QString DIRECT_SEL = QStringLiteral("PathTool");
const QString RECT = QStringLiteral("KritaShape/KisToolRectangle");
const QString ELLIPSE = QStringLiteral("KritaShape/KisToolEllipse");
const QString POLYGON = QStringLiteral("KisToolPolygon");
const QString LINE = QStringLiteral("KritaShape/KisToolLine");
const QString POLYLINE = QStringLiteral("KisToolPolyline");
const QString ASSISTANT = QStringLiteral("KisAssistantTool");
const QString REFERENCE = QStringLiteral("ToolReferenceImages");
const QString HAND = QStringLiteral("PanTool");
const QString ZOOM = QStringLiteral("ZoomTool");

const QChar BLOCK_SEP('|');
const QChar GROUP_SEP(';');
const QChar TOOL_SEP(',');
const int LAYOUT_VERSION = 1;
}

const QList<Family> &families()
{
    // Default letters follow the classic desktop editor layout. Tools that
    // have no letter there (knife, assistants, reference images) have none
    // here either; they can still be given one in the shortcut settings.
    static const QList<Family> list = {
        {"move",       i18n("Move Tools"),             'V', {MOVE, TRANSFORM}},
        {"marquee",    i18n("Marquee Tools"),          'M', {RECT_SEL, ELLIPSE_SEL}},
        {"lasso",      i18n("Lasso Tools"),            'L', {LASSO, POLY_LASSO, MAG_LASSO, BEZIER_SEL}},
        {"wand",       i18n("Magic Wand Tools"),       'W', {WAND, SIMILAR_SEL}},
        {"crop",       i18n("Crop Tools"),             'C', {CROP}},
        {"eyedropper", i18n("Eyedropper Tools"),       'I', {SAMPLER, MEASURE}},
        {"healing",    i18n("Healing Tools"),          'J', {HEAL}},
        {"brush",      i18n("Brush Tools"),            'B', {BRUSH, DYNA, MULTI}},
        {"gradient",   i18n("Gradient and Fill Tools"),'G', {GRADIENT, FILL, ENCLOSE, COLORIZE}},
        {"pen",        i18n("Pen Tools"),              'P', {PEN, FREEFORM_PEN, CALLIGRAPHY}},
        {"type",       i18n("Type Tools"),             'T', {TEXT}},
        {"pathselect", i18n("Path Selection Tools"),   'A', {SHAPE_SEL, DIRECT_SEL}},
        {"shape",      i18n("Shape Tools"),            'U', {RECT, ELLIPSE, POLYGON, LINE, POLYLINE}},
        {"hand",       i18n("Hand Tool"),              'H', {HAND}},
        {"zoom",       i18n("Zoom Tool"),              'Z', {ZOOM}},
    };
    return list;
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
        {{MOVE, TRANSFORM},
         {RECT_SEL, ELLIPSE_SEL},
         {LASSO, POLY_LASSO, MAG_LASSO, BEZIER_SEL},
         {WAND, SIMILAR_SEL},
         {CROP},
         {SAMPLER, MEASURE}},
        // painting and retouching
        {{HEAL},
         {BRUSH, DYNA, MULTI},
         {GRADIENT, FILL, ENCLOSE, COLORIZE}},
        // vectors and type
        {{PEN, FREEFORM_PEN, CALLIGRAPHY, KNIFE},
         {TEXT},
         {SHAPE_SEL, DIRECT_SEL},
         {RECT, ELLIPSE, POLYGON, LINE, POLYLINE}},
        // drawing aids kept from Krita
        {{ASSISTANT, REFERENCE}},
        // view
        {{HAND},
         {ZOOM}},
    };
    return l;
}

Layout normalized(const Layout &layout, const QStringList &installedTools)
{
    const QSet<QString> installed(installedTools.begin(), installedTools.end());
    QSet<QString> seen;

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
