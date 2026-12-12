/*
 *  SPDX-FileCopyrightText: 2003-2004 Boudewijn Rempt <boud@valdyas.org>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef KIS_TOOL_BRUSH_H_
#define KIS_TOOL_BRUSH_H_

#include "kis_tool_freehand.h"

#include <KisSignalMapper.h>

#include "KisToolPaintFactoryBase.h"

#include "KoAspectButton.h"

#include <flake/kis_node_shape.h>
#include <kis_icon.h>
#include <QKeySequence>

#include <kconfig.h>
#include <kconfiggroup.h>
#include <KoIcon.h>

class QCheckBox;
class QComboBox;
class QLabel;

class KisKActionCollection;
class KisToolLineHelper;

class KoCanvasBase;
class KisSliderSpinBox;
class KisDoubleSliderSpinBox;

class KisToolBrush : public KisToolFreehand
{
    Q_OBJECT
    Q_PROPERTY(int smoothnessQualityMin READ smoothnessQualityMin WRITE slotSetSmoothnessDistanceMin NOTIFY smoothnessQualityChanged)
    Q_PROPERTY(int smoothnessQualityMax READ smoothnessQualityMax WRITE slotSetSmoothnessDistanceMax NOTIFY smoothnessQualityChanged)
    Q_PROPERTY(qreal smoothnessFactor READ smoothnessFactor WRITE slotSetTailAggressiveness NOTIFY smoothnessFactorChanged)
    Q_PROPERTY(bool smoothPressure READ smoothPressure WRITE setSmoothPressure NOTIFY smoothPressureChanged)
    Q_PROPERTY(int smoothingType READ smoothingType WRITE slotSetSmoothingType NOTIFY smoothingTypeChanged)
    Q_PROPERTY(bool useScalableDistance READ useScalableDistance WRITE setUseScalableDistance NOTIFY useScalableDistanceChanged)

    Q_PROPERTY(bool useDelayDistance READ useDelayDistance WRITE setUseDelayDistance NOTIFY useDelayDistanceChanged)
    Q_PROPERTY(qreal delayDistance READ delayDistance WRITE setDelayDistance NOTIFY delayDistanceChanged)

    Q_PROPERTY(bool finishStabilizedCurve READ finishStabilizedCurve WRITE setFinishStabilizedCurve NOTIFY finishStabilizedCurveChanged)
    Q_PROPERTY(bool stabilizeSensors READ stabilizeSensors WRITE setStabilizeSensors NOTIFY stabilizeSensorsChanged)


public:
    KisToolBrush(KoCanvasBase * canvas);
    ~KisToolBrush() override;

    QWidget * createOptionWidget() override;

    int smoothnessQualityMin() const;
    int smoothnessQualityMax() const;
    qreal smoothnessFactor() const;
    bool smoothPressure() const;
    int smoothingType() const;
    bool useScalableDistance() const;

    bool useDelayDistance() const;
    qreal delayDistance() const;

    bool finishStabilizedCurve() const;
    bool stabilizeSensors() const;

protected:
    KConfigGroup m_configGroup; // only used in the multihand tool for now

protected Q_SLOTS:
    void resetCursorStyle() override;

protected:
    /**
     * ImageStudio: Shift-click joins the end of the last stroke to the click
     * with a straight line; Shift held at the start of a stroke (with nothing
     * to join) keeps the stroke horizontal or vertical, as in the classic
     * editor.
     */
    void beginPrimaryAction(KoPointerEvent *event) override;
    void continuePrimaryAction(KoPointerEvent *event) override;
    void endPrimaryAction(KoPointerEvent *event) override;

public Q_SLOTS:
    void activate(const QSet<KoShape*> &shapes) override;
    void deactivate() override;
    void slotSetSmoothnessDistanceMin(qreal distance);
    void slotSetSmoothnessDistanceMax(qreal distance);
    void slotSetSmoothnessDistanceKeepAspectRatio(bool value);
    void slotSetMagnetism(int magnetism);
    void slotSetSmoothingType(int index);
    void slotSetTailAggressiveness(qreal argh_rhhrr);
    void setSmoothPressure(bool value);
    void setUseScalableDistance(bool value);

    void setUseDelayDistance(bool value);
    void setDelayDistance(qreal value);

    void setStabilizeSensors(bool value);

    void setFinishStabilizedCurve(bool value);

    void updateSettingsViews() override;

Q_SIGNALS:
    void smoothnessQualityChanged();
    void smoothnessFactorChanged();
    void smoothPressureChanged();
    void smoothingTypeChanged();
    void useScalableDistanceChanged();

    void useDelayDistanceChanged();
    void delayDistanceChanged();
    void finishStabilizedCurveChanged();
    void stabilizeSensorsChanged();

private:
    void addSmoothingAction(int enumId, const QString &id);
    void updateSmoothnessDistanceLabel();
private:
    QComboBox *m_cmbSmoothingType {0};

    QCheckBox *m_chkAssistant {0};
    KisSliderSpinBox *m_sliderMagnetism {0};
    QCheckBox *m_chkOnlyOneAssistant {0};
    QCheckBox *m_chkSnapEraser {0};
    KisDoubleSliderSpinBox *m_sliderSmoothnessDistanceMin {0};
    KisDoubleSliderSpinBox *m_sliderSmoothnessDistanceMax {0};
    KoAspectButton *m_distanceAspectButton {0};
    QLabel *m_lblSmoothnessDistanceMin {0};
    QLabel *m_lblSmoothnessDistanceMax {0};
    KisDoubleSliderSpinBox *m_sliderTailAggressiveness {0};
    QCheckBox *m_chkSmoothPressure {0};
    QCheckBox *m_chkUseScalableDistance {0};

    QCheckBox *m_chkStabilizeSensors {0};
    QCheckBox *m_chkDelayDistance {0};
    KisDoubleSliderSpinBox *m_sliderDelayDistance {0};

    QCheckBox *m_chkFinishStabilizedCurve {0};
    KisSignalMapper m_signalMapper;

    QPointF axisLocked(const QPointF &documentPoint);

    QScopedPointer<KisToolLineHelper> m_lineHelper;
    bool m_hasLastStrokeEnd {false};
    QPointF m_lastStrokeEnd; // image pixels
    KisNodeWSP m_lastStrokeNode;
    bool m_lineClick {false};
    bool m_axisLock {false};
    int m_axis {-1}; // -1 not decided yet, 0 horizontal, 1 vertical
    QPointF m_axisOrigin; // document coordinates
    QPointF m_lastPaintedPoint; // document coordinates
};


class KisToolBrushFactory : public KisToolPaintFactoryBase
{

public:
    KisToolBrushFactory()
            : KisToolPaintFactoryBase("KritaShape/KisToolBrush") {

        setToolTip(i18n("Freehand Brush Tool"));

        // Temporarily
        setSection(ToolBoxSection::Shape);
        setIconName(koIconNameCStr("krita_tool_freehand"));
        setShortcut(QKeySequence(Qt::Key_B));
        setPriority(0);
        setActivationShapeId(KRITA_TOOL_ACTIVATION_ID);
    }

    KisToolBrushFactory(const QString &id)
        : KisToolPaintFactoryBase(id)
    {
    }

    ~KisToolBrushFactory() override {}

    bool hasBrushTipRotation() const override { return true; }

    KoToolBase * createTool(KoCanvasBase *canvas) override {
        return new KisToolBrush(canvas);
    }

    QList<QAction *> createActionsImpl() override;
    void showFloatingMessage();

};

/**
 * ImageStudio: the classic editor's Eraser tool (E). It paints with the
 * current brush with eraser mode on, and puts eraser mode back as it was
 * when another tool is picked.
 */
class KisToolEraser : public KisToolBrush
{
    Q_OBJECT
public:
    KisToolEraser(KoCanvasBase *canvas);

    void activate(const QSet<KoShape*> &shapes) override;
    void deactivate() override;

    /// the options bar's eraser Mode (Brush, Pencil, Block) and Erase to History
    enum Mode { BrushMode = 0, PencilMode, BlockMode };
    static Mode eraserMode();
    static bool eraseToHistory();

protected:
    void beginPrimaryAction(KoPointerEvent *event) override;

private:
    bool m_previousEraserMode {false};
};

class KisToolEraserFactory : public KisToolPaintFactoryBase
{
public:
    KisToolEraserFactory()
        : KisToolPaintFactoryBase("ImageStudioEraserTool")
    {
        setToolTip(i18n("Eraser Tool"));
        setSection(ToolBoxSection::Shape);
        setIconName(koIconNameCStr("tool_eraser"));
        setPriority(1);
        setActivationShapeId(KRITA_TOOL_ACTIVATION_ID);
    }

    bool hasBrushTipRotation() const override { return true; }

    KoToolBase *createTool(KoCanvasBase *canvas) override {
        return new KisToolEraser(canvas);
    }
};


/**
 * ImageStudio: the classic editor's Clone Stamp tool (S). The options bar
 * puts the clone brush engine on while it is active. Alt-click sets the
 * source point; painting before that asks for one instead of painting.
 */
class KisToolCloneStamp : public KisToolBrush
{
    Q_OBJECT
public:
    KisToolCloneStamp(KoCanvasBase *canvas);

protected:
    void beginPrimaryAction(KoPointerEvent *event) override;
    void activateAlternateAction(AlternateAction action) override;
    void deactivateAlternateAction(AlternateAction action) override;

private:
    static bool isSourceAction(AlternateAction action);
};

class KisToolCloneStampFactory : public KisToolPaintFactoryBase
{
public:
    KisToolCloneStampFactory()
        : KisToolPaintFactoryBase("ImageStudioCloneStampTool")
    {
        setToolTip(i18n("Clone Stamp Tool"));
        setSection(ToolBoxSection::Shape);
        setIconName(koIconNameCStr("tool_clone_stamp"));
        setPriority(2);
        setActivationShapeId(KRITA_TOOL_ACTIVATION_ID);
    }

    bool hasBrushTipRotation() const override { return true; }

    KoToolBase *createTool(KoCanvasBase *canvas) override {
        return new KisToolCloneStamp(canvas);
    }
};

/**
 * ImageStudio: the Pattern Stamp tool (S). It paints the current pattern
 * with the current brush tip; the options bar sets up the brush for it.
 */
class KisToolPatternStamp : public KisToolBrush
{
    Q_OBJECT
public:
    KisToolPatternStamp(KoCanvasBase *canvas);
};

class KisToolPatternStampFactory : public KisToolPaintFactoryBase
{
public:
    KisToolPatternStampFactory()
        : KisToolPaintFactoryBase("ImageStudioPatternStampTool")
    {
        setToolTip(i18n("Pattern Stamp Tool"));
        setSection(ToolBoxSection::Shape);
        setIconName(koIconNameCStr("tool_pattern_stamp"));
        setPriority(3);
        setActivationShapeId(KRITA_TOOL_ACTIVATION_ID);
    }

    bool hasBrushTipRotation() const override { return true; }

    KoToolBase *createTool(KoCanvasBase *canvas) override {
        return new KisToolPatternStamp(canvas);
    }
};



/**
 * ImageStudio: the retouching tools of the classic editor: Dodge, Burn and
 * Sponge (O), Blur, Sharpen and Smudge. Each paints with its own preset,
 * which the options bar sets up: the filter brush engine with the dodge,
 * burn, saturation, blur or unsharp filter, or the color smudge engine.
 */
class KisToolRetouch : public KisToolBrush
{
public:
    KisToolRetouch(KoCanvasBase *canvas, const QString &objectName)
        : KisToolBrush(canvas)
    {
        setObjectName(objectName);
    }
};

class KisToolRetouchFactory : public KisToolPaintFactoryBase
{
public:
    KisToolRetouchFactory(const QString &id, const QString &toolTip, const char *iconName, int priority)
        : KisToolPaintFactoryBase(id)
        , m_objectName(QString::fromLatin1(iconName))
    {
        setToolTip(toolTip);
        setSection(ToolBoxSection::Shape);
        setIconName(iconName);
        setPriority(priority);
        setActivationShapeId(KRITA_TOOL_ACTIVATION_ID);
    }

    bool hasBrushTipRotation() const override { return true; }

    KoToolBase *createTool(KoCanvasBase *canvas) override {
        return new KisToolRetouch(canvas, m_objectName);
    }

private:
    QString m_objectName;
};

/**
 * ImageStudio: the classic editor's Pencil tool (B group). Paints hard,
 * aliased strokes with its own brush (per-tool brush memory). With Auto
 * Erase on, a stroke that starts on the foreground color paints with the
 * background color instead.
 */
class KisToolPencilPaint : public KisToolBrush
{
    Q_OBJECT
public:
    KisToolPencilPaint(KoCanvasBase *canvas);
    static bool autoErase();

protected:
    void beginPrimaryAction(KoPointerEvent *event) override;
    void endPrimaryAction(KoPointerEvent *event) override;

private:
    bool m_swappedColors {false};
};

class KisToolPencilPaintFactory : public KisToolPaintFactoryBase
{
public:
    KisToolPencilPaintFactory()
        : KisToolPaintFactoryBase("ImageStudioPencilTool")
    {
        setToolTip(i18n("Pencil Tool"));
        setSection(ToolBoxSection::Shape);
        setIconName(koIconNameCStr("tool_pencil"));
        setPriority(1);
        setActivationShapeId(KRITA_TOOL_ACTIVATION_ID);
    }
    bool hasBrushTipRotation() const override { return true; }

    KoToolBase *createTool(KoCanvasBase *canvas) override { return new KisToolPencilPaint(canvas); }
};

/**
 * ImageStudio: the classic editor's History Brush (Y). Paints the layer's
 * pixels back from the history snapshot (the state at open, or the state
 * set with Set History Source). The options bar puts the clone engine with
 * the history source on while it is active.
 */
class KisToolHistoryBrush : public KisToolBrush
{
    Q_OBJECT
public:
    KisToolHistoryBrush(KoCanvasBase *canvas);
};

class KisToolHistoryBrushFactory : public KisToolPaintFactoryBase
{
public:
    KisToolHistoryBrushFactory()
        : KisToolPaintFactoryBase("ImageStudioHistoryBrushTool")
    {
        setToolTip(i18n("History Brush Tool"));
        setSection(ToolBoxSection::Shape);
        setIconName(koIconNameCStr("tool_history_brush"));
        setPriority(1);
        setActivationShapeId(KRITA_TOOL_ACTIVATION_ID);
    }
    bool hasBrushTipRotation() const override { return true; }

    KoToolBase *createTool(KoCanvasBase *canvas) override { return new KisToolHistoryBrush(canvas); }
};

/**
 * ImageStudio: the classic editor's Mixer Brush (B group). Paints with the
 * color smudge engine, which mixes the brush color with the canvas; it keeps
 * its own brush (per-tool brush memory) and starts with a wet paint brush.
 */
class KisToolMixerBrush : public KisToolBrush
{
    Q_OBJECT
public:
    KisToolMixerBrush(KoCanvasBase *canvas);
};

class KisToolMixerBrushFactory : public KisToolPaintFactoryBase
{
public:
    KisToolMixerBrushFactory()
        : KisToolPaintFactoryBase("ImageStudioMixerBrushTool")
    {
        setToolTip(i18n("Mixer Brush Tool"));
        setSection(ToolBoxSection::Shape);
        setIconName(koIconNameCStr("tool_mixer_brush"));
        setPriority(1);
        setActivationShapeId(KRITA_TOOL_ACTIVATION_ID);
    }
    bool hasBrushTipRotation() const override { return true; }

    KoToolBase *createTool(KoCanvasBase *canvas) override { return new KisToolMixerBrush(canvas); }
};

/**
 * ImageStudio: the classic editor's Color Replacement tool (B group).
 * Paints in the Color mode by default (Hue, Saturation and Luminosity in
 * the options bar), so the brush recolors what is there and keeps its
 * light and shade.
 */
class KisToolColorReplacement : public KisToolBrush
{
    Q_OBJECT
public:
    KisToolColorReplacement(KoCanvasBase *canvas);
};

class KisToolColorReplacementFactory : public KisToolPaintFactoryBase
{
public:
    KisToolColorReplacementFactory()
        : KisToolPaintFactoryBase("ImageStudioColorReplacementTool")
    {
        setToolTip(i18n("Color Replacement Tool"));
        setSection(ToolBoxSection::Shape);
        setIconName(koIconNameCStr("tool_color_replacement"));
        setPriority(1);
        setActivationShapeId(KRITA_TOOL_ACTIVATION_ID);
    }
    bool hasBrushTipRotation() const override { return true; }

    KoToolBase *createTool(KoCanvasBase *canvas) override { return new KisToolColorReplacement(canvas); }
};

#endif // KIS_TOOL_BRUSH_H_
