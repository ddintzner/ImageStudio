/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "KisSelectionOptionsBar.h"

#include "KisOptionsBarWidgets.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QPainter>
#include <QPushButton>
#include <QRadialGradient>
#include <QSlider>
#include <QSpinBox>
#include <QToolButton>
#include <QtMath>

#include <kis_icon_utils.h>
#include <klocalizedstring.h>

KisSelectionOptionsBar::KisSelectionOptionsBar(QWidget *parent)
    : QWidget(parent)
{
    QHBoxLayout *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);

    auto separator = [this, layout]() {
        layout->addSpacing(4);
        layout->addWidget(KisOptionsBar::makeSeparator(this));
        layout->addSpacing(4);
    };

    // New / Add / Subtract / Intersect
    const char *icons[4] = {"optionsbar_sel_new", "optionsbar_sel_add",
                            "optionsbar_sel_subtract", "optionsbar_sel_intersect"};
    const QString tips[4] = {i18n("New selection"), i18n("Add to selection"),
                             i18n("Subtract from selection"), i18n("Intersect with selection")};
    QButtonGroup *group = new QButtonGroup(this);
    group->setExclusive(true);
    for (int i = 0; i < 4; i++) {
        m_modeButtons[i] = KisOptionsBar::makeButton(this, KisIconUtils::loadIcon(icons[i]), tips[i], true);
        group->addButton(m_modeButtons[i], i);
        layout->addWidget(m_modeButtons[i]);
    }
    m_modeButtons[New]->setChecked(true);
    connect(group, &QButtonGroup::idClicked, this, [this](int id) {
        m_mode = Mode(id);
        Q_EMIT modeChanged(id);
    });
    separator();

    // Magic Wand: Sample Size: [Point Sample v]  Tolerance: [32]
    m_wandSampleGroup = new QWidget(this);
    {
        QHBoxLayout *l = new QHBoxLayout(m_wandSampleGroup);
        l->setContentsMargins(0, 0, 0, 0);
        l->setSpacing(4);
        l->addWidget(new QLabel(i18n("Sample Size:"), m_wandSampleGroup));
        m_sampleSize = new QComboBox(m_wandSampleGroup);
        const int sizes[] = {1, 3, 5, 11, 31, 51, 101};
        for (int n : sizes) {
            m_sampleSize->addItem(n == 1 ? i18n("Point Sample") : i18n("%1 by %1 Average", n), n);
        }
        m_sampleSize->setFixedHeight(KisOptionsBar::ControlHeight - 2);
        m_sampleSize->setMinimumWidth(130);
        connect(m_sampleSize, qOverload<int>(&QComboBox::activated), this, [this](int index) {
            Q_EMIT sampleSizeChanged(m_sampleSize->itemData(index).toInt());
        });
        l->addWidget(m_sampleSize);
        l->addSpacing(6);
        m_tolerance = new KisOptionsBarField(i18n("Tolerance:"), QString(), m_wandSampleGroup);
        m_tolerance->setChevronVisible(false);
        m_tolerance->setRange(0, 255);
        m_tolerance->setDecimals(0);
        m_tolerance->setFieldWidth(44);
        m_tolerance->onValueChanged = [this](qreal v) { Q_EMIT toleranceChanged(qRound(v)); };
        l->addWidget(m_tolerance);
    }
    layout->addWidget(m_wandSampleGroup);
    m_wandSampleGroup->hide();

    m_feather = new KisOptionsBarField(i18n("Feather:"), i18n(" px"), this);
    m_feather->setToolTip(i18n("Softens edges of the selection"));
    m_feather->setRange(0, 250);
    m_feather->setChevronVisible(false);
    m_feather->onValueChanged = [this](qreal v) { Q_EMIT featherChanged(qRound(v)); };
    layout->addWidget(m_feather);
    layout->addSpacing(6);

    m_antiAlias = new QCheckBox(i18n("Anti-alias"), this);
    m_antiAlias->setToolTip(i18n("Smoothes edge transition"));
    m_antiAlias->setChecked(true);
    connect(m_antiAlias, &QCheckBox::toggled, this, &KisSelectionOptionsBar::antiAliasChanged);
    layout->addWidget(m_antiAlias);

    m_wandChecks = new QWidget(this);
    {
        QHBoxLayout *l = new QHBoxLayout(m_wandChecks);
        l->setContentsMargins(0, 0, 0, 0);
        l->setSpacing(4);
        l->addSpacing(6);
        m_contiguous = new QCheckBox(i18n("Contiguous"), m_wandChecks);
        m_contiguous->setChecked(true);
        connect(m_contiguous, &QCheckBox::toggled, this, &KisSelectionOptionsBar::contiguousChanged);
        l->addWidget(m_contiguous);
        l->addSpacing(6);
        m_sampleAllLayers = new QCheckBox(i18n("Sample All Layers"), m_wandChecks);
        connect(m_sampleAllLayers, &QCheckBox::toggled, this, &KisSelectionOptionsBar::sampleAllLayersChanged);
        l->addWidget(m_sampleAllLayers);
        l->addSpacing(4);
        l->addWidget(KisOptionsBar::makeSeparator(m_wandChecks));
        l->addSpacing(4);
        // Select Subject needs a subject-detection model; not available yet
        m_selectSubject = new QPushButton(i18n("Select Subject"), m_wandChecks);
        m_selectSubject->setFixedHeight(KisOptionsBar::ControlHeight);
        m_selectSubject->setEnabled(false);
        m_selectSubject->setToolTip(i18n("Select Subject is not available yet"));
        l->addWidget(m_selectSubject);
        QToolButton *subjectMenu = new QToolButton(m_wandChecks);
        subjectMenu->setArrowType(Qt::DownArrow);
        subjectMenu->setFixedSize(KisOptionsBar::ControlHeight, KisOptionsBar::ControlHeight);
        subjectMenu->setEnabled(false);
        l->addWidget(subjectMenu);
    }
    layout->addWidget(m_wandChecks);
    m_wandChecks->hide();

    // Quick Selection / Object Selection:
    //   [brush v]  or  Mode: [Rectangle v]  |  [ ] Sample All Layers
    //   [ ] Auto-Enhance  [x] Object Subtract  |  [Select Subject][v]
    m_smartGroup = new QWidget(this);
    {
        QHBoxLayout *l = new QHBoxLayout(m_smartGroup);
        l->setContentsMargins(0, 0, 0, 0);
        l->setSpacing(4);

        m_brushTip = new KisOptionsBarBrushTip(m_smartGroup);
        m_brushTip->setToolTip(i18n("Open the brush picker"));
        m_brushTip->setFixedSize(KisOptionsBar::BrushTipWidth, KisOptionsBar::BrushTipHeight);
        l->addWidget(m_brushTip);

        m_objectModeGroup = new QWidget(m_smartGroup);
        {
            QHBoxLayout *ml = new QHBoxLayout(m_objectModeGroup);
            ml->setContentsMargins(0, 0, 0, 0);
            ml->setSpacing(4);
            ml->addWidget(new QLabel(i18n("Mode:"), m_objectModeGroup));
            m_objectMode = new QComboBox(m_objectModeGroup);
            m_objectMode->addItem(KisIconUtils::loadIcon("tool_rect_selection"), i18n("Rectangle"));
            m_objectMode->addItem(KisIconUtils::loadIcon("tool_outline_selection"), i18n("Lasso"));
            m_objectMode->setFixedHeight(KisOptionsBar::ControlHeight - 2);
            m_objectMode->setMinimumWidth(110);
            m_objectMode->setToolTip(i18n("Draw a rectangle or a lasso around the object"));
            connect(m_objectMode, qOverload<int>(&QComboBox::activated), this,
                    &KisSelectionOptionsBar::objectModeChanged);
            ml->addWidget(m_objectMode);
        }
        l->addWidget(m_objectModeGroup);

        l->addSpacing(4);
        l->addWidget(KisOptionsBar::makeSeparator(m_smartGroup));
        l->addSpacing(4);

        m_smartSampleAll = new QCheckBox(i18n("Sample All Layers"), m_smartGroup);
        m_smartSampleAll->setToolTip(i18n("Make the selection from all visible layers, not only the current one"));
        connect(m_smartSampleAll, &QCheckBox::toggled, this, &KisSelectionOptionsBar::sampleAllLayersChanged);
        l->addWidget(m_smartSampleAll);
        l->addSpacing(6);
        m_autoEnhance = new QCheckBox(i18n("Auto-Enhance"), m_smartGroup);
        m_autoEnhance->setToolTip(i18n("Smooth the selection edge and let it flow towards image edges"));
        connect(m_autoEnhance, &QCheckBox::toggled, this, &KisSelectionOptionsBar::autoEnhanceChanged);
        l->addWidget(m_autoEnhance);
        l->addSpacing(6);
        m_objectSubtract = new QCheckBox(i18n("Object Subtract"), m_smartGroup);
        m_objectSubtract->setChecked(true);
        m_objectSubtract->setToolTip(i18n("When subtracting, find the object inside the region and remove it, "
                                          "instead of removing the whole region"));
        connect(m_objectSubtract, &QCheckBox::toggled, this, &KisSelectionOptionsBar::objectSubtractChanged);
        l->addWidget(m_objectSubtract);

        l->addSpacing(4);
        l->addWidget(KisOptionsBar::makeSeparator(m_smartGroup));
        l->addSpacing(4);
        // Select Subject needs a subject-detection model; not available yet
        QPushButton *subject = new QPushButton(i18n("Select Subject"), m_smartGroup);
        subject->setFixedHeight(KisOptionsBar::ControlHeight);
        subject->setEnabled(false);
        subject->setToolTip(i18n("Select Subject is not available yet"));
        l->addWidget(subject);
        QToolButton *subjectMenu = new QToolButton(m_smartGroup);
        subjectMenu->setArrowType(Qt::DownArrow);
        subjectMenu->setFixedSize(KisOptionsBar::ControlHeight, KisOptionsBar::ControlHeight);
        subjectMenu->setEnabled(false);
        l->addWidget(subjectMenu);
    }
    layout->addWidget(m_smartGroup);
    m_smartGroup->hide();

    // The brush picker of the Quick Selection tool: Size, Hardness,
    // Spacing and what drives the size, as in the classic editor
    m_brushPopup = new QFrame(this, Qt::Popup);
    m_brushPopup->setObjectName(QStringLiteral("quickSelectionBrushPicker"));
    m_brushPopup->setFrameShape(QFrame::StyledPanel);
    {
        QGridLayout *g = new QGridLayout(m_brushPopup);
        g->setContentsMargins(10, 10, 10, 10);
        g->setHorizontalSpacing(8);
        g->setVerticalSpacing(6);
        auto row = [&](int r, const QString &caption, int min, int max, const QString &suffix,
                       QSlider *&slider, QSpinBox *&spin) {
            g->addWidget(new QLabel(caption, m_brushPopup), r, 0);
            spin = new QSpinBox(m_brushPopup);
            spin->setRange(min, max);
            spin->setSuffix(suffix);
            spin->setFixedWidth(76);
            g->addWidget(spin, r, 2);
            slider = new QSlider(Qt::Horizontal, m_brushPopup);
            slider->setRange(min, max);
            slider->setMinimumWidth(150);
            g->addWidget(slider, r + 1, 0, 1, 3);
            connect(slider, &QSlider::valueChanged, spin, &QSpinBox::setValue);
            connect(spin, qOverload<int>(&QSpinBox::valueChanged), slider, &QSlider::setValue);
        };
        row(0, i18n("Size:"), 1, 5000, i18n(" px"), m_sizeSlider, m_sizeSpin);
        row(2, i18n("Hardness:"), 0, 100, i18n("%"), m_hardnessSlider, m_hardnessSpin);
        row(4, i18n("Spacing:"), 1, 1000, i18n("%"), m_spacingSlider, m_spacingSpin);
        g->addWidget(new QLabel(i18n("Size:"), m_brushPopup), 6, 0);
        m_sizeControl = new QComboBox(m_brushPopup);
        m_sizeControl->addItem(i18n("Off"));
        m_sizeControl->addItem(i18n("Pen Pressure"));
        m_sizeControl->addItem(i18n("Stylus Wheel"));
        m_sizeControl->setItemData(2, false, Qt::UserRole - 1);   // no stylus wheel input yet
        g->addWidget(m_sizeControl, 6, 1, 1, 2);
        // the size slider is easier to use on a square-root scale, but the
        // classic editor's is linear; keep it linear and let the field type
        m_sizeSpin->setValue(30);
        m_hardnessSpin->setValue(100);
        m_spacingSpin->setValue(25);

        connect(m_sizeSpin, qOverload<int>(&QSpinBox::valueChanged), this, [this](int v) {
            updateBrushTip();
            Q_EMIT brushSizeChanged(v);
        });
        auto settings = [this]() {
            updateBrushTip();
            Q_EMIT brushSettingsChanged(m_hardnessSpin->value(), m_spacingSpin->value(),
                                        m_sizeControl->currentIndex());
        };
        connect(m_hardnessSpin, qOverload<int>(&QSpinBox::valueChanged), this, settings);
        connect(m_spacingSpin, qOverload<int>(&QSpinBox::valueChanged), this, settings);
        connect(m_sizeControl, qOverload<int>(&QComboBox::activated), this, settings);
    }
    m_brushPopup->hide();
    connect(m_brushTip, &QToolButton::clicked, this, &KisSelectionOptionsBar::showBrushPopup);
    updateBrushTip();

    // Style: [Normal v]  Width: [ ] <-> Height: [ ]
    m_styleGroup = new QWidget(this);
    {
        QHBoxLayout *l = new QHBoxLayout(m_styleGroup);
        l->setContentsMargins(0, 0, 0, 0);
        l->setSpacing(4);
        l->addSpacing(4);
        l->addWidget(KisOptionsBar::makeSeparator(m_styleGroup));
        l->addSpacing(4);
        l->addWidget(new QLabel(i18n("Style:"), m_styleGroup));
        m_styleCombo = new QComboBox(m_styleGroup);
        m_styleCombo->setToolTip(i18n("Sets how marquee tool draws"));
        m_styleCombo->addItem(i18n("Normal"));
        m_styleCombo->addItem(i18n("Fixed Ratio"));
        m_styleCombo->addItem(i18n("Fixed Size"));
        m_styleCombo->setFixedHeight(KisOptionsBar::ControlHeight - 2);
        m_styleCombo->setMinimumWidth(100);
        connect(m_styleCombo, qOverload<int>(&QComboBox::activated), this, [this](int index) {
            m_style = Style(index);
            updateStyleFields();
            emitStyle();
        });
        l->addWidget(m_styleCombo);
        l->addSpacing(6);

        m_width = new KisOptionsBarField(i18n("Width:"), QString(), m_styleGroup);
        m_width->setToolTip(i18n("Set the selection width"));
        m_width->setChevronVisible(false);
        m_width->setFieldWidth(52);
        m_width->onValueChanged = [this](qreal v) {
            (m_style == FixedSize ? m_size : m_ratio)[0] = v;
            emitStyle();
        };
        l->addWidget(m_width);

        m_swap = KisOptionsBar::makeButton(m_styleGroup, KisIconUtils::loadIcon("optionsbar_swap"),
                                           i18n("Swaps height and width"));
        connect(m_swap, &QToolButton::clicked, this, [this]() {
            qreal *pair = m_style == FixedSize ? m_size : m_ratio;
            std::swap(pair[0], pair[1]);
            updateStyleFields();
            emitStyle();
        });
        l->addWidget(m_swap);

        m_height = new KisOptionsBarField(i18n("Height:"), QString(), m_styleGroup);
        m_height->setToolTip(i18n("Set the selection height"));
        m_height->setChevronVisible(false);
        m_height->setFieldWidth(52);
        m_height->onValueChanged = [this](qreal v) {
            (m_style == FixedSize ? m_size : m_ratio)[1] = v;
            emitStyle();
        };
        l->addWidget(m_height);
    }
    layout->addWidget(m_styleGroup);
    separator();

    m_selectAndMask = new QPushButton(i18n("Select and Mask..."), this);
    m_selectAndMask->setToolTip(i18n("Create or refine a selection"));
    m_selectAndMask->setFixedHeight(KisOptionsBar::ControlHeight);
    connect(m_selectAndMask, &QPushButton::clicked, this, &KisSelectionOptionsBar::selectAndMaskRequested);
    layout->addWidget(m_selectAndMask);

    updateStyleFields();
}

void KisSelectionOptionsBar::setMode(Mode mode)
{
    m_mode = mode;
    m_modeButtons[mode]->setChecked(true);
}

void KisSelectionOptionsBar::setFeather(int px)
{
    m_feather->setValue(px);
}

void KisSelectionOptionsBar::setAntiAlias(bool on)
{
    QSignalBlocker b(m_antiAlias);
    m_antiAlias->setChecked(on);
}

void KisSelectionOptionsBar::setStyle(Style style, qreal width, qreal height)
{
    m_style = style;
    if (style == FixedSize) {
        m_size[0] = width;
        m_size[1] = height;
    } else if (style == FixedRatio) {
        m_ratio[0] = width;
        m_ratio[1] = height;
    }
    m_styleCombo->setCurrentIndex(style);
    updateStyleFields();
}

void KisSelectionOptionsBar::setAntiAliasAvailable(bool available)
{
    m_antiAlias->setEnabled(available);
    if (!available) setAntiAlias(false);
}

void KisSelectionOptionsBar::setStyleVisible(bool visible)
{
    m_styleGroup->setVisible(visible);
}

void KisSelectionOptionsBar::setWandVisible(bool visible)
{
    m_wandSampleGroup->setVisible(visible);
    m_wandChecks->setVisible(visible);
    m_feather->setVisible(!visible);    // the wand bar has no Feather field
}

void KisSelectionOptionsBar::setWandOptions(int sampleSize, int tolerance, bool contiguous, bool sampleAllLayers)
{
    const QSignalBlocker b1(m_sampleSize), b2(m_contiguous), b3(m_sampleAllLayers);
    const int index = m_sampleSize->findData(sampleSize);
    m_sampleSize->setCurrentIndex(index >= 0 ? index : 0);
    m_tolerance->setValue(tolerance);
    m_contiguous->setChecked(contiguous);
    m_sampleAllLayers->setChecked(sampleAllLayers);
}

void KisSelectionOptionsBar::setSelectAndMaskAvailable(bool available)
{
    m_selectAndMask->setEnabled(available);
}

void KisSelectionOptionsBar::updateStyleFields()
{
    const bool on = m_style != Normal;
    m_width->setEnabled(on);
    m_height->setEnabled(on);
    m_swap->setEnabled(on);

    if (m_style == FixedSize) {
        m_width->setDecimals(0);
        m_height->setDecimals(0);
        m_width->setRange(1, 30000);
        m_height->setRange(1, 30000);
        m_width->setValue(m_size[0]);
        m_height->setValue(m_size[1]);
    } else {
        m_width->setDecimals(1);
        m_height->setDecimals(1);
        m_width->setRange(0.001, 1000);
        m_height->setRange(0.001, 1000);
        m_width->setValue(m_ratio[0]);
        m_height->setValue(m_ratio[1]);
    }
}

void KisSelectionOptionsBar::emitStyle()
{
    const qreal *pair = m_style == FixedSize ? m_size : m_ratio;
    Q_EMIT styleChanged(m_style, pair[0], pair[1]);
}

void KisSelectionOptionsBar::showBrushPopup()
{
    m_brushPopup->adjustSize();
    m_brushPopup->move(m_brushTip->mapToGlobal(QPoint(0, m_brushTip->height() + 2)));
    m_brushPopup->show();
}

void KisSelectionOptionsBar::updateBrushTip()
{
    // a round dab whose soft edge follows Hardness
    const int side = 40;
    QImage tip(side, side, QImage::Format_ARGB32_Premultiplied);
    tip.fill(Qt::transparent);
    QPainter p(&tip);
    p.setRenderHint(QPainter::Antialiasing);
    const QColor c = palette().color(QPalette::Text);
    QRadialGradient g(QPointF(side / 2.0, side / 2.0), side / 2.0 - 1);
    const qreal hard = m_hardnessSpin ? m_hardnessSpin->value() / 100.0 : 1.0;
    g.setColorAt(0, c);
    g.setColorAt(qBound(0.0, hard * 0.98, 0.98), c);
    QColor clear = c;
    clear.setAlpha(0);
    g.setColorAt(1, clear);
    p.setPen(Qt::NoPen);
    p.setBrush(g);
    p.drawEllipse(QRectF(1, 1, side - 2, side - 2));
    p.end();
    m_brushTip->setThumbnail(tip);
    m_brushTip->setBrushSize(m_sizeSpin ? m_sizeSpin->value() : 30);
    m_brushTip->update();
}

void KisSelectionOptionsBar::updateSmartGroup()
{
    const bool smart = m_quick || m_object;
    m_smartGroup->setVisible(smart);
    m_brushTip->setVisible(m_quick);
    m_objectModeGroup->setVisible(m_object);
    m_objectSubtract->setVisible(m_object);
    // the Quick Selection tool has no Intersect mode
    m_modeButtons[Intersect]->setVisible(!m_quick);
    if (smart) {
        m_feather->hide();
        m_antiAlias->hide();
        m_styleGroup->hide();
        m_wandSampleGroup->hide();
        m_wandChecks->hide();
    } else {
        m_antiAlias->show();
    }
}

void KisSelectionOptionsBar::setQuickVisible(bool visible)
{
    m_quick = visible;
    if (visible) m_object = false;
    updateSmartGroup();
    if (!visible && !m_object) m_feather->setVisible(!m_wandChecks->isVisible());
}

void KisSelectionOptionsBar::setObjectVisible(bool visible)
{
    m_object = visible;
    if (visible) m_quick = false;
    updateSmartGroup();
    if (!visible && !m_quick) m_feather->setVisible(!m_wandChecks->isVisible());
}

void KisSelectionOptionsBar::setQuickOptions(qreal brushSize, int hardness, int spacing, int sizeControl,
                                             bool sampleAllLayers, bool autoEnhance)
{
    const QSignalBlocker b1(m_sizeSpin), b2(m_hardnessSpin), b3(m_spacingSpin), b4(m_sizeControl),
        b5(m_smartSampleAll), b6(m_autoEnhance), b7(m_sizeSlider), b8(m_hardnessSlider), b9(m_spacingSlider);
    m_sizeSpin->setValue(qRound(brushSize));
    m_sizeSlider->setValue(qRound(brushSize));
    m_hardnessSpin->setValue(hardness);
    m_hardnessSlider->setValue(hardness);
    m_spacingSpin->setValue(spacing);
    m_spacingSlider->setValue(spacing);
    m_sizeControl->setCurrentIndex(qBound(0, sizeControl, 2));
    m_smartSampleAll->setChecked(sampleAllLayers);
    m_autoEnhance->setChecked(autoEnhance);
    updateBrushTip();
}

void KisSelectionOptionsBar::setObjectOptions(int objectMode, bool sampleAllLayers, bool autoEnhance, bool objectSubtract)
{
    const QSignalBlocker b1(m_objectMode), b2(m_smartSampleAll), b3(m_autoEnhance), b4(m_objectSubtract);
    m_objectMode->setCurrentIndex(qBound(0, objectMode, 1));
    m_smartSampleAll->setChecked(sampleAllLayers);
    m_autoEnhance->setChecked(autoEnhance);
    m_objectSubtract->setChecked(objectSubtract);
}

void KisSelectionOptionsBar::setQuickBrushSize(qreal px)
{
    const QSignalBlocker b1(m_sizeSpin), b2(m_sizeSlider);
    m_sizeSpin->setValue(qRound(px));
    m_sizeSlider->setValue(qRound(px));
    updateBrushTip();
}
