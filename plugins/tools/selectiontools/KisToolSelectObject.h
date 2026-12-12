/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_TOOL_SELECT_OBJECT_H
#define KIS_TOOL_SELECT_OBJECT_H

#include <QPolygonF>

#include <KisSelectionToolFactoryBase.h>
#include <kconfiggroup.h>
#include <kis_icon.h>
#include <kis_tool_select_base.h>

/**
 * ImageStudio: the Object Selection tool (W), as in the classic editor.
 * Drag a rectangle (or draw a lasso) loosely around an object and the
 * selection snaps to the object inside. Shift adds, Alt subtracts; with
 * Object Subtract on, subtracting removes the object found inside the
 * region rather than the whole region. After the first selection in New
 * mode the mode switches to Add.
 */
class KisToolSelectObject : public KisToolSelect
{
    Q_OBJECT
    // read and written by name by the options bar (KisPaintopBox)
    Q_PROPERTY(int objectMode READ objectMode WRITE setObjectMode)
    Q_PROPERTY(bool autoEnhance READ autoEnhance WRITE setAutoEnhance)
    Q_PROPERTY(bool objectSubtract READ objectSubtract WRITE setObjectSubtract)

public:
    enum Mode { Rectangle = 0, Lasso = 1 };

    KisToolSelectObject(KoCanvasBase *canvas);
    ~KisToolSelectObject() override;

    void paint(QPainter &painter, const KoViewConverter &converter) override;

    void beginPrimaryAction(KoPointerEvent *event) override;
    void continuePrimaryAction(KoPointerEvent *event) override;
    void endPrimaryAction(KoPointerEvent *event) override;

    bool primaryActionSupportsHiResEvents() const override { return true; }
    void resetCursorStyle() override;

    int objectMode() const { return m_mode; }
    bool autoEnhance() const { return m_autoEnhance; }
    bool objectSubtract() const { return m_objectSubtract; }

public Q_SLOTS:
    void activate(const QSet<KoShape*> &shapes) override;
    void deactivate() override;

    void setObjectMode(int mode);
    void setAutoEnhance(bool on);
    void setObjectSubtract(bool on);

protected:
    bool isPixelOnly() const override { return true; }
    bool movesSelectionOutline() const override { return false; }

private:
    void finish();
    void clearRegion();
    QPolygonF region() const;

    int m_mode {Rectangle};
    bool m_autoEnhance {true};
    bool m_objectSubtract {true};
    KConfigGroup m_config;

    QPointF m_start;
    QPointF m_current;
    QPolygonF m_lasso;
    bool m_square {false};
};

class KisToolSelectObjectFactory : public KisSelectionToolFactoryBase
{
public:
    KisToolSelectObjectFactory()
        : KisSelectionToolFactoryBase("KisToolSelectObject")
    {
        setToolTip(i18n("Object Selection Tool"));
        setSection(ToolBoxSection::Select);
        setIconName(koIconNameCStr("tool_object_selection"));
        setPriority(4);
        setActivationShapeId(KRITA_TOOL_ACTIVATION_ID);
    }

    ~KisToolSelectObjectFactory() override {}

    KoToolBase *createTool(KoCanvasBase *canvas) override
    {
        return new KisToolSelectObject(canvas);
    }
};

#endif
