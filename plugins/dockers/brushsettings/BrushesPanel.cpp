/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "BrushesPanel.h"

#include <QApplication>
#include <QContextMenuEvent>
#include <QDrag>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QSizeGrip>
#include <QLabel>
#include <QLineEdit>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <QSlider>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <klocalizedstring.h>

namespace
{

// sizes in logical pixels, from the approved preview (Photoshop at 150%, divided by 1.5)
const int PanelFontPx = 9;
const int HeaderHeight = 29;
const int DepthIndent = 20;
const int ItemIndent = 20;
const int ItemGap = 2;
const int NameHeight = 14;
const int NameViewHeight = 20;
const int RecentTile = 31;
const int BarIcon = 14;

const char *BrushMime = "application/x-imagestudio-brush";

QFont panelFont(const QFont &base)
{
    QFont font(base);
    font.setPixelSize(PanelFontPx);
    return font;
}

QColor headerColor(const QPalette &pal) { return pal.color(QPalette::Window).darker(122); }
QColor itemColor(const QPalette &pal) { return pal.color(QPalette::Window).darker(110); }
QColor currentColor(const QPalette &pal) { return pal.color(QPalette::Window).lighter(128); }
QColor lineColor(const QPalette &pal) { return pal.color(QPalette::Window).darker(135); }

QToolButton *barButton(BrushPanelIcons::Kind kind, const QString &tip, QWidget *parent)
{
    QToolButton *button = new QToolButton(parent);
    button->setAutoRaise(true);
    button->setIcon(BrushPanelIcons::icon(kind, parent->palette().color(QPalette::WindowText), BarIcon));
    button->setIconSize(QSize(BarIcon, BarIcon));
    button->setFixedSize(22, 20);
    button->setToolTip(tip);
    return button;
}

}

// ---- BrushGroupView ---------------------------------------------------------------

BrushGroupView::BrushGroupView(QWidget *parent)
    : QAbstractScrollArea(parent)
{
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    setAcceptDrops(true);
    viewport()->setAcceptDrops(true);
    // hovering a brush shows a larger stroke preview, as in the classic panel
    viewport()->setMouseTracking(true);
    setFont(panelFont(font()));
    verticalScrollBar()->setSingleStep(HeaderHeight);

    m_hoverTimer = new QTimer(this);
    m_hoverTimer->setSingleShot(true);
    m_hoverTimer->setInterval(700);
    connect(m_hoverTimer, &QTimer::timeout, this, &BrushGroupView::showHoverPreview);
}

void BrushGroupView::setViewOptions(bool names, bool strokes, bool tips, bool info)
{
    if (!names && !strokes && !tips) names = true;   // something must show
    m_showNames = names;
    m_showStrokes = strokes;
    m_showTips = tips;
    m_showInfo = info;
    // a list of names, or a grid of strokes or tips
    m_viewMode = (strokes || !names) ? StrokeView : NameView;
    relayout();
    viewport()->update();
}

void BrushGroupView::showHoverPreview()
{
    if (m_hoverItem < 0 || m_hoverItem >= m_content.items.size() || !m_provider || !underMouse()) return;
    const qreal dpr = devicePixelRatioF();
    const QSize logical(260, 70);
    QImage stroke = m_provider(m_content.items[m_hoverItem], QSize(qRound(logical.width() * dpr), qRound(logical.height() * dpr)));
    if (stroke.isNull()) return;
    stroke.setDevicePixelRatio(dpr);
    if (!m_hoverPreview) {
        m_hoverPreview = new QLabel(this, Qt::ToolTip | Qt::FramelessWindowHint);
        m_hoverPreview->setAttribute(Qt::WA_ShowWithoutActivating);
        m_hoverPreview->setStyleSheet(QStringLiteral("QLabel { background: #3a3a3a; border: 1px solid #222; padding: 4px; }"));
    }
    m_hoverPreview->setPixmap(QPixmap::fromImage(stroke));
    m_hoverPreview->adjustSize();
    m_hoverPreview->move(viewport()->mapToGlobal(m_hoverPos + QPoint(16, 18)));
    m_hoverPreview->show();
}

void BrushGroupView::hideHoverPreview()
{
    m_hoverTimer->stop();
    if (m_hoverPreview) m_hoverPreview->hide();
}

void BrushGroupView::leaveEvent(QEvent *event)
{
    hideHoverPreview();
    m_hoverItem = -1;
    QAbstractScrollArea::leaveEvent(event);
}

void BrushGroupView::setContent(const BrushesPanelContent &content)
{
    m_content = content;
    // group indexes changed: find the current brush's group again
    m_currentGroup = -1;
    for (int i = 0; i < m_content.items.size(); i++) {
        if (m_content.items[i].resourceId == m_current) {
            m_currentGroup = groupOfItem(i);
            break;
        }
    }
    relayout();
}

void BrushGroupView::setThumbnailProvider(const ThumbnailProvider &provider)
{
    m_provider = provider;
    viewport()->update();
}

void BrushGroupView::setFilter(const QString &text)
{
    m_filter = text.trimmed();
    relayout();
}

void BrushGroupView::setThumbnailHeight(int height)
{
    height = qBound(30, height, 90);
    if (height == m_thumbHeight) return;
    m_thumbHeight = height;
    relayout();
}

void BrushGroupView::setViewMode(ViewMode mode)
{
    if (mode == m_viewMode) return;
    m_viewMode = mode;
    relayout();
}

void BrushGroupView::setCurrentResource(int resourceId)
{
    m_current = resourceId;
    for (int i = 0; i < m_content.items.size(); i++) {
        if (m_content.items[i].resourceId == resourceId) {
            const int group = groupOfItem(i);
            if (group >= 0) m_currentGroup = group;
            break;
        }
    }
    viewport()->update();
}

void BrushGroupView::setExpandedGroups(const QSet<QString> &keys)
{
    m_expanded = keys;
    relayout();
}

void BrushGroupView::thumbnailsChanged()
{
    viewport()->update();
}

int BrushGroupView::groupOfItem(int item) const
{
    if (item < 0) return -1;
    for (int g = 0; g < m_content.groups.size(); g++) {
        if (m_content.groups[g].items.contains(item)) return g;
    }
    return -1;
}

bool BrushGroupView::matches(int item) const
{
    return m_filter.isEmpty() || m_content.items[item].name.contains(m_filter, Qt::CaseInsensitive);
}

bool BrushGroupView::groupHasMatches(int group) const
{
    const BrushesPanelGroup &g = m_content.groups[group];
    Q_FOREACH (int item, g.items) {
        if (matches(item)) return true;
    }
    Q_FOREACH (int child, g.children) {
        if (groupHasMatches(child)) return true;
    }
    return false;
}

int BrushGroupView::columns(int depth) const
{
    if (m_viewMode == NameView) return 1;
    const int available = viewport()->width() - ItemIndent - depth * DepthIndent;
    const int minimum = qMax(90, int(m_thumbHeight * 3.2));
    return qMax(1, (available + ItemGap) / (minimum + ItemGap));
}

void BrushGroupView::relayout()
{
    m_rows.clear();
    m_contentHeight = 0;

    Q_FOREACH (int group, m_content.topGroups) {
        addGroupRows(group, 0);
    }
    QVector<int> loose;
    Q_FOREACH (int item, m_content.looseItems) {
        if (matches(item)) loose << item;
    }
    addItemRows(loose, -1, -1);

    verticalScrollBar()->setPageStep(viewport()->height());
    verticalScrollBar()->setRange(0, qMax(0, m_contentHeight - viewport()->height()));
    viewport()->update();
}

void BrushGroupView::addGroupRows(int group, int depth)
{
    if (!m_filter.isEmpty() && !groupHasMatches(group)) return;

    const BrushesPanelGroup &g = m_content.groups[group];
    Row header;
    header.type = Row::Header;
    header.group = group;
    header.depth = depth;
    header.y = m_contentHeight;
    header.height = HeaderHeight;
    m_rows << header;
    m_contentHeight += HeaderHeight;

    const bool open = !m_filter.isEmpty() || m_expanded.contains(g.key);
    if (!open) return;

    Q_FOREACH (int child, g.children) {
        addGroupRows(child, depth + 1);
    }
    QVector<int> shown;
    Q_FOREACH (int item, g.items) {
        if (matches(item)) shown << item;
    }
    addItemRows(shown, group, depth);
}

void BrushGroupView::addItemRows(const QVector<int> &items, int group, int depth)
{
    if (items.isEmpty()) return;
    const int perRow = columns(qMax(0, depth));
    const int height = m_viewMode == NameView ? (m_showTips ? NameViewHeight + 10 : NameViewHeight) : m_thumbHeight;

    m_contentHeight += ItemGap;
    for (int i = 0; i < items.size(); i += perRow) {
        Row row;
        row.type = Row::Items;
        row.group = group;
        row.depth = depth;
        row.items = items.mid(i, perRow);
        row.y = m_contentHeight;
        row.height = height;
        m_rows << row;
        m_contentHeight += height + ItemGap;
    }
    m_contentHeight += ItemGap;
}

QRect BrushGroupView::itemRect(const Row &row, int column) const
{
    const int left = ItemIndent + qMax(0, row.depth) * DepthIndent;
    const int perRow = columns(qMax(0, row.depth));
    const int width = (viewport()->width() - left - ItemGap * (perRow - 1) - ItemGap) / perRow;
    const int top = row.y - verticalScrollBar()->value();
    return QRect(left + column * (width + ItemGap), top, width, row.height);
}

BrushGroupView::Hit BrushGroupView::hitAt(const QPoint &pos) const
{
    Hit hit;
    const int y = pos.y() + verticalScrollBar()->value();
    for (int r = 0; r < m_rows.size(); r++) {
        const Row &row = m_rows[r];
        if (y < row.y || y >= row.y + row.height) continue;
        hit.row = r;
        hit.group = row.group;
        if (row.type == Row::Header) {
            hit.rect = QRect(0, row.y - verticalScrollBar()->value(), viewport()->width(), row.height);
            return hit;
        }
        for (int c = 0; c < row.items.size(); c++) {
            const QRect rect = itemRect(row, c);
            if (rect.contains(pos)) {
                hit.item = row.items[c];
                hit.rect = rect;
            }
        }
        return hit;
    }
    return hit;
}

void BrushGroupView::paintEvent(QPaintEvent *)
{
    QPainter p(viewport());
    const QPalette pal = palette();
    p.fillRect(viewport()->rect(), pal.color(QPalette::Window));
    p.setFont(font());

    const int scroll = verticalScrollBar()->value();
    const int bottom = scroll + viewport()->height();

    Q_FOREACH (const Row &row, m_rows) {
        if (row.y + row.height < scroll || row.y > bottom) continue;
        if (row.type == Row::Header) {
            paintHeader(p, row, QRect(0, row.y - scroll, viewport()->width(), row.height));
        } else {
            for (int c = 0; c < row.items.size(); c++) {
                const BrushesPanelItem &item = m_content.items[row.items[c]];
                paintItem(p, item, itemRect(row, c), item.resourceId == m_current);
            }
        }
    }

    if (m_rows.isEmpty()) {
        p.setPen(pal.color(QPalette::Disabled, QPalette::Text));
        p.drawText(viewport()->rect().adjusted(12, 12, -12, -12), Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap,
                   m_filter.isEmpty() ? i18n("No brushes") : i18n("No brushes match \"%1\"", m_filter));
    }
}

void BrushGroupView::paintHeader(QPainter &p, const Row &row, const QRect &rect)
{
    const QPalette pal = palette();
    const BrushesPanelGroup &g = m_content.groups[row.group];
    const bool open = !m_filter.isEmpty() || m_expanded.contains(g.key);

    p.fillRect(rect, row.group == m_dropGroup ? currentColor(pal) : headerColor(pal));
    p.fillRect(QRect(rect.left(), rect.bottom(), rect.width(), 1), lineColor(pal));

    const int x = 8 + row.depth * DepthIndent;
    const QPointF c(x + 4, rect.center().y() + 0.5);

    // disclosure chevron
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(pal.color(QPalette::WindowText).darker(115), 1.1));
    if (open) {
        p.drawPolyline(QPolygonF({c + QPointF(-3.5, -1.8), c + QPointF(0, 1.8), c + QPointF(3.5, -1.8)}));
    } else {
        p.drawPolyline(QPolygonF({c + QPointF(-1.8, -3.5), c + QPointF(1.8, 0), c + QPointF(-1.8, 3.5)}));
    }
    p.restore();

    BrushPanelIcons::paint(&p, BrushPanelIcons::Folder, QRectF(x + 14, rect.center().y() - 7, 15, 15),
                           pal.color(QPalette::WindowText).darker(108));

    p.setPen(pal.color(QPalette::WindowText));
    const QRect textRect(x + 36, rect.top(), rect.width() - x - 40, rect.height());
    p.drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft,
               p.fontMetrics().elidedText(g.name, Qt::ElideRight, textRect.width()));
}

void BrushGroupView::paintItem(QPainter &p, const BrushesPanelItem &item, const QRect &rect, bool current)
{
    const QPalette pal = palette();
    p.fillRect(rect, current ? currentColor(pal) : itemColor(pal));
    if (current) {
        p.save();
        p.setPen(QPen(pal.color(QPalette::Highlight), 1));
        p.drawRect(rect.adjusted(0, 0, -1, -1));
        p.restore();
    }

    const qreal dpr = devicePixelRatioF();
    auto drawThumb = [&](const ThumbnailProvider &provider, const QRect &r) {
        if (!provider || r.height() <= 4 || r.width() <= 4) return;
        QImage thumb = provider(item, QSize(qRound(r.width() * dpr), qRound(r.height() * dpr)));
        if (!thumb.isNull()) {
            thumb.setDevicePixelRatio(dpr);
            p.drawImage(r.topLeft(), thumb);
        }
    };
    if (m_viewMode == StrokeView) {
        const int nameHeight = m_showNames ? NameHeight : 0;
        QRect thumbRect(rect.left() + 3, rect.top() + 2, rect.width() - 6, rect.height() - nameHeight - 3);
        if (m_showTips) {
            // the tip as a square, then the stroke beside it when both show
            const int side = qMin(thumbRect.height(), thumbRect.width());
            const QRect tipRect(thumbRect.left(), thumbRect.top(), m_showStrokes ? side : thumbRect.width(), side);
            drawThumb(m_tipProvider, tipRect);
            thumbRect.setLeft(m_showStrokes ? tipRect.right() + 4 : thumbRect.right());
        }
        if (m_showStrokes) {
            drawThumb(m_provider, thumbRect);
        }
        if (m_showInfo && m_infoProvider) {
            QFont small = p.font();
            small.setPointSizeF(small.pointSizeF() * 0.85);
            p.save();
            p.setFont(small);
            p.setPen(pal.color(QPalette::WindowText).darker(115));
            p.drawText(QRect(rect.left() + 4, rect.top() + 2, rect.width() - 20, 12), Qt::AlignLeft | Qt::AlignTop,
                       m_infoProvider(item));
            p.restore();
        }
        if (m_showNames) {
            p.setPen(pal.color(QPalette::WindowText));
            const QRect nameRect(rect.left() + 7, rect.bottom() - NameHeight - 1, rect.width() - 12, NameHeight);
            p.drawText(nameRect, Qt::AlignLeft | Qt::AlignVCenter,
                       p.fontMetrics().elidedText(item.name, Qt::ElideRight, nameRect.width()));
        }
        BrushPanelIcons::paint(&p, item.tool, QRectF(rect.right() - 12, rect.top() + 2, 10, 10),
                               pal.color(QPalette::WindowText).lighter(110));
    } else {
        int left = rect.left() + 7;
        if (m_showTips) {
            const int side = rect.height() - 4;
            drawThumb(m_tipProvider, QRect(rect.left() + 4, rect.top() + 2, side, side));
            left = rect.left() + side + 10;
        }
        QString name = item.name;
        if (m_showInfo && m_infoProvider) {
            name += QStringLiteral("  ") + m_infoProvider(item);
        }
        p.setPen(pal.color(QPalette::WindowText));
        const QRect nameRect(left, rect.top(), rect.right() - 19 - left, rect.height());
        p.drawText(nameRect, Qt::AlignLeft | Qt::AlignVCenter,
                   p.fontMetrics().elidedText(name, Qt::ElideRight, nameRect.width()));
        BrushPanelIcons::paint(&p, item.tool, QRectF(rect.right() - 15, rect.center().y() - 5, 10, 10),
                               pal.color(QPalette::WindowText).lighter(110));
    }
}

void BrushGroupView::resizeEvent(QResizeEvent *event)
{
    QAbstractScrollArea::resizeEvent(event);
    relayout();
}

void BrushGroupView::scrollContentsBy(int, int)
{
    viewport()->update();
}

void BrushGroupView::mousePressEvent(QMouseEvent *event)
{
    const Hit hit = hitAt(event->pos());
    m_pressPos = event->pos();
    m_pressItem = hit.item;
    m_pressGroup = hit.group;

    if (event->button() != Qt::LeftButton) return;

    if (hit.row >= 0 && m_rows[hit.row].type == Row::Header) {
        const QString key = m_content.groups[hit.group].key;
        if (m_expanded.contains(key)) {
            m_expanded.remove(key);
        } else {
            m_expanded.insert(key);
        }
        m_currentGroup = hit.group;
        relayout();
        Q_EMIT expandedGroupsChanged();
        return;
    }
    if (hit.item >= 0) {
        hideHoverPreview();
        if (event->modifiers() & Qt::AltModifier) {
            // Alt-click deletes the brush, as in the classic panel
            m_pressItem = -1;
            Q_EMIT brushDeleteRequested(m_content.items[hit.item].resourceId);
            return;
        }
        m_currentGroup = hit.group;
        Q_EMIT brushActivated(m_content.items[hit.item].resourceId);
    }
}

void BrushGroupView::mouseMoveEvent(QMouseEvent *event)
{
    if (!(event->buttons() & Qt::LeftButton)) {
        const Hit hit = hitAt(event->pos());
        if (hit.item != m_hoverItem) {
            hideHoverPreview();
            m_hoverItem = hit.item;
            if (m_hoverItem >= 0) m_hoverTimer->start();
        }
        m_hoverPos = event->pos();
        return;
    }
    if (m_pressItem < 0) return;
    if ((event->pos() - m_pressPos).manhattanLength() < QApplication::startDragDistance()) return;

    QMimeData *mime = new QMimeData();
    mime->setData(BrushMime, QByteArray::number(m_content.items[m_pressItem].resourceId) + ' ' +
                                 QByteArray::number(m_pressGroup));
    QDrag *drag = new QDrag(this);
    drag->setMimeData(mime);
    m_pressItem = -1;
    drag->exec(Qt::MoveAction);
}

void BrushGroupView::mouseDoubleClickEvent(QMouseEvent *event)
{
    const Hit hit = hitAt(event->pos());
    if (hit.item >= 0) {
        Q_EMIT brushRenameRequested(m_content.items[hit.item].resourceId);
    } else if (hit.row >= 0 && m_rows[hit.row].type == Row::Header) {
        // the press already folded the group; double-click unfolds it back and renames
        mousePressEvent(event);
        if (m_content.groups[hit.group].editable) {
            Q_EMIT groupRenameRequested(hit.group);
        }
    }
}

void BrushGroupView::contextMenuEvent(QContextMenuEvent *event)
{
    const Hit hit = hitAt(event->pos());
    if (hit.item >= 0) {
        m_currentGroup = hit.group;
    } else if (hit.group >= 0) {
        m_currentGroup = hit.group;
    }
    Q_EMIT contextMenuRequested(hit.group, hit.item >= 0 ? m_content.items[hit.item].resourceId : -1,
                                event->globalPos());
}

void BrushGroupView::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasFormat(BrushMime)) {
        event->acceptProposedAction();
    }
}

void BrushGroupView::dragMoveEvent(QDragMoveEvent *event)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    const QPoint pos = event->position().toPoint();
#else
    const QPoint pos = event->pos();
#endif
    const Hit hit = hitAt(pos);
    const int group = hit.group >= 0 && m_content.groups[hit.group].editable ? hit.group : -1;
    if (group != m_dropGroup) {
        m_dropGroup = group;
        viewport()->update();
    }
    if (group >= 0) {
        event->acceptProposedAction();
    } else {
        event->ignore();
    }
}

void BrushGroupView::dropEvent(QDropEvent *event)
{
    const int target = m_dropGroup;
    m_dropGroup = -1;
    viewport()->update();
    if (target < 0) return;

    const QList<QByteArray> parts = event->mimeData()->data(BrushMime).split(' ');
    if (parts.size() != 2) return;
    event->acceptProposedAction();
    Q_EMIT brushDropped(parts[0].toInt(), parts[1].toInt(), target);
}

// ---- BrushRecentStrip ---------------------------------------------------------------

BrushRecentStrip::BrushRecentStrip(QWidget *parent)
    : QWidget(parent)
{
    setFont(panelFont(font()));
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void BrushRecentStrip::setEntries(const QVector<Entry> &entries)
{
    m_entries = entries;
    update();
}

void BrushRecentStrip::setTipProvider(const TipProvider &provider)
{
    m_provider = provider;
    update();
}

QSize BrushRecentStrip::sizeHint() const
{
    return QSize(7 * (RecentTile + 1) + 6, RecentTile + 2);
}

QSize BrushRecentStrip::minimumSizeHint() const
{
    return QSize(RecentTile + 6, RecentTile + 2);
}

QRect BrushRecentStrip::tileRect(int index) const
{
    return QRect(3 + index * (RecentTile + 1), 1, RecentTile, RecentTile);
}

void BrushRecentStrip::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const QPalette pal = palette();
    const qreal dpr = devicePixelRatioF();
    for (int i = 0; i < m_entries.size(); i++) {
        const QRect rect = tileRect(i);
        if (rect.right() > width()) break;
        p.fillRect(rect, itemColor(pal));
        p.setPen(lineColor(pal));
        p.drawRect(rect.adjusted(0, 0, -1, -1));

        const QRect tipRect(rect.left() + 5, rect.top() + 2, rect.width() - 10, rect.height() - 13);
        if (m_provider) {
            QImage tip = m_provider(m_entries[i].item, QSize(qRound(tipRect.width() * dpr), qRound(tipRect.height() * dpr)));
            if (!tip.isNull()) {
                tip.setDevicePixelRatio(dpr);
                p.drawImage(tipRect.topLeft(), tip);
            }
        }
        p.setPen(pal.color(QPalette::WindowText));
        p.drawText(QRect(rect.left(), rect.bottom() - 11, rect.width(), 11), Qt::AlignHCenter | Qt::AlignVCenter,
                   QString::number(m_entries[i].size));
    }
}

void BrushRecentStrip::mousePressEvent(QMouseEvent *event)
{
    for (int i = 0; i < m_entries.size(); i++) {
        if (tileRect(i).contains(event->pos())) {
            Q_EMIT brushActivated(m_entries[i].item.resourceId);
            return;
        }
    }
}

// ---- BrushesPanel -------------------------------------------------------------------

BrushesPanel::BrushesPanel(QWidget *parent)
    : QWidget(parent)
{
    setFont(panelFont(font()));
    const QColor iconColor = palette().color(QPalette::WindowText);

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    // Size, and the button that opens Brush Settings
    QHBoxLayout *top = new QHBoxLayout();
    top->setContentsMargins(8, 8, 8, 4);
    m_size = new BrushSettingsSlider(i18n("Size:"), 1, 5000, i18n(" px"), this);
    m_size->setExponential(true);
    m_size->setMaximumWidth(185);
    top->addWidget(m_size, 1);
    top->addStretch(0);
    m_settingsButton = new QToolButton(this);
    m_settingsButton->setIcon(BrushPanelIcons::icon(BrushPanelIcons::ToggleSettings, iconColor, 15));
    m_settingsButton->setIconSize(QSize(15, 15));
    m_settingsButton->setFixedSize(23, 23);
    m_settingsButton->setToolTip(i18n("Toggle the Brush Settings panel"));
    top->addSpacing(12);
    top->addWidget(m_settingsButton, 0, Qt::AlignVCenter);
    layout->addLayout(top);

    // search
    m_searchRow = new QWidget(this);
    QHBoxLayout *search = new QHBoxLayout(m_searchRow);
    search->setContentsMargins(8, 2, 8, 5);
    search->setSpacing(5);
    QLabel *magnifier = new QLabel(m_searchRow);
    magnifier->setPixmap(BrushPanelIcons::icon(BrushPanelIcons::Search, iconColor, 12).pixmap(12, 12));
    m_search = new QLineEdit(m_searchRow);
    m_search->setPlaceholderText(i18n("Search Brushes"));
    m_search->setClearButtonEnabled(true);
    m_search->setFixedHeight(17);
    m_search->setMaximumWidth(203);
    search->addWidget(magnifier);
    search->addWidget(m_search, 1);
    search->addStretch(0);
    layout->addWidget(m_searchRow);

    m_recent = new BrushRecentStrip(this);
    layout->addWidget(m_recent);
    layout->addSpacing(5);

    QFrame *line = new QFrame(this);
    line->setFrameShape(QFrame::HLine);
    line->setFixedHeight(1);
    line->setStyleSheet(QString("background: %1; border: none;").arg(lineColor(palette()).name()));
    layout->addWidget(line);

    m_view = new BrushGroupView(this);
    layout->addWidget(m_view, 1);

    // bottom bar: thumbnail size, New Group, New Brush, Delete
    QHBoxLayout *bar = new QHBoxLayout();
    bar->setContentsMargins(8, 3, 6, 3);
    bar->setSpacing(4);
    m_thumbSlider = new QSlider(Qt::Horizontal, this);
    m_thumbSlider->setRange(30, 90);
    m_thumbSlider->setValue(45);
    m_thumbSlider->setMaximumWidth(280);
    m_thumbSlider->setToolTip(i18n("Thumbnail size"));
    bar->addWidget(m_thumbSlider, 1);
    bar->addStretch(0);
    QToolButton *newGroup = barButton(BrushPanelIcons::NewGroup, i18n("Create a new group"), this);
    QToolButton *newBrush = barButton(BrushPanelIcons::NewItem, i18n("Create a new brush"), this);
    QToolButton *remove = barButton(BrushPanelIcons::Delete, i18n("Delete brush"), this);
    bar->addSpacing(10);
    bar->addWidget(newGroup);
    bar->addWidget(newBrush);
    bar->addWidget(remove);
    layout->addLayout(bar);

    connect(newGroup, &QToolButton::clicked, this, &BrushesPanel::newGroupRequested);
    connect(newBrush, &QToolButton::clicked, this, &BrushesPanel::newBrushRequested);
    connect(remove, &QToolButton::clicked, this, &BrushesPanel::deleteRequested);
    connect(m_search, &QLineEdit::textChanged, m_view, &BrushGroupView::setFilter);
    connect(m_thumbSlider, &QSlider::valueChanged, m_view, &BrushGroupView::setThumbnailHeight);
}

void BrushesPanel::setSearchVisible(bool visible)
{
    m_searchRow->setVisible(visible);
    if (!visible) m_search->clear();
}

void BrushesPanel::setRecentVisible(bool visible)
{
    m_recent->setVisible(visible);
}

// ---- BrushPresetPicker ------------------------------------------------------------------

BrushPresetPicker::BrushPresetPicker(QWidget *parent)
    : QWidget(parent)
{
    setFont(panelFont(font()));
    const QColor iconColor = palette().color(QPalette::WindowText);

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    // the tip, Size and Hardness, and the gear and New Brush at the right
    QHBoxLayout *top = new QHBoxLayout();
    top->setContentsMargins(8, 8, 6, 4);
    top->setSpacing(10);
    m_angle = new BrushTipAngleWidget(this);
    m_angle->setFixedSize(70, 70);
    m_angle->setToolTip(i18n("Drag the arrow to turn the tip, drag the dots to flatten it"));
    top->addWidget(m_angle, 0, Qt::AlignTop);

    QVBoxLayout *fields = new QVBoxLayout();
    fields->setSpacing(6);
    m_size = new BrushSettingsSlider(i18n("Size:"), 1, 5000, i18n(" px"), this);
    m_size->setExponential(true);
    m_hardness = new BrushSettingsSlider(i18n("Hardness:"), 0, 100, i18n("%"), this);
    fields->addWidget(m_size);
    fields->addWidget(m_hardness);
    QWidget *fieldBox = new QWidget(this);
    fieldBox->setLayout(fields);
    fields->setContentsMargins(0, 0, 0, 0);
    fieldBox->setFixedWidth(170);
    top->addWidget(fieldBox, 0, Qt::AlignTop);
    top->addStretch(1);

    QVBoxLayout *buttons = new QVBoxLayout();
    buttons->setSpacing(12);
    m_menuButton = barButton(BrushPanelIcons::Gear, i18n("Brush picker menu"), this);
    m_menuButton->setPopupMode(QToolButton::InstantPopup);
    m_menuButton->setStyleSheet("QToolButton::menu-indicator { image: none; }");
    QToolButton *newBrush = barButton(BrushPanelIcons::NewItem, i18n("Create a new preset from this brush"), this);
    buttons->addWidget(m_menuButton);
    buttons->addWidget(newBrush);
    buttons->addStretch(1);
    top->addLayout(buttons);
    layout->addLayout(top);

    // search
    m_searchRow = new QWidget(this);
    QHBoxLayout *search = new QHBoxLayout(m_searchRow);
    search->setContentsMargins(8, 2, 8, 5);
    search->setSpacing(5);
    QLabel *magnifier = new QLabel(m_searchRow);
    magnifier->setPixmap(BrushPanelIcons::icon(BrushPanelIcons::Search, iconColor, 12).pixmap(12, 12));
    m_search = new QLineEdit(m_searchRow);
    m_search->setPlaceholderText(i18n("Search Brushes"));
    m_search->setClearButtonEnabled(true);
    m_search->setFixedHeight(17);
    m_search->setMaximumWidth(203);
    search->addWidget(magnifier);
    search->addWidget(m_search, 1);
    search->addStretch(0);
    layout->addWidget(m_searchRow);

    m_recent = new BrushRecentStrip(this);
    layout->addWidget(m_recent);
    layout->addSpacing(5);

    QFrame *line = new QFrame(this);
    line->setFrameShape(QFrame::HLine);
    line->setFixedHeight(1);
    line->setStyleSheet(QString("background: %1; border: none;").arg(lineColor(palette()).name()));
    layout->addWidget(line);

    m_view = new BrushGroupView(this);
    layout->addWidget(m_view, 1);

    // bottom: thumbnail size, and the corner to resize the picker
    QHBoxLayout *bar = new QHBoxLayout();
    bar->setContentsMargins(10, 3, 0, 0);
    bar->setSpacing(4);
    m_thumbSlider = new QSlider(Qt::Horizontal, this);
    m_thumbSlider->setRange(30, 90);
    m_thumbSlider->setValue(45);
    m_thumbSlider->setToolTip(i18n("Thumbnail size"));
    bar->addWidget(m_thumbSlider, 1);
    bar->addSpacing(6);
    bar->addWidget(new QSizeGrip(this), 0, Qt::AlignBottom | Qt::AlignRight);
    layout->addLayout(bar);

    connect(newBrush, &QToolButton::clicked, this, &BrushPresetPicker::newBrushRequested);
    connect(m_search, &QLineEdit::textChanged, m_view, &BrushGroupView::setFilter);
    connect(m_thumbSlider, &QSlider::valueChanged, m_view, &BrushGroupView::setThumbnailHeight);
    // in the picker a double-click picks the brush and closes, as in Photoshop
    connect(m_view, &BrushGroupView::brushRenameRequested, this, &BrushPresetPicker::closeRequested);
}

QSize BrushPresetPicker::sizeHint() const
{
    return m_preferredSize;
}

void BrushPresetPicker::setSearchVisible(bool visible)
{
    m_searchRow->setVisible(visible);
    if (!visible) m_search->clear();
}

void BrushPresetPicker::setRecentVisible(bool visible)
{
    m_recent->setVisible(visible);
}

void BrushPresetPicker::setTipControlsEnabled(bool hardness, bool angle)
{
    m_hardness->setEnabled(hardness);
    m_angle->setEnabled(angle);
}

void BrushPresetPicker::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        Q_EMIT closeRequested();
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}
