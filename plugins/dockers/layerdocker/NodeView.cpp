/*
  SPDX-FileCopyrightText: 2006 Gábor Lehel <illissius@gmail.com>

  SPDX-License-Identifier: LGPL-2.0-or-later
*/
#include "NodeView.h"
#include "NodePropertyAction_p.h"
#include "NodeDelegate.h"
#include "NodeViewVisibilityDelegate.h"
#include "kis_node_model.h"
#include "kis_signals_blocker.h"


#include <kconfig.h>
#include <kconfiggroup.h>
#include <kis_config.h>
#include <kis_icon.h>
#include <ksharedconfig.h>
#include <KisKineticScroller.h>
#include <KoConfig.h>

#include <QtDebug>
#include <QContextMenuEvent>
#include <QHeaderView>
#include <QHelpEvent>
#include <QMenu>
#include <klocalizedstring.h>
#include <kis_layer_properties_icons.h>
#include <kis_base_node.h>
#include <QDrag>
#include <QMouseEvent>
#include <QPersistentModelIndex>
#include <QApplication>
#include <QPainter>
#include <QMimeData>
#include <QScrollBar>
#include <QScroller>

#include "kis_node_view_color_scheme.h"

#if (QT_VERSION >= QT_VERSION_CHECK(6, 0, 0))
#define QT6_SHIFT_SELECTION_WORKAROUND
#endif

#ifdef HAVE_X11
#define DRAG_WHILE_DRAG_WORKAROUND
#endif

#ifdef DRAG_WHILE_DRAG_WORKAROUND
#define DRAG_WHILE_DRAG_WORKAROUND_START() d->isDragging = true
#define DRAG_WHILE_DRAG_WORKAROUND_STOP() d->isDragging = false
#else
#define DRAG_WHILE_DRAG_WORKAROUND_START()
#define DRAG_WHILE_DRAG_WORKAROUND_STOP()
#endif


class Q_DECL_HIDDEN NodeView::Private
{
public:
    Private(NodeView* _q)
        : delegate(_q, _q)
#ifdef DRAG_WHILE_DRAG_WORKAROUND
        , isDragging(false)
#endif
#ifdef QT6_SHIFT_SELECTION_WORKAROUND
        , shiftClickFix(false)
#endif
    {
    }
    NodeDelegate delegate;
    QPersistentModelIndex hovered;
    QPoint lastPos;

#ifdef DRAG_WHILE_DRAG_WORKAROUND
    bool isDragging;
#endif
#ifdef QT6_SHIFT_SELECTION_WORKAROUND
    bool shiftClickFix;
#endif
    bool ignoreDataChanged = false;
};


NodeView::NodeView(QWidget *parent)
    : QTreeView(parent)
    , m_draggingFlag(false)
    , d(new Private(this))
{
    setItemDelegate(&d->delegate);
    connect(&d->delegate, SIGNAL(sigOpenLayerStyle()), this, SIGNAL(sigOpenLayerStyle()));
    connect(&d->delegate, SIGNAL(sigOpenProperties()), this, SIGNAL(sigOpenProperties()));
    connect(&d->delegate, SIGNAL(sigThumbnailDoubleClicked()), this, SIGNAL(sigThumbnailDoubleClicked()));
    connect(&d->delegate, SIGNAL(sigMaskClicked(int)), this, SIGNAL(sigMaskClicked(int)));
    connect(&d->delegate, SIGNAL(sigFitLayerToScreen()), this, SIGNAL(sigFitLayerToScreen()));

    setMouseTracking(true);
    setSelectionBehavior(SelectRows);
    setDefaultDropAction(Qt::MoveAction);
    setVerticalScrollMode(QAbstractItemView::ScrollPerItem);
    setSelectionMode(QAbstractItemView::ExtendedSelection);
    setRootIsDecorated(false);
    // ImageStudio: the layer column always fits the panel, as in the classic editor
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    header()->hide();
    setDragEnabled(true);
    setDragDropMode(QAbstractItemView::DragDrop);
    setAcceptDrops(true);
    setDropIndicatorShown(true);

    {
        QScroller *scroller = KisKineticScroller::createPreconfiguredScroller(this);
        if (scroller) {
            connect(scroller, SIGNAL(stateChanged(QScroller::State)),
                    this, SLOT(slotScrollerStateChanged(QScroller::State)));
        }
    }
}

NodeView::~NodeView()
{
    delete d;
}

void NodeView::setModel(QAbstractItemModel *model)
{
    QTreeView::setModel(model);

    if (!this->model()->inherits("KisNodeModel") && !this->model()->inherits("KisNodeFilterProxyModel")) {
        qWarning() << "NodeView may not work with" << model->metaObject()->className();
    }
    if (this->model()->columnCount() != 3) {
        qWarning() << "NodeView: expected 2 model columns, got " << this->model()->columnCount();
    }

    // ImageStudio: the columns are laid out again whenever the model resets
    // (a document is opened, closed or switched): see syncColumns()
    connect(this->model(), SIGNAL(modelReset()), this, SLOT(syncColumns()), Qt::QueuedConnection);
    connect(this->model(), SIGNAL(layoutChanged()), this, SLOT(syncColumns()), Qt::QueuedConnection);
    connect(this->model(), SIGNAL(columnsInserted(QModelIndex,int,int)), this, SLOT(syncColumns()), Qt::QueuedConnection);
    connect(this->model(), SIGNAL(columnsRemoved(QModelIndex,int,int)), this, SLOT(syncColumns()), Qt::QueuedConnection);

    // the default may be too large for our visibility icon
    header()->setMinimumSectionSize(KisNodeViewColorScheme::instance()->visibilityColumnWidth());
    syncColumns();
}

void NodeView::syncColumns()
{
    QHeaderView *h = header();
    if (!model() || h->count() < 3) return;

    // eye column first, then the (optional) checkbox column, then the layer
    if (h->visualIndex(VISIBILITY_COL) != 0) {
        h->moveSection(h->visualIndex(VISIBILITY_COL), 0);
    }
    if (h->visualIndex(SELECTED_COL) != 1) {
        h->moveSection(h->visualIndex(SELECTED_COL), 1);
    }

    KisNodeViewColorScheme scm;
    const bool useCheckbox = KisConfig(true).useLayerSelectionCheckbox();

    h->setStretchLastSection(false);
    // ImageStudio: after a model reset Qt can keep a stale width and position
    // for a hidden section that was moved. The layer column then starts in
    // the wrong place and the eye column is left unpainted. Showing the
    // section and hiding it again resets Qt's bookkeeping.
    h->setSectionHidden(SELECTED_COL, false);
    h->resizeSection(SELECTED_COL, scm.selectedButtonColumnWidth());
    h->setSectionHidden(SELECTED_COL, !useCheckbox);
    h->resizeSection(VISIBILITY_COL, scm.visibilityColumnWidth());

    int otherColumnsWidth = scm.visibilityColumnWidth();
    if (useCheckbox) {
        otherColumnsWidth += scm.selectedButtonColumnWidth();
    }
    // the layer column fills what the viewport has left, so there is never a
    // horizontal scroll bar
    h->resizeSection(DEFAULT_COL, qMax(0, viewport()->width() - otherColumnsWidth));
}

void NodeView::addPropertyActions(QMenu *menu, const QModelIndex &index)
{
    KisBaseNode::PropertyList list = index.data(KisNodeModel::PropertiesRole).value<KisBaseNode::PropertyList>();
    for (int i = 0, n = list.count(); i < n; ++i) {
        if (list.at(i).isMutable) {
            PropertyAction *a = new PropertyAction(i, list.at(i), index, menu);
            connect(a, SIGNAL(toggled(bool,QPersistentModelIndex,int)),
                    this, SLOT(slotActionToggled(bool,QPersistentModelIndex,int)));
            menu->addAction(a);
        }
    }
}

void NodeView::updateNode(const QModelIndex &index)
{
    dataChanged(index, index);
}

void NodeView::toggleSolo(const QModelIndex &index) {
    d->delegate.toggleSolo(index);
}

QItemSelectionModel::SelectionFlags  NodeView::selectionCommand(const QModelIndex &index, const QEvent *event) const {
    //When adding a layer with Shift or Ctrl is held, the selection will expand to add that new layer,
    //So to avoid that we explicitly select the new layer.
    if (!event && QApplication::keyboardModifiers() != Qt::NoModifier
#ifdef QT6_SHIFT_SELECTION_WORKAROUND
        && !d->shiftClickFix
#endif
    ) {
#ifdef QT6_SHIFT_SELECTION_WORKAROUND
        d->shiftClickFix = false;
#endif
        return QItemSelectionModel::ClearAndSelect;
    }

#ifdef QT6_SHIFT_SELECTION_WORKAROUND
    //Clear this just in case
    d->shiftClickFix = false;

    //Qt6 has a bug/feature? where after you do a shift selection it sends a second selection event with the event argument being null
    //This triggers the logic above, so we explicitly avoid the next null event
    if (event &&
        (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::KeyPress) &&
        QApplication::keyboardModifiers() & Qt::ShiftModifier)
      d->shiftClickFix = true;
#endif

    //We still get ctrl click events so we need to ignore those
    if (event &&
        event->type() == QEvent::MouseButtonPress && (static_cast<const QMouseEvent*>(event)->modifiers() & Qt::ControlModifier))
        return QItemSelectionModel::NoUpdate;

    return QTreeView::selectionCommand(index, event);
}

QModelIndex NodeView::indexAt(const QPoint &point) const
{
    KisNodeViewColorScheme scm;

    QModelIndex index = QTreeView::indexAt(point);
    if (!index.isValid()) {
        // Middle is a good position for both LTR and RTL layouts
        // First reset x, then get the x in the middle
        index = QTreeView::indexAt(point - QPoint(point.x(), 0) + QPoint(width() / 2, 0));
    }

    return index;
}

bool NodeView::viewportEvent(QEvent *e)
{
    if (e->type() == QEvent::Resize) {
        // the viewport narrows when the vertical scroll bar appears
        const bool result = QTreeView::viewportEvent(e);
        syncColumns();
        return result;
    }
    if (model()) {
        switch(e->type()) {
        case QEvent::MouseButtonPress: {
            DRAG_WHILE_DRAG_WORKAROUND_STOP();

            const QPoint pos = static_cast<QMouseEvent*>(e)->pos();
            d->lastPos = pos;

            if (!indexAt(pos).isValid()) {
                return QTreeView::viewportEvent(e);
            }
            QModelIndex index = model()->buddy(indexAt(pos));
            if (d->delegate.editorEvent(e, model(), optionForIndex(index), index)) {
                return true;
            }
        } break;
        case QEvent::MouseButtonRelease: {
            const QPoint pos = static_cast<QMouseEvent*>(e)->pos();
            QModelIndex index = model()->buddy(indexAt(pos));
            if (!indexAt(pos).isValid()) {
                return QTreeView::viewportEvent(e);
            }
            if (d->delegate.editorEvent(e, model(), optionForIndex(index), index)) {
                //Sometimes 2 items become active, to prevent that we explicitly turn off all but the first active item
                std::optional<QModelIndex> active_ind = getActiveItem();
                if (active_ind.has_value()) {
                    setExclusiveActiveItem(active_ind.value());
                }
                return true;
            }
        } break;
        case QEvent::Leave: {
            viewport()->unsetCursor();
            QEvent e(QEvent::Leave);
            d->delegate.editorEvent(&e, model(), optionForIndex(d->hovered), d->hovered);
            d->hovered = QModelIndex();
            Q_EMIT sigHoveredIndexChanged(QModelIndex());
        } break;
        case QEvent::MouseMove: {
#ifdef DRAG_WHILE_DRAG_WORKAROUND
            if (d->isDragging) {
                return false;
            }
#endif

            const QPoint pos = static_cast<QMouseEvent*>(e)->pos();
            QModelIndex hovered = indexAt(pos);
            if (hovered != d->hovered) {
                if (d->hovered.isValid()) {
                    QEvent e(QEvent::Leave);
                    d->delegate.editorEvent(&e, model(), optionForIndex(d->hovered), d->hovered);
                }
                if (hovered.isValid()) {
                    QEvent e(QEvent::Enter);
                    d->delegate.editorEvent(&e, model(), optionForIndex(hovered), hovered);
                }
                d->hovered = hovered;
                Q_EMIT sigHoveredIndexChanged(hovered);
                // ImageStudio: a pointing hand over the layer rows, the arrow
                // over the empty space below them, as in the classic editor
                if (hovered.isValid()) {
                    viewport()->setCursor(Qt::PointingHandCursor);
                } else {
                    viewport()->unsetCursor();
                }
            }
            /* This is a workaround for a bug in QTreeView that immediately begins a dragging action
            when the mouse lands on the decoration/icon of a different index and moves 1 pixel or more */
            Qt::MouseButtons buttons = static_cast<QMouseEvent*>(e)->buttons();
            if ((Qt::LeftButton | Qt::MiddleButton) & buttons) {
                if ((pos - d->lastPos).manhattanLength() > qApp->startDragDistance()) {
                    return QTreeView::viewportEvent(e);
                }
                return true;
            }
        } break;
        case QEvent::ToolTip: {
            const QPoint pos = static_cast<QHelpEvent*>(e)->pos();
            if (!indexAt(pos).isValid()) {
                return QTreeView::viewportEvent(e);
            }
            QModelIndex index = model()->buddy(indexAt(pos));
            return d->delegate.editorEvent(e, model(), optionForIndex(index), index);
        } break;
        case QEvent::Resize: {
            scheduleDelayedItemsLayout();
            break;
        }
        default: break;
        }
    }

    return QTreeView::viewportEvent(e);
}

void NodeView::contextMenuEvent(QContextMenuEvent *e)
{
    QTreeView::contextMenuEvent(e);
    {
        // ImageStudio: right-click on an eye, as in the classic editor
        const QModelIndex eye = QTreeView::indexAt(e->pos());
        if (eye.isValid() && eye.column() == VISIBILITY_COL) {
            const QModelIndex row = eye.siblingAtColumn(0);
            bool visible = true;
            const KisBaseNode::PropertyList props = row.data(KisNodeModel::PropertiesRole).value<KisBaseNode::PropertyList>();
            Q_FOREACH (const KisBaseNode::Property &p, props) {
                if (p.id == KisLayerPropertiesIcons::visible.id()) visible = p.state.toBool();
            }
            QMenu menu(this);
            QAction *one = menu.addAction(visible ? i18n("Hide this layer") : i18n("Show this layer"));
            QAction *others = menu.addAction(i18n("Show/Hide all other layers"));
            QAction *picked = menu.exec(e->globalPos());
            if (picked == one) {
                d->delegate.toggleVisible(eye);
            } else if (picked == others) {
                d->delegate.toggleSolo(eye);
            }
            e->accept();
            return;
        }
    }
    QModelIndex i = indexAt(e->pos());
    if (model())
        i = model()->buddy(i);
    showContextMenu(e->globalPos(), i);
}

bool NodeView::isThumbnailAt(const QPoint &globalPos, const QModelIndex &index) const
{
    if (!index.isValid()) return false;
    return d->delegate.isThumbnailAt(optionForIndex(index), index, viewport()->mapFromGlobal(globalPos));
}

bool NodeView::isMaskThumbnailAt(const QPoint &globalPos, const QModelIndex &index) const
{
    if (!index.isValid()) return false;
    return d->delegate.isMaskThumbnailAt(optionForIndex(index), index, viewport()->mapFromGlobal(globalPos));
}

int NodeView::effectsRowAt(const QPoint &globalPos, const QModelIndex &index) const
{
    if (!index.isValid()) return -1;
    return d->delegate.effectsRowAt(optionForIndex(index), index, viewport()->mapFromGlobal(globalPos));
}

void NodeView::showContextMenu(const QPoint &globalPos, const QModelIndex &index)
{
    Q_EMIT contextMenuRequested(globalPos, index);
}

void NodeView::currentChanged(const QModelIndex &current, const QModelIndex &previous)
{
    QTreeView::currentChanged(current, previous);
    if (current != previous) {
        Q_ASSERT(!current.isValid() || current.model() == model());
        KisSignalsBlocker blocker(this);
        model()->setData(current, true, KisNodeModel::ActiveRole);
    }
}

void NodeView::dataChanged(const QModelIndex &topLeft, const QModelIndex &bottomRight, const QVector<int> &/*roles*/)
{
    QTreeView::dataChanged(topLeft, bottomRight);

    if (d->ignoreDataChanged){
      d->ignoreDataChanged = false;
      return;
    }

    for (int x = topLeft.row(); x <= bottomRight.row(); ++x) {
        for (int y = topLeft.column(); y <= bottomRight.column(); ++y) {
            QModelIndex index = topLeft.sibling(x, y);
            if (index.data(KisNodeModel::ActiveRole).toBool()) {
                if (currentIndex() != index) {
                    setCurrentIndex(index);
                }

                return;
            }
        }
    }
}

void NodeView::selectionChanged(const QItemSelection &selected, const QItemSelection &deselected)
{
    QTreeView::selectionChanged(selected, deselected);
    // XXX: selectedIndexes() does not include hidden (collapsed) items, is this really intended?
    Q_EMIT selectionChanged(selectedIndexes());
}

void NodeView::slotActionToggled(bool on, const QPersistentModelIndex &index, int num)
{
    KisBaseNode::PropertyList list = index.data(KisNodeModel::PropertiesRole).value<KisBaseNode::PropertyList>();
    list[num].state = on;
    const_cast<QAbstractItemModel*>(index.model())->setData(index, QVariant::fromValue(list), KisNodeModel::PropertiesRole);
}

QStyleOptionViewItem NodeView::optionForIndex(const QModelIndex &index) const
{
#if (QT_VERSION < QT_VERSION_CHECK(6, 0, 0))
    QStyleOptionViewItem option = viewOptions();
#else
    QStyleOptionViewItem option;
    initViewItemOption(&option);
#endif
    option.rect = visualRect(index);
    if (index == currentIndex())
        option.state |= QStyle::State_HasFocus;
    return option;
}

namespace {

// ImageStudio: the system closed-hand ("grabbing") cursor, the same art the
// Hand tool and panning use (Qt::ClosedHandCursor). On Windows that cursor is
// a picture in the platform plugin's resources; pick the size Windows itself
// would use for this screen. Returns a null pixmap where there is none.
QPixmap systemClosedHandPixmap(qreal dpr, QPoint *hotSpot)
{
    struct Entry { int size; int hx; int hy; };
    static const Entry entries[] = { {32, 10, 12}, {48, 15, 16}, {64, 20, 24} };

    const int wanted = qRound(32 * dpr);
    const Entry *best = &entries[0];
    for (const Entry &e : entries) {
        if (qAbs(e.size - wanted) < qAbs(best->size - wanted)) best = &e;
    }

    QPixmap pm(QString(":/qt-project.org/windows/cursors/images/closedhandcursor_%1.png").arg(best->size));
    if (pm.isNull()) {
        return pm;
    }
    // shown at the size Windows uses for cursors on this screen
    const qreal pmDpr = qreal(best->size) / 32.0;
    pm.setDevicePixelRatio(pmDpr);
    *hotSpot = QPointF(best->hx / pmDpr, best->hy / pmDpr).toPoint();
    return pm;
}

} // namespace

void NodeView::startDrag(Qt::DropActions supportedActions)
{
    DRAG_WHILE_DRAG_WORKAROUND_START();

    // ImageStudio: same steps as QAbstractItemView::startDrag(), plus the
    // system closed-hand cursor for the whole drag (reordering rows, dropping
    // on the panel buttons or on a canvas), as in the classic editor.
    QModelIndexList indexes;
    Q_FOREACH (const QModelIndex &index, selectedIndexes()) {
        if (model()->flags(index) & Qt::ItemIsDragEnabled) {
            indexes << index;
        }
    }
    if (indexes.isEmpty()) {
        return;
    }

    QMimeData *data = model()->mimeData(indexes);
    if (!data) {
        return;
    }

    // a picture of the dragged rows, like the stock view makes
    QRect bounds;
    QList<QRect> rowRects;
    Q_FOREACH (const QModelIndex &index, indexes) {
        const QRect r = visualRect(index).intersected(viewport()->rect());
        if (r.isEmpty()) continue;
        rowRects << r;
        bounds |= r;
    }

    QDrag *drag = new QDrag(this);
    drag->setMimeData(data);

    const qreal dpr = viewport()->devicePixelRatioF();
    QPoint handHotSpot;
    const QPixmap hand = systemClosedHandPixmap(dpr, &handHotSpot);

    // The drag cursor's corner always sits on the mouse point, which would put
    // the hand off to the lower right. So the hand goes into the drag picture,
    // centred on the mouse point like a normal cursor, and the drag cursors
    // themselves are left empty.
    const QPoint mouse = d->lastPos;
    QRect canvas = bounds;
    QRect handRect;
    if (!hand.isNull()) {
        handRect = QRect(mouse - handHotSpot, (QSizeF(hand.size()) / hand.devicePixelRatio()).toSize());
        canvas |= handRect;
    }

    if (!canvas.isEmpty()) {
        QPixmap picture(canvas.size() * dpr);
        picture.setDevicePixelRatio(dpr);
        picture.fill(Qt::transparent);
        {
            QPainter p(&picture);
            p.setOpacity(0.75);
            Q_FOREACH (const QRect &r, rowRects) {
                p.drawPixmap(r.topLeft() - canvas.topLeft(), viewport()->grab(r));
            }
            if (!hand.isNull()) {
                p.setOpacity(1.0);
                p.setRenderHint(QPainter::SmoothPixmapTransform, true);
                p.drawPixmap(QRectF(handRect.translated(-canvas.topLeft())), hand, QRectF(hand.rect()));
            }
        }
        drag->setPixmap(picture);
        drag->setHotSpot(mouse - canvas.topLeft());
    }

    if (!hand.isNull()) {
        QPixmap none(1, 1);
        none.fill(Qt::transparent);
        drag->setDragCursor(none, Qt::MoveAction);
        drag->setDragCursor(none, Qt::LinkAction);
        drag->setDragCursor(none, Qt::IgnoreAction);

        // Alt-drag copies: a small plus beside the hand
        const int unit = qRound(dpr * 9);
        QPixmap plus(qRound(dpr * 19), qRound(dpr * 19));
        plus.fill(Qt::transparent);
        {
            QPainter p(&plus);
            const QRect box(plus.width() - unit - 1, plus.height() - unit - 1, unit, unit);
            p.fillRect(box, Qt::white);
            p.setPen(QPen(Qt::black, qMax(1, qRound(dpr))));
            p.drawRect(box);
            const int c = qMax(1, qRound(dpr * 1.5));
            const QPoint mid = box.center();
            p.fillRect(QRect(mid.x() - c / 2, box.top() + 2 * c, c, box.height() - 4 * c + 1), Qt::black);
            p.fillRect(QRect(box.left() + 2 * c, mid.y() - c / 2, box.width() - 4 * c + 1, c), Qt::black);
        }
        drag->setDragCursor(plus, Qt::CopyAction);
    }

    Qt::DropAction defaultAction = Qt::IgnoreAction;
    if (defaultDropAction() != Qt::IgnoreAction && (supportedActions & defaultDropAction())) {
        defaultAction = defaultDropAction();
    } else if ((supportedActions & Qt::CopyAction) && dragDropMode() != QAbstractItemView::InternalMove) {
        defaultAction = Qt::CopyAction;
    }

    // KisNodeModel moves the layers itself in dropMimeData(), so unlike the
    // stock view nothing is removed here after a MoveAction
    drag->exec(supportedActions, defaultAction);
    setState(NoState);
}

QPixmap NodeView::createDragPixmap() const
{
    const QModelIndexList selectedIndexes = selectionModel()->selectedIndexes();
    Q_ASSERT(!selectedIndexes.isEmpty());

    const int itemCount = selectedIndexes.count();

    // If more than one item is dragged, align the items inside a
    // rectangular grid. The maximum grid size is limited to 4 x 4 items.
    int xCount = 2;
    int size = 96;
    if (itemCount > 9) {
        xCount = 4;
        size = KisIconUtils::SizeLarge;
    }
    else if (itemCount > 4) {
        xCount = 3;
        size = KisIconUtils::SizeHuge;
    }
    else if (itemCount < xCount) {
        xCount = itemCount;
    }

    int yCount = itemCount / xCount;
    if (itemCount % xCount != 0) {
        ++yCount;
    }

    if (yCount > xCount) {
        yCount = xCount;
    }

    // Draw the selected items into the grid cells
    QPixmap dragPixmap(xCount * size + xCount - 1, yCount * size + yCount - 1);
    dragPixmap.fill(Qt::transparent);

    QPainter painter(&dragPixmap);
    int x = 0;
    int y = 0;
    Q_FOREACH (const QModelIndex &selectedIndex, selectedIndexes) {
        const QImage img = selectedIndex.data(int(KisNodeModel::BeginThumbnailRole) + size).value<QImage>();
        painter.drawPixmap(x, y, QPixmap::fromImage(img.scaled(QSize(size, size), Qt::KeepAspectRatio, Qt::SmoothTransformation)));

        x += size + 1;
        if (x >= dragPixmap.width()) {
            x = 0;
            y += size + 1;
        }
        if (y >= dragPixmap.height()) {
            break;
        }
    }

    return dragPixmap;
}

void NodeView::resizeEvent(QResizeEvent * event)
{
    setIndentation(KisNodeViewColorScheme::instance()->indentation());
    QTreeView::resizeEvent(event);
    syncColumns();
}

void NodeView::paintEvent(QPaintEvent *event)
{
    event->accept();
    QTreeView::paintEvent(event);
}

void NodeView::drawBranches(QPainter *painter, const QRect &rect,
                               const QModelIndex &index) const
{
#if (QT_VERSION < QT_VERSION_CHECK(6, 0, 0))
    QStyleOptionViewItem option = viewOptions();
#else
    QStyleOptionViewItem option;
    initViewItemOption(&option);
#endif
    option.rect = rect;
    // This is not really a job for an item delegate, but the logic was already there
    d->delegate.drawBranches(painter, option, index);
}

void NodeView::dropEvent(QDropEvent *ev)
{
    // ImageStudio: inside the panel, Alt-drag copies the layers and a plain
    // drag (Ctrl included) moves them, as in the classic editor
    if (ev->source() == this) {
        ev->setDropAction((QApplication::keyboardModifiers() & Qt::AltModifier) ? Qt::CopyAction : Qt::MoveAction);
    }
    QTreeView::dropEvent(ev);
    DRAG_WHILE_DRAG_WORKAROUND_STOP();
}

int NodeView::cursorPageIndex() const
{
    QSize size(visualRect(model()->index(0, 0, QModelIndex())).width(), visualRect(model()->index(0, 0, QModelIndex())).height());
    int scrollBarValue = verticalScrollBar()->value();

    QPoint cursorPosition = QWidget::mapFromGlobal(QCursor::pos());

    int numberRow = (cursorPosition.y() + scrollBarValue) / size.height();

    //If cursor is at the half button of the page then the move action is performed after the slide, otherwise it is
    //performed before the page
    if (abs((cursorPosition.y() + scrollBarValue) - size.height()*numberRow) > (size.height()/2)) {
        numberRow++;
    }

    if (numberRow > model()->rowCount(QModelIndex())) {
        numberRow = model()->rowCount(QModelIndex());
    }

    return numberRow;
}

void NodeView::dragEnterEvent(QDragEnterEvent *ev)
{
    DRAG_WHILE_DRAG_WORKAROUND_START();

    QVariant data = QVariant::fromValue(
        static_cast<void*>(const_cast<QMimeData*>(ev->mimeData())));
    model()->setData(QModelIndex(), data, KisNodeModel::DropEnabled);

    QTreeView::dragEnterEvent(ev);
}

void NodeView::dragMoveEvent(QDragMoveEvent *ev)
{
    DRAG_WHILE_DRAG_WORKAROUND_START();
    QTreeView::dragMoveEvent(ev);
    if (ev->source() == this && ev->isAccepted()) {
        ev->setDropAction((QApplication::keyboardModifiers() & Qt::AltModifier) ? Qt::CopyAction : Qt::MoveAction);
        ev->accept();
    }
}

void NodeView::dragLeaveEvent(QDragLeaveEvent *e)
{
    QTreeView::dragLeaveEvent(e);
    DRAG_WHILE_DRAG_WORKAROUND_STOP();
}

void NodeView::mousePressEvent(QMouseEvent *e) {
    // ImageStudio: Alt-click on the line between two layers clips the upper
    // one to the one below it (or releases it), as in the classic editor
    if (e->button() == Qt::LeftButton && e->modifiers() == Qt::AltModifier) {
        const QModelIndex at = QTreeView::indexAt(e->pos());
        if (at.isValid() && at.column() != VISIBILITY_COL) {
            const QRect r = visualRect(at);
            const int edge = 3;
            QModelIndex upper;
            if (e->pos().y() <= r.top() + edge) {
                upper = indexAbove(at);
            } else if (e->pos().y() >= r.bottom() - edge && indexBelow(at).isValid()) {
                upper = at;
            }
            if (upper.isValid()) {
                setCurrentIndex(upper.siblingAtColumn(0));
                Q_EMIT sigToggleClipping();
                e->accept();
                return;
            }
        }
    }
    if (!(e->modifiers() & Qt::ControlModifier)) {
        QTreeView::mousePressEvent(e);
        return;
    }

    std::optional<QModelIndex> ind = getActiveItem();
    QTreeView::mousePressEvent(e);

    if (ind.has_value()) {
        setExclusiveActiveItem(ind.value());
    }
}

bool NodeView::isDragging() const
{
    return m_draggingFlag;
}

void NodeView::setDraggingFlag(bool flag)
{
    m_draggingFlag = flag;
}

void NodeView::slotUpdateIcons()
{
    d->delegate.slotUpdateIcon();
}

void NodeView::slotScrollerStateChanged(QScroller::State state){
    KisKineticScroller::updateCursor(this, state);
}

void NodeView::slotConfigurationChanged()
{
    setIndentation(KisNodeViewColorScheme::instance()->indentation());
    updateSelectedCheckboxColumn();
    d->delegate.slotConfigChanged();
}

void NodeView::updateSelectedCheckboxColumn()
{
    syncColumns();
}

std::optional<QModelIndex> NodeView::getActiveItem()
{
    QAbstractItemModel* mdl = model(); 

    int rows = mdl->rowCount();
    int clmns = mdl->columnCount();

    for (int i = 0; i < rows; i++) {
        for (int j = 0; j < clmns; j++) {
           auto index = mdl->index(i, j);
           if (mdl->data(index, KisNodeModel::ActiveRole).toBool()){
              return index;
           }
        }
    }

    return {};
}

void NodeView::setExclusiveActiveItem(QModelIndex index)
{
    QAbstractItemModel* mdl = model(); 

    int rows = mdl->rowCount();
    int clmns = mdl->columnCount();

    for (int i = 0; i < rows; i++) {
        for (int j = 0; j < clmns; j++) {
           QModelIndex ind = mdl->index(i, j);
           
           //Suppress the data changed event, so that it doesn't mess with the selection
           d->ignoreDataChanged = true;
           mdl->setData(ind, false, KisNodeModel::ActiveRole);
        }
    }

    d->ignoreDataChanged = true;
    mdl->setData(index, true, KisNodeModel::ActiveRole);

    selectionModel()->setCurrentIndex(index, QItemSelectionModel::NoUpdate);
}
