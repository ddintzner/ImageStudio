/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisEmbeddedObjectActions.h"

#include <QApplication>
#include <QFile>
#include <QFileInfo>
#include <QMessageBox>
#include <QScopedPointer>
#include <QStandardPaths>
#include <QTimer>

#include <klocalizedstring.h>
#include <kundo2magicstring.h>

#include <KoFileDialog.h>
#include <KisDocument.h>
#include <KisImportExportManager.h>
#include <KisMainWindow.h>
#include <KisMimeDatabase.h>
#include <KisPart.h>
#include <KisViewManager.h>
#include <kis_abstract_projection_plane.h>
#include <kis_group_layer.h>
#include <kis_image.h>
#include <kis_layer.h>
#include <kis_layer_utils.h>
#include <kis_mimedata.h>
#include <kis_node_commands_adapter.h>
#include <kis_node_manager.h>
#include <kis_paint_device.h>
#include <kis_shape_controller.h>

#include "KisEmbeddedObjectLayer.h"

namespace {

/// the nearest sibling above \p node that is not in \p removed (or null = top)
KisNodeSP firstSurvivingSiblingAbove(KisNodeSP node, const KisNodeList &removed)
{
    KisNodeSP above = node->prevSibling();
    while (above && removed.contains(above)) {
        above = above->prevSibling();
    }
    return above;
}

KisNodeList convertibleNodes(KisViewManager *view)
{
    if (!view || !view->nodeManager()) return KisNodeList();
    KisNodeList nodes = view->nodeManager()->selectedNodes();
    if (nodes.isEmpty() && view->activeNode()) {
        nodes << view->activeNode();
    }
    KisNodeList layers;
    Q_FOREACH (KisNodeSP node, nodes) {
        if (node && node->inherits("KisLayer") && node->parent()) {
            layers << node;
        }
    }
    // bottom to top, without children of selected groups
    return KisLayerUtils::sortAndFilterMergeableInternalNodes(layers);
}

QRect visibleBounds(KisNodeSP node)
{
    QRect rc = node->exactBounds();
    if (KisLayer *layer = qobject_cast<KisLayer *>(node.data())) {
        rc |= layer->projectionPlane()->tightUserVisibleBounds();
    }
    return rc;
}

} // namespace

namespace KisEmbeddedObjectActions {

KisEmbeddedObjectLayer *activeObject(KisViewManager *view)
{
    KisNodeSP node = view ? view->activeNode() : KisNodeSP();
    return dynamic_cast<KisEmbeddedObjectLayer *>(node.data());
}

bool canConvert(KisViewManager *view)
{
    return !convertibleNodes(view).isEmpty();
}

void convertToEmbeddedObject(KisViewManager *view)
{
    KisImageSP image = view ? KisImageSP(view->image()) : KisImageSP();
    if (!image) return;

    const KisNodeList nodes = convertibleNodes(view);
    if (nodes.isEmpty()) return;
    if (!view->nodeManager()->canModifyLayers(nodes)) return;

    image->waitForDone();

    // the contents canvas is the union of what the layers show, as in the
    // classic editor (not the whole document)
    QRect bounds;
    Q_FOREACH (KisNodeSP node, nodes) {
        bounds |= visibleBounds(node);
    }
    bounds &= QRect(QPoint(-image->width() * 4, -image->height() * 4), image->size() * 9);
    if (bounds.isEmpty()) {
        bounds = image->bounds();
    }

    KisNodeSP top = nodes.last();
    const QString name = top->name();

    QScopedPointer<KisDocument> doc(KisPart::instance()->createDocument());
    KisImageSP dst = new KisImage(doc->createUndoStore(),
                                  image->width(), image->height(),
                                  image->projection()->compositionSourceColorSpace(),
                                  name);
    dst->setResolution(image->xRes(), image->yRes());
    doc->setFileBatchMode(true);
    doc->setCurrentImage(dst);
    Q_FOREACH (KisNodeSP node, nodes) {
        KisNodeSP copy = node->clone();
        dst->addNode(copy);
    }
    dst->initialRefreshGraph();
    dst->cropImage(bounds);
    dst->waitForDone();

    const QString id = KisEmbeddedObjectLayer::newContentsId();
    const QString path = KisEmbeddedObjectLayer::contentsFolder(id) + QLatin1Char('/')
            + KisEmbeddedObjectLayer::safeFileName(name, QStringLiteral("kra"));

    if (!doc->exportDocumentSync(path, "application/x-krita")) {
        QMessageBox::warning(view->mainWindow(), i18n("ImageStudio"),
                             i18n("Could not complete the Convert to Embedded Object command.\n%1", doc->errorMessage()));
        return;
    }
    doc->setCurrentImage(0);

    KisEmbeddedObjectLayer *object = new KisEmbeddedObjectLayer(image, id, path, name, OPACITY_OPAQUE_U8);
    object->setX(bounds.x());
    object->setY(bounds.y());

    KisNodeSP parent = top->parent();
    KisNodeSP above = firstSurvivingSiblingAbove(top, nodes);

    KisNodeCommandsAdapter adapter(view);
    adapter.beginMacro(kundo2_i18n("Convert to Embedded Object"));
    Q_FOREACH (KisNodeSP node, nodes) {
        adapter.removeNode(node);
    }
    if (above) {
        adapter.addNode(object, parent, above);
    } else {
        adapter.addNode(object, parent, parent->lastChild());
    }
    adapter.endMacro();

}

void newObjectViaCopy(KisViewManager *view)
{
    KisEmbeddedObjectLayer *source = activeObject(view);
    KisImageSP image = view ? KisImageSP(view->image()) : KisImageSP();
    if (!source || !image) return;

    const QString id = KisEmbeddedObjectLayer::newContentsId();
    const QString path = KisEmbeddedObjectLayer::storeContentsFile(id, source->contentsPath());
    if (path.isEmpty()) return;

    KisNodeSP copyNode = source->clone();
    KisEmbeddedObjectLayer *copy = dynamic_cast<KisEmbeddedObjectLayer *>(copyNode.data());
    KIS_SAFE_ASSERT_RECOVER_RETURN(copy);
    copy->setContents(id, path);
    copy->setName(i18nc("name of a duplicated layer", "%1 copy", source->name()));

    KisNodeCommandsAdapter adapter(view);
    adapter.addNode(copyNode, source->parent(), KisNodeSP(source));
}

void editContents(KisViewManager *view, KisNodeSP node)
{
    KisEmbeddedObjectLayer *object = node ? dynamic_cast<KisEmbeddedObjectLayer *>(node.data()) : activeObject(view);
    if (!object) return;
    object->editContents();
}

void exportContents(KisViewManager *view)
{
    KisEmbeddedObjectLayer *object = activeObject(view);
    if (!object) return;

    KoFileDialog dialog(view->mainWindow(), KoFileDialog::SaveFile, "ImageStudioExportContents");
    dialog.setCaption(i18n("Export Contents"));
    dialog.setDefaultDir(QStandardPaths::writableLocation(QStandardPaths::PicturesLocation)
                         + QLatin1Char('/') + object->contentsFileName());
    const QString suffix = QFileInfo(object->contentsFileName()).suffix();
    const QString mime = KisMimeDatabase::mimeTypeForSuffix(suffix);
    if (!mime.isEmpty()) {
        dialog.setMimeTypeFilters(QStringList() << mime);
    }
    QString target = dialog.filename();
    if (target.isEmpty()) return;
    if (QFileInfo(target).suffix().isEmpty() && !suffix.isEmpty()) {
        target += QLatin1Char('.') + suffix;
    }

    QFile::remove(target);
    if (!QFile::copy(object->contentsPath(), target)) {
        QMessageBox::warning(view->mainWindow(), i18n("ImageStudio"),
                             i18n("Could not export the contents to %1.", target));
    }
}

void replaceContents(KisViewManager *view)
{
    KisEmbeddedObjectLayer *object = activeObject(view);
    KisImageSP image = view ? KisImageSP(view->image()) : KisImageSP();
    if (!object || !image) return;

    KoFileDialog dialog(view->mainWindow(), KoFileDialog::OpenFile, "ImageStudioReplaceContents");
    dialog.setCaption(i18n("Replace File"));
    dialog.setMimeTypeFilters(KisImportExportManager::supportedMimeTypes(KisImportExportManager::Import));
    const QString file = dialog.filename();
    if (file.isEmpty()) return;

    // every copy sharing these contents gets the new file, like the classic editor
    const QString id = object->contentsId();
    const QString path = KisEmbeddedObjectLayer::storeContentsFile(id, file);
    if (path.isEmpty()) return;

    KisLayerUtils::recursiveApplyNodes(image->root(), [id, path] (KisNodeSP node) {
        KisEmbeddedObjectLayer *other = dynamic_cast<KisEmbeddedObjectLayer *>(node.data());
        if (other && other->contentsId() == id) {
            other->setContents(id, path);
        }
    });
    image->setModifiedWithoutUndo();
}

void convertToLayers(KisViewManager *view)
{
    KisEmbeddedObjectLayer *object = activeObject(view);
    KisImageSP image = view ? KisImageSP(view->image()) : KisImageSP();
    if (!object || !image) return;
    if (!view->nodeManager()->canModifyLayer(object)) return;

    QScopedPointer<KisDocument> doc(KisPart::instance()->createTemporaryDocument());
    doc->setFileBatchMode(true);
    if (!doc->openPath(object->contentsPath(), KisDocument::DontAddToRecent) || !doc->image()) {
        QMessageBox::warning(view->mainWindow(), i18n("ImageStudio"),
                             i18n("Could not read the contents of %1.", object->name()));
        return;
    }
    KisImageSP src = doc->image();
    src->waitForDone();

    KisNodeList srcNodes;
    for (KisNodeSP child = src->root()->firstChild(); child; child = child->nextSibling()) {
        srcNodes << child;
    }
    if (srcNodes.isEmpty()) return;

    QScopedPointer<QMimeData> mime(KisMimeData::mimeForLayers(srcNodes, src, true));
    KisShapeController *shapeController =
            dynamic_cast<KisShapeController *>(view->document()->shapeController());
    bool copyNode = true;
    KisNodeList nodes = KisMimeData::loadNodesFast(mime.data(), image, shapeController, copyNode);
    if (nodes.isEmpty()) return;

    const QPoint offset(object->x(), object->y());
    KisGroupLayerSP group = new KisGroupLayer(image, object->name(), object->opacity());
    group->setCompositeOpId(object->compositeOpId());

    KisNodeCommandsAdapter adapter(view);
    adapter.beginMacro(kundo2_i18n("Convert to Layers"));
    adapter.addNode(group, object->parent(), KisNodeSP(object));
    KisNodeSP lastAdded;
    Q_FOREACH (KisNodeSP node, nodes) {
        KisLayerUtils::recursiveApplyNodes(node, [offset] (KisNodeSP n) {
            n->setX(n->x() + offset.x());
            n->setY(n->y() + offset.y());
        });
        adapter.addNode(node, group, lastAdded);
        lastAdded = node;
    }
    adapter.removeNode(object);
    adapter.endMacro();

    doc->setCurrentImage(0);
}

void rasterize(KisViewManager *view)
{
    KisEmbeddedObjectLayer *object = activeObject(view);
    KisImageSP image = view ? KisImageSP(view->image()) : KisImageSP();
    if (!object || !image) return;
    if (!view->nodeManager()->canModifyLayer(object)) return;

    if (object->layerStyle() || object->childCount() > 0) {
        image->flattenLayer(object);
    } else {
        KisLayerUtils::convertToPaintLayer(image, object);
    }
}

bool warnNotDirectlyEditable(KisNodeSP node, const QString &toolName)
{
    if (!dynamic_cast<KisEmbeddedObjectLayer *>(node.data())) return false;

    // shown after the press has been handled, so the canvas never waits
    // for a release that the dialog swallowed
    const QString text = i18n("Could not use the %1 because the Embedded Object is not directly editable.",
                              toolName.isEmpty() ? i18n("tool") : toolName);
    QTimer::singleShot(0, qApp, [text]() {
        QMessageBox::warning(qApp->activeWindow(), i18n("ImageStudio"), text);
    });
    return true;
}

} // namespace KisEmbeddedObjectActions
