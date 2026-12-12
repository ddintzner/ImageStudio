/*
  SPDX-FileCopyrightText: 2006 Gábor Lehel <illissius@gmail.com>
  SPDX-FileCopyrightText: 2008 Cyrille Berger <cberger@cberger.net>
  SPDX-FileCopyrightText: 2011 José Luis Vergara <pentalis@gmail.com>

  SPDX-License-Identifier: LGPL-2.0-or-later
*/
#include "KisTypeLayerUtils.h"
#include "KisShapeLayerUtils.h"
#include "kis_config.h"
#include "NodeDelegate.h"
#include <QPainterPath>

#include <KisImageStudioAdjustments.h>
#include "kis_node_model.h"
#include "NodeToolTip.h"
#include "NodeView.h"
#include "KisPart.h"
#include "input/kis_input_manager.h"

#include <QtDebug>
#include <QApplication>
#include <QKeyEvent>
#include <QLineEdit>
#include <QModelIndex>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QStyle>
#include <QStyleOptionViewItem>
#include <QBitmap>
#include <QToolTip>

#include <klocalizedstring.h>
#include "kis_node_view_color_scheme.h"
#include "kis_icon_utils.h"
#include "kis_layer_properties_icons.h"
#include "krita_utils.h"
#include "kis_config_notifier.h"
#include <kis_painting_tweaks.h>

typedef KisBaseNode::Property* OptionalProperty;

#include <kis_base_node.h>

class NodeDelegate::Private
{
public:
    Private(NodeDelegate *_q, NodeView *_view) : q(_q), view(_view), edit(0), tip(_view) { }

    NodeDelegate *q;

    NodeView *view;
    QPointer<QWidget> edit;
    NodeToolTip tip;

    QImage checkers;
    QColor checkersColor1;
    QColor checkersColor2;

    QRect thumbnailGeometry;
    int thumbnailSize {-1};
    int rowHeight {-1};

    QList<QModelIndex> shiftClickedIndexes;

    enum StasisOperation {
        Record,
        Review,
        Restore
    };

    QList<OptionalProperty> rightmostProperties(const KisBaseNode::PropertyList &props) const;
    int numProperties(const QModelIndex &index) const;
    OptionalProperty findProperty(KisBaseNode::PropertyList &props, const OptionalProperty &refProp) const;
    OptionalProperty findVisibilityProperty(KisBaseNode::PropertyList &props) const;

    void toggleProperty(KisBaseNode::PropertyList &props, const OptionalProperty clickedProperty, const Qt::KeyboardModifiers modifier, const QModelIndex &index);
    void togglePropertyRecursive(const QModelIndex &root, const OptionalProperty &clickedProperty, const QList<QModelIndex> &items, StasisOperation record, bool mode);

    bool stasisIsDirty(const QModelIndex &root, const OptionalProperty &clickedProperty, bool on = false, bool off = false);
    void resetPropertyStateRecursive(const QModelIndex &root, const OptionalProperty &clickedProperty);
    void restorePropertyInStasisRecursive(const QModelIndex &root, const OptionalProperty &clickedProperty);

    bool checkImmediateStasis(const QModelIndex &root, const OptionalProperty &clickedProperty);

    void getParentsIndex(QList<QModelIndex> &items, const QModelIndex &index);
    void getChildrenIndex(QList<QModelIndex> &items, const QModelIndex &index);
    void getSiblingsIndex(QList<QModelIndex> &items, const QModelIndex &index);
    boost::optional<KisBaseNode::Property>
    propForMousePos(const QModelIndex &index, const QPoint &mousePos, const QStyleOptionViewItem &option);
};

NodeDelegate::NodeDelegate(NodeView *view, QObject *parent)
    : QAbstractItemDelegate(parent)
    , d(new Private(this, view))
{
    QApplication::instance()->installEventFilter(this);
    connect(KisConfigNotifier::instance(), SIGNAL(configChanged()), SLOT(slotConfigChanged()));
    connect(this, SIGNAL(resetVisibilityStasis()), SLOT(slotResetState()));
    slotConfigChanged();
}

NodeDelegate::~NodeDelegate()
{
    delete d;
}

// ImageStudio: effects stack metrics (logical px)
// ImageStudio: the hidden-layer box in the eye column, in logical px
static constexpr int HIDDEN_BOX = 12;
static constexpr int FX_ROW_H = 18;     // one line of the stack
static constexpr int FX_EYE = 14;       // eye of an effects line
static constexpr int FX_INDENT = 18;    // effects are indented under "Effects"
static constexpr int FX_BADGE_W = 32;   // fx glyph and chevron at the row's right
static constexpr int FX_BOTTOM_PAD = 6; // room under the last effect, before the row gap

QSize NodeDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    KisNodeViewColorScheme scm;
    // ImageStudio: an open effects stack makes the row taller, in every
    // column, so the eye column keeps the same height
    const int fxRows = effectsRowCount(index);
    const int height = d->rowHeight + fxRows * FX_ROW_H + (fxRows ? FX_BOTTOM_PAD : 0);
    if (index.column() == NodeView::VISIBILITY_COL) {
        return QSize(scm.visibilityColumnWidth(), height);
    }
    return QSize(option.rect.width(), height);
}

static constexpr int ROW_GAP = 2;

// ImageStudio: row layout like the classic editor's Layers panel. A group
// row starts with a disclosure arrow and a folder; a layer row with its
// thumbnail. A layer mask is drawn on its layer's row, after a link icon.
static constexpr int GROUP_ARROW_W = 18;
static constexpr int GROUP_FOLDER_W = 22;
static constexpr int ROW_ICON_SIZE = 16;
static constexpr int MASK_LINK_W = 22;
static constexpr int MASK_LINK_ICON = 20; // chain about the thumbnail's height, like the classic editor

// a rect \p offset pixels from the start of the row (left, or right in RTL)
static QRect rowRect(const QStyleOptionViewItem &option, int offset, int width, int top, int height)
{
    QRect rc(0, top, width, height);
    if (option.direction == Qt::RightToLeft) {
        rc.moveRight(option.rect.right() - offset);
    } else {
        rc.moveLeft(option.rect.left() + offset);
    }
    return rc;
}

static bool isGroupRow(const QModelIndex &index)
{
    return index.data(KisNodeModel::IsGroupRole).toBool();
}

static QRect centeredSquare(const QRect &rc, int size)
{
    return QRect(rc.center().x() - size / 2 + 1, rc.center().y() - size / 2 + 1, size, size);
}

void NodeDelegate::paint(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &index) const
{
    p->save();

    {
        QStyleOptionViewItem fullOption = getOptions(o, index);
        // ImageStudio: the layer's own row; an open effects stack is drawn
        // in the rest of the item's height
        QStyleOptionViewItem option = mainRowOption(fullOption);
        QStyle *style = option.widget ? option.widget->style() : QApplication::style();

        // ImageStudio: each layer row is a light gray tile with a small dark
        // gap under it, like the classic desktop editor's Layers panel.
        {
            const QPalette &pal = option.palette;
            const QColor gap = pal.color(QPalette::Window).darker(135);
            const QColor tile = KisPaintingTweaks::blendColors(pal.color(QPalette::Text),
                                                               pal.color(QPalette::Window), 0.10);
            p->fillRect(fullOption.rect, gap);
            p->fillRect(fullOption.rect.adjusted(0, 0, 0, -ROW_GAP), tile);
        }
        {
            QStyleOptionViewItem highlight = option;
            highlight.rect.adjust(0, 0, 0, -ROW_GAP);
            style->drawPrimitive(QStyle::PE_PanelItemViewItem, &highlight, p, option.widget);
        }

        // ImageStudio: a hidden layer keeps its thumbnail and name at full
        // strength, as in the classic editor; only its eye changes to an
        // empty box (ShouldGrayOutRole is no longer used for drawing)

        drawFrame(p, option, index);

        if (index.column() == NodeView::SELECTED_COL) {
            drawSelectedButton(p, option, index, style);
        } else if (index.column() == NodeView::VISIBILITY_COL) {
            // ImageStudio: a layer color fills the eye cell, down through
            // its effects stack, like the classic editor
            drawColorLabel(p, fullOption, index);
            drawVisibilityIcon(p, option, index); // TODO hide when dragging
        } else {
            p->setFont(option.font);
            drawThumbnail(p, option, index);
            drawText(p, option, index); // BUG: Creating group moves things around (RTL-layout alignment)
            drawIcons(p, option, index);
            drawFxBadge(p, option, index);
            drawDecoration(p, option, index);
            drawExpandButton(p, option, index);
            drawAnimatedDecoration(p, option, index);

            drawProgressBar(p, option, index);
            drawEffects(p, fullOption, index);
        }
    }
    p->restore();
}

bool NodeDelegate::isThumbnailAt(const QStyleOptionViewItem &option, const QModelIndex &index, const QPoint &pos) const
{
    if (isGroupRow(index)) return false;
    const QRect rc = thumbnailClickRect(mainRowOption(option), index);
    return rc.isValid() && rc.contains(pos);
}

bool NodeDelegate::isMaskThumbnailAt(const QStyleOptionViewItem &option, const QModelIndex &index, const QPoint &pos) const
{
    const QRect rc = maskThumbnailClickRect(mainRowOption(option), index);
    return rc.isValid() && rc.contains(pos);
}

int NodeDelegate::effectsRowCount(const QModelIndex &index) const
{
    const QVariantList effects = index.data(KisNodeModel::LayerEffectsRole).toList();
    if (effects.isEmpty() || !index.data(KisNodeModel::LayerEffectsExpandedRole).toBool()) return 0;
    return 1 + effects.size();
}

int NodeDelegate::effectsRowAt(const QStyleOptionViewItem &option, const QModelIndex &index, const QPoint &pos) const
{
    const int rows = effectsRowCount(index);
    const int top = option.rect.top() + d->rowHeight;
    if (!rows || pos.y() < top || pos.x() < option.rect.left() || pos.x() > option.rect.right()) return -1;
    const int row = (pos.y() - top) / FX_ROW_H;
    return row < rows ? row : -1;
}

QStyleOptionViewItem NodeDelegate::mainRowOption(const QStyleOptionViewItem &option) const
{
    QStyleOptionViewItem main = option;
    main.rect.setHeight(qMin(option.rect.height(), d->rowHeight));
    return main;
}

QRect NodeDelegate::fxBadgeRect(const QStyleOptionViewItem &mainOption, const QModelIndex &index) const
{
    if (index.data(KisNodeModel::LayerEffectsRole).toList().isEmpty()) return QRect();
    QRect rc(0, mainOption.rect.top(), FX_BADGE_W, d->rowHeight - ROW_GAP);
    if (mainOption.direction == Qt::RightToLeft) {
        rc.moveLeft(mainOption.rect.left());
    } else {
        rc.moveRight(mainOption.rect.right());
    }
    return rc;
}

void NodeDelegate::drawFxBadge(QPainter *p, const QStyleOptionViewItem &mainOption, const QModelIndex &index) const
{
    const QRect rc = fxBadgeRect(mainOption, index);
    if (!rc.isValid()) return;
    const bool open = index.data(KisNodeModel::LayerEffectsExpandedRole).toBool();
    const QIcon fx = KisIconUtils::loadIcon("layer_row_fx");
    const QIcon chevron = KisIconUtils::loadIcon(open ? "layer_row_fx_expanded" : "layer_row_fx_collapsed");
    const int cy = rc.center().y();
    p->drawPixmap(QRect(rc.left() + 2, cy - 7, 16, 16), fx.pixmap(16, 16));
    p->drawPixmap(QRect(rc.left() + 18, cy - 5, 12, 12), chevron.pixmap(12, 12));
}

QRect NodeDelegate::effectEyeRect(const QStyleOptionViewItem &option, const QModelIndex &index, int row) const
{
    // under the thumbnail, like the classic editor; effects one step in
    const QStyleOptionViewItem main = mainRowOption(option);
    const QRect thumb = thumbnailClickRect(main, index);
    const int indent = row == 0 ? 0 : FX_INDENT;
    const int top = option.rect.top() + d->rowHeight + row * FX_ROW_H;
    QRect rc(0, top, FX_EYE + 4, FX_ROW_H);
    if (option.direction == Qt::RightToLeft) {
        rc.moveRight(thumb.right() - 2 - indent);
    } else {
        rc.moveLeft(thumb.left() + 2 + indent);
    }
    return rc;
}

void NodeDelegate::drawEffects(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    const int rows = effectsRowCount(index);
    if (!rows) return;

    const QVariantList effects = index.data(KisNodeModel::LayerEffectsRole).toList();
    const bool styleOn = index.data(KisNodeModel::LayerEffectsEnabledRole).toBool();

    // the stack joins its layer's tile without the gap between rows
    {
        const QPalette &pal = option.palette;
        const QColor tile = KisPaintingTweaks::blendColors(pal.color(QPalette::Text),
                                                           pal.color(QPalette::Window), 0.10);
        p->fillRect(QRect(option.rect.left(), option.rect.top() + d->rowHeight - ROW_GAP,
                          option.rect.width(), ROW_GAP), tile);
    }

    const QIcon eye = KisIconUtils::loadIcon("layer_visible");
    QFont f = option.font;
    p->setFont(f);
    const QColor text = option.palette.color(QPalette::Text);
    QColor dim = text;
    dim.setAlphaF(0.45);

    for (int row = 0; row < rows; ++row) {
        const QRect eyeRect = effectEyeRect(option, index, row);
        bool on;
        QString name;
        if (row == 0) {
            on = styleOn;
            name = i18n("Effects");
        } else {
            const QVariantMap m = effects[row - 1].toMap();
            on = styleOn && m.value("enabled").toBool();
            name = m.value("name").toString();
        }
        if (on) {
            p->drawPixmap(QRect(eyeRect.left() + 2, eyeRect.center().y() - FX_EYE / 2 + 1, FX_EYE, FX_EYE),
                          eye.pixmap(FX_EYE, FX_EYE));
        }
        QRect textRect(eyeRect.right() + 4, eyeRect.top(), option.rect.right() - eyeRect.right() - 4, FX_ROW_H);
        if (option.direction == Qt::RightToLeft) {
            textRect = QRect(option.rect.left(), eyeRect.top(), eyeRect.left() - 4 - option.rect.left(), FX_ROW_H);
        }
        p->setPen(on || row == 0 ? text : dim);
        p->drawText(textRect, Qt::AlignVCenter | (option.direction == Qt::RightToLeft ? Qt::AlignRight : Qt::AlignLeft), name);
    }
}

bool NodeDelegate::effectsEditorEvent(QMouseEvent *mouseEvent, QAbstractItemModel *model, const QStyleOptionViewItem &option, const QModelIndex &index)
{
    const QPoint pos = mouseEvent->pos();
    const QStyleOptionViewItem main = mainRowOption(option);

    // the fx badge opens and closes the stack
    const QRect badge = fxBadgeRect(main, index);
    if (badge.isValid() && badge.contains(pos)) {
        if (mouseEvent->type() == QEvent::MouseButtonDblClick) {
            // double-click on fx opens the Layer Style dialog, like the classic editor
            d->view->setCurrentIndex(index);
            Q_EMIT sigOpenLayerStyle();
            return true;
        }
        const bool open = index.data(KisNodeModel::LayerEffectsExpandedRole).toBool();
        model->setData(index, !open, KisNodeModel::LayerEffectsExpandedRole);
        Q_EMIT sizeHintChanged(index);
        return true;
    }

    const int rows = effectsRowCount(index);
    if (!rows || pos.y() < option.rect.top() + d->rowHeight) return false;

    const int row = (pos.y() - option.rect.top() - d->rowHeight) / FX_ROW_H;
    if (row < 0) return true;

    if (row < rows && effectEyeRect(option, index, row).contains(pos) && mouseEvent->type() == QEvent::MouseButtonPress) {
        if (row == 0) {
            const bool on = index.data(KisNodeModel::LayerEffectsEnabledRole).toBool();
            model->setData(index, !on, KisNodeModel::LayerEffectsEnabledRole);
        } else {
            const QVariantMap m = index.data(KisNodeModel::LayerEffectsRole).toList().value(row - 1).toMap();
            QVariantMap change;
            change["key"] = m.value("key");
            change["enabled"] = !m.value("enabled").toBool();
            model->setData(index, change, KisNodeModel::LayerEffectEnabledRole);
        }
        return true;
    }

    // elsewhere on the stack (or the padding under it): select the layer;
    // double-click opens its style
    d->view->setCurrentIndex(index);
    if (mouseEvent->type() == QEvent::MouseButtonDblClick) {
        Q_EMIT sigOpenLayerStyle();
    }
    return true;
}

void NodeDelegate::drawBranches(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    // ImageStudio: a group's layers are only indented, without tree lines,
    // as in the classic editor. The indent is part of the row: the same
    // tile, and the selection highlight when the row is selected.
    p->save();
    {
        const QPalette &pal = option.palette;
        const QColor gap = pal.color(QPalette::Window).darker(135);
        const QColor tile = KisPaintingTweaks::blendColors(pal.color(QPalette::Text),
                                                           pal.color(QPalette::Window), 0.10);
        p->fillRect(option.rect, gap);
        const QRect tileRect = option.rect.adjusted(0, 0, 0, -ROW_GAP);
        p->fillRect(tileRect, tile);

        if (d->view->selectionModel() && d->view->selectionModel()->isSelected(index)) {
            QStyleOptionViewItem highlight = option;
            highlight.rect = tileRect;
            // ImageStudio: not over the layer's effects stack
            highlight.rect.setHeight(qMin(tileRect.height(), d->rowHeight - ROW_GAP));
            highlight.state |= QStyle::State_Selected;
            highlight.showDecorationSelected = true;
            QStyle *style = option.widget ? option.widget->style() : QApplication::style();
            style->drawPrimitive(QStyle::PE_PanelItemViewItem, &highlight, p, option.widget);
        }
    }
    p->restore();
}

void NodeDelegate::drawColorLabel(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    // \p option is the whole item (row + open effects stack) of the eye column
    KisNodeViewColorScheme scm;
    const int label = index.data(KisNodeModel::ColorLabelIndexRole).toInt();
    const QColor color = scm.rowColorFromLabelIndex(label);
    if (color.alpha() <= 0) return;

    // the same muted shade on selected rows; the row gap stays dark
    p->fillRect(option.rect.adjusted(0, 0, 0, -ROW_GAP), color);
}

void NodeDelegate::drawFrame(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    KisNodeViewColorScheme scm;

    QPen oldPen = p->pen();
    p->setPen(scm.gridColor(option, d->view));

    const QRect visibilityRect = visibilityClickRect(option, index);
    const QRect thumbnailRect  = thumbnailClickRect(option, index);
    const QRect iconsRectR     = iconsRect(option, index);

    const float bottomY = thumbnailRect.bottomLeft().y();

    QPoint bottomLeftPoint;
    QPoint bottomRightPoint;
    if (option.direction == Qt::RightToLeft) {
        bottomLeftPoint = iconsRectR.bottomLeft();
        bottomRightPoint = visibilityRect.bottomRight();
    } else {
        bottomLeftPoint = visibilityRect.bottomLeft();
        bottomRightPoint = iconsRectR.bottomRight();
    }

    // ImageStudio: the gap painted in paint() separates rows, so the
    // running grid line is no longer drawn.
    Q_UNUSED(bottomY);

    // icons' lines are drawn by drawIcons

    //// For debugging purposes only
    p->setPen(Qt::blue);
    //KritaUtils::renderExactRect(p, iconsRectR);
    //KritaUtils::renderExactRect(p, textRect(option, index));
    //KritaUtils::renderExactRect(p, visibilityRect);

    p->setPen(oldPen);
}

QRect NodeDelegate::thumbnailClickRect(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    // ImageStudio: a group shows a folder after its disclosure arrow instead
    // of a thumbnail
    if (isGroupRow(index)) {
        return rowRect(option, GROUP_ARROW_W, GROUP_FOLDER_W, option.rect.top(), d->rowHeight);
    }

    QRect rc = d->thumbnailGeometry;

    // Move to current index
    rc.moveTop(option.rect.topLeft().y());
    // Move to correct location.
    if (option.direction == Qt::RightToLeft) {
        rc.moveRight(option.rect.right());
    } else {
        rc.moveLeft(option.rect.left());
    }

    return rc;
}

QRect NodeDelegate::maskThumbnailClickRect(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    if (!index.data(KisNodeModel::InlineMaskRole).toBool()) return QRect();
    // "No Thumbnails": no mask thumbnail either
    if (KisNodeViewColorScheme::instance()->thumbnailWidth() <= 0) return QRect();

    const int thumbEnd = isGroupRow(index) ? GROUP_ARROW_W + GROUP_FOLDER_W : d->thumbnailGeometry.width();
    return rowRect(option, thumbEnd + MASK_LINK_W, d->thumbnailGeometry.width(),
                   option.rect.top(), d->thumbnailGeometry.height());
}

QRect NodeDelegate::maskLinkClickRect(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    const QRect maskRect = maskThumbnailClickRect(option, index);
    if (!maskRect.isValid()) return QRect();
    QRect link(0, maskRect.top(), MASK_LINK_W, maskRect.height());
    if (option.direction == Qt::RightToLeft) {
        link.moveLeft(maskRect.right() + 1);
    } else {
        link.moveRight(maskRect.left() - 1);
    }
    return link;
}

QRect NodeDelegate::leadingRect(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    // everything before the layer name: arrow, thumbnail or folder, mask and
    // the decoration column
    QRect rc = thumbnailClickRect(option, index) | decorationClickRect(option, index);
    const QRect maskRect = maskThumbnailClickRect(option, index);
    if (maskRect.isValid()) {
        rc |= maskRect;
    }
    return rc;
}

void NodeDelegate::drawThumbnail(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    KisNodeViewColorScheme scm;

    const qreal devicePixelRatio = p->device()->devicePixelRatioF();
    const bool enabled = option.state & QStyle::State_Enabled;
    const bool isActiveRow = index.data(KisNodeModel::ActiveRole).toBool();
    const bool maskIsActive = index.data(KisNodeModel::InlineMaskActiveRole).toBool();

    // Draws a thumbnail image centered in its box over a checkerboard. The
    // edited one (layer or mask) of the active row gets a white frame, as in
    // the classic editor.
    auto drawImage = [&](QImage img, const QRect &box, bool framed) {
        img.setDevicePixelRatio(devicePixelRatio);

        const qreal oldOpacity = p->opacity(); // remember previous opacity
        if (!enabled) {
            p->setOpacity(0.35);
        }

        // Shrink to icon rect
        const QRect fitRect = kisGrowRect(box, -(scm.thumbnailMargin()+scm.border()));

        // the box can be wider than tall, so a tall thumbnail is scaled down
        // to the box height (and a wide one to its width)
        if (!img.isNull() && img.height() > fitRect.height() * devicePixelRatio) {
            img = img.scaledToHeight(qRound(fitRect.height() * devicePixelRatio), Qt::SmoothTransformation);
            img.setDevicePixelRatio(devicePixelRatio);
        }
        if (!img.isNull() && img.width() > fitRect.width() * devicePixelRatio) {
            img = img.scaledToWidth(qRound(fitRect.width() * devicePixelRatio), Qt::SmoothTransformation);
            img.setDevicePixelRatio(devicePixelRatio);
        }

        QPoint offset;
        offset.setX((fitRect.width() - img.width()/devicePixelRatio) / 2);
        offset.setY((fitRect.height() - img.height()/devicePixelRatio) / 2);
        offset += fitRect.topLeft();

        QBrush brush(d->checkers);
        p->setBrushOrigin(offset);
        QRect imageRectLowRes = QRect(img.rect().topLeft(), img.rect().size()/devicePixelRatio);
        p->fillRect(imageRectLowRes.translated(offset), brush);

        p->drawImage(offset, img);
        p->setOpacity(oldOpacity); // restore old opacity

        QRect borderRect = kisGrowRect(imageRectLowRes, 1).translated(offset);
        KritaUtils::renderExactRect(p, borderRect, scm.gridColor(option, d->view));
        if (framed) {
            // the classic editor's frame: the thumbnail's dark edge, then a
            // 2 px white line around it, so the targeted thumbnail (layer or
            // mask) stands out on the highlighted row
            KritaUtils::renderExactRect(p, kisGrowRect(borderRect, 1), QColor(Qt::white));
            KritaUtils::renderExactRect(p, kisGrowRect(borderRect, 2), QColor(Qt::white));
        }
    };

    auto drawRowIcon = [&](const QString &name, const QRect &box, int size) {
        const qreal oldOpacity = p->opacity();
        if (!enabled) {
            p->setOpacity(0.35);
        }
        const QIcon icon = KisIconUtils::loadIcon(name);
        p->drawPixmap(centeredSquare(box, size), icon.pixmap(size, size));
        p->setOpacity(oldOpacity);
    };

    const QRect thumbRect = thumbnailClickRect(option, index);

    if (isGroupRow(index)) {
        // ImageStudio: a group shows a folder, not a thumbnail; artboards
        // and frames show their own icon
        const QString kind = index.data(KisNodeModel::GroupKindRole).toString();
        drawRowIcon(kind == QLatin1String("artboard") ? "layer_row_artboard"
                    : kind == QLatin1String("frame") ? "layer_row_frame" : "layer_row_folder",
                    thumbRect, ROW_ICON_SIZE);
    } else if (!index.data(KisNodeModel::AdjustmentFilterIdRole).toString().isEmpty()) {
        // ImageStudio: an adjustment layer shows its adjustment's icon in
        // place of a thumbnail, framed while the adjustment (not its mask)
        // is being edited
        const QString filterId = index.data(KisNodeModel::AdjustmentFilterIdRole).toString();
        const QColor fg = option.palette.color(QPalette::Active, QPalette::Text);
        const QColor bg = option.palette.color(QPalette::Active, QPalette::Base);
        const QIcon icon = KisImageStudioAdjustments::icon(filterId, fg, bg);
        // about 4/5 of the thumbnail height, like the classic editor
        const int size = qBound(16, qRound(thumbRect.height() * 0.8), 28);
        const QRect iconRect = centeredSquare(thumbRect, size);
        const qreal oldOpacity = p->opacity();
        if (!enabled) p->setOpacity(0.35);
        p->drawPixmap(iconRect, icon.pixmap(size, size));
        p->setOpacity(oldOpacity);
        if (isActiveRow && !maskIsActive) {
            KritaUtils::renderExactRect(p, kisGrowRect(iconRect, 2), QColor(Qt::white));
        }
    } else if (index.data(KisNodeModel::ShapeLayerFillRole).isValid()) {
        // ImageStudio: a shape layer shows its fill colour with a small
        // shape badge in the corner, as in the classic editor
        const QRect box = kisGrowRect(thumbRect, -(scm.thumbnailMargin() + scm.border()));
        const QColor fill = index.data(KisNodeModel::ShapeLayerFillRole).value<QColor>();
        const qreal oldOpacity = p->opacity();
        if (!enabled) p->setOpacity(0.35);
        if (fill.isValid() && fill.alpha() > 0) {
            p->fillRect(box, fill);
        } else {
            // no fill: white with a red slash, like the No Color swatch
            p->fillRect(box, Qt::white);
            p->save();
            p->setRenderHint(QPainter::Antialiasing);
            p->setPen(QPen(QColor(0xe0, 0x30, 0x30), 1.5));
            p->drawLine(box.bottomLeft(), box.topRight());
            p->restore();
        }
        const int badgeSize = qBound(9, box.height() / 2, 13);
        const QPixmap badge = KisShapeLayerUtils::badge(badgeSize, p->device() ? p->device()->devicePixelRatioF() : 1.0);
        p->drawPixmap(QPoint(box.right() + 1 - badgeSize + 1, box.bottom() + 1 - badgeSize + 1), badge);
        p->setOpacity(oldOpacity);
        KritaUtils::renderExactRect(p, box, scm.gridColor(option, d->view));
        if (isActiveRow && !maskIsActive) {
            KritaUtils::renderExactRect(p, kisGrowRect(box, 1), QColor(Qt::white));
        }
    } else if (index.data(KisNodeModel::TypeLayerRole).toBool()) {
        // ImageStudio: a type layer shows a "T" in a framed box, as in the
        // classic editor, in place of a thumbnail
        const QRect box = kisGrowRect(thumbRect, -(scm.thumbnailMargin() + scm.border()));
        const qreal oldOpacity = p->opacity();
        if (!enabled) p->setOpacity(0.35);
        const int size = qMax(12, qMin(18, box.height() - 4));
        const QIcon icon = KisTypeLayerUtils::icon(QStringLiteral("type"), d->view);
        p->drawPixmap(centeredSquare(box, size), icon.pixmap(size, size));
        p->setOpacity(oldOpacity);
        KritaUtils::renderExactRect(p, box, scm.gridColor(option, d->view));
        if (isActiveRow && !maskIsActive) {
            KritaUtils::renderExactRect(p, kisGrowRect(box, 1), QColor(Qt::white));
        }
    } else if (KisNodeViewColorScheme::instance()->thumbnailWidth() > 0) {
        const int thumbSizeHighRes = KisNodeViewColorScheme::instance()->thumbnailWidth()*devicePixelRatio;
        QImage img = index.data(int(KisNodeModel::BeginThumbnailRole) + thumbSizeHighRes).value<QImage>();
        drawImage(img, thumbRect, isActiveRow && !maskIsActive);

        // ImageStudio: Embedded Objects carry a small badge in the
        // thumbnail's lower-right corner (a box; a chain when linked), like
        // the classic editor's smart object badge but our own art
        const int objectKind = index.data(KisNodeModel::EmbeddedObjectRole).toInt();
        if (objectKind > 0) {
            const QRect box = kisGrowRect(thumbRect, -(scm.thumbnailMargin() + scm.border()));
            const int bs = qBound(9, box.height() / 2, 13);
            const QRectF b(box.right() + 1 - bs + 1, box.bottom() + 1 - bs + 1, bs, bs);
            p->save();
            if (!enabled) p->setOpacity(0.35);
            p->setRenderHint(QPainter::Antialiasing, true);
            p->fillRect(b, QColor(58, 58, 58));
            p->setPen(QPen(QColor(30, 30, 30), 1.0));
            p->drawRect(b.adjusted(0.5, 0.5, -0.5, -0.5));
            p->setPen(QPen(QColor(238, 238, 238), qMax(1.0, bs / 10.0)));
            p->setBrush(Qt::NoBrush);
            const qreal u = bs / 11.0;
            if (objectKind == 1) {
                // two overlapping pages
                p->drawRect(QRectF(b.left() + 2 * u, b.top() + 4 * u, 5 * u, 5 * u));
                QPainterPath back;
                back.moveTo(b.left() + 4 * u, b.top() + 4 * u);
                back.lineTo(b.left() + 4 * u, b.top() + 2 * u);
                back.lineTo(b.left() + 9 * u, b.top() + 2 * u);
                back.lineTo(b.left() + 9 * u, b.top() + 7 * u);
                back.lineTo(b.left() + 7 * u, b.top() + 7 * u);
                p->drawPath(back);
            } else {
                // two chain links
                p->drawRoundedRect(QRectF(b.left() + 1 * u, b.top() + 4 * u, 5 * u, 3.4 * u), 1.7 * u, 1.7 * u);
                p->drawRoundedRect(QRectF(b.left() + 5 * u, b.top() + 4 * u, 5 * u, 3.4 * u), 1.7 * u, 1.7 * u);
            }
            p->restore();
        }
    }

    // ImageStudio: the layer mask, on the layer's own row after a link icon
    const QRect maskRect = maskThumbnailClickRect(option, index);
    if (maskRect.isValid()) {
        // ImageStudio: the chain shows while the layer and its mask are
        // linked; an unlinked pair leaves the gap empty, as in the classic
        // editor (an adjustment layer's own mask is always linked)
        const QRect link = maskLinkClickRect(option, index);
        const QVariant linked = index.data(KisNodeModel::InlineMaskLinkedRole);
        if (!linked.isValid() || linked.toBool()) {
            drawRowIcon("layer_row_mask_link", link, qMin(MASK_LINK_ICON, link.height()));
        }

        QImage maskImg = index.data(KisNodeModel::InlineMaskThumbnailRole).value<QImage>();
        drawImage(maskImg, maskRect, isActiveRow && maskIsActive);

        // a disabled mask gets a red X across its thumbnail
        if (!index.data(KisNodeModel::InlineMaskEnabledRole).toBool()) {
            const QRect box = kisGrowRect(maskRect, -(scm.thumbnailMargin() + scm.border()));
            p->save();
            p->setRenderHint(QPainter::Antialiasing, true);
            p->setPen(QPen(QColor(224, 32, 32), 2.0));
            p->drawLine(box.topLeft(), box.bottomRight() + QPoint(1, 1));
            p->drawLine(box.topRight() + QPoint(1, 0), box.bottomLeft() + QPoint(0, 1));
            p->restore();
        }
    }
}

QRect NodeDelegate::iconsRect(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    KisNodeViewColorScheme scm;

    int propCount = d->numProperties(index);

    const int iconsWidth =
        propCount * (scm.iconSize() + 2 * scm.iconMargin()) +
        (propCount + 1) * scm.border();

    QRect fitRect = QRect(0, 0, iconsWidth, d->rowHeight - scm.border());
    // Move to current index
    fitRect.moveTop(option.rect.topLeft().y());
    // Move to correct location.
    // ImageStudio: the fx badge sits at the very end of the row
    const int badge = index.data(KisNodeModel::LayerEffectsRole).toList().isEmpty() ? 0 : FX_BADGE_W;
    if (option.direction == Qt::RightToLeft) {
        fitRect.moveLeft(option.rect.topLeft().x() + badge);
    } else {
        fitRect.moveRight(option.rect.topRight().x() - badge);
    }

    return fitRect;
}

QRect NodeDelegate::textRect(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    KisNodeViewColorScheme scm;

    static QFont f;
    static int minbearing = 1337 + 666; //can be 0 or negative, 2003 is less likely
    if (minbearing == 2003 || f != option.font) {
        f = option.font; //getting your bearings can be expensive, so we cache them
        minbearing = option.fontMetrics.minLeftBearing() + option.fontMetrics.minRightBearing();
    }

    const QRect decoRect = leadingRect(option, index);
    const QRect iconRect = iconsRect(option, index);

    QRect rc = QRect((option.direction == Qt::RightToLeft) ? iconRect.topRight() : decoRect.topRight(),
                     (option.direction == Qt::RightToLeft) ? decoRect.bottomLeft() : iconRect.bottomLeft());
    rc.adjust(-(scm.border()+(minbearing/2)), 0,
               (scm.border()+(minbearing/2)), 0);

    return rc;
}

void NodeDelegate::drawText(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    KisNodeViewColorScheme scm;
    const QRect rc = textRect(option, index).adjusted(scm.textMargin(), 0,
                                                      -scm.textMargin(), 0);

    QPen oldPen = p->pen();
    const qreal oldOpacity = p->opacity(); // remember previous opacity

    p->setPen(option.palette.color(QPalette::Active,QPalette::Text ));

    if (!(option.state & QStyle::State_Enabled)) {
        p->setOpacity(0.55);
    }

    const QString text = index.data(Qt::DisplayRole).toString();
    // ImageStudio: the bottom "Background" layer is shown in italic.
    if (!index.parent().isValid()
        && index.row() == index.model()->rowCount() - 1
        && text == i18n("Background")) {
        QFont italic = p->font();
        italic.setItalic(true);
        p->setFont(italic);
    }
    // ImageStudio: artboard names are bold, as in the classic editor
    if (index.data(KisNodeModel::GroupKindRole).toString() == QLatin1String("artboard")) {
        QFont bold = p->font();
        bold.setBold(true);
        p->setFont(bold);
    }
    const QString elided = p->fontMetrics().elidedText(text, Qt::ElideRight, rc.width());
    KisConfig cfg(true);
    if (cfg.layerInfoTextStyle() == KisConfig::LayerInfoTextStyle::INFOTEXT_NONE) {
        p->drawText(rc, Qt::AlignLeft | Qt::AlignVCenter, elided);
    }
    else {
        const QString infoText = index.data(KisNodeModel::InfoTextRole).toString();
        if (infoText.isEmpty()) {
            p->drawText(rc, Qt::AlignLeft | Qt::AlignVCenter, elided);
        } else {
            bool useOneLine = cfg.useInlineLayerInfoText();
            if (!useOneLine) {
                // check whether there is enough space for two lines
                const int textHeight = p->fontMetrics().height();
                useOneLine = rc.height() < textHeight*2;
            }

            const int rectCenter = rc.height()/2;
            const int nameWidth = p->fontMetrics().horizontalAdvance(elided);
            // draw the layer name
            if (!useOneLine) {
                // enforce Qt::TextSingleLine because we are adding a line below it
                p->drawText(rc.adjusted(0, 0, 0, -rectCenter), Qt::AlignLeft | Qt::AlignBottom | Qt::TextSingleLine, elided);
            }
            else {
                p->drawText(rc.adjusted(0, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, elided);
            }
            // draw the info-text
            p->save();
            QFont layerInfoTextFont = p->font();
            layerInfoTextFont.setBold(false);
            p->setFont(layerInfoTextFont);
            if (option.state & QStyle::State_Enabled) {
                p->setOpacity(qreal(cfg.layerInfoTextOpacity())/100);
            }
            if (!useOneLine) {
                const QString infoTextElided = p->fontMetrics().elidedText(infoText, Qt::ElideRight, rc.width());
                p->drawText(rc.adjusted(0, rectCenter, 0, 0), Qt::AlignLeft | Qt::AlignTop, infoTextElided);
            }
            else {
                const QString infoTextElided = p->fontMetrics().elidedText(" "+infoText, Qt::ElideRight, rc.width()-nameWidth);
                p->drawText(rc.adjusted(nameWidth, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, infoTextElided);
            }
            p->restore();
        }
    }

    p->setPen(oldPen); // restore pen settings
    p->setOpacity(oldOpacity);
}

QList<OptionalProperty> NodeDelegate::Private::rightmostProperties(const KisBaseNode::PropertyList &props) const
{
    QList<OptionalProperty> list;
    QList<OptionalProperty> prependList;
    list << OptionalProperty(0);
    list << OptionalProperty(0);
    list << OptionalProperty(0);

    KisBaseNode::PropertyList::const_iterator it = props.constBegin();
    KisBaseNode::PropertyList::const_iterator end = props.constEnd();
    for (; it != end; ++it) {
        // ImageStudio: layer effects show only as the fx badge at the row's
        // end (drawFxBadge), like Photoshop; never as a second boxed icon
        if (it->id == KisLayerPropertiesIcons::layerStyle.id()) continue;

        // ImageStudio: a row only shows the states that are on (a lock when
        // locked), as in the classic editor; they are toggled from the Lock row
        if (it->isMutable && !it->state.toBool() &&
                it->id != KisLayerPropertiesIcons::colorOverlay.id()) continue;

        if (!it->isMutable &&
                it->id != KisLayerPropertiesIcons::layerError.id() &&
                it->id != KisLayerPropertiesIcons::layerColorSpaceMismatch.id() &&
                it->id != KisLayerPropertiesIcons::colorOverlay.id()) continue;

        if (it->id == KisLayerPropertiesIcons::visible.id()) {
            // noop...
        } else if (it->id == KisLayerPropertiesIcons::locked.id()) {
            list[0] = OptionalProperty(&(*it));
        } else if (it->id == KisLayerPropertiesIcons::inheritAlpha.id()) {
            list[1] = OptionalProperty(&(*it));
        } else if (it->id == KisLayerPropertiesIcons::alphaLocked.id()) {
            list[2] = OptionalProperty(&(*it));
        } else {
            prependList.prepend(OptionalProperty(&(*it)));
        }
    }

    auto putToTheLeft = [] (QList<OptionalProperty> &list, const QString &id) {
        auto it = std::find_if(list.begin(), list.end(), kismpl::mem_equal_to(&KisBaseNode::Property::id, id));
        if (it != list.end()) {
            std::rotate(list.begin(), it, std::next(it));
        }
    };

    putToTheLeft(prependList, KisLayerPropertiesIcons::colorOverlay.id());
    putToTheLeft(prependList, KisLayerPropertiesIcons::layerColorSpaceMismatch.id());
    putToTheLeft(prependList, KisLayerPropertiesIcons::layerError.id());

    {
        QMutableListIterator<OptionalProperty> i(prependList);
        i.toBack();
        while (i.hasPrevious()) {
            OptionalProperty val = i.previous();

            int emptyIndex = list.lastIndexOf(nullptr);
            if (emptyIndex < 0) break;

            list[emptyIndex] = val;
            i.remove();
        }
    }

    return prependList + list;
}

int NodeDelegate::Private::numProperties(const QModelIndex &index) const
{
    KisBaseNode::PropertyList props = index.data(KisNodeModel::PropertiesRole).value<KisBaseNode::PropertyList>();
    QList<OptionalProperty> realProps = rightmostProperties(props);
    return realProps.size();
}

OptionalProperty NodeDelegate::Private::findProperty(KisBaseNode::PropertyList &props, const OptionalProperty &refProp) const
{
    KisBaseNode::PropertyList::iterator it = props.begin();
    KisBaseNode::PropertyList::iterator end = props.end();
    for (; it != end; ++it) {
        if (it->id == refProp->id) {
            return &(*it);
        }
    }

    return 0;
}

OptionalProperty NodeDelegate::Private::findVisibilityProperty(KisBaseNode::PropertyList &props) const
{
    KisBaseNode::PropertyList::iterator it = props.begin();
    KisBaseNode::PropertyList::iterator end = props.end();
    for (; it != end; ++it) {
        if (it->id == KisLayerPropertiesIcons::visible.id()) {
            return &(*it);
        }
    }

    return 0;
}

void NodeDelegate::Private::toggleProperty(KisBaseNode::PropertyList &props, const OptionalProperty clickedProperty, const Qt::KeyboardModifiers modifier, const QModelIndex &index)
{
    QModelIndex root(view->rootIndex());

    if (clickedProperty->id == KisLayerPropertiesIcons::colorOverlay.id()) {
        // Open the properties dialog for the layer's fast color overlay mask.
        view->model()->setData(index, QVariant() /* unused */, KisNodeModel::LayerColorOverlayPropertiesRole);

    } else if ((modifier & Qt::AltModifier) == Qt::AltModifier && clickedProperty->canHaveStasis) {
        // ImageStudio: Alt-click on the eye shows only this layer (and
        // Alt-click again brings the others back), as in the classic editor
        bool mode = true;

        OptionalProperty prop = findProperty(props, clickedProperty);

        // XXX: Change to use NodeProperty
        int position = shiftClickedIndexes.indexOf(index);

        StasisOperation record = (!prop->isInStasis)? StasisOperation::Record :
                      (position < 0) ? StasisOperation::Review : StasisOperation::Restore;

        shiftClickedIndexes.clear();
        shiftClickedIndexes.push_back(index);

        QList<QModelIndex> items;
        if (modifier == (Qt::ControlModifier | Qt::AltModifier)) {
            mode = false; // inverted mode
            items.insert(0, index); // important!
            getSiblingsIndex(items, index);
        } else {
            getParentsIndex(items, index);
            getChildrenIndex(items, index);
        }
        togglePropertyRecursive(root, clickedProperty, items, record, mode);

    } else {
        // If we have properties in stasis, we need to cancel stasis to avoid overriding
        // values in stasis.
        // IMPORTANT -- we also need to check the first row of nodes to determine
        // if a stasis is currently active in some cases.
        const bool hasPropInStasis = (shiftClickedIndexes.count() > 0 || checkImmediateStasis(root, clickedProperty));
        if (clickedProperty->canHaveStasis && hasPropInStasis) {
            shiftClickedIndexes.clear();

            restorePropertyInStasisRecursive(root, clickedProperty);
        } else {
            shiftClickedIndexes.clear();

            resetPropertyStateRecursive(root, clickedProperty);

            OptionalProperty prop = findProperty(props, clickedProperty);
            prop->state = !prop->state.toBool();
            prop->isInStasis = false;
            view->model()->setData(index, QVariant::fromValue(props), KisNodeModel::PropertiesRole);
        }
    }
}

void NodeDelegate::Private::togglePropertyRecursive(const QModelIndex &root, const OptionalProperty &clickedProperty, const QList<QModelIndex> &items, StasisOperation record, bool mode)
{
    int rowCount = view->model()->rowCount(root);

    for (int i = 0; i < rowCount; i++) {
        QModelIndex idx = view->model()->index(i, 0, root);

        // The entire property list has to be altered because model->setData cannot set individual properties
        KisBaseNode::PropertyList props = idx.data(KisNodeModel::PropertiesRole).value<KisBaseNode::PropertyList>();
        OptionalProperty prop = findProperty(props, clickedProperty);

        if (!prop) continue;

        if (record == StasisOperation::Record) {
             prop->stateInStasis = prop->state.toBool();
        }
        if (record == StasisOperation::Review || record ==  StasisOperation::Record) {
            prop->isInStasis = true;
            if(mode) { //include mode
                prop->state = (items.contains(idx)) ? QVariant(true) : QVariant(false);
            } else { // exclude
                prop->state = (!items.contains(idx))? prop->state :
                              (items.at(0) == idx)? QVariant(true) : QVariant(false);
            }
        } else { // restore
            prop->state = QVariant(prop->stateInStasis);
            prop->isInStasis = false;
        }

        view->model()->setData(idx, QVariant::fromValue(props), KisNodeModel::PropertiesRole);

        togglePropertyRecursive(idx,clickedProperty, items, record, mode);
    }
}

bool NodeDelegate::Private::stasisIsDirty(const QModelIndex &root, const OptionalProperty &clickedProperty, bool on, bool off)
{

    int rowCount = view->model()->rowCount(root);
    bool result = false;

    for (int i = 0; i < rowCount; i++) {
        if (result) break; // return on first find
        QModelIndex idx = view->model()->index(i, 0, root);
        // The entire property list has to be altered because model->setData cannot set individual properties
        KisBaseNode::PropertyList props = idx.data(KisNodeModel::PropertiesRole).value<KisBaseNode::PropertyList>();
        OptionalProperty prop = findProperty(props, clickedProperty);

        if (!prop) continue;
        if (prop->isInStasis) {
            on = true;
        } else {
            off = true;
        }
        // stop if both states exist
        if (on && off) {
            return true;
        }

        result = stasisIsDirty(idx,clickedProperty, on, off);
    }
    return result;
}

void NodeDelegate::Private::resetPropertyStateRecursive(const QModelIndex &root, const OptionalProperty &clickedProperty)
{
    if (!clickedProperty->canHaveStasis) return;
    int rowCount = view->model()->rowCount(root);

    for (int i = 0; i < rowCount; i++) {
        QModelIndex idx = view->model()->index(i, 0, root);
        // The entire property list has to be altered because model->setData cannot set individual properties
        KisBaseNode::PropertyList props = idx.data(KisNodeModel::PropertiesRole).value<KisBaseNode::PropertyList>();
        OptionalProperty prop = findProperty(props, clickedProperty);

        if (!prop) continue;
        prop->isInStasis = false;
        view->model()->setData(idx, QVariant::fromValue(props), KisNodeModel::PropertiesRole);

        resetPropertyStateRecursive(idx,clickedProperty);
    }
}

void NodeDelegate::Private::restorePropertyInStasisRecursive(const QModelIndex &root, const OptionalProperty &clickedProperty)
{
    if (!clickedProperty->canHaveStasis) return;
    int rowCount = view->model()->rowCount(root);

    for (int i = 0; i < rowCount; i++) {
        QModelIndex idx = view->model()->index(i, 0, root);
        KisBaseNode::PropertyList props = idx.data(KisNodeModel::PropertiesRole).value<KisBaseNode::PropertyList>();
        OptionalProperty prop = findProperty(props, clickedProperty);

        if (prop->isInStasis) {
            prop->isInStasis = false;
            prop->state = QVariant(prop->stateInStasis);
        }

        view->model()->setData(idx, QVariant::fromValue(props), KisNodeModel::PropertiesRole);

        restorePropertyInStasisRecursive(idx, clickedProperty);
    }
}

bool NodeDelegate::Private::checkImmediateStasis(const QModelIndex &root, const OptionalProperty &clickedProperty)
{
    if (!clickedProperty->canHaveStasis) return false;

    const int rowCount = view->model()->rowCount(root);
    for (int i = 0; i < rowCount; i++){
        QModelIndex idx = view->model()->index(i, 0, root);
        KisBaseNode::PropertyList props = idx.data(KisNodeModel::PropertiesRole).value<KisBaseNode::PropertyList>();
        OptionalProperty prop = findProperty(props, clickedProperty);

        if (prop->isInStasis) {
            return true;
        }
    }

    return false;
}

void NodeDelegate::Private::getParentsIndex(QList<QModelIndex> &items, const QModelIndex &index)
{
    if (!index.isValid()) return;
    items.append(index);
    getParentsIndex(items, index.parent());
}

void NodeDelegate::Private::getChildrenIndex(QList<QModelIndex> &items, const QModelIndex &index)
{
    qint32 childs = view->model()->rowCount(index);
    QModelIndex child;
    // STEP 1: Go.
    for (quint16 i = 0; i < childs; ++i) {
        child = view->model()->index(i, 0, index);
        items.append(child);
        getChildrenIndex(items, child);
    }
}

void NodeDelegate::Private::getSiblingsIndex(QList<QModelIndex> &items, const QModelIndex &index)
{
    qint32 numberOfLeaves = view->model()->rowCount(index.parent());
    QModelIndex item;
    // STEP 1: Go.
    for (quint16 i = 0; i < numberOfLeaves; ++i) {
        item = view->model()->index(i, 0, index.parent());
        if (item != index) {
            items.append(item);
        }
    }
}


void NodeDelegate::drawIcons(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    KisNodeViewColorScheme scm;
    const QRect rc = iconsRect(option, index);

    QTransform oldTransform = p->transform();
    QPen oldPen = p->pen();
    p->setTransform(QTransform::fromTranslate(rc.x(), rc.y()));
    p->setPen(scm.gridColor(option, d->view));

    int x = 0;
    const int y = (d->rowHeight - scm.border() - scm.iconSize()) / 2;
    KisBaseNode::PropertyList props = index.data(KisNodeModel::PropertiesRole).value<KisBaseNode::PropertyList>();
    QList<OptionalProperty> realProps = d->rightmostProperties(props);

    if (option.direction == Qt::RightToLeft) {
        std::reverse(realProps.begin(), realProps.end());
    }

    Q_FOREACH (OptionalProperty prop, realProps) {
        x += scm.iconMargin();
        if (prop) {
            QIcon icon = prop->state.toBool() ? prop->onIcon : prop->offIcon;
            bool fullColor = prop->state.toBool() && option.state & QStyle::State_Enabled;

            const qreal oldOpacity = p->opacity(); // remember previous opacity
            if (fullColor) {
                p->setOpacity(1.0);
            } else {
                p->setOpacity(0.35);
            }

            if (prop->id == KisLayerPropertiesIcons::colorOverlay.id()) {
                // Parent layer can show its color overlay mask color here.
                QRect colorRect(x, y, scm.iconSize(), scm.iconSize());
                colorRect = colorRect.marginsRemoved(QMargins(2, 1, 2, 1));
                p->fillRect(colorRect, index.data(KisNodeModel::LayerColorOverlayColorRole).value<QColor>());
                p->drawRect(colorRect);
            } else {
                p->drawPixmap(x, y, icon.pixmap(scm.iconSize(), QIcon::Normal));
            }
            p->setOpacity(oldOpacity); // restore old opacity
        }
        x += scm.iconSize() + scm.iconMargin();

        x += scm.border();
    }

    // Draw a color preview "icon" for some types of filter masks,
    // but especially for KisFilterFastColorOverlay.

    if (index.data(KisNodeModel::FilterMaskColorRole).isNull() == false) {
        if (!(option.state & QStyle::State_Enabled)) {
            p->setOpacity(0.35);
        } else {
            p->setOpacity(1.0);
        }

        const QRect colorRect = filterColorClickRect(option, index).translated(-rc.x(), -rc.y());
        p->fillRect(colorRect, index.data(KisNodeModel::FilterMaskColorRole).value<QColor>());
        p->drawRect(colorRect);
    }

    p->setTransform(oldTransform);
    p->setPen(oldPen);
}

QRect NodeDelegate::visibilityClickRect(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    Q_UNUSED(index);
    KisNodeViewColorScheme scm;

    QRect rc = scm.relVisibilityRect();
    rc.setHeight(d->rowHeight);

    // Move to current index
    rc.moveCenter(option.rect.center());
    // Move to correct location.
    if (option.direction == Qt::RightToLeft) {
        rc.moveRight(option.rect.right());
    } else {
        rc.moveLeft(option.rect.left());
    }

    return rc;
}

QRect NodeDelegate::decorationClickRect(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    KisNodeViewColorScheme scm;

    // ImageStudio: a group's disclosure arrow comes first in its row
    if (isGroupRow(index)) {
        return rowRect(option, 0, GROUP_ARROW_W, option.rect.top(), d->rowHeight);
    }

    // after the thumbnail, and after the mask when the layer has one
    int offset = d->thumbnailGeometry.width();
    if (index.data(KisNodeModel::InlineMaskRole).toBool()) {
        offset += MASK_LINK_W + d->thumbnailGeometry.width();
    }

    return rowRect(option, offset, scm.relDecorationRect().width(), option.rect.top(), d->rowHeight);
}

void NodeDelegate::drawVisibilityIcon(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    KisNodeViewColorScheme scm;

    KisBaseNode::PropertyList props = index.data(KisNodeModel::PropertiesRole).value<KisBaseNode::PropertyList>();
    OptionalProperty prop = d->findVisibilityProperty(props);
    if (!prop) return;

    QRect fitRect = visibilityClickRect(option, index);
    // Shrink to icon rect
    fitRect = kisGrowRect(fitRect, -(scm.visibilityMargin() + scm.border()));

    QIcon icon = prop->state.toBool() ? prop->onIcon : prop->offIcon;

    // if we are not showing the layer, make the icon slightly transparent like other inactive icons
    const qreal oldOpacity = p->opacity();

    QPixmap pixmapIcon(icon.pixmap(scm.visibilitySize(), QIcon::Active));
    if (prop->state.toBool()) {
        p->drawPixmap(fitRect.x(), fitRect.center().y() - scm.visibilitySize() / 2, pixmapIcon);
    } else {
        // ImageStudio: a hidden layer shows an empty, faintly embossed box
        // about the eye's size, as in the classic editor (Dec 6 2026, Dk):
        // darker on the top and left edges, lighter on the bottom and
        // right, the row color inside. Translucent, so it works on the
        // selected row too. Recorded in the UI spec, Layers section.
        const int box = HIDDEN_BOX;
        const QPoint c(fitRect.x() + scm.visibilitySize() / 2, fitRect.center().y());
        const QRect r(c.x() - box / 2, c.y() - box / 2, box - 1, box - 1);
        p->save();
        p->setRenderHint(QPainter::Antialiasing, false);
        p->setPen(QPen(QColor(0, 0, 0, 30), 0));
        p->drawLine(r.topLeft(), r.topRight());
        p->drawLine(r.topLeft(), r.bottomLeft());
        p->setPen(QPen(QColor(255, 255, 255, 44), 0));
        p->drawLine(r.bottomLeft() + QPoint(1, 0), r.bottomRight());
        p->drawLine(r.topRight() + QPoint(0, 1), r.bottomRight());
        p->restore();
    }

    if (prop->isInStasis) {
        QPainter::CompositionMode prevComposition = p->compositionMode();
        p->setCompositionMode(QPainter::CompositionMode_HardLight);
        pixmapIcon = icon.pixmap(scm.visibilitySize(), QIcon::Active);
        QBitmap mask = pixmapIcon.mask();
        pixmapIcon.fill(d->view->palette().color(QPalette::Highlight));
        pixmapIcon.setMask(mask);
        p->drawPixmap(fitRect.x(), fitRect.center().y() - scm.visibilitySize() / 2, pixmapIcon);
        p->setCompositionMode(prevComposition);
    }

    p->setOpacity(oldOpacity);

    //// For debugging purposes only
// //     // p->save();
// //     // p->setPen(Qt::blue);
// //     // KritaUtils::renderExactRect(p, visibilityClickRect(option, index));
// //     // p->restore();
}

void NodeDelegate::drawDecoration(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    KisNodeViewColorScheme scm;
    QIcon icon = index.data(Qt::DecorationRole).value<QIcon>();

    // ImageStudio: a layer's thumbnail already says what it is, and a group
    // draws its folder in place of a thumbnail; only a layer with child rows
    // (filter masks) keeps its type icon over the disclosure arrow
    if (isGroupRow(index) || !index.model()->hasChildren(index)) {
        return;
    }

    if (!icon.isNull()) {
        QPixmap pixmap = icon.pixmap(scm.decorationSize(),
                                     (option.state & QStyle::State_Enabled) ?
                                     QIcon::Normal : QIcon::Disabled);

        QRect rc = decorationClickRect(option, index);

        // Shrink to icon rect
        rc = kisGrowRect(rc, -(scm.decorationMargin()+scm.border()));

        const qreal oldOpacity = p->opacity(); // remember previous opacity

        if (!(option.state & QStyle::State_Enabled)) {
            p->setOpacity(0.35);
        }

        p->drawPixmap(rc.topLeft()-QPoint(0, 1), pixmap);

        p->setOpacity(oldOpacity); // restore old opacity
    }
}

void NodeDelegate::drawExpandButton(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    Q_UNUSED(index);
    KisNodeViewColorScheme scm;

    QRect rc = decorationClickRect(option, index);

    // Move to current index
//     rc.moveTop(option.rect.topLeft().y());
    // Shrink to icon rect
    rc = kisGrowRect(rc, -(scm.decorationMargin()+scm.border()));

    // ImageStudio: a group always shows its arrow, even when empty
    const bool isGroup = isGroupRow(index);
    if (!(option.state & QStyle::State_Children) && !isGroup) return;

    const bool isOpen = (option.state & QStyle::State_Open) && (option.state & QStyle::State_Children);
    const QIcon icon = KisIconUtils::loadIcon(isOpen ? "layer_row_expanded" : "layer_row_collapsed");
    const QIcon::Mode mode = (option.state & QStyle::State_Enabled) ? QIcon::Normal : QIcon::Disabled;

    if (isGroup) {
        // centered in the arrow column at the start of the row
        const QRect arrowRect = decorationClickRect(option, index);
        p->drawPixmap(centeredSquare(arrowRect, ROW_ICON_SIZE), icon.pixmap(ROW_ICON_SIZE, ROW_ICON_SIZE, mode));
        return;
    }

    QPixmap pixmap = icon.pixmap(rc.width(), mode);
    p->drawPixmap(rc.bottomLeft()-QPoint(0, scm.decorationSize()-1), pixmap);
}

void NodeDelegate::drawAnimatedDecoration(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const {

    KisNodeViewColorScheme scm;
    QRect rc = decorationClickRect(option, index);

    QIcon animatedIndicatorIcon = KisIconUtils::loadIcon("layer-animated");
    const bool isAnimated = index.data(KisNodeModel::IsAnimatedRole).toBool();

    rc = kisGrowRect(rc, -(scm.decorationMargin()+scm.border()));

    if (!isAnimated) return;

    if ((option.state & QStyle::State_Children)) return;

    const qreal oldOpacity = p->opacity(); // remember previous opacity

    if (!(option.state & QStyle::State_Enabled)) {
        p->setOpacity(0.35);
    }

    int decorationSize = scm.decorationSize();

    QPixmap animPixmap = animatedIndicatorIcon.pixmap(decorationSize,
                                 (option.state & QStyle::State_Enabled) ?
                                 QIcon::Normal : QIcon::Disabled);

    p->drawPixmap(rc.bottomLeft()-QPoint(0, scm.decorationSize()-1), animPixmap);

    p->setOpacity(oldOpacity);
}

void NodeDelegate::drawSelectedButton(QPainter *p, const QStyleOptionViewItem &option,
                                      const QModelIndex &index, QStyle *style) const
{
    QStyleOptionButton buttonOption;

    KisNodeViewColorScheme scm;
    QRect rect = option.rect;

    // adjust the icon to not touch the borders
    rect = kisGrowRect(rect, -(scm.thumbnailMargin() + scm.border()));
    // Make the rect a square so the check mark is not distorted. also center
    // it horizontally and vertically with respect to the whole area rect
    constexpr qint32 maximumAllowedSideLength = 48;
    const qint32 minimumSideLength = qMin(rect.width(), rect.height());
    const qint32 sideLength = qMin(minimumSideLength, maximumAllowedSideLength);
    rect =
        QRect(rect.left() + static_cast<qint32>(qRound(static_cast<qreal>(rect.width() - sideLength) / 2.0)),
              rect.top() + static_cast<qint32>(qRound(static_cast<qreal>(rect.height() - sideLength) / 2.0)),
              sideLength, sideLength);

    buttonOption.rect = rect;

    // Update palette colors to make the check box more readable over the base
    // color
    const QColor prevBaseColor = buttonOption.palette.base().color();
    const qint32 windowLightness = buttonOption.palette.window().color().lightness();
    const qint32 baseLightness = prevBaseColor.lightness();
    const QColor newBaseColor =
        baseLightness > windowLightness ? prevBaseColor.lighter(120) : prevBaseColor.darker(120);
    buttonOption.palette.setColor(QPalette::Window, prevBaseColor);
    buttonOption.palette.setColor(QPalette::Base, newBaseColor);

    // check if the current index exists in the selected rows.
    buttonOption.state.setFlag((d->view->selectionModel()->isRowSelected(index.row(), index.parent())
                                    ? QStyle::State_On
                                    : QStyle::State_Off));
    style->drawPrimitive(QStyle::PE_IndicatorCheckBox, &buttonOption, p);
}

boost::optional<KisBaseNode::Property>
NodeDelegate::Private::propForMousePos(const QModelIndex &index, const QPoint &mousePos, const QStyleOptionViewItem &option)
{
    KisNodeViewColorScheme scm;

    const QRect iconsRect = q->iconsRect(option, index);

    const bool iconsClicked = iconsRect.isValid() &&
        iconsRect.contains(mousePos);

    if (!iconsClicked) return boost::none;

    KisBaseNode::PropertyList props = index.data(KisNodeModel::PropertiesRole).value<KisBaseNode::PropertyList>();
    QList<OptionalProperty> realProps = this->rightmostProperties(props);
    if (option.direction == Qt::RightToLeft) {
        std::reverse(realProps.begin(), realProps.end());
    }
    const int numProps = realProps.size();

    const int iconWidth = scm.iconSize() + 2 * scm.iconMargin() + scm.border();
    const int xPos = mousePos.x() - iconsRect.left();
    const int clickedIcon = xPos / iconWidth;
    const int distToBorder = qMin(xPos % iconWidth, iconWidth - xPos % iconWidth);


    if (clickedIcon >= 0 &&
        clickedIcon < numProps &&
        realProps[clickedIcon] &&
        distToBorder > scm.iconMargin()) {

        return *realProps[clickedIcon];
    }

    return boost::none;
}

bool NodeDelegate::editorEvent(QEvent *event, QAbstractItemModel *model, const QStyleOptionViewItem &fullOption, const QModelIndex &index)
{
    // ImageStudio: the effects stack under the row and the fx badge
    if ((event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseButtonDblClick) &&
        index.column() != NodeView::VISIBILITY_COL && index.column() != NodeView::SELECTED_COL) {
        QMouseEvent *mouseEvent = static_cast<QMouseEvent*>(event);
        if ((mouseEvent->button() == Qt::LeftButton) &&
            effectsEditorEvent(mouseEvent, model, fullOption, index)) {
            return true;
        }
    }
    const QStyleOptionViewItem option = mainRowOption(fullOption);
    if (event->type() != QEvent::ToolTip && (event->type() == QEvent::MouseButtonPress ||
        event->type() == QEvent::MouseButtonDblClick || event->type() == QEvent::MouseButtonRelease)) {
        QMouseEvent *mouseEvent = static_cast<QMouseEvent*>(event);
        if (!option.rect.contains(mouseEvent->pos())) {
            return false;
        }
    }

    //Explicitly handle mouse release events
    if (event->type() == QEvent::MouseButtonRelease &&index.flags() & Qt::ItemIsEnabled)  {
        //For some reason qt5 doesn't give us which button was released, From my testing i couldn't get a release event on rmb, so we assume that it's lmb
        QMouseEvent *mouseEvent = static_cast<QMouseEvent*>(event);
        auto clickedProperty = d->propForMousePos(index, mouseEvent->pos(), option);
        if (!clickedProperty && mouseEvent->modifiers() == Qt::ControlModifier) {
            changeSelectionAndCurrentIndex(index);
            return true;
        }

        //We only need this event for ctrl clicks, so we just return here
        return false;
    }

    if ((event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseButtonDblClick)
        && (index.flags() & Qt::ItemIsEnabled))
    {
        QMouseEvent *mouseEvent = static_cast<QMouseEvent*>(event);

        const bool leftButton = mouseEvent->buttons() & Qt::LeftButton;
        const bool altButton = mouseEvent->modifiers() & Qt::AltModifier;

        if (index.column() == NodeView::VISIBILITY_COL) {

            const QRect visibilityRect = visibilityClickRect(option, index);
            const bool visibilityClicked = visibilityRect.isValid() && visibilityRect.contains(mouseEvent->pos());
            if (leftButton && visibilityClicked) {
                KisBaseNode::PropertyList props = index.data(KisNodeModel::PropertiesRole).value<KisBaseNode::PropertyList>();
                OptionalProperty clickedProperty = d->findVisibilityProperty(props);
                if (!clickedProperty) return false;

                d->toggleProperty(props, clickedProperty, mouseEvent->modifiers(), index);

                return true;
            }
            return false;
        } else if (index.column() == NodeView::SELECTED_COL) {
            if (leftButton && option.rect.contains(mouseEvent->pos())) {
                changeSelectionAndCurrentIndex(index);
                return true;
            }
        }

        const QRect thumbnailRect = thumbnailClickRect(option, index);
        const bool thumbnailClicked = thumbnailRect.isValid() &&
            thumbnailRect.contains(mouseEvent->pos());

        const QRect decorationRect = decorationClickRect(option, index);
        const bool decorationClicked = decorationRect.isValid() &&
            decorationRect.contains(mouseEvent->pos());

        // ImageStudio: the layer mask on the layer's row
        const QRect maskRect = maskThumbnailClickRect(option, index);
        const bool maskClicked = maskRect.isValid() && maskRect.contains(mouseEvent->pos());

        // ImageStudio: the chain between layer and mask links / unlinks them
        const QRect linkRect = maskLinkClickRect(option, index);
        const bool linkClicked = linkRect.isValid() && linkRect.contains(mouseEvent->pos()) &&
            index.data(KisNodeModel::InlineMaskLinkedRole).isValid();

        const QRect filterRect = filterColorClickRect(option, index);
        const bool filterColorClicked =
            (index.data(KisNodeModel::FilterMaskColorRole).isNull() == false) &&
            filterRect.isValid() &&
            filterRect.contains(mouseEvent->pos());

        if (leftButton && linkClicked) {
            if (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseButtonDblClick) {
                model->setData(index, !index.data(KisNodeModel::InlineMaskLinkedRole).toBool(),
                               KisNodeModel::InlineMaskLinkedRole);
            }
            return true;
        }

        // ImageStudio: double-clicks as in the classic editor. The name
        // renames (the view's own edit trigger); a layer mask or an
        // adjustment layer's thumbnail opens the Properties panel; anywhere
        // else on the row opens the Layer Style dialog.
        const bool expanderClicked = decorationClicked && model->hasChildren(index);
        if (leftButton && event->type() == QEvent::MouseButtonDblClick && !expanderClicked) {
            if (textRect(option, index).contains(mouseEvent->pos())) {
                return false;
            }
            d->view->setCurrentIndex(index);
            if (maskClicked) {
                model->setData(index, true, KisNodeModel::InlineMaskActiveRole);
                Q_EMIT sigOpenProperties();
            } else if (thumbnailClicked) {
                Q_EMIT sigThumbnailDoubleClicked();
            } else {
                Q_EMIT sigOpenLayerStyle();
            }
            return true;
        }

        if (leftButton) {
            if (maskClicked) {
                const Qt::KeyboardModifiers mods = mouseEvent->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier | Qt::AltModifier);
                if (mods != Qt::NoModifier) {
                    // ImageStudio: Ctrl loads the mask as a selection (Shift
                    // adds, Alt subtracts, both intersect), Shift turns the
                    // mask off and on, Alt shows the mask on its own
                    d->view->setCurrentIndex(index);
                    Q_EMIT sigMaskClicked(int(mods));
                    return true;
                }
                // edit the mask, like clicking the mask thumbnail in the
                // classic editor
                d->view->setCurrentIndex(index);
                model->setData(index, true, KisNodeModel::InlineMaskActiveRole);
                return true;

            } else if (expanderClicked) {
                // ImageStudio: only a row that can open and close takes the
                // click here. On a plain layer this strip is the gap between
                // the thumbnail and the name, and a click there selects the
                // layer like anywhere else on the row.
                d->view->setExpanded(index, !d->view->isExpanded(index));
                return true;

            } else if (thumbnailClicked) {
                bool hasCorrectModifier = false;
                SelectionAction action = SELECTION_REPLACE;

                if (mouseEvent->modifiers() == Qt::ControlModifier) {
                    action = SELECTION_REPLACE;
                    hasCorrectModifier = true;
                } else if (mouseEvent->modifiers() == (Qt::ControlModifier | Qt::ShiftModifier)) {
                    action = SELECTION_ADD;
                    hasCorrectModifier = true;
                } else if (mouseEvent->modifiers() == (Qt::ControlModifier | Qt::AltModifier)) {
                    action = SELECTION_SUBTRACT;
                    hasCorrectModifier = true;
                } else if (mouseEvent->modifiers() == (Qt::ControlModifier | Qt::ShiftModifier | Qt::AltModifier)) {
                    action = SELECTION_INTERSECT;
                    hasCorrectModifier = true;
                }

                if (hasCorrectModifier) {
                    model->setData(index, QVariant(int(action)), KisNodeModel::SelectOpaqueRole);
                } else {
                    d->view->setCurrentIndex(index);
                    // ImageStudio: clicking the layer thumbnail goes back to
                    // editing the layer when its mask was being edited
                    if (index.data(KisNodeModel::InlineMaskActiveRole).toBool()) {
                        model->setData(index, false, KisNodeModel::InlineMaskActiveRole);
                    }
                }
                return hasCorrectModifier; //If not here then the item is !expanded when reaching return false;

            } else if (filterColorClicked) {
                model->setData(index, QVariant() /* unused */, KisNodeModel::FilterMaskPropertiesRole);
                return true;

            } else {
                auto clickedProperty = d->propForMousePos(index, mouseEvent->pos(), option);

                if (!clickedProperty) {
                    if (altButton) {
                        // ImageStudio: Alt-click on a layer fits its content
                        // to the window, as in the classic editor (Krita
                        // isolated the layer instead)
                        d->view->setCurrentIndex(index);
                        Q_EMIT sigFitLayerToScreen();

                        return true;
                    }
                    return false;
                }

                KisBaseNode::PropertyList props = index.data(KisNodeModel::PropertiesRole).value<KisBaseNode::PropertyList>();
                d->toggleProperty(props, &(*clickedProperty), mouseEvent->modifiers(), index);
                return true;
            }
        }
    }
    else if (event->type() == QEvent::ToolTip) {
        // ImageStudio: plain labels like the classic editor; the eye column
        // names itself, the rest of the row shows no tooltip (Krita's large
        // layer preview popup is not used)
        QHelpEvent *helpEvent = static_cast<QHelpEvent*>(event);
        const QPoint pos = helpEvent->pos();
        QString label;
        if (index.column() == NodeView::VISIBILITY_COL) {
            label = i18n("Toggles layer visibility. Alt-click to only show layer.");
        } else {
            const int effectRows = effectsRowCount(index);
            for (int row = 0; row < effectRows && label.isEmpty(); ++row) {
                if (effectEyeRect(fullOption, index, row).contains(pos)) {
                    label = row == 0 ? i18n("Toggle all layer effect visibilities")
                                     : i18n("Toggle individual layer effect visibility on or off");
                }
            }
            if (label.isEmpty() && option.rect.contains(pos)) {
                const QRect thumb = thumbnailClickRect(option, index);
                const QRect mask = maskThumbnailClickRect(option, index);
                const QRect fx = fxBadgeRect(option, index);
                if (fx.isValid() && fx.contains(pos)) {
                    label = i18n("Indicates layer effects");
                } else if (mask.isValid() && mask.contains(pos)) {
                    label = i18n("Layer mask thumbnail");
                } else if (mask.isValid() && QRect(QPoint(qMin(thumb.right(), mask.left()), thumb.top()),
                                                   QPoint(qMax(thumb.right(), mask.left()), thumb.bottom())).contains(pos)) {
                    label = i18n("Indicates layer mask is linked to layer");
                } else if (thumb.isValid() && thumb.contains(pos)) {
                    label = isGroupRow(index) ? i18n("Indicates a group") : i18n("Layer thumbnail");
                }
            }
        }
        if (!label.isEmpty()) {
            QToolTip::showText(helpEvent->globalPos(), label, d->view);
            return true;
        }
        auto hoveredProperty = d->propForMousePos(index, helpEvent->pos(), option);
        if (hoveredProperty &&
                (hoveredProperty->id == KisLayerPropertiesIcons::layerError.id() ||
                 hoveredProperty->id == KisLayerPropertiesIcons::layerColorSpaceMismatch.id())) {
            QToolTip::showText(helpEvent->globalPos(), hoveredProperty->state.toString(), d->view);
        } else {
            QToolTip::hideText();
        }
        return true;
    }

    return false;
}

void NodeDelegate::changeSelectionAndCurrentIndex(const QModelIndex &index)
{
    QItemSelectionModel *selectionModel = d->view->selectionModel();
    const bool wasSelected = selectionModel->isRowSelected(index.row(), index.parent());

    // if only one item is selected and that too is us then in that case we don't do anything to
    // the selection.
    if (selectionModel->selectedIndexes().size() == 1
        && selectionModel->isRowSelected(index.row(), index.parent())) {
        selectionModel->select(index, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    } else {
        selectionModel->select(index, QItemSelectionModel::Toggle | QItemSelectionModel::Rows);
    }

    const auto belongToSameRow = [](const QModelIndex &a, const QModelIndex &b) {
        return a.row() == b.row() && a.parent() == b.parent();
    };

    // in this condition we move the current index to the best guessed previous one.
    if (wasSelected && belongToSameRow(selectionModel->currentIndex(), index)) {
        selectionModel->setCurrentIndex(selectionModel->selectedRows().last(), QItemSelectionModel::NoUpdate);
    }
}

QWidget *NodeDelegate::createEditor(QWidget *parent, const QStyleOptionViewItem&, const QModelIndex &index) const
{
    // #400357 do not override QAbstractItemDelegate::setEditorData to update editor's text
    // because replacing the text while user type is confusing
    const QString &text = index.data(Qt::DisplayRole).toString();
    d->edit = new QLineEdit(text, parent);
    d->edit->setFocusPolicy(Qt::StrongFocus);
    d->edit->installEventFilter(const_cast<NodeDelegate*>(this)); //hack?
    return d->edit;
}

void NodeDelegate::setModelData(QWidget *widget, QAbstractItemModel *model, const QModelIndex &index) const
{
    QLineEdit *edit = qobject_cast<QLineEdit*>(widget);
    Q_ASSERT(edit);

    model->setData(index, edit->text(), Qt::DisplayRole);
}

void NodeDelegate::updateEditorGeometry(QWidget *widget, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    // ImageStudio: the name is edited in place, as in the classic editor
    QRect rc = textRect(option, index);
    rc.setTop(option.rect.top() + (d->rowHeight - widget->sizeHint().height()) / 2);
    rc.setHeight(widget->sizeHint().height());
    widget->setGeometry(rc.isValid() ? rc : option.rect);
}

void NodeDelegate::toggleSolo(const QModelIndex &index) {
    KisBaseNode::PropertyList props = index.data(KisNodeModel::PropertiesRole).value<KisBaseNode::PropertyList>();
    OptionalProperty visibilityProperty = d->findVisibilityProperty(props);
    d->toggleProperty(props, visibilityProperty, Qt::AltModifier, index);
}

void NodeDelegate::toggleVisible(const QModelIndex &index) {
    KisBaseNode::PropertyList props = index.data(KisNodeModel::PropertiesRole).value<KisBaseNode::PropertyList>();
    OptionalProperty visibilityProperty = d->findVisibilityProperty(props);
    if (!visibilityProperty) return;
    d->toggleProperty(props, visibilityProperty, Qt::NoModifier, index);
}


// PROTECTED


bool NodeDelegate::eventFilter(QObject *object, QEvent *event)
{
    switch (event->type()) {
    case QEvent::MouseButtonPress: {
        if (d->edit) {
            QMouseEvent *me = static_cast<QMouseEvent*>(event);
            if (!QRect(d->edit->mapToGlobal(QPoint()), d->edit->size()).contains(me->globalPos())) {
                Q_EMIT commitData(d->edit);
                Q_EMIT closeEditor(d->edit);
            }
        }
    } break;
    case QEvent::KeyPress: {
        QLineEdit *edit = qobject_cast<QLineEdit*>(object);
        if (edit && edit == d->edit) {
            QKeyEvent *ke = static_cast<QKeyEvent*>(event);
            switch (ke->key()) {
            case Qt::Key_Escape:
                Q_EMIT closeEditor(edit);
                return true;
            case Qt::Key_Tab:
                Q_EMIT commitData(edit);
                Q_EMIT closeEditor(edit, EditNextItem);
                return true;
            case Qt::Key_Backtab:
                Q_EMIT commitData(edit);
                Q_EMIT closeEditor(edit, EditPreviousItem);
                return true;
            case Qt::Key_Return:
            case Qt::Key_Enter:
                Q_EMIT commitData(edit);
                Q_EMIT closeEditor(edit);
                return true;
            default: break;
            }
        }
    } break;
    case QEvent::ShortcutOverride : {
        QLineEdit *edit = qobject_cast<QLineEdit*>(object);
        if (edit && edit == d->edit){
            auto* key = static_cast<QKeyEvent*>(event);
            if (key->modifiers() == Qt::NoModifier){
                switch (key->key()){
                case Qt::Key_Escape:
                case Qt::Key_Tab:
                case Qt::Key_Backtab:
                case Qt::Key_Return:
                case Qt::Key_Enter:
                    event->accept();
                    return true;
                default: break;
                }
            }
        }

    } break;
    case QEvent::FocusOut : {
        QLineEdit *edit = qobject_cast<QLineEdit*>(object);
        if (edit && edit == d->edit) {
            Q_EMIT commitData(edit);
            Q_EMIT closeEditor(edit);
        }
    }
    default: break;
    }

    return QAbstractItemDelegate::eventFilter(object, event);
}


// PRIVATE


QStyleOptionViewItem NodeDelegate::getOptions(const QStyleOptionViewItem &o, const QModelIndex &index)
{
    QStyleOptionViewItem option = o;
    QVariant v = index.data(Qt::FontRole);
    if (v.isValid()) {
        option.font = v.value<QFont>();
    }
    // ImageStudio: layer names use the panel's small type, as in the classic editor
    option.font.setPixelSize(10);
    option.fontMetrics = QFontMetrics(option.font);
    v = index.data(Qt::TextAlignmentRole);
    if (v.isValid())
        option.displayAlignment = QFlag(v.toInt());
    v = index.data(Qt::ForegroundRole);
    if (v.isValid())
        option.palette.setColor(QPalette::Text, v.value<QColor>());
    v = index.data(Qt::BackgroundRole);
    if (v.isValid())
        option.palette.setColor(QPalette::Window, v.value<QColor>());

   return option;
}

void NodeDelegate::drawProgressBar(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    // ImageStudio: no per-layer progress bar, as in the classic editor. A
    // transform reports progress on every live update, so the bar flashed
    // on and off along the bottom of the row many times a second while a
    // transform box was dragged.
    static const bool showLayerProgress = false;
    if (!showLayerProgress) return;

    QVariant value = index.data(KisNodeModel::ProgressRole);
    if (!value.isNull() && (value.toInt() >= 0 && value.toInt() <= 100)) {

        /// The progress bar will display under the layer name area. The bars have accurate data, so we
        /// probably don't need to also show the actual number for % complete

        KisNodeViewColorScheme scm;

        const QRect thumbnailRect = thumbnailClickRect(option, index);
        const QRect iconsRectR    = iconsRect(option, index);
        const int height = 5;
        const QRect rc = QRect(
            ((option.direction == Qt::RightToLeft) ?
              iconsRectR.bottomRight() :
              thumbnailRect.bottomRight()) - QPoint(0, height),
            ((option.direction == Qt::RightToLeft) ?
              thumbnailRect.bottomLeft() :
              iconsRectR.bottomLeft()));

        p->save();
        {
            p->setClipRect(rc);
            QStyle* style = QApplication::style();
            QStyleOptionProgressBar opt;

            opt.rect = rc;
            opt.minimum = 0;
            opt.maximum = 100;
            opt.progress = value.toInt();
            opt.textVisible = false;
            opt.textAlignment = Qt::AlignHCenter;
            opt.text = i18n("%1 %", opt.progress);
            opt.state = option.state;
            style->drawControl(QStyle::CE_ProgressBar, &opt, p, 0);
        }
        p->restore();
    }
}

void NodeDelegate::slotConfigChanged()
{
    KisConfig cfg(true);
    const int oldHeight = d->rowHeight;
    // cache values that require a config lookup and get used frequently
    d->thumbnailSize = KisNodeViewColorScheme::instance()->thumbnailSize();
    d->thumbnailGeometry = KisNodeViewColorScheme::instance()->relThumbnailRect();
    d->rowHeight = KisNodeViewColorScheme::instance()->rowHeight();

    const QColor newCheckersColor1 = cfg.checkersColor1();
    const QColor newCheckersColor2 = cfg.checkersColor2();

    // generate the checker backdrop for thumbnails
    const int step = d->thumbnailSize / 6;
    if ((d->checkers.width() != 2 * step) ||
        (d->checkersColor1 != newCheckersColor1) ||
        (d->checkersColor2 != newCheckersColor2)) {

        d->checkersColor1 = newCheckersColor1;
        d->checkersColor2 = newCheckersColor2;
        d->checkers = QImage(2 * step, 2 * step, QImage::Format_ARGB32);

        QPainter gc(&d->checkers);
        gc.fillRect(QRect(0, 0, step, step), newCheckersColor1);
        gc.fillRect(QRect(step, 0, step, step), newCheckersColor2);
        gc.fillRect(QRect(step, step, step, step), newCheckersColor1);
        gc.fillRect(QRect(0, step, step, step), newCheckersColor2);
    }

    if (d->rowHeight != oldHeight) {
        // QAbstractItemView/QTreeView don't even look at the index and redo the whole layout...
        Q_EMIT sizeHintChanged(QModelIndex());
    }
}

void NodeDelegate::slotUpdateIcon()
{
   KisLayerPropertiesIcons::instance()->updateIcons();
}

void NodeDelegate::slotResetState(){

    NodeView *view = d->view;
    QModelIndex root = view->rootIndex();
    int childs = view->model()->rowCount(root);
    if (childs > 0){
        QModelIndex firstChild = view->model()->index(0, 0, root);
        KisBaseNode::PropertyList props = firstChild.data(KisNodeModel::PropertiesRole).value<KisBaseNode::PropertyList>();

        OptionalProperty visibilityProperty = d->findVisibilityProperty(props);
        if(d->stasisIsDirty(root, visibilityProperty)){ // clean inStasis if mixed!
            d->resetPropertyStateRecursive(root, visibilityProperty);
        }
    }
}

QRect NodeDelegate::filterColorClickRect(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    KisNodeViewColorScheme scm;
    const QRect icons = iconsRect(option, index);

    // Filter masks have two unused properties/icons,
    // and we can use that space to draw the filter's selected color.

    QRect rc;
    const int dx = scm.iconSize() + scm.iconMargin();
    if (option.direction == Qt::RightToLeft) {
        // The free space is at the beginning on the left.
        rc.setRect(0, 0, icons.width() - dx, icons.height());
    } else {
        // The free space is at the end on the right.
        rc.setRect(dx, 0, icons.width() - dx, icons.height());
    }
    rc = rc.marginsRemoved(QMargins(8, 10, 8, 10));

    rc.translate(icons.x(), icons.y());

    return rc;
}
