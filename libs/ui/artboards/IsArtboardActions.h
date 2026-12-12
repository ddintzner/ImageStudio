/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef IS_ARTBOARD_ACTIONS_H
#define IS_ARTBOARD_ACTIONS_H

#include <QObject>
#include <QPointer>

#include <kritaui_export.h>
#include <kis_types.h>

class KisActionManager;
class KisViewManager;
class KisAction;

/**
 * ImageStudio: Layer > New > Artboard..., Artboard from Group...,
 * Artboard from Layers..., Frame from Layers... and Convert to Frame, and
 * "Rename Artboard..." as the Rename item's text while an artboard is
 * selected. Created by KisNodeManager::setup().
 */
class KRITAUI_EXPORT IsArtboardActions : public QObject
{
    Q_OBJECT
public:
    IsArtboardActions(KisViewManager *view, KisActionManager *actionManager, QObject *parent);

public Q_SLOTS:
    void newArtboard();
    void artboardFromGroup();
    void artboardFromLayers();
    void frameFromLayers();
    void convertToFrame();
    /// greys the items that do not apply to the selected layers
    void updateActions();

private:
    QPointer<KisViewManager> m_view;
    KisActionManager *m_actionManager {nullptr};
    QPointer<KisAction> m_newArtboard;
    QPointer<KisAction> m_fromGroup;
    QPointer<KisAction> m_fromLayers;
    QPointer<KisAction> m_frameFromLayers;
    QPointer<KisAction> m_convertToFrame;
};

#endif
