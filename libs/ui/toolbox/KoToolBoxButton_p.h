/*
 * SPDX-FileCopyrightText: 2015 Friedrich W. H. Kossebau <kossebau@kde.org>
 * SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

#ifndef _KO_TOOLBOXBUTTON_H_
#define _KO_TOOLBOXBUTTON_H_

#include <QToolButton>
#include <QList>
#include <QPointer>

#include <functional>

class KoToolAction;
class QMenu;
class QTimer;

/**
 * One button in the toolbox. A button holds a group of tools and shows the
 * group's current tool. When the group has more than one tool a small
 * triangle is drawn in the bottom corner, and the other tools are reached
 * with a flyout that opens on click-and-hold or right-click. Alt+click
 * steps to the next tool of the group.
 *
 * The same class is used for the "..." button, which holds the extra tools
 * and the Edit Toolbar command; it always opens its flyout on click.
 */
class KoToolBoxButton : public QToolButton
{
    Q_OBJECT
public:
    explicit KoToolBoxButton(QWidget *parent);

    void setTools(const QList<KoToolAction *> &tools);
    QList<KoToolAction *> tools() const { return m_tools; }

    /// tools of the group that are currently available (not hidden)
    QList<KoToolAction *> visibleTools() const;

    bool containsTool(const QString &id) const;
    KoToolAction *currentTool() const;
    void setCurrentTool(const QString &id);
    void setToolHidden(const QString &id, bool hidden);

    /// The "..." button: no current tool, click opens the flyout.
    void setMoreButton(bool value);
    bool isMoreButton() const { return m_moreButton; }

    void setHighlightColor();
    void updateToolTip();

    /// Called by the toolbox to fill in names and letters for the flyout.
    void setTextProvider(std::function<QString(const KoToolAction *)> name,
                         std::function<QString(const KoToolAction *)> shortcut);

    /// Extra entries appended to the flyout (used by the "..." button).
    void setExtraMenuActions(const QList<QAction *> &actions);

    void showFlyout();

    /// Gives @p menu the tool flyout look: current-tool marker, icon,
    /// name and shortcut column. Also used by the toolbox's other flyouts.
    static void applyFlyoutStyle(QMenu *menu);

Q_SIGNALS:
    /// The user picked a tool from the flyout or with Alt+click.
    void toolPicked(KoToolAction *tool);
    /// The user clicked the button; the toolbox activates the current tool.
    void toolClicked(KoToolAction *tool);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void nextCheckState() override;

private Q_SLOTS:
    void slotHoldTimeout();

private:
    QString nameOf(const KoToolAction *tool) const;
    QString shortcutOf(const KoToolAction *tool) const;
    bool hasFlyout() const;

    QList<KoToolAction *> m_tools;
    QList<QString> m_hidden;
    QString m_currentId;
    bool m_moreButton {false};
    bool m_flyoutShownDuringPress {false};
    QTimer *m_holdTimer;
    QPointer<QMenu> m_menu;
    QList<QAction *> m_extraMenuActions;
    std::function<QString(const KoToolAction *)> m_nameFunc;
    std::function<QString(const KoToolAction *)> m_shortcutFunc;
};

#endif // _KO_TOOLBOXBUTTON_H_
