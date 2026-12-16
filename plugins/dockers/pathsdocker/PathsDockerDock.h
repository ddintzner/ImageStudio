/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef PATHSDOCKER_DOCK_H
#define PATHSDOCKER_DOCK_H

#include <QDockWidget>
#include <QPointer>

#include <KoCanvasObserverBase.h>
#include <KisImagePaths.h>
#include <kis_canvas2.h>
#include <KisSelectionTags.h>

class PathRowsView;
class PathsDecoration;
class QMenu;
class QToolButton;

/**
 * The Paths panel, laid out like the classic desktop editor's: the Work
 * Path (in italics) and the saved paths, each with an outline thumbnail.
 * The bottom bar holds Fill Path with Foreground Color, Stroke Path with
 * Brush, Load Path as a Selection, Make Work Path from Selection, Add a
 * Mask, Create New Path and Delete Current Path.
 *
 * Paths belong to the document (see KisImagePaths), not to a layer. The
 * selected path is drawn on the canvas; clicking empty space hides it.
 */
class PathsDockerDock : public QDockWidget, public KoCanvasObserverBase
{
public:
    PathsDockerDock();

    QString observerName() override { return QStringLiteral("PathsDockerDock"); }
    void setCanvas(KoCanvasBase *canvas) override;
    void unsetCanvas() override;

private:
    void refreshRows();
    void selectRow(int row);
    void rowDoubleClicked(int row);
    QList<KisImagePath> currentPaths() const;
    bool selectedPath(KisImagePath *out) const;
    void setPaths(const QList<KisImagePath> &paths, const KUndo2MagicString &undoText);

    void fillPath();
    void strokePath();
    void loadAsSelection(SelectionAction action = SELECTION_REPLACE);
    void createPathActions();
    void makeWorkPathFromSelection();
    void newPath();
    void deletePath();
    void duplicatePath();
    void savePath(int row);
    void renamePath(int row);
    void fillPanelMenu();
    QToolButton *makeBarButton(const QString &icon, const QString &toolTip);
    /// The active layer when it is a shape layer (its outline is listed as a row)
    KisNodeSP shapePathNode() const;
    QString shapePathName() const;

    QPointer<KisCanvas2> m_canvas;
    PathRowsView *m_view {nullptr};
    PathsDecoration *m_decoration {nullptr};
    QMenu *m_panelMenu {nullptr};
    QToolButton *m_bnFill {nullptr};
    QToolButton *m_bnStroke {nullptr};
    QToolButton *m_bnLoad {nullptr};
    QToolButton *m_bnFromSelection {nullptr};
    QToolButton *m_bnMask {nullptr};
    QToolButton *m_bnNew {nullptr};
    QToolButton *m_bnDelete {nullptr};
    int m_selectedRow {-1};
    bool m_actionsCreated {false};
    QList<QMetaObject::Connection> m_canvasConnections;
};

#endif
