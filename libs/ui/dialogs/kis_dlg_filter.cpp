/*
 *  SPDX-FileCopyrightText: 2007 Cyrille Berger <cberger@cberger.net>
 *  SPDX-FileCopyrightText: 2008 Boudewijn Rempt <boud@valdysa.org>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "kis_dlg_filter.h"



#include <KoResourcePaths.h>
#include <filter/kis_filter.h>
#include <filter/kis_filter_configuration.h>
#include <kis_filter_mask.h>
#include <kis_node.h>
#include <kis_layer.h>
#include <kis_paint_layer.h>
#include <kis_paint_device.h>
#include <kis_image.h>
#include <KisViewManager.h>
#include <kis_config.h>

#include "kis_selection.h"
#include "kis_node_commands_adapter.h"
#include "kis_filter_manager.h"
#include "ui_wdgfilterdialog.h"
#include "kis_canvas2.h"
#include "kis_signal_compressor.h"
#include "IsFilterPreviewBox.h"
#include <kis_icon_utils.h>

#include <kstandardguiitem.h>

#include <QDialogButtonBox>
#include <QDomDocument>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QMenu>
#include <QPainter>
#include <QComboBox>
#include <QPointer>
#include <QPushButton>
#include <QStandardPaths>
#include <QToolButton>
#include <QVBoxLayout>
#include <klocalizedstring.h>
#include <KisGlobalResourcesInterface.h>

struct KisDlgFilter::Private {
    Private(KisFilterManager *_filterManager, KisViewManager *_view)
            : currentFilter(0)
            , resizeCount(0)
            , view(_view)
            , filterManager(_filterManager)
            , blockModifyingActionsGuard(new KisInputActionGroupsMaskGuard(view->canvasBase()->inputActionGroupsMaskInterface(), ViewTransformActionGroup))
            , updateCompressor(200, KisSignalCompressor::FIRST_ACTIVE)
    {
        updateCompressor.setDelay(
            [this] () {
                return filterManager->isIdle();
            },
            20, 200);
    }

    KisFilterSP currentFilter;
    Ui_FilterDialog uiFilterDialog;
    KisNodeSP node;
    int resizeCount;
    KisViewManager *view;
    KisFilterManager *filterManager;

    // a special guard object that blocks all the painting input actions while the
    // dialog is open
    QScopedPointer<KisInputActionGroupsMaskGuard> blockModifyingActionsGuard;
    KisSignalCompressor updateCompressor;

    // ImageStudio PS layout
    QVBoxLayout *sideExtras = nullptr;   // Auto, Options... under OK/Cancel
    QVBoxLayout *sideBottom = nullptr;   // Colorize etc. above Preview
    QPointer<QToolButton> gear;
    IsFilterPreviewBox *previewBox = nullptr;
    IsFilterDiagram *diagram = nullptr;
    //! PS legacy filters: preview only in the box, the layer is untouched until OK
    bool dialogOnly = false;
    QList<QPointer<QWidget>> movedWidgets;
    bool altReset = false;
};

namespace {
// Photoshop shows a Preset row with a gear menu only on these.
bool psHasPresetRow(const QString &id)
{
    static const QStringList ids = {"levels", "perchannel", "is_exposure", "is_hue_saturation",
                                    "is_black_white", "is_channel_mixer", "is_selective_color"};
    return ids.contains(id);
}

QIcon gearIcon(const QPalette &pal)
{
    // our own gear with a small menu triangle, drawn to match the dialog text colour
    QPixmap pm(QSize(22, 20) * 2);
    pm.setDevicePixelRatio(2);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    const QColor c = pal.color(QPalette::WindowText);
    QPen pen(c, 2.6);
    pen.setDashPattern({0.79, 0.78});
    pen.setCapStyle(Qt::FlatCap);
    p.setPen(pen);
    p.drawEllipse(QPointF(8.5, 10), 5.2, 5.2);
    p.setPen(QPen(c, 1.6));
    p.drawEllipse(QPointF(8.5, 10), 3.6, 3.6);
    p.setPen(Qt::NoPen);
    p.setBrush(c);
    p.drawEllipse(QPointF(8.5, 10), 1.3, 1.3);
    p.drawPolygon(QPolygonF() << QPointF(15.5, 14.5) << QPointF(18.9, 14.5) << QPointF(17.2, 16.5));
    p.end();
    return QIcon(pm);
}
}

KisDlgFilter::KisDlgFilter(KisViewManager *view, KisNodeSP node, KisFilterManager *filterManager, QWidget *parent) :
        QDialog(parent),
        d(new Private(filterManager, view))
{
    setModal(false);

    d->uiFilterDialog.setupUi(this);
    d->node = node;

    d->uiFilterDialog.filterSelection->setView(view);
    d->uiFilterDialog.filterSelection->showFilterGallery(KisConfig(true).showFilterGallery());

    d->uiFilterDialog.pushButtonCreateMaskEffect->show();
    connect(d->uiFilterDialog.pushButtonCreateMaskEffect, SIGNAL(pressed()), SLOT(createMask()));

    d->uiFilterDialog.filterGalleryToggle->setChecked(d->uiFilterDialog.filterSelection->isFilterGalleryVisible());
    d->uiFilterDialog.filterGalleryToggle->setIcon(KisIconUtils::loadIcon("sidebaricon"));
    d->uiFilterDialog.filterGalleryToggle->setMaximumWidth(d->uiFilterDialog.filterGalleryToggle->height());
    connect(d->uiFilterDialog.filterSelection, SIGNAL(sigFilterGalleryToggled(bool)), d->uiFilterDialog.filterGalleryToggle, SLOT(setChecked(bool)));
    connect(d->uiFilterDialog.filterGalleryToggle, SIGNAL(toggled(bool)), d->uiFilterDialog.filterSelection, SLOT(showFilterGallery(bool)));
    connect(d->uiFilterDialog.filterSelection, SIGNAL(sigSizeChanged()), this, SLOT(slotFilterWidgetSizeChanged()));

    if (node->inherits("KisMask")) {
        d->uiFilterDialog.pushButtonCreateMaskEffect->setVisible(false);
    }

    d->uiFilterDialog.filterSelection->setPaintDevice(true, d->node->paintDevice());

    KGuiItem::assign(d->uiFilterDialog.buttonBox->button(QDialogButtonBox::Ok), KStandardGuiItem::ok());
    KGuiItem::assign(d->uiFilterDialog.buttonBox->button(QDialogButtonBox::Cancel), KStandardGuiItem::cancel());

    connect(d->uiFilterDialog.buttonBox, SIGNAL(accepted()), SLOT(accept()));
    connect(d->uiFilterDialog.buttonBox, &QDialogButtonBox::rejected, this, [this]() {
        if (!d->altReset) { reject(); return; }
        // Alt+Cancel = Reset: back to the settings the dialog opened with
        KisFilterSP f = d->uiFilterDialog.filterSelection->currentFilter();
        if (f) d->uiFilterDialog.filterSelection->setConfiguration(f->defaultConfiguration(KisGlobalResourcesInterface::instance()));
    });
    connect(d->uiFilterDialog.checkBoxPreview, SIGNAL(toggled(bool)), SLOT(enablePreviewToggled(bool)));
    connect(d->uiFilterDialog.filterSelection, SIGNAL(configurationChanged()), SLOT(filterSelectionChanged()));

    connect(this, SIGNAL(accepted()), SLOT(slotOnAccept()));
    connect(this, SIGNAL(accepted()), d->uiFilterDialog.filterSelection, SLOT(slotBookMarkCurrentFilter()));
    connect(this, SIGNAL(rejected()), SLOT(slotOnReject()));

    KConfigGroup group( KSharedConfig::openConfig(), "filterdialog");
    d->uiFilterDialog.checkBoxPreview->setChecked(group.readEntry("showPreview", true));

    d->uiFilterDialog.chkFilterSelectedFrames->setChecked(d->filterManager->filterAllSelectedFrames());

    //Handle create mask toggle based on state of chkFilterSelectedFrames
    connect(d->uiFilterDialog.chkFilterSelectedFrames, &QCheckBox::toggled, [this](const bool state){
        if (d->currentFilter) {
            d->uiFilterDialog.pushButtonCreateMaskEffect->setEnabled(!state && d->currentFilter->supportsAdjustmentLayers());
        }
    });

    d->uiFilterDialog.chkFilterSelectedFrames->setToolTip(i18n("In addition to filtering the currently visible frame, \nfilter all other keyframe selected in the Animation Timeline docker."));

    // ImageStudio: PS sizes each dialog to its settings, so no saved Krita geometry
    buildPsLayout();
    connect(&d->updateCompressor, SIGNAL(timeout()), this, SLOT(updatePreview()));

    // ImageStudio: the preview only filters what is on screen, so refresh
    // it when the user pans or zooms while the dialog is open.
    if (KisCanvas2 *canvas = view->canvasBase()) {
        connect(canvas, SIGNAL(sigRegionOfInterestChanged(QRect)), this, SLOT(slotCanvasRegionChanged()));
    }

}

KisDlgFilter::~KisDlgFilter()
{
    delete d;
}

void KisDlgFilter::setFilter(KisFilterSP f, KisFilterConfigurationSP overrideDefaultConfig)
{
    Q_ASSERT(f);
    setDialogTitle(f);
    d->uiFilterDialog.filterSelection->setFilter(f, overrideDefaultConfig);
    arrangeForFilter();
    const bool multiframeEnabled = d->uiFilterDialog.chkFilterSelectedFrames->isChecked();
    d->uiFilterDialog.pushButtonCreateMaskEffect->setEnabled(f->supportsAdjustmentLayers() && !multiframeEnabled);
    d->currentFilter = f;
    d->updateCompressor.start();
}

void KisDlgFilter::setDialogTitle(KisFilterSP filter)
{
    // PS: the title is just the command's name ("Hue/Saturation", "Gaussian Blur")
    QString name = filter.isNull() ? i18nc("@title:window", "Filter")
                 : (!filter->menuEntry().isEmpty() ? filter->menuEntry() : filter->name());
    name.replace(QLatin1String("&&"), QStringLiteral("\u0001"));
    name.remove(QLatin1Char('&'));
    name.replace(QChar(0x0001), QLatin1Char('&'));
    if (name.endsWith(QLatin1String("..."))) name.chop(3);
    setWindowTitle(name);
}

QRect KisDlgFilter::visiblePreviewRect() const
{
    KisCanvas2 *canvas = d->view->canvasBase();
    if (!canvas || !d->node || !d->node->paintDevice()) return QRect();

    // regionOfInterest() is the visible part of the image plus a margin,
    // in image pixels.
    const QRect roi = canvas->regionOfInterest();
    if (roi.isEmpty()) return QRect();

    const QRect layerRect = d->node->paintDevice()->extent() & canvas->image()->bounds();
    if (roi.contains(layerRect)) return QRect(); // whole layer is visible anyway

    return roi;
}

void KisDlgFilter::slotCanvasRegionChanged()
{
    if (!d->dialogOnly && d->uiFilterDialog.checkBoxPreview->isChecked() && d->filterManager->isPreviewPartial()) {
        d->updateCompressor.start();
    }
}

void KisDlgFilter::startApplyingFilter(KisFilterConfigurationSP config, const QRect &previewRect)
{
    if (!d->uiFilterDialog.filterSelection->configuration()) return;

    if (d->node->inherits("KisPaintLayer")) {
        config->setChannelFlags(qobject_cast<KisPaintLayer*>(d->node.data())->channelLockFlags());
    }

    d->filterManager->apply(config, previewRect);
}

void KisDlgFilter::updatePreview()
{
    KisFilterConfigurationSP config = d->uiFilterDialog.filterSelection->configuration();
    if (!config) return;

    bool maskCreationAllowed = !d->currentFilter || d->currentFilter->configurationAllowedForMask(config);
    const bool multiframeEnabled = d->uiFilterDialog.chkFilterSelectedFrames->isChecked();
    d->uiFilterDialog.pushButtonCreateMaskEffect->setEnabled(maskCreationAllowed && !multiframeEnabled);

    if (d->previewBox && d->previewBox->isVisible()) {
        d->previewBox->setConfiguration(config);
    }
    if (d->diagram && d->diagram->isVisible()) {
        d->diagram->setFilter(d->currentFilter, config);
    }

    // PS's legacy filters (Twirl, Wave, Mosaic, Wind...) never touch the
    // layer while the dialog is open: re-filtering the whole layer and
    // recompositing the document on every slider tick is what made them lag
    if (!d->dialogOnly && d->uiFilterDialog.checkBoxPreview->isChecked()) {
        KisFilterConfigurationSP config(d->uiFilterDialog.filterSelection->configuration());
        startApplyingFilter(config, visiblePreviewRect());
    }

    d->uiFilterDialog.buttonBox->button(QDialogButtonBox::Ok)->setEnabled(true);
}

void KisDlgFilter::adjustSize()
{
    QWidget::adjustSize();
}

void KisDlgFilter::slotFilterWidgetSizeChanged()
{
    QMetaObject::invokeMethod(this, "adjustSize", Qt::QueuedConnection);
}

void KisDlgFilter::slotOnAccept()
{
    if (!d->filterManager->isStrokeRunning()) {
        KisFilterConfigurationSP config(d->uiFilterDialog.filterSelection->configuration());
        startApplyingFilter(config);
    }

    d->filterManager->setFilterAllSelectedFrames(d->uiFilterDialog.chkFilterSelectedFrames->isChecked());
    d->filterManager->finish();

    d->uiFilterDialog.buttonBox->button(QDialogButtonBox::Ok)->setEnabled(false);

    KisConfig(false).setShowFilterGallery(d->uiFilterDialog.filterSelection->isFilterGalleryVisible());
}

void KisDlgFilter::slotOnReject()
{
    if (d->filterManager->isStrokeRunning()) {
        d->filterManager->cancelRunningStroke();
    }

    KisConfig(false).setShowFilterGallery(d->uiFilterDialog.filterSelection->isFilterGalleryVisible());
}

void KisDlgFilter::createMask()
{
    if (d->node->inherits("KisMask")) return;

    if (d->filterManager->isStrokeRunning()) {
        d->filterManager->cancelRunningStroke();
        if (!d->view->blockUntilOperationsFinished(d->view->image())) {
            updatePreview();
            return;
        }
    }

    KisLayer *layer = qobject_cast<KisLayer*>(d->node.data());
    KisFilterMaskSP mask = new KisFilterMask(d->view->image(), i18n("Filter Mask"));
    mask->setName(d->currentFilter->name());
    mask->initSelection(d->view->selection(), layer);
    mask->setFilter(d->uiFilterDialog.filterSelection->configuration()->cloneWithResourcesSnapshot());

    Q_ASSERT(layer->allowAsChild(mask));

    KisNodeCommandsAdapter adapter(d->view);
    adapter.addNode(mask, layer, layer->lastChild());

    close();
}

void KisDlgFilter::enablePreviewToggled(bool checked)
{
    if (checked) {
        d->updateCompressor.start();
    } else if (d->filterManager->isStrokeRunning()) {
        d->filterManager->cancelRunningStroke();
    }

    KConfigGroup group( KSharedConfig::openConfig(), "filterdialog");
    group.writeEntry("showPreview", checked);

    group.config()->sync();
}

void KisDlgFilter::filterSelectionChanged()
{
    KisFilterSP filter = d->uiFilterDialog.filterSelection->currentFilter();
    setDialogTitle(filter);
    d->currentFilter = filter;
    const bool multiframeEnabled = d->uiFilterDialog.chkFilterSelectedFrames->isChecked();
    d->uiFilterDialog.pushButtonCreateMaskEffect->setEnabled(filter.isNull() ? false : (filter->supportsAdjustmentLayers() && !multiframeEnabled));
    d->updateCompressor.start();
}

// ------------------------------------------------------------ ImageStudio

void KisDlgFilter::buildPsLayout()
{
    Ui_FilterDialog &ui = d->uiFilterDialog;
    QVBoxLayout *outer = ui.verticalLayout;

    // empty the Krita layout (widgets stay alive; only layout items go)
    outer->removeWidget(ui.filterSelection);
    while (QLayoutItem *it = outer->takeAt(0)) {
        if (QLayout *l = it->layout()) {
            while (QLayoutItem *c = l->takeAt(0)) delete c;
        }
        delete it;
    }

    // Krita-only extras: the filter gallery, multiframe and Create Filter Mask
    // aren't in PS's dialogs (filter masks live in Layer > Layer Mask)
    ui.filterGalleryToggle->hide();
    ui.filterSelection->showFilterGallery(false);
    ui.chkFilterSelectedFrames->hide();
    ui.pushButtonCreateMaskEffect->hide();

    outer->setContentsMargins(12, 12, 12, 12);
    QHBoxLayout *root = new QHBoxLayout();
    root->setSpacing(18);
    outer->addLayout(root);
    // left column: PS preview box (Filter menu only), then the settings
    QVBoxLayout *left = new QVBoxLayout();
    left->setSpacing(10);
    d->previewBox = new IsFilterPreviewBox(d->view, d->node, this);
    d->previewBox->hide();
    left->addWidget(d->previewBox, 0, Qt::AlignHCenter);
    left->addWidget(ui.filterSelection, 1);
    root->addLayout(left, 1);

    QVBoxLayout *col = new QVBoxLayout();
    col->setSpacing(8);
    root->addLayout(col);

    ui.buttonBox->setOrientation(Qt::Vertical);
    ui.buttonBox->setCenterButtons(false);
    for (QAbstractButton *b : ui.buttonBox->buttons()) {
        b->setMinimumWidth(80);
        if (QPushButton *pb = qobject_cast<QPushButton *>(b)) pb->setAutoDefault(false);
    }
    ui.buttonBox->button(QDialogButtonBox::Ok)->setDefault(true);
    col->addWidget(ui.buttonBox);

    d->sideExtras = new QVBoxLayout();
    d->sideExtras->setSpacing(8);
    d->sideExtras->setContentsMargins(0, 6, 0, 0);
    col->addLayout(d->sideExtras);
    col->addStretch(1);

    d->sideBottom = new QVBoxLayout();
    d->sideBottom->setSpacing(8);
    col->addLayout(d->sideBottom);
    d->diagram = new IsFilterDiagram(this);
    d->diagram->hide();
    col->addWidget(d->diagram, 0, Qt::AlignHCenter);
    col->addWidget(ui.checkBoxPreview);

    // Alt turns Cancel into Reset, as in PS
    installEventFilter(this);
}

void KisDlgFilter::arrangeForFilter()
{
    Ui_FilterDialog &ui = d->uiFilterDialog;
    KisFilterSelectorWidget *sel = ui.filterSelection;

    // pieces from the previous settings widget
    for (QPointer<QWidget> w : d->movedWidgets) if (w) w->deleteLater();
    d->movedWidgets.clear();

    QWidget *cfg = sel->configurationWidget();
    const QString id = sel->currentFilter() ? sel->currentFilter()->id() : QString();

    // the settings widget's own preset menu, if it has one (Hue/Saturation, Curves)
    QComboBox *ownPreset = nullptr;
    if (cfg) {
        Q_FOREACH (QComboBox *c, cfg->findChildren<QComboBox *>()) {
            if (c->property("imagestudioPresetCombo").toBool()) { ownPreset = c; break; }
        }
    }
    // Filter menu dialogs get the preview box, adjustments don't (PS)
    if (d->previewBox) {
        const bool box = IsFilterPreviewBox::wantsPreviewBox(sel->currentFilter());
        d->previewBox->setVisible(box);
        d->previewBox->setFilter(box ? sel->currentFilter() : KisFilterSP(),
                                 box ? sel->configuration() : KisFilterConfigurationSP());
    }
    d->dialogOnly = IsFilterPreviewBox::previewsInDialogOnly(sel->currentFilter());
    if (d->previewBox) d->previewBox->setWide(d->dialogOnly);
    ui.checkBoxPreview->setVisible(!d->dialogOnly);
    if (d->dialogOnly && d->filterManager->isStrokeRunning()) {
        d->filterManager->cancelRunningStroke();
    }
    if (d->diagram) {
        const bool diagram = IsFilterDiagram::wantsDiagram(sel->currentFilter());
        d->diagram->setVisible(diagram);
        if (diagram) d->diagram->setFilter(sel->currentFilter(), sel->configuration());
    }

    const bool presetRow = psHasPresetRow(id);
    QHBoxLayout *row = sel->setImageStudioMode(presetRow && !ownPreset);

    if (!d->gear) {
        d->gear = new QToolButton(this);
        d->gear->setAutoRaise(true);
        d->gear->setIcon(gearIcon(palette()));
        d->gear->setIconSize(QSize(22, 20));
        d->gear->setPopupMode(QToolButton::InstantPopup);
        d->gear->setStyleSheet("QToolButton::menu-indicator { image: none; }");
        d->gear->setToolTip(i18n("Preset options"));
        QMenu *m = new QMenu(d->gear);
        m->addAction(i18n("Load Preset..."), this, [this]() { loadPreset(); });
        m->addAction(i18n("Save Preset..."), this, [this]() { savePreset(); });
        d->gear->setMenu(m);
    }
    if (presetRow) {
        QHBoxLayout *target = row;
        if (ownPreset && ownPreset->parentWidget() && ownPreset->parentWidget()->layout()) {
            // find the layout that holds the widget's own preset menu
            Q_FOREACH (QHBoxLayout *l, ownPreset->parentWidget()->findChildren<QHBoxLayout *>()) {
                if (l->indexOf(ownPreset) >= 0) { target = l; break; }
            }
            if (target == row) {
                Q_FOREACH (QLayout *l, ownPreset->parentWidget()->layout()->findChildren<QLayout *>()) {
                    QHBoxLayout *h = qobject_cast<QHBoxLayout *>(l);
                    if (h && h->indexOf(ownPreset) >= 0) { target = h; break; }
                }
            }
        }
        d->gear->setParent(target->parentWidget() ? target->parentWidget() : this);
        target->addWidget(d->gear);
        d->gear->show();
    } else {
        d->gear->hide();
    }

    // widgets the settings ask to sit in the right-hand column
    if (cfg) {
        Q_FOREACH (QWidget *w, cfg->findChildren<QWidget *>()) {
            if (w->property("imagestudioDialogButton").toBool()) {
                d->sideExtras->addWidget(w);
                w->show();
                d->movedWidgets << w;
            } else if (w->property("imagestudioDialogSideColumn").toBool()) {
                d->sideBottom->addWidget(w);
                w->show();
                d->movedWidgets << w;
            }
        }
    }
    adjustSize();
}

void KisDlgFilter::setAltReset(bool alt)
{
    if (d->altReset == alt) return;
    d->altReset = alt;
    QPushButton *cancel = d->uiFilterDialog.buttonBox->button(QDialogButtonBox::Cancel);
    if (cancel) cancel->setText(alt ? i18n("Reset") : KStandardGuiItem::cancel().text());
}

bool KisDlgFilter::eventFilter(QObject *o, QEvent *e)
{
    if (o == this && e->type() == QEvent::WindowDeactivate) setAltReset(false);
    return QDialog::eventFilter(o, e);
}

void KisDlgFilter::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Alt) setAltReset(true);
    QDialog::keyPressEvent(e);
}

void KisDlgFilter::keyReleaseEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Alt) setAltReset(false);
    QDialog::keyReleaseEvent(e);
}

void KisDlgFilter::savePreset()
{
    KisFilterConfigurationSP config = d->uiFilterDialog.filterSelection->configuration();
    if (!config || !d->currentFilter) return;
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    const QString file = QFileDialog::getSaveFileName(this, i18n("Save Preset"),
                                                      dir + "/" + d->currentFilter->id() + ".ispreset",
                                                      i18n("ImageStudio presets (*.ispreset)"));
    if (file.isEmpty()) return;
    QFile f(file);
    if (f.open(QIODevice::WriteOnly)) f.write(config->toXML().toUtf8());
}

void KisDlgFilter::loadPreset()
{
    if (!d->currentFilter) return;
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    const QString file = QFileDialog::getOpenFileName(this, i18n("Load Preset"), dir,
                                                      i18n("ImageStudio presets (*.ispreset)"));
    if (file.isEmpty()) return;
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly)) return;
    KisFilterConfigurationSP config = d->currentFilter->defaultConfiguration(KisGlobalResourcesInterface::instance());
    QDomDocument doc;
    if (!doc.setContent(f.readAll())) return;
    config->fromXML(doc.documentElement());
    d->uiFilterDialog.filterSelection->setConfiguration(config);
}
