/*
 *  SPDX-FileCopyrightText: 2014 Dmitry Kazakov <dimula73@gmail.com>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef __KIS_PERSPECTIVE_TRANSFORM_STRATEGY_H
#define __KIS_PERSPECTIVE_TRANSFORM_STRATEGY_H

#include <QObject>
#include <QScopedPointer>

#include "kis_simplified_action_policy_strategy.h"

class QPointF;
class QPainter;
class KisCoordinatesConverter;
class ToolTransformArgs;
class TransformTransactionProperties;
class QCursor;

class KisPerspectiveTransformStrategy : public KisSimplifiedActionPolicyStrategy
{
    Q_OBJECT
public:
    KisPerspectiveTransformStrategy(const KisCoordinatesConverter *converter,
                                    KoSnapGuide *snapGuide,
                                    ToolTransformArgs &currentArgs,
                                    TransformTransactionProperties &transaction);
    ~KisPerspectiveTransformStrategy() override;

    /**
     * ImageStudio: what dragging the four-corner box does, as in the
     * classic editor's Edit > Transform submenu.
     *
     * FreeKind is Free Transform after a corner was Ctrl-dragged: plain
     * handles scale the (possibly distorted) box, outside rotates, Ctrl on
     * a corner distorts, Ctrl+Alt+Shift on a corner is perspective and Ctrl
     * on a side handle skews.
     */
    enum Kind {
        FreeKind = 0,
        ScaleKind,
        RotateKind,
        SkewKind,
        DistortKind,
        PerspectiveKind
    };

    void setKind(Kind kind);
    Kind kind() const;

    /// Take over an arbitrary transform (e.g. from Free Transform) without
    /// resetting it: the args are rewritten in four-point form.
    void setFullTransform(const QTransform &transform);

    void setTransformFunction(const QPointF &mousePos, bool perspectiveModifierActive, bool shiftModifierActive, bool altModifierActive) override;
    void paint(QPainter &gc) override;
    QCursor getCurrentCursor() const override;

    QList<QPair<QString, QString>> measureTagRows() const override;
    QPointF measureTagAnchor() const override;

    void externalConfigChanged() override;

    using KisTransformStrategyBase::beginPrimaryAction;
    using KisTransformStrategyBase::continuePrimaryAction;
    using KisTransformStrategyBase::endPrimaryAction;

    bool beginPrimaryAction(const QPointF &pt) override;
    void continuePrimaryAction(const QPointF &pt, bool shiftModifierActive, bool altModifierActive) override;
    bool endPrimaryAction() override;

Q_SIGNALS:
    void requestCanvasUpdate();
    void requestShowImageTooBig(bool value);
    void requestImageRecalculation();

private:
    struct Private;
    const QScopedPointer<Private> m_d;
};

#endif /* __KIS_PERSPECTIVE_TRANSFORM_STRATEGY_H */
