/*
 * SPDX-FileCopyrightText: 2005 Boudewijn Rempt <boud@valdyas.org>
 * SPDX-FileCopyrightText: 2005-2008 Thomas Zander <zander@kde.org>
 * SPDX-FileCopyrightText: 2009 Peter Simonsson <peter.simonsson@gmail.com>
 * SPDX-FileCopyrightText: 2010 Cyrille Berger <cberger@cberger.net>
 * SPDX-FileCopyrightText: 2022 Alvin Wong <alvin@alvinhc.com>
 * SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */
#ifndef _KO_TOOLBOX_H_
#define _KO_TOOLBOX_H_

#include <KoCanvasObserverBase.h>

#include <QWidget>
#include <QList>

#include <KoToolManager.h>

#include "KoToolBoxGroups_p.h"

class KisViewManager;
class KoCanvasController;
class KoShapeLayer;
class QMenu;

/**
 * The ImageStudio toolbox: a strip of tool group buttons in one or two
 * columns (rows when docked at the top or bottom), followed by the "..."
 * extra tools button, the foreground/background color swatches, the quick
 * mask button and the screen mode button.
 *
 * Tools are grouped as described in KoToolBoxGroups_p.h. Each tool family
 * gets two shortcut actions, toolfamily_<id> (the letter, picks the most
 * recently used tool of the family) and toolfamily_<id>_cycle
 * (Shift+letter, steps through the family). They appear in the shortcut
 * settings under "Toolbox" and can be changed there.
 */
class KoToolBox : public QWidget {
    Q_OBJECT
public:
    explicit KoToolBox();
    ~KoToolBox() override;

    void applyIconSize();
    void setViewManager(KisViewManager *viewManager);

    /// Number of button columns (rows when horizontal): 1 or 2.
    int lanes() const;
    void setLanes(int lanes);

    /// Pressing a tool letter again cycles only when this is false.
    bool useShiftForToolSwitch() const;
    void setUseShiftForToolSwitch(bool value);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

    /// Length of the toolbox along its orientation.
    int lengthHint() const;
    /// Thickness of the toolbox across its orientation.
    int breadthHint() const;

    Qt::Orientation orientation() const;

    /// Entries for the docker context menu.
    void setupContextMenu(QMenu *menu);

public Q_SLOTS:
    /**
     * Set the new active button based on the currently active tool.
     * @param canvas the currently active canvas.
     */
    void setActiveTool(KoCanvasController *canvas);

    /**
     * Show only the dynamic buttons that have a code from parameter codes.
     */
    void setButtonsVisible(const QList<QString> &codes);

    /// Set the orientation of the layout to @p orientation
    void setOrientation(Qt::Orientation orientation);

    void setFloating(bool v);

    /// Opens the Edit Toolbar dialog.
    void editToolbar();

    void toggleLanes();

Q_SIGNALS:
    /// The preferred size changed (lanes, icon size or layout edited).
    void preferredSizeChanged();

private Q_SLOTS:
    void setCurrentLayer(const KoCanvasController *canvas, const KoShapeLayer* newLayer);

    /// add a tool post-initialization. The tool will also be activated.
    void toolAdded(KoToolAction *toolAction, KoCanvasController *canvas);

    /// set the icon size for all the buttons
    void slotContextIconSize();

    void slotFamilyTriggered();
    void slotFamilyCycleTriggered();
    void slotQuickMaskTriggered();
    void slotCycleScreenMode();
    void slotUpdateScreenModeButton();
    void slotUpdateShortcutTexts();

protected:
    void paintEvent(QPaintEvent *event) override;
    void changeEvent(QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    void setupIconSizeMenu(QMenu *menu);
    void rebuildButtons();
    void doLayout();
    void activateTool(const QString &id);
    void applyToolLayout(const KoToolBoxGroups::Layout &layout);

    friend class KoToolBoxDocker;

private:
    class Private;
    Private * const d;
};

#endif // _KO_TOOLBOX_H_
