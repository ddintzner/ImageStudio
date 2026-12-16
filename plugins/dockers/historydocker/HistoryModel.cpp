/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "HistoryModel.h"

#include <QFileInfo>
#include <QRegularExpression>
#include <limits>

#include <klocalizedstring.h>
#include <kundo2stack.h>
#include <kundo2command.h>
#include <KoToolManager.h>

#include <KisDocument.h>
#include <KisView.h>
#include <KisViewManager.h>
#include <KisImageBarrierLock.h>
#include <KisHistorySnapshot.h>
#include <kis_canvas2.h>
#include <kis_image.h>
#include <kis_node.h>
#include <kis_paint_device.h>
#include <kis_image_signal_router.h>

namespace
{
constexpr quint64 UNREACHABLE = std::numeric_limits<quint64>::max();

struct NameAndIcon {
    QString name;
    int icon;
};

// Photoshop names its painting steps after the tool, so strokes are named
// by the tool that was active when they were made.
NameAndIcon toolStepName(const QString &toolId)
{
    static const QHash<QString, NameAndIcon> tools = {
        {QStringLiteral("KritaShape/KisToolBrush"), {i18n("Brush Tool"), HistoryModel::IconBrush}},
        {QStringLiteral("KritaShape/KisToolDyna"), {i18n("Brush Tool"), HistoryModel::IconBrush}},
        {QStringLiteral("KritaShape/KisToolMultiBrush"), {i18n("Brush Tool"), HistoryModel::IconBrush}},
        {QStringLiteral("ImageStudioPencilTool"), {i18n("Pencil"), HistoryModel::IconBrush}},
        {QStringLiteral("ImageStudioEraserTool"), {i18n("Eraser"), HistoryModel::IconEraser}},
        {QStringLiteral("ImageStudioMagicEraserTool"), {i18n("Magic Eraser"), HistoryModel::IconEraser}},
        {QStringLiteral("ImageStudioColorReplacementTool"), {i18n("Color Replacement"), HistoryModel::IconBrush}},
        {QStringLiteral("ImageStudioMixerBrushTool"), {i18n("Mixer Brush"), HistoryModel::IconBrush}},
        {QStringLiteral("ImageStudioHistoryBrushTool"), {i18n("History Brush"), HistoryModel::IconBrush}},
        {QStringLiteral("ImageStudioCloneStampTool"), {i18n("Clone Stamp"), HistoryModel::IconStamp}},
        {QStringLiteral("ImageStudioPatternStampTool"), {i18n("Pattern Stamp"), HistoryModel::IconStamp}},
        {QStringLiteral("ImageStudioBlurTool"), {i18n("Blur Tool"), HistoryModel::IconBrush}},
        {QStringLiteral("ImageStudioSharpenTool"), {i18n("Sharpen Tool"), HistoryModel::IconBrush}},
        {QStringLiteral("ImageStudioSmudgeTool"), {i18n("Smudge Tool"), HistoryModel::IconBrush}},
        {QStringLiteral("ImageStudioDodgeTool"), {i18n("Dodge Tool"), HistoryModel::IconBrush}},
        {QStringLiteral("ImageStudioBurnTool"), {i18n("Burn Tool"), HistoryModel::IconBrush}},
        {QStringLiteral("ImageStudioSpongeTool"), {i18n("Sponge Tool"), HistoryModel::IconBrush}},
        {QStringLiteral("KritaShape/KisToolSmartPatch"), {i18n("Spot Healing Brush"), HistoryModel::IconBrush}},
        {QStringLiteral("KritaFill/KisToolFill"), {i18n("Paint Bucket"), HistoryModel::IconFill}},
        {QStringLiteral("KritaFill/KisToolGradient"), {i18n("Gradient"), HistoryModel::IconGradient}},
        {QStringLiteral("KisToolEncloseAndFill"), {i18n("Paint Bucket"), HistoryModel::IconFill}},
    };
    return tools.value(toolId, {QString(), HistoryModel::IconBrush});
}

// Krita's own step texts that the tool decides the name of
bool isToolStroke(const QString &text)
{
    static const QSet<QString> strokes = {
        QStringLiteral("Freehand Brush Stroke"), QStringLiteral("Straight Line Stroke"),
        QStringLiteral("Dynamic Brush Stroke"), QStringLiteral("Multibrush Stroke"),
        QStringLiteral("Flood Fill"), QStringLiteral("Gradient"), QStringLiteral("Magic Eraser"),
        QStringLiteral("Smart Patch"), QStringLiteral("Enclose and Fill"),
    };
    return strokes.contains(text);
}

// Krita step text -> the name Photoshop uses for the same step
NameAndIcon commandStepName(const QString &text)
{
    using M = HistoryModel;
    static const QHash<QString, NameAndIcon> names = {
        {QStringLiteral("Add Layer"), {i18n("New Layer"), M::IconLayer}},
        {QStringLiteral("Remove Layer"), {i18n("Delete Layer"), M::IconLayer}},
        {QStringLiteral("Remove Nodes"), {i18n("Delete Layer"), M::IconLayer}},
        {QStringLiteral("Duplicate Nodes"), {i18n("Duplicate Layer"), M::IconLayer}},
        {QStringLiteral("Duplicate Layers"), {i18n("Duplicate Layer"), M::IconLayer}},
        {QStringLiteral("Copy Nodes"), {i18n("Duplicate Layer"), M::IconLayer}},
        {QStringLiteral("Move Nodes"), {i18n("Layer Order"), M::IconLayer}},
        {QStringLiteral("Raise Nodes"), {i18n("Layer Order"), M::IconLayer}},
        {QStringLiteral("Lower Nodes"), {i18n("Layer Order"), M::IconLayer}},
        {QStringLiteral("Node Rename"), {i18n("Rename Layer"), M::IconLayer}},
        {QStringLiteral("Opacity Change"), {i18n("Opacity Change"), M::IconLayer}},
        {QStringLiteral("Set opacity"), {i18n("Opacity Change"), M::IconLayer}},
        {QStringLiteral("Composition Mode Change"), {i18n("Blending Change"), M::IconLayer}},
        {QStringLiteral("Property Changes"), {i18n("Layer Visibility"), M::IconDocument}},
        {QStringLiteral("Merge Down"), {i18n("Merge Down"), M::IconLayer}},
        {QStringLiteral("Merge Selected Nodes"), {i18n("Merge Layers"), M::IconLayer}},
        {QStringLiteral("Flatten Image"), {i18n("Flatten Image"), M::IconLayer}},
        {QStringLiteral("Flatten Layer"), {i18n("Flatten Layer"), M::IconLayer}},
        {QStringLiteral("New From Visible"), {i18n("Stamp Visible"), M::IconLayer}},
        {QStringLiteral("Quick Group"), {i18n("Group Layers"), M::IconLayer}},
        {QStringLiteral("Quick Ungroup"), {i18n("Ungroup Layers"), M::IconLayer}},
        {QStringLiteral("Quick Clipping Group"), {i18n("Create Clipping Mask"), M::IconLayer}},
        {QStringLiteral("Convert to a Paint Layer"), {i18n("Rasterize Layer"), M::IconLayer}},
        {QStringLiteral("Change Layer Style"), {i18n("Layer Style"), M::IconEffects}},
        {QStringLiteral("Paste Style"), {i18n("Paste Layer Style"), M::IconEffects}},
        {QStringLiteral("Apply Layer Mask"), {i18n("Apply Layer Mask"), M::IconLayer}},
        {QStringLiteral("Link Layer Mask"), {i18n("Link Layer Mask"), M::IconLayer}},
        {QStringLiteral("Unlink Layer Mask"), {i18n("Unlink Layer Mask"), M::IconLayer}},
        {QStringLiteral("Move"), {i18n("Move"), M::IconMove}},
        {QStringLiteral("Move Layer"), {i18n("Move"), M::IconMove}},
        {QStringLiteral("Move Selection"), {i18n("Move Selection"), M::IconMove}},
        {QStringLiteral("Nudge"), {i18n("Nudge"), M::IconMove}},
        {QStringLiteral("Transform"), {i18n("Free Transform"), M::IconTransform}},
        {QStringLiteral("Transform Layer"), {i18n("Free Transform"), M::IconTransform}},
        {QStringLiteral("Select All"), {i18n("Select All"), M::IconMarquee}},
        {QStringLiteral("Deselect"), {i18n("Deselect"), M::IconDocument}},
        {QStringLiteral("Reselect"), {i18n("Reselect"), M::IconMarquee}},
        {QStringLiteral("Invert Selection"), {i18n("Select Inverse"), M::IconMarquee}},
        {QStringLiteral("Select Rectangle"), {i18n("Rectangular Marquee"), M::IconMarquee}},
        {QStringLiteral("Select Ellipse"), {i18n("Elliptical Marquee"), M::IconMarquee}},
        {QStringLiteral("Select Single Row"), {i18n("Single Row Marquee"), M::IconMarquee}},
        {QStringLiteral("Select Single Column"), {i18n("Single Column Marquee"), M::IconMarquee}},
        {QStringLiteral("Freehand Selection"), {i18n("Lasso"), M::IconLasso}},
        {QStringLiteral("Select Polygon"), {i18n("Polygonal Lasso"), M::IconLasso}},
        {QStringLiteral("Magnetic Selection"), {i18n("Magnetic Lasso"), M::IconLasso}},
        {QStringLiteral("Select by Bezier Curve"), {i18n("Lasso"), M::IconLasso}},
        {QStringLiteral("Select Contiguous Area"), {i18n("Magic Wand"), M::IconWand}},
        {QStringLiteral("Select Similar Color"), {i18n("Similar"), M::IconWand}},
        {QStringLiteral("Quick Selection"), {i18n("Quick Selection"), M::IconWand}},
        {QStringLiteral("Object Selection"), {i18n("Object Selection"), M::IconWand}},
        {QStringLiteral("Grow Selection"), {i18n("Expand"), M::IconMarquee}},
        {QStringLiteral("Shrink Selection"), {i18n("Contract"), M::IconMarquee}},
        {QStringLiteral("Feather Selection"), {i18n("Feather"), M::IconMarquee}},
        {QStringLiteral("Border Selection"), {i18n("Border"), M::IconMarquee}},
        {QStringLiteral("Smooth Selection"), {i18n("Smooth"), M::IconMarquee}},
        {QStringLiteral("Load Selection"), {i18n("Load Selection"), M::IconMarquee}},
        {QStringLiteral("Save Selection"), {i18n("Save Selection"), M::IconDocument}},
        {QStringLiteral("Load Channel as Selection"), {i18n("Load Selection"), M::IconMarquee}},
        {QStringLiteral("Load Path as Selection"), {i18n("Load Selection"), M::IconMarquee}},
        {QStringLiteral("Select and Mask"), {i18n("Select and Mask"), M::IconMarquee}},
        {QStringLiteral("Cut"), {i18n("Cut Pixels"), M::IconDocument}},
        {QStringLiteral("Copy"), {i18n("Copy Pixels"), M::IconDocument}},
        {QStringLiteral("Paste"), {i18n("Paste"), M::IconLayer}},
        {QStringLiteral("Paste Into"), {i18n("Paste Into"), M::IconLayer}},
        {QStringLiteral("Clear"), {i18n("Clear"), M::IconDocument}},
        {QStringLiteral("Fill"), {i18n("Fill"), M::IconFill}},
        {QStringLiteral("Flood Fill Layer"), {i18n("Fill"), M::IconFill}},
        {QStringLiteral("Stroke Path"), {i18n("Stroke Path"), M::IconPen}},
        {QStringLiteral("Fill Path"), {i18n("Fill Path"), M::IconPen}},
        {QStringLiteral("Add Path"), {i18n("New Anchor Point"), M::IconPen}},
        {QStringLiteral("Drag Anchor Points"), {i18n("Drag Anchor Point"), M::IconPen}},
        {QStringLiteral("Delete Anchor Point"), {i18n("Delete Anchor Point"), M::IconPen}},
        {QStringLiteral("Add Anchor Point"), {i18n("Add Anchor Point"), M::IconPen}},
        {QStringLiteral("Convert Point"), {i18n("Convert Point"), M::IconPen}},
        {QStringLiteral("Draw Rectangle"), {i18n("Rectangle Tool"), M::IconShape}},
        {QStringLiteral("Draw Ellipse"), {i18n("Ellipse Tool"), M::IconShape}},
        {QStringLiteral("Draw Polygon"), {i18n("Polygon Tool"), M::IconShape}},
        {QStringLiteral("Draw Line"), {i18n("Line Tool"), M::IconShape}},
        {QStringLiteral("Draw Custom Shape"), {i18n("Custom Shape Tool"), M::IconShape}},
        {QStringLiteral("Insert Text"), {i18n("Type Tool"), M::IconType}},
        {QStringLiteral("Insert Rich Text"), {i18n("Type Tool"), M::IconType}},
        {QStringLiteral("Change Text Properties"), {i18n("Edit Type Layer"), M::IconType}},
        {QStringLiteral("Resize Image"), {i18n("Image Size"), M::IconDocument}},
        {QStringLiteral("Resize"), {i18n("Canvas Size"), M::IconDocument}},
        {QStringLiteral("Set Image Resolution"), {i18n("Image Size"), M::IconDocument}},
        {QStringLiteral("Crop Image"), {i18n("Crop"), M::IconCrop}},
        {QStringLiteral("Crop Layer"), {i18n("Crop"), M::IconCrop}},
        {QStringLiteral("Rotate"), {i18n("Rotate Canvas"), M::IconDocument}},
        {QStringLiteral("Shear"), {i18n("Skew"), M::IconTransform}},
        {QStringLiteral("Offset Image"), {i18n("Offset"), M::IconDocument}},
        {QStringLiteral("Mirror All Layers Horizontally"), {i18n("Flip Canvas Horizontal"), M::IconDocument}},
        {QStringLiteral("Mirror All Layers Vertically"), {i18n("Flip Canvas Vertical"), M::IconDocument}},
        {QStringLiteral("Add Guide"), {i18n("New Guide"), M::IconDocument}},
        {QStringLiteral("Edit Guides"), {i18n("Move Guide"), M::IconDocument}},
        {QStringLiteral("Remove Guide"), {i18n("Delete Guide"), M::IconDocument}},
        {QStringLiteral("Change Filter"), {i18n("Modify Adjustment Layer"), M::IconDocument}},
        {QStringLiteral("Colorize"), {i18n("Colorize"), M::IconDocument}},
    };
    return names.value(text, {QString(), M::IconDocument});
}
}

HistoryModel::HistoryModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

HistoryModel::~HistoryModel()
{
    qDeleteAll(m_docs);
}

KisCanvas2 *HistoryModel::canvas() const
{
    return m_canvas;
}

KUndo2QStack *HistoryModel::stack() const
{
    return m_stack;
}

KisDocument *HistoryModel::document() const
{
    return (m_canvas && m_canvas->imageView()) ? m_canvas->imageView()->document() : nullptr;
}

HistoryModel::DocState *HistoryModel::state() const
{
    return m_docs.value(document());
}

void HistoryModel::setCanvas(KisCanvas2 *canvas)
{
    beginResetModel();
    if (m_stack) {
        m_stack->disconnect(this);
    }
    m_canvas = canvas;
    m_stack = nullptr;
    m_lastIndex = -1;

    KisDocument *doc = document();
    if (doc) {
        m_stack = doc->undoStack();
        if (!m_docs.contains(doc)) {
            DocState *s = new DocState;
            const QString first = doc->property("imagestudioHistoryFirstState").toString();
            s->firstStateName = !first.isEmpty() ? first
                : (doc->path().isEmpty() ? i18n("New") : i18n("Open"));
            m_docs.insert(doc, s);
            connect(doc, &QObject::destroyed, this, &HistoryModel::slotDocumentDestroyed);
        }
    }
    if (m_stack) {
        connect(m_stack, &KUndo2QStack::indexChanged, this, &HistoryModel::slotStackChanged);
        connect(m_stack, &KUndo2QStack::cleanChanged, this, &HistoryModel::slotStackChanged);
        connect(m_stack, &QObject::destroyed, this, [this]() { setCanvas(nullptr); });
        syncSteps();
        m_lastIndex = m_stack->index();
    }
    endResetModel();
}

void HistoryModel::slotDocumentDestroyed(QObject *object)
{
    // the key is only compared, never used
    KisDocument *doc = static_cast<KisDocument *>(object);
    delete m_docs.take(doc);
}

void HistoryModel::syncSteps()
{
    DocState *s = state();
    if (!s || !m_stack) return;

    const int count = m_stack->count();
    QSet<const KUndo2Command *> alive;
    for (int i = 0; i < count; ++i) {
        const KUndo2Command *cmd = m_stack->command(i);
        alive.insert(cmd);
        if (s->steps.contains(cmd)) continue;

        Step step = stepFor(cmd);
        // only the step that was just made can be named after the active
        // tool; older ones (seen for the first time) keep Krita's text
        const bool justMade = (i == count - 1) && m_stack->index() == count && m_lastIndex >= 0;
        if (isToolStroke(cmd->text().toString())) {
            NameAndIcon tool = justMade ? toolStepName(KoToolManager::instance()->activeToolId()) : NameAndIcon{QString(), IconBrush};
            step.name = tool.name.isEmpty() ? i18n("Brush Tool") : tool.name;
            step.icon = tool.icon;
            if (cmd->text().toString() == QStringLiteral("Gradient")) { step.name = i18n("Gradient"); step.icon = IconGradient; }
            if (cmd->text().toString() == QStringLiteral("Magic Eraser")) { step.name = i18n("Magic Eraser"); step.icon = IconEraser; }
            if (cmd->text().toString() == QStringLiteral("Smart Patch")) { step.name = i18n("Spot Healing Brush"); step.icon = IconBrush; }
        }
        step.serial = s->nextSerial++;
        s->steps.insert(cmd, step);
    }
    for (auto it = s->steps.begin(); it != s->steps.end();) {
        if (!alive.contains(it.key())) it = s->steps.erase(it);
        else ++it;
    }
}

HistoryModel::Step HistoryModel::stepFor(const KUndo2Command *command) const
{
    Step step;
    const QString text = command->text().toString();
    NameAndIcon mapped = commandStepName(text);
    if (!mapped.name.isEmpty()) {
        step.name = mapped.name;
        step.icon = mapped.icon;
        return step;
    }
    // Photoshop names a filter step after the filter
    static const QRegularExpression filter(QStringLiteral("^Filter \"(.+)\"$"));
    QRegularExpressionMatch m = filter.match(text);
    if (m.hasMatch()) {
        step.name = m.captured(1).remove(QStringLiteral("...")).remove(QChar(0x2026)).trimmed();
        step.icon = IconDocument;
        return step;
    }
    step.name = text;
    step.icon = IconDocument;
    return step;
}

void HistoryModel::slotStackChanged()
{
    DocState *s = state();
    if (!s || !m_stack) return;

    if (!m_selfChange && s->selectedSnapshot >= 0 && m_stack->index() != s->selectedSnapshotIndex) {
        s->selectedSnapshot = -1;
    }
    syncSteps();
    m_lastIndex = m_stack->index();
    beginResetModel();
    endResetModel();
}

int HistoryModel::snapshotCount() const
{
    DocState *s = state();
    return s ? s->snapshots.size() : 0;
}

bool HistoryModel::isSnapshotRow(int row) const
{
    return row >= 0 && row < snapshotCount();
}

int HistoryModel::stackIndexOfRow(int row) const
{
    if (!m_stack || row < snapshotCount()) return -1;
    const int index = row - snapshotCount();
    return index <= m_stack->count() ? index : -1;
}

int HistoryModel::rowOfStackIndex(int index) const
{
    return snapshotCount() + index;
}

int HistoryModel::currentRow() const
{
    DocState *s = state();
    if (!s || !m_stack) return -1;
    if (s->selectedSnapshot >= 0) return s->selectedSnapshot;
    return rowOfStackIndex(m_stack->index());
}

int HistoryModel::stackIndexOfSerial(quint64 serial) const
{
    DocState *s = state();
    if (!s || !m_stack) return -1;
    for (int i = 0; i < m_stack->count(); ++i) {
        auto it = s->steps.constFind(m_stack->command(i));
        if (it != s->steps.constEnd() && it->serial == serial) return i + 1;
    }
    return -1;
}

int HistoryModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid() || !m_stack || !state()) return 0;
    return snapshotCount() + m_stack->count() + 1;
}

Qt::ItemFlags HistoryModel::flags(const QModelIndex &index) const
{
    Qt::ItemFlags f = QAbstractListModel::flags(index) | Qt::ItemIsDragEnabled;
    if (isSnapshotRow(index.row())) f |= Qt::ItemIsEditable;
    return f;
}

QString HistoryModel::rowName(int row) const
{
    DocState *s = state();
    if (!s || !m_stack) return QString();
    if (isSnapshotRow(row)) return s->snapshots[row].name;
    const int index = stackIndexOfRow(row);
    if (index < 0) return QString();
    if (index == 0) return s->firstStateName;
    return s->steps.value(m_stack->command(index - 1)).name;
}

QVariant HistoryModel::data(const QModelIndex &index, int role) const
{
    DocState *s = state();
    if (!s || !m_stack || !index.isValid() || index.row() >= rowCount()) return QVariant();
    const int row = index.row();

    if (isSnapshotRow(row)) {
        const Snapshot &snap = s->snapshots[row];
        switch (role) {
        case Qt::DisplayRole:
        case Qt::EditRole:
            return snap.name;
        case Qt::DecorationRole:
            return snap.thumbnail;
        case IsSnapshotRole:
            return true;
        case IsCurrentRole:
            return s->selectedSnapshot == row;
        case IsDimmedRole:
            return false;
        case IsSourceRole:
            return !s->sourceIsState && s->sourceSnapshot == row;
        case SeparatorAboveRole:
            return false;
        }
        return QVariant();
    }

    const int stackIndex = stackIndexOfRow(row);
    switch (role) {
    case Qt::DisplayRole:
        return rowName(row);
    case Qt::ToolTipRole:
        return stackIndex > 0 ? m_stack->command(stackIndex - 1)->text().toString() : QVariant();
    case IsSnapshotRole:
        return false;
    case IsCurrentRole:
        return s->selectedSnapshot < 0 && stackIndex == m_stack->index();
    case IsDimmedRole:
        return stackIndex > m_stack->index();
    case IsSourceRole: {
        if (!s->sourceIsState) return false;
        const quint64 serial = stackIndex == 0 ? 0 : s->steps.value(m_stack->command(stackIndex - 1)).serial;
        return serial == s->sourceSerial;
    }
    case IconKindRole:
        return stackIndex == 0 ? int(IconDocument) : s->steps.value(m_stack->command(stackIndex - 1)).icon;
    case SeparatorAboveRole:
        return stackIndex == 0 && !s->snapshots.isEmpty();
    }
    return QVariant();
}

void HistoryModel::goToStackIndex(int index)
{
    if (!m_stack || index < 0 || index > m_stack->count()) return;
    m_selfChange = true;
    m_stack->setIndex(index);
    m_selfChange = false;
}

void HistoryModel::activateRow(int row)
{
    DocState *s = state();
    KisDocument *doc = document();
    if (!s || !m_stack || !doc) return;

    if (!isSnapshotRow(row)) {
        const int index = stackIndexOfRow(row);
        if (index < 0) return;
        s->selectedSnapshot = -1;
        if (index == m_stack->index()) {
            beginResetModel();
            endResetModel();
        } else {
            goToStackIndex(index);
        }
        return;
    }

    Snapshot &snap = s->snapshots[row];
    int target = -1;
    if (snap.serial == 0) {
        if (snap.baseGeneration == m_stack->baseGeneration()) target = 0;
    } else {
        target = stackIndexOfSerial(snap.serial);
    }

    if (target >= 0) {
        // the place is still on the stack: go there and keep every step
        s->selectedSnapshot = row;
        s->selectedSnapshotIndex = target;
        if (target == m_stack->index()) {
            beginResetModel();
            endResetModel();
        } else {
            goToStackIndex(target);
        }
        return;
    }

    if (!snap.copy) return;

    // the steps that led there are gone: bring back the saved copy. This
    // clears the steps, so every other snapshot falls back to its copy too.
    m_selfChange = true;
    doc->copyFromDocument(*snap.copy);
    doc->image()->signalRouter()->emitNotification(ComplexNodeReselectionSignal(doc->preActivatedNode(), {}));
    m_selfChange = false;

    for (Snapshot &other : s->snapshots) {
        if (other.serial == 0) other.baseGeneration = UNREACHABLE;
    }
    snap.serial = 0;
    snap.baseGeneration = m_stack->baseGeneration();
    s->selectedSnapshot = row;
    s->selectedSnapshotIndex = 0;
    syncSteps();
    beginResetModel();
    endResetModel();
}

void HistoryModel::setSourceRow(int row)
{
    DocState *s = state();
    KisDocument *doc = document();
    if (!s || !m_stack || !doc) return;
    KisImageSP image = doc->image();

    if (isSnapshotRow(row)) {
        const Snapshot &snap = s->snapshots[row];
        if (!snap.copy || !snap.copy->image()) return;
        KisHistorySnapshot::captureFrom(image, snap.copy->image(), snap.merged, snap.layer);
        s->sourceIsState = false;
        s->sourceSnapshot = row;
    } else {
        const int index = stackIndexOfRow(row);
        if (index < 0) return;
        const int back = m_stack->index();
        if (index != back) {
            goToStackIndex(index);
        }
        image->waitForDone();
        image->barrierLock(true);
        KisHistorySnapshot::capture(image);
        image->unlock();
        if (index != back) {
            goToStackIndex(back);
            image->waitForDone();
        }
        s->sourceIsState = true;
        s->sourceSnapshot = -1;
        s->sourceSerial = index == 0 ? 0 : s->steps.value(m_stack->command(index - 1)).serial;
    }
    Q_EMIT dataChanged(this->index(0), this->index(rowCount() - 1));
}

QImage HistoryModel::thumbnailOf(KisDocument *doc) const
{
    if (!doc || !doc->image()) return QImage();
    KisImageSP image = doc->image();
    const QRect bounds = image->bounds();
    if (bounds.isEmpty()) return QImage();
    // room for 2x displays; the panel scales it into its box
    QSize size = bounds.size().scaled(QSize(96, 64), Qt::KeepAspectRatio);
    size = size.expandedTo(QSize(1, 1));
    return image->projection()->createThumbnailUncached(size.width(), size.height(), bounds);
}

QString HistoryModel::nextSnapshotName() const
{
    DocState *s = state();
    return i18nc("snapshot names, e.g. \"Snapshot 1\"", "Snapshot %1", s ? s->nextSnapshotNumber : 1);
}

bool HistoryModel::createSnapshot(const QString &name, SnapshotFrom from)
{
    DocState *s = state();
    KisDocument *doc = document();
    if (!s || !m_stack || !doc) return false;

    QSharedPointer<KisDocument> copy(doc->lockAndCreateSnapshot());
    if (!copy) return false;

    Snapshot snap;
    snap.name = name.isEmpty() ? nextSnapshotName() : name;
    snap.merged = from == MergedLayers;
    if (from == CurrentLayer && m_canvas && m_canvas->viewManager() && m_canvas->viewManager()->activeNode()) {
        snap.layer = m_canvas->viewManager()->activeNode()->uuid();
    }
    if (s->selectedSnapshot >= 0) {
        // a snapshot of a snapshot keeps the same place
        const Snapshot &selected = s->snapshots[s->selectedSnapshot];
        snap.serial = selected.serial;
        snap.baseGeneration = selected.baseGeneration;
    } else {
        const int index = m_stack->index();
        snap.serial = index == 0 ? 0 : s->steps.value(m_stack->command(index - 1)).serial;
        snap.baseGeneration = m_stack->baseGeneration();
    }
    snap.copy = copy;
    snap.thumbnail = thumbnailOf(copy.data());
    if (name.isEmpty() || name == nextSnapshotName()) {
        s->nextSnapshotNumber++;
    }

    const int row = s->snapshots.size();
    // the state rows move down by one, and the first gets the separator
    beginResetModel();
    s->snapshots.append(snap);
    if (s->selectedSnapshot >= 0 && s->selectedSnapshot >= row) s->selectedSnapshot++;
    endResetModel();
    return true;
}

void HistoryModel::ensureInitialSnapshot()
{
    DocState *s = state();
    KisDocument *doc = document();
    if (!s || !m_stack || !doc || !s->snapshots.isEmpty()) return;
    if (m_stack->count() > 0 || doc->property("imagestudioHistoryFirstDone").toBool()) return;
    doc->setProperty("imagestudioHistoryFirstDone", true);

    QSharedPointer<KisDocument> copy(doc->lockAndCreateSnapshot());
    if (!copy) return;

    Snapshot snap;
    snap.initial = true;
    QString name = QFileInfo(doc->path()).fileName();
    if (name.isEmpty()) name = doc->caption();
    if (name.isEmpty()) name = i18n("Untitled");
    snap.name = name;
    snap.serial = 0;
    snap.baseGeneration = m_stack->baseGeneration();
    snap.copy = copy;
    snap.thumbnail = thumbnailOf(copy.data());

    beginResetModel();
    s->snapshots.prepend(snap);
    s->sourceIsState = false;
    s->sourceSnapshot = 0;
    endResetModel();
}

void HistoryModel::renameSnapshot(int row, const QString &name)
{
    DocState *s = state();
    if (!s || !isSnapshotRow(row) || name.trimmed().isEmpty()) return;
    s->snapshots[row].name = name.trimmed();
    Q_EMIT dataChanged(index(row), index(row));
}

void HistoryModel::deleteRow(int row)
{
    DocState *s = state();
    if (!s || !m_stack) return;

    if (isSnapshotRow(row)) {
        beginResetModel();
        s->snapshots.removeAt(row);
        if (s->selectedSnapshot == row) s->selectedSnapshot = -1;
        else if (s->selectedSnapshot > row) s->selectedSnapshot--;
        if (!s->sourceIsState) {
            if (s->sourceSnapshot == row) {
                // like Photoshop, the source moves to the first state
                s->sourceIsState = true;
                s->sourceSnapshot = -1;
                s->sourceSerial = 0;
            } else if (s->sourceSnapshot > row) {
                s->sourceSnapshot--;
            }
        }
        endResetModel();
        return;
    }

    const int index = stackIndexOfRow(row);
    if (index <= 0) return;   // the first state can't be deleted
    s->selectedSnapshot = -1;
    goToStackIndex(index - 1);
    if (KisDocument *doc = document()) doc->image()->waitForDone();
    m_stack->purgeRedoState();
    syncSteps();
    beginResetModel();
    endResetModel();
}

void HistoryModel::clearHistory()
{
    KisDocument *doc = document();
    if (!m_stack || !doc) return;
    doc->image()->waitForDone();
    m_stack->clear();
    if (DocState *s = state()) s->selectedSnapshot = -1;
    syncSteps();
    beginResetModel();
    endResetModel();
}

KisDocument *HistoryModel::createDocumentFromRow(int row)
{
    DocState *s = state();
    KisDocument *doc = document();
    if (!s || !doc) return nullptr;

    KisDocument *source = doc;
    if (isSnapshotRow(row)) {
        if (s->selectedSnapshot != row) source = s->snapshots[row].copy.data();
    } else if (stackIndexOfRow(row) != m_stack->index() || s->selectedSnapshot >= 0) {
        activateRow(row);
    }
    if (!source || !source->image()) return nullptr;

    if (m_canvas && m_canvas->viewManager()
        && !m_canvas->viewManager()->blockUntilOperationsFinished(source->image())) {
        return nullptr;
    }
    KisDocument *copy = nullptr;
    {
        KisImageReadOnlyBarrierLock l(source->image());
        copy = source->clone(true);
    }
    return copy;
}
