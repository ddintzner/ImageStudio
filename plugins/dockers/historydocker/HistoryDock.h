/*
 *  SPDX-FileCopyrightText: 2010 Matus Talcik <matus.talcik@gmail.com>
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: LGPL-2.0-or-later
 */
#ifndef _HISTORY_DOCK_H_
#define _HISTORY_DOCK_H_

#include <QDockWidget>
#include <QListView>
#include <QPointer>
#include <QStyledItemDelegate>
#include <QToolButton>

#include <KoCanvasObserverBase.h>

class KisCanvas2;
class KisDocument;
class HistoryModel;
class QMenu;

/// the list: reports clicks on the source column and on rows, starts drags
class HistoryView : public QListView
{
    Q_OBJECT
public:
    explicit HistoryView(QWidget *parent = nullptr);
    static const char *mimeType();

Q_SIGNALS:
    void sourceClicked(int row);
    void rowClicked(int row);
    void renameRequested(int row);

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;

private:
    QPoint m_pressPos;
    int m_pressRow {-1};
};

/// paints the rows like the classic editor's History panel
class HistoryDelegate : public QStyledItemDelegate
{
    Q_OBJECT
public:
    explicit HistoryDelegate(QObject *parent = nullptr);
    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    void updateEditorGeometry(QWidget *editor, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    void setModelData(QWidget *editor, QAbstractItemModel *model, const QModelIndex &index) const override;

    static QPixmap icon(const QString &svg, const QColor &color, int size, qreal dpr);
};

/// a bottom-bar button a row can be dragged onto
class HistoryDropButton : public QToolButton
{
    Q_OBJECT
public:
    explicit HistoryDropButton(QWidget *parent = nullptr);
Q_SIGNALS:
    void rowDropped(int row);
protected:
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;
};

class HistoryDock : public QDockWidget, public KoCanvasObserverBase
{
    Q_OBJECT
public:
    HistoryDock();
    ~HistoryDock() override;
    QString observerName() override { return "HistoryDock"; }
    void setCanvas(KoCanvasBase *canvas) override;
    void unsetCanvas() override;

private Q_SLOTS:
    void slotNewDocument(int row = -1);
    void slotNewSnapshot(bool forceDialog);
    void slotDelete(int row = -1);
    void slotClearHistory();
    void slotOptions();
    void slotFillMenu();
    void slotSaved();
    void slotScrollToCurrent();

private:
    void triggerAction(const QString &name);

    QPointer<KisCanvas2> m_canvas;
    QPointer<KisDocument> m_document;
    HistoryModel *m_model;
    HistoryView *m_view;
    HistoryDropButton *m_bnNewDocument;
    HistoryDropButton *m_bnSnapshot;
    HistoryDropButton *m_bnDelete;
    QMenu *m_panelMenu;
};

#endif
