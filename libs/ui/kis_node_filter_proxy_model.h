/*
 *  SPDX-FileCopyrightText: 2015 Dmitry Kazakov <dimula73@gmail.com>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef __KIS_NODE_FILTER_PROXY_MODEL_H
#define __KIS_NODE_FILTER_PROXY_MODEL_H

#include <QScopedPointer>
#include <QSortFilterProxyModel>
#include "kis_types.h"
#include "kritaui_export.h"

class KisNodeModel;
class KisNodeDummy;
class KisNodeManager;


class KRITAUI_EXPORT KisNodeFilterProxyModel : public QSortFilterProxyModel
{
    Q_OBJECT
public:
    KisNodeFilterProxyModel(QObject *parent);
    ~KisNodeFilterProxyModel() override;

    void setNodeModel(KisNodeModel *model);

    bool setData(const QModelIndex &index, const QVariant &value, int role) override;

    bool filterAcceptsRow(int source_row, const QModelIndex &source_parent) const override;
    void setAcceptedLabels(const QSet<int> &value);
    void setTextFilter(const QString &text);

    /// Layer kinds for the Layers panel's "Kind" filter
    enum NodeKind {
        PixelKind      = 0x01, ///< paint layers
        AdjustmentKind = 0x02, ///< adjustment (filter) and fill layers
        TypeKind       = 0x04, ///< vector layers holding text
        ShapeKind      = 0x08, ///< other vector layers
        EmbeddedKind   = 0x10  ///< file layers ("Embedded Objects")
    };
    /// Show only layers of the given kinds (a NodeKind mask); 0 shows all.
    void setAcceptedKinds(int kinds);
    static int kindOfNode(KisNodeSP node);

    /// ImageStudio: Select > Isolate Layers (the "Selected" filter type).
    /// Only these layers, their contents and the groups holding them are
    /// listed; an empty list turns the filter off. The image is not changed.
    void setIsolatedNodes(const KisNodeList &nodes);

    KisNodeSP nodeFromIndex(const QModelIndex &index) const;
    QModelIndex indexFromNode(KisNodeSP node) const;

    void unsetDummiesFacade();

Q_SIGNALS:
    void sigBeforeBeginRemoveRows(const QModelIndex &parent, int start, int end);

public Q_SLOTS:
    void setActiveNode(KisNodeSP node);

private Q_SLOTS:
    void slotUpdateCurrentNodeFilter();
    void slotBeforeBeginRemoveRows(const QModelIndex &parent, int start, int end);

private:
    struct Private;
    const QScopedPointer<Private> m_d;
};

#endif /* __KIS_NODE_FILTER_PROXY_MODEL_H */
