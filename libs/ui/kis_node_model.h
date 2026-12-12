/*
 *  SPDX-FileCopyrightText: 2007 Boudewijn Rempt <boud@valdyas.org>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_NODE_MODEL
#define KIS_NODE_MODEL

#include "kritaui_export.h"
#include <kis_types.h>
#include <QAbstractItemModel>
#include <QList>
#include <QString>
#include <QVariant>

#include <KisSelectionTags.h>

class KisDummiesFacadeBase;
class KisNodeDummy;
class KisShapeController;
class KisModelIndexConverterBase;
class KisNodeSelectionAdapter;
class KisNodeInsertionAdapter;
class KisSelectionActionsAdapter;
class KisNodeDisplayModeAdapter;
class KisNodeManager;
class KisIdleTasksManager;

/**
 * KisNodeModel offers a Qt model-view compatible view of the node
 * hierarchy. The KisNodeView displays a thumbnail and a row of
 * icon properties for every document section.
 *
 * Note that there's a discrepancy between the krita node tree model
 * and the model Qt wants to see: we hide the root node from Qt.
 *
 * The node model also shows an inverse view of the layer tree: we want
 * the first layer to show up at the bottom.
 * 
 * See also the Qt documentation for QAbstractItemModel. 
 * This class extends that interface to provide a name and set of toggle
 * properties (like visible, locked, selected.)
 * 
 */
class KRITAUI_EXPORT KisNodeModel : public QAbstractItemModel
{

    Q_OBJECT

public:
    /// Extensions to Qt::ItemDataRole.
    enum ItemDataRole
    {
        /// Whether the section is the active one
        ActiveRole = Qt::UserRole + 1,

        /// A list of properties the part has.
        PropertiesRole,

        /// The aspect ratio of the section as a floating point value: width divided by height.
        AspectRatioRole,

        /// Use to communicate a progress report to the section delegate on an action (a value of -1 or a QVariant() disable the progress bar
        ProgressRole,

        /// Special activation role which is emitted when the user Alt-clicks on a section
        /// The item is first activated with ActiveRole, then a separate AlternateActiveRole comes
        AlternateActiveRole,

        // When a layer is not (recursively) visible, then it should be grayed out
        ShouldGrayOutRole,

        // An index of a color label associated with the node
        ColorLabelIndexRole,

        // Instruct this model to update all its items' Qt::ItemIsDropEnabled flags in order to
        // reflect if the item allows an "onto" drop of the given QMimeData*.
        DropEnabled,

        // Instructs the model to activate "select opaque" action,
        // the selection action (of type SelectionAction) value
        // is passed via QVariant as integer
        SelectOpaqueRole,

        // Returns a text explaining why the node has been excluded from
        // projection rendering. If the node is not excluded, then empty
        // string is returned
        DropReasonRole,

        // Let's the model quickly determine whether a layer has any
        // animated content attached to it.
        IsAnimatedRole,

        // Returns a string with layer opacity and blending mode information;
        // content depends on style setting.
        InfoTextRole,

        // If the item is a filter mask that has a "color" property,
        // returns that mask's color. Otherwise, returns a null variant.
        FilterMaskColorRole,

        // If the item is a filter mask, shows that mask's properties dialog.
        FilterMaskPropertiesRole,

        // If the item is a layer that has a color overlay filter mask,
        // returns that mask's color. Otherwise, returns a null variant.
        LayerColorOverlayColorRole,

        // If the item is a layer that has a color overlay filter mask,
        // shows that mask's properties dialog.
        LayerColorOverlayPropertiesRole,

        // ImageStudio: whether the item is a group (shown with a folder icon)
        IsGroupRole,

        // ImageStudio: "artboard" or "frame" for those special groups, else empty
        GroupKindRole,

        // ImageStudio: whether the item is a layer whose layer mask is shown
        // on the layer's own row (see inlineMaskOf()); the mask has no row
        InlineMaskRole,

        // ImageStudio: true when the layer's inline mask is the active node.
        // Setting it to true activates the mask, false activates the layer.
        InlineMaskActiveRole,

        // ImageStudio: the thumbnail (QImage) of the layer's inline mask
        InlineMaskThumbnailRole,

        // ImageStudio: the layer style's effects for the stack under the
        // layer's row, a QVariantList of QVariantMap {key, name, enabled}
        // (see KisLayerEffectsList). Empty when the layer has no effects.
        LayerEffectsRole,

        // ImageStudio: whether the layer style as a whole is on (the eye of
        // the "Effects" row). Settable.
        LayerEffectsEnabledRole,

        // ImageStudio: set with QVariantMap {key, enabled} to switch one
        // effect on or off (the eye of an effect row)
        LayerEffectEnabledRole,

        // ImageStudio: whether the effects stack under the layer is open
        // (the fx chevron). Open by default. Settable.
        LayerEffectsExpandedRole,

        // ImageStudio: for an adjustment layer, its Photoshop-style filter id
        // (QString, e.g. "perchannel"); the row draws the adjustment's icon
        // in place of a thumbnail. Empty for other layers.
        AdjustmentFilterIdRole,

        // ImageStudio: true for a type layer (a vector layer holding one
        // text); the row draws a "T" in place of a thumbnail
        TypeLayerRole,

        // ImageStudio: for a shape layer (vector layer of filled / stroked
        // paths) its fill colour (QColor, invalid for no fill); not set for
        // other layers. The row draws the colour with a shape badge.
        ShapeLayerFillRole,

        // ImageStudio: whether the layer and its inline mask are linked (the
        // chain icon between their thumbnails). Settable, undoable.
        InlineMaskLinkedRole,

        // ImageStudio: whether the layer's inline mask is switched on; a
        // disabled mask is drawn with a red X
        InlineMaskEnabledRole,

        // ImageStudio: 1 for an Embedded Object, 2 for a linked one (a file
        // layer), 0 otherwise; the thumbnail gets a box or chain badge
        EmbeddedObjectRole,

        /// This is to ensure that we can extend the data role in the future, since it's not possible to add a role after BeginThumbnailRole (due to "Hack")
        ReservedRole = Qt::UserRole + 99,

        /**
         * For values of BeginThumbnailRole or higher, a thumbnail of the layer of which neither dimension
         * is larger than (int) value - (int) BeginThumbnailRole.
         * This is a hack to work around the fact that Interview doesn't have a nice way to
         * request thumbnails of arbitrary size.
         */
        BeginThumbnailRole
    };

public: // from QAbstractItemModel

    explicit KisNodeModel(QObject * parent, int clonedColumns = 0);
    ~KisNodeModel() override;

    void setDummiesFacade(KisDummiesFacadeBase *dummiesFacade,
                          KisImageWSP image,
                          KisShapeController *shapeController,
                          KisSelectionActionsAdapter *selectionActionsAdapter,
                          KisNodeManager *nodeManager);
    void setIdleTaskManager(KisIdleTasksManager *idleTasksManager);
    KisNodeSP nodeFromIndex(const QModelIndex &index) const;
    QModelIndex indexFromNode(KisNodeSP node) const;

    bool showGlobalSelection() const;
    void setPreferredThumnalSize(int preferredSize) const;

    /**
     * ImageStudio: the layer mask shown on a layer's own row, as in the
     * classic editor: the layer's first transparency mask. Returns null for
     * nodes that are not layers or have no such mask.
     */
    static KisNodeSP inlineMaskOf(KisNodeSP node);
    /// Whether \p node is the inline mask of its parent layer (it has no row)
    static bool isInlineMask(KisNodeSP node);

public Q_SLOTS:
    void setShowGlobalSelection(bool value);

public:

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QModelIndex index(int row, int column, const QModelIndex &parent = QModelIndex()) const override;
    QModelIndex parent(const QModelIndex &index) const override;
    QModelIndex sibling(int row, int column, const QModelIndex &idx) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;
    bool setData(const QModelIndex &index, const QVariant &value, int role = Qt::EditRole) override;
    /// ImageStudio: names of the custom roles, so scripts (the CI speed test)
    /// can drive the Layers panel model without hard-coding role numbers
    QHash<int, QByteArray> roleNames() const override;
    QStringList mimeTypes() const override;
    QMimeData* mimeData(const QModelIndexList & indexes) const override;
    bool dropMimeData(const QMimeData * data, Qt::DropAction action, int row, int column, const QModelIndex & parent) override;
    bool canDropMimeData(const QMimeData *data, Qt::DropAction action, int row, int column, const QModelIndex &parent) const override;
    Qt::DropActions supportedDragActions() const override;
    Qt::DropActions supportedDropActions() const override;
    bool hasDummiesFacade();

    static bool belongsToIsolatedGroup(KisImageSP image, KisNodeSP node, KisDummiesFacadeBase *dummiesFacade);

Q_SIGNALS:

    void toggleIsolateActiveNode();
    void sigBeforeBeginRemoveRows(const QModelIndex &parent, int start, int end);

protected Q_SLOTS:
    void slotBeginInsertDummy(KisNodeDummy *parent, int index, const QString &metaObjectType);
    void slotEndInsertDummy(KisNodeDummy *dummy);
    void slotBeginRemoveDummy(KisNodeDummy *dummy);
    void slotEndRemoveDummy();
    void slotDummyChanged(KisNodeDummy *dummy);

    void slotIsolatedModeChanged();

    void slotNodeDisplayModeChanged(bool showRootNode, bool showGlobalSelectionMask);

    void processUpdateQueue();
    void progressPercentageChanged(int, const KisNodeSP);

    void slotLayerThumbnailUpdated(KisNodeSP node);

protected:
    virtual KisModelIndexConverterBase *createIndexConverter();
    KisModelIndexConverterBase *indexConverter() const;
    KisDummiesFacadeBase *dummiesFacade() const;

private:
    friend class KisModelIndexConverter;
    friend class KisModelIndexConverterShowAll;

    void connectDummy(KisNodeDummy *dummy, bool needConnect);
    void connectDummies(KisNodeDummy *dummy, bool needConnect);

    void resetIndexConverter();

    void regenerateItems(KisNodeDummy *dummy);
    bool belongsToIsolatedGroup(KisNodeSP node) const;

	void setDropEnabled(const QMimeData *data);
	void updateDropEnabled(const QList<KisNodeSP> &nodes, QModelIndex parent = QModelIndex());
    
private:

    struct Private;
    Private * const m_d;
};

#endif
