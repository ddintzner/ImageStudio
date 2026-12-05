/*
 *  kis_tool_brush.cc - part of Krita
 *
 *  SPDX-FileCopyrightText: 2003-2004 Boudewijn Rempt <boud@valdyas.org>
 *  SPDX-FileCopyrightText: 2015 Moritz Molch <kde@moritzmolch.de>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "kis_tool_brush.h"
#include "kis_tool_line_helper.h"
#include <kis_image.h>
#include <kis_node.h>
#include <kis_paint_information.h>
#include <kis_icon.h>

#include <QCheckBox>
#include <QComboBox>

#include <klocalizedstring.h>
#include <QAction>
#include <QLabel>
#include <kactioncollection.h>

#include <KoCanvasBase.h>
#include <KoCanvasController.h>

#include <kis_action_registry.h>
#include "kis_cursor.h"
#include <KoPointerEvent.h>
#include "kis_config.h"
#include "kis_slider_spin_box.h"
#include "kundo2magicstring.h"

#include <KisUsageLogger.h>
#include "kis_types.h"
#include "kis_tool.h"
#include "kis_paintop_preset.h"
#include "kis_paintop_settings.h"
#include "kis_aspect_ratio_locker.h"
#include "kis_floating_message.h"
#include "canvas/kis_canvas2.h"
#include "KisViewManager.h"
#include <KoCanvasResourcesIds.h>
#include <KoCanvasResourceProvider.h>
#include <KoColor.h>
#include <KoColorSpace.h>
#include <kis_paint_device.h>
#include <kis_coordinates_converter.h>
#include <kis_canvas_resource_provider.h>

#define MAXIMUM_SMOOTHNESS_DISTANCE 1000.0 // 0..1000.0 == weight in gui
#define MAXIMUM_MAGNETISM 1000


void KisToolBrush::addSmoothingAction(int enumId, const QString &id)
{
    /**
     * KisToolBrush is the base of several tools, but the actions
     * should be unique, so let's be careful with them
     */
    QAction *a = action(id);
    connect(a, SIGNAL(triggered()), &m_signalMapper, SLOT(map()));
    m_signalMapper.setMapping(a, enumId);
}

KisToolBrush::KisToolBrush(KoCanvasBase * canvas)
    : KisToolFreehand(canvas,
                      KisCursor::load("tool_freehand_cursor.xpm", 2, 2),
                      kundo2_i18n("Freehand Brush Stroke"))
{
    setObjectName("tool_brush");
    setIsOpacityPresetMode(true);

    m_lineHelper.reset(new KisToolLineHelper(paintingInformationBuilder(),
                                             canvas->resourceManager(),
                                             kundo2_i18n("Straight Line Stroke")));

    connect(this, SIGNAL(smoothingTypeChanged()), this, SLOT(resetCursorStyle()));

    addSmoothingAction(KisSmoothingOptions::NO_SMOOTHING, "set_no_brush_smoothing");
    addSmoothingAction(KisSmoothingOptions::SIMPLE_SMOOTHING, "set_simple_brush_smoothing");
    addSmoothingAction(KisSmoothingOptions::WEIGHTED_SMOOTHING, "set_weighted_brush_smoothing");
    addSmoothingAction(KisSmoothingOptions::STABILIZER, "set_stabilizer_brush_smoothing");
    addSmoothingAction(KisSmoothingOptions::PIXEL_PERFECT, "set_pixel_perfect_smoothing");
}

KisToolBrush::~KisToolBrush()
{
}

void KisToolBrush::beginPrimaryAction(KoPointerEvent *event)
{
    m_lineClick = false;
    m_axisLock = false;
    m_axis = -1;

    const bool shift = event->modifiers() & Qt::ShiftModifier;
    KisNodeSP node = currentNode();

    if (shift && m_hasLastStrokeEnd && node && KisNodeSP(m_lastStrokeNode) == node && nodeEditable() &&
            nodePaintAbility() == KisToolPaint::PAINT && !m_lineHelper->isRunning()) {
        // join the last stroke's end to this click
        const QPointF end = convertToPixelCoord(event);

        m_lineHelper->setEnabled(true);
        m_lineHelper->setUseSensors(true);
        m_lineHelper->start(event, canvas()->resourceManager());
        m_lineHelper->clearPoints();
        m_lineHelper->addPoint(KisPaintInformation(m_lastStrokeEnd), m_lastStrokeEnd);
        m_lineHelper->addPoint(event, end);
        m_lineHelper->repaintLine(image(), node, image().data());
        m_lineHelper->end();

        m_lastStrokeEnd = end;
        m_lineClick = true;
        requestUpdateOutline(event->point, event);
        return;
    }

    if (shift) {
        // nothing to join: keep this stroke horizontal or vertical
        m_axisLock = true;
        m_axisOrigin = event->point;
    }

    KisToolFreehand::beginPrimaryAction(event);
    m_lastPaintedPoint = event->point;
}

QPointF KisToolBrush::axisLocked(const QPointF &documentPoint)
{
    const QPointF widgetDelta = convertDocumentToWidget(documentPoint) - convertDocumentToWidget(m_axisOrigin);
    if (m_axis < 0) {
        // decide once the pointer has really moved
        if (qAbs(widgetDelta.x()) < 3 && qAbs(widgetDelta.y()) < 3) return m_axisOrigin;
        m_axis = qAbs(widgetDelta.x()) >= qAbs(widgetDelta.y()) ? 0 : 1;
    }
    return m_axis == 0 ? QPointF(documentPoint.x(), m_axisOrigin.y())
                       : QPointF(m_axisOrigin.x(), documentPoint.y());
}

void KisToolBrush::continuePrimaryAction(KoPointerEvent *event)
{
    if (m_lineClick) return;

    if (m_axisLock) {
        KoPointerEvent locked(event, axisLocked(event->point));
        KisToolFreehand::continuePrimaryAction(&locked);
        m_lastPaintedPoint = locked.point;
        return;
    }

    KisToolFreehand::continuePrimaryAction(event);
    m_lastPaintedPoint = event->point;
}

void KisToolBrush::endPrimaryAction(KoPointerEvent *event)
{
    if (m_lineClick) {
        m_lineClick = false;
        return;
    }

    const bool wasPainting = mode() == KisTool::PAINT_MODE;

    if (m_axisLock) {
        KoPointerEvent locked(event, axisLocked(event->point));
        KisToolFreehand::endPrimaryAction(&locked);
        m_lastPaintedPoint = locked.point;
    } else {
        KisToolFreehand::endPrimaryAction(event);
        m_lastPaintedPoint = event->point;
    }
    m_axisLock = false;
    if (!wasPainting) return;

    // remember where this stroke ended, for the next Shift-click
    m_lastStrokeEnd = convertToPixelCoord(m_lastPaintedPoint);
    m_lastStrokeNode = currentNode();
    m_hasLastStrokeEnd = true;
}

void KisToolBrush::activate(const QSet<KoShape*> &shapes)
{
    KisToolFreehand::activate(shapes);
    connect(&m_signalMapper, SIGNAL(mapped(int)), SLOT(slotSetSmoothingType(int)), Qt::UniqueConnection);

    m_configGroup = KSharedConfig::openConfig()->group(toolId());
    optionWidgets(); // Ensure m_chkAssistant is initialized.
    QAction *toggleaction = action("toggle_assistant");
    connect(toggleaction, SIGNAL(triggered(bool)), m_chkAssistant, SLOT(toggle()), Qt::UniqueConnection);
}

void KisToolBrush::deactivate()
{
    disconnect(&m_signalMapper, 0, this, 0);
    QAction *toggleaction = action("toggle_assistant");
    disconnect(toggleaction, 0, m_chkAssistant, 0);

    KisToolFreehand::deactivate();
}

int KisToolBrush::smoothingType() const
{
    return smoothingOptions()->smoothingType();
}

bool KisToolBrush::smoothPressure() const
{
    return smoothingOptions()->smoothPressure();
}

int KisToolBrush::smoothnessQualityMin() const
{
    return smoothingOptions()->smoothnessDistanceMin();
}

int KisToolBrush::smoothnessQualityMax() const
{
    return smoothingOptions()->smoothnessDistanceMax();
}

qreal KisToolBrush::smoothnessFactor() const
{
    return smoothingOptions()->tailAggressiveness();
}

void KisToolBrush::slotSetSmoothingType(int index)
{
    /**
     * The slot can also be called from smoothing-type-switching
     * action that would mean the combo box will not be synchronized
     */
    if (m_cmbSmoothingType->currentIndex() != index) {
        m_cmbSmoothingType->setCurrentIndex(index);
    }

    switch (index) {
    case KisSmoothingOptions::NO_SMOOTHING:
        smoothingOptions()->setSmoothingType(KisSmoothingOptions::NO_SMOOTHING);
        m_lblSmoothnessDistanceMin->setVisible(false);
        m_sliderSmoothnessDistanceMin->setVisible(false);
        m_lblSmoothnessDistanceMax->setVisible(false);
        m_sliderSmoothnessDistanceMax->setVisible(false);
        m_distanceAspectButton->setVisible(false);
        showControl(m_sliderTailAggressiveness, false);
        showControl(m_chkSmoothPressure, false);
        showControl(m_chkUseScalableDistance, false);
        showControl(m_sliderDelayDistance, false);
        showControl(m_chkFinishStabilizedCurve, false);
        showControl(m_chkStabilizeSensors, false);
        break;
    case KisSmoothingOptions::SIMPLE_SMOOTHING:
        smoothingOptions()->setSmoothingType(KisSmoothingOptions::SIMPLE_SMOOTHING);
        m_lblSmoothnessDistanceMin->setVisible(false);
        m_sliderSmoothnessDistanceMin->setVisible(false);
        m_lblSmoothnessDistanceMax->setVisible(false);
        m_sliderSmoothnessDistanceMax->setVisible(false);
        m_distanceAspectButton->setVisible(false);
        showControl(m_sliderTailAggressiveness, false);
        showControl(m_chkSmoothPressure, false);
        showControl(m_chkUseScalableDistance, false);
        showControl(m_sliderDelayDistance, false);
        showControl(m_chkFinishStabilizedCurve, false);
        showControl(m_chkStabilizeSensors, false);
        break;
    case KisSmoothingOptions::WEIGHTED_SMOOTHING:
        smoothingOptions()->setSmoothingType(KisSmoothingOptions::WEIGHTED_SMOOTHING);
        m_lblSmoothnessDistanceMin->setVisible(true);
        m_sliderSmoothnessDistanceMin->setVisible(true);
        m_lblSmoothnessDistanceMax->setVisible(true);
        m_sliderSmoothnessDistanceMax->setVisible(true);
        m_distanceAspectButton->setVisible(true);
        showControl(m_sliderTailAggressiveness, true);
        showControl(m_chkSmoothPressure, true);
        showControl(m_chkUseScalableDistance, true);
        showControl(m_sliderDelayDistance, false);
        showControl(m_chkFinishStabilizedCurve, false);
        showControl(m_chkStabilizeSensors, false);
        break;
    case KisSmoothingOptions::STABILIZER:
        smoothingOptions()->setSmoothingType(KisSmoothingOptions::STABILIZER);
        m_lblSmoothnessDistanceMin->setVisible(true);
        m_sliderSmoothnessDistanceMin->setVisible(true);
        m_lblSmoothnessDistanceMax->setVisible(true);
        m_sliderSmoothnessDistanceMax->setVisible(true);
        m_distanceAspectButton->setVisible(true);
        showControl(m_sliderTailAggressiveness, false);
        showControl(m_chkSmoothPressure, false);
        showControl(m_sliderDelayDistance, true);
        showControl(m_chkFinishStabilizedCurve, true);
        showControl(m_chkStabilizeSensors, true);

        // scalable distance option is disabled due to bug 421314
        showControl(m_chkUseScalableDistance, false);
        break;
    case KisSmoothingOptions::PIXEL_PERFECT:
    default:
        smoothingOptions()->setSmoothingType(KisSmoothingOptions::PIXEL_PERFECT);
        m_lblSmoothnessDistanceMin->setVisible(false);
        m_sliderSmoothnessDistanceMin->setVisible(false);
        m_lblSmoothnessDistanceMax->setVisible(false);
        m_sliderSmoothnessDistanceMax->setVisible(false);
        m_distanceAspectButton->setVisible(false);
        showControl(m_sliderTailAggressiveness, false);
        showControl(m_chkSmoothPressure, false);
        showControl(m_chkUseScalableDistance, false);
        showControl(m_sliderDelayDistance, false);
        showControl(m_chkFinishStabilizedCurve, false);
        showControl(m_chkStabilizeSensors, false);
    }
    updateSmoothnessDistanceLabel();

    Q_EMIT smoothingTypeChanged();
}

void KisToolBrush::updateSmoothnessDistanceLabel()
{
    const qreal oldValueMin = m_sliderSmoothnessDistanceMin->value();
    const qreal oldValueMax = m_sliderSmoothnessDistanceMax->value();

    if (smoothingType() == KisSmoothingOptions::STABILIZER) {
        m_lblSmoothnessDistanceMin->setText(i18n("Sample Count at Max Speed:"));
        m_sliderSmoothnessDistanceMin->setRange(3.0, MAXIMUM_SMOOTHNESS_DISTANCE, 0);
        m_sliderSmoothnessDistanceMin->setSingleStep(1);
        m_sliderSmoothnessDistanceMin->setExponentRatio(3.0); // help pick smaller values

        if (!qFuzzyCompare(m_sliderSmoothnessDistanceMin->value(), oldValueMin)) {
            // the slider will emit the change signal automatically
            m_sliderSmoothnessDistanceMin->setValue(qRound(oldValueMin));
        }

        m_lblSmoothnessDistanceMax->setText(i18n("Sample Count at Min Speed:"));
        m_sliderSmoothnessDistanceMax->setRange(3.0, MAXIMUM_SMOOTHNESS_DISTANCE, 0);
        m_sliderSmoothnessDistanceMax->setSingleStep(1);
        m_sliderSmoothnessDistanceMax->setExponentRatio(3.0); // help pick smaller values

        if (!qFuzzyCompare(m_sliderSmoothnessDistanceMax->value(), oldValueMax)) {
            // the slider will emit the change signal automatically
            m_sliderSmoothnessDistanceMax->setValue(qRound(oldValueMax));
        }
    } else {
        m_lblSmoothnessDistanceMin->setText(i18n("Distance at Max Speed:"));
        m_sliderSmoothnessDistanceMin->setRange(3.0, MAXIMUM_SMOOTHNESS_DISTANCE, 1);
        m_sliderSmoothnessDistanceMin->setSingleStep(1);
        m_sliderSmoothnessDistanceMin->setExponentRatio(3.0); // help pick smaller values

        if (!qFuzzyCompare(m_sliderSmoothnessDistanceMin->value(), oldValueMin)) {
            // the slider will emit the change signal automatically
            m_sliderSmoothnessDistanceMin->setValue(oldValueMin);
        }

        m_lblSmoothnessDistanceMax->setText(i18n("Distance at Min Speed:"));
        m_sliderSmoothnessDistanceMax->setRange(3.0, MAXIMUM_SMOOTHNESS_DISTANCE, 1);
        m_sliderSmoothnessDistanceMax->setSingleStep(1);
        m_sliderSmoothnessDistanceMax->setExponentRatio(3.0); // help pick smaller values

        if (!qFuzzyCompare(m_sliderSmoothnessDistanceMax->value(), oldValueMax)) {
            // the slider will emit the change signal automatically
            m_sliderSmoothnessDistanceMax->setValue(oldValueMax);
        }
    }
}

void KisToolBrush::slotSetSmoothnessDistanceMin(qreal distance)
{
    smoothingOptions()->setSmoothnessDistanceMin(distance);
    Q_EMIT smoothnessQualityChanged();
}

void KisToolBrush::slotSetSmoothnessDistanceMax(qreal distance)
{
    smoothingOptions()->setSmoothnessDistanceMax(distance);
    Q_EMIT smoothnessQualityChanged();
}

void KisToolBrush::slotSetSmoothnessDistanceKeepAspectRatio(bool value)
{
    smoothingOptions()->setSmoothnessDistanceKeepAspectRatio(value);
}

void KisToolBrush::slotSetTailAggressiveness(qreal argh_rhhrr)
{
    smoothingOptions()->setTailAggressiveness(argh_rhhrr);
    Q_EMIT smoothnessFactorChanged();
}

// used with weighted smoothing
void KisToolBrush::setSmoothPressure(bool value)
{
    smoothingOptions()->setSmoothPressure(value);
}

void KisToolBrush::slotSetMagnetism(int magnetism)
{
    m_magnetism = expf(magnetism / (double)MAXIMUM_MAGNETISM) / expf(1.0);
}

bool KisToolBrush::useScalableDistance() const
{
    return smoothingOptions()->useScalableDistance();
}

// used with weighted smoothing
void KisToolBrush::setUseScalableDistance(bool value)
{
    smoothingOptions()->setUseScalableDistance(value);

    Q_EMIT useScalableDistanceChanged();
}

void KisToolBrush::resetCursorStyle()
{
    KisConfig cfg(true);
    CursorStyle cursorStyle = cfg.newCursorStyle();

    // When the stabilizer is in use, we avoid using the brush outline cursor,
    // because it would hide the real position of the cursor to the user,
    // yielding unexpected results.
    if (smoothingOptions()->smoothingType() == KisSmoothingOptions::STABILIZER &&
            smoothingOptions()->useDelayDistance() &&
            cursorStyle == CURSOR_STYLE_NO_CURSOR) {

        useCursor(KisCursor::roundCursor());
    } else {
        KisToolFreehand::resetCursorStyle();
    }

    overrideCursorIfNotEditable();
}

// stabilizer brush settings
bool KisToolBrush::useDelayDistance() const
{
    return smoothingOptions()->useDelayDistance();
}

qreal KisToolBrush::delayDistance() const
{
    return smoothingOptions()->delayDistance();
}

void KisToolBrush::setUseDelayDistance(bool value)
{
    smoothingOptions()->setUseDelayDistance(value);
    m_sliderDelayDistance->setEnabled(value);
    enableControl(m_chkFinishStabilizedCurve, !value);

    Q_EMIT useDelayDistanceChanged();
}

void KisToolBrush::setDelayDistance(qreal value)
{
    smoothingOptions()->setDelayDistance(value);
    Q_EMIT delayDistanceChanged();
}

void KisToolBrush::setFinishStabilizedCurve(bool value)
{
    smoothingOptions()->setFinishStabilizedCurve(value);

    Q_EMIT finishStabilizedCurveChanged();
}

bool KisToolBrush::finishStabilizedCurve() const
{
    return smoothingOptions()->finishStabilizedCurve();
}

void KisToolBrush::setStabilizeSensors(bool value)
{
    smoothingOptions()->setStabilizeSensors(value);
    Q_EMIT stabilizeSensorsChanged();
}

bool KisToolBrush::stabilizeSensors() const
{
    return smoothingOptions()->stabilizeSensors();
}

void KisToolBrush::updateSettingsViews()
{
    m_cmbSmoothingType->setCurrentIndex(smoothingOptions()->smoothingType());

    m_sliderSmoothnessDistanceMin->setValue(smoothingOptions()->smoothnessDistanceMin());
    m_sliderSmoothnessDistanceMax->setValue(smoothingOptions()->smoothnessDistanceMax());
    m_chkDelayDistance->setChecked(smoothingOptions()->useDelayDistance());
    m_sliderDelayDistance->setValue(smoothingOptions()->delayDistance());
    m_sliderTailAggressiveness->setValue(smoothingOptions()->tailAggressiveness());
    m_chkSmoothPressure->setChecked(smoothingOptions()->smoothPressure());
    m_chkUseScalableDistance->setChecked(smoothingOptions()->useScalableDistance());
    m_cmbSmoothingType->setCurrentIndex((int)smoothingOptions()->smoothingType());
    m_chkStabilizeSensors->setChecked(smoothingOptions()->stabilizeSensors());

    Q_EMIT smoothnessQualityChanged();
    Q_EMIT smoothnessFactorChanged();
    Q_EMIT smoothPressureChanged();
    Q_EMIT smoothingTypeChanged();
    Q_EMIT useScalableDistanceChanged();
    Q_EMIT useDelayDistanceChanged();
    Q_EMIT delayDistanceChanged();
    Q_EMIT finishStabilizedCurveChanged();
    Q_EMIT stabilizeSensorsChanged();

    KisTool::updateSettingsViews();
}

QWidget * KisToolBrush::createOptionWidget()
{
    QWidget *optionsWidget = KisToolFreehand::createOptionWidget();
    optionsWidget->setObjectName(toolId() + "option widget");

    // See https://bugs.kde.org/show_bug.cgi?id=316896
    QWidget *specialSpacer = new QWidget(optionsWidget);
    specialSpacer->setObjectName("SpecialSpacer");
    specialSpacer->setFixedSize(0, 0);
    optionsWidget->layout()->addWidget(specialSpacer);

    // Line smoothing configuration
    m_cmbSmoothingType = new QComboBox(optionsWidget);
    m_cmbSmoothingType->addItems(QStringList()
                                 << i18nc("@item:inlistbox Brush Smoothing", "None")
                                 << i18nc("@item:inlistbox Brush Smoothing", "Basic")
                                 << i18nc("@item:inlistbox Brush Smoothing", "Weighted")
                                 << i18nc("@item:inlistbox Brush Smoothing", "Stabilizer")
                                 << i18nc("@item:inlistbox Brush Smoothing", "Pixel"));
    connect(m_cmbSmoothingType, SIGNAL(currentIndexChanged(int)), this, SLOT(slotSetSmoothingType(int)));
    addOptionWidgetOption(m_cmbSmoothingType, new QLabel(i18n("Brush Smoothing:"), optionsWidget));

    // Smoothness Distance
    m_sliderSmoothnessDistanceMin = new KisDoubleSliderSpinBox(optionsWidget);
    m_sliderSmoothnessDistanceMin->setEnabled(true);
    m_lblSmoothnessDistanceMin = new QLabel(optionsWidget);

    m_sliderSmoothnessDistanceMax = new KisDoubleSliderSpinBox(optionsWidget);
    m_sliderSmoothnessDistanceMax->setEnabled(true);
    m_lblSmoothnessDistanceMax = new QLabel(optionsWidget);

    updateSmoothnessDistanceLabel();
    // make sure that initialization of the value happens **after** we
    // have configured the slider's range in updateSmoothnessDistanceLabel()
    m_sliderSmoothnessDistanceMin->setValue(smoothingOptions()->smoothnessDistanceMin());
    m_sliderSmoothnessDistanceMax->setValue(smoothingOptions()->smoothnessDistanceMax());

    // Create KoAspectButton
    m_distanceAspectButton = new KoAspectButton(optionsWidget);
    m_distanceAspectButton->setKeepAspectRatio(smoothingOptions()->smoothnessDistanceKeepAspectRatio());
    m_distanceAspectButton->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    m_distanceAspectButton->setMinimumSize(QSize(24, 24));

    // Add distanceLabels
    QWidget* distanceLabelWidget = new QWidget(optionsWidget);
    QVBoxLayout* distanceLabelLayout = new QVBoxLayout(distanceLabelWidget);
    distanceLabelLayout->setContentsMargins(0,0,0,0);
    distanceLabelLayout->setSpacing(5);
    distanceLabelLayout->addWidget(m_lblSmoothnessDistanceMin);
    distanceLabelLayout->addWidget(m_lblSmoothnessDistanceMax);

    // Add distanceSliders
    QWidget* distanceSliderWidget = new QWidget(optionsWidget);
    QGridLayout* distanceSliderLayout = new QGridLayout(distanceSliderWidget);
    distanceSliderLayout->setContentsMargins(0,0,0,0);
    distanceSliderLayout->setHorizontalSpacing(0);
    distanceSliderLayout->setVerticalSpacing(5);
    distanceSliderLayout->addWidget(m_sliderSmoothnessDistanceMin, 0, 0, 1, 1);
    distanceSliderLayout->addWidget(m_sliderSmoothnessDistanceMax, 1, 0, 1, 1);
    distanceSliderLayout->addWidget(m_distanceAspectButton, 0, 1, 2, 1);

    addOptionWidgetOption(distanceSliderWidget, distanceLabelWidget);

    KisAspectRatioLocker *distanceAspectLocker = new KisAspectRatioLocker(this);
    distanceAspectLocker->connectSpinBoxes(m_sliderSmoothnessDistanceMin, m_sliderSmoothnessDistanceMax, m_distanceAspectButton);

    connect(distanceAspectLocker, &KisAspectRatioLocker::aspectButtonToggled,
        this, &KisToolBrush::slotSetSmoothnessDistanceKeepAspectRatio);

    connect(distanceAspectLocker, &KisAspectRatioLocker::sliderValueChanged, this, [this]() {
        slotSetSmoothnessDistanceMin(m_sliderSmoothnessDistanceMin->value());
        slotSetSmoothnessDistanceMax(m_sliderSmoothnessDistanceMax->value());
    });

    // Finish stabilizer curve
    m_chkFinishStabilizedCurve = new QCheckBox(optionsWidget);
    connect(m_chkFinishStabilizedCurve, SIGNAL(toggled(bool)), this, SLOT(setFinishStabilizedCurve(bool)));
    m_chkFinishStabilizedCurve->setChecked(smoothingOptions()->finishStabilizedCurve());
    m_chkFinishStabilizedCurve->setMinimumHeight(m_cmbSmoothingType->sizeHint().height()-3);

    // Delay Distance for Stabilizer
    QWidget* delayWidget = new QWidget(optionsWidget);
    QHBoxLayout* delayLayout = new QHBoxLayout(delayWidget);
    delayLayout->setContentsMargins(0,0,0,0);
    delayLayout->setSpacing(1);
    QLabel* delayLabel = new QLabel(i18n("Delay:"), optionsWidget);
    delayLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    delayLayout->addWidget(delayLabel);
    m_chkDelayDistance = new QCheckBox(optionsWidget);
    m_chkDelayDistance->setLayoutDirection(Qt::RightToLeft);
    delayWidget->setToolTip(i18n("Delay the brush stroke to make the line smoother"));
    connect(m_chkDelayDistance, SIGNAL(toggled(bool)), this, SLOT(setUseDelayDistance(bool)));
    delayLayout->addWidget(m_chkDelayDistance);
    m_sliderDelayDistance = new KisDoubleSliderSpinBox(optionsWidget);
    m_sliderDelayDistance->setToolTip(i18n("Radius where the brush is blocked"));
    m_sliderDelayDistance->setRange(0, 500);
    m_sliderDelayDistance->setExponentRatio(3.0); // help pick smaller values
    m_sliderDelayDistance->setSuffix(i18n(" px"));
    connect(m_sliderDelayDistance, SIGNAL(valueChanged(qreal)), SLOT(setDelayDistance(qreal)));

    addOptionWidgetOption(m_sliderDelayDistance, delayWidget);
    addOptionWidgetOption(m_chkFinishStabilizedCurve, new QLabel(i18n("Finish line:"), optionsWidget));

    m_sliderDelayDistance->setValue(smoothingOptions()->delayDistance());
    m_chkDelayDistance->setChecked(smoothingOptions()->useDelayDistance());
    // if the state is not flipped, then the previous line doesn't generate any signals
    setUseDelayDistance(m_chkDelayDistance->isChecked());

    // Stabilize sensors
    m_chkStabilizeSensors = new QCheckBox(optionsWidget);
    connect(m_chkStabilizeSensors, SIGNAL(toggled(bool)), this, SLOT(setStabilizeSensors(bool)));
    m_chkStabilizeSensors->setChecked(smoothingOptions()->stabilizeSensors());
    m_chkStabilizeSensors->setMinimumHeight(m_cmbSmoothingType->sizeHint().height()-3);
    addOptionWidgetOption(m_chkStabilizeSensors, new QLabel(i18n("Stabilize Sensors:"), optionsWidget));

    m_sliderTailAggressiveness = new KisDoubleSliderSpinBox(optionsWidget);
    m_sliderTailAggressiveness->setRange(0.0, 1.0, 2);
    m_sliderTailAggressiveness->setSingleStep(0.01);
    m_sliderTailAggressiveness->setEnabled(true);
    connect(m_sliderTailAggressiveness, SIGNAL(valueChanged(qreal)), SLOT(slotSetTailAggressiveness(qreal)));
    m_sliderTailAggressiveness->setValue(smoothingOptions()->tailAggressiveness());
    addOptionWidgetOption(m_sliderTailAggressiveness, new QLabel(i18n("Stroke Ending:"), optionsWidget));

    m_chkSmoothPressure = new QCheckBox(optionsWidget);
    m_chkSmoothPressure->setMinimumHeight(m_cmbSmoothingType->sizeHint().height()-3);
    m_chkSmoothPressure->setChecked(smoothingOptions()->smoothPressure());
    connect(m_chkSmoothPressure, SIGNAL(toggled(bool)), this, SLOT(setSmoothPressure(bool)));
    addOptionWidgetOption(m_chkSmoothPressure, new QLabel(QString("%1:").arg(i18n("Smooth Pressure")), optionsWidget));

    m_chkUseScalableDistance = new QCheckBox(optionsWidget);
    m_chkUseScalableDistance->setChecked(smoothingOptions()->useScalableDistance());
    m_chkUseScalableDistance->setMinimumHeight(m_cmbSmoothingType->sizeHint().height()-3);
    m_chkUseScalableDistance->setToolTip(i18nc("@info:tooltip",
                                               "Scalable distance takes zoom level "
                                               "into account and makes the distance "
                                               "be visually constant whatever zoom "
                                               "level is chosen"));
    connect(m_chkUseScalableDistance, SIGNAL(toggled(bool)), this, SLOT(setUseScalableDistance(bool)));
    addOptionWidgetOption(m_chkUseScalableDistance, new QLabel(QString("%1:").arg(i18n("Scalable Distance")), optionsWidget));

    // add a line spacer so we know that the next set of options are for different settings
    QFrame* line = new QFrame(optionsWidget);
    line->setObjectName(QString::fromUtf8("line"));
    line->setFrameStyle(QFrame::HLine | QFrame::Sunken);
    addOptionWidgetOption(line);

    // Drawing assistant configuration
    QWidget* assistantWidget = new QWidget(optionsWidget);
    QGridLayout* assistantLayout = new QGridLayout(assistantWidget);
    assistantLayout->setContentsMargins(10,0,0,0);
    assistantLayout->setSpacing(5);

    m_chkAssistant = new QCheckBox(optionsWidget);
    m_chkAssistant->setText(i18n("Snap to Assistants"));

    assistantWidget->setToolTip(i18n("You need to add Assistants before this tool will work."));
    connect(m_chkAssistant, SIGNAL(toggled(bool)), this, SLOT(setAssistant(bool)));
    addOptionWidgetOption(assistantWidget, m_chkAssistant);

    m_sliderMagnetism = new KisSliderSpinBox(optionsWidget);
    m_sliderMagnetism->setToolTip(i18n("Assistant Magnetism"));
    m_sliderMagnetism->setRange(0, MAXIMUM_MAGNETISM);

    m_sliderMagnetism->setValue(m_magnetism * MAXIMUM_MAGNETISM);
    connect(m_sliderMagnetism, SIGNAL(valueChanged(int)), SLOT(slotSetMagnetism(int)));

    QLabel* magnetismLabel = new QLabel(i18n("Magnetism:"), optionsWidget);
    addOptionWidgetOption(m_sliderMagnetism, magnetismLabel);

    QLabel* snapSingleLabel = new QLabel(i18n("Snap to Single Line"), optionsWidget);

    m_chkOnlyOneAssistant = new QCheckBox(optionsWidget);
    m_chkOnlyOneAssistant->setToolTip(i18nc("@info:tooltip","Make it only snap to a single assistant line, prevents snapping mess while using the infinite assistants."));
    m_chkOnlyOneAssistant->setCheckState(Qt::Checked); // turn on by default.
    connect(m_chkOnlyOneAssistant, SIGNAL(toggled(bool)), this, SLOT(setOnlyOneAssistantSnap(bool)));
    addOptionWidgetOption(m_chkOnlyOneAssistant, snapSingleLabel);

    QLabel* snapEraserLabel = new QLabel(i18n("Snap Eraser"), optionsWidget);

    m_chkSnapEraser = new QCheckBox(optionsWidget);
    m_chkSnapEraser->setToolTip(i18nc("@info:tooltip","Enable snapping when using erasers"));
    m_chkSnapEraser->setCheckState(Qt::Unchecked); // turn off by default.
    connect(m_chkSnapEraser, SIGNAL(toggled(bool)), this, SLOT(setSnapEraser(bool)));
    addOptionWidgetOption(m_chkSnapEraser, snapEraserLabel);

    // set the assistant snapping options to hidden by default and toggle their visibility based off snapping checkbox
    m_sliderMagnetism->setVisible(false);
    m_chkOnlyOneAssistant->setVisible(false);
    m_chkSnapEraser->setVisible(false);
    magnetismLabel->setVisible(false);
    snapSingleLabel->setVisible(false);
    snapEraserLabel->setVisible(false);

    connect(m_chkAssistant, SIGNAL(toggled(bool)), m_sliderMagnetism, SLOT(setVisible(bool)));
    connect(m_chkAssistant, SIGNAL(toggled(bool)), m_chkOnlyOneAssistant, SLOT(setVisible(bool)));
    connect(m_chkAssistant, SIGNAL(toggled(bool)), m_chkSnapEraser, SLOT(setVisible(bool)));
    connect(m_chkAssistant, SIGNAL(toggled(bool)), magnetismLabel, SLOT(setVisible(bool)));
    connect(m_chkAssistant, SIGNAL(toggled(bool)), snapSingleLabel, SLOT(setVisible(bool)));
    connect(m_chkAssistant, SIGNAL(toggled(bool)), snapEraserLabel, SLOT(setVisible(bool)));

    KisConfig cfg(true);

    slotSetSmoothingType(cfg.lineSmoothingType());

    return optionsWidget;
}

QList<QAction *> KisToolBrushFactory::createActionsImpl()
{
    KisActionRegistry *actionRegistry = KisActionRegistry::instance();

    QList<QAction *> actions = KisToolPaintFactoryBase::createActionsImpl();

    actions << actionRegistry->makeQAction("set_no_brush_smoothing", this);
    actions << actionRegistry->makeQAction("set_simple_brush_smoothing", this);
    actions << actionRegistry->makeQAction("set_weighted_brush_smoothing", this);
    actions << actionRegistry->makeQAction("set_stabilizer_brush_smoothing", this);
    actions << actionRegistry->makeQAction("set_pixel_perfect_smoothing", this);
    actions << actionRegistry->makeQAction("toggle_assistant", this);

    return actions;

}


KisToolEraser::KisToolEraser(KoCanvasBase *canvas)
    : KisToolBrush(canvas)
{
    setObjectName("tool_eraser");
}

void KisToolEraser::activate(const QSet<KoShape*> &shapes)
{
    KisToolBrush::activate(shapes);
    KoCanvasResourceProvider *resources = canvas()->resourceManager();
    m_previousEraserMode = resources->resource(KoCanvasResource::EraserMode).toBool();
    // Erase to History paints the history snapshot back instead of erasing
    resources->setResource(KoCanvasResource::EraserMode, !eraseToHistory());
}

KisToolEraser::Mode KisToolEraser::eraserMode()
{
    KisConfig cfg(true);
    const int m = cfg.readEntry("ImageStudioEraserMode", int(BrushMode));
    return (m == PencilMode || m == BlockMode) ? Mode(m) : BrushMode;
}

bool KisToolEraser::eraseToHistory()
{
    KisConfig cfg(true);
    return cfg.readEntry("ImageStudioEraseToHistory", false);
}

void KisToolEraser::beginPrimaryAction(KoPointerEvent *event)
{
    // Block mode erases a square of fixed size on screen, whatever the zoom
    if (eraserMode() == BlockMode && !eraseToHistory()) {
        KisCanvas2 *kisCanvas = dynamic_cast<KisCanvas2*>(canvas());
        if (kisCanvas && kisCanvas->viewManager()) {
            const qreal zoom = qMax(0.0001, kisCanvas->coordinatesConverter()->effectiveZoom());
            kisCanvas->viewManager()->canvasResourceProvider()->setSize(16.0 / zoom);
        }
    }
    KisToolBrush::beginPrimaryAction(event);
}


KisToolPencilPaint::KisToolPencilPaint(KoCanvasBase *canvas)
    : KisToolBrush(canvas)
{
    setObjectName("tool_pencil_paint");
}

bool KisToolPencilPaint::autoErase()
{
    KisConfig cfg(true);
    return cfg.readEntry("ImageStudioPencilAutoErase", false);
}

void KisToolPencilPaint::beginPrimaryAction(KoPointerEvent *event)
{
    m_swappedColors = false;
    KisNodeSP node = currentNode();
    if (autoErase() && node && node->paintDevice()) {
        // a stroke that starts on the foreground color paints the background color
        KoCanvasResourceProvider *resources = canvas()->resourceManager();
        const KoColor fg = resources->foregroundColor();
        const KoColor bg = resources->backgroundColor();
        const QPoint pos = convertToImagePixelCoordFloored(event);
        KoColor pixel(node->paintDevice()->colorSpace());
        node->paintDevice()->pixel(pos.x(), pos.y(), &pixel);
        KoColor fgHere = fg.convertedTo(pixel.colorSpace());
        fgHere.setOpacity(pixel.opacityU8());
        if (pixel.opacityU8() != OPACITY_TRANSPARENT_U8 && fgHere == pixel) {
            resources->setForegroundColor(bg);
            resources->setBackgroundColor(fg);
            m_swappedColors = true;
        }
    }
    KisToolBrush::beginPrimaryAction(event);
}

void KisToolPencilPaint::endPrimaryAction(KoPointerEvent *event)
{
    KisToolBrush::endPrimaryAction(event);
    if (m_swappedColors) {
        KoCanvasResourceProvider *resources = canvas()->resourceManager();
        const KoColor fg = resources->foregroundColor();
        resources->setForegroundColor(resources->backgroundColor());
        resources->setBackgroundColor(fg);
        m_swappedColors = false;
    }
}


KisToolHistoryBrush::KisToolHistoryBrush(KoCanvasBase *canvas)
    : KisToolBrush(canvas)
{
    setObjectName("tool_history_brush");
}


KisToolMixerBrush::KisToolMixerBrush(KoCanvasBase *canvas)
    : KisToolBrush(canvas)
{
    setObjectName("tool_mixer_brush");
}


KisToolColorReplacement::KisToolColorReplacement(KoCanvasBase *canvas)
    : KisToolBrush(canvas)
{
    setObjectName("tool_color_replacement");
}

void KisToolEraser::deactivate()
{
    canvas()->resourceManager()->setResource(KoCanvasResource::EraserMode, m_previousEraserMode);
    KisToolBrush::deactivate();
}


KisToolCloneStamp::KisToolCloneStamp(KoCanvasBase *canvas)
    : KisToolBrush(canvas)
{
    setObjectName("tool_clone_stamp");
}

bool KisToolCloneStamp::isSourceAction(AlternateAction action)
{
    return action == SampleFgNode || action == SampleBgNode
        || action == SampleFgImage || action == SampleBgImage;
}

void KisToolCloneStamp::beginPrimaryAction(KoPointerEvent *event)
{
    KisPaintOpPresetSP preset = currentPaintOpPreset();
    if (preset && preset->settings() && preset->settings()->needsSourcePoint()) {
        KisCanvas2 *kiscanvas = dynamic_cast<KisCanvas2*>(canvas());
        if (kiscanvas && kiscanvas->viewManager()) {
            kiscanvas->viewManager()->showFloatingMessage(
                i18n("Alt-click to define a source point to clone from"), QIcon());
        }
        event->ignore();
        return;
    }
    KisToolBrush::beginPrimaryAction(event);
}

void KisToolCloneStamp::activateAlternateAction(AlternateAction action)
{
    // Alt sets the clone source here, so show a crosshair, not the
    // color sampler.
    if (isSourceAction(action)) {
        useCursor(KisCursor::crossCursor());
        return;
    }
    KisToolBrush::activateAlternateAction(action);
}

void KisToolCloneStamp::deactivateAlternateAction(AlternateAction action)
{
    if (isSourceAction(action)) {
        resetCursorStyle();
        return;
    }
    KisToolBrush::deactivateAlternateAction(action);
}


KisToolPatternStamp::KisToolPatternStamp(KoCanvasBase *canvas)
    : KisToolBrush(canvas)
{
    setObjectName("tool_pattern_stamp");
}
