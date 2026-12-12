/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "BrushSettingsPanel.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QStackedWidget>
#include <QToolButton>
#include <QVBoxLayout>

#include <klocalizedstring.h>

#include <kis_icon_utils.h>
#include <KisAbrPresetTranslator.h>

#include "BrushSettingsWidgets.h"

namespace M = KisBrushSettingsModel;

namespace
{

struct SectionInfo {
    M::Section section;
    QString name;
    bool hasPage;
};

QList<SectionInfo> sections()
{
    return {
        {M::BrushTipShape, i18n("Brush Tip Shape"), true},
        {M::ShapeDynamics, i18n("Shape Dynamics"), true},
        {M::Scattering, i18n("Scattering"), true},
        {M::Texture, i18n("Texture"), true},
        {M::DualBrush, i18n("Dual Brush"), true},
        {M::ColorDynamics, i18n("Color Dynamics"), true},
        {M::Transfer, i18n("Transfer"), true},
        {M::BrushPose, i18n("Brush Pose"), true},
        {M::Noise, i18n("Noise"), false},
        {M::WetEdges, i18n("Wet Edges"), false},
        {M::BuildUp, i18n("Build-up"), false},
        {M::Smoothing, i18n("Smoothing"), false},
        {M::ProtectTexture, i18n("Protect Texture"), false},
    };
}

QString blendModeName(const QString &key)
{
    const QString mode = KisAbrPresetTranslator::canonicalBlendMode(key);
    if (mode == "Mltp") return i18n("Multiply");
    if (mode == "Sbtr") return i18n("Subtract");
    if (mode == "Drkn") return i18n("Darken");
    if (mode == "Ovrl") return i18n("Overlay");
    if (mode == "CDdg") return i18n("Color Dodge");
    if (mode == "CBrn") return i18n("Color Burn");
    if (mode == "lbrn") return i18n("Linear Burn");
    if (mode == "linearDodge") return i18n("Linear Dodge");
    if (mode == "hMix") return i18n("Hard Mix");
    if (mode == "lHgt") return i18n("Linear Height");
    if (mode == "hght") return i18n("Height");
    return mode;
}

QWidget *page(QWidget *parent, QVBoxLayout **layout)
{
    QWidget *content = new QWidget();
    QVBoxLayout *l = new QVBoxLayout(content);
    l->setContentsMargins(6, 4, 6, 4);
    l->setSpacing(4);

    QScrollArea *scroll = new QScrollArea(parent);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidget(content);

    *layout = l;
    return scroll;
}

QFrame *separator(QWidget *parent)
{
    QFrame *line = new QFrame(parent);
    line->setFrameShape(QFrame::HLine);
    line->setFrameShadow(QFrame::Sunken);
    return line;
}

/// the tip object of a model at "Brsh" or "dualBrush/Brsh"
bool isSampled(const QVariantMap &tip)
{
    return tip.value("_class").toString() == "sampledBrush";
}

} // namespace

BrushSettingsPanel::BrushSettingsPanel(QWidget *parent)
    : QWidget(parent)
    , m_model(M::defaultModel())
{
    // panel text at the size of the approved preview (Photoshop at 150%, divided by 1.5)
    QFont panelFont = font();
    panelFont.setPixelSize(9);
    setFont(panelFont);

    QVBoxLayout *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(2);

    m_body = new QStackedWidget(this);
    outer->addWidget(m_body, 1);

    // the panel itself
    QWidget *main = new QWidget(m_body);
    QVBoxLayout *mainLayout = new QVBoxLayout(main);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(2);

    // left: the Brushes button over the list of sections; right: the page
    QHBoxLayout *columns = new QHBoxLayout();
    columns->setContentsMargins(5, 7, 5, 0);
    columns->setSpacing(9);

    QVBoxLayout *left = new QVBoxLayout();
    left->setContentsMargins(0, 0, 0, 0);
    left->setSpacing(7);
    QPushButton *brushes = new QPushButton(i18n("Brushes"), main);
    brushes->setToolTip(i18n("Toggle the Brushes panel"));
    brushes->setFixedSize(59, 21);
    connect(brushes, &QPushButton::clicked, this, &BrushSettingsPanel::brushesButtonClicked);
    left->addWidget(brushes, 0, Qt::AlignHCenter);
    QWidget *sectionList = createSectionList();
    sectionList->setFixedWidth(128);
    left->addWidget(sectionList);
    left->addStretch(1);
    columns->addLayout(left);

    m_pages = new QStackedWidget(main);
    m_pageForSection.fill(-1, M::SectionCount);

    auto addPage = [this](M::Section section, QWidget *pageWidget) {
        m_pageForSection[section] = m_pages->addWidget(pageWidget);
    };
    addPage(M::BrushTipShape, createTipShapePage());
    addPage(M::ShapeDynamics, createShapeDynamicsPage());
    addPage(M::Scattering, createScatteringPage());
    addPage(M::Texture, createTexturePage());
    addPage(M::DualBrush, createDualBrushPage());
    addPage(M::ColorDynamics, createColorDynamicsPage());
    addPage(M::Transfer, createTransferPage());
    addPage(M::BrushPose, createBrushPosePage());
    addPage(M::Noise, createInfoPage(i18n("Noise"),
        i18n("Adds randomness to the edges of the brush tip. Works best with soft tips.")));
    addPage(M::WetEdges, createInfoPage(i18n("Wet Edges"),
        i18n("Paint builds up along the edges of the stroke, like watercolor.")));
    addPage(M::BuildUp, createInfoPage(i18n("Build-up"),
        i18n("Paint keeps building up while you hold the pen still, like an airbrush.")));
    addPage(M::Smoothing, createInfoPage(i18n("Smoothing"),
        i18n("Smooths the curves of brush strokes. Most useful when painting quickly with a pen.")));
    addPage(M::ProtectTexture, createInfoPage(i18n("Protect Texture"),
        i18n("Keeps the same pattern and scale for every brush that has a texture, "
             "so the canvas texture stays the same when you switch brushes.")));

    columns->addWidget(m_pages, 1);
    mainLayout->addLayout(columns, 1);

    // bottom: stroke preview and the new brush button
    QFrame *previewFrame = new QFrame(main);
    previewFrame->setFrameShape(QFrame::StyledPanel);
    m_previewLayout = new QVBoxLayout(previewFrame);
    m_previewLayout->setContentsMargins(1, 1, 1, 1);
    previewFrame->setMinimumHeight(70);
    previewFrame->setMaximumHeight(100);
    QVBoxLayout *previewMargin = new QVBoxLayout();
    previewMargin->setContentsMargins(5, 4, 5, 0);
    previewMargin->addWidget(previewFrame);
    mainLayout->addLayout(previewMargin);

    // bottom bar: Create new brush at the right
    QHBoxLayout *bottom = new QHBoxLayout();
    bottom->setContentsMargins(4, 3, 30, 3);
    bottom->addStretch(1);
    QToolButton *newBrush = new QToolButton(main);
    newBrush->setIcon(BrushPanelIcons::icon(BrushPanelIcons::NewItem, palette().color(QPalette::WindowText), 14));
    newBrush->setIconSize(QSize(14, 14));
    newBrush->setFixedSize(22, 20);
    newBrush->setAutoRaise(true);
    newBrush->setToolTip(i18n("Create new brush"));
    connect(newBrush, &QToolButton::clicked, this, &BrushSettingsPanel::newBrushRequested);
    bottom->addWidget(newBrush);
    mainLayout->addLayout(bottom);

    m_body->addWidget(main);

    m_unavailableLabel = new QLabel(m_body);
    m_unavailableLabel->setWordWrap(true);
    m_unavailableLabel->setAlignment(Qt::AlignCenter);
    m_unavailableLabel->setMargin(12);
    m_body->addWidget(m_unavailableLabel);

    selectSection(M::BrushTipShape);
    refresh();
}

BrushSettingsPanel::~BrushSettingsPanel()
{
}

void BrushSettingsPanel::setTipSizeLookup(const TipSizeLookup &lookup)
{
    m_tipSizeLookup = lookup;
}

void BrushSettingsPanel::setPatternImageLookup(const PatternImageLookup &lookup)
{
    m_patternImageLookup = lookup;
}

void BrushSettingsPanel::setModel(const QVariantMap &model)
{
    m_model = M::withDefaults(model);
    refresh();
}

QVariantMap BrushSettingsPanel::model() const
{
    return m_model;
}

void BrushSettingsPanel::setAvailable(bool available, const QString &reason)
{
    m_unavailableLabel->setText(reason);
    m_body->setCurrentIndex(available ? 0 : 1);
}

bool BrushSettingsPanel::isSectionLocked(Section section) const
{
    return section >= 0 && section < m_sectionLocks.size() && m_sectionLocks[section] &&
           m_sectionLocks[section]->isChecked();
}

void BrushSettingsPanel::unlockAllSections()
{
    for (QToolButton *lock : m_sectionLocks) {
        if (lock) lock->setChecked(false);
    }
}

QVBoxLayout *BrushSettingsPanel::previewLayout() const
{
    return m_previewLayout;
}

void BrushSettingsPanel::setPattern(const QString &patternId, const QString &name)
{
    edit(M::Texture, [&](QVariantMap &m) {
        QVariantMap pattern;
        pattern["_class"] = "Ptrn";
        pattern["Idnt"] = patternId;
        pattern["Nm  "] = name;
        m["Txtr"] = pattern;
    });
}

// ---- the section list ------------------------------------------------------------

QWidget *BrushSettingsPanel::createSectionList()
{
    QFrame *frame = new QFrame(this);
    frame->setFrameShape(QFrame::StyledPanel);
    QVBoxLayout *layout = new QVBoxLayout(frame);
    layout->setContentsMargins(2, 2, 2, 2);
    layout->setSpacing(0);

    m_sectionChecks.fill(nullptr, M::SectionCount);
    m_sectionButtons.fill(nullptr, M::SectionCount);
    m_sectionLocks.fill(nullptr, M::SectionCount);

    const QIcon lockIcon = KisIconUtils::loadIcon("layer-locked");
    const QIcon unlockIcon = KisIconUtils::loadIcon("layer-unlocked");

    Q_FOREACH (const SectionInfo &info, sections()) {
        QHBoxLayout *row = new QHBoxLayout();
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(2);

        QCheckBox *check = new QCheckBox(frame);
        if (info.section == M::BrushTipShape) {
            // the tip shape is always on; keep the column aligned
            check->setEnabled(false);
            check->setVisible(false);
            QWidget *spacer = new QWidget(frame);
            spacer->setFixedWidth(check->sizeHint().width());
            row->addWidget(spacer);
        } else {
            row->addWidget(check);
        }
        m_sectionChecks[info.section] = check;

        QToolButton *name = new QToolButton(frame);
        name->setText(info.name);
        name->setCheckable(true);
        name->setAutoRaise(true);
        name->setToolButtonStyle(Qt::ToolButtonTextOnly);
        name->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        name->setStyleSheet("QToolButton { text-align: left; padding: 1px 4px; }");
        row->addWidget(name, 1);
        m_sectionButtons[info.section] = name;

        if (info.hasPage || info.section == M::Noise || info.section == M::WetEdges ||
            info.section == M::BuildUp || info.section == M::Smoothing) {
            QToolButton *lock = new QToolButton(frame);
            lock->setCheckable(true);
            lock->setAutoRaise(true);
            lock->setIcon(unlockIcon);
            lock->setIconSize(QSize(12, 12));
            lock->setToolTip(i18n("Lock: keep these settings when you pick another brush"));
            connect(lock, &QToolButton::toggled, lock, [lock, lockIcon, unlockIcon](bool locked) {
                lock->setIcon(locked ? lockIcon : unlockIcon);
            });
            row->addWidget(lock);
            m_sectionLocks[info.section] = lock;
        } else {
            QWidget *spacer = new QWidget(frame);
            spacer->setFixedWidth(18);
            row->addWidget(spacer);
        }

        const M::Section section = info.section;
        connect(name, &QToolButton::clicked, this, [this, section]() { selectSection(section); });
        connect(check, &QCheckBox::toggled, this, [this, section](bool on) {
            if (m_refreshing) return;
            M::setSectionEnabled(&m_model, section, on);
            if (section == M::Smoothing) {
                Q_EMIT smoothingToggled(on);
            }
            refresh();
            Q_EMIT modelEdited(m_model);
        });

        layout->addLayout(row);

        if (section == M::BrushTipShape) {
            layout->addWidget(separator(frame));
        }
    }
    layout->addStretch(1);

    frame->setContextMenuPolicy(Qt::ActionsContextMenu);
    QAction *clear = new QAction(i18n("Clear Brush Controls"), frame);
    connect(clear, &QAction::triggered, this, [this]() {
        for (int s = M::ShapeDynamics; s < M::SectionCount; s++) {
            if (s == M::Smoothing || s == M::ProtectTexture) continue;
            M::setSectionEnabled(&m_model, M::Section(s), false);
        }
        refresh();
        Q_EMIT modelEdited(m_model);
    });
    frame->addAction(clear);

    return frame;
}

void BrushSettingsPanel::selectSection(Section section)
{
    for (int s = 0; s < m_sectionButtons.size(); s++) {
        if (m_sectionButtons[s]) {
            m_sectionButtons[s]->setChecked(s == section);
        }
    }
    if (m_pageForSection.value(section, -1) >= 0) {
        m_pages->setCurrentIndex(m_pageForSection[section]);
    }
}

// ---- model access --------------------------------------------------------------------

QVariant BrushSettingsPanel::value(const QString &path) const
{
    const QStringList parts = path.split('/');
    QVariant current = m_model;
    Q_FOREACH (const QString &part, parts) {
        current = current.toMap().value(part);
    }
    return current;
}

void BrushSettingsPanel::setValue(QVariantMap &model, const QString &path, const QVariant &value)
{
    const int slash = path.indexOf('/');
    if (slash < 0) {
        model[path] = value;
        return;
    }
    const QString head = path.left(slash);
    QVariantMap child = model.value(head).toMap();
    setValue(child, path.mid(slash + 1), value);
    model[head] = child;
}

void BrushSettingsPanel::edit(Section section, const std::function<void(QVariantMap &)> &change)
{
    if (m_refreshing) return;
    change(m_model);
    // changing a setting switches its section on
    if (section != M::BrushTipShape) {
        M::setSectionEnabled(&m_model, section, true);
    }
    refresh();
    Q_EMIT modelEdited(m_model);
}

void BrushSettingsPanel::addRefresh(const std::function<void()> &refresh)
{
    m_refreshers << refresh;
}

void BrushSettingsPanel::refresh()
{
    m_refreshing = true;
    for (int s = 0; s < M::SectionCount; s++) {
        if (m_sectionChecks[s]) {
            m_sectionChecks[s]->setChecked(M::isSectionEnabled(m_model, M::Section(s)));
        }
    }
    Q_FOREACH (const auto &r, m_refreshers) {
        r();
    }
    m_refreshing = false;
}

BrushSettingsSlider *BrushSettingsPanel::slider(Section section, const QString &label, const QString &path,
                                                int minimum, int maximum, const QString &suffix)
{
    BrushSettingsSlider *s = new BrushSettingsSlider(label, minimum, maximum, suffix);
    connect(s, &BrushSettingsSlider::valueChanged, this, [this, section, path](int v) {
        edit(section, [&](QVariantMap &m) { setValue(m, path, qreal(v)); });
    });
    addRefresh([this, s, path]() { s->setValue(qRound(value(path).toDouble())); });
    return s;
}

QCheckBox *BrushSettingsPanel::checkBox(Section section, const QString &label, const QString &path)
{
    QCheckBox *c = new QCheckBox(label);
    connect(c, &QCheckBox::toggled, this, [this, section, path](bool on) {
        edit(section, [&](QVariantMap &m) { setValue(m, path, on); });
    });
    addRefresh([this, c, path]() { c->setChecked(value(path).toBool()); });
    return c;
}

BrushSettingsControl *BrushSettingsPanel::control(Section section, int choices, const QString &dynamicsPath)
{
    BrushSettingsControl *c = new BrushSettingsControl(BrushSettingsControl::Choices(choices));
    connect(c, &BrushSettingsControl::controlChanged, this, [this, section, dynamicsPath](int control, int steps) {
        edit(section, [&](QVariantMap &m) {
            setValue(m, dynamicsPath + "/bVTy", control);
            setValue(m, dynamicsPath + "/fStp", steps);
        });
    });
    addRefresh([this, c, dynamicsPath]() {
        c->setControl(value(dynamicsPath + "/bVTy").toInt(), value(dynamicsPath + "/fStp").toInt());
    });
    return c;
}

// ---- Brush Tip Shape ---------------------------------------------------------------------

void BrushSettingsPanel::pickTip(const QString &tipPath, const QVariantMap &picked)
{
    const QVariantMap old = value(tipPath).toMap();
    QVariantMap tip = picked;

    // keep the shape settings of the old tip, like the other implementations do
    tip["Angl"] = old.value("Angl", 0.0);
    tip["Rndn"] = old.value("Rndn", 100.0);
    tip["Spcn"] = old.value("Spcn", 25.0);
    tip["Intr"] = old.value("Intr", true);
    tip["flipX"] = old.value("flipX", false);
    tip["flipY"] = old.value("flipY", false);

    if (isSampled(tip)) {
        const qreal size = m_tipSizeLookup ? m_tipSizeLookup(tip.value("sampledData").toString()) : 0.0;
        tip["Dmtr"] = size > 0.0 ? size : old.value("Dmtr", 30.0).toDouble();
    }

    const Section section = tipPath.startsWith("dualBrush") ? M::DualBrush : M::BrushTipShape;
    edit(section, [&](QVariantMap &m) {
        setValue(m, tipPath, tip);
        if (section == M::DualBrush) {
            setValue(m, "dualBrush/Spcn", tip.value("Spcn"));
        }
    });
}

void BrushSettingsPanel::useSampleSize(const QString &tipPath)
{
    const QVariantMap tip = value(tipPath).toMap();
    if (!isSampled(tip) || !m_tipSizeLookup) return;
    const qreal size = m_tipSizeLookup(tip.value("sampledData").toString());
    if (size <= 0.0) return;

    const Section section = tipPath.startsWith("dualBrush") ? M::DualBrush : M::BrushTipShape;
    edit(section, [&](QVariantMap &m) { setValue(m, tipPath + "/Dmtr", size); });
}

QWidget *BrushSettingsPanel::createTipShapePage()
{
    QVBoxLayout *l = nullptr;
    QWidget *w = page(this, &l);
    const Section S = M::BrushTipShape;

    m_tipGrid = new BrushTipGrid();
    connect(m_tipGrid, &BrushTipGrid::tipActivated, this, [this](const QVariantMap &tip) { pickTip("Brsh", tip); });
    addRefresh([this]() { m_tipGrid->selectTip(value("Brsh").toMap()); });
    l->addWidget(m_tipGrid, 1);

    // Size, with Use Sample Size for image tips
    QHBoxLayout *sizeRow = new QHBoxLayout();
    BrushSettingsSlider *size = slider(S, i18n("Size"), "Brsh/Dmtr", 1, 5000, i18n(" px"));
    size->setExponential(true);
    sizeRow->addWidget(size, 1);
    QToolButton *sampleSize = new QToolButton();
    sampleSize->setIcon(KisIconUtils::loadIcon("edit-undo"));
    sampleSize->setAutoRaise(true);
    sampleSize->setToolTip(i18n("Use Sample Size"));
    connect(sampleSize, &QToolButton::clicked, this, [this]() { useSampleSize("Brsh"); });
    addRefresh([this, sampleSize]() { sampleSize->setEnabled(isSampled(value("Brsh").toMap())); });
    sizeRow->addWidget(sampleSize, 0, Qt::AlignBottom);
    l->addLayout(sizeRow);

    // Flip X / Flip Y, angle and roundness next to the tip widget
    QHBoxLayout *shape = new QHBoxLayout();
    QVBoxLayout *left = new QVBoxLayout();
    left->addWidget(checkBox(S, i18n("Flip X"), "Brsh/flipX"));
    left->addWidget(checkBox(S, i18n("Flip Y"), "Brsh/flipY"));

    QFormLayout *numbers = new QFormLayout();
    QSpinBox *angle = new QSpinBox();
    angle->setRange(-180, 180);
    angle->setSuffix(QStringLiteral("°"));
    angle->setButtonSymbols(QAbstractSpinBox::NoButtons);
    angle->setKeyboardTracking(false);
    QSpinBox *roundness = new QSpinBox();
    roundness->setRange(0, 100);
    roundness->setSuffix(QStringLiteral("%"));
    roundness->setButtonSymbols(QAbstractSpinBox::NoButtons);
    roundness->setKeyboardTracking(false);
    numbers->addRow(i18n("Angle:"), angle);
    numbers->addRow(i18n("Roundness:"), roundness);
    left->addLayout(numbers);
    shape->addLayout(left, 1);

    BrushTipAngleWidget *angleWidget = new BrushTipAngleWidget();
    shape->addWidget(angleWidget);
    l->addLayout(shape);

    auto setAngle = [this](qreal a) { edit(M::BrushTipShape, [&](QVariantMap &m) { setValue(m, "Brsh/Angl", a); }); };
    auto setRoundness = [this](qreal r) { edit(M::BrushTipShape, [&](QVariantMap &m) { setValue(m, "Brsh/Rndn", qMax(1.0, r)); }); };
    connect(angle, qOverload<int>(&QSpinBox::valueChanged), this, [setAngle](int a) { setAngle(a); });
    connect(roundness, qOverload<int>(&QSpinBox::valueChanged), this, [setRoundness](int r) { setRoundness(r); });
    connect(angleWidget, &BrushTipAngleWidget::angleChanged, this, setAngle);
    connect(angleWidget, &BrushTipAngleWidget::roundnessChanged, this, setRoundness);
    addRefresh([this, angle, roundness, angleWidget]() {
        const QSignalBlocker b1(angle);
        const QSignalBlocker b2(roundness);
        const qreal a = value("Brsh/Angl").toDouble();
        const qreal r = value("Brsh/Rndn").toDouble();
        angle->setValue(qRound(a));
        roundness->setValue(qRound(r));
        angleWidget->setAngle(a);
        angleWidget->setRoundness(r);
    });

    // Hardness: round tips only
    BrushSettingsSlider *hardness = slider(S, i18n("Hardness"), "Brsh/Hrdn", 0, 100, i18n("%"));
    addRefresh([this, hardness]() { hardness->setEnabled(!isSampled(value("Brsh").toMap())); });
    l->addWidget(hardness);

    // Spacing, with its checkbox
    QCheckBox *spacingOn = checkBox(S, i18n("Spacing"), "Brsh/Intr");
    BrushSettingsSlider *spacing = slider(S, QString(), "Brsh/Spcn", 1, 1000, i18n("%"));
    addRefresh([this, spacing]() { spacing->setEnabled(value("Brsh/Intr").toBool()); });
    l->addWidget(spacingOn);
    l->addWidget(spacing);

    return w;
}

// ---- Shape Dynamics ------------------------------------------------------------------------

QWidget *BrushSettingsPanel::createShapeDynamicsPage()
{
    QVBoxLayout *l = nullptr;
    QWidget *w = page(this, &l);
    const Section S = M::ShapeDynamics;

    l->addWidget(slider(S, i18n("Size Jitter"), "szVr/jitter", 0, 100, i18n("%")));
    l->addWidget(control(S, BrushSettingsControl::Basic, "szVr"));
    BrushSettingsSlider *minimum = slider(S, i18n("Minimum Diameter"), "minimumDiameter", 0, 100, i18n("%"));
    BrushSettingsSlider *tiltScale = slider(S, i18n("Tilt Scale"), "tiltScale", 0, 200, i18n("%"));
    addRefresh([this, minimum, tiltScale]() {
        const int c = value("szVr/bVTy").toInt();
        minimum->setEnabled(c != M::ControlOff || value("szVr/jitter").toDouble() > 0.0);
        tiltScale->setEnabled(c == M::ControlPenTilt);
    });
    l->addWidget(minimum);
    l->addWidget(tiltScale);
    l->addWidget(separator(w));

    l->addWidget(slider(S, i18n("Angle Jitter"), "angleDynamics/jitter", 0, 100, i18n("%")));
    l->addWidget(control(S, BrushSettingsControl::Angle, "angleDynamics"));
    l->addWidget(separator(w));

    l->addWidget(slider(S, i18n("Roundness Jitter"), "roundnessDynamics/jitter", 0, 100, i18n("%")));
    l->addWidget(control(S, BrushSettingsControl::WithRotation, "roundnessDynamics"));
    BrushSettingsSlider *minRoundness = slider(S, i18n("Minimum Roundness"), "minimumRoundness", 1, 100, i18n("%"));
    addRefresh([this, minRoundness]() {
        minRoundness->setEnabled(value("roundnessDynamics/bVTy").toInt() != M::ControlOff ||
                                 value("roundnessDynamics/jitter").toDouble() > 0.0);
    });
    l->addWidget(minRoundness);
    l->addWidget(separator(w));

    QHBoxLayout *flips = new QHBoxLayout();
    flips->addWidget(checkBox(S, i18n("Flip X Jitter"), "flipX"));
    flips->addWidget(checkBox(S, i18n("Flip Y Jitter"), "flipY"));
    l->addLayout(flips);

    QCheckBox *projection = checkBox(S, i18n("Brush Projection"), "brushProjection");
    projection->setToolTip(i18n("Not available yet: pen tilt and rotation don't change the tip shape"));
    projection->setEnabled(false);
    l->addWidget(projection);

    l->addStretch(1);
    return w;
}

// ---- Scattering -----------------------------------------------------------------------------

QWidget *BrushSettingsPanel::createScatteringPage()
{
    QVBoxLayout *l = nullptr;
    QWidget *w = page(this, &l);
    const Section S = M::Scattering;

    QHBoxLayout *scatterRow = new QHBoxLayout();
    scatterRow->addWidget(slider(S, i18n("Scatter"), "scatterDynamics/jitter", 0, 1000, i18n("%")), 1);
    scatterRow->addWidget(checkBox(S, i18n("Both Axes"), "bothAxes"), 0, Qt::AlignTop);
    l->addLayout(scatterRow);
    l->addWidget(control(S, BrushSettingsControl::Basic, "scatterDynamics"));
    l->addWidget(separator(w));

    l->addWidget(slider(S, i18n("Count"), "Cnt ", 1, 16, QString()));
    l->addWidget(slider(S, i18n("Count Jitter"), "countDynamics/jitter", 0, 100, i18n("%")));
    l->addWidget(control(S, BrushSettingsControl::Basic, "countDynamics"));

    l->addStretch(1);
    return w;
}

// ---- Texture ---------------------------------------------------------------------------------

QWidget *BrushSettingsPanel::createTexturePage()
{
    QVBoxLayout *l = nullptr;
    QWidget *w = page(this, &l);
    const Section S = M::Texture;

    QHBoxLayout *patternRow = new QHBoxLayout();
    m_patternButton = new QToolButton();
    m_patternButton->setIconSize(QSize(48, 48));
    m_patternButton->setToolTip(i18n("Pick a pattern"));
    connect(m_patternButton, &QToolButton::clicked, this, [this]() { Q_EMIT patternButtonClicked(m_patternButton); });
    addRefresh([this]() {
        const QString id = value("Txtr/Idnt").toString();
        const QImage image = m_patternImageLookup && !id.isEmpty() ? m_patternImageLookup(id) : QImage();
        m_patternButton->setIcon(image.isNull() ? QIcon() : QIcon(QPixmap::fromImage(image)));
        m_patternButton->setText(image.isNull() ? i18n("Pattern...") : QString());
        m_patternButton->setToolTip(value("Txtr/Nm  ").toString());
    });
    patternRow->addWidget(m_patternButton);
    patternRow->addWidget(checkBox(S, i18n("Invert"), "InvT"), 0, Qt::AlignTop);
    patternRow->addStretch(1);
    l->addLayout(patternRow);

    l->addWidget(slider(S, i18n("Scale"), "textureScale", 1, 1000, i18n("%")));
    l->addWidget(slider(S, i18n("Brightness"), "textureBrightness", -150, 150, QString()));
    l->addWidget(slider(S, i18n("Contrast"), "textureContrast", -50, 100, QString()));
    l->addWidget(separator(w));

    l->addWidget(checkBox(S, i18n("Texture Each Tip"), "TxtC"));

    QHBoxLayout *modeRow = new QHBoxLayout();
    modeRow->addWidget(new QLabel(i18n("Mode:")));
    QComboBox *mode = new QComboBox();
    Q_FOREACH (const QString &m, KisAbrPresetTranslator::textureBlendModes()) {
        mode->addItem(blendModeName(m), m);
    }
    connect(mode, qOverload<int>(&QComboBox::activated), this, [this, mode](int index) {
        edit(M::Texture, [&](QVariantMap &m) { m["textureBlendMode"] = mode->itemData(index).toString(); });
    });
    addRefresh([this, mode]() { mode->setCurrentIndex(qMax(0, mode->findData(value("textureBlendMode").toString()))); });
    modeRow->addWidget(mode, 1);
    l->addLayout(modeRow);

    l->addWidget(slider(S, i18n("Depth"), "textureDepth", 0, 100, i18n("%")));
    BrushSettingsSlider *minDepth = slider(S, i18n("Minimum Depth"), "minimumDepth", 0, 100, i18n("%"));
    BrushSettingsSlider *depthJitter = slider(S, i18n("Depth Jitter"), "textureDepthDynamics/jitter", 0, 100, i18n("%"));
    BrushSettingsControl *depthControl = control(S, BrushSettingsControl::WithRotation, "textureDepthDynamics");
    addRefresh([this, minDepth, depthJitter, depthControl]() {
        // the depth only varies when each tip is textured
        const bool eachTip = value("TxtC").toBool();
        depthJitter->setEnabled(eachTip);
        depthControl->setEnabled(eachTip);
        minDepth->setEnabled(eachTip && value("textureDepthDynamics/bVTy").toInt() != M::ControlOff);
    });
    l->addWidget(minDepth);
    l->addWidget(depthJitter);
    l->addWidget(depthControl);

    l->addStretch(1);
    return w;
}

// ---- Dual Brush --------------------------------------------------------------------------------

QWidget *BrushSettingsPanel::createDualBrushPage()
{
    QVBoxLayout *l = nullptr;
    QWidget *w = page(this, &l);
    const Section S = M::DualBrush;

    QHBoxLayout *modeRow = new QHBoxLayout();
    modeRow->addWidget(new QLabel(i18n("Mode:")));
    QComboBox *mode = new QComboBox();
    Q_FOREACH (const QString &m, KisAbrPresetTranslator::dualBrushBlendModes()) {
        mode->addItem(blendModeName(m), m);
    }
    connect(mode, qOverload<int>(&QComboBox::activated), this, [this, mode](int index) {
        edit(M::DualBrush, [&](QVariantMap &m) { setValue(m, "dualBrush/BlnM", mode->itemData(index).toString()); });
    });
    addRefresh([this, mode]() { mode->setCurrentIndex(qMax(0, mode->findData(value("dualBrush/BlnM").toString()))); });
    modeRow->addWidget(mode, 1);
    modeRow->addWidget(checkBox(S, i18n("Flip"), "dualBrush/Flip"));
    l->addLayout(modeRow);

    m_dualTipGrid = new BrushTipGrid();
    connect(m_dualTipGrid, &BrushTipGrid::tipActivated, this, [this](const QVariantMap &tip) { pickTip("dualBrush/Brsh", tip); });
    addRefresh([this]() { m_dualTipGrid->selectTip(value("dualBrush/Brsh").toMap()); });
    l->addWidget(m_dualTipGrid, 1);

    QHBoxLayout *sizeRow = new QHBoxLayout();
    BrushSettingsSlider *size = slider(S, i18n("Size"), "dualBrush/Brsh/Dmtr", 1, 5000, i18n(" px"));
    size->setExponential(true);
    sizeRow->addWidget(size, 1);
    QToolButton *sampleSize = new QToolButton();
    sampleSize->setIcon(KisIconUtils::loadIcon("edit-undo"));
    sampleSize->setAutoRaise(true);
    sampleSize->setToolTip(i18n("Use Sample Size"));
    connect(sampleSize, &QToolButton::clicked, this, [this]() { useSampleSize("dualBrush/Brsh"); });
    addRefresh([this, sampleSize]() { sampleSize->setEnabled(isSampled(value("dualBrush/Brsh").toMap())); });
    sizeRow->addWidget(sampleSize, 0, Qt::AlignBottom);
    l->addLayout(sizeRow);

    l->addWidget(slider(S, i18n("Spacing"), "dualBrush/Spcn", 1, 1000, i18n("%")));

    QHBoxLayout *scatterRow = new QHBoxLayout();
    scatterRow->addWidget(slider(S, i18n("Scatter"), "dualBrush/scatterDynamics/jitter", 0, 1000, i18n("%")), 1);
    scatterRow->addWidget(checkBox(S, i18n("Both Axes"), "dualBrush/bothAxes"), 0, Qt::AlignTop);
    l->addLayout(scatterRow);
    l->addWidget(slider(S, i18n("Count"), "dualBrush/Cnt ", 1, 16, QString()));

    return w;
}

// ---- Color Dynamics --------------------------------------------------------------------------------

QWidget *BrushSettingsPanel::createColorDynamicsPage()
{
    QVBoxLayout *l = nullptr;
    QWidget *w = page(this, &l);
    const Section S = M::ColorDynamics;

    l->addWidget(checkBox(S, i18n("Apply Per Tip"), "colorDynamicsPerTip"));
    l->addWidget(slider(S, i18n("Foreground/Background Jitter"), "clVr/jitter", 0, 100, i18n("%")));
    l->addWidget(control(S, BrushSettingsControl::WithRotation, "clVr"));
    l->addWidget(separator(w));
    l->addWidget(slider(S, i18n("Hue Jitter"), "H   ", 0, 100, i18n("%")));
    l->addWidget(slider(S, i18n("Saturation Jitter"), "Strt", 0, 100, i18n("%")));
    l->addWidget(slider(S, i18n("Brightness Jitter"), "Brgh", 0, 100, i18n("%")));
    l->addWidget(slider(S, i18n("Purity"), "purity", -100, 100, i18n("%")));

    l->addStretch(1);
    return w;
}

// ---- Transfer ------------------------------------------------------------------------------------------

QWidget *BrushSettingsPanel::createTransferPage()
{
    QVBoxLayout *l = nullptr;
    QWidget *w = page(this, &l);
    const Section S = M::Transfer;

    auto addGroup = [&](const QString &jitterLabel, const QString &dynamicsKey) {
        l->addWidget(slider(S, jitterLabel, dynamicsKey + "/jitter", 0, 100, i18n("%")));
        l->addWidget(control(S, BrushSettingsControl::WithRotation, dynamicsKey));
        BrushSettingsSlider *minimum = slider(S, i18n("Minimum"), dynamicsKey + "/Mnm ", 0, 100, i18n("%"));
        addRefresh([this, minimum, dynamicsKey]() {
            minimum->setEnabled(value(dynamicsKey + "/bVTy").toInt() != M::ControlOff);
        });
        l->addWidget(minimum);
    };

    addGroup(i18n("Opacity Jitter"), "opVr");
    l->addWidget(separator(w));
    addGroup(i18n("Flow Jitter"), "prVr");

    l->addStretch(1);
    return w;
}

// ---- Brush Pose ------------------------------------------------------------------------------------------

QWidget *BrushSettingsPanel::createBrushPosePage()
{
    QVBoxLayout *l = nullptr;
    QWidget *w = page(this, &l);
    const Section S = M::BrushPose;

    auto addPose = [&](const QString &label, const QString &key, const QString &overrideKey,
                       int minimum, int maximum, const QString &suffix) {
        l->addWidget(slider(S, label, key, minimum, maximum, suffix));
        QHBoxLayout *row = new QHBoxLayout();
        row->setContentsMargins(16, 0, 0, 0);
        row->addWidget(checkBox(S, i18n("Override %1", label), overrideKey));
        row->addStretch(1);
        l->addLayout(row);
    };

    addPose(i18n("Tilt X"), "brushPoseTiltX", "overridePoseTiltX", -100, 100, i18n("%"));
    addPose(i18n("Tilt Y"), "brushPoseTiltY", "overridePoseTiltY", -100, 100, i18n("%"));
    addPose(i18n("Rotation"), "brushPoseAngle", "overridePoseAngle", 0, 360, QStringLiteral("°"));
    addPose(i18n("Pressure"), "brushPosePressure", "overridePosePressure", 1, 100, i18n("%"));

    l->addStretch(1);
    return w;
}

// ---- the sections without settings ----------------------------------------------------------------------

QWidget *BrushSettingsPanel::createInfoPage(const QString &title, const QString &text)
{
    QWidget *w = new QWidget(this);
    QVBoxLayout *l = new QVBoxLayout(w);
    QLabel *heading = new QLabel(QString("<b>%1</b>").arg(title.toHtmlEscaped()), w);
    QLabel *body = new QLabel(text, w);
    body->setWordWrap(true);
    l->addWidget(heading);
    l->addWidget(body);
    l->addStretch(1);
    return w;
}
