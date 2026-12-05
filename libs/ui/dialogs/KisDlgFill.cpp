/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisDlgFill.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QSpinBox>
#include <QStandardItemModel>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidgetAction>

#include <kconfiggroup.h>
#include <klocalizedstring.h>
#include <ksharedconfig.h>
#include <kundo2magicstring.h>

#include <KoColorSpace.h>
#include <KoCompositeOpRegistry.h>
#include <KoPattern.h>
#include <KisDlgInternalColorSelector.h>
#include <KisViewManager.h>
#include <kis_canvas2.h>
#include <kis_canvas_resource_provider.h>
#include <kis_cmb_composite.h>
#include <kis_display_color_converter.h>
#include <kis_image.h>
#include <kis_node.h>
#include <kis_paint_device.h>
#include <kis_pattern_chooser.h>
#include <kis_processing_visitor.h>
#include <kis_selection.h>
#include <kis_stroke_strategy_undo_command_based.h>
#include <commands_new/kis_processing_command.h>
#include <commands_new/kis_update_command.h>
#include <processing/fill_processing_visitor.h>
#include <tool/kis_resources_snapshot.h>

namespace {

const char *configGroup = "ImageStudioFill";

QIcon patternIcon(const QImage &image, const QSize &size)
{
    QPixmap px(size);
    px.fill(Qt::transparent);
    QPainter p(&px);
    if (!image.isNull()) {
        // tile the pattern so small patterns still read as a pattern
        p.fillRect(px.rect(), QBrush(QPixmap::fromImage(image)));
    }
    p.setPen(QColor(0, 0, 0, 120));
    p.drawRect(px.rect().adjusted(0, 0, -1, -1));
    return QIcon(px);
}

}

KisDlgFill::KisDlgFill(const KoColor &initialCustomColor, const KoColorSpace *layerSpace,
                       const QImage &patternPreview, QWidget *parent)
    : QDialog(parent)
    , m_customColor(initialCustomColor)
{
    setWindowTitle(i18n("Fill"));

    KConfigGroup cfg = KSharedConfig::openConfig()->group(configGroup);

    QWidget *content = new QWidget;
    QVBoxLayout *col = new QVBoxLayout(content);
    col->setContentsMargins(0, 0, 0, 0);

    // Contents
    QGroupBox *contentsBox = new QGroupBox(i18n("Contents"));
    QFormLayout *contentsForm = new QFormLayout(contentsBox);
    m_contents = new QComboBox;
    m_contents->addItem(i18n("Foreground Color"), int(ForegroundColor));
    m_contents->addItem(i18n("Background Color"), int(BackgroundColor));
    m_contents->addItem(i18n("Color..."), int(CustomColor));
    m_contents->insertSeparator(m_contents->count());
    m_contents->addItem(i18n("Content-Aware"), int(ContentAware));
    m_contents->addItem(i18n("Pattern"), int(Pattern));
    m_contents->addItem(i18n("History"), int(History));
    m_contents->insertSeparator(m_contents->count());
    m_contents->addItem(i18n("Black"), int(Black));
    m_contents->addItem(i18n("50% Gray"), int(Gray50));
    m_contents->addItem(i18n("White"), int(White));
    if (QStandardItemModel *model = qobject_cast<QStandardItemModel *>(m_contents->model())) {
        // Content-Aware and History are not built yet
        for (int c : {int(ContentAware), int(History)}) {
            QStandardItem *item = model->item(m_contents->findData(c));
            if (!item) continue;
            item->setEnabled(false);
            item->setToolTip(i18n("Not available yet"));
        }
    }
    m_contents->setMinimumWidth(200);
    contentsForm->addRow(i18n("Contents:"), m_contents);

    m_patternButton = new QToolButton;
    m_patternButton->setPopupMode(QToolButton::InstantPopup);
    m_patternButton->setIconSize(QSize(32, 32));
    m_patternButton->setToolTip(i18n("Choose the pattern to fill with"));
    m_patternLabel = new QLabel(i18n("Custom Pattern:"));
    contentsForm->addRow(m_patternLabel, m_patternButton);
    setPatternPreview(patternPreview);
    col->addWidget(contentsBox);

    // Blending
    QGroupBox *blendBox = new QGroupBox(i18n("Blending"));
    QFormLayout *blendForm = new QFormLayout(blendBox);
    m_mode = new KisCompositeOpComboBox;
    if (layerSpace) m_mode->validate(layerSpace);
    m_mode->selectCompositeOp(KoCompositeOpRegistry::instance().getKoID(
        cfg.readEntry("Mode", QString(COMPOSITE_OVER))));
    blendForm->addRow(i18n("Mode:"), m_mode);

    QWidget *opacityRow = new QWidget;
    QHBoxLayout *opacityLayout = new QHBoxLayout(opacityRow);
    opacityLayout->setContentsMargins(0, 0, 0, 0);
    m_opacity = new QSpinBox;
    m_opacity->setRange(1, 100);
    m_opacity->setValue(cfg.readEntry("Opacity", 100));
    opacityLayout->addWidget(m_opacity);
    opacityLayout->addWidget(new QLabel(i18n("%")));
    opacityLayout->addStretch(1);
    blendForm->addRow(i18n("Opacity:"), opacityRow);

    m_preserve = new QCheckBox(i18n("Preserve Transparency"));
    m_preserve->setChecked(cfg.readEntry("PreserveTransparency", false));
    blendForm->addRow(QString(), m_preserve);
    col->addWidget(blendBox);
    col->addStretch(1);

    // OK / Cancel on the right
    QHBoxLayout *main = new QHBoxLayout(this);
    main->addWidget(content, 1);
    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, Qt::Vertical);
    connect(buttons, &QDialogButtonBox::accepted, this, [this]() { saveSettings(); accept(); });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    QVBoxLayout *right = new QVBoxLayout;
    right->addWidget(buttons);
    right->addStretch(1);
    main->addLayout(right);
    setSizeGripEnabled(false);

    int last = cfg.readEntry("Contents", int(ForegroundColor));
    if (last == ContentAware || last == History || last < 0 || last > White) last = ForegroundColor;
    m_lastContents = last;
    m_contents->setCurrentIndex(m_contents->findData(last));
    contentsChanged();
    connect(m_contents, qOverload<int>(&QComboBox::activated), this, [this]() {
        if (options().contents == CustomColor) pickCustomColor();
        contentsChanged();
    });
}

void KisDlgFill::setPatternPreview(const QImage &image)
{
    m_patternButton->setIcon(patternIcon(image, QSize(32, 32)));
}

void KisDlgFill::contentsChanged()
{
    const bool pattern = options().contents == Pattern;
    m_patternLabel->setEnabled(pattern);
    m_patternButton->setEnabled(pattern);
    if (pattern && !m_patternButton->menu()) {
        // build the pattern picker on first use
        QMenu *menu = new QMenu(m_patternButton);
        KisPatternChooser *chooser = new KisPatternChooser(menu);
        chooser->setMinimumSize(300, 250);
        QWidgetAction *action = new QWidgetAction(menu);
        action->setDefaultWidget(chooser);
        menu->addAction(action);
        if (m_pattern) chooser->setCurrentPattern(m_pattern);
        connect(chooser, &KisPatternChooser::resourceSelected, this, [this, menu](KoResourceSP res) {
            m_pattern = res;
            if (KoPatternSP p = res.dynamicCast<KoPattern>()) setPatternPreview(p->pattern());
            menu->hide();
        });
        m_patternButton->setMenu(menu);
    }
    m_lastContents = options().contents;
}

void KisDlgFill::pickCustomColor()
{
    KisDlgInternalColorSelector::Config config;
    config.modal = true;
    KisDlgInternalColorSelector dialog(this, m_customColor, config, i18n("Color Picker (Fill Color)"));
    if (dialog.exec() == QDialog::Accepted) {
        m_customColor = dialog.getCurrentColor();
    } else {
        // cancelling the picker goes back to the previous choice, as the
        // classic editor does
        const int prev = m_lastContents == CustomColor ? ForegroundColor : m_lastContents;
        m_contents->setCurrentIndex(m_contents->findData(prev));
    }
}

KisDlgFill::Options KisDlgFill::options() const
{
    Options o;
    bool ok = false;
    const int i = m_contents->currentData().toInt(&ok);
    o.contents = ok ? Contents(qBound(0, i, int(White))) : ForegroundColor;
    o.color = m_customColor;
    o.pattern = m_pattern;
    o.compositeOp = m_mode->selectedCompositeOp().id();
    o.opacity = m_opacity->value();
    o.preserveTransparency = m_preserve->isChecked();
    return o;
}

void KisDlgFill::saveSettings() const
{
    KConfigGroup cfg = KSharedConfig::openConfig()->group(configGroup);
    const Options o = options();
    cfg.writeEntry("Contents", int(o.contents));
    cfg.writeEntry("Mode", o.compositeOp);
    cfg.writeEntry("Opacity", o.opacity);
    cfg.writeEntry("PreserveTransparency", o.preserveTransparency);
}

void KisDlgFill::run(KisViewManager *view)
{
    if (!view || !view->image()) return;
    KisNodeSP node = view->activeNode();
    if (!node || !node->hasEditablePaintDevice()) return;
    if (!view->blockUntilOperationsFinished(view->image())) return;

    KisCanvasResourceProvider *provider = view->canvasResourceProvider();
    const KoColorSpace *cs = node->paintDevice() ? node->paintDevice()->colorSpace() : view->image()->colorSpace();
    KoPatternSP currentPattern = provider->currentPattern();

    KisDlgFill dialog(provider->fgColor(), cs,
                      currentPattern ? currentPattern->pattern() : QImage(),
                      view->mainWindowAsQWidget());
    dialog.m_pattern = currentPattern;
    if (dialog.exec() != QDialog::Accepted) return;
    const Options o = dialog.options();

    KisImageSP image = view->image();
    KisResourcesSnapshotSP resources =
        new KisResourcesSnapshot(image, node, provider->resourceManager());

    bool usePattern = false;
    bool useBg = false;
    switch (o.contents) {
    case BackgroundColor: useBg = true; break;
    case CustomColor: resources->setFGColorOverride(o.color); break;
    case Pattern:
        usePattern = true;
        if (o.pattern) provider->slotPatternActivated(o.pattern);
        resources = new KisResourcesSnapshot(image, node, provider->resourceManager());
        break;
    case Black: resources->setFGColorOverride(KoColor(Qt::black, cs)); break;
    case Gray50: resources->setFGColorOverride(KoColor(QColor(128, 128, 128), cs)); break;
    case White: resources->setFGColorOverride(KoColor(Qt::white, cs)); break;
    default: break;
    }

    KisStrokeStrategyUndoCommandBased *strategy =
        new KisStrokeStrategyUndoCommandBased(kundo2_i18n("Fill"), false, image.data());
    strategy->setSupportsWrapAroundMode(true);
    KisStrokeId strokeId = image->startStroke(strategy);
    KIS_SAFE_ASSERT_RECOVER_RETURN(strokeId);

    QSharedPointer<QRect> dirtyRect(new QRect);
    FillProcessingVisitor *visitor = new FillProcessingVisitor(nullptr, view->selection(), resources);
    visitor->setSeedPoint(QPoint(0, 0));
    visitor->setSelectionOnly(true);
    visitor->setOutDirtyRect(dirtyRect);
    visitor->setUsePattern(usePattern);
    visitor->setUseBgColor(useBg);
    visitor->setUseCustomBlendingOptions(true);
    visitor->setCustomOpacity(o.opacity / 100.0);
    visitor->setCustomCompositeOp(o.compositeOp);
    visitor->setPreserveTransparency(o.preserveTransparency);

    image->addJob(strokeId, new KisStrokeStrategyUndoCommandBased::Data(
        KUndo2CommandSP(new KisProcessingCommand(visitor, node)),
        false, KisStrokeJobData::SEQUENTIAL, KisStrokeJobData::EXCLUSIVE));
    image->addJob(strokeId, new KisStrokeStrategyUndoCommandBased::Data(
        KUndo2CommandSP(new KisUpdateCommand(node, dirtyRect, image.data())),
        false, KisStrokeJobData::SEQUENTIAL, KisStrokeJobData::EXCLUSIVE));
    image->endStroke(strokeId);
}
