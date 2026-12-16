/*
 *  SPDX-FileCopyrightText: 2010 Matus Talcik <matus.talcik@gmail.com>
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: LGPL-2.0-or-later
 */

#include "HistoryDock.h"
#include "HistoryModel.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QHash>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSvgRenderer>
#include <QTimer>
#include <QVBoxLayout>

#include <KConfigGroup>
#include <KSharedConfig>
#include <klocalizedstring.h>
#include <kundo2stack.h>
#include <KoDocumentInfo.h>

#include <KisDocument.h>
#include <KisMainWindow.h>
#include <KisPart.h>
#include <KisView.h>
#include <KisViewManager.h>
#include <kis_action.h>
#include <kis_action_manager.h>
#include <kis_canvas2.h>
#include <kis_icon_utils.h>
#include <commands/kis_node_property_list_command.h>

namespace
{
// Sizes in logical pixels (see the UI spec, History panel).
constexpr int SNAPSHOT_ROW_H = 40;
constexpr int STATE_ROW_H = 26;
constexpr int SEPARATOR_H = 5;
constexpr int SOURCE_COL_W = 28;   // the History Brush source column
constexpr int SOURCE_BOX = 12;     // same embossed box as the Layers hidden-eye slot
constexpr int SOURCE_ICON = 22;
constexpr int MARKER_X = 23;       // the current-state marker
constexpr int THUMB_X = 36;
constexpr int THUMB_W = 44;
constexpr int THUMB_H = 30;
constexpr int SNAPSHOT_TEXT_X = 89;
constexpr int STATE_ICON_X = 38;
constexpr int STATE_ICON = 19;
constexpr int STATE_TEXT_X = 66;
constexpr int BAR_ICON = 20;

const char *CONFIG_GROUP = "ImageStudioHistory";

// Our own icons, drawn in the classic editor's spirit. COLOR is replaced.
const char *SVG_SOURCE =
    "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 18 18'>"
    "<path d='M15.6 1.6c.5.5-4.3 6.4-5.6 7.6l-1.5-1.5c1.2-1.4 6.6-6.6 7.1-6.1z' fill='COLOR'/>"
    "<path d='M7.7 8.4l1.6 1.6c-.3 2.6-2.3 4.3-6.1 4.4 1.4-1.2 1-2.6 1.9-4.1.6-1 1.5-1.7 2.6-1.9z' fill='COLOR'/>"
    "<path d='M9.4 3.9C8.2 2.9 6.4 2.7 4.9 3.7' fill='none' stroke='COLOR' stroke-width='1.4' stroke-linecap='round'/>"
    "<path d='M1.2 6.6L3.2 2.2 6.4 5.4z' fill='COLOR'/>"
    "<circle cx='13.2' cy='9' r='.9' fill='COLOR'/><circle cx='12.6' cy='11.6' r='.9' fill='COLOR'/>"
    "<circle cx='11.4' cy='14' r='.9' fill='COLOR'/></svg>";

QString stateIconSvg(int kind)
{
    static const QHash<int, QString> icons = {
        {HistoryModel::IconDocument, QStringLiteral(
            "<path d='M3 1.5h7l3 3v10H3z' fill='none' stroke='COLOR' stroke-width='1.2'/>"
            "<path d='M5.5 7h5M5.5 9.5h5M5.5 12h3' stroke='COLOR' stroke-width='1.1'/>")},
        {HistoryModel::IconLayer, QStringLiteral(
            "<path d='M8 2l6 3.2-6 3.2-6-3.2z' fill='none' stroke='COLOR' stroke-width='1.2'/>"
            "<path d='M2.4 8.6L8 11.6l5.6-3' fill='none' stroke='COLOR' stroke-width='1.2'/>"
            "<path d='M12.5 10.5v4.5M10.2 12.8h4.6' stroke='COLOR' stroke-width='1.3'/>")},
        {HistoryModel::IconBrush, QStringLiteral(
            "<path d='M13.8 1.6c.6.6-4.6 7.2-6 8.4l-1.8-1.8c1.2-1.4 7.2-7.2 7.8-6.6z' fill='COLOR'/>"
            "<path d='M5.2 9.2l1.7 1.7c-.2 2.4-2 3.6-5.2 3.4 1.3-1.1.8-2.2 1.6-3.6.5-.9 1.1-1.4 1.9-1.5z' fill='COLOR'/>")},
        {HistoryModel::IconTransform, QStringLiteral(
            "<rect x='3' y='3' width='10' height='10' fill='none' stroke='COLOR' stroke-width='1.1'/>"
            "<g fill='none' stroke='COLOR' stroke-width='1'><rect x='1.5' y='1.5' width='3' height='3'/>"
            "<rect x='11.5' y='1.5' width='3' height='3'/><rect x='1.5' y='11.5' width='3' height='3'/>"
            "<rect x='11.5' y='11.5' width='3' height='3'/></g>")},
        {HistoryModel::IconMove, QStringLiteral(
            "<path d='M8 1v14M1 8h14' stroke='COLOR' stroke-width='1.3'/>"
            "<path d='M8 .5l2.2 2.6H5.8zM8 15.5l2.2-2.6H5.8zM.5 8l2.6-2.2v4.4zM15.5 8l-2.6-2.2v4.4z' fill='COLOR'/>")},
        {HistoryModel::IconEffects, QStringLiteral(
            "<path d='M7.2 3.2c-.9-.6-2.2-.3-2.6 1L2.8 13.4c-.3 1.2-1.1 1.4-1.8 1' fill='none' stroke='COLOR' stroke-width='1.2'/>"
            "<path d='M3 7h4' stroke='COLOR' stroke-width='1.1'/>"
            "<path d='M8.5 7l5 6M13.5 7l-5 6' stroke='COLOR' stroke-width='1.2'/>")},
        {HistoryModel::IconMarquee, QStringLiteral(
            "<rect x='2' y='3' width='12' height='10' fill='none' stroke='COLOR' stroke-width='1.2' stroke-dasharray='2 1.6'/>")},
        {HistoryModel::IconLasso, QStringLiteral(
            "<path d='M4.5 11.5C1.5 10 1.6 5.6 5.4 3.8 9.6 1.8 15 3.4 14.4 7.2c-.5 3-5.4 4.4-8.6 3.6' fill='none' stroke='COLOR' stroke-width='1.2'/>"
            "<path d='M4.5 11.5c-.6 1.6.2 2.8 1.6 3' fill='none' stroke='COLOR' stroke-width='1.2'/>")},
        {HistoryModel::IconWand, QStringLiteral(
            "<path d='M2 14.5l8-8' stroke='COLOR' stroke-width='1.6'/>"
            "<path d='M11.5 1v3M11.5 6.5v3M8 5h3M13 5h3M9.2 2.7l1.2 1.2M12.7 6.2l1.2 1.2M13.9 2.7l-1.2 1.2' stroke='COLOR' stroke-width='1'/>")},
        {HistoryModel::IconFill, QStringLiteral(
            "<path d='M7 2.5l6 6-5 5-6-6z' fill='none' stroke='COLOR' stroke-width='1.2'/>"
            "<path d='M2.4 7.6h10.4l-4.8 5z' fill='COLOR'/><path d='M14 10.5c.9 1.4 1.2 2.2 1.2 2.8a1.2 1.2 0 0 1-2.4 0c0-.6.3-1.4 1.2-2.8z' fill='COLOR'/>")},
        {HistoryModel::IconGradient, QStringLiteral(
            "<defs><linearGradient id='g'><stop offset='0' stop-color='COLOR'/><stop offset='1' stop-color='COLOR' stop-opacity='0'/></linearGradient></defs>"
            "<rect x='1.5' y='3.5' width='13' height='9' fill='url(#g)' stroke='COLOR' stroke-width='1'/>")},
        {HistoryModel::IconType, QStringLiteral(
            "<path d='M2.5 2.5h11v2.5M2.5 2.5V5M8 2.5v11M5.8 13.5h4.4' fill='none' stroke='COLOR' stroke-width='1.4'/>")},
        {HistoryModel::IconShape, QStringLiteral(
            "<rect x='2' y='3' width='12' height='10' rx='1' fill='COLOR'/>")},
        {HistoryModel::IconPen, QStringLiteral(
            "<path d='M8 1.5l4.5 7-3 6h-3l-3-6z' fill='none' stroke='COLOR' stroke-width='1.2' stroke-linejoin='round'/>"
            "<path d='M8 1.5v6.2' stroke='COLOR' stroke-width='1'/><circle cx='8' cy='8.6' r='1.1' fill='COLOR'/>")},
        {HistoryModel::IconCrop, QStringLiteral(
            "<path d='M4 1v11h11M1 4h11v11' fill='none' stroke='COLOR' stroke-width='1.4'/>")},
        {HistoryModel::IconEraser, QStringLiteral(
            "<path d='M9.6 2.2l4.2 4.2-6.9 6.9H3.7L1.9 11.5z' fill='none' stroke='COLOR' stroke-width='1.2' stroke-linejoin='round'/>"
            "<path d='M5.6 6.2l4.2 4.2' stroke='COLOR' stroke-width='1.2'/><path d='M9.6 2.2l4.2 4.2-3.9 4-4.3-4.2z' fill='COLOR'/>")},
        {HistoryModel::IconStamp, QStringLiteral(
            "<path d='M6.2 2.2h3.6l-.8 5h-2z' fill='COLOR'/><path d='M2.5 8.5h11v3h-11z' fill='none' stroke='COLOR' stroke-width='1.2'/>"
            "<path d='M3 13.8h10' stroke='COLOR' stroke-width='1.4'/>")},
    };
    return QStringLiteral("<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 16 16'>")
        + icons.value(kind, icons.value(HistoryModel::IconDocument)) + QStringLiteral("</svg>");
}

const char *SVG_NEW_DOCUMENT =
    "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 20 20'>"
    "<path d='M4 2.5h8l4 4v11H4z' fill='none' stroke='COLOR' stroke-width='1.4'/>"
    "<path d='M12 2.5v4h4' fill='none' stroke='COLOR' stroke-width='1.2'/>"
    "<rect x='6.5' y='9' width='7' height='5.5' fill='COLOR'/></svg>";
const char *SVG_SNAPSHOT =
    "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 20 20'>"
    "<path d='M2.5 6.5h3.2l1.5-2.2h5.6l1.5 2.2h3.2v9.5h-15z' fill='none' stroke='COLOR' stroke-width='1.4' stroke-linejoin='round'/>"
    "<circle cx='10' cy='11' r='3' fill='none' stroke='COLOR' stroke-width='1.4'/></svg>";

KConfigGroup historyConfig()
{
    return KSharedConfig::openConfig()->group(CONFIG_GROUP);
}

int rowFromMime(const QMimeData *mime)
{
    if (!mime || !mime->hasFormat(HistoryView::mimeType())) return -1;
    bool ok = false;
    const int row = mime->data(HistoryView::mimeType()).toInt(&ok);
    return ok ? row : -1;
}
}

// ---------------------------------------------------------------- view

HistoryView::HistoryView(QWidget *parent)
    : QListView(parent)
{
    setSelectionMode(QAbstractItemView::NoSelection);
    setEditTriggers(QAbstractItemView::NoEditTriggers);
    setFrameShape(QFrame::NoFrame);
    setUniformItemSizes(false);
    setMouseTracking(true);
    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
}

const char *HistoryView::mimeType()
{
    return "application/x-imagestudio-history-row";
}

void HistoryView::mousePressEvent(QMouseEvent *event)
{
    const QModelIndex index = indexAt(event->pos());
    m_pressRow = -1;
    if (!index.isValid() || event->button() != Qt::LeftButton) {
        QListView::mousePressEvent(event);
        return;
    }
    m_pressPos = event->pos();
    m_pressRow = index.row();
    if (event->pos().x() < SOURCE_COL_W) {
        Q_EMIT sourceClicked(index.row());
        m_pressRow = -1;
    } else {
        Q_EMIT rowClicked(index.row());
    }
    event->accept();
}

void HistoryView::mouseMoveEvent(QMouseEvent *event)
{
    if (m_pressRow >= 0 && (event->buttons() & Qt::LeftButton)
        && (event->pos() - m_pressPos).manhattanLength() >= QApplication::startDragDistance()) {
        QMimeData *mime = new QMimeData;
        mime->setData(mimeType(), QByteArray::number(m_pressRow));
        QDrag *drag = new QDrag(this);
        drag->setMimeData(mime);
        m_pressRow = -1;
        drag->exec(Qt::CopyAction);
        return;
    }
    QListView::mouseMoveEvent(event);
}

void HistoryView::mouseReleaseEvent(QMouseEvent *event)
{
    m_pressRow = -1;
    event->accept();
}

void HistoryView::mouseDoubleClickEvent(QMouseEvent *event)
{
    const QModelIndex index = indexAt(event->pos());
    if (index.isValid() && event->pos().x() >= SOURCE_COL_W
        && index.data(HistoryModel::IsSnapshotRole).toBool()) {
        Q_EMIT renameRequested(index.row());
        edit(index);
    }
    event->accept();
}

// ---------------------------------------------------------------- delegate

HistoryDelegate::HistoryDelegate(QObject *parent)
    : QStyledItemDelegate(parent)
{
}

QPixmap HistoryDelegate::icon(const QString &svg, const QColor &color, int size, qreal dpr)
{
    static QHash<QString, QPixmap> cache;
    const QString key = QStringLiteral("%1|%2|%3|%4").arg(qHash(svg)).arg(color.name(QColor::HexArgb)).arg(size).arg(dpr);
    auto it = cache.constFind(key);
    if (it != cache.constEnd()) return *it;

    QString data = svg;
    data.replace(QStringLiteral("COLOR"), color.name(QColor::HexRgb));
    QSvgRenderer renderer(data.toUtf8());
    QPixmap pm(QSize(size, size) * dpr);
    pm.fill(Qt::transparent);
    {
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        renderer.render(&p, QRectF(QPointF(0, 0), QSizeF(pm.size())));
    }
    pm.setDevicePixelRatio(dpr);
    cache.insert(key, pm);
    return pm;
}

QSize HistoryDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    Q_UNUSED(option);
    if (index.data(HistoryModel::IsSnapshotRole).toBool()) {
        return QSize(100, SNAPSHOT_ROW_H);
    }
    return QSize(100, STATE_ROW_H + (index.data(HistoryModel::SeparatorAboveRole).toBool() ? SEPARATOR_H : 0));
}

void HistoryDelegate::paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    const QPalette &pal = option.palette;
    const QColor window = pal.color(QPalette::Window);
    const bool snapshot = index.data(HistoryModel::IsSnapshotRole).toBool();
    const bool current = index.data(HistoryModel::IsCurrentRole).toBool();
    const bool dimmed = index.data(HistoryModel::IsDimmedRole).toBool();
    const bool source = index.data(HistoryModel::IsSourceRole).toBool();
    const qreal dpr = p->device() ? p->device()->devicePixelRatioF() : 1.0;

    p->save();
    QRect r = option.rect;

    if (index.data(HistoryModel::SeparatorAboveRole).toBool()) {
        // the band between the snapshots and the states
        const QRect band(r.left(), r.top(), r.width(), SEPARATOR_H);
        p->fillRect(band, window.darker(125));
        p->setPen(window.darker(150));
        p->drawLine(band.topLeft(), band.topRight());
        p->setPen(window.lighter(112));
        p->drawLine(band.bottomLeft(), band.bottomRight());
        r.setTop(r.top() + SEPARATOR_H);
    }

    if (current) {
        p->fillRect(r, pal.color(QPalette::Highlight));
    } else if (option.state & QStyle::State_MouseOver) {
        p->fillRect(r, window.lighter(108));
    }
    // row divider
    p->setPen(window.darker(112));
    p->drawLine(r.bottomLeft(), r.bottomRight());

    // History Brush source column
    const QPoint c(r.left() + SOURCE_COL_W / 2, r.center().y());
    if (source) {
        const QPixmap pm = icon(QString::fromLatin1(SVG_SOURCE), pal.color(QPalette::WindowText), SOURCE_ICON, dpr);
        p->drawPixmap(c.x() - SOURCE_ICON / 2, c.y() - SOURCE_ICON / 2, pm);
    } else {
        const QRect box(c.x() - SOURCE_BOX / 2, c.y() - SOURCE_BOX / 2, SOURCE_BOX - 1, SOURCE_BOX - 1);
        p->setRenderHint(QPainter::Antialiasing, false);
        p->setPen(QPen(QColor(0, 0, 0, 30), 0));
        p->drawLine(box.topLeft(), box.topRight());
        p->drawLine(box.topLeft(), box.bottomLeft());
        p->setPen(QPen(QColor(255, 255, 255, 44), 0));
        p->drawLine(box.bottomLeft() + QPoint(1, 0), box.bottomRight());
        p->drawLine(box.topRight() + QPoint(0, 1), box.bottomRight());
    }

    // the white marker on the current state or snapshot
    if (current) {
        p->setRenderHint(QPainter::Antialiasing, true);
        QPainterPath tri;
        const int y = r.center().y();
        tri.moveTo(r.left() + MARKER_X, y - 6);
        tri.lineTo(r.left() + MARKER_X + 7, y);
        tri.lineTo(r.left() + MARKER_X, y + 6);
        tri.closeSubpath();
        p->fillPath(tri, pal.color(QPalette::HighlightedText));
    }

    QColor text = current ? pal.color(QPalette::HighlightedText)
        : dimmed ? pal.color(QPalette::Disabled, QPalette::WindowText)
                 : pal.color(QPalette::WindowText);

    int textX;
    if (snapshot) {
        const QRect box(r.left() + THUMB_X, r.center().y() - THUMB_H / 2, THUMB_W, THUMB_H);
        const QImage thumb = index.data(Qt::DecorationRole).value<QImage>();
        if (!thumb.isNull()) {
            QSize s = thumb.size().scaled(box.size(), Qt::KeepAspectRatio);
            const QRect target(box.center().x() - s.width() / 2 + 1, box.center().y() - s.height() / 2 + 1, s.width(), s.height());
            p->setRenderHint(QPainter::SmoothPixmapTransform, true);
            p->drawImage(target, thumb);
            p->setRenderHint(QPainter::Antialiasing, false);
            p->setPen(QColor(0, 0, 0, 120));
            p->drawRect(target.adjusted(-1, -1, 0, 0));
        }
        textX = r.left() + SNAPSHOT_TEXT_X;
    } else {
        QColor iconColor = text;
        const int kind = index.data(HistoryModel::IconKindRole).toInt();
        const QPixmap pm = icon(stateIconSvg(kind), iconColor, STATE_ICON, dpr);
        p->drawPixmap(r.left() + STATE_ICON_X, r.center().y() - STATE_ICON / 2, pm);
        textX = r.left() + STATE_TEXT_X;
    }

    p->setPen(text);
    p->setFont(option.font);
    const QRect textRect(textX, r.top(), r.right() - textX - 4, r.height());
    const QString name = option.fontMetrics.elidedText(index.data(Qt::DisplayRole).toString(), Qt::ElideRight, textRect.width());
    p->drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft, name);
    p->restore();
}

void HistoryDelegate::updateEditorGeometry(QWidget *editor, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    Q_UNUSED(index);
    const QRect r = option.rect;
    editor->setGeometry(r.left() + SNAPSHOT_TEXT_X - 4, r.center().y() - 11, qMax(60, r.width() - SNAPSHOT_TEXT_X - 4), 22);
}

void HistoryDelegate::setModelData(QWidget *editor, QAbstractItemModel *model, const QModelIndex &index) const
{
    QLineEdit *line = qobject_cast<QLineEdit *>(editor);
    HistoryModel *history = qobject_cast<HistoryModel *>(model);
    if (line && history) {
        history->renameSnapshot(index.row(), line->text());
    }
}

// ---------------------------------------------------------------- drop button

HistoryDropButton::HistoryDropButton(QWidget *parent)
    : QToolButton(parent)
{
    setAcceptDrops(true);
    setAutoRaise(true);
    setIconSize(QSize(BAR_ICON, BAR_ICON));
    setFixedSize(32, 30);
}

void HistoryDropButton::dragEnterEvent(QDragEnterEvent *event)
{
    if (rowFromMime(event->mimeData()) >= 0) {
        event->acceptProposedAction();
    }
}

void HistoryDropButton::dropEvent(QDropEvent *event)
{
    const int row = rowFromMime(event->mimeData());
    if (row >= 0) {
        event->acceptProposedAction();
        Q_EMIT rowDropped(row);
    }
}

// ---------------------------------------------------------------- dialogs

namespace
{
struct SnapshotDialogResult {
    bool accepted {false};
    QString name;
    HistoryModel::SnapshotFrom from {HistoryModel::FullDocument};
};

SnapshotDialogResult runSnapshotDialog(QWidget *parent, const QString &defaultName)
{
    QDialog dlg(parent);
    dlg.setWindowTitle(i18n("New Snapshot"));
    QLineEdit *name = new QLineEdit(defaultName, &dlg);
    name->selectAll();
    QComboBox *from = new QComboBox(&dlg);
    from->addItem(i18n("Full Document"));
    from->addItem(i18n("Merged Layers"));
    from->addItem(i18n("Current Layer"));
    QFormLayout *form = new QFormLayout;
    form->addRow(i18n("Name:"), name);
    form->addRow(i18n("From:"), from);
    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, Qt::Vertical, &dlg);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    QHBoxLayout *layout = new QHBoxLayout(&dlg);
    layout->addLayout(form, 1);
    layout->addWidget(buttons);
    name->setMinimumWidth(220);

    SnapshotDialogResult result;
    if (dlg.exec() == QDialog::Accepted) {
        result.accepted = true;
        result.name = name->text().trimmed();
        result.from = HistoryModel::SnapshotFrom(from->currentIndex());
    }
    return result;
}
}

// ---------------------------------------------------------------- dock

HistoryDock::HistoryDock()
    : QDockWidget()
    , m_model(new HistoryModel(this))
    , m_view(new HistoryView(this))
{
    setWindowTitle(i18n("History"));

    m_view->setModel(m_model);
    m_view->setItemDelegate(new HistoryDelegate(m_view));

    m_bnNewDocument = new HistoryDropButton(this);
    m_bnNewDocument->setIcon(QIcon(HistoryDelegate::icon(QString::fromLatin1(SVG_NEW_DOCUMENT), palette().color(QPalette::WindowText), BAR_ICON, devicePixelRatioF())));
    m_bnNewDocument->setToolTip(i18n("Create new document from current state"));
    m_bnSnapshot = new HistoryDropButton(this);
    m_bnSnapshot->setIcon(QIcon(HistoryDelegate::icon(QString::fromLatin1(SVG_SNAPSHOT), palette().color(QPalette::WindowText), BAR_ICON, devicePixelRatioF())));
    m_bnSnapshot->setToolTip(i18n("Create new snapshot"));
    m_bnDelete = new HistoryDropButton(this);
    m_bnDelete->setIcon(KisIconUtils::loadIcon("layer_delete"));
    m_bnDelete->setToolTip(i18n("Delete current state"));

    connect(m_bnNewDocument, &QToolButton::clicked, this, [this]() { slotNewDocument(); });
    connect(m_bnNewDocument, &HistoryDropButton::rowDropped, this, [this](int row) { slotNewDocument(row); });
    connect(m_bnSnapshot, &QToolButton::clicked, this, [this]() {
        slotNewSnapshot(QApplication::keyboardModifiers() & Qt::AltModifier);
    });
    connect(m_bnSnapshot, &HistoryDropButton::rowDropped, this, [this](int row) {
        m_model->activateRow(row);
        slotNewSnapshot(false);
    });
    connect(m_bnDelete, &QToolButton::clicked, this, [this]() { slotDelete(); });
    connect(m_bnDelete, &HistoryDropButton::rowDropped, this, [this](int row) { slotDelete(row); });

    connect(m_view, &HistoryView::rowClicked, m_model, &HistoryModel::activateRow);
    connect(m_view, &HistoryView::sourceClicked, m_model, &HistoryModel::setSourceRow);
    connect(m_model, &QAbstractItemModel::modelReset, this, &HistoryDock::slotScrollToCurrent);

    QHBoxLayout *bar = new QHBoxLayout;
    bar->setContentsMargins(6, 0, 8, 0);
    bar->setSpacing(0);
    bar->addStretch(1);
    bar->addWidget(m_bnNewDocument);
    bar->addWidget(m_bnSnapshot);
    bar->addWidget(m_bnDelete);

    QFrame *rule = new QFrame(this);
    rule->setFixedHeight(1);
    rule->setAutoFillBackground(true);
    QPalette rulePalette = rule->palette();
    rulePalette.setColor(QPalette::Window, palette().color(QPalette::Window).darker(135));
    rule->setPalette(rulePalette);

    QWidget *page = new QWidget(this);
    QVBoxLayout *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(m_view, 1);
    layout->addWidget(rule);
    layout->addLayout(bar);
    setWidget(page);

    // the panel menu; the dock's tab strip shows it from this property
    m_panelMenu = new QMenu(this);
    connect(m_panelMenu, &QMenu::aboutToShow, this, &HistoryDock::slotFillMenu);
    setProperty("imagestudioPanelMenu", QVariant::fromValue<QObject *>(m_panelMenu));

    KisNodePropertyListCommand::setVisibilityChangesUndoable(historyConfig().readEntry("VisibilityUndoable", true));
}

HistoryDock::~HistoryDock()
{
}

void HistoryDock::setCanvas(KoCanvasBase *canvas)
{
    setEnabled(canvas != nullptr);
    if (m_document) m_document->disconnect(this);

    m_canvas = dynamic_cast<KisCanvas2 *>(canvas);
    m_document = (m_canvas && m_canvas->imageView()) ? m_canvas->imageView()->document() : nullptr;
    m_model->setCanvas(m_canvas);

    if (m_document) {
        connect(m_document, &KisDocument::sigSavingFinished, this, &HistoryDock::slotSaved);
        if (historyConfig().readEntry("AutoFirstSnapshot", true)) {
            // after the view is up, so copying the image doesn't hold up opening
            QPointer<KisCanvas2> c = m_canvas;
            QTimer::singleShot(0, this, [this, c]() {
                if (c && c == m_canvas) m_model->ensureInitialSnapshot();
            });
        }
    }
}

void HistoryDock::unsetCanvas()
{
    setEnabled(false);
    if (m_document) m_document->disconnect(this);
    m_document = nullptr;
    m_canvas = nullptr;
    m_model->setCanvas(nullptr);
}

void HistoryDock::slotScrollToCurrent()
{
    const int row = m_model->currentRow();
    if (row >= 0) {
        m_view->scrollTo(m_model->index(row), QAbstractItemView::EnsureVisible);
    }
}

void HistoryDock::triggerAction(const QString &name)
{
    if (!m_canvas || !m_canvas->viewManager()) return;
    if (KisAction *action = m_canvas->viewManager()->actionManager()->actionByName(name)) {
        action->trigger();
    }
}

void HistoryDock::slotNewDocument(int row)
{
    if (!m_canvas) return;
    if (row < 0) row = m_model->currentRow();
    if (row < 0) return;

    const QString name = m_model->rowName(row);
    KisDocument *doc = m_model->createDocumentFromRow(row);
    if (!doc) return;
    doc->documentInfo()->setAboutInfo("title", name);
    doc->resetPath();
    // like the classic editor, the new document's history starts with
    // "Duplicate State"
    doc->setProperty("imagestudioHistoryFirstState", i18n("Duplicate State"));
    KisPart::instance()->addDocument(doc);
    if (KisMainWindow *mw = m_canvas->viewManager()->mainWindow()) {
        mw->addViewAndNotifyLoadingCompleted(doc);
    }
}

void HistoryDock::slotNewSnapshot(bool forceDialog)
{
    if (!m_canvas) return;
    QString name = m_model->nextSnapshotName();
    HistoryModel::SnapshotFrom from = HistoryModel::FullDocument;
    if (forceDialog || historyConfig().readEntry("ShowSnapshotDialog", false)) {
        SnapshotDialogResult r = runSnapshotDialog(this, name);
        if (!r.accepted) return;
        name = r.name;
        from = r.from;
    }
    m_model->createSnapshot(name, from);
}

void HistoryDock::slotDelete(int row)
{
    if (row < 0) row = m_model->currentRow();
    if (row < 0) return;
    m_model->deleteRow(row);
}

void HistoryDock::slotClearHistory()
{
    if (!m_canvas) return;
    if (QMessageBox::question(this, i18n("History"),
                              i18n("Clear the History panel steps of this document? This can't be undone."),
                              QMessageBox::Ok | QMessageBox::Cancel, QMessageBox::Ok) != QMessageBox::Ok) {
        return;
    }
    m_model->clearHistory();
}

void HistoryDock::slotSaved()
{
    if (historyConfig().readEntry("SnapshotOnSave", false)) {
        m_model->createSnapshot(QString(), HistoryModel::FullDocument);
    }
}

void HistoryDock::slotOptions()
{
    KConfigGroup cfg = historyConfig();
    QDialog dlg(this);
    dlg.setWindowTitle(i18n("History Options"));
    QCheckBox *first = new QCheckBox(i18n("Automatically Create First Snapshot"), &dlg);
    QCheckBox *onSave = new QCheckBox(i18n("Automatically Create New Snapshot When Saving"), &dlg);
    QCheckBox *nonLinear = new QCheckBox(i18n("Allow Non-Linear History"), &dlg);
    QCheckBox *showDialog = new QCheckBox(i18n("Show New Snapshot Dialog by Default"), &dlg);
    QCheckBox *visibility = new QCheckBox(i18n("Make Layer Visibility Changes Undoable"), &dlg);
    first->setChecked(cfg.readEntry("AutoFirstSnapshot", true));
    onSave->setChecked(cfg.readEntry("SnapshotOnSave", false));
    nonLinear->setEnabled(false);
    nonLinear->setToolTip(i18n("Not available yet"));
    showDialog->setChecked(cfg.readEntry("ShowSnapshotDialog", false));
    visibility->setChecked(cfg.readEntry("VisibilityUndoable", true));

    QVBoxLayout *checks = new QVBoxLayout;
    for (QCheckBox *b : {first, onSave, nonLinear, showDialog, visibility}) checks->addWidget(b);
    checks->addStretch(1);
    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, Qt::Vertical, &dlg);
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    QHBoxLayout *layout = new QHBoxLayout(&dlg);
    layout->addLayout(checks, 1);
    layout->addWidget(buttons);

    if (dlg.exec() != QDialog::Accepted) return;
    cfg.writeEntry("AutoFirstSnapshot", first->isChecked());
    cfg.writeEntry("SnapshotOnSave", onSave->isChecked());
    cfg.writeEntry("ShowSnapshotDialog", showDialog->isChecked());
    cfg.writeEntry("VisibilityUndoable", visibility->isChecked());
    cfg.sync();
    KisNodePropertyListCommand::setVisibilityChangesUndoable(visibility->isChecked());
}

void HistoryDock::slotFillMenu()
{
    m_panelMenu->clear();
    KUndo2QStack *stack = m_model->stack();
    const bool have = stack != nullptr;

    QAction *forward = m_panelMenu->addAction(i18n("Step Forward"));
    forward->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Z));
    forward->setEnabled(have && stack->canRedo());
    connect(forward, &QAction::triggered, this, [this]() { if (m_model->stack()) m_model->stack()->redo(); });
    QAction *backward = m_panelMenu->addAction(i18n("Step Backward"));
    backward->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Z));
    backward->setEnabled(have && stack->canUndo());
    connect(backward, &QAction::triggered, this, [this]() { if (m_model->stack()) m_model->stack()->undo(); });
    QAction *toggle = m_panelMenu->addAction(i18n("Toggle Last State"));
    toggle->setShortcut(QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_Z));
    toggle->setEnabled(have && (stack->canUndo() || stack->canRedo()));
    connect(toggle, &QAction::triggered, this, [this]() { triggerAction(QStringLiteral("is_toggle_last_state")); });
    m_panelMenu->addSeparator();

    QAction *snapshot = m_panelMenu->addAction(i18n("New Snapshot..."));
    snapshot->setEnabled(have);
    connect(snapshot, &QAction::triggered, this, [this]() { slotNewSnapshot(true); });
    QAction *del = m_panelMenu->addAction(i18n("Delete"));
    del->setEnabled(have && (m_model->isSnapshotRow(m_model->currentRow()) || stack->index() > 0));
    connect(del, &QAction::triggered, this, [this]() { slotDelete(); });
    QAction *clear = m_panelMenu->addAction(i18n("Clear History"));
    clear->setEnabled(have && stack->count() > 0);
    connect(clear, &QAction::triggered, this, &HistoryDock::slotClearHistory);
    m_panelMenu->addSeparator();

    QAction *newDoc = m_panelMenu->addAction(i18n("New Document"));
    newDoc->setEnabled(have);
    connect(newDoc, &QAction::triggered, this, [this]() { slotNewDocument(); });
    m_panelMenu->addSeparator();

    QAction *options = m_panelMenu->addAction(i18n("History Options..."));
    connect(options, &QAction::triggered, this, &HistoryDock::slotOptions);
    m_panelMenu->addSeparator();

    QAction *close = m_panelMenu->addAction(i18n("Close"));
    QAction *closeGroup = m_panelMenu->addAction(i18n("Close Tab Group"));
    connect(close, &QAction::triggered, this, [this]() { this->close(); });
    connect(closeGroup, &QAction::triggered, this, [this]() {
        if (QMainWindow *mw = qobject_cast<QMainWindow *>(parentWidget())) {
            Q_FOREACH (QDockWidget *other, mw->tabifiedDockWidgets(this)) other->close();
        }
        this->close();
    });
}
