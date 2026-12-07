/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "KisPsPreferencesPages.h"

#include <QAbstractButton>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QStandardItemModel>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QStyle>
#include <QTabWidget>
#include <QTableWidget>
#include <QThread>
#include <QToolButton>
#include <QVBoxLayout>

#include <klocalizedstring.h>

#include <KoColor.h>
#include <KoColorSpaceRegistry.h>
#include <KoFileDialog.h>
#include <KisProofingConfiguration.h>
#include <kis_color_button.h>
#include <kis_config.h>
#include <kis_image_config.h>
#include <kis_file_name_requester.h>
#include <opengl/kis_opengl.h>

#include "kis_dlg_preferences.h"

namespace KisPsPrefs
{

QWidget *createPage(QVBoxLayout **layout)
{
    QScrollArea *scroll = new QScrollArea();
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    QWidget *content = new QWidget(scroll);
    QVBoxLayout *l = new QVBoxLayout(content);
    l->setContentsMargins(4, 0, 8, 8);
    l->setSpacing(10);
    scroll->setWidget(content);
    if (layout) *layout = l;
    return scroll;
}

QLabel *ownTag()
{
    QLabel *tag = new QLabel(i18nc("small tag on settings that only ImageStudio has", "ImageStudio"));
    tag->setObjectName("imagestudioOwnSettingTag");
    QFont f = tag->font();
    f.setPointSizeF(f.pointSizeF() * 0.85);
    tag->setFont(f);
    tag->setStyleSheet(QStringLiteral("color: #8ab4f8;"));
    tag->setToolTip(i18n("A setting ImageStudio has and Photoshop does not."));
    return tag;
}

QGroupBox *group(const QString &title, bool ownSetting, QVBoxLayout **layout)
{
    QGroupBox *box = new QGroupBox(title);
    QVBoxLayout *l = new QVBoxLayout(box);
    l->setSpacing(6);
    if (ownSetting) {
        QHBoxLayout *tagRow = new QHBoxLayout();
        tagRow->setContentsMargins(0, 0, 0, 0);
        tagRow->addStretch(1);
        tagRow->addWidget(ownTag());
        l->addLayout(tagRow);
    }
    if (layout) *layout = l;
    return box;
}

static QString plannedTip()
{
    return i18n("Not available yet. This Photoshop setting is planned for a later ImageStudio build.");
}

QCheckBox *plannedCheck(const QString &text)
{
    QCheckBox *c = new QCheckBox(text);
    c->setEnabled(false);
    c->setToolTip(plannedTip());
    return c;
}

QComboBox *plannedCombo(const QStringList &items)
{
    QComboBox *c = new QComboBox();
    c->addItems(items);
    c->setEnabled(false);
    c->setToolTip(plannedTip());
    c->setMinimumWidth(200);
    return c;
}

QLayout *row(const QString &label, QWidget *field, int labelWidth, QWidget *extra)
{
    QHBoxLayout *l = new QHBoxLayout();
    l->setContentsMargins(0, 0, 0, 0);
    QLabel *lbl = new QLabel(label);
    lbl->setMinimumWidth(labelWidth);
    lbl->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    lbl->setBuddy(field);
    if (!field->isEnabled()) {
        lbl->setEnabled(false);
    }
    l->addWidget(lbl);
    l->addWidget(field);
    if (extra) {
        l->addWidget(extra);
    }
    l->addStretch(1);
    return l;
}

void adopt(QWidget *widget, QBoxLayout *into)
{
    if (!widget || !into) return;
    const bool wasHidden = widget->isHidden();
    into->addWidget(widget); // reparents; the old layout forgets the widget
    widget->setHidden(wasHidden);
}

QWidget *infoNote(const QString &text)
{
    QWidget *w = new QWidget();
    QHBoxLayout *l = new QHBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    QLabel *icon = new QLabel();
    icon->setPixmap(w->style()->standardIcon(QStyle::SP_MessageBoxInformation).pixmap(22, 22));
    icon->setAlignment(Qt::AlignTop);
    QLabel *lbl = new QLabel(text);
    lbl->setWordWrap(true);
    l->addWidget(icon);
    l->addWidget(lbl, 1);
    return w;
}

void setDescription(QWidget *widget, const QString &title, const QString &text)
{
    widget->setProperty("isDescriptionTitle", title);
    widget->setProperty("isDescriptionText", text);
}

} // namespace KisPsPrefs

using namespace KisPsPrefs;

// ---------------------------------------------------------------------------
// Performance

namespace
{
// Photoshop's tile size labels and the GPU texture tile ImageStudio uses for
// each (8-bit RGBA texture memory per tile: 128 px = 64K, 256 px = 256K,
// 512 px = 1024K).
struct TileChoice {
    const char *label;
    int pixels;
};
const TileChoice tileChoices[] = {{"128K", 128}, {"256K", 256}, {"1024K", 512}};

int maxCacheLevelsForTile(int tilePixels)
{
    // The canvas keeps (1 << levels) pixels of overlap around each tile, so
    // deeper levels need bigger tiles: 128 px -> 4, 256 px -> 5, 512 px -> 6.
    return tilePixels >= 512 ? 6 : tilePixels >= 256 ? 5 : 4;
}
} // namespace

int KisPsPerformancePage::tileSizeForIndex(int index)
{
    return tileChoices[qBound(0, index, 2)].pixels;
}

KisPsPerformancePage::KisPsPerformancePage(PerformanceTab *performance, DisplaySettingsTab *display, GeneralTab *general, QWidget *parent)
    : QWidget(parent)
    , m_performance(performance)
    , m_display(display)
    , m_general(general)
{
    QVBoxLayout *page = new QVBoxLayout(this);
    page->setContentsMargins(0, 0, 0, 0);
    page->setSpacing(10);

    // --- Memory Usage + Graphics Processor Settings, side by side
    QHBoxLayout *top = new QHBoxLayout();
    top->setSpacing(12);

    QVBoxLayout *memL = nullptr;
    QGroupBox *mem = group(i18n("Memory Usage"), false, &memL);
    const int totalMb = KisImageConfig::totalRAM();
    QLabel *available = new QLabel(i18n("%1 MB", totalMb));
    memL->addLayout(row(i18n("Available RAM:"), available, 150));
    QLabel *ideal = new QLabel(i18n("%1-%2 MB", int(totalMb * 0.55), int(totalMb * 0.72)));
    memL->addLayout(row(i18n("Ideal Range:"), ideal, 150));

    m_memoryMb = new QSpinBox();
    m_memoryMb->setRange(qMax(1, totalMb / 100), totalMb);
    m_memoryMb->setButtonSymbols(QAbstractSpinBox::NoButtons);
    m_memoryMb->setMinimumWidth(80);
    m_memoryMb->setKeyboardTracking(false);
    m_memoryPercent = new QLabel();
    memL->addLayout(row(i18n("Let ImageStudio Use:"), m_memoryMb, 150, m_memoryPercent));
    setDescription(m_memoryMb, i18n("Let ImageStudio Use"),
                   i18n("How much of your computer's memory ImageStudio may use before it moves image data to the scratch disk. "
                        "Photoshop's default is 70%; more than 85% can leave too little for other applications. Needs restart."));

    QHBoxLayout *sliderRow = new QHBoxLayout();
    QToolButton *minus = new QToolButton();
    minus->setText(QStringLiteral("−"));
    minus->setAutoRaise(true);
    QToolButton *plus = new QToolButton();
    plus->setText(QStringLiteral("+"));
    plus->setAutoRaise(true);
    m_memorySlider = new QSlider(Qt::Horizontal);
    m_memorySlider->setRange(1, 100);
    m_memorySlider->setMinimumWidth(220);
    setDescription(m_memorySlider, i18n("Let ImageStudio Use"), m_memoryMb->property("isDescriptionText").toString());
    sliderRow->addSpacing(40);
    sliderRow->addWidget(minus);
    sliderRow->addWidget(m_memorySlider);
    sliderRow->addWidget(plus);
    sliderRow->addStretch(1);
    memL->addLayout(sliderRow);
    memL->addStretch(1);
    connect(minus, &QToolButton::clicked, this, [this]() { m_memorySlider->setValue(m_memorySlider->value() - 1); });
    connect(plus, &QToolButton::clicked, this, [this]() { m_memorySlider->setValue(m_memorySlider->value() + 1); });
    connect(m_memorySlider, &QSlider::valueChanged, this, &KisPsPerformancePage::slotMemorySliderMoved);
    connect(m_memoryMb, qOverload<int>(&QSpinBox::valueChanged), this, &KisPsPerformancePage::slotMemoryMbEdited);
    connect(m_performance->sliderMemoryLimit, SIGNAL(valueChanged(double)), this, SLOT(slotMemoryPercentChanged()));
    top->addWidget(mem, 1);

    QVBoxLayout *gpuL = nullptr;
    QGroupBox *gpu = group(i18n("Graphics Processor Settings"), false, &gpuL);
    gpuL->addWidget(new QLabel(i18n("Detected Graphics Processor:")));
    QString gpuName = KisOpenGL::currentRenderer();
    if (!KisOpenGL::currentVendor().isEmpty() && !gpuName.contains(KisOpenGL::currentVendor(), Qt::CaseInsensitive)) {
        gpuName += QStringLiteral(" (%1)").arg(KisOpenGL::currentVendor());
    }
    if (gpuName.trimmed().isEmpty()) {
        gpuName = i18n("No graphics processor detected");
    }
    QLabel *gpuLabel = new QLabel(gpuName);
    gpuLabel->setWordWrap(true);
    gpuLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    gpuL->addWidget(gpuLabel);
    m_useGpu = new QCheckBox(i18n("Use Graphics Processor"));
    setDescription(m_useGpu, i18n("Use Graphics Processor"),
                   i18n("Draws the canvas with your graphics processor: faster zooming, panning and rotating. "
                        "Turn off only if the canvas shows glitches. Needs restart."));
    gpuL->addWidget(m_useGpu);
    QPushButton *advanced = new QPushButton(i18n("Advanced Settings..."));
    advanced->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    gpuL->addWidget(advanced);
    gpuL->addStretch(1);
    top->addWidget(gpu, 1);
    page->addLayout(top);

    connect(m_useGpu, &QCheckBox::toggled, m_display->grpOpenGL, &QGroupBox::setChecked);
    connect(m_display->grpOpenGL, &QGroupBox::toggled, m_useGpu, &QCheckBox::setChecked);

    // --- History & Cache
    QGroupBox *cache = new QGroupBox(i18n("History & Cache"));
    QHBoxLayout *cacheL = new QHBoxLayout(cache);
    cacheL->setSpacing(24);

    QVBoxLayout *presets = new QVBoxLayout();
    presets->addWidget(new QLabel(i18n("Optimize Cache Levels and Tile Size for:")));
    const QStringList presetNames = {i18n("Web / UI Design"), i18n("Default / Photos"), i18n("Huge Pixel Dimensions")};
    const QStringList presetHelp = {
        i18n("Many layers of small to medium images, such as screen and web design: Cache Levels 2, Cache Tile Size 128K."),
        i18n("Retouching photos from a phone or camera: Cache Levels 4, Cache Tile Size 256K."),
        i18n("Very large documents such as panoramas and matte paintings: Cache Levels 6, Cache Tile Size 1024K.")};
    for (int i = 0; i < presetNames.size(); i++) {
        QPushButton *b = new QPushButton(presetNames[i]);
        setDescription(b, presetNames[i], presetHelp[i]);
        presets->addWidget(b);
        connect(b, &QPushButton::clicked, this, [this, i]() { slotApplyPreset(i); });
    }

    m_instantPreview = new QCheckBox(i18n("Instant Preview"));
    setDescription(m_instantPreview, i18n("Instant Preview"),
                   i18n("Shows big brush strokes and filters at reduced size first, then finishes them at full size. "
                        "Keeps the pen responsive on large images. Applies to documents opened after OK."));
    QHBoxLayout *ipRow = new QHBoxLayout();
    ipRow->addWidget(m_instantPreview);
    ipRow->addWidget(ownTag());
    ipRow->addStretch(1);
    presets->addSpacing(8);
    presets->addLayout(ipRow);

    QHBoxLayout *forceRow = new QHBoxLayout();
    forceRow->setContentsMargins(22, 0, 0, 0);
    QLabel *alwaysIn = new QLabel(i18nc("Instant Preview: always use it in Filters / Transform / Move", "Always in:"));
    forceRow->addWidget(alwaysIn);
    m_performance->chkFiltersForceLodMode->setText(i18n("Filters"));
    m_performance->chkTransformToolForceLodMode->setText(i18n("Transform"));
    m_performance->chkMoveToolForceLodMode->setText(i18n("Move"));
    adopt(m_performance->chkFiltersForceLodMode, forceRow);
    adopt(m_performance->chkTransformToolForceLodMode, forceRow);
    adopt(m_performance->chkMoveToolForceLodMode, forceRow);
    forceRow->addStretch(1);
    presets->addLayout(forceRow);
    for (QCheckBox *c : {m_performance->chkFiltersForceLodMode, m_performance->chkTransformToolForceLodMode, m_performance->chkMoveToolForceLodMode}) {
        setDescription(c, i18n("Instant Preview"),
                       i18n("Always use Instant Preview in filter dialogs, Free Transform or the Move tool, even when the image is small."));
    }
    connect(m_instantPreview, &QCheckBox::toggled, alwaysIn, &QWidget::setEnabled);
    presets->addStretch(1);
    cacheL->addLayout(presets, 1);

    QVBoxLayout *values = new QVBoxLayout();
    QSpinBox *history = m_general->m_undoStackSize;
    history->setMinimumWidth(80);
    history->setRange(1, 1000);
    QHBoxLayout *historyRow = new QHBoxLayout();
    QLabel *historyLabel = new QLabel(i18n("History States:"));
    historyLabel->setMinimumWidth(150);
    historyLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    historyRow->addWidget(historyLabel);
    adopt(history, historyRow);
    historyRow->addStretch(1);
    values->addLayout(historyRow);
    setDescription(history, i18n("History States"),
                   i18n("How many steps the History panel keeps (up to 1000). Fewer steps use less memory and scratch disk. "
                        "Photoshop's default is 50."));

    m_cacheLevels = new QComboBox();
    m_cacheLevels->setMinimumWidth(80);
    for (int i = 1; i <= 6; i++) {
        m_cacheLevels->addItem(QString::number(i), i);
    }
    values->addLayout(row(i18n("Cache Levels:"), m_cacheLevels, 150));
    setDescription(m_cacheLevels, i18n("Cache Levels"),
                   i18n("Number of reduced-size copies of each image kept for redraws. Higher levels make zooming and Instant Preview "
                        "faster on big images but use more memory and take longer to open files. Default 4. Needs restart."));

    m_tileSize = new QComboBox();
    m_tileSize->setMinimumWidth(80);
    for (const TileChoice &t : tileChoices) {
        m_tileSize->addItem(QString::fromLatin1(t.label), t.pixels);
    }
    values->addLayout(row(i18n("Cache Tile Size:"), m_tileSize, 150));
    setDescription(m_tileSize, i18n("Cache Tile Size"),
                   i18n("Size of the pieces the canvas is sent to the graphics processor in. Bigger tiles suit big images and filters; "
                        "smaller tiles keep brush strokes on small images snappy. Default 256K. Needs restart."));
    connect(m_tileSize, qOverload<int>(&QComboBox::currentIndexChanged), this, &KisPsPerformancePage::slotTileSizeChanged);

    values->addSpacing(6);
    values->addWidget(infoNote(i18n("Set Cache Levels to 2 or higher for Instant Preview and smooth zooming on large images.")));
    values->addStretch(1);
    cacheL->addLayout(values, 1);
    page->addWidget(cache);

    // --- Multithreaded Compositing + Performance Report
    m_multithreaded = new QCheckBox(i18n("Multithreaded Compositing"));
    setDescription(m_multithreaded, i18n("Multithreaded Compositing"),
                   i18n("Uses all processor cores to combine layers, effects and filters. Turn off only to troubleshoot. "
                        "Advanced Settings sets an exact core limit."));
    page->addWidget(m_multithreaded);
    connect(m_multithreaded, &QCheckBox::toggled, this, &KisPsPerformancePage::slotMultithreadedToggled);
    connect(m_performance->sliderThreadsLimit, SIGNAL(valueChanged(int)), this, SLOT(slotThreadsChanged(int)));

    QHBoxLayout *reportRow = new QHBoxLayout();
    m_performance->chkRecordPerformanceReport->setText(i18n("Record Performance Report (operation timings for Help > Save Performance Report)"));
    adopt(m_performance->chkRecordPerformanceReport, reportRow);
    reportRow->addWidget(ownTag());
    reportRow->addStretch(1);
    page->addLayout(reportRow);
    setDescription(m_performance->chkRecordPerformanceReport, i18n("Record Performance Report"),
                   i18n("Times brush strokes, layer and effect updates, filters, undo and screen redraws while you work. "
                        "Save the results with Help > Save Performance Report. Costs almost nothing when off."));

    // --- Description
    QGroupBox *desc = new QGroupBox(i18n("Description"));
    QVBoxLayout *descL = new QVBoxLayout(desc);
    m_descriptionTitle = new QLabel();
    QFont bold = m_descriptionTitle->font();
    bold.setBold(true);
    m_descriptionTitle->setFont(bold);
    m_descriptionText = new QLabel();
    m_descriptionText->setWordWrap(true);
    m_descriptionText->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    m_descriptionText->setMinimumHeight(56);
    descL->addWidget(m_descriptionTitle);
    descL->addWidget(m_descriptionText, 1);
    page->addWidget(desc);
    page->addStretch(1);

    for (QWidget *w : findChildren<QWidget *>()) {
        if (w->property("isDescriptionTitle").isValid()) {
            w->installEventFilter(this);
        }
    }

    connect(advanced, &QPushButton::clicked, this, [this]() {
        advancedDialog()->exec();
    });

    buildAdvancedDialog();
    load(false);
}

QDialog *KisPsPerformancePage::advancedDialog() const
{
    return m_advanced;
}

void KisPsPerformancePage::buildAdvancedDialog()
{
    m_advanced = new QDialog(this);
    m_advanced->setWindowTitle(i18n("Advanced Graphics Processor Settings"));
    QVBoxLayout *l = new QVBoxLayout(m_advanced);
    QTabWidget *tabs = new QTabWidget(m_advanced);
    l->addWidget(tabs);

    // Graphics Processor: Krita's canvas acceleration settings, display
    // format, frame rate, anti-aliasing and the transform preview style.
    QWidget *gpuTab = nullptr;
    QVBoxLayout *gpuL = nullptr;
    gpuTab = createPage(&gpuL);
    m_display->grpOpenGL->setTitle(i18n("Drawing Mode"));
    adopt(m_display->CanvasAcceleration, gpuL);
    {
        QVBoxLayout *fmtL = nullptr;
        QGroupBox *fmt = group(i18n("Display Format"), false, &fmtL);
        adopt(m_display->HDR, fmtL);
        gpuL->addWidget(fmt);
    }
    m_performance->fpsGroup->setTitle(i18n("Frame Rate Limit"));
    adopt(m_performance->fpsGroup, gpuL);
    m_display->chkCurveAntialiasing->setText(i18n("Anti-alias Guides, Paths and Shape Outlines"));
    m_display->chkSelectionOutlineAntialiasing->setText(i18n("Anti-alias Selection Edges"));
    adopt(m_display->chkCurveAntialiasing, gpuL);
    adopt(m_display->chkSelectionOutlineAntialiasing, gpuL);
    adopt(m_performance->chkTransformToolUseInStackPreview, gpuL);
    gpuL->addWidget(plannedCheck(i18n("Use OpenCL")));
    gpuL->addStretch(1);
    tabs->addTab(gpuTab, i18n("Graphics Processor"));

    // Memory & CPU: core limit and the memory split Krita exposes.
    QWidget *memTab = nullptr;
    QVBoxLayout *memL = nullptr;
    memTab = createPage(&memL);
    QHBoxLayout *tagRow = new QHBoxLayout();
    tagRow->addStretch(1);
    tagRow->addWidget(ownTag());
    memL->addLayout(tagRow);
    adopt(m_performance->groupBox_4, memL);   // Multithreading: CPU limit, frame clones, frame timeout
    m_performance->groupBox_4->setTitle(i18n("Processor"));
    m_performance->groupBox->setTitle(i18n("Memory"));
    adopt(m_performance->groupBox, memL);     // RAM: limit (same as the slider), pool, swap undo after
    memL->addStretch(1);
    tabs->addTab(memTab, i18n("Memory && CPU"));

    // Animation cache
    QWidget *animTab = nullptr;
    QVBoxLayout *animL = nullptr;
    animTab = createPage(&animL);
    adopt(m_performance->AnimationCache, animL);
    animL->addStretch(1);
    tabs->addTab(animTab, i18n("Animation Cache"));

    QDialogButtonBox *bb = new QDialogButtonBox(QDialogButtonBox::Ok, m_advanced);
    connect(bb, &QDialogButtonBox::accepted, m_advanced, &QDialog::accept);
    l->addWidget(bb);
    m_advanced->resize(640, 560);
}

bool KisPsPerformancePage::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::Enter || event->type() == QEvent::FocusIn) {
        QWidget *w = qobject_cast<QWidget *>(watched);
        if (w && m_descriptionTitle) {
            m_descriptionTitle->setText(w->property("isDescriptionTitle").toString());
            m_descriptionText->setText(w->property("isDescriptionText").toString());
        }
    }
    return QWidget::eventFilter(watched, event);
}

void KisPsPerformancePage::load(bool requestDefault)
{
    KisConfig cfg(true);
    m_updating = true;
    const int tile = cfg.openGLTextureSize(requestDefault);
    int tileIndex = 1;
    for (int i = 0; i < 3; i++) {
        if (tileChoices[i].pixels == tile) tileIndex = i;
    }
    m_tileSize->setCurrentIndex(tileIndex);
    updateCacheLevelChoices();
    const int levels = cfg.numMipmapLevels(requestDefault);
    m_cacheLevels->setCurrentIndex(qBound(0, levels - 1, m_cacheLevels->count() - 1));
    m_instantPreview->setChecked(cfg.levelOfDetailEnabled(requestDefault));
    m_useGpu->setChecked(m_display->grpOpenGL->isChecked());
    m_multithreaded->setChecked(m_performance->sliderThreadsLimit->value() > 1 || QThread::idealThreadCount() <= 1);
    m_updating = false;
    updateMemoryWidgets();
    m_descriptionTitle->setText(i18n("Performance"));
    m_descriptionText->setText(i18n("Point at a setting to see what it does."));
}

void KisPsPerformancePage::save()
{
    KisConfig cfg(false);
    cfg.setOpenGLTextureSize(m_tileSize->currentData().toInt());
    cfg.setNumMipmapLevels(m_cacheLevels->currentData().toInt());
    cfg.setLevelOfDetailEnabled(m_instantPreview->isChecked());
}

void KisPsPerformancePage::updateCacheLevelChoices()
{
    const int maxLevels = maxCacheLevelsForTile(m_tileSize->currentData().toInt());
    for (int i = 0; i < m_cacheLevels->count(); i++) {
        if (QStandardItemModel *model = qobject_cast<QStandardItemModel *>(m_cacheLevels->model())) {
            if (QStandardItem *item = model->item(i)) {
                item->setEnabled(i + 1 <= maxLevels);
            }
        }
    }
    if (m_cacheLevels->currentIndex() + 1 > maxLevels) {
        m_cacheLevels->setCurrentIndex(maxLevels - 1);
    }
}

void KisPsPerformancePage::slotTileSizeChanged()
{
    updateCacheLevelChoices();
}

void KisPsPerformancePage::slotApplyPreset(int preset)
{
    // Photoshop's presets: Web/UI 2 levels + small tiles, Photos 4 + the
    // default tile, Huge Pixel Dimensions 6 + big tiles.
    static const int levels[] = {2, 4, 6};
    static const int tiles[] = {0, 1, 2};
    m_tileSize->setCurrentIndex(tiles[preset]);
    updateCacheLevelChoices();
    m_cacheLevels->setCurrentIndex(levels[preset] - 1);
}

void KisPsPerformancePage::updateMemoryWidgets()
{
    const double percent = m_performance->sliderMemoryLimit->value();
    const int totalMb = KisImageConfig::totalRAM();
    QSignalBlocker b1(m_memorySlider);
    QSignalBlocker b2(m_memoryMb);
    m_memorySlider->setValue(qRound(percent));
    m_memoryMb->setValue(qRound(totalMb * percent / 100.0));
    m_memoryPercent->setText(i18nc("memory amount in MB and percent of total", "MB (%1%)", qRound(percent)));
}

void KisPsPerformancePage::slotMemoryPercentChanged()
{
    if (!m_updating) updateMemoryWidgets();
}

void KisPsPerformancePage::slotMemorySliderMoved(int value)
{
    m_performance->sliderMemoryLimit->setValue(value);
    updateMemoryWidgets();
}

void KisPsPerformancePage::slotMemoryMbEdited(int value)
{
    const int totalMb = KisImageConfig::totalRAM();
    if (totalMb <= 0) return;
    m_performance->sliderMemoryLimit->setValue(qBound(1.0, 100.0 * value / totalMb, 100.0));
    updateMemoryWidgets();
}

void KisPsPerformancePage::slotMultithreadedToggled(bool on)
{
    if (m_updating) return;
    m_updating = true;
    if (!on) {
        m_performance->sliderThreadsLimit->setValue(1);
    } else if (m_performance->sliderThreadsLimit->value() <= 1) {
        m_performance->sliderThreadsLimit->setValue(QThread::idealThreadCount());
    }
    m_updating = false;
}

void KisPsPerformancePage::slotThreadsChanged(int value)
{
    if (m_updating) return;
    QSignalBlocker b(m_multithreaded);
    m_multithreaded->setChecked(value > 1);
}

// ---------------------------------------------------------------------------
// Scratch Disks

namespace
{
enum ScratchColumns { ColActive = 0, ColDrive, ColFree, ColInfo, ColCount };

QString startupDriveRoot()
{
    const QString sys = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
    return QStorageInfo(sys).rootPath();
}

QString formatGb(qint64 bytes)
{
    return i18nc("free space in gigabytes", "%1 GB", QString::number(bytes / 1073741824.0, 'f', 2));
}
} // namespace

QString KisPsScratchDisksPage::scratchFolderForDrive(const QString &root, bool startupDrive)
{
    if (startupDrive) {
        return KisImageConfig(true).swapDir(true);
    }
    return QDir(root).filePath(QStringLiteral("ImageStudio Scratch"));
}

KisPsScratchDisksPage::KisPsScratchDisksPage(PerformanceTab *performance, QWidget *parent)
    : QWidget(parent)
    , m_performance(performance)
{
    QVBoxLayout *page = new QVBoxLayout(this);
    page->setContentsMargins(0, 0, 0, 0);

    QGroupBox *box = new QGroupBox(i18n("Scratch Disks"));
    QVBoxLayout *boxL = new QVBoxLayout(box);
    QHBoxLayout *tableRow = new QHBoxLayout();
    m_table = new QTableWidget(0, ColCount);
    m_table->setHorizontalHeaderLabels({i18n("Active?"), i18n("Drive"), i18n("Free Space"), i18n("Information")});
    m_table->horizontalHeader()->setSectionResizeMode(ColInfo, QHeaderView::Stretch);
    m_table->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_table->setColumnWidth(ColActive, 70);
    m_table->setColumnWidth(ColDrive, 180);
    m_table->setColumnWidth(ColFree, 130);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setMinimumHeight(170);
    tableRow->addWidget(m_table, 1);

    QVBoxLayout *arrows = new QVBoxLayout();
    arrows->addStretch(1);
    QToolButton *up = new QToolButton();
    up->setArrowType(Qt::UpArrow);
    up->setAutoRaise(true);
    up->setToolTip(i18n("Move the selected drive up"));
    QToolButton *down = new QToolButton();
    down->setArrowType(Qt::DownArrow);
    down->setAutoRaise(true);
    down->setToolTip(i18n("Move the selected drive down"));
    arrows->addWidget(up);
    arrows->addWidget(down);
    arrows->addStretch(1);
    tableRow->addLayout(arrows);
    boxL->addLayout(tableRow);
    connect(up, &QToolButton::clicked, this, [this]() { slotMove(-1); });
    connect(down, &QToolButton::clicked, this, [this]() { slotMove(1); });
    connect(m_table, &QTableWidget::itemChanged, this, &KisPsScratchDisksPage::slotItemChanged);

    // Krita's size limit, kept: Photoshop grows its scratch file without limit.
    QHBoxLayout *sizeRow = new QHBoxLayout();
    sizeRow->addWidget(new QLabel(i18n("Scratch File Size Limit:")));
    m_performance->sliderSwapSize->setMinimumWidth(220);
    adopt(m_performance->sliderSwapSize, sizeRow);
    m_performance->intSwapSize->setVisible(false);
    adopt(m_performance->intSwapSize, sizeRow);
    sizeRow->addWidget(ownTag());
    sizeRow->addStretch(1);
    boxL->addLayout(sizeRow);

    QHBoxLayout *folderRow = new QHBoxLayout();
    folderRow->addWidget(new QLabel(i18n("Scratch Folder:")));
    m_performance->swapFileLocation->setMinimumWidth(360);
    adopt(m_performance->swapFileLocation, folderRow);
    folderRow->addWidget(ownTag());
    folderRow->addStretch(1);
    boxL->addLayout(folderRow);
    connect(m_performance->swapFileLocation, &KisFileNameRequester::textChanged, this, [this](const QString &folder) {
        if (!m_filling) fillDrives(folder);
    });

    page->addWidget(box);
    page->addWidget(infoNote(i18n("ImageStudio uses one scratch disk at a time: check the drive to use. "
                                  "You can also change your scratch disk by holding Ctrl+Alt when starting ImageStudio. "
                                  "Changes take effect the next time you start ImageStudio.")));
    page->addStretch(1);

    load(false);
}

void KisPsScratchDisksPage::fillDrives(const QString &currentFolder)
{
    m_filling = true;
    m_table->setRowCount(0);
    const QString startupRoot = startupDriveRoot();
    const QString currentRoot = QStorageInfo(QFileInfo(currentFolder).absolutePath()).rootPath();

    QList<QStorageInfo> drives;
    Q_FOREACH (const QStorageInfo &s, QStorageInfo::mountedVolumes()) {
        if (!s.isValid() || !s.isReady() || s.isReadOnly()) continue;
#ifndef Q_OS_WIN
        // On Linux and macOS skip pseudo file systems
        if (s.rootPath() != QLatin1String("/") && !s.rootPath().startsWith(QLatin1String("/home"))
            && !s.rootPath().startsWith(QLatin1String("/mnt")) && !s.rootPath().startsWith(QLatin1String("/media"))
            && !s.rootPath().startsWith(QLatin1String("/Volumes"))) continue;
#endif
        drives << s;
    }
    std::stable_sort(drives.begin(), drives.end(), [&](const QStorageInfo &a, const QStorageInfo &b) {
        return (a.rootPath() == startupRoot) > (b.rootPath() == startupRoot);
    });

    for (const QStorageInfo &s : drives) {
        const int r = m_table->rowCount();
        m_table->insertRow(r);
        QTableWidgetItem *active = new QTableWidgetItem();
        active->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        active->setCheckState(s.rootPath() == currentRoot ? Qt::Checked : Qt::Unchecked);
        active->setData(Qt::UserRole, s.rootPath());
        m_table->setItem(r, ColActive, active);
        QString name = QDir::toNativeSeparators(s.rootPath());
        if (!s.displayName().isEmpty() && s.displayName() != s.rootPath()) {
            name += QStringLiteral("  ") + s.displayName();
        }
        m_table->setItem(r, ColDrive, new QTableWidgetItem(name));
        m_table->setItem(r, ColFree, new QTableWidgetItem(formatGb(s.bytesAvailable())));
        m_table->setItem(r, ColInfo, new QTableWidgetItem(s.rootPath() == startupRoot ? i18n("Startup") : QString()));
    }
    m_customFolder.clear();
    if (activeRow() < 0 && !currentFolder.isEmpty()) {
        m_customFolder = currentFolder;
    }
    m_filling = false;
}

int KisPsScratchDisksPage::activeRow() const
{
    for (int r = 0; r < m_table->rowCount(); r++) {
        if (m_table->item(r, ColActive)->checkState() == Qt::Checked) return r;
    }
    return -1;
}

void KisPsScratchDisksPage::slotItemChanged()
{
    if (m_filling) return;
    QTableWidgetItem *changed = m_table->currentItem();
    // One drive at a time: the box just checked wins.
    m_filling = true;
    int checkedRow = -1;
    for (int r = 0; r < m_table->rowCount(); r++) {
        QTableWidgetItem *it = m_table->item(r, ColActive);
        if (it->checkState() == Qt::Checked && (checkedRow < 0 || (changed && changed->row() == r))) {
            checkedRow = r;
        }
    }
    for (int r = 0; r < m_table->rowCount(); r++) {
        m_table->item(r, ColActive)->setCheckState(r == checkedRow ? Qt::Checked : Qt::Unchecked);
    }
    m_filling = false;
    save();
}

void KisPsScratchDisksPage::slotMove(int delta)
{
    // Order is kept for when ImageStudio can spill over to more drives; the
    // first checked drive is the one used.
    const int r = m_table->currentRow();
    const int to = r + delta;
    if (r < 0 || to < 0 || to >= m_table->rowCount()) return;
    m_filling = true;
    for (int c = 0; c < ColCount; c++) {
        QTableWidgetItem *a = m_table->takeItem(r, c);
        QTableWidgetItem *b = m_table->takeItem(to, c);
        m_table->setItem(r, c, b);
        m_table->setItem(to, c, a);
    }
    m_table->setCurrentCell(to, ColDrive);
    m_filling = false;
}

void KisPsScratchDisksPage::load(bool requestDefault)
{
    KisImageConfig cfg(true);
    if (requestDefault) {
        m_performance->sliderSwapSize->setValue(cfg.maxSwapSize(true) / 1024);
        m_performance->swapFileLocation->setFileName(cfg.swapDir(true));
    }
    fillDrives(m_performance->swapFileLocation->fileName());
}

void KisPsScratchDisksPage::save()
{
    const int r = activeRow();
    if (r < 0) return; // keep a custom folder picked with the folder field
    const QString root = m_table->item(r, ColActive)->data(Qt::UserRole).toString();
    const QString current = m_performance->swapFileLocation->fileName();
    if (QStorageInfo(QFileInfo(current).absolutePath()).rootPath() == root) {
        return; // same drive: keep the exact folder
    }
    const QString folder = scratchFolderForDrive(root, root == startupDriveRoot());
    QDir().mkpath(folder);
    m_filling = true;
    m_performance->swapFileLocation->setFileName(folder);
    m_filling = false;
}

// ---------------------------------------------------------------------------
// Transparency & Gamut

namespace
{
struct GridColors {
    QColor a, b; // a = light square (Krita color 2), b = dark square (Krita color 1)
};
// Photoshop's presets
const GridColors gridPresets[] = {
    {QColor(255, 255, 255), QColor(204, 204, 204)},
    {QColor(153, 153, 153), QColor(102, 102, 102)},
    {QColor(102, 102, 102), QColor(51, 51, 51)},
    {QColor(255, 255, 255), QColor(255, 204, 204)},
    {QColor(255, 255, 255), QColor(255, 229, 204)},
    {QColor(255, 255, 255), QColor(204, 255, 204)},
    {QColor(255, 255, 255), QColor(204, 229, 255)},
    {QColor(255, 255, 255), QColor(229, 204, 255)},
};
const int gridPresetCount = int(sizeof(gridPresets) / sizeof(gridPresets[0]));
// Grid Size menu: None, Small, Medium, Large -> checker square size in px
const int gridSizes[] = {0, 4, 8, 16};
} // namespace

KisPsTransparencyPage::KisPsTransparencyPage(DisplaySettingsTab *display, QWidget *parent)
    : QWidget(parent)
    , m_display(display)
{
    QVBoxLayout *page = new QVBoxLayout(this);
    page->setContentsMargins(0, 0, 0, 0);

    QGroupBox *box = new QGroupBox(i18n("Transparency Settings"));
    QHBoxLayout *boxL = new QHBoxLayout(box);
    QVBoxLayout *controls = new QVBoxLayout();

    m_gridSize = new QComboBox();
    m_gridSize->addItems({i18nc("transparency grid size", "None"), i18nc("transparency grid size", "Small"),
                          i18nc("transparency grid size", "Medium"), i18nc("transparency grid size", "Large")});
    m_gridSize->setMinimumWidth(200);
    controls->addLayout(row(i18n("Grid Size:"), m_gridSize, 110));

    m_gridColors = new QComboBox();
    m_gridColors->addItems({i18nc("transparency grid colors", "Light"), i18nc("transparency grid colors", "Medium"),
                            i18nc("transparency grid colors", "Dark"), i18nc("transparency grid colors", "Red"),
                            i18nc("transparency grid colors", "Orange"), i18nc("transparency grid colors", "Green"),
                            i18nc("transparency grid colors", "Blue"), i18nc("transparency grid colors", "Purple")});
    m_gridColors->addItem(i18nc("transparency grid colors", "Custom"));
    m_gridColors->setMinimumWidth(200);
    controls->addLayout(row(i18n("Grid Colors:"), m_gridColors, 110));

    QHBoxLayout *swatches = new QHBoxLayout();
    swatches->addSpacing(118);
    adopt(m_display->colorChecks2, swatches);
    adopt(m_display->colorChecks1, swatches);
    swatches->addStretch(1);
    controls->addLayout(swatches);
    m_display->intCheckSize->setVisible(false);

    QHBoxLayout *movingRow = new QHBoxLayout();
    movingRow->addSpacing(118);
    m_display->chkMoving->setText(i18n("Move checkerboard with the image when scrolling"));
    adopt(m_display->chkMoving, movingRow);
    movingRow->addWidget(ownTag());
    movingRow->addStretch(1);
    controls->addLayout(movingRow);
    controls->addStretch(1);
    boxL->addLayout(controls, 1);

    m_preview = new QLabel();
    m_preview->setFixedSize(130, 90);
    m_preview->setFrameShape(QFrame::Box);
    boxL->addWidget(m_preview, 0, Qt::AlignTop);
    page->addWidget(box);

    QGroupBox *gamut = new QGroupBox(i18n("Gamut Warning"));
    QHBoxLayout *gamutL = new QHBoxLayout(gamut);
    m_gamutColor = new KisColorButton();
    gamutL->addLayout(row(i18n("Color:"), m_gamutColor, 110));
    QSpinBox *opacity = new QSpinBox();
    opacity->setRange(1, 100);
    opacity->setValue(100);
    opacity->setSuffix(QStringLiteral(" %"));
    opacity->setEnabled(false);
    opacity->setToolTip(i18n("Not available yet. This Photoshop setting is planned for a later ImageStudio build."));
    gamutL->addLayout(row(i18n("Opacity:"), opacity, 80));
    gamutL->addStretch(1);
    page->addWidget(gamut);
    page->addStretch(1);

    connect(m_gridSize, qOverload<int>(&QComboBox::currentIndexChanged), this, &KisPsTransparencyPage::slotGridSizeChanged);
    connect(m_gridColors, qOverload<int>(&QComboBox::currentIndexChanged), this, &KisPsTransparencyPage::slotGridColorsChanged);
    connect(m_display->colorChecks1, &KisColorButton::changed, this, &KisPsTransparencyPage::slotSwatchesChanged);
    connect(m_display->colorChecks2, &KisColorButton::changed, this, &KisPsTransparencyPage::slotSwatchesChanged);
    connect(m_display->intCheckSize, qOverload<int>(&QSpinBox::valueChanged), this, [this]() {
        if (!m_updating) syncFromDisplay();
    });

    load(false);
}

void KisPsTransparencyPage::syncFromDisplay()
{
    m_updating = true;
    const QColor c1 = m_display->colorChecks1->color().toQColor();
    const QColor c2 = m_display->colorChecks2->color().toQColor();
    const bool none = (c1 == c2);
    const int size = m_display->intCheckSize->value();
    int sizeIndex = 2;
    if (none) {
        sizeIndex = 0;
    } else if (size <= 5) {
        sizeIndex = 1;
    } else if (size >= 12) {
        sizeIndex = 3;
    }
    m_gridSize->setCurrentIndex(sizeIndex);

    int preset = gridPresetCount; // Custom
    for (int i = 0; i < gridPresetCount; i++) {
        if (gridPresets[i].a == c2 && gridPresets[i].b == c1) preset = i;
    }
    m_gridColors->setCurrentIndex(none ? 0 : preset);
    m_gridColors->setEnabled(!none);

    // preview
    QPixmap pm(m_preview->size());
    QPainter p(&pm);
    const int cell = none ? 8 : qMax(2, size);
    for (int y = 0; y < pm.height(); y += cell) {
        for (int x = 0; x < pm.width(); x += cell) {
            p.fillRect(x, y, cell, cell, (((x / cell) + (y / cell)) % 2) ? c1 : c2);
        }
    }
    p.end();
    m_preview->setPixmap(pm);
    m_updating = false;
}

void KisPsTransparencyPage::slotGridSizeChanged(int index)
{
    if (m_updating) return;
    m_updating = true;
    if (index == 0) {
        // None: plain white, like Photoshop
        m_display->colorChecks1->setColor(KoColor(Qt::white, KoColorSpaceRegistry::instance()->rgb8()));
        m_display->colorChecks2->setColor(KoColor(Qt::white, KoColorSpaceRegistry::instance()->rgb8()));
    } else {
        m_display->intCheckSize->setValue(gridSizes[index]);
        if (m_display->colorChecks1->color().toQColor() == m_display->colorChecks2->color().toQColor()) {
            m_display->colorChecks2->setColor(KoColor(gridPresets[0].a, KoColorSpaceRegistry::instance()->rgb8()));
            m_display->colorChecks1->setColor(KoColor(gridPresets[0].b, KoColorSpaceRegistry::instance()->rgb8()));
        }
    }
    m_updating = false;
    syncFromDisplay();
}

void KisPsTransparencyPage::slotGridColorsChanged(int index)
{
    if (m_updating || index < 0 || index >= gridPresetCount) return;
    m_updating = true;
    m_display->colorChecks2->setColor(KoColor(gridPresets[index].a, KoColorSpaceRegistry::instance()->rgb8()));
    m_display->colorChecks1->setColor(KoColor(gridPresets[index].b, KoColorSpaceRegistry::instance()->rgb8()));
    m_updating = false;
    syncFromDisplay();
}

void KisPsTransparencyPage::slotSwatchesChanged()
{
    if (!m_updating) syncFromDisplay();
}

void KisPsTransparencyPage::load(bool requestDefault)
{
    KisImageConfig cfg(true);
    const QColor gamut = cfg.defaultProofingconfiguration(requestDefault)->warningColor.toQColor();
    m_gamutColor->setColor(KoColor(requestDefault ? QColor(Qt::green) : gamut, KoColorSpaceRegistry::instance()->rgb8()));
    syncFromDisplay();
}

void KisPsTransparencyPage::save()
{
    KisImageConfig cfg(false);
    KisProofingConfigurationSP proofing = cfg.defaultProofingconfiguration();
    proofing->warningColor = m_gamutColor->color();
    cfg.setDefaultProofingConfig(*proofing);
}

// ---------------------------------------------------------------------------
// Edit > Color Settings

KisDlgColorSettings::KisDlgColorSettings(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(i18n("Color Settings"));
    QVBoxLayout *l = new QVBoxLayout(this);
    m_colorSettings = new ColorSettingsTab(this);
    l->addWidget(m_colorSettings, 1);
    QDialogButtonBox *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::RestoreDefaults, this);
    l->addWidget(bb);
    connect(bb, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(bb->button(QDialogButtonBox::RestoreDefaults), &QPushButton::clicked, m_colorSettings, &ColorSettingsTab::setDefault);
    connect(this, &QDialog::accepted, this, &KisDlgColorSettings::slotAccepted);
    resize(720, 640);
}

KisDlgColorSettings::~KisDlgColorSettings()
{
}

void KisDlgColorSettings::slotAccepted()
{
    m_colorSettings->save();
}
