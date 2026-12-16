/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisShapeLayerUtils.h"

#include <algorithm>

#include <QApplication>
#include <QPainter>
#include <QPalette>
#include <QPixmap>
#include <QRegularExpression>
#include <QWidget>
#include <QtMath>

#include <KConfigGroup>
#include <KSharedConfig>
#include <klocalizedstring.h>

#include <KoColorBackground.h>
#include <KoPathShape.h>
#include <KoParameterShape.h>
#include <commands/KoParameterHandleMoveCommand.h>
#include <KoPathShapeLoader.h>
#include <KoShapeStroke.h>
#include <KoSvgTextShape.h>
#include <commands/KoShapeBackgroundCommand.h>
#include <commands/KoShapeStrokeCommand.h>
#include <commands/KoShapeTransformCommand.h>
#include <commands/KoShapeReorderCommand.h>
#include <commands/KoShapeCreateCommand.h>
#include <commands/KoShapeDeleteCommand.h>
#include <KoShapeControllerBase.h>
#include <KoShapeController.h>

#include <KisImagePaths.h>
#include <kis_image.h>
#include <kis_layer_utils.h>
#include <kis_node.h>
#include <kis_processing_applicator.h>
#include <kis_command_utils.h>
#include <commands/kis_image_layer_add_command.h>
#include <commands/KoKeepShapesSelectedCommand.h>
#include <KoSelectedShapesProxy.h>
#include <KoSelection.h>
#include <kundo2command.h>

#include "KisViewManager.h"
#include "canvas/kis_canvas2.h"
#include "kis_canvas_resource_provider.h"
#include "kis_node_manager.h"
#include "kis_shape_layer.h"

namespace KisShapeLayerUtils
{
namespace {
KConfigGroup config()
{
    return KSharedConfig::openConfig()->group(QStringLiteral("ImageStudioShapeLayers"));
}

KisShapeLayer *asShapeLayer(KisNodeSP node)
{
    return node ? dynamic_cast<KisShapeLayer *>(node.data()) : nullptr;
}

QList<KoShape *> layerShapes(KisNodeSP node)
{
    KisShapeLayer *layer = asShapeLayer(node);
    return layer ? layer->shapes() : QList<KoShape *>();
}

qreal xResOf(KisNodeSP node)
{
    KisImageSP image = node ? KisImageSP(node->image()) : KisImageSP();
    return image ? image->xRes() : 1.0;
}

qreal yResOf(KisNodeSP node)
{
    KisImageSP image = node ? KisImageSP(node->image()) : KisImageSP();
    return image ? image->yRes() : 1.0;
}

void runCommand(KisImageSP image, KUndo2Command *cmd)
{
    if (!image) {
        delete cmd;
        return;
    }
    KisProcessingApplicator::runSingleCommandStroke(image, cmd, KisStrokeJobData::SEQUENTIAL,
                                                    KisStrokeJobData::EXCLUSIVE);
}

QRectF shapesBoundsPt(const QList<KoShape *> &shapes)
{
    QRectF r;
    Q_FOREACH (KoShape *shape, shapes) {
        r |= shape->absoluteTransformation().map(shape->outline()).boundingRect();
    }
    return r;
}
}

bool Style::operator==(const Style &o) const
{
    return fillNone == o.fillNone && fill == o.fill && strokeNone == o.strokeNone && stroke == o.stroke
        && qFuzzyCompare(strokeWidth + 1, o.strokeWidth + 1) && strokeType == o.strokeType
        && strokeAlign == o.strokeAlign && cap == o.cap && join == o.join
        && qFuzzyCompare(dash + 1, o.dash + 1) && qFuzzyCompare(gap + 1, o.gap + 1);
}

Style nextStyle(KisViewManager *view)
{
    KConfigGroup cfg = config();
    Style s;
    if (cfg.hasKey("fill")) {
        s.fill = cfg.readEntry("fill", QColor(Qt::black));
    } else if (view && view->canvasResourceProvider()) {
        // until a fill is picked the first shape takes the foreground colour
        s.fill = view->canvasResourceProvider()->fgColor().toQColor();
    }
    s.fillNone = cfg.readEntry("fillNone", false);
    s.strokeNone = cfg.readEntry("strokeNone", true);
    s.stroke = cfg.readEntry("stroke", QColor(Qt::black));
    s.strokeWidth = cfg.readEntry("strokeWidth", 1.0);
    s.strokeType = cfg.readEntry("strokeType", int(StrokeSolid));
    s.strokeAlign = cfg.readEntry("strokeAlign", 1);
    s.cap = cfg.readEntry("cap", 0);
    s.join = cfg.readEntry("join", 0);
    s.dash = cfg.readEntry("dash", 4.0);
    s.gap = cfg.readEntry("gap", 2.0);
    return s;
}

void setNextStyle(const Style &s)
{
    KConfigGroup cfg = config();
    cfg.writeEntry("fill", s.fill);
    cfg.writeEntry("fillNone", s.fillNone);
    cfg.writeEntry("strokeNone", s.strokeNone);
    cfg.writeEntry("stroke", s.stroke);
    cfg.writeEntry("strokeWidth", s.strokeWidth);
    cfg.writeEntry("strokeType", s.strokeType);
    cfg.writeEntry("strokeAlign", s.strokeAlign);
    cfg.writeEntry("cap", s.cap);
    cfg.writeEntry("join", s.join);
    cfg.writeEntry("dash", s.dash);
    cfg.writeEntry("gap", s.gap);
}

Style styleOf(KisNodeSP node)
{
    Style s = nextStyle();
    const QList<KoShape *> shapes = layerShapes(node);
    if (shapes.isEmpty()) return s;
    KoShape *shape = shapes.first();
    const qreal res = xResOf(node);

    QSharedPointer<KoColorBackground> bg = qSharedPointerDynamicCast<KoColorBackground>(shape->background());
    s.fillNone = !bg;
    if (bg) s.fill = bg->color();

    KoShapeStrokeSP stroke = qSharedPointerDynamicCast<KoShapeStroke>(shape->stroke());
    s.strokeNone = !stroke || !stroke->isVisible();
    if (stroke) {
        s.stroke = stroke->color();
        s.strokeWidth = stroke->lineWidth() * res;
        const QVector<qreal> dashes = stroke->lineDashes();
        if (stroke->lineStyle() == Qt::SolidLine || dashes.size() < 2) {
            s.strokeType = StrokeSolid;
        } else if (dashes.first() < 0.5) {
            s.strokeType = StrokeDotted;
        } else {
            s.strokeType = StrokeDashed;
            s.dash = dashes[0];
            s.gap = dashes[1];
        }
        s.cap = stroke->capStyle() == Qt::RoundCap ? 1 : stroke->capStyle() == Qt::SquareCap ? 2 : 0;
        s.join = stroke->joinStyle() == Qt::RoundJoin ? 1 : stroke->joinStyle() == Qt::BevelJoin ? 2 : 0;
    }
    return s;
}

namespace {
QSharedPointer<KoShapeBackground> makeFill(const Style &s)
{
    if (s.fillNone) return QSharedPointer<KoShapeBackground>();
    return QSharedPointer<KoShapeBackground>(new KoColorBackground(s.fill));
}

KoShapeStrokeModelSP makeStroke(const Style &s, qreal pixelsPerPoint)
{
    if (s.strokeNone || s.strokeWidth <= 0) return KoShapeStrokeModelSP();
    KoShapeStrokeSP stroke(new KoShapeStroke(s.strokeWidth / qMax<qreal>(pixelsPerPoint, 1e-6), s.stroke));
    Qt::PenCapStyle cap = s.cap == 1 ? Qt::RoundCap : s.cap == 2 ? Qt::SquareCap : Qt::FlatCap;
    if (s.strokeType == StrokeDashed) {
        stroke->setLineStyle(Qt::CustomDashLine, {qMax<qreal>(0.1, s.dash), qMax<qreal>(0.1, s.gap)});
    } else if (s.strokeType == StrokeDotted) {
        stroke->setLineStyle(Qt::CustomDashLine, {0.0, 2.0});
        cap = Qt::RoundCap;   // dots need round caps to show
    }
    stroke->setCapStyle(cap);
    stroke->setJoinStyle(s.join == 1 ? Qt::RoundJoin : s.join == 2 ? Qt::BevelJoin : Qt::MiterJoin);
    return stroke;
}
}

void applyStyle(KoShape *shape, const Style &style, qreal pixelsPerPoint)
{
    if (!shape) return;
    shape->setBackground(makeFill(style));
    shape->setStroke(makeStroke(style, pixelsPerPoint));
}

void applyToSelection(KisViewManager *view, const Style &style, int fields)
{
    // the options bar's swatches also set what the next shape gets
    Style next = nextStyle(view);
    if (fields & FieldFill) {
        next.fillNone = style.fillNone;
        next.fill = style.fill;
    }
    if (fields & FieldStroke) {
        next.strokeNone = style.strokeNone;
        next.stroke = style.stroke;
    }
    if (fields & FieldStrokeWidth) next.strokeWidth = style.strokeWidth;
    if (fields & FieldStrokeType) {
        next.strokeType = style.strokeType;
        next.dash = style.dash;
        next.gap = style.gap;
    }
    if (fields & FieldStrokeOptions) {
        next.strokeAlign = style.strokeAlign;
        next.cap = style.cap;
        next.join = style.join;
    }
    setNextStyle(next);

    const KisNodeList layers = selectedShapeLayers(view);
    if (layers.isEmpty() || !view->image()) return;

    KUndo2Command *parent = new KUndo2Command(kundo2_i18n("Change Shape"));
    Q_FOREACH (KisNodeSP node, layers) {
        const QList<KoShape *> shapes = layerShapes(node);
        if (shapes.isEmpty()) continue;
        // each layer keeps the fields that did not change
        Style s = styleOf(node);
        if (fields & FieldFill) {
            s.fillNone = style.fillNone;
            s.fill = style.fill;
            new KoShapeBackgroundCommand(shapes, makeFill(s), parent);
        }
        if (fields & ~FieldFill) {
            if (fields & FieldStroke) {
                s.strokeNone = style.strokeNone;
                s.stroke = style.stroke;
            }
            if (fields & FieldStrokeWidth) {
                s.strokeWidth = style.strokeWidth;
            }
            if (fields & FieldStrokeType) {
                s.strokeType = style.strokeType;
                s.dash = style.dash;
                s.gap = style.gap;
            }
            if (fields & FieldStrokeOptions) {
                s.strokeAlign = style.strokeAlign;
                s.cap = style.cap;
                s.join = style.join;
            }
            QList<KoShapeStrokeModelSP> strokes;
            for (int i = 0; i < shapes.size(); ++i) strokes << makeStroke(s, xResOf(node));
            new KoShapeStrokeCommand(shapes, strokes, parent);
        }
    }
    runCommand(view->image(), parent);
}

bool isShapeLayer(KisNodeSP node)
{
    KisShapeLayer *layer = asShapeLayer(node);
    if (!layer || layer->isFakeNode()) return false;
    const QList<KoShape *> shapes = layer->shapes();
    if (shapes.isEmpty()) return false;
    Q_FOREACH (KoShape *shape, shapes) {
        if (dynamic_cast<KoSvgTextShape *>(shape)) return false;
        if (!dynamic_cast<KoPathShape *>(shape)) return false;
    }
    return true;
}

KisNodeList selectedShapeLayers(KisViewManager *view)
{
    KisNodeList result;
    if (!view || !view->nodeManager()) return result;
    KisNodeSP active = view->activeNode();
    if (isShapeLayer(active)) result << active;
    Q_FOREACH (KisNodeSP node, view->nodeManager()->selectedNodes()) {
        if (node != active && isShapeLayer(node)) result << node;
    }
    return result;
}

QColor thumbnailColor(KisNodeSP node)
{
    const QList<KoShape *> shapes = layerShapes(node);
    Q_FOREACH (KoShape *shape, shapes) {
        if (QSharedPointer<KoColorBackground> bg = qSharedPointerDynamicCast<KoColorBackground>(shape->background())) {
            return bg->color();
        }
    }
    // a stroke-only shape shows its stroke colour
    Q_FOREACH (KoShape *shape, shapes) {
        if (KoShapeStrokeSP stroke = qSharedPointerDynamicCast<KoShapeStroke>(shape->stroke())) {
            return stroke->color();
        }
    }
    return QColor();
}

QPainterPath outline(KisNodeSP node)
{
    QPainterPath result;
    const QTransform toPixels = QTransform::fromScale(xResOf(node), yResOf(node));
    Q_FOREACH (KoShape *shape, layerShapes(node)) {
        result.addPath((shape->absoluteTransformation() * toPixels).map(shape->outline()));
    }
    return result;
}

QRectF bounds(KisNodeSP node)
{
    const QRectF pt = shapesBoundsPt(layerShapes(node));
    return QTransform::fromScale(xResOf(node), yResOf(node)).mapRect(pt);
}

void setBounds(KisViewManager *view, const QRectF &rect)
{
    const KisNodeList layers = selectedShapeLayers(view);
    if (layers.isEmpty() || !view->image() || rect.width() <= 0 || rect.height() <= 0) return;

    QList<KoShape *> all;
    Q_FOREACH (KisNodeSP node, layers) all << layerShapes(node);
    const QRectF oldPt = shapesBoundsPt(all);
    if (oldPt.isEmpty()) return;
    const QRectF newPt = QTransform::fromScale(1.0 / view->image()->xRes(), 1.0 / view->image()->yRes()).mapRect(rect);

    // old box to new box, in document coordinates
    QTransform t;
    t.translate(newPt.left(), newPt.top());
    t.scale(newPt.width() / qMax<qreal>(oldPt.width(), 1e-6), newPt.height() / qMax<qreal>(oldPt.height(), 1e-6));
    t.translate(-oldPt.left(), -oldPt.top());

    QList<QTransform> before, after;
    Q_FOREACH (KoShape *shape, all) {
        const QTransform parentAbs = shape->parent() ? shape->parent()->absoluteTransformation() : QTransform();
        before << shape->transformation();
        after << shape->transformation() * parentAbs * t * parentAbs.inverted();
    }
    KUndo2Command *cmd = new KoShapeTransformCommand(all, before, after);
    cmd->setText(kundo2_i18n("Resize Shape"));
    runCommand(view->image(), cmd);
}

void addShapeLayer(KisViewManager *view, KoShape *shape, const QString &baseName)
{
    if (!shape) return;
    KisImageSP image = view ? KisImageSP(view->image()) : KisImageSP();
    KisCanvas2 *canvas = view ? view->canvasBase() : nullptr;
    KoShapeControllerBase *base = canvas ? canvas->shapeController()->documentBase() : nullptr;
    if (!image || !canvas || !base) {
        delete shape;
        return;
    }

    applyStyle(shape, nextStyle(view), image->xRes());

    KisNodeSP parent = image->root();
    KisNodeSP above = parent->lastChild();
    KisNodeSP active = view->activeNode();
    while (active && !active->inherits("KisLayer")) {
        active = active->parent();   // a mask: go by its layer
    }
    if (active && active != image->root()) {
        if (active->inherits("KisGroupLayer")) {
            parent = active;
            above = active->lastChild();
        } else if (active->parent()) {
            parent = active->parent();
            above = active;
        }
    }

    const QString name = nextLayerName(image, baseName);
    KisShapeLayerSP layer = new KisShapeLayer(base, image, name, OPACITY_OPAQUE_U8);
    shape->setName(name);

    const KisNodeList selectedBefore = view->nodeManager() ? view->nodeManager()->selectedNodes() : KisNodeList();
    const KisNodeSP activeBefore = view->activeNode();
    const KisNodeList selectedAfter = {KisNodeSP(layer)};
    KoSelectedShapesProxy *proxy = canvas->selectedShapesProxy();
    const QList<KoShape *> oldSelectedShapes = proxy->selection()->selectedShapes();
    const QList<KoShape *> newSelectedShapes = {shape};

    KisCommandUtils::CompositeCommand *cmd = new KisCommandUtils::CompositeCommand();
    cmd->setText(kundo2_i18n("New %1", baseName));
    cmd->addCommand(new KisLayerUtils::KeepNodesSelectedCommand(selectedBefore, selectedAfter, activeBefore,
                                                                KisNodeSP(layer), image, false));
    cmd->addCommand(new KisImageLayerAddCommand(image, KisNodeSP(layer), parent, above));
    cmd->addCommand(new KoKeepShapesSelectedCommand(oldSelectedShapes, newSelectedShapes, proxy, false, nullptr));
    cmd->addCommand(new KoShapeCreateCommand(base, shape, layer.data()));
    cmd->addCommand(new KoKeepShapesSelectedCommand(oldSelectedShapes, newSelectedShapes, proxy, true, nullptr));
    cmd->addCommand(new KisLayerUtils::KeepNodesSelectedCommand(selectedBefore, selectedAfter, activeBefore,
                                                                KisNodeSP(layer), image, true));
    runCommand(image, cmd);
}

bool makeShapeFromActivePath(KisViewManager *view)
{
    KisImageSP image = view ? KisImageSP(view->image()) : KisImageSP();
    if (!image) return false;
    const QList<KisImagePath> paths = KisImagePaths::paths(image);
    const QString active = KisImagePathsNotifier::instance()->activePath(image.data());
    QPainterPath path;
    Q_FOREACH (const KisImagePath &p, paths) {
        if ((!active.isEmpty() && p.name == active) || (active.isEmpty() && p.isWorkPath)) {
            path = p.path;
            break;
        }
    }
    if (path.isEmpty()) return false;
    addShapeLayer(view, pathShapeFromPixels(path, image->xRes(), image->yRes()), i18n("Shape"));
    return true;
}

QString nextLayerName(KisImageSP image, const QString &base)
{
    int highest = 0;
    if (image) {
        const QRegularExpression re(QStringLiteral("^%1 (\\d+)$").arg(QRegularExpression::escape(base)));
        KisLayerUtils::recursiveApplyNodes(image->root(), [&](KisNodeSP node) {
            const QRegularExpressionMatch m = re.match(node->name());
            if (m.hasMatch()) highest = qMax(highest, m.captured(1).toInt());
        });
    }
    return QStringLiteral("%1 %2").arg(base).arg(highest + 1);
}

QString baseNameForTool(const QString &toolId)
{
    if (toolId.contains(QLatin1String("Rectangle"))) return i18n("Rectangle");
    if (toolId.contains(QLatin1String("Ellipse"))) return i18n("Ellipse");
    if (toolId.contains(QLatin1String("Polygon"))) return i18n("Polygon");
    if (toolId.contains(QLatin1String("Line"))) return i18n("Line");
    return i18n("Shape");
}

int drawMode(const QString &toolId)
{
    return qBound(0, config().readEntry(QStringLiteral("mode/") + toolId, int(ShapeMode)), 2);
}

void setDrawMode(const QString &toolId, int mode)
{
    config().writeEntry(QStringLiteral("mode/") + toolId, qBound(0, mode, 2));
}

int pathOperation()
{
    return qBound(-1, config().readEntry("pathOperation", int(NewLayer)), 3);
}

void setPathOperation(int op)
{
    config().writeEntry("pathOperation", qBound(-1, op, 3));
}

void addToWorkPath(KisImageSP image, const QPainterPath &drawn)
{
    if (!image || drawn.isEmpty()) return;

    KisImagePathsNotifier *notifier = KisImagePathsNotifier::instance();
    QList<KisImagePath> paths = KisImagePaths::paths(image);
    const QString active = notifier->activePath(image.data());

    int target = -1;
    for (int i = 0; i < paths.size(); ++i) {
        if (!active.isEmpty() && paths[i].name == active) { target = i; break; }
    }

    if (target >= 0) {
        paths[target].path.addPath(drawn);
    } else {
        for (int i = paths.size() - 1; i >= 0; --i) {
            if (paths[i].isWorkPath) paths.removeAt(i);
        }
        KisImagePath work;
        work.isWorkPath = true;
        work.name = i18n("Work Path");
        work.path = drawn;
        paths.prepend(work);
        target = 0;
    }

    notifier->setActivePath(image.data(), paths[target].name);
    KisImagePaths::setPaths(image, paths, kundo2_i18n("Add Path"));
}

KoPathShape *pathShapeFromPixels(const QPainterPath &pixels, qreal xRes, qreal yRes)
{
    const QPainterPath pt = QTransform::fromScale(1.0 / xRes, 1.0 / yRes).map(pixels);
    KoPathShape *shape = KoPathShape::createShapeFromPainterPath(pt);
    if (shape) shape->setFillRule(Qt::OddEvenFill);
    return shape;
}

bool combineInto(KisViewManager *view, KisNodeSP node, const QPainterPath &pixels, int op)
{
    KisShapeLayer *layer = asShapeLayer(node);
    KisImageSP image = view ? KisImageSP(view->image()) : KisImageSP();
    if (!layer || !image || !isShapeLayer(node) || pixels.isEmpty()) return false;

    const QPainterPath current = outline(node).simplified();
    QPainterPath result;
    switch (op) {
    case Subtract: result = current.subtracted(pixels); break;
    case Intersect: result = current.intersected(pixels); break;
    case Exclude: result = current.united(pixels).subtracted(current.intersected(pixels)); break;
    default: result = current.united(pixels); break;
    }

    const Style style = styleOf(node);
    KoPathShape *merged = pathShapeFromPixels(result, image->xRes(), image->yRes());
    if (!merged) return false;
    applyStyle(merged, style, image->xRes());
    merged->setName(node->name());

    KoShapeControllerBase *base = view->canvasBase() ? view->canvasBase()->shapeController()->documentBase() : nullptr;
    if (!base) {
        delete merged;
        return false;
    }
    KUndo2Command *parent = new KUndo2Command(kundo2_i18n("Combine Shapes"));
    new KoShapeDeleteCommand(base, layer->shapes(), parent);
    new KoShapeCreateCommand(base, {merged}, layer, parent);
    runCommand(image, parent);
    return true;
}

qreal cornerRadius(KisNodeSP node)
{
    Q_FOREACH (KoShape *shape, layerShapes(node)) {
        KoParameterShape *p = dynamic_cast<KoParameterShape *>(shape);
        if (p && p->isParametricShape() && shape->shapeId() == QLatin1String("RectangleShape") && p->handleCount() > 0) {
            return qMax<qreal>(0.0, (shape->size().width() - p->handlePosition(0).x()) * xResOf(node));
        }
    }
    return -1;
}

void setCornerRadius(KisViewManager *view, qreal pixels)
{
    const KisNodeList layers = selectedShapeLayers(view);
    if (layers.isEmpty() || !view->image()) return;
    KUndo2Command *parent = new KUndo2Command(kundo2_i18n("Change Corner Radius"));
    bool any = false;
    Q_FOREACH (KisNodeSP node, layers) {
        const qreal pt = qMax<qreal>(0.0, pixels) / xResOf(node);
        Q_FOREACH (KoShape *shape, layerShapes(node)) {
            KoParameterShape *p = dynamic_cast<KoParameterShape *>(shape);
            if (!p || !p->isParametricShape() || shape->shapeId() != QLatin1String("RectangleShape") || p->handleCount() < 1) continue;
            const QPointF from = p->handlePosition(0);
            const QPointF to(shape->size().width() - qMin(pt, shape->size().width() / 2.0), 0.0);
            new KoParameterHandleMoveCommand(p, 0, from, to, Qt::NoModifier, parent);
            any = true;
        }
    }
    if (any) runCommand(view->image(), parent);
    else delete parent;
}

QString shapeKind(KisNodeSP node)
{
    const QList<KoShape *> shapes = layerShapes(node);
    if (shapes.size() != 1) return i18n("Shape");
    const QString id = shapes.first()->shapeId();
    KoParameterShape *p = dynamic_cast<KoParameterShape *>(shapes.first());
    const bool live = p && p->isParametricShape();
    if (live && id == QLatin1String("RectangleShape")) return i18n("Rectangle");
    if (live && id == QLatin1String("EllipseShape")) return i18n("Ellipse");
    if (live && id == QLatin1String("StarShape")) return i18n("Polygon");
    return i18n("Path");
}

bool isLiveShape(KisNodeSP node)
{
    const QList<KoShape *> shapes = layerShapes(node);
    if (shapes.isEmpty()) return false;
    Q_FOREACH (KoShape *shape, shapes) {
        KoParameterShape *p = dynamic_cast<KoParameterShape *>(shape);
        if (!p || !p->isParametricShape()) return false;
    }
    return true;
}

bool mergeComponents(KisViewManager *view)
{
    KisNodeSP node = view ? view->activeNode() : KisNodeSP();
    if (!isShapeLayer(node) || layerShapes(node).size() < 2) return false;
    const QPainterPath merged = outline(node).simplified();
    return combineInto(view, node, merged, Combine);
}

namespace {
void translateLayers(KisImageSP image, const QList<QPair<KisNodeSP, QPointF>> &moves, KUndo2Command *parent)
{
    QList<KoShape *> shapes;
    QList<QTransform> before, after;
    for (const auto &m : moves) {
        if (m.second.isNull()) continue;
        // pixels to document points
        const QTransform t = QTransform::fromTranslate(m.second.x() / image->xRes(), m.second.y() / image->yRes());
        Q_FOREACH (KoShape *shape, layerShapes(m.first)) {
            const QTransform parentAbs = shape->parent() ? shape->parent()->absoluteTransformation() : QTransform();
            shapes << shape;
            before << shape->transformation();
            after << shape->transformation() * parentAbs * t * parentAbs.inverted();
        }
    }
    if (!shapes.isEmpty()) new KoShapeTransformCommand(shapes, before, after, parent);
}
}

void alignShapeLayers(KisViewManager *view, int how, bool toCanvas)
{
    const KisNodeList layers = selectedShapeLayers(view);
    KisImageSP image = view ? KisImageSP(view->image()) : KisImageSP();
    if (layers.isEmpty() || !image) return;

    QRectF reference;
    if (toCanvas || layers.size() == 1) {
        reference = image->bounds();
    } else {
        Q_FOREACH (KisNodeSP node, layers) reference |= bounds(node);
    }

    QList<QPair<KisNodeSP, QPointF>> moves;
    if (how <= 5) {
        Q_FOREACH (KisNodeSP node, layers) {
            const QRectF b = bounds(node);
            QPointF d;
            switch (how) {
            case 0: d.setX(reference.left() - b.left()); break;
            case 1: d.setX(reference.center().x() - b.center().x()); break;
            case 2: d.setX(reference.right() - b.right()); break;
            case 3: d.setY(reference.top() - b.top()); break;
            case 4: d.setY(reference.center().y() - b.center().y()); break;
            default: d.setY(reference.bottom() - b.bottom()); break;
            }
            moves << qMakePair(node, d);
        }
    } else {
        // equal gaps between the layers, the outer two stay
        if (layers.size() < 3) return;
        const bool horizontal = how == 6;
        KisNodeList sorted = layers;
        std::sort(sorted.begin(), sorted.end(), [horizontal](KisNodeSP a, KisNodeSP b) {
            return horizontal ? bounds(a).center().x() < bounds(b).center().x()
                              : bounds(a).center().y() < bounds(b).center().y();
        });
        qreal total = 0;
        Q_FOREACH (KisNodeSP node, sorted) total += horizontal ? bounds(node).width() : bounds(node).height();
        const QRectF first = bounds(sorted.first()), last = bounds(sorted.last());
        const qreal span = horizontal ? last.right() - first.left() : last.bottom() - first.top();
        const qreal gap = (span - total) / (sorted.size() - 1);
        qreal pos = (horizontal ? first.right() : first.bottom()) + gap;
        for (int i = 1; i < sorted.size() - 1; ++i) {
            const QRectF b = bounds(sorted[i]);
            moves << qMakePair(sorted[i], horizontal ? QPointF(pos - b.left(), 0) : QPointF(0, pos - b.top()));
            pos += (horizontal ? b.width() : b.height()) + gap;
        }
    }
    KUndo2Command *parent = new KUndo2Command(kundo2_i18n("Align Shapes"));
    translateLayers(image, moves, parent);
    runCommand(image, parent);
}

void arrangeShapes(KisViewManager *view, int how)
{
    KisCanvas2 *canvas = view ? view->canvasBase() : nullptr;
    KisNodeSP node = view ? view->activeNode() : KisNodeSP();
    if (!canvas || !isShapeLayer(node)) return;
    const QList<KoShape *> layerList = layerShapes(node);
    QList<KoShape *> shapes;
    Q_FOREACH (KoShape *shape, canvas->selectedShapesProxy()->selection()->selectedShapes()) {
        if (layerList.contains(shape)) shapes << shape;
    }
    if (shapes.isEmpty()) return;
    const KoShapeReorderCommand::MoveShapeType type =
        how == 0 ? KoShapeReorderCommand::BringToFront
        : how == 1 ? KoShapeReorderCommand::RaiseShape
        : how == 2 ? KoShapeReorderCommand::LowerShape
                   : KoShapeReorderCommand::SendToBack;
    if (KUndo2Command *cmd = KoShapeReorderCommand::createCommand(shapes, canvas->shapeManager(), type)) {
        runCommand(view->image(), cmd);
    }
}

// ---- custom shapes ----

QList<CustomShape> customShapes()
{
    static const QList<CustomShape> builtIn = {
        {"heart", i18n("Heart"), i18n("Basics"), "M9 15.5C4 12 2 9.5 2 6.8 2 4.6 3.7 3 5.6 3 7.1 3 8.3 3.9 9 5.1 9.7 3.9 10.9 3 12.4 3 14.3 3 16 4.6 16 6.8 16 9.5 14 12 9 15.5Z"},
        {"star5", i18n("Star"), i18n("Basics"), "M9 1.8l2.2 4.6 5 .7-3.6 3.5.9 5L9 13.2l-4.5 2.4.9-5L1.8 7.1l5-.7Z"},
        {"bubble", i18n("Speech Bubble"), i18n("Basics"), "M3 3h12a1.5 1.5 0 0 1 1.5 1.5v7A1.5 1.5 0 0 1 15 13H8l-4 3v-3H3a1.5 1.5 0 0 1-1.5-1.5v-7A1.5 1.5 0 0 1 3 3Z"},
        {"diamond", i18n("Diamond"), i18n("Basics"), "M9 2l7 7-7 7-7-7Z"},
        {"ring", i18n("Ring"), i18n("Basics"), "M9 2a7 7 0 1 0 0 14A7 7 0 1 0 9 2Zm0 3.5a3.5 3.5 0 1 1 0 7 3.5 3.5 0 1 1 0-7Z"},
        {"cross", i18n("Cross"), i18n("Basics"), "M7 2h4v5h5v4h-5v5H7v-5H2V7h5Z"},
        {"triangle", i18n("Triangle"), i18n("Basics"), "M3 15 9 3l6 12Z"},
        {"bolt", i18n("Lightning"), i18n("Basics"), "M10 1.5 4 10h4.5L7 16.5 14 8H9.5Z"},
        {"moon", i18n("Moon"), i18n("Basics"), "M13 3.5a6.5 6.5 0 1 0 0 11 5.2 5.2 0 1 1 0-11Z"},
        {"hexagon", i18n("Hexagon"), i18n("Basics"), "M2 9l4-6h6l4 6-4 6H6Z"},
        {"bookmark", i18n("Bookmark"), i18n("Basics"), "M4 2h10v14l-5-4-5 4Z"},
        {"arrow", i18n("Arrow"), i18n("Arrows"), "M2 7h9V3.5L16.5 9 11 14.5V11H2Z"},
        {"arrowThin", i18n("Thin Arrow"), i18n("Arrows"), "M2 8.2h10.5V5L17 9l-4.5 4V9.8H2Z"},
        {"arrowDouble", i18n("Double Arrow"), i18n("Arrows"), "M1 9l4-4v2.5h8V5l4 4-4 4v-2.5H5V13Z"},
        {"arrowCurved", i18n("Curved Arrow"), i18n("Arrows"), "M3 15V9a5 5 0 0 1 5-5h4V1.5L16.5 6 12 10.5V8H8a1.5 1.5 0 0 0-1.5 1.5V15Z"},
        {"chevron", i18n("Chevron"), i18n("Arrows"), "M3 3h6l6 6-6 6H3l6-6Z"},
        {"banner", i18n("Banner"), i18n("Frames and banners"), "M1 5h3V3h10v2h3l-2 4 2 4h-3v2H4v-2H1l2-4Z"},
        {"tag", i18n("Tag"), i18n("Frames and banners"), "M2 4h9l5 5-5 5H2Zm2.5 3.5a1.5 1.5 0 1 0 0 3 1.5 1.5 0 1 0 0-3Z"},
        {"frame", i18n("Frame"), i18n("Frames and banners"), "M2 2h14v14H2Zm2 2v10h10V4Z"},
        {"badge", i18n("Seal"), i18n("Frames and banners"), "M9 1l1.8 1.6 2.4-.4.9 2.3 2.2 1-.5 2.4L17 10l-1.6 1.8.4 2.4-2.3.9-1 2.2-2.4-.5L9 17l-1.8-1.6-2.4.4-.9-2.3-2.2-1 .5-2.4L1 8l1.6-1.8-.4-2.4 2.3-.9 1-2.2 2.4.5Z"},
        {"check", i18n("Check Mark"), i18n("Symbols"), "M2 9.5l2.5-2.5 3 3L13.5 4 16 6.5 7.5 15Z"},
        {"cloud", i18n("Cloud"), i18n("Symbols"), "M5 14a3.5 3.5 0 0 1-.4-7A4.5 4.5 0 0 1 13 6a3.5 3.5 0 0 1 .5 8Z"},
        {"drop", i18n("Drop"), i18n("Symbols"), "M9 1.5C9 1.5 3.5 8 3.5 11a5.5 5.5 0 0 0 11 0C14.5 8 9 1.5 9 1.5Z"},
        {"sun", i18n("Sun"), i18n("Symbols"), "M9 5a4 4 0 1 0 0 8A4 4 0 1 0 9 5ZM8.3 0h1.4v3H8.3ZM8.3 15h1.4v3H8.3ZM0 8.3h3v1.4H0ZM15 8.3h3v1.4h-3Z"},
    };
    QList<CustomShape> result = builtIn;
    KConfigGroup cfg = KSharedConfig::openConfig()->group(QStringLiteral("ImageStudioCustomShapes"));
    const QStringList ids = cfg.readEntry("ids", QStringList());
    Q_FOREACH (const QString &id, ids) {
        result << CustomShape{id, cfg.readEntry(id + "/name", id), i18n("Custom"), cfg.readEntry(id + "/path", QString())};
    }
    return result;
}

QString currentCustomShape()
{
    return config().readEntry("customShape", QStringLiteral("heart"));
}

void setCurrentCustomShape(const QString &id)
{
    config().writeEntry("customShape", id);
}

namespace {
QPainterPath parseSvgPath(const QString &d)
{
    KoPathShape shape;
    KoPathShapeLoader loader(&shape);
    loader.parseSvg(d, true);
    QPainterPath p = shape.outline();
    p.setFillRule(Qt::OddEvenFill);
    return p;
}
}

QPainterPath customShapePath(const QString &id, const QRectF &rect)
{
    QString d;
    Q_FOREACH (const CustomShape &s, customShapes()) {
        if (s.id == id) { d = s.svgPath; break; }
    }
    if (d.isEmpty() || rect.isEmpty()) return QPainterPath();
    const QPainterPath p = parseSvgPath(d);
    const QRectF b = p.boundingRect();
    if (b.isEmpty()) return QPainterPath();
    QTransform t;
    t.translate(rect.left(), rect.top());
    t.scale(rect.width() / b.width(), rect.height() / b.height());
    t.translate(-b.left(), -b.top());
    return t.map(p);
}

void defineCustomShape(const QString &name, const QPainterPath &path)
{
    if (path.isEmpty()) return;
    // store the outline as SVG path data fitted in an 18 x 18 box
    const QRectF b = path.boundingRect();
    const qreal scale = 18.0 / qMax(b.width(), b.height());
    QTransform t;
    t.scale(scale, scale);
    t.translate(-b.left(), -b.top());
    const QPainterPath p = t.map(path);
    QString d;
    for (int i = 0; i < p.elementCount(); ++i) {
        const QPainterPath::Element e = p.elementAt(i);
        if (e.isMoveTo()) {
            if (i) d += QLatin1String("Z ");
            d += QStringLiteral("M%1 %2 ").arg(e.x, 0, 'f', 2).arg(e.y, 0, 'f', 2);
        } else if (e.isLineTo()) {
            d += QStringLiteral("L%1 %2 ").arg(e.x, 0, 'f', 2).arg(e.y, 0, 'f', 2);
        } else if (e.type == QPainterPath::CurveToElement && i + 2 < p.elementCount()) {
            const QPainterPath::Element c2 = p.elementAt(i + 1);
            const QPainterPath::Element end = p.elementAt(i + 2);
            d += QStringLiteral("C%1 %2 %3 %4 %5 %6 ")
                     .arg(e.x, 0, 'f', 2).arg(e.y, 0, 'f', 2)
                     .arg(c2.x, 0, 'f', 2).arg(c2.y, 0, 'f', 2)
                     .arg(end.x, 0, 'f', 2).arg(end.y, 0, 'f', 2);
            i += 2;
        }
    }
    d += QLatin1Char('Z');

    KConfigGroup cfg = KSharedConfig::openConfig()->group(QStringLiteral("ImageStudioCustomShapes"));
    QStringList ids = cfg.readEntry("ids", QStringList());
    int n = ids.size() + 1;
    QString id;
    do { id = QStringLiteral("user%1").arg(n++); } while (ids.contains(id));
    ids << id;
    cfg.writeEntry("ids", ids);
    cfg.writeEntry(id + "/name", name);
    cfg.writeEntry(id + "/path", d);
    setCurrentCustomShape(id);
}

QIcon customShapeIcon(const QString &id, const QWidget *w)
{
    const QColor color = (w ? w->palette() : QApplication::palette()).color(QPalette::Active, QPalette::Text);
    QIcon icon;
    for (int size : {16, 24, 32, 48}) {
        QPixmap pm(size, size);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        const qreal m = size * 0.08;
        const QPainterPath path = customShapePath(id, QRectF(m, m, size - 2 * m, size - 2 * m));
        p.fillPath(path, color);
        p.end();
        icon.addPixmap(pm);
    }
    return icon;
}

QPainterPath polygonPath(const QRectF &rect, int sides, bool star, qreal indentPercent, bool smoothCorners)
{
    QPainterPath path;
    sides = qBound(3, sides, 100);
    if (rect.isEmpty()) return path;
    const QPointF c = rect.center();
    const qreal rx = rect.width() / 2.0, ry = rect.height() / 2.0;
    const int count = star ? sides * 2 : sides;
    const qreal inner = star ? qBound(0.01, 1.0 - indentPercent / 100.0, 1.0) : 1.0;
    QVector<QPointF> pts;
    for (int i = 0; i < count; ++i) {
        // first point straight up, like the classic editor
        const qreal a = -M_PI / 2 + 2 * M_PI * i / count;
        const qreal r = (star && (i % 2)) ? inner : 1.0;
        pts << QPointF(c.x() + rx * r * std::cos(a), c.y() + ry * r * std::sin(a));
    }
    if (!smoothCorners) {
        path.addPolygon(QPolygonF(pts));
        path.closeSubpath();
        return path;
    }
    // smooth: curves through the midpoints, the corners as control points
    auto mid = [](const QPointF &a, const QPointF &b) { return (a + b) / 2.0; };
    path.moveTo(mid(pts.last(), pts.first()));
    for (int i = 0; i < pts.size(); ++i) {
        const QPointF &corner = pts[i];
        const QPointF next = mid(corner, pts[(i + 1) % pts.size()]);
        path.quadTo(corner, next);
    }
    path.closeSubpath();
    return path;
}

QPixmap badge(int size, qreal dpr)
{
    QPixmap pm(qRound(size * dpr), qRound(size * dpr));
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, false);
    p.fillRect(QRectF(0, 0, size, size), QColor(0xe9, 0xe9, 0xe9));
    p.setPen(QPen(QColor(0x33, 0x33, 0x33), 1.0));
    p.drawRect(QRectF(0.5, 0.5, size - 1, size - 1));
    // a path square with two anchor points, the classic shape badge
    const qreal m = size * 0.28;
    const QRectF r(m, m, size - 2 * m, size - 2 * m);
    p.setPen(QPen(QColor(0x22, 0x22, 0x22), qMax(1.0, size / 11.0)));
    p.setBrush(Qt::NoBrush);
    p.drawRect(r);
    const qreal k = qMax(2.0, size / 5.0);
    p.fillRect(QRectF(r.left() - k / 2, r.top() - k / 2, k, k), QColor(0x22, 0x22, 0x22));
    p.fillRect(QRectF(r.right() - k / 2, r.bottom() - k / 2, k, k), QColor(0x22, 0x22, 0x22));
    p.end();
    return pm;
}
}
