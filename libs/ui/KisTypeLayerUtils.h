/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_TYPE_LAYER_UTILS_H
#define KIS_TYPE_LAYER_UTILS_H

#include <QColor>
#include <QIcon>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

#include <KoSvgTextProperties.h>
#include <kis_types.h>

#include "kritaui_export.h"

class KisViewManager;
class KoSvgTextShape;
class QWidget;

/**
 * ImageStudio type layers.
 *
 * A type layer is a vector (shape) layer that holds exactly one text shape,
 * which is what the Type tool makes and what a .psd type layer opens as.
 * The Layers panel draws it with a "T" in place of a thumbnail, it is named
 * after its text until the user renames it, and the options bar and the
 * Properties panel edit its character and paragraph settings, as in the
 * classic editor.
 */
namespace KisTypeLayerUtils
{
/// The layer's text shape, or null when @p node is not a type layer
KRITAUI_EXPORT KoSvgTextShape *textShape(KisNodeSP node);
KRITAUI_EXPORT bool isTypeLayer(KisNodeSP node);

/// The layer that holds @p shape (null when it isn't on a vector layer)
KRITAUI_EXPORT KisNodeSP layerOf(KoSvgTextShape *shape);

/// Name for a type layer with this text: first line, trimmed, at most 40 chars
KRITAUI_EXPORT QString nameForText(const QString &plainText);

/**
 * After an edit: renames the type layer to its text, unless the user gave it
 * a name of their own. @p nameBeforeEdit is the name the layer would have
 * had from its text before the edit (or the new layer's placeholder).
 */
KRITAUI_EXPORT void refreshName(KisNodeSP node, const QString &nameBeforeEdit);

/// Placeholder name of a type layer that has no text yet
KRITAUI_EXPORT QString placeholderName();

/**
 * The text settings the options bar and the Properties panel show: the
 * highlighted text while typing, else the selected type layer, else the
 * settings for the next text.
 */
KRITAUI_EXPORT KoSvgTextProperties currentProperties(KisViewManager *view);

/// True while the Type tool is editing text (Cancel and Commit apply)
KRITAUI_EXPORT bool isEditing(KisViewManager *view);

/**
 * Applies settings the same way the classic editor does: to the highlighted
 * text while typing, else to the whole selected type layer (one undo step),
 * else as the settings for the next text.
 */
KRITAUI_EXPORT void applyProperties(KisViewManager *view, const KoSvgTextProperties &props,
                                    const QSet<KoSvgTextProperties::PropertyId> &remove = {});

/// Commit or cancel the text being typed (the options bar's buttons)
KRITAUI_EXPORT void commitEdit(KisViewManager *view);
KRITAUI_EXPORT void cancelEdit(KisViewManager *view);

/// Opens the Type tool on @p node with all of its text highlighted
/// (double-clicking a type layer's "T" in the Layers panel)
KRITAUI_EXPORT void editAllText(KisViewManager *view, KisNodeSP node);

// ---- reading and writing single settings ----

KRITAUI_EXPORT QStringList fontFamilies();
KRITAUI_EXPORT QString fontFamily(const KoSvgTextProperties &props);

struct FontStyleEntry {
    QString label;      ///< "Regular", "Bold Italic", ...
    int weight = 400;
    int width = 100;
    bool italic = false;
    bool oblique = false;
};
/// The styles a family has, in the order the font lists them
KRITAUI_EXPORT QList<FontStyleEntry> fontStyles(const QString &family);
/// The entry of @p styles that matches the settings best (-1 when empty)
KRITAUI_EXPORT int matchStyle(const QList<FontStyleEntry> &styles, const KoSvgTextProperties &props);
KRITAUI_EXPORT KoSvgTextProperties styleProperties(const FontStyleEntry &style);

/// Size in points
KRITAUI_EXPORT qreal fontSize(const KoSvgTextProperties &props);
/// Leading in points, or a negative value for (Auto)
KRITAUI_EXPORT qreal leading(const KoSvgTextProperties &props);
KRITAUI_EXPORT KoSvgTextProperties leadingProperties(qreal pt);   ///< pt < 0 means Auto

/// Kerning: 0 = Metrics, 1 = Optical (not supported yet), 2 = 0
KRITAUI_EXPORT int kerning(const KoSvgTextProperties &props);
/// Tracking in thousandths of an em
KRITAUI_EXPORT int tracking(const KoSvgTextProperties &props);

KRITAUI_EXPORT QColor color(const KoSvgTextProperties &props);
KRITAUI_EXPORT KoSvgTextProperties colorProperties(const QColor &color);

/// 0 None, 1 Sharp, 2 Crisp, 3 Strong, 4 Smooth
KRITAUI_EXPORT int antiAlias(const KoSvgTextProperties &props);
KRITAUI_EXPORT KoSvgTextProperties antiAliasProperties(int mode);

enum Align { AlignLeft, AlignCenter, AlignRight, JustifyLeft, JustifyCenter, JustifyRight, JustifyAll };
KRITAUI_EXPORT int align(const KoSvgTextProperties &props);
KRITAUI_EXPORT KoSvgTextProperties alignProperties(int align);

KRITAUI_EXPORT bool isVertical(const KoSvgTextProperties &props);
KRITAUI_EXPORT KoSvgTextProperties orientationProperties(bool vertical);

/// The Type Options toggles, in the panel's order
enum TypeOption {
    AllCaps, SmallCaps, Superscript, Subscript, Underline, Strikethrough, Ordinals, Fractions,
    Ligatures, DiscretionaryLigatures, Swash, StylisticAlternates, TitlingAlternates,
    ContextualAlternates, OldStyleFigures,
    TypeOptionCount
};
KRITAUI_EXPORT bool typeOption(const KoSvgTextProperties &props, TypeOption option);
/// The properties that turn @p option on or off (others in the same group keep their state)
KRITAUI_EXPORT KoSvgTextProperties typeOptionProperties(const KoSvgTextProperties &current, TypeOption option, bool on);
KRITAUI_EXPORT QString typeOptionName(TypeOption option);

/// ImageStudio's own icons for the Type controls, drawn in @p w's text colour
KRITAUI_EXPORT QIcon icon(const QString &name, const QWidget *w = nullptr);
}

#endif
