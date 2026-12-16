/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

// Editing of the document's paths (the Paths panel) with the Path Selection
// and Direct Selection tools, the way the classic desktop editor does it:
//
// Path Selection: click a path component (on its outline or inside it) to
// select it, Shift-click to add or remove one, drag to move the selected
// components, drag on empty canvas for a marquee.
//
// Direct Selection: click an anchor point to select it (Shift adds/removes),
// drag selected anchors, drag a direction point to bend the curve (a smooth
// point stays smooth unless Alt is held), drag a segment to move or reshape
// it, Alt-click a component to select all of it, drag on empty canvas for
// a marquee. Shift constrains drags to 45 degrees. Arrow keys nudge by one
// pixel (ten with Shift), Delete removes the selection.

#include "KisDocumentPathEditor.h"

#include <QKeyEvent>
#include <QLineF>
#include <QtMath>

#include <klocalizedstring.h>
#include <kundo2magicstring.h>

#include <KoPointerEvent.h>
#include <KisImagePaths.h>

#include "canvas/kis_canvas2.h"
#include "canvas/kis_coordinates_converter.h"
#include "kis_image.h"

namespace {

constexpr qreal HIT_RADIUS = 5.0;     ///< widget pixels
constexpr qreal DRAG_START = 2.0;     ///< widget pixels before a press becomes a drag

using Components = QList<KisImagePathComponent>;
using KnotRef = QPair<int, int>;

QPointF bezier(const QPointF &p0, const QPointF &p1, const QPointF &p2, const QPointF &p3, qreal t)
{
    const qreal u = 1 - t;
    return u * u * u * p0 + 3 * u * u * t * p1 + 3 * u * t * t * p2 + t * t * t * p3;
}

int segmentCount(const KisImagePathComponent &c)
{
    const int n = c.knots.size();
    if (n < 2) return 0;
    return c.closed ? n : n - 1;
}

/// Shift-drag: the nearest multiple of 45 degrees
QPointF constrained(const QPointF &delta)
{
    const qreal length = std::hypot(delta.x(), delta.y());
    if (length < 1e-9) return delta;
    const qreal angle = std::atan2(delta.y(), delta.x());
    const qreal snapped = qRound(angle / (M_PI / 4)) * (M_PI / 4);
    return QPointF(std::cos(snapped), std::sin(snapped)) * length;
}

bool isSmooth(const KisImagePathKnot &k)
{
    const QPointF a = k.in - k.anchor;
    const QPointF b = k.out - k.anchor;
    const qreal la = std::hypot(a.x(), a.y());
    const qreal lb = std::hypot(b.x(), b.y());
    if (la < 1e-6 || lb < 1e-6) return false;
    const qreal cross = (a.x() * b.y() - a.y() * b.x()) / (la * lb);
    const qreal dot = (a.x() * b.x() + a.y() * b.y()) / (la * lb);
    return qAbs(cross) < 0.02 && dot < 0;
}

void translate(KisImagePathKnot &k, const QPointF &d)
{
    k.in += d;
    k.anchor += d;
    k.out += d;
}

} // namespace

struct KisDocumentPathEditor::Context
{
    KisCanvas2 *canvas {nullptr};
    KisImageSP image;
    QList<KisImagePath> paths;
    int index {-1};
    Components components;
    qreal tolerance {HIT_RADIUS};   ///< HIT_RADIUS in image pixels

    bool isValid() const { return canvas && image && index >= 0; }
};

struct KisDocumentPathEditor::Drag
{
    enum Kind { None, Move, Handle, PullHandles, Segment, Marquee };
    Kind kind {None};
    KisImageWSP image;
    int index {-1};
    QList<KisImagePath> before;
    Components original;
    Components current;
    QSet<KnotRef> moving;            ///< knots a Move drag translates
    QPointF start;                   ///< image pixels
    QPointF startWidget;
    bool moved {false};
    bool commitAlways {false};       ///< the press already changed the path (Add Anchor Point)
    KUndo2MagicString commitText;
    // Handle
    KnotRef handleKnot {-1, -1};
    bool handleIsOut {true};
    bool keepSmooth {false};
    // Segment
    int segComponent {-1};
    int segIndex {-1};
    qreal segT {0.5};
    // Marquee
    KisImagePathSelection selectionBefore;
    bool additive {false};
    // a plain click on an already selected anchor narrows the selection to it on release
    KnotRef clickedKnot {-1, -1};
};

KisDocumentPathEditor::KisDocumentPathEditor()
    : m_drag(new Drag)
{
}

KisDocumentPathEditor::~KisDocumentPathEditor()
{
}

KisDocumentPathEditor::Context KisDocumentPathEditor::context(KoCanvasBase *canvasBase) const
{
    Context ctx;
    ctx.canvas = dynamic_cast<KisCanvas2 *>(canvasBase);
    if (!ctx.canvas) return ctx;
    ctx.image = ctx.canvas->image();
    if (!ctx.image) return ctx;
    const QString active = KisImagePathsNotifier::instance()->activePath(ctx.image.data());
    if (active.isEmpty()) return ctx;
    ctx.paths = KisImagePaths::paths(ctx.image);
    for (int i = 0; i < ctx.paths.size(); ++i) {
        if (ctx.paths[i].name == active) { ctx.index = i; break; }
    }
    if (ctx.index < 0) return ctx;
    ctx.components = KisImagePaths::components(ctx.paths[ctx.index].path);

    const QTransform t = ctx.canvas->coordinatesConverter()->imageToWidgetTransform();
    const QLineF unit = t.map(QLineF(0, 0, 1, 0));
    const qreal scale = qMax<qreal>(1e-6, unit.length());
    ctx.tolerance = HIT_RADIUS / scale;
    return ctx;
}

bool KisDocumentPathEditor::isActive(KoCanvasBase *canvas) const
{
    return context(canvas).isValid();
}

QPointF KisDocumentPathEditor::imagePoint(const Context &ctx, KoPointerEvent *event) const
{
    return ctx.canvas->coordinatesConverter()->documentToImage(event->point);
}

QPointF KisDocumentPathEditor::widgetPoint(const Context &ctx, KoPointerEvent *event) const
{
    return ctx.canvas->coordinatesConverter()->documentToWidget(event->point);
}

namespace {

KnotRef anchorAt(const Components &comps, const QPointF &p, qreal tol)
{
    KnotRef best(-1, -1);
    qreal bestDist = tol;
    for (int c = 0; c < comps.size(); ++c) {
        for (int k = 0; k < comps[c].knots.size(); ++k) {
            const qreal d = QLineF(comps[c].knots[k].anchor, p).length();
            if (d <= bestDist) { bestDist = d; best = KnotRef(c, k); }
        }
    }
    return best;
}

/// Direction points are only shown (and so only hit) on selected anchors
bool handleAt(const Components &comps, const QSet<KnotRef> &selected, const QPointF &p, qreal tol,
              KnotRef *knot, bool *isOut)
{
    qreal bestDist = tol;
    bool found = false;
    for (const KnotRef &ref : selected) {
        if (ref.first < 0 || ref.first >= comps.size()) continue;
        if (ref.second < 0 || ref.second >= comps[ref.first].knots.size()) continue;
        const KisImagePathKnot &k = comps[ref.first].knots[ref.second];
        const QPointF candidates[2] = {k.out, k.in};
        for (int i = 0; i < 2; ++i) {
            if (candidates[i] == k.anchor) continue;
            const qreal d = QLineF(candidates[i], p).length();
            if (d <= bestDist) {
                bestDist = d;
                *knot = ref;
                *isOut = (i == 0);
                found = true;
            }
        }
    }
    return found;
}

bool segmentAt(const Components &comps, const QPointF &p, qreal tol, int *component, int *segment, qreal *tOut)
{
    qreal bestDist = tol;
    bool found = false;
    for (int c = 0; c < comps.size(); ++c) {
        const KisImagePathComponent &comp = comps[c];
        for (int s = 0; s < segmentCount(comp); ++s) {
            const KisImagePathKnot &a = comp.knots[s];
            const KisImagePathKnot &b = comp.knots[(s + 1) % comp.knots.size()];
            constexpr int STEPS = 64;
            QPointF prev = a.anchor;
            for (int i = 1; i <= STEPS; ++i) {
                const qreal t = qreal(i) / STEPS;
                const QPointF cur = bezier(a.anchor, a.out, b.in, b.anchor, t);
                // distance from p to the chord prev..cur
                const QPointF d = cur - prev;
                const qreal len2 = d.x() * d.x() + d.y() * d.y();
                qreal u = len2 > 0 ? ((p - prev).x() * d.x() + (p - prev).y() * d.y()) / len2 : 0;
                u = qBound<qreal>(0, u, 1);
                const qreal dist = QLineF(prev + u * d, p).length();
                if (dist <= bestDist) {
                    bestDist = dist;
                    *component = c;
                    *segment = s;
                    *tOut = (i - 1 + u) / STEPS;
                    found = true;
                }
                prev = cur;
            }
        }
    }
    return found;
}

/// The component under @p p: on its outline, or inside it (open components count as closed)
int componentAt(const Components &comps, const QPointF &p, qreal tol)
{
    int c = -1, s = -1;
    qreal t = 0;
    if (segmentAt(comps, p, tol, &c, &s, &t)) return c;
    for (int i = comps.size() - 1; i >= 0; --i) {
        KisImagePathComponent closed = comps[i];
        closed.closed = true;
        QPainterPath shape = KisImagePaths::fromComponents({closed});
        shape.setFillRule(Qt::WindingFill);
        if (shape.contains(p)) return i;
    }
    return -1;
}

QSet<KnotRef> allKnots(const Components &comps, const QSet<int> &which)
{
    QSet<KnotRef> result;
    for (int c : which) {
        if (c < 0 || c >= comps.size()) continue;
        for (int k = 0; k < comps[c].knots.size(); ++k) result.insert(KnotRef(c, k));
    }
    return result;
}

} // namespace

void KisDocumentPathEditor::mousePress(KoCanvasBase *canvas, Mode mode, KoPointerEvent *event)
{
    event->accept();
    if (!(event->button() & Qt::LeftButton)) return;

    Context ctx = context(canvas);
    if (!ctx.isValid()) return;
    KisImagePathsNotifier *notifier = KisImagePathsNotifier::instance();
    KisImage *img = ctx.image.data();

    const QPointF p = imagePoint(ctx, event);
    const bool shift = event->modifiers() & Qt::ShiftModifier;
    const bool alt = event->modifiers() & Qt::AltModifier;
    KisImagePathSelection sel = notifier->selection(img);

    Drag &d = *m_drag;
    d = Drag();
    d.image = ctx.image;
    d.index = ctx.index;
    d.before = ctx.paths;
    d.original = ctx.components;
    d.current = ctx.components;
    d.start = p;
    d.startWidget = widgetPoint(ctx, event);

    auto startMove = [&](const QSet<KnotRef> &knots) {
        d.kind = Drag::Move;
        d.moving = knots;
    };
    auto commitNow = [&](const Components &comps, const KUndo2MagicString &text) {
        QList<KisImagePath> after = ctx.paths;
        after[ctx.index].path = KisImagePaths::fromComponents(comps);
        KisImagePaths::setPaths(ctx.image, ctx.paths, after, text);
    };

    if (mode == AddAnchorMode && anchorAt(ctx.components, p, ctx.tolerance).first < 0) {
        int c = -1, s = -1;
        qreal t = 0.5;
        if (segmentAt(ctx.components, p, ctx.tolerance, &c, &s, &t)) {
            Components comps = ctx.components;
            KisImagePathComponent &comp = comps[c];
            KisImagePathKnot &a = comp.knots[s];
            KisImagePathKnot &b = comp.knots[(s + 1) % comp.knots.size()];
            KisImagePathKnot added;
            if (a.out == a.anchor && b.in == b.anchor) {
                // a straight segment gets a corner point
                const QPointF at = a.anchor + t * (b.anchor - a.anchor);
                added = KisImagePathKnot{at, at, at};
            } else {
                // split the curve without changing its shape
                const QPointF p01 = a.anchor + t * (a.out - a.anchor);
                const QPointF p12 = a.out + t * (b.in - a.out);
                const QPointF p23 = b.in + t * (b.anchor - b.in);
                const QPointF p012 = p01 + t * (p12 - p01);
                const QPointF p123 = p12 + t * (p23 - p12);
                const QPointF p0123 = p012 + t * (p123 - p012);
                a.out = p01;
                b.in = p23;
                added = KisImagePathKnot{p012, p0123, p123};
            }
            comp.knots.insert(s + 1, added);
            const KnotRef ref(c, s + 1);
            KisImagePathSelection newSel;
            newSel.components = sel.components;
            newSel.components.insert(c);
            newSel.knots = {ref};
            notifier->setSelection(img, newSel);
            // the new point can be dragged straight away
            d.original = comps;
            d.current = comps;
            d.commitAlways = true;
            d.commitText = kundo2_i18n("Add Anchor Point");
            notifier->setPreview(img, KisImagePaths::fromComponents(comps));
            startMove({ref});
            return;
        }
    }

    if (mode == DeleteAnchorMode) {
        const KnotRef anchor = anchorAt(ctx.components, p, ctx.tolerance);
        if (anchor.first >= 0) {
            Components comps = ctx.components;
            comps[anchor.first].knots.removeAt(anchor.second);
            if (comps[anchor.first].knots.size() < 2) comps.removeAt(anchor.first);
            notifier->setSelection(img, KisImagePathSelection());
            commitNow(comps, kundo2_i18n("Delete Anchor Point"));
            return;
        }
    }

    if (mode == ConvertPointMode) {
        KnotRef handleKnot;
        bool isOut = true;
        if (handleAt(ctx.components, sel.knots, p, ctx.tolerance, &handleKnot, &isOut)) {
            // dragging one direction point turns a smooth point into a corner
            d.kind = Drag::Handle;
            d.handleKnot = handleKnot;
            d.handleIsOut = isOut;
            d.keepSmooth = false;
            return;
        }
        const KnotRef anchor = anchorAt(ctx.components, p, ctx.tolerance);
        if (anchor.first >= 0) {
            KisImagePathSelection newSel;
            newSel.components = sel.components;
            newSel.components.insert(anchor.first);
            newSel.knots = {anchor};
            notifier->setSelection(img, newSel);
            const KisImagePathKnot &k = ctx.components[anchor.first].knots[anchor.second];
            if (k.in != k.anchor || k.out != k.anchor) {
                // click: retract the direction lines, making a corner point
                Components comps = ctx.components;
                KisImagePathKnot &kk = comps[anchor.first].knots[anchor.second];
                kk.in = kk.anchor;
                kk.out = kk.anchor;
                commitNow(comps, kundo2_i18n("Convert Point"));
                return;
            }
            // drag from a corner point: pull out smooth direction lines
            d.kind = Drag::PullHandles;
            d.handleKnot = anchor;
            return;
        }
    }


    if (mode == ComponentMode || alt) {
        const int hit = componentAt(ctx.components, p, ctx.tolerance);
        if (hit >= 0) {
            if (shift && sel.components.contains(hit)) {
                sel.components.remove(hit);
            } else if (shift) {
                sel.components.insert(hit);
            } else if (!sel.components.contains(hit) || mode == DirectMode) {
                sel.components = {hit};
            }
            sel.knots = allKnots(ctx.components, sel.components);
            notifier->setSelection(img, sel);
            if (sel.components.contains(hit)) startMove(sel.knots);
            return;
        }
    } else {
        KnotRef handleKnot;
        bool isOut = true;
        if (handleAt(ctx.components, sel.knots, p, ctx.tolerance, &handleKnot, &isOut)) {
            d.kind = Drag::Handle;
            d.handleKnot = handleKnot;
            d.handleIsOut = isOut;
            d.keepSmooth = isSmooth(ctx.components[handleKnot.first].knots[handleKnot.second]);
            return;
        }

        const KnotRef anchor = anchorAt(ctx.components, p, ctx.tolerance);
        if (anchor.first >= 0) {
            sel.components.insert(anchor.first);
            if (shift) {
                if (sel.knots.contains(anchor)) sel.knots.remove(anchor);
                else sel.knots.insert(anchor);
            } else if (!sel.knots.contains(anchor)) {
                sel.knots = {anchor};
            } else {
                d.clickedKnot = anchor;
            }
            notifier->setSelection(img, sel);
            if (sel.knots.contains(anchor)) startMove(sel.knots);
            return;
        }

        int c = -1, s = -1;
        qreal t = 0.5;
        if (segmentAt(ctx.components, p, ctx.tolerance, &c, &s, &t)) {
            if (!shift) sel.knots.clear();
            sel.components.insert(c);
            notifier->setSelection(img, sel);
            const KisImagePathComponent &comp = ctx.components[c];
            const int a = s;
            const int b = (s + 1) % comp.knots.size();
            const bool straight = comp.knots[a].out == comp.knots[a].anchor
                && comp.knots[b].in == comp.knots[b].anchor;
            if (straight) {
                startMove({KnotRef(c, a), KnotRef(c, b)});
            } else {
                d.kind = Drag::Segment;
                d.segComponent = c;
                d.segIndex = s;
                d.segT = qBound<qreal>(0.01, t, 0.99);
            }
            return;
        }
    }

    // empty canvas: marquee; a plain click deselects
    d.kind = Drag::Marquee;
    d.additive = shift;
    d.selectionBefore = shift ? sel : KisImagePathSelection();
    if (!shift) notifier->setSelection(img, KisImagePathSelection());
}

void KisDocumentPathEditor::mouseMove(KoCanvasBase *canvas, Mode mode, KoPointerEvent *event)
{
    event->accept();
    Drag &d = *m_drag;
    if (d.kind == Drag::None) return;
    Context ctx = context(canvas);
    if (!ctx.isValid() || ctx.image != d.image.toStrongRef() || ctx.index != d.index) {
        cancel();
        return;
    }
    KisImagePathsNotifier *notifier = KisImagePathsNotifier::instance();
    KisImage *img = ctx.image.data();

    const QPointF p = imagePoint(ctx, event);
    if (!d.moved) {
        if (QLineF(widgetPoint(ctx, event), d.startWidget).length() < DRAG_START) return;
        d.moved = true;
    }
    const bool shift = event->modifiers() & Qt::ShiftModifier;
    const bool alt = event->modifiers() & Qt::AltModifier;
    QPointF delta = p - d.start;
    if (shift) delta = constrained(delta);

    d.current = d.original;
    switch (d.kind) {
    case Drag::Move:
        for (const KnotRef &ref : d.moving) {
            if (ref.first < d.current.size() && ref.second < d.current[ref.first].knots.size()) {
                translate(d.current[ref.first].knots[ref.second], delta);
            }
        }
        break;
    case Drag::Handle: {
        KisImagePathKnot &k = d.current[d.handleKnot.first].knots[d.handleKnot.second];
        QPointF offset = p - k.anchor;
        if (shift) offset = constrained(offset);
        QPointF &moved = d.handleIsOut ? k.out : k.in;
        QPointF &other = d.handleIsOut ? k.in : k.out;
        moved = k.anchor + offset;
        if (d.keepSmooth && !alt) {
            // the other direction line turns with it and keeps its length
            const qreal otherLength = QLineF(k.anchor, other).length();
            const qreal len = std::hypot(offset.x(), offset.y());
            if (len > 1e-6) other = k.anchor - offset / len * otherLength;
        }
        break;
    }
    case Drag::PullHandles: {
        KisImagePathKnot &k = d.current[d.handleKnot.first].knots[d.handleKnot.second];
        QPointF offset = p - k.anchor;
        if (shift) offset = constrained(offset);
        k.out = k.anchor + offset;
        k.in = k.anchor - offset;
        break;
    }
    case Drag::Segment: {
        // bend the curve so the grabbed point follows the pointer
        KisImagePathComponent &comp = d.current[d.segComponent];
        KisImagePathKnot &a = comp.knots[d.segIndex];
        KisImagePathKnot &b = comp.knots[(d.segIndex + 1) % comp.knots.size()];
        const qreal t = d.segT;
        qreal w;
        if (t <= 1.0 / 6.0) w = 0;
        else if (t <= 0.5) w = std::pow(6 * t - 1, 3) / 2;
        else if (t <= 5.0 / 6.0) w = (1 - std::pow(6 * (1 - t) - 1, 3)) / 2 + 0.5;
        else w = 1;
        const QPointF offset0 = (1 - w) / (3 * t * (1 - t) * (1 - t)) * delta;
        const QPointF offset1 = w / (3 * t * t * (1 - t)) * delta;
        a.out += offset0;
        b.in += offset1;
        break;
    }
    case Drag::Marquee: {
        const QRectF rect = QRectF(d.start, p).normalized();
        notifier->setMarquee(img, rect);
        KisImagePathSelection sel = d.selectionBefore;
        for (int c = 0; c < d.original.size(); ++c) {
            for (int k = 0; k < d.original[c].knots.size(); ++k) {
                if (!rect.contains(d.original[c].knots[k].anchor)) continue;
                sel.components.insert(c);
                if (mode != ComponentMode) sel.knots.insert(KnotRef(c, k));
            }
        }
        if (mode == ComponentMode) sel.knots = allKnots(d.original, sel.components);
        notifier->setSelection(img, sel);
        return;
    }
    case Drag::None:
        return;
    }
    notifier->setPreview(img, KisImagePaths::fromComponents(d.current));
}

void KisDocumentPathEditor::mouseRelease(KoCanvasBase *canvas, Mode mode, KoPointerEvent *event)
{
    event->accept();
    Drag &d = *m_drag;
    if (d.kind == Drag::None) return;
    KisImageSP image = d.image.toStrongRef();
    KisImagePathsNotifier *notifier = KisImagePathsNotifier::instance();
    if (!image) { cancel(); return; }
    KisImage *img = image.data();
    Q_UNUSED(canvas);

    if (d.kind == Drag::Marquee) {
        notifier->setMarquee(img, QRectF());
    } else if (d.moved || d.commitAlways) {
        QList<KisImagePath> after = d.before;
        if (d.index >= 0 && d.index < after.size()) {
            after[d.index].path = KisImagePaths::fromComponents(d.current);
            const KUndo2MagicString text =
                !d.commitText.isEmpty() ? d.commitText
                : d.kind == Drag::PullHandles ? kundo2_i18n("Convert Point")
                : d.kind == Drag::Handle ? kundo2_i18n("Drag Direction Point")
                : d.kind == Drag::Segment ? kundo2_i18n("Drag Curve Segment")
                : mode == ComponentMode ? kundo2_i18n("Drag Path")
                : kundo2_i18n("Drag Anchor Points");
            KisImagePaths::setPaths(image, d.before, after, text);
        }
    } else if (d.clickedKnot.first >= 0) {
        KisImagePathSelection sel = notifier->selection(img);
        sel.knots = {d.clickedKnot};
        notifier->setSelection(img, sel);
    }
    notifier->clearPreview(img);
    *m_drag = Drag();
}

bool KisDocumentPathEditor::keyPress(KoCanvasBase *canvas, Mode mode, QKeyEvent *event)
{
    Q_UNUSED(mode);
    if (event->key() == Qt::Key_Escape && m_drag->kind != Drag::None) {
        cancel();
        return true;
    }

    QPointF step;
    const qreal amount = (event->modifiers() & Qt::ShiftModifier) ? 10 : 1;
    switch (event->key()) {
    case Qt::Key_Left:  step = QPointF(-amount, 0); break;
    case Qt::Key_Right: step = QPointF(amount, 0); break;
    case Qt::Key_Up:    step = QPointF(0, -amount); break;
    case Qt::Key_Down:  step = QPointF(0, amount); break;
    default: return false;
    }
    if (m_drag->kind != Drag::None) return true;

    Context ctx = context(canvas);
    if (!ctx.isValid()) return false;
    const KisImagePathSelection sel = KisImagePathsNotifier::instance()->selection(ctx.image.data());
    if (sel.knots.isEmpty()) return false;

    Components comps = ctx.components;
    for (const KnotRef &ref : sel.knots) {
        if (ref.first < comps.size() && ref.second < comps[ref.first].knots.size()) {
            translate(comps[ref.first].knots[ref.second], step);
        }
    }
    QList<KisImagePath> after = ctx.paths;
    after[ctx.index].path = KisImagePaths::fromComponents(comps);
    KisImagePaths::setPaths(ctx.image, ctx.paths, after, kundo2_i18n("Nudge"));
    return true;
}

bool KisDocumentPathEditor::deleteSelection(KoCanvasBase *canvas, Mode mode)
{
    Context ctx = context(canvas);
    if (!ctx.isValid()) return false;
    KisImagePathsNotifier *notifier = KisImagePathsNotifier::instance();
    const KisImagePathSelection sel = notifier->selection(ctx.image.data());
    if (sel.isEmpty()) return false;

    Components result;
    if (mode == ComponentMode) {
        for (int c = 0; c < ctx.components.size(); ++c) {
            if (!sel.components.contains(c)) result << ctx.components[c];
        }
    } else {
        if (sel.knots.isEmpty()) return false;
        // removing anchors removes their segments; what is left of a
        // component stays as open pieces, like the classic editor
        for (int c = 0; c < ctx.components.size(); ++c) {
            const KisImagePathComponent &comp = ctx.components[c];
            const int n = comp.knots.size();
            QVector<bool> gone(n, false);
            int goneCount = 0;
            for (int k = 0; k < n; ++k) {
                gone[k] = sel.knots.contains(KnotRef(c, k));
                goneCount += gone[k];
            }
            if (goneCount == 0) { result << comp; continue; }
            if (goneCount == n) continue;

            // walk from just after a deleted knot so wrap-around runs stay whole
            int start = 0;
            if (comp.closed) {
                for (int k = 0; k < n; ++k) if (gone[k]) { start = (k + 1) % n; break; }
            }
            KisImagePathComponent piece;
            auto flush = [&]() {
                if (piece.knots.size() >= 2) {
                    piece.knots.first().in = piece.knots.first().anchor;
                    piece.knots.last().out = piece.knots.last().anchor;
                    result << piece;
                }
                piece = KisImagePathComponent();
            };
            for (int i = 0; i < n; ++i) {
                const int k = comp.closed ? (start + i) % n : i;
                if (gone[k]) flush();
                else piece.knots << comp.knots[k];
            }
            flush();
        }
    }

    QList<KisImagePath> after = ctx.paths;
    after[ctx.index].path = KisImagePaths::fromComponents(result);
    notifier->setSelection(ctx.image.data(), KisImagePathSelection());
    KisImagePaths::setPaths(ctx.image, ctx.paths, after,
                            mode == ComponentMode ? kundo2_i18n("Delete Path Components")
                                                  : kundo2_i18n("Delete Anchor Points"));
    return true;
}

int KisDocumentPathEditor::penAutoMode(KoCanvasBase *canvas, KoPointerEvent *event) const
{
    Context ctx = context(canvas);
    if (!ctx.isValid()) return -1;
    const QPointF p = imagePoint(ctx, event);
    const KnotRef anchor = anchorAt(ctx.components, p, ctx.tolerance);
    if (anchor.first >= 0) {
        const KisImagePathComponent &comp = ctx.components[anchor.first];
        const bool endPoint = !comp.closed && (anchor.second == 0 || anchor.second == comp.knots.size() - 1);
        return endPoint ? -1 : int(DeleteAnchorMode);
    }
    int c = -1, s = -1;
    qreal t = 0;
    if (segmentAt(ctx.components, p, ctx.tolerance, &c, &s, &t)) return int(AddAnchorMode);
    return -1;
}

void KisDocumentPathEditor::deactivate(KoCanvasBase *canvas)
{
    Q_UNUSED(canvas);
    cancel();
}

void KisDocumentPathEditor::cancel()
{
    if (KisImageSP image = m_drag->image.toStrongRef()) {
        KisImagePathsNotifier *notifier = KisImagePathsNotifier::instance();
        notifier->clearPreview(image.data());
        notifier->setMarquee(image.data(), QRectF());
    }
    *m_drag = Drag();
}

namespace {
struct Installer {
    Installer() { KoDocumentPathHook::setInstance(new KisDocumentPathEditor()); }
};
Installer s_installer;
}
