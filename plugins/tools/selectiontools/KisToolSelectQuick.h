/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_TOOL_SELECT_QUICK_H
#define KIS_TOOL_SELECT_QUICK_H

#include <QFutureWatcher>
#include <QPainterPath>
#include <QScopedPointer>
#include <QSharedPointer>

#include <KisSelectionToolFactoryBase.h>
#include <kconfiggroup.h>
#include <kis_icon.h>
#include <kis_tool_select_base.h>

#include <selectandmask/KisSmartSelect.h>

/**
 * ImageStudio: the Quick Selection tool (W), as in the classic editor.
 * Paint with a round brush and the selection grows out from the brushed
 * pixels to the nearest edges; Alt (or Subtract) takes it away the same
 * way. After the first stroke in New mode the mode switches to Add.
 *
 * The cut runs on a worker thread while dragging (a quick, smaller pass
 * whose outline is drawn over the canvas) and once more at full quality
 * when the button is released, which commits one undo step.
 */
class KisToolSelectQuick : public KisToolSelect
{
    Q_OBJECT
    // read and written by name by the options bar (KisPaintopBox)
    Q_PROPERTY(qreal quickBrushSize READ brushSize WRITE setBrushSize)
    Q_PROPERTY(int quickHardness READ hardness WRITE setHardness)
    Q_PROPERTY(int quickSpacing READ spacing WRITE setSpacing)
    Q_PROPERTY(int quickSizeControl READ sizeControl WRITE setSizeControl)
    Q_PROPERTY(bool autoEnhance READ autoEnhance WRITE setAutoEnhance)

public:
    KisToolSelectQuick(KoCanvasBase *canvas);
    ~KisToolSelectQuick() override;

    void paint(QPainter &painter, const KoViewConverter &converter) override;

    void beginPrimaryAction(KoPointerEvent *event) override;
    void continuePrimaryAction(KoPointerEvent *event) override;
    void endPrimaryAction(KoPointerEvent *event) override;
    void mouseMoveEvent(KoPointerEvent *event) override;

    bool primaryActionSupportsHiResEvents() const override { return true; }
    void resetCursorStyle() override;

    qreal brushSize() const { return m_brushSize; }
    int hardness() const { return m_hardness; }
    int spacing() const { return m_spacing; }
    int sizeControl() const { return m_sizeControl; }
    bool autoEnhance() const { return m_autoEnhance; }

public Q_SLOTS:
    void activate(const QSet<KoShape*> &shapes) override;
    void deactivate() override;

    void setBrushSize(qreal px);
    void setHardness(int percent);
    void setSpacing(int percent);
    void setSizeControl(int control);
    void setAutoEnhance(bool on);

    void increaseBrushSize();
    void decreaseBrushSize();

Q_SIGNALS:
    /// the size changed from the keyboard ([ and ]), for the options bar
    void brushSizeChangedByKey(qreal px);

protected:
    bool isPixelOnly() const override { return true; }
    bool wantsAutoScroll() const override { return false; }
    bool movesSelectionOutline() const override { return false; }

private Q_SLOTS:
    void slotPreviewReady();

private:
    struct Dab {
        QPointF center;
        qreal radius;
    };

    void addDabsTo(const QPointF &pos, qreal pressure);
    void startPreviewIfIdle();
    void cancelStroke();
    void updateOutlineArea();

    qreal m_brushSize {30};
    int m_hardness {100};
    int m_spacing {25};
    int m_sizeControl {0};
    bool m_autoEnhance {false};
    KConfigGroup m_config;

    // the stroke in progress
    QSharedPointer<KisSmartSelect::QuickSelectSession> m_session;
    QVector<Dab> m_pending;        ///< dabs not yet handed to the session
    QPointF m_lastDab;
    bool m_hasLastDab {false};
    bool m_subtract {false};
    bool m_replace {false};
    KisPaintDeviceSP m_source;
    QFutureWatcher<QPair<QImage, QRect>> m_watcher;

    // what is drawn over the canvas while dragging
    QPainterPath m_previewOutline;  ///< image pixels
    QRectF m_previewRect;
    QPointF m_cursorPos;
    bool m_cursorVisible {false};
};

class KisToolSelectQuickFactory : public KisSelectionToolFactoryBase
{
public:
    KisToolSelectQuickFactory()
        : KisSelectionToolFactoryBase("KisToolSelectQuick")
    {
        setToolTip(i18n("Quick Selection Tool"));
        setSection(ToolBoxSection::Select);
        setIconName(koIconNameCStr("tool_quick_selection"));
        setPriority(4);
        setActivationShapeId(KRITA_TOOL_ACTIVATION_ID);
    }

    ~KisToolSelectQuickFactory() override {}

    KoToolBase *createTool(KoCanvasBase *canvas) override
    {
        return new KisToolSelectQuick(canvas);
    }
};

#endif
