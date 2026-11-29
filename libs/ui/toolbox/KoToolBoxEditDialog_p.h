/*
 * SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */
#ifndef KO_TOOLBOX_EDIT_DIALOG_P_H
#define KO_TOOLBOX_EDIT_DIALOG_P_H

#include <QDialog>
#include <QHash>
#include <QIcon>

#include "KoToolBoxGroups_p.h"

class QCheckBox;
class QTreeWidget;
class QTreeWidgetItem;
class KoToolBoxEditTree;

/**
 * The Edit Toolbar dialog. The left list is the toolbox: groups (one
 * button each) with their tools, and separators. The right list holds the
 * extra tools, which stay reachable from the "..." button. Tools, groups
 * and separators are rearranged by dragging.
 */
class KoToolBoxEditDialog : public QDialog
{
    Q_OBJECT
public:
    struct Tool {
        QString id;
        QString name;
        QString shortcut;
        QIcon icon;
    };
    using ToolInfo = QHash<QString, Tool>;

    KoToolBoxEditDialog(const KoToolBoxGroups::Layout &current,
                        const KoToolBoxGroups::Layout &defaults,
                        const ToolInfo &info,
                        const QStringList &installedTools,
                        QWidget *parent);

    KoToolBoxGroups::Layout result() const;

    enum ItemKind {
        ToolItem = 0,
        GroupItem,
        SeparatorItem
    };

    /// Item helpers, shared with the trees.
    QTreeWidgetItem *makeToolItem(const QString &id) const;
    QTreeWidgetItem *makeGroupItem() const;
    QTreeWidgetItem *makeSeparatorItem() const;
    void refreshGroups();

private Q_SLOTS:
    void slotRestoreDefaults();
    void slotClearTools();
    void slotAddSeparator();

private:
    void load(const KoToolBoxGroups::Layout &layout);

    ToolInfo m_info;
    QStringList m_installedTools;
    KoToolBoxGroups::Layout m_defaults;
    KoToolBoxEditTree *m_toolbar;
    KoToolBoxEditTree *m_extras;
    QCheckBox *m_showEdit;
    QCheckBox *m_showColors;
    QCheckBox *m_showQuickMask;
    QCheckBox *m_showScreenMode;
};

#endif
