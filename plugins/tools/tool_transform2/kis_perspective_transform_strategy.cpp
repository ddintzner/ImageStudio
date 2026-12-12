/*
 *  SPDX-FileCopyrightText: 2014 Dmitry Kazakov <dimula73@gmail.com>
 *  SPDX-FileCopyrightText: 2022 Carsten Hartenfels <carsten.hartenfels@pm.me>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "kis_perspective_transform_strategy.h"

#include <QPointF>
#include <QPainter>
#include <QPainterPath>
#include <QMatrix4x4>
#include <QVector2D>
#include <QGuiApplication>
#include <QtMath>

#include <Eigen/Dense>

#include "kis_coordinates_converter.h"
#include "tool_transform_args.h"
#include "transform_transaction_properties.h"
#include "krita_utils.h"
#include "kis_cursor.h"
#include "KisClassicCursors.h"
#include "kis_transform_utils.h"
#include "kis_free_transform_strategy_gsl_helpers.h"
#include "kis_algebra_2d.h"

namespace {
enum StrokeFunction {
    DRAG_HANDLE = 0,
    DRAG_X_VANISHING_POINT,
    DRAG_Y_VANISHING_POINT,
    MOVE,
    ROTATE,
    NONE
};

// ImageStudio: what a handle drag does (see KisPerspectiveTransformStrategy::Kind)
enum HandleOp {
    OP_SCALE = 0,
    OP_ROTATE,
    OP_SKEW,
    OP_DISTORT,
    OP_PERSPECTIVE
};

// the other corner on the same horizontal / vertical edge, and the
// corner across the box
const int horizontalPartner[4] = {1, 0, 3, 2};
const int verticalPartner[4] = {2, 3, 0, 1};
const int oppositeCorner[4] = {3, 2, 1, 0};

enum HandleIndexes {
    HANDLE_TOP_LEFT = 0,
    HANDLE_TOP_RIGHT,
    HANDLE_BOTTOM_LEFT,
    HANDLE_BOTTOM_RIGHT,
    HANDLE_MIDDLE_TOP,
    HANDLE_MIDDLE_BOTTOM,
    HANDLE_MIDDLE_LEFT,
    HANDLE_MIDDLE_RIGHT,
    HANDLE_COUNT,
};
}

struct KisPerspectiveTransformStrategy::Private
{
    Private(KisPerspectiveTransformStrategy *_q,
            const KisCoordinatesConverter *_converter,
            ToolTransformArgs &_currentArgs,
            TransformTransactionProperties &_transaction)
        : q(_q),
          converter(_converter),
          currentArgs(_currentArgs),
          transaction(_transaction),
          imageTooBig(false),
          isTransforming(false)
    {
    }

    KisPerspectiveTransformStrategy *q;

    /// standard members ///

    const KisCoordinatesConverter *converter;

    //////
    ToolTransformArgs &currentArgs;
    //////
    TransformTransactionProperties &transaction;


    QTransform thumbToImageTransform;
    QImage originalImage;

    QTransform paintingTransform;
    QPointF paintingOffset;

    QTransform handlesTransform;

    /// custom members ///

    StrokeFunction function {NONE};

    struct HandlePoints {
        bool xVanishingExists {false};
        bool yVanishingExists {false};

        QPointF xVanishing;
        QPointF yVanishing;
    };
    HandlePoints transformedHandles;

    QTransform transform;

    QVector<QPointF> srcHandlePoints;
    QVector<QPointF> dstHandlePoints;
    int currentDraggingHandlePoint {0};

    bool imageTooBig {false};

    QPointF clickPos;
    QPointF lastMousePos;
    QPointF hoverPos; // ImageStudio: for the rotate cursor's direction
    ToolTransformArgs clickArgs;
    bool isTransforming {false};

    // ImageStudio
    KisPerspectiveTransformStrategy::Kind kind {KisPerspectiveTransformStrategy::DistortKind};
    HandleOp handleOp {OP_DISTORT};
    QVector<QPointF> clickDstHandlePoints;
    QTransform clickTransform;

    HandleOp chooseHandleOp(int handle) const;
    bool applyCorners(const QVector<QPointF> &corners);

    QCursor getScaleCursor(const QPointF &handlePt);
    QCursor getShearCursor(const QPointF &start, const QPointF &end);
    void recalculateTransformations();
    void recalculateTransformedHandles();

    void transformIntoArgs(const Eigen::Matrix3f &t);
    QTransform transformFromArgs();
};

Eigen::Matrix3f getTransitionMatrix(const QVector<QPointF> &sp);
Eigen::Matrix3f fromQTransform(const QTransform &t);

bool KisPerspectiveTransformStrategy::Private::applyCorners(const QVector<QPointF> &corners)
{
    // corners: top-left, top-right, bottom-left, bottom-right
    QPolygonF poly;
    poly << corners[HANDLE_TOP_LEFT] << corners[HANDLE_TOP_RIGHT]
         << corners[HANDLE_BOTTOM_RIGHT] << corners[HANDLE_BOTTOM_LEFT];

    // don't let the box fold over itself
    if (!KisAlgebra2D::isPolygonTrulyConvex(poly)) {
        return false;
    }

    Eigen::Matrix3f A = getTransitionMatrix(srcHandlePoints);
    Eigen::Matrix3f B = getTransitionMatrix(corners);
    transformIntoArgs(B * A.inverse());
    return true;
}

KisPerspectiveTransformStrategy::KisPerspectiveTransformStrategy(const KisCoordinatesConverter *converter,
                                                                 KoSnapGuide *snapGuide,
                                                   ToolTransformArgs &currentArgs,
                                                   TransformTransactionProperties &transaction)
    : KisSimplifiedActionPolicyStrategy(converter, snapGuide),
      m_d(new Private(this, converter, currentArgs, transaction))
{
}

KisPerspectiveTransformStrategy::~KisPerspectiveTransformStrategy()
{
}

void KisPerspectiveTransformStrategy::Private::recalculateTransformedHandles()
{
    srcHandlePoints.resize(HANDLE_COUNT);
    srcHandlePoints[HANDLE_TOP_LEFT] = transaction.originalTopLeft();
    srcHandlePoints[HANDLE_TOP_RIGHT] = transaction.originalTopRight();
    srcHandlePoints[HANDLE_BOTTOM_LEFT] = transaction.originalBottomLeft();
    srcHandlePoints[HANDLE_BOTTOM_RIGHT] = transaction.originalBottomRight();
    srcHandlePoints[HANDLE_MIDDLE_TOP] = transaction.originalMiddleTop();
    srcHandlePoints[HANDLE_MIDDLE_BOTTOM] = transaction.originalMiddleBottom();
    srcHandlePoints[HANDLE_MIDDLE_LEFT] = transaction.originalMiddleLeft();
    srcHandlePoints[HANDLE_MIDDLE_RIGHT] = transaction.originalMiddleRight();

    dstHandlePoints.clear();
    Q_FOREACH (const QPointF &pt, srcHandlePoints) {
        dstHandlePoints << transform.map(pt);
    }

    QMatrix4x4 realMatrix(transform);
    QVector4D v;

    v = QVector4D(1, 0, 0, 0);
    v = realMatrix * v;
    transformedHandles.xVanishingExists = !qFuzzyCompare(v.w(), 0);
    transformedHandles.xVanishing = v.toVector2DAffine().toPointF();

    v = QVector4D(0, 1, 0, 0);
    v = realMatrix * v;
    transformedHandles.yVanishingExists = !qFuzzyCompare(v.w(), 0);
    transformedHandles.yVanishing = v.toVector2DAffine().toPointF();
}

void KisPerspectiveTransformStrategy::setKind(Kind kind)
{
    m_d->kind = kind;
}

KisPerspectiveTransformStrategy::Kind KisPerspectiveTransformStrategy::kind() const
{
    return m_d->kind;
}

void KisPerspectiveTransformStrategy::setFullTransform(const QTransform &transform)
{
    m_d->transformIntoArgs(fromQTransform(transform));
    m_d->recalculateTransformations();
}

HandleOp KisPerspectiveTransformStrategy::Private::chooseHandleOp(int handle) const
{
    const bool corner = handle < HANDLE_MIDDLE_TOP;

    switch (kind) {
    case KisPerspectiveTransformStrategy::ScaleKind:
        return OP_SCALE;
    case KisPerspectiveTransformStrategy::RotateKind:
        return OP_ROTATE;
    case KisPerspectiveTransformStrategy::SkewKind:
        return OP_SKEW;
    case KisPerspectiveTransformStrategy::DistortKind:
        return OP_DISTORT;
    case KisPerspectiveTransformStrategy::PerspectiveKind:
        // side handles of Perspective skew, as in the classic editor
        return corner ? OP_PERSPECTIVE : OP_SKEW;
    case KisPerspectiveTransformStrategy::FreeKind:
    default:
        break;
    }

    // Free Transform keys: Ctrl distorts a corner, Ctrl+Alt+Shift makes a
    // corner perspective, Ctrl on a side handle skews.
    const Qt::KeyboardModifiers mods = QGuiApplication::queryKeyboardModifiers();
    if (mods & Qt::ControlModifier) {
        if (!corner) return OP_SKEW;
        if ((mods & Qt::AltModifier) && (mods & Qt::ShiftModifier)) return OP_PERSPECTIVE;
        return OP_DISTORT;
    }
    return OP_SCALE;
}

void KisPerspectiveTransformStrategy::setTransformFunction(const QPointF &mousePos, bool perspectiveModifierActive, bool shiftModifierActive, bool altModifierActive)
{
    Q_UNUSED(perspectiveModifierActive);
    Q_UNUSED(shiftModifierActive);
    Q_UNUSED(altModifierActive);

    m_d->hoverPos = mousePos;
    QPolygonF transformedPolygon = m_d->transform.map(QPolygonF(m_d->transaction.originalRect()));
    const bool inside = transformedPolygon.containsPoint(mousePos, Qt::OddEvenFill);

    // ImageStudio: like the classic editor, inside the box moves, outside
    // rotates in Free Transform and Rotate, and does nothing otherwise.
    // Krita's red vanishing-point handles are not offered.
    StrokeFunction defaultFunction = NONE;
    if (inside) {
        defaultFunction = MOVE;
    } else if (m_d->kind == FreeKind || m_d->kind == RotateKind) {
        defaultFunction = ROTATE;
    }

    KisTransformUtils::HandleChooser<StrokeFunction>
        handleChooser(mousePos, defaultFunction);

    qreal handleRadius = KisTransformUtils::effectiveHandleGrabRadius(m_d->converter);

    m_d->currentDraggingHandlePoint = -1;
    for (int i = 0; i < m_d->dstHandlePoints.size(); i++) {
        if (handleChooser.addFunction(m_d->dstHandlePoints[i],
                                      handleRadius, DRAG_HANDLE)) {

            m_d->currentDraggingHandlePoint = i;
        }
    }

    m_d->function = handleChooser.function();

    if (m_d->function == DRAG_HANDLE && m_d->currentDraggingHandlePoint >= 0) {
        m_d->handleOp = m_d->chooseHandleOp(m_d->currentDraggingHandlePoint);
        if (m_d->handleOp == OP_ROTATE) {
            m_d->function = ROTATE;
        }
    }
}

QCursor KisPerspectiveTransformStrategy::getCurrentCursor() const
{
    QCursor cursor;

    switch (m_d->function) {
    case NONE:
        cursor = KisCursor::arrowCursor();
        break;
    case MOVE:
        // ImageStudio: the classic editor's cursors (see KisClassicCursors)
        cursor = KisClassicCursors::arrow();
        break;
    case ROTATE: {
        const QPointF center = m_d->transform.map(m_d->transaction.originalRect().center());
        const QPointF dir = m_d->converter->imageToWidget(m_d->hoverPos) -
                            m_d->converter->imageToWidget(center);
        cursor = KisClassicCursors::rotate(kisRadiansToDegrees(std::atan2(dir.y(), dir.x())));
        break;
    }
    case DRAG_HANDLE:
        if (m_d->currentDraggingHandlePoint >= 0 &&
            m_d->currentDraggingHandlePoint < m_d->dstHandlePoints.size()) {

            const QPointF center = m_d->transform.map(m_d->transaction.originalRect().center());
            const QPointF dir =
                m_d->converter->imageToWidget(m_d->dstHandlePoints[m_d->currentDraggingHandlePoint]) -
                m_d->converter->imageToWidget(center);
            const qreal angle = kisRadiansToDegrees(std::atan2(dir.y(), dir.x()));

            if (m_d->handleOp == OP_SCALE) {
                cursor = KisClassicCursors::scale(angle);
            } else if (m_d->handleOp == OP_SKEW) {
                // along the side the handle sits on: across the center line
                cursor = KisClassicCursors::skew(angle + 90.0);
            } else {
                // distort and perspective
                cursor = KisClassicCursors::distort();
            }
        } else {
            cursor = KisCursor::pointingHandCursor();
        }
        break;
    case DRAG_X_VANISHING_POINT:
    case DRAG_Y_VANISHING_POINT:
        cursor = KisCursor::pointingHandCursor();
        break;
    }

    return cursor;
}

void KisPerspectiveTransformStrategy::paint(QPainter &gc)
{
    gc.save();

    gc.setOpacity(m_d->transaction.basePreviewOpacity());
    gc.setTransform(m_d->paintingTransform, true);
    gc.drawImage(m_d->paintingOffset, originalImage());

    gc.restore();

    // ImageStudio: the classic editor's box (thin blue outline, small
    // screen-aligned handles), fully visible while dragging. Krita drew the
    // handles in image space, so they skewed with the box, faded them to
    // 10% during a drag and showed red vanishing-point handles.
    const QTransform &ht = m_d->handlesTransform;

    QPolygonF quad;
    quad << ht.map(m_d->transaction.originalTopLeft())
         << ht.map(m_d->transaction.originalTopRight())
         << ht.map(m_d->transaction.originalBottomRight())
         << ht.map(m_d->transaction.originalBottomLeft());

    QVector<QPointF> handles;
    handles << ht.map(m_d->transaction.originalTopLeft())
            << ht.map(m_d->transaction.originalMiddleTop())
            << ht.map(m_d->transaction.originalTopRight())
            << ht.map(m_d->transaction.originalMiddleRight())
            << ht.map(m_d->transaction.originalBottomRight())
            << ht.map(m_d->transaction.originalMiddleBottom())
            << ht.map(m_d->transaction.originalBottomLeft())
            << ht.map(m_d->transaction.originalMiddleLeft());

    KisTransformUtils::paintTransformBox(gc, quad, handles, decorationThickness());
}

QList<QPair<QString, QString>> KisPerspectiveTransformStrategy::measureTagRows() const
{
    QList<QPair<QString, QString>> rows;
    if (!m_d->isTransforming) return rows;

    const QRectF original = m_d->transaction.originalRect();

    if (m_d->function == ROTATE) {
        const qreal angle = KisTransformUtils::topEdgeAngleDegrees(m_d->transform, original);
        rows << qMakePair(QString(), QString("%1\u00B0").arg(angle, 0, 'f', 1));
    } else if (m_d->function == MOVE) {
        const QPointF d = m_d->currentArgs.transformedCenter() - m_d->clickArgs.transformedCenter();
        rows << qMakePair(QString::fromUtf8("\u0394X :"), QString("%1 px").arg(qRound(d.x())));
        rows << qMakePair(QString::fromUtf8("\u0394Y :"), QString("%1 px").arg(qRound(d.y())));
    } else if (m_d->function == DRAG_HANDLE && m_d->handleOp == OP_SCALE) {
        // the box's width and height measured along its own edges
        const QTransform &t = m_d->transform;
        const qreal w = KisAlgebra2D::norm(t.map(m_d->transaction.originalMiddleRight()) -
                                           t.map(m_d->transaction.originalMiddleLeft()));
        const qreal h = KisAlgebra2D::norm(t.map(m_d->transaction.originalMiddleBottom()) -
                                           t.map(m_d->transaction.originalMiddleTop()));
        rows << qMakePair(QStringLiteral("W :"), QString("%1 px").arg(qRound(w)));
        rows << qMakePair(QStringLiteral("H :"), QString("%1 px").arg(qRound(h)));
    }
    return rows;
}

QPointF KisPerspectiveTransformStrategy::measureTagAnchor() const
{
    const QTransform viewScaleTransform =
        m_d->converter->imageToDocumentTransform() * m_d->converter->documentToFlakeTransform();
    return viewScaleTransform.map(m_d->lastMousePos);
}

void KisPerspectiveTransformStrategy::externalConfigChanged()
{
    m_d->recalculateTransformations();
}

bool KisPerspectiveTransformStrategy::beginPrimaryAction(const QPointF &pt)
{
    if (m_d->function == NONE) return false;

    m_d->clickPos = pt;
    m_d->lastMousePos = pt;
    m_d->clickArgs = m_d->currentArgs;
    m_d->clickDstHandlePoints = m_d->dstHandlePoints;
    m_d->clickTransform = m_d->transform;

    return true;
}

Eigen::Matrix3f getTransitionMatrix(const QVector<QPointF> &sp)
{
    Eigen::Matrix3f A;
    Eigen::Vector3f v3;

    A << sp[HANDLE_TOP_LEFT].x() , sp[HANDLE_TOP_RIGHT].x() , sp[HANDLE_BOTTOM_LEFT].x()
        ,sp[HANDLE_TOP_LEFT].y() , sp[HANDLE_TOP_RIGHT].y() , sp[HANDLE_BOTTOM_LEFT].y()
        ,                    1 ,                        1   ,                        1;

    v3 << sp[HANDLE_BOTTOM_RIGHT].x() , sp[HANDLE_BOTTOM_RIGHT].y() , 1;

    Eigen::Vector3f coeffs = A.colPivHouseholderQr().solve(v3);

    A.col(0) *= coeffs(0);
    A.col(1) *= coeffs(1);
    A.col(2) *= coeffs(2);

    return A;
}

QTransform toQTransform(const Eigen::Matrix3f &m)
{
    return QTransform(m(0,0), m(1,0), m(2,0),
                      m(0,1), m(1,1), m(2,1),
                      m(0,2), m(1,2), m(2,2));
}

Eigen::Matrix3f fromQTransform(const QTransform &t)
{
    Eigen::Matrix3f m;

    m << t.m11() , t.m21() , t.m31()
        ,t.m12() , t.m22() , t.m32()
        ,t.m13() , t.m23() , t.m33();

    return m;
}

Eigen::Matrix3f fromTranslate(const QPointF &pt)
{
    Eigen::Matrix3f m;

    m << 1 , 0 , pt.x()
        ,0 , 1 , pt.y()
        ,0 , 0 , 1;

    return m;
}

Eigen::Matrix3f fromScale(qreal sx, qreal sy)
{
    Eigen::Matrix3f m;

    m << sx , 0 , 0
        ,0 , sy , 0
        ,0 , 0 , 1;

    return m;
}

Eigen::Matrix3f fromShear(qreal sx, qreal sy)
{
    Eigen::Matrix3f m;

    m << 1 , sx , 0
        ,sy , sx*sy + 1, 0
        ,0 , 0 , 1;

    return m;
}

void KisPerspectiveTransformStrategy::Private::transformIntoArgs(const Eigen::Matrix3f &t)
{
    Eigen::Matrix3f TS = fromTranslate(-currentArgs.originalCenter());

    Eigen::Matrix3f m = t * TS.inverse();

    qreal tX = m(0,2) / m(2,2);
    qreal tY = m(1,2) / m(2,2);

    Eigen::Matrix3f T = fromTranslate(QPointF(tX, tY));

    m = T.inverse() * m;

    /**
     * We disabled decomposed transformation due to bug
     * https://bugs.kde.org/show_bug.cgi?id=447255
     *
     * In some cases decomposed preliminary transformation
     * shrinks the image into a very small size, which is later
     * inflated by the perspective transform. It creates a really
     * bad and blurry result.
     *
     * Even though the usage of preliminary rotation makes the bug
     * much less obvious, but the image is still really blurred.
     */

#if 0
    // Decomposition according to:
    // https://www.w3.org/TR/css-transforms-1/#decomposing-a-3d-matrix
    KisAlgebra2D::DecomposedMatrix dm(toQTransform(m));

    currentArgs.setScaleX(dm.scaleX);
    currentArgs.setScaleY(dm.scaleY);

    currentArgs.setShearX(dm.shearXY);
    currentArgs.setShearY(0.0);

    currentArgs.setAZ(kisDegreesToRadians(dm.angle));

    QTransform pre = dm.scaleTransform() * dm.shearTransform() * dm.rotateTransform();
    m = m * fromQTransform(pre.inverted());
#else
    currentArgs.setScaleX(1.0);
    currentArgs.setScaleY(1.0);
    currentArgs.setShearX(0.0);
    currentArgs.setShearY(0.0);
    currentArgs.setAZ(0.0);
#endif

    currentArgs.setTransformedCenter(QPointF(tX, tY));
    currentArgs.setFlattenedPerspectiveTransform(toQTransform(m));
}

QTransform KisPerspectiveTransformStrategy::Private::transformFromArgs()
{
    KisTransformUtils::MatricesPack m(currentArgs);
    return m.finalTransform();
}

QVector4D fromQPointF(const QPointF &pt) {
    return QVector4D(pt.x(), pt.y(), 0, 1.0);
}

QPointF toQPointF(const QVector4D &v) {
    return v.toVector2DAffine().toPointF();
}

void KisPerspectiveTransformStrategy::continuePrimaryAction(const QPointF &mousePos, bool shiftModifierActive, bool altModifierActive)
{
    Q_UNUSED(shiftModifierActive);
    Q_UNUSED(altModifierActive);

    m_d->isTransforming = true;
    m_d->lastMousePos = mousePos;

    switch (m_d->function) {
    case NONE:
        break;
    case MOVE: {
        QPointF diff = mousePos - m_d->clickPos;
        m_d->currentArgs.setTransformedCenter(
            m_d->clickArgs.transformedCenter() + diff);
        break;
    }
    case ROTATE: {
        // rotate the whole box around its center (Shift: 15 degree steps)
        const QPointF center = m_d->clickTransform.map(m_d->transaction.originalRect().center());
        const QPointF v0 = m_d->clickPos - center;
        const QPointF v1 = mousePos - center;
        if (KisAlgebra2D::norm(v0) < 1e-6 || KisAlgebra2D::norm(v1) < 1e-6) break;

        qreal angle = std::atan2(v1.y(), v1.x()) - std::atan2(v0.y(), v0.x());
        if (shiftModifierActive) {
            const qreal step = M_PI / 12.0;
            angle = qRound(angle / step) * step;
        }

        const QTransform rotation =
            QTransform::fromTranslate(-center.x(), -center.y()) *
            QTransform().rotateRadians(angle) *
            QTransform::fromTranslate(center.x(), center.y());

        m_d->transformIntoArgs(fromQTransform(m_d->clickTransform * rotation));
        break;
    }
    case DRAG_HANDLE: {
        KIS_ASSERT_RECOVER_RETURN(m_d->currentDraggingHandlePoint >= 0);
        KIS_ASSERT_RECOVER_RETURN(m_d->currentDraggingHandlePoint < HANDLE_COUNT);
        KIS_ASSERT_RECOVER_RETURN(m_d->clickDstHandlePoints.size() == HANDLE_COUNT);

        const int handle = m_d->currentDraggingHandlePoint;
        const bool corner = handle < HANDLE_MIDDLE_TOP;
        const QPointF delta = mousePos - m_d->clickPos;
        const QVector<QPointF> &c = m_d->clickDstHandlePoints;

        // the two corners at the ends of a side handle
        int sideA = -1;
        int sideB = -1;
        switch (handle) {
        case HANDLE_MIDDLE_TOP:    sideA = HANDLE_TOP_LEFT;    sideB = HANDLE_TOP_RIGHT;    break;
        case HANDLE_MIDDLE_BOTTOM: sideA = HANDLE_BOTTOM_LEFT; sideB = HANDLE_BOTTOM_RIGHT; break;
        case HANDLE_MIDDLE_LEFT:   sideA = HANDLE_TOP_LEFT;    sideB = HANDLE_BOTTOM_LEFT;  break;
        case HANDLE_MIDDLE_RIGHT:  sideA = HANDLE_TOP_RIGHT;   sideB = HANDLE_BOTTOM_RIGHT; break;
        default: break;
        }

        auto unit = [](const QPointF &v) {
            const qreal len = KisAlgebra2D::norm(v);
            return len > 1e-9 ? v / len : QPointF();
        };

        // For a corner: the edge (horizontal or vertical) the drag runs
        // along most, as a unit vector pointing from its partner corner to
        // the dragged corner, plus that partner.
        auto chooseCornerAxis = [&](QPointF *u, int *partner) {
            const int h = horizontalPartner[handle];
            const int v = verticalPartner[handle];
            const QPointF uh = unit(c[handle] - c[h]);
            const QPointF uv = unit(c[handle] - c[v]);
            if (qAbs(KisAlgebra2D::dotProduct(delta, uh)) >= qAbs(KisAlgebra2D::dotProduct(delta, uv))) {
                *u = uh; *partner = h;
            } else {
                *u = uv; *partner = v;
            }
        };

        QVector<QPointF> corners;
        corners << c[HANDLE_TOP_LEFT] << c[HANDLE_TOP_RIGHT] << c[HANDLE_BOTTOM_LEFT] << c[HANDLE_BOTTOM_RIGHT];

        switch (m_d->handleOp) {
        case OP_DISTORT:
            // the corner (or the whole side) follows the pointer freely
            if (corner) {
                corners[handle] += delta;
            } else {
                corners[sideA] += delta;
                corners[sideB] += delta;
            }
            m_d->applyCorners(corners);
            break;

        case OP_SKEW:
            // slide along the box's own edges
            if (corner) {
                QPointF u; int partner = -1;
                chooseCornerAxis(&u, &partner);
                corners[handle] += u * KisAlgebra2D::dotProduct(delta, u);
            } else {
                const QPointF u = unit(c[sideB] - c[sideA]);
                const QPointF shift = u * KisAlgebra2D::dotProduct(delta, u);
                corners[sideA] += shift;
                corners[sideB] += shift;
            }
            m_d->applyCorners(corners);
            break;

        case OP_PERSPECTIVE:
            // keystone: the other corner of the same edge moves the
            // opposite way, so the edge stays centered
            if (corner) {
                QPointF u; int partner = -1;
                chooseCornerAxis(&u, &partner);
                const QPointF shift = u * KisAlgebra2D::dotProduct(delta, u);
                corners[handle] += shift;
                corners[partner] -= shift;
            } else {
                const QPointF u = unit(c[sideB] - c[sideA]);
                const QPointF shift = u * KisAlgebra2D::dotProduct(delta, u);
                corners[sideA] += shift;
                corners[sideB] += shift;
            }
            m_d->applyCorners(corners);
            break;

        case OP_SCALE: {
            // Scale in the box's own (untransformed) space, so a distorted
            // box keeps its shape. The handle follows the pointer; the
            // opposite handle stays put (Alt: the center stays put).
            bool invertible = false;
            const QTransform inv = m_d->clickTransform.inverted(&invertible);
            if (!invertible) break;

            const QPointF src = m_d->srcHandlePoints[handle];
            const QPointF target = inv.map(c[handle] + delta);

            QPointF anchor = m_d->transaction.originalRect().center();
            if (!altModifierActive) {
                if (corner) {
                    anchor = m_d->srcHandlePoints[oppositeCorner[handle]];
                } else {
                    switch (handle) {
                    case HANDLE_MIDDLE_TOP:    anchor = m_d->srcHandlePoints[HANDLE_MIDDLE_BOTTOM]; break;
                    case HANDLE_MIDDLE_BOTTOM: anchor = m_d->srcHandlePoints[HANDLE_MIDDLE_TOP]; break;
                    case HANDLE_MIDDLE_LEFT:   anchor = m_d->srcHandlePoints[HANDLE_MIDDLE_RIGHT]; break;
                    case HANDLE_MIDDLE_RIGHT:  anchor = m_d->srcHandlePoints[HANDLE_MIDDLE_LEFT]; break;
                    default: break;
                    }
                }
            }

            const bool movesX = corner || handle == HANDLE_MIDDLE_LEFT || handle == HANDLE_MIDDLE_RIGHT;
            const bool movesY = corner || handle == HANDLE_MIDDLE_TOP || handle == HANDLE_MIDDLE_BOTTOM;

            qreal sx = 1.0;
            qreal sy = 1.0;
            if (movesX && qAbs(src.x() - anchor.x()) > 1e-6) {
                sx = (target.x() - anchor.x()) / (src.x() - anchor.x());
            }
            if (movesY && qAbs(src.y() - anchor.y()) > 1e-6) {
                sy = (target.y() - anchor.y()) / (src.y() - anchor.y());
            }

            // Shift keeps the proportions (free stretch otherwise)
            if (shiftModifierActive) {
                if (corner) {
                    const qreal k = qMax(qAbs(sx), qAbs(sy));
                    sx = (sx < 0 ? -k : k);
                    sy = (sy < 0 ? -k : k);
                } else if (movesX) {
                    sy = qAbs(sx);
                } else {
                    sx = qAbs(sy);
                }
            }

            if (qAbs(sx) < 1e-4 || qAbs(sy) < 1e-4) break;

            const QTransform scale =
                QTransform::fromTranslate(-anchor.x(), -anchor.y()) *
                QTransform::fromScale(sx, sy) *
                QTransform::fromTranslate(anchor.x(), anchor.y());

            m_d->transformIntoArgs(fromQTransform(scale * m_d->clickTransform));
            break;
        }
        case OP_ROTATE:
            break;
        }

        break;
    }
    case DRAG_X_VANISHING_POINT:
    case DRAG_Y_VANISHING_POINT: {

        QMatrix4x4 m(m_d->transform);

        QPointF tl = m_d->transaction.originalTopLeft();
        QPointF tr = m_d->transaction.originalTopRight();
        QPointF bl = m_d->transaction.originalBottomLeft();
        QPointF br = m_d->transaction.originalBottomRight();

        QVector4D v(1,0,0,0);
        QVector4D otherV(0,1,0,0);

        if (m_d->function == DRAG_X_VANISHING_POINT) {
            v = QVector4D(1,0,0,0);
            otherV = QVector4D(0,1,0,0);
        } else {
            v = QVector4D(0,1,0,0);
            otherV = QVector4D(1,0,0,0);
        }

        QPointF tl_dst = toQPointF(m * fromQPointF(tl));
        QPointF tr_dst = toQPointF(m * fromQPointF(tr));
        QPointF bl_dst = toQPointF(m * fromQPointF(bl));
        QPointF br_dst = toQPointF(m * fromQPointF(br));
        QPointF v_dst = toQPointF(m * v);
        QPointF otherV_dst = toQPointF(m * otherV);

        QVector<QPointF> srcPoints;
        QVector<QPointF> dstPoints;

        QPointF far1_src;
        QPointF far2_src;
        QPointF near1_src;
        QPointF near2_src;

        QPointF far1_dst;
        QPointF far2_dst;
        QPointF near1_dst;
        QPointF near2_dst;

        if (m_d->function == DRAG_X_VANISHING_POINT) {

            // topLeft (far) --- topRight (near) --- vanishing
            if (kisSquareDistance(v_dst, tl_dst) > kisSquareDistance(v_dst, tr_dst)) {
                far1_src = tl;
                far2_src = bl;
                near1_src = tr;
                near2_src = br;

                far1_dst = tl_dst;
                far2_dst = bl_dst;
                near1_dst = tr_dst;
                near2_dst = br_dst;

                // topRight (far) --- topLeft (near) --- vanishing
            } else {
                far1_src = tr;
                far2_src = br;
                near1_src = tl;
                near2_src = bl;

                far1_dst = tr_dst;
                far2_dst = br_dst;
                near1_dst = tl_dst;
                near2_dst = bl_dst;
            }

        } else /* if (m_d->function == DRAG_Y_VANISHING_POINT) */{
            // topLeft (far) --- bottomLeft (near) --- vanishing
            if (kisSquareDistance(v_dst, tl_dst) > kisSquareDistance(v_dst, bl_dst)) {
                far1_src = tl;
                far2_src = tr;
                near1_src = bl;
                near2_src = br;

                far1_dst = tl_dst;
                far2_dst = tr_dst;
                near1_dst = bl_dst;
                near2_dst = br_dst;

                // bottomLeft (far) --- topLeft (near) --- vanishing
            } else {
                far1_src = bl;
                far2_src = br;
                near1_src = tl;
                near2_src = tr;

                far1_dst = bl_dst;
                far2_dst = br_dst;
                near1_dst = tl_dst;
                near2_dst = tr_dst;
            }
        }

        QLineF l0(far1_dst, mousePos);
        QLineF l1(far2_dst, mousePos);
        QLineF l2(otherV_dst, near1_dst);
        l0.intersects(l2, &near1_dst);
        l1.intersects(l2, &near2_dst);

        srcPoints << far1_src;
        srcPoints << far2_src;
        srcPoints << near1_src;
        srcPoints << near2_src;

        dstPoints << far1_dst;
        dstPoints << far2_dst;
        dstPoints << near1_dst;
        dstPoints << near2_dst;

        Eigen::Matrix3f A = getTransitionMatrix(srcPoints);
        Eigen::Matrix3f B = getTransitionMatrix(dstPoints);
        Eigen::Matrix3f result = B * A.inverse();

        m_d->transformIntoArgs(result);
        break;
    }
    }

    m_d->recalculateTransformations();
}

bool KisPerspectiveTransformStrategy::endPrimaryAction()
{
    bool shouldSave = !m_d->imageTooBig;
    m_d->isTransforming = false;

    if (m_d->imageTooBig) {
        m_d->currentArgs = m_d->clickArgs;
        m_d->recalculateTransformations();
    }

    return shouldSave;
}

void KisPerspectiveTransformStrategy::Private::recalculateTransformations()
{
    transform = transformFromArgs();

    QTransform viewScaleTransform = converter->imageToDocumentTransform() * converter->documentToFlakeTransform();
    handlesTransform = transform * viewScaleTransform;

    QTransform tl = QTransform::fromTranslate(transaction.originalTopLeft().x(), transaction.originalTopLeft().y());
    paintingTransform = tl.inverted() * q->thumbToImageTransform() * tl * transform * viewScaleTransform;
    paintingOffset = transaction.originalTopLeft();

    // check whether image is too big to be displayed or not
    const qreal maxScale = 20.0;

    imageTooBig = false;

    if (qAbs(currentArgs.scaleX()) > maxScale ||
        qAbs(currentArgs.scaleY()) > maxScale) {

        imageTooBig = true;

    } else {
        QVector<QPointF> points;
        points << transaction.originalRect().topLeft();
        points << transaction.originalRect().topRight();
        points << transaction.originalRect().bottomRight();
        points << transaction.originalRect().bottomLeft();

        for (int i = 0; i < points.size(); i++) {
            points[i] = transform.map(points[i]);
        }

        for (int i = 0; i < points.size(); i++) {
            const QPointF &pt = points[i];
            const QPointF &prev = points[(i - 1 + 4) % 4];
            const QPointF &next = points[(i + 1) % 4];
            const QPointF &other = points[(i + 2) % 4];

            QLineF l1(pt, other);
            QLineF l2(prev, next);

            QPointF intersection;
            l1.intersects(l2, &intersection);

            qreal maxDistance = kisSquareDistance(pt, other);

            if (kisSquareDistance(pt, intersection) > maxDistance ||
                kisSquareDistance(other, intersection) > maxDistance) {

                imageTooBig = true;
                break;
            }

            const qreal thresholdDistance = 0.02 * l2.length();

            if (kisDistanceToLine(pt, l2) < thresholdDistance) {
                imageTooBig = true;
                break;
            }
        }
    }

    // recalculate cached handles position
    recalculateTransformedHandles();

    Q_EMIT q->requestShowImageTooBig(imageTooBig);
    Q_EMIT q->requestImageRecalculation();
}
