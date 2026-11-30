/*
 * SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */
#ifndef KO_TOOLBOX_GROUPS_P_H
#define KO_TOOLBOX_GROUPS_P_H

#include <QChar>
#include <QList>
#include <QString>
#include <QStringList>

/**
 * The tool layout of the ImageStudio toolbox.
 *
 * Two separate ideas live here, the same way they do in the classic
 * desktop image editors this toolbox is modelled on:
 *
 *  - A tool *family* is the set of tools that share one shortcut letter
 *    (for example every marquee tool answers to M). Pressing the letter
 *    picks the family's most recently used tool, Shift+letter steps
 *    through the family in toolbox order. Families never change when the
 *    user rearranges the toolbox.
 *
 *  - A toolbox *group* is one button in the toolbox. The button shows the
 *    group's current tool, carries a small corner triangle when the group
 *    holds more than one tool, and opens a flyout with the rest. Groups are
 *    arranged in *blocks* separated by a thin line. Users can rearrange
 *    tools, groups and blocks with the Edit Toolbar dialog, and move tools
 *    they never use to "Extra Tools", which sit behind the "..." button.
 */
namespace KoToolBoxGroups
{

struct Family {
    QString id;      ///< used for the shortcut action names: toolfamily_<id>
    QString name;    ///< user visible, e.g. "Marquee Tools"
    QChar letter;    ///< default shortcut letter
    QStringList tools;
};

/// The toolbox name of a tool, or an empty string to use the tool's own name.
QString displayName(const QString &toolId);

/// All tool families, in toolbox order.
const QList<Family> &families();

/// The family a tool belongs to, or nullptr.
const Family *familyOfTool(const QString &toolId);

/// a block is a list of groups, a group is a list of tool ids
using Group = QStringList;
using Block = QList<Group>;

struct Layout {
    QList<Block> blocks;
    QStringList extraTools;

    bool showEditButton {true};
    bool showColorSwatches {true};
    bool showQuickMask {true};
    bool showScreenMode {true};

    bool operator==(const Layout &other) const;
    bool operator!=(const Layout &other) const { return !(*this == other); }

    /// every tool id mentioned in blocks or extras
    QStringList allTools() const;
};

/// The factory default layout.
Layout defaultLayout();

/**
 * Drop tools that are not installed and empty groups/blocks, and add any
 * installed tool the layout does not know about (a new plugin, say) to the
 * end of the toolbox, each in its own group, so no tool can get lost.
 */
Layout normalized(const Layout &layout, const QStringList &installedTools);

/// Read from / write to the "KoToolBox" config group.
Layout loadLayout();
void saveLayout(const Layout &layout);

/// String form used in the config file; exposed for tests.
QString serialize(const Layout &layout);
Layout deserialize(const QString &blocks, const QStringList &extras);

}

#endif
