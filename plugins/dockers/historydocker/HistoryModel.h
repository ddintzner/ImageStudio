/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef HISTORY_MODEL_H
#define HISTORY_MODEL_H

#include <QAbstractListModel>
#include <QHash>
#include <QImage>
#include <QPointer>
#include <QSharedPointer>
#include <QUuid>

class KisDocument;
class KisCanvas2;
class KUndo2QStack;
class KUndo2Command;

/**
 * ImageStudio: the model behind the Photoshop-style History panel.
 *
 * Rows are the document's snapshots first, then its states: the state the
 * document started from ("Open", "New" or "Duplicate State") followed by one
 * row per command on the undo stack. Each state row maps to an undo stack
 * index (row of the first state = index 0).
 *
 * A snapshot remembers where it was taken on the undo stack, so going to it
 * keeps every step (like Photoshop). It also keeps a copy of the document,
 * used when that place is gone from the stack (the steps after it were
 * replaced, trimmed by the step limit, or cleared).
 */
class HistoryModel : public QAbstractListModel
{
    Q_OBJECT
public:
    enum Roles {
        IsSnapshotRole = Qt::UserRole + 1,
        IsCurrentRole,       ///< the state the image is in (white marker)
        IsDimmedRole,        ///< a state after the current one
        IsSourceRole,        ///< the History Brush source
        IconKindRole,        ///< HistoryModel::IconKind of a state row
        SeparatorAboveRole,  ///< first state row, below the snapshots
    };

    enum IconKind {
        IconDocument, IconLayer, IconBrush, IconTransform, IconMove, IconEffects,
        IconMarquee, IconLasso, IconWand, IconFill, IconGradient, IconType, IconShape,
        IconPen, IconCrop, IconEraser, IconStamp
    };

    struct Snapshot {
        QString name;
        QImage thumbnail;
        bool initial {false};           ///< the document as it opened
        quint64 serial {0};             ///< command serial at the snapshot (0 = start of the stack)
        quint64 baseGeneration {0};     ///< stack generation, for serial 0
        bool merged {false};            ///< From: Merged Layers
        QUuid layer;                    ///< From: Current Layer
        QSharedPointer<KisDocument> copy;
    };

    explicit HistoryModel(QObject *parent = nullptr);
    ~HistoryModel() override;

    void setCanvas(KisCanvas2 *canvas);
    KisCanvas2 *canvas() const;
    KUndo2QStack *stack() const;

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;

    int snapshotCount() const;
    bool isSnapshotRow(int row) const;
    /// undo stack index of a state row, -1 for snapshot rows
    int stackIndexOfRow(int row) const;
    int rowOfStackIndex(int index) const;
    /// the row the panel shows as current (a snapshot or a state)
    int currentRow() const;
    QString rowName(int row) const;

    /// go to the snapshot or state in \p row
    void activateRow(int row);
    /// make the snapshot or state in \p row the History Brush source
    void setSourceRow(int row);

    enum SnapshotFrom { FullDocument, MergedLayers, CurrentLayer };
    /// adds a snapshot of the current state; returns false when the image
    /// could not be copied (busy)
    bool createSnapshot(const QString &name, SnapshotFrom from);
    QString nextSnapshotName() const;
    void renameSnapshot(int row, const QString &name);
    /// deletes a snapshot row, or the state in a state row and all after it
    void deleteRow(int row);
    /// drops all states, keeps the image (cannot be undone)
    void clearHistory();
    /// a new document with the image of \p row; returns it or null
    KisDocument *createDocumentFromRow(int row);

    /// the first snapshot of a document that has none yet (when it opens)
    void ensureInitialSnapshot();

private Q_SLOTS:
    void slotStackChanged();
    void slotDocumentDestroyed(QObject *object);

private:
    struct Step {
        quint64 serial {0};
        QString name;
        int icon {IconDocument};
    };
    struct DocState {
        QHash<const KUndo2Command *, Step> steps;
        quint64 nextSerial {1};
        QList<Snapshot> snapshots;
        int selectedSnapshot {-1};
        int selectedSnapshotIndex {-1};   ///< stack index when it was selected
        int sourceSnapshot {0};           ///< -1: the source is a state
        quint64 sourceSerial {0};
        bool sourceIsState {false};
        int nextSnapshotNumber {1};
        QString firstStateName;
    };

    DocState *state() const;
    KisDocument *document() const;
    void syncSteps();
    Step stepFor(const KUndo2Command *command) const;
    int stackIndexOfSerial(quint64 serial) const;
    QImage thumbnailOf(KisDocument *doc) const;
    void goToStackIndex(int index);

    QPointer<KisCanvas2> m_canvas;
    QPointer<KUndo2QStack> m_stack;
    QHash<KisDocument *, DocState *> m_docs;
    bool m_selfChange {false};
    int m_lastIndex {-1};
};

#endif
