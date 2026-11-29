/*
 * SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */
#include "KoToolBoxEditDialog_p.h"

#include <QApplication>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMimeData>
#include <QPainter>
#include <QPushButton>
#include <QStyledItemDelegate>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <klocalizedstring.h>

using namespace KoToolBoxGroups;

namespace
{
const char MIME_TYPE[] = "application/x-imagestudio-toolbox-item";
const int KindRole = Qt::UserRole;
const int IdRole = Qt::UserRole + 1;

int kindOf(const QTreeWidgetItem *item)
{
    return item ? item->data(0, KindRole).toInt() : -1;
}

/// Draws separator rows as a line instead of text.
class SeparatorDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        if (index.data(KindRole).toInt() != KoToolBoxEditDialog::SeparatorItem) {
            QStyledItemDelegate::paint(painter, option, index);
            return;
        }
        QStyleOptionViewItem opt(option);
        initStyleOption(&opt, index);
        opt.text.clear();
        const QWidget *widget = option.widget;
        QStyle *style = widget ? widget->style() : QApplication::style();
        style->drawControl(QStyle::CE_ItemViewItem, &opt, painter, widget);
        painter->save();
        painter->setPen(QPen(option.palette.color(QPalette::Mid), 1, Qt::DashLine));
        const int y = option.rect.center().y();
        painter->drawLine(option.rect.left() + 6, y, option.rect.right() - 6, y);
        painter->restore();
    }
};
}

/**
 * A tree that moves its items (and items of its sibling tree) by drag and
 * drop with the toolbox rules: tools live in groups, groups and separators
 * live at the top level, and the extra tools list is flat.
 */
class KoToolBoxEditTree : public QTreeWidget
{
public:
    KoToolBoxEditTree(KoToolBoxEditDialog *dialog, bool isExtras, QWidget *parent)
        : QTreeWidget(parent)
        , m_dialog(dialog)
        , m_isExtras(isExtras)
    {
        setHeaderHidden(true);
        setRootIsDecorated(!isExtras);
        setSelectionMode(QAbstractItemView::SingleSelection);
        setDragEnabled(true);
        setAcceptDrops(true);
        setDropIndicatorShown(true);
        setDragDropMode(QAbstractItemView::DragDrop);
        setDefaultDropAction(Qt::MoveAction);
        setItemDelegate(new SeparatorDelegate(this));
        invisibleRootItem()->setFlags(invisibleRootItem()->flags() | Qt::ItemIsDropEnabled);
        setIconSize(QSize(20, 20));
    }

    void setSibling(KoToolBoxEditTree *sibling) { m_sibling = sibling; }

    static KoToolBoxEditTree *dragSource;
    static QTreeWidgetItem *draggedItem;

protected:
    QStringList mimeTypes() const override
    {
        return {QLatin1String(MIME_TYPE)};
    }

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    QMimeData *mimeData(const QList<QTreeWidgetItem *> &items) const override
#else
    QMimeData *mimeData(const QList<QTreeWidgetItem *> items) const override
#endif
    {
        QMimeData *data = new QMimeData;
        data->setData(MIME_TYPE, QByteArray::number(items.size()));
        return data;
    }

    void startDrag(Qt::DropActions supportedActions) override
    {
        draggedItem = currentItem();
        dragSource = this;
        QTreeWidget::startDrag(supportedActions);
        draggedItem = nullptr;
        dragSource = nullptr;
    }

    bool acceptable(QDropEvent *event) const
    {
        if (!event->mimeData()->hasFormat(MIME_TYPE) || !draggedItem) return false;
        if (dragSource != this && dragSource != m_sibling) return false;
        // groups and separators can only be dropped into the extras as a
        // whole (their tools join the extras), never the other way round
        return true;
    }

    void dragEnterEvent(QDragEnterEvent *event) override
    {
        if (!acceptable(event)) {
            event->ignore();
            return;
        }
        QTreeWidget::dragEnterEvent(event);
        event->acceptProposedAction();
    }

    void dragMoveEvent(QDragMoveEvent *event) override
    {
        if (!acceptable(event)) {
            event->ignore();
            return;
        }
        QTreeWidget::dragMoveEvent(event);
        event->setDropAction(Qt::MoveAction);
        event->accept();
    }

    void dropEvent(QDropEvent *event) override
    {
        if (!acceptable(event)) {
            event->ignore();
            return;
        }
        QTreeWidgetItem *item = draggedItem;
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
        const QPoint pos = event->position().toPoint();
#else
        const QPoint pos = event->pos();
#endif
        QTreeWidgetItem *target = itemAt(pos);
        const DropIndicatorPosition where = dropIndicatorPosition();

        if (m_isExtras) {
            dropIntoExtras(item, target, where);
        } else {
            dropIntoToolbar(item, target, where);
        }

        // We moved the items ourselves; a "copy" stops the view from
        // removing the dragged row once the drag ends.
        event->setDropAction(Qt::CopyAction);
        event->accept();
        stopAutoScroll();
        setState(NoState);
        viewport()->update();
        m_dialog->refreshGroups();
    }

private:
    static QList<QString> toolIdsOf(QTreeWidgetItem *item)
    {
        QList<QString> ids;
        if (kindOf(item) == KoToolBoxEditDialog::ToolItem) {
            ids << item->data(0, IdRole).toString();
        } else if (kindOf(item) == KoToolBoxEditDialog::GroupItem) {
            for (int i = 0; i < item->childCount(); ++i) {
                ids << item->child(i)->data(0, IdRole).toString();
            }
        }
        return ids;
    }

    static void detach(QTreeWidgetItem *item)
    {
        if (QTreeWidgetItem *parent = item->parent()) {
            parent->removeChild(item);
        } else if (QTreeWidget *tree = item->treeWidget()) {
            tree->takeTopLevelItem(tree->indexOfTopLevelItem(item));
        }
    }

    void dropIntoExtras(QTreeWidgetItem *item, QTreeWidgetItem *target, DropIndicatorPosition where)
    {
        int index = target ? indexOfTopLevelItem(target) : topLevelItemCount();
        if (target && (where == BelowItem || where == OnItem)) index += 1;
        if (index < 0) index = topLevelItemCount();

        if (kindOf(item) == KoToolBoxEditDialog::ToolItem) {
            if (item->treeWidget() == this && indexOfTopLevelItem(item) < index) index -= 1;
            detach(item);
            insertTopLevelItem(qBound(0, index, topLevelItemCount()), item);
            setCurrentItem(item);
        } else {
            // a group: all its tools become extras; a separator just goes away
            const QList<QString> ids = toolIdsOf(item);
            detach(item);
            int i = qBound(0, index, topLevelItemCount());
            for (const QString &id : ids) {
                insertTopLevelItem(i++, m_dialog->makeToolItem(id));
            }
            delete item;
        }
    }

    void dropIntoToolbar(QTreeWidgetItem *item, QTreeWidgetItem *target, DropIndicatorPosition where)
    {
        const int kind = kindOf(item);
        if (target == item) return;

        if (kind == KoToolBoxEditDialog::ToolItem) {
            QTreeWidgetItem *oldParent = item->parent();

            if (target && kindOf(target) == KoToolBoxEditDialog::GroupItem && where == OnItem) {
                detach(item);
                target->addChild(item);
                target->setExpanded(true);
            } else if (target && kindOf(target) == KoToolBoxEditDialog::ToolItem && target->parent()) {
                QTreeWidgetItem *group = target->parent();
                detach(item); // first, so the index below is in the final list
                int index = group->indexOfChild(target);
                if (where == BelowItem || where == OnItem) index += 1;
                group->insertChild(index, item);
            } else {
                // between groups or in the empty area: a new group of its own
                int index = target ? indexOfTopLevelItem(target) : topLevelItemCount();
                if (target && (where == BelowItem || where == OnItem)) index += 1;
                detach(item);
                QTreeWidgetItem *group = m_dialog->makeGroupItem();
                group->addChild(item);
                insertTopLevelItem(qBound(0, index, topLevelItemCount()), group);
                group->setExpanded(true);
            }
            if (oldParent && oldParent->childCount() == 0) {
                delete oldParent;
            }
            setCurrentItem(item);
            return;
        }

        // groups and separators move between the top level items
        if (item->treeWidget() != this) return;
        QTreeWidgetItem *anchor = target;
        DropIndicatorPosition anchorWhere = where;
        if (anchor && anchor->parent()) {
            anchor = anchor->parent();
            anchorWhere = BelowItem;
        }
        int index = anchor ? indexOfTopLevelItem(anchor) : topLevelItemCount();
        if (anchor && (anchorWhere == BelowItem || anchorWhere == OnItem)) index += 1;
        const int oldIndex = indexOfTopLevelItem(item);
        if (oldIndex < index) index -= 1;
        const bool expanded = item->isExpanded();
        takeTopLevelItem(oldIndex);
        insertTopLevelItem(qBound(0, index, topLevelItemCount()), item);
        item->setExpanded(expanded);
        setCurrentItem(item);
    }

    KoToolBoxEditDialog *m_dialog;
    KoToolBoxEditTree *m_sibling {nullptr};
    bool m_isExtras;
};

KoToolBoxEditTree *KoToolBoxEditTree::dragSource = nullptr;
QTreeWidgetItem *KoToolBoxEditTree::draggedItem = nullptr;

KoToolBoxEditDialog::KoToolBoxEditDialog(const Layout &current,
                                         const Layout &defaults,
                                         const ToolInfo &info,
                                         const QStringList &installedTools,
                                         QWidget *parent)
    : QDialog(parent)
    , m_info(info)
    , m_installedTools(installedTools)
    , m_defaults(defaults)
{
    setWindowTitle(i18n("Customize Toolbar"));

    QLabel *intro = new QLabel(i18n("Drag tools or groups in the Toolbar list to rearrange the toolbar. "
                                    "Drag tools you rarely use to Extra Tools; they stay available from the \"...\" button "
                                    "and keep their shortcuts."), this);
    intro->setWordWrap(true);

    m_toolbar = new KoToolBoxEditTree(this, false, this);
    m_extras = new KoToolBoxEditTree(this, true, this);
    m_toolbar->setSibling(m_extras);
    m_extras->setSibling(m_toolbar);

    QPushButton *restore = new QPushButton(i18n("Restore Defaults"), this);
    QPushButton *clear = new QPushButton(i18n("Clear Tools"), this);
    QPushButton *separator = new QPushButton(i18n("Add Separator"), this);
    connect(restore, SIGNAL(clicked()), SLOT(slotRestoreDefaults()));
    connect(clear, SIGNAL(clicked()), SLOT(slotClearTools()));
    connect(separator, SIGNAL(clicked()), SLOT(slotAddSeparator()));

    m_showEdit = new QCheckBox(i18n("Edit Toolbar button (...)"), this);
    m_showColors = new QCheckBox(i18n("Foreground and background colors"), this);
    m_showQuickMask = new QCheckBox(i18n("Quick mask"), this);
    m_showScreenMode = new QCheckBox(i18n("Screen mode"), this);

    QVBoxLayout *side = new QVBoxLayout;
    side->addWidget(restore);
    side->addWidget(clear);
    side->addWidget(separator);
    side->addSpacing(12);
    side->addWidget(new QLabel(i18n("Show:"), this));
    side->addWidget(m_showEdit);
    side->addWidget(m_showColors);
    side->addWidget(m_showQuickMask);
    side->addWidget(m_showScreenMode);
    side->addStretch(1);

    QGridLayout *lists = new QGridLayout;
    lists->addWidget(new QLabel(i18n("Toolbar"), this), 0, 0);
    lists->addWidget(new QLabel(i18n("Extra Tools"), this), 0, 1);
    lists->addWidget(m_toolbar, 1, 0);
    lists->addWidget(m_extras, 1, 1);
    lists->addLayout(side, 1, 2);
    lists->setColumnStretch(0, 3);
    lists->setColumnStretch(1, 2);
    lists->setColumnStretch(2, 0);

    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setText(i18n("Done"));
    connect(buttons, SIGNAL(accepted()), SLOT(accept()));
    connect(buttons, SIGNAL(rejected()), SLOT(reject()));

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->addWidget(intro);
    layout->addLayout(lists, 1);
    layout->addWidget(buttons);

    resize(820, 600);
    load(current);
}

QTreeWidgetItem *KoToolBoxEditDialog::makeToolItem(const QString &id) const
{
    QTreeWidgetItem *item = new QTreeWidgetItem;
    const Tool tool = m_info.value(id);
    QString text = tool.name.isEmpty() ? id : tool.name;
    if (!tool.shortcut.isEmpty()) {
        text += QString("    (%1)").arg(tool.shortcut);
    }
    item->setText(0, text);
    item->setIcon(0, tool.icon);
    item->setData(0, KindRole, ToolItem);
    item->setData(0, IdRole, id);
    item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled);
    return item;
}

QTreeWidgetItem *KoToolBoxEditDialog::makeGroupItem() const
{
    QTreeWidgetItem *item = new QTreeWidgetItem;
    item->setData(0, KindRole, GroupItem);
    item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled | Qt::ItemIsDropEnabled);
    QFont f = item->font(0);
    f.setBold(true);
    item->setFont(0, f);
    return item;
}

QTreeWidgetItem *KoToolBoxEditDialog::makeSeparatorItem() const
{
    QTreeWidgetItem *item = new QTreeWidgetItem;
    item->setData(0, KindRole, SeparatorItem);
    item->setText(0, i18n("Separator"));
    item->setToolTip(0, i18n("Separator"));
    item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled);
    return item;
}

void KoToolBoxEditDialog::refreshGroups()
{
    // name each group after its first tool's family (or the tool itself)
    for (int i = m_toolbar->topLevelItemCount() - 1; i >= 0; --i) {
        QTreeWidgetItem *item = m_toolbar->topLevelItem(i);
        if (kindOf(item) != GroupItem) continue;
        if (item->childCount() == 0) {
            delete m_toolbar->takeTopLevelItem(i);
            continue;
        }
        const QString firstId = item->child(0)->data(0, IdRole).toString();
        const Family *family = familyOfTool(firstId);
        QString title = family ? family->name : m_info.value(firstId).name;
        if (family && item->childCount() == 1) {
            title = m_info.value(firstId).name;
        }
        item->setText(0, title);
        item->setIcon(0, m_info.value(firstId).icon);
    }
}

void KoToolBoxEditDialog::load(const Layout &layout)
{
    m_toolbar->clear();
    m_extras->clear();

    bool firstBlock = true;
    for (const Block &block : layout.blocks) {
        if (!firstBlock) {
            m_toolbar->addTopLevelItem(makeSeparatorItem());
        }
        firstBlock = false;
        for (const Group &group : block) {
            QTreeWidgetItem *groupItem = makeGroupItem();
            for (const QString &id : group) {
                groupItem->addChild(makeToolItem(id));
            }
            m_toolbar->addTopLevelItem(groupItem);
            groupItem->setExpanded(true);
        }
    }
    for (const QString &id : layout.extraTools) {
        m_extras->addTopLevelItem(makeToolItem(id));
    }

    m_showEdit->setChecked(layout.showEditButton);
    m_showColors->setChecked(layout.showColorSwatches);
    m_showQuickMask->setChecked(layout.showQuickMask);
    m_showScreenMode->setChecked(layout.showScreenMode);

    refreshGroups();
}

Layout KoToolBoxEditDialog::result() const
{
    Layout l;
    Block block;
    for (int i = 0; i < m_toolbar->topLevelItemCount(); ++i) {
        QTreeWidgetItem *item = m_toolbar->topLevelItem(i);
        if (kindOf(item) == SeparatorItem) {
            if (!block.isEmpty()) l.blocks << block;
            block.clear();
        } else if (kindOf(item) == GroupItem) {
            Group group;
            for (int c = 0; c < item->childCount(); ++c) {
                group << item->child(c)->data(0, IdRole).toString();
            }
            if (!group.isEmpty()) block << group;
        }
    }
    if (!block.isEmpty()) l.blocks << block;

    for (int i = 0; i < m_extras->topLevelItemCount(); ++i) {
        l.extraTools << m_extras->topLevelItem(i)->data(0, IdRole).toString();
    }

    l.showEditButton = m_showEdit->isChecked();
    l.showColorSwatches = m_showColors->isChecked();
    l.showQuickMask = m_showQuickMask->isChecked();
    l.showScreenMode = m_showScreenMode->isChecked();
    return normalized(l, m_installedTools);
}

void KoToolBoxEditDialog::slotRestoreDefaults()
{
    load(normalized(m_defaults, m_installedTools));
}

void KoToolBoxEditDialog::slotClearTools()
{
    Layout l = result();
    l.extraTools = l.allTools();
    l.blocks.clear();
    load(l);
}

void KoToolBoxEditDialog::slotAddSeparator()
{
    QTreeWidgetItem *current = m_toolbar->currentItem();
    if (current && current->parent()) current = current->parent();
    const int index = current ? m_toolbar->indexOfTopLevelItem(current) + 1 : m_toolbar->topLevelItemCount();
    QTreeWidgetItem *separator = makeSeparatorItem();
    m_toolbar->insertTopLevelItem(index, separator);
    m_toolbar->setCurrentItem(separator);
}
