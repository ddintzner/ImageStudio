/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisTypeLayerUtils.h"

#include <climits>

#include <QApplication>
#include <QHash>
#include <QMetaObject>
#include <QPainter>
#include <QPalette>
#include <QPixmap>
#include <QPointer>
#include <QSvgRenderer>
#include <QWidget>

#include <klocalizedstring.h>

#include <KoCanvasResourceProvider.h>
#include <KoColorBackground.h>
#include <KoFFWWSConverter.h>
#include <KoFontRegistry.h>
#include <KoSelectedShapesProxy.h>
#include <KoSelection.h>
#include <KoShapeManager.h>
#include <KoSvgText.h>
#include <KoSvgTextPropertyData.h>
#include <KoSvgTextShape.h>
#include <KoToolBase.h>
#include <KoToolManager.h>
#include <commands/KoShapeMergeTextPropertiesCommand.h>

#include "KisTextPropertiesManager.h"
#include "KisViewManager.h"
#include "kis_canvas2.h"
#include "kis_canvas_resource_provider.h"
#include "kis_node_manager.h"
#include "kis_shape_layer.h"

namespace KisTypeLayerUtils
{

namespace {
const char TypeToolId[] = "SvgTextTool";

KoSvgTextShape *selectedTextShape(KisViewManager *view)
{
    if (!view || !view->canvasBase()) return nullptr;
    KoSelection *selection = view->canvasBase()->selectedShapesProxy()->selection();
    if (!selection) return nullptr;
    Q_FOREACH (KoShape *shape, selection->selectedShapes()) {
        if (KoSvgTextShape *text = dynamic_cast<KoSvgTextShape *>(shape)) return text;
    }
    return nullptr;
}

bool typeToolActive()
{
    return KoToolManager::instance()->activeToolId() == QLatin1String(TypeToolId);
}

KoToolBase *typeTool(KisViewManager *view)
{
    if (!view || !view->canvasBase()) return nullptr;
    return KoToolManager::instance()->toolById(view->canvasBase(), QString::fromLatin1(TypeToolId));
}

KoSvgTextPropertyData withChanges(KoSvgTextPropertyData data, const KoSvgTextProperties &props,
                                  const QSet<KoSvgTextProperties::PropertyId> &remove)
{
    Q_FOREACH (KoSvgTextProperties::PropertyId id, props.properties()) {
        data.commonProperties.setProperty(id, props.property(id));
        data.tristate.remove(id);
    }
    Q_FOREACH (KoSvgTextProperties::PropertyId id, remove) {
        data.commonProperties.removeProperty(id);
        data.tristate.remove(id);
    }
    return data;
}

QString englishLabel(const QHash<QLocale, QString> &labels)
{
    if (labels.isEmpty()) return QString();
    const QString en = labels.value(QLocale(QLocale::English));
    return en.isEmpty() ? labels.values().first() : en;
}
}

KoSvgTextShape *textShape(KisNodeSP node)
{
    KisShapeLayer *layer = dynamic_cast<KisShapeLayer *>(node.data());
    if (!layer) return nullptr;
    const QList<KoShape *> shapes = layer->shapes();
    if (shapes.size() != 1) return nullptr;
    return dynamic_cast<KoSvgTextShape *>(shapes.first());
}

bool isTypeLayer(KisNodeSP node)
{
    return textShape(node) != nullptr;
}

KisNodeSP layerOf(KoSvgTextShape *shape)
{
    if (!shape) return KisNodeSP();
    KoShapeContainer *parent = shape->parent();
    while (parent) {
        if (KisShapeLayer *layer = dynamic_cast<KisShapeLayer *>(parent)) return KisNodeSP(layer);
        parent = parent->parent();
    }
    return KisNodeSP();
}

QString placeholderName()
{
    return i18nc("name of a new type layer before anything is typed", "Layer");
}

QString nameForText(const QString &plainText)
{
    QString text = plainText;
    text.replace(QChar(QChar::LineSeparator), QLatin1Char('\n'));
    text.replace(QChar(QChar::ParagraphSeparator), QLatin1Char('\n'));
    QString line = text.section(QLatin1Char('\n'), 0, 0).simplified();
    if (line.isEmpty()) line = text.simplified();
    if (line.isEmpty()) return QString();
    if (line.size() > 40) line = line.left(40).trimmed();
    return line;
}

void refreshName(KisNodeSP node, const QString &nameBeforeEdit)
{
    KoSvgTextShape *shape = textShape(node);
    if (!shape) return;
    const QString current = node->name();
    const bool auto_ = current == nameBeforeEdit || current == placeholderName() ||
                       current.startsWith(i18n("Vector Layer"));
    if (!auto_) return;   // the user named it
    const QString fromText = nameForText(shape->plainText());
    if (!fromText.isEmpty() && fromText != current) {
        node->setName(fromText);
    }
}

bool isEditing(KisViewManager *view)
{
    return typeToolActive() && selectedTextShape(view);
}

KoSvgTextProperties currentProperties(KisViewManager *view)
{
    KoSvgTextProperties result;
    if (!view) return KoSvgTextProperties::defaultProperties();
    KisCanvasResourceProvider *provider = view->canvasResourceProvider();

    if (isEditing(view) && provider) {
        const KoSvgTextPropertyData chars = provider->characterTextPropertyData();
        const KoSvgTextPropertyData text = provider->textPropertyData();
        result = text.commonProperties;
        Q_FOREACH (KoSvgTextProperties::PropertyId id, chars.inheritedProperties.properties()) {
            result.setProperty(id, chars.inheritedProperties.property(id));
        }
        if (chars.enabled) {
            Q_FOREACH (KoSvgTextProperties::PropertyId id, chars.commonProperties.properties()) {
                result.setProperty(id, chars.commonProperties.property(id));
            }
        }
    } else if (KoSvgTextShape *shape = textShape(view->activeNode())) {
        result = shape->textProperties();
        if (!result.hasProperty(KoSvgTextProperties::FillId) && shape->background()) {
            result.setProperty(KoSvgTextProperties::FillId,
                               QVariant::fromValue(KoSvgText::BackgroundProperty(shape->background())));
        }
    } else if (provider) {
        result = provider->textPropertyData().commonProperties;
    }
    result.inheritFrom(KoSvgTextProperties::defaultProperties(), true);
    return result;
}

void applyProperties(KisViewManager *view, const KoSvgTextProperties &props,
                     const QSet<KoSvgTextProperties::PropertyId> &remove)
{
    if (!view) return;
    KisCanvasResourceProvider *provider = view->canvasResourceProvider();
    if (!provider) return;

    if (isEditing(view)) {
        const KoSvgTextPropertyData chars = provider->characterTextPropertyData();
        if (chars.enabled && chars.spanSelection) {
            // highlighted text: just those characters
            provider->setCharacterPropertyData(withChanges(chars, props, remove));
        } else {
            // only a caret: the whole text, like changing the layer
            provider->setTextPropertyData(withChanges(provider->textPropertyData(), props, remove));
        }
        return;
    }

    if (KoSvgTextShape *shape = textShape(view->activeNode())) {
        KisCanvas2 *canvas = view->canvasBase();
        if (canvas) {
            canvas->addCommand(new KoShapeMergeTextPropertiesCommand({shape}, props, remove));
        }
        return;
    }

    // nothing selected: the settings for the next text
    KoSvgTextPropertyData data = provider->textPropertyData();
    provider->setTextPropertyData(withChanges(data, props, remove));
}

void commitEdit(KisViewManager *view)
{
    if (KoToolBase *tool = typeTool(view)) {
        QMetaObject::invokeMethod(tool, "commitTypeEdit");
    }
}

void cancelEdit(KisViewManager *view)
{
    if (KoToolBase *tool = typeTool(view)) {
        QMetaObject::invokeMethod(tool, "cancelTypeEdit");
    }
}

void editAllText(KisViewManager *view, KisNodeSP node)
{
    KoSvgTextShape *shape = textShape(node);
    if (!view || !shape || !view->canvasBase()) return;
    if (view->activeNode() != node) {
        view->nodeManager()->slotNonUiActivatedNode(node);
    }
    KoToolManager::instance()->switchToolRequested(QString::fromLatin1(TypeToolId));
    QPointer<KisCanvas2> canvas = view->canvasBase();
    QMetaObject::invokeMethod(qApp, [canvas, view, shape]() {
        if (!canvas) return;
        KoSelection *selection = canvas->selectedShapesProxy()->selection();
        if (!selection) return;
        selection->deselectAll();
        selection->select(shape);
        if (KoToolBase *tool = typeTool(view)) {
            QMetaObject::invokeMethod(tool, "selectAllTypeText", Qt::QueuedConnection);
        }
    }, Qt::QueuedConnection);
}

// ---- fonts ----

QStringList fontFamilies()
{
    static QStringList cache;
    if (cache.isEmpty()) {
        QSet<QString> seen;
        Q_FOREACH (const KoFontFamilyWWSRepresentation &rep, KoFontRegistry::instance()->collectRepresentations()) {
            const QString name = rep.fontFamilyName;
            if (!name.isEmpty() && !seen.contains(name)) {
                seen.insert(name);
                cache << name;
            }
        }
        std::sort(cache.begin(), cache.end(), [](const QString &a, const QString &b) {
            return a.compare(b, Qt::CaseInsensitive) < 0;
        });
    }
    return cache;
}

QString fontFamily(const KoSvgTextProperties &props)
{
    const QStringList families = props.propertyOrDefault(KoSvgTextProperties::FontFamiliesId).toStringList();
    return families.isEmpty() ? QString() : families.first();
}

QList<FontStyleEntry> fontStyles(const QString &family)
{
    QList<FontStyleEntry> result;
    std::optional<KoFontFamilyWWSRepresentation> rep = KoFontRegistry::instance()->representationByFamilyName(family);
    if (rep) {
        Q_FOREACH (const KoSvgText::FontFamilyStyleInfo &info, rep->styles) {
            FontStyleEntry e;
            e.label = englishLabel(info.localizedLabels);
            e.weight = qRound(info.instanceCoords.value(QStringLiteral("wght"), 400));
            e.width = qRound(info.instanceCoords.value(QStringLiteral("wdth"), 100));
            e.italic = info.isItalic;
            e.oblique = info.isOblique;
            if (e.label.isEmpty()) {
                e.label = e.weight >= 700 ? i18n("Bold") : i18n("Regular");
                if (e.italic || e.oblique) e.label += QLatin1Char(' ') + i18n("Italic");
            }
            result << e;
        }
    }
    if (result.isEmpty()) {
        // faux styles, as the classic editor offers for single-style fonts
        result << FontStyleEntry{i18n("Regular"), 400, 100, false, false}
               << FontStyleEntry{i18n("Italic"), 400, 100, true, false}
               << FontStyleEntry{i18n("Bold"), 700, 100, false, false}
               << FontStyleEntry{i18n("Bold Italic"), 700, 100, true, false};
    }
    return result;
}

int matchStyle(const QList<FontStyleEntry> &styles, const KoSvgTextProperties &props)
{
    const int weight = props.propertyOrDefault(KoSvgTextProperties::FontWeightId).toInt();
    const int width = props.propertyOrDefault(KoSvgTextProperties::FontStretchId).toInt();
    const KoSvgText::CssFontStyleData style =
        props.propertyOrDefault(KoSvgTextProperties::FontStyleId).value<KoSvgText::CssFontStyleData>();
    const bool slanted = style.style != QFont::StyleNormal;
    int best = -1;
    int bestScore = INT_MAX;
    for (int i = 0; i < styles.size(); ++i) {
        const FontStyleEntry &e = styles.at(i);
        const int score = qAbs(e.weight - weight) + qAbs(e.width - width) * 4 +
                          ((e.italic || e.oblique) != slanted ? 1000 : 0);
        if (score < bestScore) {
            bestScore = score;
            best = i;
        }
    }
    return best;
}

KoSvgTextProperties styleProperties(const FontStyleEntry &style)
{
    KoSvgTextProperties p;
    p.setProperty(KoSvgTextProperties::FontWeightId, style.weight);
    p.setProperty(KoSvgTextProperties::FontStretchId, style.width);
    KoSvgText::CssFontStyleData slant(style.italic ? QFont::StyleItalic
                                      : style.oblique ? QFont::StyleOblique : QFont::StyleNormal);
    p.setProperty(KoSvgTextProperties::FontStyleId, QVariant::fromValue(slant));
    return p;
}

// ---- character ----

qreal fontSize(const KoSvgTextProperties &props)
{
    return props.propertyOrDefault(KoSvgTextProperties::FontSizeId).value<KoSvgText::CssLengthPercentage>().value;
}

qreal leading(const KoSvgTextProperties &props)
{
    const KoSvgText::LineHeightInfo info =
        props.propertyOrDefault(KoSvgTextProperties::LineHeightId).value<KoSvgText::LineHeightInfo>();
    if (info.isNormal) return -1;
    if (info.isNumber) return info.value * fontSize(props);
    if (info.length.unit == KoSvgText::CssLengthPercentage::Em) return info.length.value * fontSize(props);
    if (info.length.unit == KoSvgText::CssLengthPercentage::Percentage) return info.length.value * fontSize(props);
    return info.length.value;
}

KoSvgTextProperties leadingProperties(qreal pt)
{
    KoSvgText::LineHeightInfo info;
    if (pt < 0) {
        info.isNormal = true;
    } else {
        info.isNormal = false;
        info.isNumber = false;
        info.length = KoSvgText::CssLengthPercentage(pt);
    }
    KoSvgTextProperties p;
    p.setProperty(KoSvgTextProperties::LineHeightId, QVariant::fromValue(info));
    return p;
}

int kerning(const KoSvgTextProperties &props)
{
    const KoSvgText::AutoValue v = props.propertyOrDefault(KoSvgTextProperties::KerningId).value<KoSvgText::AutoValue>();
    return v.isAuto ? 0 : 2;
}

int tracking(const KoSvgTextProperties &props)
{
    const KoSvgText::AutoLengthPercentage v =
        props.propertyOrDefault(KoSvgTextProperties::LetterSpacingId).value<KoSvgText::AutoLengthPercentage>();
    if (v.isAuto) return 0;
    if (v.length.unit == KoSvgText::CssLengthPercentage::Em) return qRound(v.length.value * 1000);
    const qreal size = fontSize(props);
    return size > 0 ? qRound(v.length.value / size * 1000) : 0;
}

QColor color(const KoSvgTextProperties &props)
{
    QSharedPointer<KoShapeBackground> bg = props.background();
    if (KoColorBackground *c = dynamic_cast<KoColorBackground *>(bg.data())) return c->color();
    return QColor(Qt::black);
}

KoSvgTextProperties colorProperties(const QColor &color)
{
    QSharedPointer<KoColorBackground> bg(new KoColorBackground(color));
    KoSvgTextProperties p;
    p.setProperty(KoSvgTextProperties::FillId, QVariant::fromValue(KoSvgText::BackgroundProperty(bg)));
    return p;
}

int antiAlias(const KoSvgTextProperties &props)
{
    if (!props.hasProperty(KoSvgTextProperties::TextRenderingId)) return 1;   // Sharp, the default
    switch (props.property(KoSvgTextProperties::TextRenderingId).toInt()) {
    case KoSvgText::RenderingOptimizeSpeed: return 0;
    case KoSvgText::RenderingOptimizeLegibility: return 2;
    case KoSvgText::RenderingGeometricPrecision: return 4;
    default: return 1;
    }
}

KoSvgTextProperties antiAliasProperties(int mode)
{
    // the text engine has four rendering modes for the classic editor's five
    KoSvgText::TextRendering r = KoSvgText::RenderingAuto;
    switch (mode) {
    case 0: r = KoSvgText::RenderingOptimizeSpeed; break;
    case 2: r = KoSvgText::RenderingOptimizeLegibility; break;
    case 3: r = KoSvgText::RenderingOptimizeLegibility; break;
    case 4: r = KoSvgText::RenderingGeometricPrecision; break;
    default: r = KoSvgText::RenderingAuto; break;
    }
    KoSvgTextProperties p;
    p.setProperty(KoSvgTextProperties::TextRenderingId, int(r));
    return p;
}

// ---- paragraph ----

int align(const KoSvgTextProperties &props)
{
    const bool paragraph = props.hasProperty(KoSvgTextProperties::InlineSizeId) &&
        !props.property(KoSvgTextProperties::InlineSizeId).value<KoSvgText::AutoValue>().isAuto;
    if (paragraph) {
        const int all = props.propertyOrDefault(KoSvgTextProperties::TextAlignAllId).toInt();
        if (all == KoSvgText::AlignJustify) {
            switch (props.propertyOrDefault(KoSvgTextProperties::TextAlignLastId).toInt()) {
            case KoSvgText::AlignCenter: return JustifyCenter;
            case KoSvgText::AlignEnd: case KoSvgText::AlignRight: return JustifyRight;
            case KoSvgText::AlignJustify: return JustifyAll;
            default: return JustifyLeft;
            }
        }
        if (all == KoSvgText::AlignCenter) return AlignCenter;
        if (all == KoSvgText::AlignEnd || all == KoSvgText::AlignRight) return AlignRight;
        return AlignLeft;
    }
    switch (props.propertyOrDefault(KoSvgTextProperties::TextAnchorId).toInt()) {
    case KoSvgText::AnchorMiddle: return AlignCenter;
    case KoSvgText::AnchorEnd: return AlignRight;
    default: return AlignLeft;
    }
}

KoSvgTextProperties alignProperties(int a)
{
    KoSvgTextProperties p;
    KoSvgText::TextAnchor anchor = KoSvgText::AnchorStart;
    KoSvgText::TextAlign all = KoSvgText::AlignStart;
    KoSvgText::TextAlign last = KoSvgText::AlignLastAuto;
    switch (a) {
    case AlignCenter: anchor = KoSvgText::AnchorMiddle; all = KoSvgText::AlignCenter; break;
    case AlignRight: anchor = KoSvgText::AnchorEnd; all = KoSvgText::AlignEnd; break;
    case JustifyLeft: all = KoSvgText::AlignJustify; last = KoSvgText::AlignStart; break;
    case JustifyCenter: all = KoSvgText::AlignJustify; last = KoSvgText::AlignCenter; anchor = KoSvgText::AnchorMiddle; break;
    case JustifyRight: all = KoSvgText::AlignJustify; last = KoSvgText::AlignEnd; anchor = KoSvgText::AnchorEnd; break;
    case JustifyAll: all = KoSvgText::AlignJustify; last = KoSvgText::AlignJustify; break;
    default: break;
    }
    p.setProperty(KoSvgTextProperties::TextAnchorId, int(anchor));
    p.setProperty(KoSvgTextProperties::TextAlignAllId, int(all));
    p.setProperty(KoSvgTextProperties::TextAlignLastId, int(last));
    return p;
}

bool isVertical(const KoSvgTextProperties &props)
{
    return props.propertyOrDefault(KoSvgTextProperties::WritingModeId).toInt() != KoSvgText::HorizontalTB;
}

KoSvgTextProperties orientationProperties(bool vertical)
{
    KoSvgTextProperties p;
    p.setProperty(KoSvgTextProperties::WritingModeId,
                  int(vertical ? KoSvgText::VerticalRL : KoSvgText::HorizontalTB));
    if (vertical) {
        p.setProperty(KoSvgTextProperties::TextOrientationId, int(KoSvgText::OrientationUpright));
    }
    return p;
}

// ---- Type Options ----

namespace {
const char *featureTag(TypeOption o)
{
    switch (o) {
    case Swash: return "swsh";
    case StylisticAlternates: return "salt";
    case TitlingAlternates: return "titl";
    default: return nullptr;
    }
}
}

bool typeOption(const KoSvgTextProperties &props, TypeOption option)
{
    using P = KoSvgTextProperties;
    switch (option) {
    case AllCaps:
        return props.propertyOrDefault(P::TextTransformId).value<KoSvgText::TextTransformInfo>().capitals ==
               KoSvgText::TextTransformUppercase;
    case SmallCaps:
        return props.propertyOrDefault(P::FontVariantCapsId).toInt() == KoSvgText::CapsSmall;
    case Superscript:
        return props.propertyOrDefault(P::FontVariantPositionId).toInt() == KoSvgText::PositionSuper;
    case Subscript:
        return props.propertyOrDefault(P::FontVariantPositionId).toInt() == KoSvgText::PositionSub;
    case Underline:
        return props.propertyOrDefault(P::TextDecorationLineId).value<KoSvgText::TextDecorations>()
            .testFlag(KoSvgText::DecorationUnderline);
    case Strikethrough:
        return props.propertyOrDefault(P::TextDecorationLineId).value<KoSvgText::TextDecorations>()
            .testFlag(KoSvgText::DecorationLineThrough);
    case Ordinals:
        return props.propertyOrDefault(P::FontVariantNumericId).value<KoSvgText::FontFeatureNumeric>().ordinals;
    case Fractions:
        return props.propertyOrDefault(P::FontVariantNumericId).value<KoSvgText::FontFeatureNumeric>().fractions !=
               KoSvgText::NumericFractionsNormal;
    case OldStyleFigures:
        return props.propertyOrDefault(P::FontVariantNumericId).value<KoSvgText::FontFeatureNumeric>().style ==
               KoSvgText::NumericFigureStyleOld;
    case Ligatures:
        return props.propertyOrDefault(P::FontVariantLigatureId).value<KoSvgText::FontFeatureLigatures>().commonLigatures;
    case DiscretionaryLigatures:
        return props.propertyOrDefault(P::FontVariantLigatureId).value<KoSvgText::FontFeatureLigatures>().discretionaryLigatures;
    case ContextualAlternates:
        return props.propertyOrDefault(P::FontVariantLigatureId).value<KoSvgText::FontFeatureLigatures>().contextualAlternates;
    case Swash:
    case StylisticAlternates:
    case TitlingAlternates:
        return props.propertyOrDefault(P::FontFeatureSettingsId).toMap().value(QLatin1String(featureTag(option))).toInt() > 0;
    default:
        return false;
    }
}

KoSvgTextProperties typeOptionProperties(const KoSvgTextProperties &current, TypeOption option, bool on)
{
    using P = KoSvgTextProperties;
    KoSvgTextProperties p;
    switch (option) {
    case AllCaps: {
        KoSvgText::TextTransformInfo t = current.propertyOrDefault(P::TextTransformId).value<KoSvgText::TextTransformInfo>();
        t.capitals = on ? KoSvgText::TextTransformUppercase : KoSvgText::TextTransformNone;
        p.setProperty(P::TextTransformId, QVariant::fromValue(t));
        break;
    }
    case SmallCaps:
        p.setProperty(P::FontVariantCapsId, int(on ? KoSvgText::CapsSmall : KoSvgText::CapsNormal));
        break;
    case Superscript:
    case Subscript: {
        // one or the other, like the classic editor
        const KoSvgText::FontFeaturePosition pos = !on ? KoSvgText::PositionNormal
            : option == Superscript ? KoSvgText::PositionSuper : KoSvgText::PositionSub;
        p.setProperty(P::FontVariantPositionId, int(pos));
        break;
    }
    case Underline:
    case Strikethrough: {
        KoSvgText::TextDecorations d = current.propertyOrDefault(P::TextDecorationLineId).value<KoSvgText::TextDecorations>();
        d.setFlag(option == Underline ? KoSvgText::DecorationUnderline : KoSvgText::DecorationLineThrough, on);
        p.setProperty(P::TextDecorationLineId, QVariant::fromValue(d));
        break;
    }
    case Ordinals:
    case Fractions:
    case OldStyleFigures: {
        KoSvgText::FontFeatureNumeric n = current.propertyOrDefault(P::FontVariantNumericId).value<KoSvgText::FontFeatureNumeric>();
        if (option == Ordinals) n.ordinals = on;
        else if (option == Fractions) n.fractions = on ? KoSvgText::NumericFractionsDiagonal : KoSvgText::NumericFractionsNormal;
        else n.style = on ? KoSvgText::NumericFigureStyleOld : KoSvgText::NumericFigureStyleNormal;
        p.setProperty(P::FontVariantNumericId, QVariant::fromValue(n));
        break;
    }
    case Ligatures:
    case DiscretionaryLigatures:
    case ContextualAlternates: {
        KoSvgText::FontFeatureLigatures l = current.propertyOrDefault(P::FontVariantLigatureId).value<KoSvgText::FontFeatureLigatures>();
        if (option == Ligatures) l.commonLigatures = on;
        else if (option == DiscretionaryLigatures) l.discretionaryLigatures = on;
        else l.contextualAlternates = on;
        p.setProperty(P::FontVariantLigatureId, QVariant::fromValue(l));
        break;
    }
    case Swash:
    case StylisticAlternates:
    case TitlingAlternates: {
        QVariantMap map = current.propertyOrDefault(P::FontFeatureSettingsId).toMap();
        const QString tag = QLatin1String(featureTag(option));
        if (on) map.insert(tag, 1);
        else map.remove(tag);
        p.setProperty(P::FontFeatureSettingsId, map);
        break;
    }
    default:
        break;
    }
    return p;
}

QString typeOptionName(TypeOption option)
{
    switch (option) {
    case AllCaps: return i18n("All Caps");
    case SmallCaps: return i18n("Small Caps");
    case Superscript: return i18n("Superscript");
    case Subscript: return i18n("Subscript");
    case Underline: return i18n("Underline");
    case Strikethrough: return i18n("Strikethrough");
    case Ordinals: return i18n("Ordinals");
    case Fractions: return i18n("Fractions");
    case Ligatures: return i18n("Standard Ligatures");
    case DiscretionaryLigatures: return i18n("Discretionary Ligatures");
    case Swash: return i18n("Swash");
    case StylisticAlternates: return i18n("Stylistic Alternates");
    case TitlingAlternates: return i18n("Titling Alternates");
    case ContextualAlternates: return i18n("Contextual Alternates");
    case OldStyleFigures: return i18n("Oldstyle Figures");
    default: return QString();
    }
}

// ---- icons (ImageStudio's own drawings, 18x18 grid) ----

namespace {
QByteArray iconSvg(const QString &name)
{
    static const QHash<QString, QByteArray> svgs = {
        {"type", R"(<path d="M3 3h12v3h-1.3l-.4-1.6H9.8V14l1.7.4V15H6.5v-.6L8.2 14V4.4H4.7L4.3 6H3z" fill="CURRENT"/>)"},
        {"orient", R"(<g fill="none" stroke="CURRENT" stroke-width="1.3"><path d="M2 3h7M5.5 3v7"/><path d="M11 6v9M9.5 7.5 11 6l1.5 1.5M9.5 13.5 11 15l1.5-1.5"/><path d="M13.5 3l2.5 2.5-2.5 2.5"/></g>)"},
        {"size", R"(<path fill="CURRENT" d="M7 3h9v2h-1l-.3-1H12.3v10l1.2.3v.7H9.5v-.7l1.2-.3V4H8.3L8 5H7zM1.5 8h5v1.4h-.6l-.2-.6H4.6V14l.8.3v.7H3v-.7l.8-.3V8.8H2.3l-.2.6h-.6z"/>)"},
        {"leading", R"(<g fill="none" stroke="CURRENT" stroke-width="1.2"><path d="M3 2v14M1.5 3.5 3 2l1.5 1.5M1.5 14.5 3 16l1.5-1.5"/><path d="M7 8.5 10 2l3 6.5M8.2 6h3.6"/><path d="M7 16l3-6.5 3 6.5M8.2 13.5h3.6"/></g>)"},
        {"kern", R"(<g fill="none" stroke="CURRENT" stroke-width="1.2"><path d="M1.5 3l3 9 3-9"/><path d="M8 14 11 3"/><path d="M11 12l3-9 3 9M12 9h4"/></g>)"},
        {"track", R"(<g fill="none" stroke="CURRENT" stroke-width="1.2"><path d="M2 2l2.5 7L7 2"/><path d="M8 9l2.5-7L13 9M9 6.5h3"/><path d="M2 14h14M4 12.5 2 14l2 1.5M14 12.5 16 14l-2 1.5"/></g>)"},
        {"aa", R"(<text x="0.5" y="14" font-size="12" font-family="sans-serif" font-weight="bold" fill="CURRENT">a</text><text x="9" y="14" font-size="12" font-family="sans-serif" fill="CURRENT" fill-opacity="0.6">a</text>)"},
        {"align_l", R"(<path stroke="CURRENT" stroke-width="1.4" d="M2 4h14M2 7h9M2 10h14M2 13h9"/>)"},
        {"align_c", R"(<path stroke="CURRENT" stroke-width="1.4" d="M2 4h14M4.5 7h9M2 10h14M4.5 13h9"/>)"},
        {"align_r", R"(<path stroke="CURRENT" stroke-width="1.4" d="M2 4h14M7 7h9M2 10h14M7 13h9"/>)"},
        {"just_l", R"(<path stroke="CURRENT" stroke-width="1.4" d="M2 4h14M2 7h14M2 10h14M2 13h8"/>)"},
        {"just_c", R"(<path stroke="CURRENT" stroke-width="1.4" d="M2 4h14M2 7h14M2 10h14M5 13h8"/>)"},
        {"just_r", R"(<path stroke="CURRENT" stroke-width="1.4" d="M2 4h14M2 7h14M2 10h14M8 13h8"/>)"},
        {"just_all", R"(<path stroke="CURRENT" stroke-width="1.4" d="M2 4h14M2 7h14M2 10h14M2 13h14"/>)"},
        {"warp", R"(<g fill="none" stroke="CURRENT" stroke-width="1.3"><path d="M2 4h6M5 4v7"/><path d="M2 14c4-3 10-3 14 0"/><path d="M10 8c2-1.5 4-1.5 6 0"/></g>)"},
        {"panels", R"(<g fill="none" stroke="CURRENT" stroke-width="1.2"><rect x="2" y="2.5" width="14" height="13" rx="1"/><path d="M5 6h3M6.5 6v6M10 6h3.5M10 8.5h3.5M10 11h3.5"/></g>)"},
        {"cancel", R"(<g fill="none" stroke="CURRENT" stroke-width="1.6"><circle cx="9" cy="9" r="6.3"/><path d="M4.6 13.4 13.4 4.6"/></g>)"},
        {"commit", R"(<path fill="none" stroke="CURRENT" stroke-width="1.8" d="M3 9.5 7 13.5 15 4.5"/>)"},
        {"opt_allcaps", R"(<text x="0" y="14" font-size="11" font-family="serif" fill="CURRENT">TT</text>)"},
        {"opt_smallcaps", R"(<text x="0" y="14" font-size="11" font-family="serif" fill="CURRENT">T</text><text x="8" y="14" font-size="8" font-family="serif" fill="CURRENT">T</text>)"},
        {"opt_super", R"(<text x="1" y="15" font-size="12" font-family="serif" fill="CURRENT">T</text><text x="10" y="7" font-size="7" font-family="serif" fill="CURRENT">1</text>)"},
        {"opt_sub", R"(<text x="1" y="13" font-size="12" font-family="serif" fill="CURRENT">T</text><text x="10" y="17" font-size="7" font-family="serif" fill="CURRENT">1</text>)"},
        {"opt_underline", R"(<text x="4" y="13" font-size="12" font-family="serif" fill="CURRENT">T</text><path stroke="CURRENT" stroke-width="1.2" d="M3 16h12"/>)"},
        {"opt_strike", R"(<text x="4" y="14" font-size="12" font-family="serif" fill="CURRENT">T</text><path stroke="CURRENT" stroke-width="1.2" d="M3 9.5h12"/>)"},
        {"opt_ordinals", R"(<text x="1" y="15" font-size="12" font-family="serif" fill="CURRENT">1</text><text x="8" y="8" font-size="7" font-family="serif" fill="CURRENT">st</text>)"},
        {"opt_fractions", R"(<text x="1" y="8" font-size="7" font-family="serif" fill="CURRENT">1</text><path stroke="CURRENT" stroke-width="1.1" d="M5 15 13 3"/><text x="11" y="16" font-size="7" font-family="serif" fill="CURRENT">2</text>)"},
        {"opt_liga", R"(<text x="2" y="14" font-size="13" font-family="serif" fill="CURRENT">fi</text>)"},
        {"opt_dlig", R"(<text x="1" y="14" font-size="12" font-family="serif" font-style="italic" fill="CURRENT">ct</text>)"},
        {"opt_swash", R"(<text x="3" y="14" font-size="13" font-family="serif" font-style="italic" fill="CURRENT">A</text><path fill="none" stroke="CURRENT" stroke-width="1" d="M2 15c4 2 10 1 14-3"/>)"},
        {"opt_salt", R"(<text x="3" y="14" font-size="13" font-family="serif" fill="CURRENT">a</text><circle cx="14" cy="5" r="1.4" fill="CURRENT"/>)"},
        {"opt_titl", R"(<text x="0" y="14" font-size="11" font-family="serif" fill="CURRENT">aa</text><path stroke="CURRENT" stroke-width="1" d="M1 3h16"/>)"},
        {"opt_calt", R"(<text x="3" y="14" font-size="13" font-family="serif" font-style="italic" fill="CURRENT">T</text><path fill="none" stroke="CURRENT" stroke-width="1" d="M12 4c2 0 3 1 3 3"/>)"},
        {"opt_onum", R"(<text x="2" y="14" font-size="12" font-family="serif" fill="CURRENT">0</text><text x="9" y="16" font-size="9" font-family="serif" fill="CURRENT">9</text>)"},
    };
    const QByteArray body = svgs.value(name);
    if (body.isEmpty()) return QByteArray();
    return QByteArray(R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 18 18">)") + body + "</svg>";
}

QPixmap renderSvg(QByteArray svg, const QColor &c, int size, qreal dpr)
{
    svg.replace("CURRENT", c.name().toLatin1());
    QSvgRenderer renderer(svg);
    QPixmap pm(QSize(size, size) * dpr);
    pm.fill(Qt::transparent);
    {
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        renderer.render(&p, QRectF(QPointF(0, 0), QSizeF(pm.size())));
    }
    pm.setDevicePixelRatio(dpr);
    return pm;
}
}

QIcon icon(const QString &name, const QWidget *w)
{
    const QPalette pal = w ? w->palette() : QApplication::palette();
    const QColor fg = pal.color(QPalette::Active, QPalette::WindowText);
    const QColor dis = pal.color(QPalette::Disabled, QPalette::WindowText);
    const qreal dpr = qApp ? qApp->devicePixelRatio() : 1.0;

    // ImageStudio: the Layers panel draws every type layer row with this on
    // each repaint; ten SVG renders per row per repaint made the panel slow,
    // so icons are kept per name, colors and pixel ratio
    const QString key = name + QLatin1Char('|') + fg.name(QColor::HexArgb) + QLatin1Char('|') +
        dis.name(QColor::HexArgb) + QLatin1Char('|') + QString::number(dpr);
    static QHash<QString, QIcon> s_cache;
    auto cached = s_cache.constFind(key);
    if (cached != s_cache.constEnd()) return cached.value();
    if (s_cache.size() > 512) s_cache.clear();

    const QByteArray svg = iconSvg(name);
    if (svg.isEmpty()) return QIcon();
    QIcon result;
    for (int size : {16, 18, 20, 24, 32}) {
        result.addPixmap(renderSvg(svg, fg, size, dpr), QIcon::Normal);
        result.addPixmap(renderSvg(svg, dis, size, dpr), QIcon::Disabled);
    }
    s_cache.insert(key, result);
    return result;
}

}
