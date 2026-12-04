/*
 *  SPDX-FileCopyrightText: 2011 Sven Langkamp <sven.langkamp@gmail.com>
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: LGPL-2.0-or-later
 */

#ifndef CHANNELDOCKER_WIDGET_H
#define CHANNELDOCKER_WIDGET_H


#include <KisKineticScroller.h>

#include <KisChannelsThumbnailsStrokeStrategyMetatypes.h>
#include "KisWidgetWithIdleTask.h"
#include <QImage>
#include <QPointer>
#include <kis_canvas2.h>
#include <kis_types.h>
#include <KisSelectionTags.h>
#include <kis_signal_compressor.h>
#include <kis_signal_auto_connection.h>

class ChannelModel;
class ChannelRowsView;
class QMenu;
class QScrollArea;
class QToolButton;

/**
 * ImageStudio's Channels panel, laid out like the classic desktop editor:
 * the composite row (RGB, Ctrl+2), one row per color channel in display
 * order (Ctrl+3...), then saved selections as alpha channels. Each row has
 * an eye, a grayscale thumbnail, the name and its shortcut. The bottom bar
 * holds Load Channel as Selection, Save Selection as Channel, New Channel
 * and Delete Channel.
 *
 * Saved selections are the document's alpha channels (KisAlphaChannels:
 * inactive selection masks on the root layer); the transparency channel is
 * not listed, as in the classic editor.
 */
class ChannelDockerWidget : public KisWidgetWithIdleTask<QWidget> {
    Q_OBJECT
public:
    ChannelDockerWidget(QWidget *parent = 0, const char *name = 0);

    void setCanvas(KisCanvas2 *canvas) override;

    struct Row {
        enum Type { Composite, Color, Alpha };
        Type type {Color};
        int channel {-1};        ///< color space channel index (Color rows)
        KisNodeSP mask;          ///< the selection mask (Alpha rows)
        QString name;
        QString shortcut;
        QImage thumbnail;
        bool visible {true};
        bool active {false};
    };

public Q_SLOTS:
    void startUpdateCanvasProjection();
    void slotScrollerStateChanged(QScroller::State state){KisKineticScroller::updateCursor(this, state);}

private Q_SLOTS:
    void updateImageThumbnails(const QVector<QImage> &channels, const KoColorSpace *cs);
    void refreshRows();

private:
    KisIdleTasksManager::TaskGuard registerIdleTask(KisCanvas2 *canvas) override;
    void clearCachedState() override;

    void rowClicked(int row, bool onEye, Qt::KeyboardModifiers modifiers);
    void setColorChannelsVisible(const QList<int> &visibleChannels);
    void loadAsSelection(int row, SelectionAction action = SELECTION_REPLACE);
    void saveSelectionAsChannel();
    void deleteChannel();
    void fillPanelMenu();
    /// ImageStudio: Ctrl+2.. selects a channel, Ctrl+Alt+2.. loads it as a
    /// selection; the number is the one shown on the channel's row
    void createChannelActions();
    void channelKey(int number, bool load);
    QToolButton *makeBarButton(const QString &icon, const QString &toolTip);

private:
    ChannelModel *m_model {nullptr};
    ChannelRowsView *m_view {nullptr};
    QScrollArea *m_scroll {nullptr};
    QToolButton *m_bnLoad {nullptr};
    QToolButton *m_bnSave {nullptr};
    QToolButton *m_bnNew {nullptr};
    QToolButton *m_bnDelete {nullptr};
    QMenu *m_panelMenu {nullptr};
    QImage m_compositeThumbnail;
    int m_selectedRow {-1};
    bool m_actionsCreated {false};
    KisSignalCompressor m_refreshCompressor;
    KisSignalAutoConnectionsStore m_imageConnections;
};


#endif
