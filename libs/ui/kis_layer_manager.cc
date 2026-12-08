/*
 *  SPDX-FileCopyrightText: 2006 Boudewijn Rempt <boud@valdyas.org>
 *  SPDX-FileCopyrightText: 2020 L. E. Segovia <amy@amyspark.me>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "kis_layer_manager.h"

#include <QDockWidget>
#include <KisGlobalResourcesInterface.h>
#include "KisImageStudioAdjustments.h"

#include <QRect>
#include <QApplication>
#include <QCursor>
#include <QString>
#include <QDialog>
#include <QVBoxLayout>
#include <QFileInfo>
#include <QStandardPaths>
#include <QClipboard>
#include <QMimeData>

#include <kactioncollection.h>
#include <klocalizedstring.h>
#include <QMessageBox>
#include <QGuiApplication>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
#include "kis_node_view_color_scheme.h"
#include <QMutex>
#include <QSharedPointer>
#include <QUrl>

#include <kis_file_name_requester.h>
#include <kis_icon.h>
#include <KisImportExportManager.h>
#include <KisDocument.h>
#include <KoColor.h>
#include <KoColorSpace.h>
#include <KoCompositeOpRegistry.h>
#include <KoPointerEvent.h>
#include <KoColorProfile.h>
#include <KoSelection.h>
#include <KisPart.h>
#include <KisMainWindow.h>

#include <filter/kis_filter_configuration.h>
#include <filter/kis_filter.h>
#include <filter/kis_filter_registry.h>
#include <kis_filter_strategy.h>
#include <generator/kis_generator_layer.h>
#include <generator/kis_generator_registry.h>
#include <generator/kis_generator.h>
#include <kis_file_layer.h>
#include <kis_adjustment_layer.h>
#include <kis_mask.h>
#include <kis_clone_layer.h>
#include <kis_group_layer.h>
#include <kis_image.h>
#include <kis_layer.h>
#include <kis_paint_device.h>
#include <kis_selection.h>
#include <flake/kis_shape_layer.h>
#include <kis_undo_adapter.h>
#include <kis_painter.h>
#include <kis_meta_data_store.h>
#include <kis_meta_data_merge_strategy_registry.h>
#include <kis_psd_layer_style.h>
#include <KisMimeDatabase.h>
#include <kis_clipboard.h>

#include "kis_config.h"
#include "kis_cursor.h"
#include "dialogs/kis_dlg_adj_layer_props.h"
#include "dialogs/kis_dlg_adjustment_layer.h"
#include "dialogs/kis_dlg_layer_properties.h"
#include "dialogs/KisDlgNewLayer.h"
#include "dialogs/kis_dlg_generator_layer.h"
#include "dialogs/kis_dlg_file_layer.h"
#include "dialogs/kis_dlg_layer_style.h"
#include "dialogs/KisDlgChangeCloneSource.h"
#include "kis_filter_manager.h"
#include "kis_node_visitor.h"
#include "kis_paint_layer.h"
#include "commands/kis_image_commands.h"
#include "commands/kis_node_commands.h"
#include <commands/KisNodeRenameCommand.h>
#include "kis_change_file_layer_command.h"
#include "kis_canvas_resource_provider.h"
#include "kis_selection_manager.h"
#include "kis_statusbar.h"
#include "KisViewManager.h"
#include "kis_zoom_manager.h"
#include "canvas/kis_canvas2.h"
#include "widgets/kis_meta_data_merge_strategy_chooser_widget.h"
#include "widgets/kis_wdg_generator.h"
#include "kis_progress_widget.h"
#include "kis_node_commands_adapter.h"
#include "kis_node_manager.h"
#include "kis_action.h"
#include "kis_action_manager.h"
#include "kis_raster_keyframe_channel.h"
#include "kis_signal_compressor_with_param.h"
#include "kis_abstract_projection_plane.h"
#include "commands_new/kis_set_layer_style_command.h"
#include "kis_post_execution_undo_adapter.h"
#include "kis_selection_mask.h"
#include "kis_layer_utils.h"
#include "lazybrush/kis_colorize_mask.h"
#include "kis_processing_applicator.h"
#include "kis_simple_stroke_strategy.h"
#include "kis_projection_leaf.h"
#include "KisGlobalResourcesInterface.h"

#include "KisSaveGroupVisitor.h"
#include <kis_asl_layer_style_serializer.h>


KisLayerManager::KisLayerManager(KisViewManager * view)
    : m_view(view)
    , m_commandsAdapter(new KisNodeCommandsAdapter(m_view))

{
}

KisLayerManager::~KisLayerManager()
{
    delete m_commandsAdapter;
}

void KisLayerManager::setView(QPointer<KisView>view)
{
    m_imageView = view;
}

KisLayerSP KisLayerManager::activeLayer()
{
    if (m_imageView) {
        return m_imageView->currentLayer();
    }
    return 0;
}

KisPaintDeviceSP KisLayerManager::activeDevice()
{
    if (activeLayer()) {
        return activeLayer()->paintDevice();
    }
    return 0;
}

void KisLayerManager::activateLayer(KisLayerSP layer)
{
    if (m_imageView) {
        layersUpdated();
        if (layer) {
            m_view->canvasResourceProvider()->slotNodeActivated(layer.data());
        }
    }
}


void KisLayerManager::setup(KisActionManager* actionManager)
{
    m_imageFlatten = actionManager->createAction("flatten_image");
    connect(m_imageFlatten, SIGNAL(triggered()), this, SLOT(flattenImage()));

    m_imageMergeLayer = actionManager->createAction("merge_layer");
    connect(m_imageMergeLayer, SIGNAL(triggered()), this, SLOT(mergeLayer()));

    m_flattenLayer = actionManager->createAction("flatten_layer");
    connect(m_flattenLayer, SIGNAL(triggered()), this, SLOT(flattenLayer()));

    m_groupLayersSave = actionManager->createAction("save_groups_as_images");
    connect(m_groupLayersSave, SIGNAL(triggered()), this, SLOT(saveGroupLayers()));

    m_convertGroupAnimated = actionManager->createAction("convert_group_to_animated");
    connect(m_convertGroupAnimated, SIGNAL(triggered()), this, SLOT(convertGroupToAnimated()));

    m_imageResizeToLayer = actionManager->createAction("resizeimagetolayer");
    connect(m_imageResizeToLayer, SIGNAL(triggered()), this, SLOT(imageResizeToActiveLayer()));

    KisAction *action = actionManager->createAction("trim_to_image");
    connect(action, SIGNAL(triggered()), this, SLOT(trimToImage()));

    action = actionManager->createAction("purge_unused_image_data");
    connect(action, SIGNAL(triggered()), this, SLOT(purgeUnusedImageData()));

    m_layerStyle  = actionManager->createAction("layer_style");
    connect(m_layerStyle, SIGNAL(triggered()), this, SLOT(layerStyle()));

    m_copyLayerStyle = actionManager->createAction("copy_layer_style");
    connect(m_copyLayerStyle, SIGNAL(triggered()), this, SLOT(copyLayerStyle()));

    m_pasteLayerStyle = actionManager->createAction("paste_layer_style");
    connect(m_pasteLayerStyle, SIGNAL(triggered()), this, SLOT(pasteLayerStyle()));

    action = actionManager->createAction("is_merge_visible");
    connect(action, SIGNAL(triggered()), this, SLOT(mergeVisible()));

    action = actionManager->createAction("is_new_layer");
    connect(action, SIGNAL(triggered()), this, SLOT(newLayerWithDialog()));
}

void KisLayerManager::updateGUI()
{
    KisImageSP image = m_view->image();
    KisLayerSP layer = activeLayer();

    const bool isGroupLayer = layer && layer->inherits("KisGroupLayer");

    QString mergeLayerText;
    if (m_view->nodeManager()->selectedNodes().size() > 1) {
        mergeLayerText = i18nc("@action:inmenu", "Merge Selected Layers");
    } else if (isGroupLayer) {
        mergeLayerText = i18nc("@action:inmenu", "Merge Group");
    } else {
        mergeLayerText = i18nc("@action:inmenu", "Merge with Layer Below");
    }
    m_imageMergeLayer->setText(mergeLayerText);

    m_flattenLayer->setVisible(!isGroupLayer);

    if (m_view->statusBar())
        m_view->statusBar()->setProfile(image);
}

void KisLayerManager::imageResizeToActiveLayer()
{
    KisLayerSP layer;
    KisImageWSP image = m_view->image();

    if (image && (layer = activeLayer())) {
        QRect cropRect = layer->projection()->nonDefaultPixelArea();
        if (!cropRect.isEmpty()) {
            image->cropImage(cropRect);
        } else {
            m_view->showFloatingMessage(
                        i18nc("floating message in layer manager",
                              "Layer is empty "),
                        QIcon(), 2000, KisFloatingMessage::Low);
        }
    }
}

void KisLayerManager::trimToImage()
{
    KisImageWSP image = m_view->image();
    if (image) {
        image->cropImage(image->bounds());
    }
}

void KisLayerManager::purgeUnusedImageData()
{
    KisImageWSP image = m_view->image();
    if (image) {
        image->purgeUnusedData(false);
    }
}

namespace {
// ImageStudio: PS's Layer Properties is just Name and Color
class IsColorLabelCommand : public KUndo2Command
{
public:
    IsColorLabelCommand(KisNodeSP node, int from, int to)
        : KUndo2Command(kundo2_i18n("Layer Color")), m_node(node), m_from(from), m_to(to) {}
    void redo() override { m_node->setColorLabelIndex(m_to); }
    void undo() override { m_node->setColorLabelIndex(m_from); }
private:
    KisNodeSP m_node;
    int m_from;
    int m_to;
};

bool askPsLayerProperties(QWidget *parent, QString *name, int *label)
{
    QDialog dlg(parent);
    dlg.setWindowTitle(i18n("Layer Properties"));
    QHBoxLayout *root = new QHBoxLayout(&dlg);
    root->setContentsMargins(12, 12, 12, 12);
    root->setSpacing(18);
    QFormLayout *form = new QFormLayout();
    form->setLabelAlignment(Qt::AlignRight);
    QLineEdit *nameEdit = new QLineEdit(*name, &dlg);
    nameEdit->setMinimumWidth(260);
    form->addRow(i18n("Layer Name:"), nameEdit);
    QComboBox *color = new QComboBox(&dlg);
    const QVector<QColor> labelColors = KisNodeViewColorScheme::instance()->allColorLabels();
    const QList<QPair<QString, int>> colors = {
        {i18n("None"), 0}, {i18n("Red"), 6}, {i18n("Orange"), 4}, {i18n("Yellow"), 3},
        {i18n("Green"), 2}, {i18n("Blue"), 1}, {i18n("Violet"), 7}, {i18n("Gray"), 8},
    };
    for (const auto &c : colors) {
        QPixmap pm(16, 16);
        pm.fill(Qt::transparent);
        if (c.second > 0 && c.second < labelColors.size()) {
            QPainter p(&pm);
            p.setPen(QColor(0, 0, 0, 120));
            p.setBrush(labelColors[c.second]);
            p.drawRect(QRect(1, 1, 13, 13));
        }
        color->addItem(QIcon(pm), c.first, c.second);
    }
    const int idx = color->findData(*label);
    color->setCurrentIndex(idx >= 0 ? idx : 0);
    form->addRow(i18n("Color:"), color);
    root->addLayout(form, 1);
    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, Qt::Vertical, &dlg);
    for (QAbstractButton *b : buttons->buttons()) b->setMinimumWidth(80);
    buttons->button(QDialogButtonBox::Ok)->setDefault(true);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    root->addWidget(buttons, 0, Qt::AlignTop);
    dlg.layout()->setSizeConstraint(QLayout::SetFixedSize);
    nameEdit->selectAll();
    nameEdit->setFocus();
    if (dlg.exec() != QDialog::Accepted) return false;
    if (!nameEdit->text().trimmed().isEmpty()) *name = nameEdit->text();
    *label = color->currentData().toInt();
    return true;
}
}

void KisLayerManager::layerProperties()
{
    if (!m_view) return;
    if (!m_view->document()) return;

    // For non-modal dialogs, only allow one instance of the dialog to exist.
    // Modal dialogs won't set this.
    if (m_layerPropertiesDialogActive) return;

    KisLayerSP layer = activeLayer();
    if (!layer) return;

    const QList<KisNodeSP> selectedNodes = m_view->nodeManager()->selectedNodes();
    const bool multipleLayersSelected = selectedNodes.size() > 1;

    if (!m_view->nodeManager()->canModifyLayers(selectedNodes)) return;

    KisAdjustmentLayerSP adjustmentLayer = KisAdjustmentLayerSP(dynamic_cast<KisAdjustmentLayer*>(layer.data()));
    KisGeneratorLayerSP generatorLayer = KisGeneratorLayerSP(dynamic_cast<KisGeneratorLayer*>(layer.data()));
    KisFileLayerSP fileLayer = KisFileLayerSP(dynamic_cast<KisFileLayer*>(layer.data()));

    if (adjustmentLayer && !multipleLayersSelected && m_view->mainWindow()) {
        // ImageStudio: an adjustment is edited in the Properties panel, as in
        // Photoshop, not in Krita's filter dialog
        if (m_view->mainWindow()->findChild<QDockWidget *>(QStringLiteral("ImageStudioPropertiesDocker"))) {
            // Edit Adjustment: Properties shows the settings, not the mask
            adjustmentLayer->setProperty("imagestudioShowSettings", true);
            KisImageStudioAdjustments::showPanel(m_view->mainWindow(), QStringLiteral("ImageStudioPropertiesDocker"));
            return;
        }
    }

    if (adjustmentLayer && !multipleLayersSelected) {
        KisPaintDeviceSP dev = adjustmentLayer->projection();

        KisDlgAdjLayerProps dlg(adjustmentLayer, adjustmentLayer.data(), dev, m_view, adjustmentLayer->filter().data(), adjustmentLayer->name(), i18n("Filter Layer Properties"), m_view->mainWindow(), "dlgadjlayerprops");
        dlg.resize(dlg.minimumSizeHint());

        KisFilterConfigurationSP configBefore(adjustmentLayer->filter());
        KIS_ASSERT_RECOVER_RETURN(configBefore);
        QString xmlBefore = configBefore->toXML();

        if (dlg.exec() == QDialog::Accepted) {
            KUndo2Command *cmd = nullptr;

            KisFilterConfigurationSP configAfter(dlg.filterConfiguration());
            Q_ASSERT(configAfter);
            QString xmlAfter = configAfter->toXML();

            if(xmlBefore != xmlAfter) {
                cmd = KisCommandUtils::composeCommands(cmd,
                    new KisChangeFilterCmd(adjustmentLayer,
                                           configBefore->cloneWithResourcesSnapshot(),
                                           configAfter->cloneWithResourcesSnapshot()));
            }

            if (adjustmentLayer->name() != dlg.layerName()) {
                cmd = KisCommandUtils::composeCommands(cmd,
                    new KisNodeRenameCommand(adjustmentLayer,
                                             adjustmentLayer->name(),
                                             dlg.layerName()));
            }

            if (cmd) {
                m_view->undoAdapter()->addCommand(cmd);
            }
        }
        else {
            KisFilterConfigurationSP configAfter(dlg.filterConfiguration());
            Q_ASSERT(configAfter);
            QString xmlAfter = configAfter->toXML();

            if(xmlBefore != xmlAfter) {
                adjustmentLayer->setFilter(configBefore->cloneWithResourcesSnapshot());
                adjustmentLayer->setDirty();
            }
        }
    }
    else if (fileLayer && !multipleLayersSelected){
        QString basePath = QFileInfo(m_view->document()->path()).absolutePath();
        QString fileNameOld = fileLayer->fileName();
        KisFileLayer::ScalingMethod scalingMethodOld = fileLayer->scalingMethod();
        QString scalingFilterOld = fileLayer->scalingFilter();
        KisDlgFileLayer dlg(basePath, fileLayer->name(), m_view->mainWindow());
        dlg.setCaption(i18n("File Layer Properties"));
        dlg.setFileName(fileNameOld);
        dlg.setScalingMethod(scalingMethodOld);
        dlg.setScalingFilter(scalingFilterOld);

        if (dlg.exec() == QDialog::Accepted) {
            const QString fileNameNew = dlg.fileName();
            KisFileLayer::ScalingMethod scalingMethodNew = dlg.scaleToImageResolution();
            QString scalingFilterNew = dlg.scalingFilter();

            if(fileNameNew.isEmpty()){
                QMessageBox::critical(m_view->mainWindow(), i18nc("@title:window", "ImageStudio"), i18n("No file name specified"));
                return;
            }

            KUndo2Command *cmd = nullptr;

            if (fileNameOld != fileNameNew || scalingMethodOld != scalingMethodNew
                || scalingFilterOld != scalingFilterNew) {

                cmd = KisCommandUtils::composeCommands(cmd,
                    new KisChangeFileLayerCmd(fileLayer,
                                                basePath,
                                                fileNameOld,
                                                scalingMethodOld,
                                                scalingFilterOld,
                                                basePath,
                                                fileNameNew,
                                                scalingMethodNew,
                                                scalingFilterNew));
            }

            if (fileLayer->name() != dlg.layerName()) {
                cmd = KisCommandUtils::composeCommands(cmd,
                    new KisNodeRenameCommand(fileLayer, fileLayer->name(), dlg.layerName()));
            }

            if (cmd) {
                m_view->undoAdapter()->addCommand(cmd);
            }
        }
    } else {
        QDialog* dlg = nullptr;

        if (generatorLayer && !multipleLayersSelected) {
            KisFilterConfigurationSP configBefore(generatorLayer->filter());
            Q_ASSERT(configBefore);

            auto* genDlg = new KisDlgGeneratorLayer(generatorLayer->name(), m_view, m_view->canvas(), generatorLayer, configBefore, KisStrokeId());
            genDlg->setWindowTitle(i18n("Fill Layer Properties"));
            genDlg->setConfiguration(configBefore.data());

            dlg = genDlg;
        }

        // ImageStudio: one ordinary layer gets PS's Name + Color dialog
        if (!dlg && !multipleLayersSelected) {
            QString name = layer->name();
            int label = layer->colorLabelIndex();
            if (askPsLayerProperties(m_view->mainWindow(), &name, &label)) {
                KUndo2Command *cmd = nullptr;
                if (name != layer->name()) {
                    cmd = KisCommandUtils::composeCommands(cmd, new KisNodeRenameCommand(layer, layer->name(), name));
                }
                if (label != layer->colorLabelIndex()) {
                    cmd = KisCommandUtils::composeCommands(cmd, new IsColorLabelCommand(layer, layer->colorLabelIndex(), label));
                }
                if (cmd) m_view->undoAdapter()->addCommand(cmd);
            }
            return;
        }

        // Handle these layer(s) as normal painting layer, vector layer, or group layer
        if (!dlg) {
            dlg = new KisDlgLayerProperties(selectedNodes, m_view, m_view->canvas());
        }

        dlg->resize(dlg->minimumSizeHint());
        dlg->setAttribute(Qt::WA_DeleteOnClose);

        const Qt::WindowFlags flags = dlg->windowFlags();
#ifdef Q_OS_ANDROID
        // a Qt::Tool window seems incapable of receiving keyboard focus
        dlg->setWindowFlags(flags | Qt::Dialog);
#else
        dlg->setWindowFlags(flags | Qt::Tool | Qt::Dialog);
#endif
        connect(dlg, SIGNAL(destroyed()), this, SLOT(layerPropertiesDialogClosed()));
        m_layerPropertiesDialogActive = true;

        dlg->show();
        dlg->activateWindow();
    }
}

void KisLayerManager::layerPropertiesDialogClosed()
{
    m_layerPropertiesDialogActive = false;
}

void KisLayerManager::changeCloneSource()
{
    QList<KisNodeSP> selectedNodes = m_view->nodeManager()->selectedNodes();
    if (selectedNodes.isEmpty()) {
        return;
    }

    QList<KisCloneLayerSP> cloneLayers;
    KisNodeSP node;
    Q_FOREACH (node, selectedNodes) {
        KisCloneLayerSP cloneLayer(qobject_cast<KisCloneLayer *>(node.data()));
        if (cloneLayer) {
            cloneLayers << cloneLayer;
        }
    }

    if (cloneLayers.isEmpty()) {
        return;
    }

    if (!m_view->nodeManager()->canModifyLayers(implicitCastList<KisNodeSP>(cloneLayers))) return;

    KisDlgChangeCloneSource *dialog = new KisDlgChangeCloneSource(cloneLayers, m_view);
    dialog->setCaption(i18n("Change Clone Layer"));
    dialog->resize(dialog->minimumSizeHint());
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    Qt::WindowFlags flags = dialog->windowFlags();
    dialog->setWindowFlags(flags | Qt::Tool | Qt::Dialog);
    dialog->show();
    dialog->activateWindow();
}

void KisLayerManager::copyLayerStyle()
{
    KisImageSP image = m_view->image();
    if (!image) return;

    KisLayerSP layer = activeLayer();
    if (!layer) return;

    KisPSDLayerStyleSP layerStyle = layer->layerStyle();
    if (!layerStyle) return;

    KisAslLayerStyleSerializer serializer;
    serializer.setStyles(QVector<KisPSDLayerStyleSP>() << layerStyle);
    QString psdxml = serializer.formPsdXmlDocument().toString();

    if (!psdxml.isEmpty()) {
        QMimeData *mimeData = new QMimeData;

        mimeData->setText(psdxml);
        mimeData->setData("application/x-krita-layer-style", psdxml.toUtf8());

        QGuiApplication::clipboard()->setMimeData(mimeData);
    }
}

void KisLayerManager::pasteLayerStyle()
{
    KisImageSP image = m_view->image();
    if (!image) return;

    KisLayerSP layer = activeLayer();
    if (!layer) return;

    QString aslXml;

    if (KisClipboard::instance()->hasLayerStyles()) {
        aslXml = QString::fromUtf8(QGuiApplication::clipboard()->mimeData()->data("application/x-krita-layer-style"));
    } else {
        aslXml = QGuiApplication::clipboard()->text();
    }

    if (aslXml.isEmpty()) return;

    QDomDocument aslDoc;
    if (!aslDoc.setContent(aslXml)) return;

    KisAslLayerStyleSerializer serializer;
    serializer.registerPSDPattern(aslDoc);
    serializer.readFromPSDXML(aslDoc);

    if (serializer.styles().size() != 1) return;

    KisPSDLayerStyleSP newStyle = serializer.styles().first()->cloneWithResourcesSnapshot(
        KisGlobalResourcesInterface::instance(),
        m_view->canvasBase()->resourceManager()->canvasResourcesInterface());
    KUndo2Command *cmd = new KisSetLayerStyleCommand(layer, layer->layerStyle(), newStyle);

    KisProcessingApplicator::runSingleCommandStrokeInOneRedraw(image, cmd);
    image->waitForDone();
}

void KisLayerManager::convertNodeToPaintLayer(KisNodeSP source)
{
    KisImageWSP image = m_view->image();
    if (!image) return;

    // this precondition must be checked at higher level
    KIS_SAFE_ASSERT_RECOVER_RETURN(source->isEditable(false));

    KisLayer *srcLayer = qobject_cast<KisLayer*>(source.data());
    if (srcLayer && (srcLayer->inherits("KisGroupLayer") || srcLayer->layerStyle() || srcLayer->childCount() > 0)) {
        image->flattenLayer(srcLayer);
        return;
    }

    (void) KisLayerUtils::convertToPaintLayer(image, source);
}

void KisLayerManager::convertGroupToAnimated()
{
    KisGroupLayerSP targetGroup = dynamic_cast<KisGroupLayer*>(activeLayer().data());
    if (targetGroup.isNull()) {
        // Try containing group, if it exists...
        KisNodeSP parent = activeLayer()->parent();
        if (!parent->parent()) return; // watch out for the root node!
        targetGroup = dynamic_cast<KisGroupLayer*>(parent.data());
    }

    if (targetGroup.isNull()) return;
    if (!m_view->nodeManager()->canModifyLayer(targetGroup)) return;

    KisPaintLayerSP animatedLayer = new KisPaintLayer(m_view->image(), targetGroup->name(), OPACITY_OPAQUE_U8);
    animatedLayer->enableAnimation();
    KisRasterKeyframeChannel *keyframeChannel = dynamic_cast<KisRasterKeyframeChannel*>(
                animatedLayer->getKeyframeChannel(KisKeyframeChannel::Raster.id(), true));
    KIS_ASSERT_RECOVER_RETURN(keyframeChannel);

    KisNodeSP childNode = targetGroup->firstChild();
    int time = 0;
    while (childNode) {
        keyframeChannel->importFrame(time, childNode->projection(), NULL);
        time++;

        childNode = childNode->nextSibling();
    }

    m_commandsAdapter->beginMacro(kundo2_i18n("Convert Group to Animated Layer"));
    m_commandsAdapter->addNode(animatedLayer, targetGroup->parent(), targetGroup);
    m_commandsAdapter->removeNode(targetGroup);
    m_commandsAdapter->endMacro();
}

void KisLayerManager::convertLayerToFileLayer(KisNodeSP source)
{
    KisImageSP image = m_view->image();
    if (!image) return;

    // this precondition must be checked at higher level
    KIS_SAFE_ASSERT_RECOVER_RETURN(source->isEditable(false));

    QStringList listMimeFilter = KisImportExportManager::supportedMimeTypes(KisImportExportManager::Export);

    KoDialog dlg;
    QWidget *page = new QWidget(&dlg);
    dlg.setMainWidget(page);
    QBoxLayout *layout = new QVBoxLayout(page);
    dlg.setWindowTitle(i18n("Save layers to..."));
    QLabel *lbl = new QLabel(i18n("Choose the location where the layer will be saved to. The new file layer will then reference this location."));
    lbl->setWordWrap(true);
    layout->addWidget(lbl);
    KisFileNameRequester *urlRequester = new KisFileNameRequester(page);
    urlRequester->setMode(KoFileDialog::SaveFile);
    urlRequester->setMimeTypeFilters(listMimeFilter);
    urlRequester->setFileName(m_view->document()->path());
    if (!m_view->document()->path().isEmpty()) {
        QFileInfo location = QFileInfo(m_view->document()->path());
        location.setFile(location.dir(), location.completeBaseName() + "_" + source->name() + ".png");
        urlRequester->setFileName(location.absoluteFilePath());
    }
    else {
        const QFileInfo location = QFileInfo(QStandardPaths::writableLocation(QStandardPaths::HomeLocation));
        const QString proposedFileName = QDir(location.absoluteFilePath()).absoluteFilePath(source->name() + ".png");
        urlRequester->setFileName(proposedFileName);
    }

    layout->addWidget(urlRequester);
    if (!dlg.exec()) return;

    QString path = urlRequester->fileName();

    if (path.isEmpty()) return;

    QFileInfo f(path);

    QString mimeType= KisMimeDatabase::mimeTypeForFile(f.fileName());
    if (mimeType.isEmpty()) {
        mimeType = "image/png";
    }
    QScopedPointer<KisDocument> doc(KisPart::instance()->createDocument());

    QRect bounds = source->exactBounds();
    if (bounds.isEmpty()) {
        bounds = image->bounds();
    }
    KisImageSP dst = new KisImage(doc->createUndoStore(),
                                  image->width(),
                                  image->height(),
                                  image->projection()->compositionSourceColorSpace(),
                                  source->name());
    dst->setResolution(image->xRes(), image->yRes());
    doc->setFileBatchMode(false);
    doc->setCurrentImage(dst);
    KisNodeSP node = source->clone();
    dst->addNode(node);
    dst->initialRefreshGraph();
    dst->cropImage(bounds);
    dst->waitForDone();

    bool r = doc->exportDocumentSync(path, mimeType.toLatin1());
    if (!r) {

        qWarning() << "Converting layer to file layer. path:"<< path << "gave errors" << doc->errorMessage();
    } else {
        QString basePath = QFileInfo(m_view->document()->path()).absolutePath();
        QString relativePath = QDir(basePath).relativeFilePath(path);
        KisFileLayer *fileLayer = new KisFileLayer(image, basePath, relativePath, KisFileLayer::None, "Bicubic", source->name(), OPACITY_OPAQUE_U8);
        fileLayer->setX(bounds.x());
        fileLayer->setY(bounds.y());
        KisNodeSP dstParent = source->parent();
        KisNodeSP dstAboveThis = source->prevSibling();
        m_commandsAdapter->beginMacro(kundo2_i18n("Convert to a file layer"));
        m_commandsAdapter->removeNode(source);
        m_commandsAdapter->addNode(fileLayer, dstParent, dstAboveThis);
        m_commandsAdapter->endMacro();
    }
    doc->closePath(false);
}

void KisLayerManager::adjustLayerPosition(KisNodeSP node, KisNodeSP activeNode, KisNodeSP &parent, KisNodeSP &above)
{
    Q_ASSERT(activeNode);

    parent = activeNode;
    above = parent->lastChild();

    if (parent->inherits("KisGroupLayer") && parent->collapsed()) {
        above = parent;
        parent = parent->parent();
        return;
    }

    while (parent &&
           (!parent->allowAsChild(node) || !parent->isEditable(false))) {

        above = parent;
        parent = parent->parent();
    }

    if (!parent) {
        warnKrita << "KisLayerManager::adjustLayerPosition:"
                  << "No node accepted newly created node";

        parent = m_view->image()->root();
        above = parent->lastChild();
    }
}

void KisLayerManager::addLayerCommon(KisNodeSP activeNode, KisNodeSP layer, bool updateImage, KisProcessingApplicator *applicator)
{
    KisNodeSP parent;
    KisNodeSP above;
    adjustLayerPosition(layer, activeNode, parent, above);

    KisGroupLayer *group = dynamic_cast<KisGroupLayer*>(parent.data());

    if (layer->inherits("KisGroupLayer") || layer->inherits("KisPaintLayer")) {
        const KoColorSpace *colorSpace = group->colorSpace();

        if (layer->inherits("KisGroupLayer")) {
            KisGroupLayer *newLayer = dynamic_cast<KisGroupLayer*>(layer.data());
            newLayer->resetCache(colorSpace);
        } else {
            KisPaintLayer *newLayer = qobject_cast<KisPaintLayer *>(layer.data());
            newLayer->paintDevice()->convertTo(colorSpace);
        }
    }

    const bool parentForceUpdate = group && !group->projectionIsValid();
    updateImage |= parentForceUpdate;

    m_commandsAdapter->addNodeAsync(layer, parent, above, updateImage, updateImage, applicator);
}

KisLayerSP KisLayerManager::addPaintLayer(KisNodeSP activeNode)
{
    KisImageWSP image = m_view->image();    
    KisLayerSP layer = new KisPaintLayer(image.data(),  image->nextLayerName( i18n("Paint Layer") ), OPACITY_OPAQUE_U8, image->colorSpace());

    KisConfig cfg(true);
    layer->setPinnedToTimeline(cfg.autoPinLayersToTimeline());

    addLayerCommon(activeNode, layer, false, 0);

    return layer;
}

KisNodeSP KisLayerManager::addGroupLayer(KisNodeSP activeNode)
{
    KisImageWSP image = m_view->image();
    KisGroupLayerSP group = new KisGroupLayer(image.data(), image->nextLayerName( i18nc("A group of layers", "Group") ), OPACITY_OPAQUE_U8);
    // ImageStudio: new groups start on Pass Through, as in the classic editor
    group->setPassThroughMode(true);
    addLayerCommon(activeNode, group, false, 0);
    return group;
}

KisNodeSP KisLayerManager::addCloneLayer(KisNodeList nodes)
{
    KisImageWSP image = m_view->image();

    KisNodeList filteredNodes = KisLayerUtils::sortAndFilterMergeableInternalNodes(nodes, false);
    if (filteredNodes.isEmpty()) return KisNodeSP();

    KisNodeSP newAbove = filteredNodes.last();

    KisNodeSP node, lastClonedNode;
    Q_FOREACH (node, filteredNodes) {
        lastClonedNode = new KisCloneLayer(qobject_cast<KisLayer*>(node.data()), image.data(), image->nextLayerName( i18n("Clone Layer") ), OPACITY_OPAQUE_U8);
        addLayerCommon(newAbove, lastClonedNode, true, 0 );
    }

    return lastClonedNode;
}

KisNodeSP KisLayerManager::addShapeLayer(KisNodeSP activeNode)
{
    if (!m_view) return 0;
    if (!m_view->document()) return 0;

    KisImageWSP image = m_view->image();
    KisShapeLayerSP layer = new KisShapeLayer(m_view->document()->shapeController(), image.data(), image->nextLayerName(i18n("Vector Layer")), OPACITY_OPAQUE_U8);

    addLayerCommon(activeNode, layer, false, 0);

    return layer;
}

KisNodeSP KisLayerManager::addAdjustmentLayer(KisNodeSP activeNode, const QString &filterId)
{
    KisImageWSP image = m_view->image();

    KisSelectionSP selection = m_view->selection();

    // ImageStudio: like Photoshop, a named adjustment is added at once, with
    // default settings, named "Curves 1" and so on. An active selection
    // becomes its mask (painting on the layer paints the mask), and the
    // Properties panel opens on it. Krita's filter dialog is only used when
    // no adjustment was named.
    if (!filterId.isEmpty()) {
        KisFilterSP filter = KisFilterRegistry::instance()->value(filterId);
        if (!filter) return KisNodeSP();
        KisFilterConfigurationSP config = filter->defaultConfiguration(KisGlobalResourcesInterface::instance());
        const QString title = KisImageStudioAdjustments::title(filterId);
        const QString name = KisImageStudioAdjustments::nextLayerName(image.toStrongRef(), title);

        KisProcessingApplicator applicator(image, 0, KisProcessingApplicator::NONE,
                                           KisImageSignalVector(),
                                           kundo2_i18n("%1 Layer", title));
        KisAdjustmentLayerSP adjl = addAdjustmentLayer(activeNode, name, config, selection, &applicator);
        if (adjl) {
            // like PS: the new layer's mask is the target in the Layers
            // panel (painting paints the mask), while Properties shows the
            // adjustment's settings until either thumbnail is clicked
            adjl->setProperty("imagestudioMaskActive", true);
            adjl->setProperty("imagestudioShowSettings", true);
        }
        applicator.end();

        KisImageStudioAdjustments::showPanel(m_view->mainWindow(), QStringLiteral("ImageStudioPropertiesDocker"));
        return adjl;
    }

    KisProcessingApplicator applicator(image, 0, KisProcessingApplicator::NONE,
                                       KisImageSignalVector(),
                                       kundo2_i18n("Add Layer"));


    KisAdjustmentLayerSP adjl = addAdjustmentLayer(activeNode, QString(), 0, selection, &applicator);
    applicator.end();
    image->waitForDone(); // So that previewDevice doesn't end up empty and result in empty histograms

    KisPaintDeviceSP previewDevice = new KisPaintDevice(*adjl->original());

    KisDlgAdjustmentLayer dlg(adjl, adjl.data(), previewDevice, image->nextLayerName(i18n("Filter Layer")), i18n("New Filter Layer"), m_view, qApp->activeWindow());
    if (!filterId.isEmpty()) {
        // ImageStudio: the Layers panel's adjustment menu opens the dialog
        // on one adjustment
        if (KisFilterSP filter = KisFilterRegistry::instance()->value(filterId)) {
            dlg.selectFilter(filter);
        }
    }
    dlg.resize(dlg.minimumSizeHint());

    // ensure that the device may be free'd by the dialog
    // when it is not needed anymore
    previewDevice = 0;

    if (dlg.exec() != QDialog::Accepted || adjl->filter().isNull()) {
        // XXX: add messagebox warning if there's no filter set!
        m_commandsAdapter->undoLastCommand();
    } else {
        adjl->setName(dlg.layerName());
    }

    return adjl;
}

KisAdjustmentLayerSP KisLayerManager::addAdjustmentLayer(KisNodeSP activeNode, const QString & name,
                                                         KisFilterConfigurationSP  filter,
                                                         KisSelectionSP selection,
                                                         KisProcessingApplicator *applicator)
{
    KisImageWSP image = m_view->image();
    KisAdjustmentLayerSP layer = new KisAdjustmentLayer(image, name, filter ? filter->cloneWithResourcesSnapshot() : 0, selection);
    addLayerCommon(activeNode, layer, true, applicator);

    return layer;
}

KisGeneratorLayerSP KisLayerManager::addGeneratorLayer(KisNodeSP activeNode, const QString &name, KisFilterConfigurationSP filter, KisSelectionSP selection, KisProcessingApplicator *applicator)
{
    KisImageWSP image = m_view->image();
    auto layer = new KisGeneratorLayer(image, name, filter, selection);
    addLayerCommon(activeNode, layer, true, applicator);

    return layer;
}

KisNodeSP KisLayerManager::addGeneratorLayer(KisNodeSP activeNode, const QString &generatorId)
{
    KisImageWSP image = m_view->image();
    KisSelectionSP selection = m_view->selection();
    QColor currentForeground = m_view->canvasResourceProvider()->fgColor().toQColor();

    KisProcessingApplicator applicator(image, 0, KisProcessingApplicator::NONE, KisImageSignalVector(), kundo2_i18n("Add Layer"));

    KisGeneratorLayerSP node = addGeneratorLayer(activeNode, QString(), nullptr, selection, &applicator);

    KisDlgGeneratorLayer dlg(image->nextLayerName(i18n("Fill Layer")), m_view, m_view->mainWindow(), node, nullptr, applicator.getStroke());
    KisFilterConfigurationSP defaultConfig = dlg.configuration();
    if (!generatorId.isEmpty()) {
        // ImageStudio: Solid Color, Gradient and Pattern from the Layers panel
        if (KisGeneratorSP generator = KisGeneratorRegistry::instance()->value(generatorId)) {
            defaultConfig = generator->defaultConfiguration(KisGlobalResourcesInterface::instance());
        }
    }
    defaultConfig->setProperty("color", currentForeground);
    dlg.setConfiguration(defaultConfig);

    if (dlg.exec() == QDialog::Accepted) {
        applicator.applyCommand(new KisNodeRenameCommand(node, node->name(), dlg.layerName()));
        applicator.end();
        return node;
    }
    else {
        applicator.cancel();
        return nullptr;
    }
}

void KisLayerManager::flattenImage()
{
    KisImageSP image = m_view->image();

    if (!m_view->blockUntilOperationsFinished(image)) return;

    if (image) {
        bool doIt = true;

        if (image->nHiddenLayers() > 0) {
            // ImageStudio: PS asks just this, OK / Cancel
            int answer = QMessageBox::warning(m_view->mainWindow(),
                                              QGuiApplication::applicationDisplayName(),
                                              i18n("Discard hidden layers?"),
                                              QMessageBox::Ok | QMessageBox::Cancel,
                                              QMessageBox::Ok);

            if (answer != QMessageBox::Ok) {
                doIt = false;
            }
        }

        if (doIt) {
            image->flatten(m_view->activeNode());
        }
    }
}

inline bool isSelectionMask(KisNodeSP node) {
    return dynamic_cast<KisSelectionMask*>(node.data());
}

bool tryMergeSelectionMasks(KisNodeSP currentNode, KisImageSP image)
{
    bool result = false;

    KisNodeSP prevNode = currentNode->prevSibling();
    if (isSelectionMask(currentNode) &&
            prevNode && isSelectionMask(prevNode)) {

        QList<KisNodeSP> mergedNodes;
        mergedNodes.append(currentNode);
        mergedNodes.append(prevNode);

        image->mergeMultipleLayers(mergedNodes, currentNode);

        result = true;
    }

    return result;
}

bool tryFlattenGroupLayer(KisNodeSP currentNode, KisImageSP image)
{
    bool result = false;

    if (currentNode->inherits("KisGroupLayer")) {
        KisGroupLayer *layer = qobject_cast<KisGroupLayer*>(currentNode.data());
        KIS_SAFE_ASSERT_RECOVER_RETURN_VALUE(layer, false);

        image->flattenLayer(layer);
        result = true;
    }

    return result;
}

void KisLayerManager::mergeVisible()
{
    KisImageSP image = m_view->image();
    if (!image) return;
    if (!m_view->blockUntilOperationsFinished(image)) return;

    // the visible layers of the document; hidden ones are kept, as in Photoshop
    KisNodeList visible;
    for (KisNodeSP child = image->root()->firstChild(); child; child = child->nextSibling()) {
        if (child->inherits("KisLayer") && child->visible()) {
            visible << child;
        }
    }
    if (visible.size() < 2) {
        if (visible.size() == 1 && visible.first()->inherits("KisGroupLayer")) {
            image->flattenLayer(qobject_cast<KisLayer *>(visible.first().data()));
        }
        return;
    }

    // the result takes the place (and name) of the target layer
    KisNodeSP target = m_view->activeNode();
    while (target && target->parent() != image->root()) target = target->parent();
    if (!target || !visible.contains(target)) target = visible.last();

    image->mergeMultipleLayers(visible, target);
}

void KisLayerManager::newLayerWithDialog()
{
    if (!m_view || !m_view->image()) return;
    KisImageSP image = m_view->image();
    if (!m_view->blockUntilOperationsFinished(image)) return;

    KisNodeSP activeNode = m_view->activeNode();
    if (!activeNode) activeNode = image->root();

    // the classic editor's New Layer dialog: name, color, clipping, mode,
    // opacity and the mode's neutral fill, all applied before the layer is
    // added so it is one undo step. Cancel adds nothing.
    const bool canClip = activeNode && activeNode != image->root() && activeNode->inherits("KisLayer");
    KisDlgNewLayer dlg(image->nextLayerName(i18n("Layer")), canClip, m_view->mainWindow());
    if (dlg.exec() != QDialog::Accepted) return;

    QString name = dlg.layerName().trimmed();
    if (name.isEmpty()) name = image->nextLayerName(i18n("Layer"));

    const quint8 opacity = quint8(qRound(qBound<qreal>(0, dlg.opacityPercent(), 100) * 255 / 100.0));
    KisPaintLayerSP layer = new KisPaintLayer(image.data(), name, opacity, image->colorSpace());
    KisConfig cfg(true);
    layer->setPinnedToTimeline(cfg.autoPinLayersToTimeline());
    layer->setCompositeOpId(dlg.compositeOpId());
    layer->setColorLabelIndex(dlg.colorLabelIndex());
    if (dlg.useAsClippingMask()) {
        layer->disableAlphaChannel(true);
    }
    const bool fill = dlg.fillWithNeutralColor();
    if (fill) {
        layer->paintDevice()->fill(image->bounds(), KoColor(dlg.neutralColor(), image->colorSpace()));
    }

    addLayerCommon(activeNode, layer, fill, 0);
}

void KisLayerManager::mergeLayer()
{
    KisImageSP image = m_view->image();
    if (!image) return;

    KisLayerSP layer = activeLayer();
    if (!layer) return;

    if (!m_view->blockUntilOperationsFinished(image)) return;

    QList<KisNodeSP> selectedNodes = m_view->nodeManager()->selectedNodes();

    // check if all the layers are a part of a locked group
    bool hasEditableLayer = false;
    Q_FOREACH (KisNodeSP node, selectedNodes) {
        if (node->isEditable(false)) {
            hasEditableLayer = true;
            break;
        }
    }

    if (!hasEditableLayer) {
        m_view->showFloatingMessage(
                    i18ncp("floating message in layer manager",
                          "Layer is locked", "Layers are locked", selectedNodes.size()),
                    QIcon(), 2000, KisFloatingMessage::Low);
        return;
    }

    if (selectedNodes.size() > 1) {
        image->mergeMultipleLayers(selectedNodes, m_view->activeNode());
    }

    else if (tryMergeSelectionMasks(m_view->activeNode(), image)) {
        // already done!
    } else if (tryFlattenGroupLayer(m_view->activeNode(), image)) {
        // already done!
    } else {

        if (!layer->prevSibling()) return;
        KisLayer *prevLayer = qobject_cast<KisLayer*>(layer->prevSibling().data());
        if (!prevLayer) return;

        if (prevLayer->userLocked()) {
            m_view->showFloatingMessage(
                        i18nc("floating message in layer manager when previous layer is locked",
                              "Layer is locked"),
                        QIcon(), 2000, KisFloatingMessage::Low);
        } else {
            const KisMetaData::MergeStrategy* strategy = nullptr;

            if (layer->metaData()->isEmpty() && prevLayer->metaData()->isEmpty()) {
                strategy = KisMetaData::MergeStrategyRegistry::instance()->get("Drop");
            }
            else {
                strategy = KisMetaDataMergeStrategyChooserWidget::showDialog(m_view->mainWindow());
            }

            if (!strategy) return;

            if (!layer->isAnimated() && prevLayer->isAnimated()) {
                m_view->showFloatingMessage(
                            i18nc("floating message in layer manager when trying to merge a non-animated layer into an animated one",
                                  "Non-animated layer is merged into the current frame. To merge it into the whole clip, create at least one frame"),
                            QIcon(), 5000, KisFloatingMessage::Medium);
            }
            image->mergeDown(layer, strategy);
        }
    }

    m_view->updateGUI();
}

void KisLayerManager::flattenLayer()
{
    KisImageSP image = m_view->image();
    if (!image) return;

    KisLayerSP layer = activeLayer();
    if (!layer) return;

    if (!m_view->blockUntilOperationsFinished(image)) return;
    if (!m_view->nodeManager()->canModifyLayer(layer)) return;

    convertNodeToPaintLayer(layer);
    m_view->updateGUI();
}

void KisLayerManager::layersUpdated()
{
    KisLayerSP layer = activeLayer();
    if (!layer) return;

    m_view->updateGUI();
}

void KisLayerManager::saveGroupLayers()
{
    QStringList listMimeFilter = KisImportExportManager::supportedMimeTypes(KisImportExportManager::Export);

    KoDialog dlg;
    QWidget *page = new QWidget(&dlg);
    dlg.setMainWidget(page);
    QBoxLayout *layout = new QVBoxLayout(page);

    KisFileNameRequester *urlRequester = new KisFileNameRequester(page);
    urlRequester->setMode(KoFileDialog::SaveFile);
    urlRequester->setStartDir(QFileInfo(m_view->document()->path()).absolutePath());
    urlRequester->setMimeTypeFilters(listMimeFilter);
    urlRequester->setFileName(m_view->document()->path());
    layout->addWidget(urlRequester);

    QCheckBox *chkInvisible = new QCheckBox(i18n("Convert Invisible Groups"), page);
    chkInvisible->setChecked(false);
    layout->addWidget(chkInvisible);
    QCheckBox *chkDepth = new QCheckBox(i18n("Export Only Toplevel Groups"), page);
    chkDepth->setChecked(true);
    layout->addWidget(chkDepth);

    if (!dlg.exec()) return;

    QString path = urlRequester->fileName();

    if (path.isEmpty()) return;

    QFileInfo f(path);

    QString mimeType= KisMimeDatabase::mimeTypeForFile(f.fileName(), false);
    if (mimeType.isEmpty()) {
        mimeType = "image/png";
    }
    QString extension = KisMimeDatabase::suffixesForMimeType(mimeType).first();
    QString basename = f.completeBaseName();

    KisImageSP image = m_view->image();
    if (!image) return;

    KisSaveGroupVisitor v(image, chkInvisible->isChecked(), chkDepth->isChecked(), f.absolutePath(), basename, extension, mimeType);
    image->rootLayer()->accept(v);

}

bool KisLayerManager::activeLayerHasSelection()
{
    return (activeLayer()->selection() != 0);
}

KisNodeSP KisLayerManager::addFileLayer(KisNodeSP activeNode)
{
    QString basePath;
    QString path = m_view->document()->path();
    basePath = QFileInfo(path).absolutePath();
    KisImageWSP image = m_view->image();

    KisDlgFileLayer dlg(basePath, image->nextLayerName(i18n("File Layer")), m_view->mainWindow());
    dlg.resize(dlg.minimumSizeHint());

    if (dlg.exec() == QDialog::Accepted) {
        QString name = dlg.layerName();
        QString fileName = dlg.fileName();

        if(fileName.isEmpty()){
            QMessageBox::critical(m_view->mainWindow(), i18nc("@title:window", "ImageStudio"), i18n("No file name specified"));
            return 0;
        }

        KisFileLayer::ScalingMethod scalingMethod = dlg.scaleToImageResolution();
        QString scalingFilter = dlg.scalingFilter();
        KisNodeSP node = new KisFileLayer(image, basePath, fileName, scalingMethod, scalingFilter, name, OPACITY_OPAQUE_U8);
        addLayerCommon(activeNode, node, true, 0);
        return node;
    }
    return 0;
}

namespace {
/**
 * ImageStudio: a tiny non-undoable stroke that swaps a layer's style for
 * the Layer Style dialog's live preview. The style used to be swapped on the
 * GUI thread while worker threads could still be compositing that layer;
 * queuing it as a stroke keeps it safe without making the GUI wait, so the
 * dialog no longer has to wait for the image to go idle before it opens.
 */
/**
 * ImageStudio: the newest style the dialog asked to preview. Slider drags
 * send many changes; a preview stroke that has not started yet takes the
 * newest one when it starts, and no second stroke is queued meanwhile, so
 * the canvas never works through a backlog of outdated previews.
 */
struct LayerStylePreviewQueue
{
    QMutex mutex;
    KisPSDLayerStyleSP pending;
    bool strokeQueued = false;

    /// true if a new stroke must be started for \p style
    bool push(KisPSDLayerStyleSP style) {
        QMutexLocker l(&mutex);
        pending = style;
        if (strokeQueued) return false;
        strokeQueued = true;
        return true;
    }

    KisPSDLayerStyleSP take() {
        QMutexLocker l(&mutex);
        KisPSDLayerStyleSP style = pending;
        pending.clear();
        strokeQueued = false;
        return style;
    }
};

typedef QSharedPointer<LayerStylePreviewQueue> LayerStylePreviewQueueSP;

struct LayerStylePreviewStroke : public KisSimpleStrokeStrategy
{
    LayerStylePreviewStroke(KisLayerSP layer, LayerStylePreviewQueueSP queue)
        : KisSimpleStrokeStrategy(QLatin1String("ImageStudioLayerStylePreview")),
          m_layer(layer),
          m_queue(queue)
    {
        setClearsRedoOnStart(false);
        enableJob(JOB_INIT, true);
        // ImageStudio: hold the canvas until every effect tile is
        // rendered, then show the new look in one redraw (PS never shows
        // effects being redrawn block by block). FINISH is a barrier, so
        // it runs after all the projection updates of this change.
        enableJob(JOB_FINISH, true, KisStrokeJobData::BARRIER);
        enableJob(JOB_CANCEL, true, KisStrokeJobData::BARRIER);
    }

    void initStrokeCallback() override {
        KisPSDLayerStyleSP style = m_queue->take();
        if (!style) return;

        beginUiBatch();
        KisSetLayerStyleCommand::updateLayerStyle(m_layer, style);
    }

    void finishStrokeCallback() override {
        endUiBatch();
    }

    void cancelStrokeCallback() override {
        endUiBatch();
    }

private:
    void beginUiBatch() {
        KisImageSP image = m_layer->image().toStrongRef();
        if (image && m_uiBatchOpen.testAndSetOrdered(0, 1)) {
            m_batchImage = image;
            image->notifyBatchUpdateStarted();
        }
    }

    void endUiBatch() {
        if (m_uiBatchOpen.testAndSetOrdered(1, 0)) {
            KisImageSP image = m_batchImage.toStrongRef();
            if (image) {
                image->notifyBatchUpdateEnded();
            }
        }
    }

private:
    KisLayerSP m_layer;
    LayerStylePreviewQueueSP m_queue;
    KisImageWSP m_batchImage;
    QAtomicInt m_uiBatchOpen {0};
};
}

void updateLayerStyles(KisLayerSP layer, KisDlgLayerStyle *dlg, KoCanvasResourcesInterfaceSP canvasResourcesInterface, LayerStylePreviewQueueSP queue)
{
    // ImageStudio: with Preview unticked the canvas shows the old style
    KisPSDLayerStyleSP style = dlg->previewStyle()->cloneWithResourcesSnapshot(
                                   KisGlobalResourcesInterface::instance(),
                                   canvasResourcesInterface);

    KisImageSP image = layer->image().toStrongRef();
    if (!image) {
        KisSetLayerStyleCommand::updateLayerStyle(layer, style);
        return;
    }

    if (!queue->push(style)) return; // the queued preview stroke takes it

    KisStrokeId strokeId = image->startStroke(new LayerStylePreviewStroke(layer, queue));
    image->endStroke(strokeId);
}

void KisLayerManager::layerStyle()
{
    KisImageWSP image = m_view->image();
    if (!image) return;

    KisLayerSP layer = activeLayer();
    if (!layer) return;

    // ImageStudio: no blockUntilOperationsFinished() here. The live preview
    // and the final command both run as strokes, so the dialog can open
    // while the image is still recompositing (PS never waits here).
    if (!m_view->nodeManager()->canModifyLayer(layer)) return;

    KoCanvasResourcesInterfaceSP canvasResourcesInterface = m_view->canvasBase()->resourceManager()->canvasResourcesInterface();

    KisPSDLayerStyleSP oldStyle;
    if (layer->layerStyle()) {
        oldStyle = layer->layerStyle()->clone().dynamicCast<KisPSDLayerStyle>();

    } else {
        oldStyle = toQShared(new KisPSDLayerStyle("", KisGlobalResourcesInterface::instance()))
                ->cloneWithResourcesSnapshot(KisGlobalResourcesInterface::instance(),
                                             canvasResourcesInterface);
    }

    KisPSDLayerStyleSP newStyle = oldStyle->clone().dynamicCast<KisPSDLayerStyle>();
    // We want to also change the UUID, else it might be considered the same style after save and won't load correctly
    newStyle->setUuid(QUuid::createUuid());

    KisDlgLayerStyle dlg(newStyle, m_view->canvasResourceProvider());
    dlg.setLayerName(layer->name());

    LayerStylePreviewQueueSP previewQueue(new LayerStylePreviewQueue());
    std::function<void ()> updateCall(std::bind(updateLayerStyles, layer, &dlg, canvasResourcesInterface, previewQueue));
    SignalToFunctionProxy proxy(updateCall);
    connect(&dlg, SIGNAL(configChanged()), &proxy, SLOT(start()));

    // ImageStudio: an effect picked in the Layers panel's fx menu is on as
    // the dialog opens. Show it on the canvas now; the dialog's own change
    // signal for it was sent before this connection existed.
    if (dlg.changedOnOpen()) {
        updateCall();
    }

    if (dlg.exec() == QDialog::Accepted) {
        KisPSDLayerStyleSP newStyle =
            dlg.style()->cloneWithResourcesSnapshot(KisGlobalResourcesInterface::instance(),
                                                    canvasResourcesInterface);

        KUndo2CommandSP command = toQShared(
                    new KisSetLayerStyleCommand(layer, oldStyle, newStyle));

        image->postExecutionUndoAdapter()->addCommand(command);

        // ImageStudio: the Name field renames the layer
        const QString newName = dlg.layerName().trimmed();
        if (!newName.isEmpty() && newName != layer->name()) {
            m_view->nodeManager()->setNodeName(layer, newName);
        }
    }
}

