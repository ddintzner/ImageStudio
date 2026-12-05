/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisImagePaths.h"

#include <QBuffer>
#include <QDataStream>
#include <QPointer>
#include <QRegularExpression>

#include <klocalizedstring.h>
#include <kundo2command.h>

#include "kis_annotation.h"
#include "kis_image.h"
#include "kis_post_execution_undo_adapter.h"

const QString KisImagePaths::annotationPrefix = QStringLiteral("imagestudio-path-");

namespace {
// kept apart from "imagestudio-path-" so the path list and the PSD saver never see them
const QString SymmetryPrefix = QStringLiteral("imagestudio-symmetry-");
const QString SymmetryStateType = QStringLiteral("imagestudio-symmetrystate");
}

namespace {

enum Selector : quint16 {
    ClosedLength = 0,
    ClosedLinked = 1,
    ClosedUnlinked = 2,
    OpenLength = 3,
    OpenLinked = 4,
    OpenUnlinked = 5,
    FillRule = 6,
    Clipboard = 7,
    InitialFill = 8,
};

using Knot = KisImagePathKnot;

qint32 toFixed(qreal fraction)
{
    return qint32(qRound64(fraction * (1 << 24)));
}

qreal fromFixed(qint32 v)
{
    return qreal(v) / (1 << 24);
}

void writeZeros(QDataStream &s, int bytes)
{
    for (int i = 0; i < bytes; ++i) s << quint8(0);
}

void writePoint(QDataStream &s, const QPointF &p, const QSize &size)
{
    // PSD stores the vertical component first, as fractions of the image size
    s << toFixed(p.y() / qMax(1, size.height())) << toFixed(p.x() / qMax(1, size.width()));
}

QPointF readPoint(QDataStream &s, const QSize &size)
{
    qint32 y = 0, x = 0;
    s >> y >> x;
    return QPointF(fromFixed(x) * size.width(), fromFixed(y) * size.height());
}

QList<QPair<QList<Knot>, bool>> subpathsOf(const QPainterPath &path)
{
    QList<QPair<QList<Knot>, bool>> result;
    QList<Knot> knots;

    auto finish = [&]() {
        if (knots.isEmpty()) return;
        bool closed = false;
        if (knots.size() > 2) {
            const QPointF d = knots.first().anchor - knots.last().anchor;
            if (qAbs(d.x()) < 1e-6 && qAbs(d.y()) < 1e-6) {
                knots.first().in = knots.last().in;
                knots.removeLast();
                closed = true;
            }
        }
        result.append(qMakePair(knots, closed));
        knots.clear();
    };

    for (int i = 0; i < path.elementCount(); ++i) {
        const QPainterPath::Element e = path.elementAt(i);
        const QPointF p(e.x, e.y);
        if (e.type == QPainterPath::MoveToElement) {
            finish();
            knots.append(Knot{p, p, p});
        } else if (e.type == QPainterPath::LineToElement) {
            if (knots.isEmpty()) knots.append(Knot{p, p, p});
            else knots.append(Knot{p, p, p});
        } else if (e.type == QPainterPath::CurveToElement && i + 2 < path.elementCount()) {
            const QPainterPath::Element c2 = path.elementAt(i + 1);
            const QPainterPath::Element end = path.elementAt(i + 2);
            if (!knots.isEmpty()) knots.last().out = p;
            const QPointF a(end.x, end.y);
            knots.append(Knot{QPointF(c2.x, c2.y), a, a});
            i += 2;
        }
    }
    finish();
    return result;
}

void notifyLater(KisImageSP image, bool symmetry)
{
    QPointer<KisImagePathsNotifier> notifier = KisImagePathsNotifier::instance();
    KisImage *raw = image.data();
    QMetaObject::invokeMethod(notifier, [notifier, raw, symmetry]() {
        if (!notifier) return;
        notifier->notify(raw);
        if (symmetry) Q_EMIT notifier->symmetryChanged(raw);
    }, Qt::QueuedConnection);
}

void applyPaths(KisImageSP image, const QList<KisImagePath> &paths)
{
    QStringList stale;
    for (vKisAnnotationSP_it it = image->beginAnnotations(); it != image->endAnnotations(); ++it) {
        if (*it && ((*it)->type().startsWith(KisImagePaths::annotationPrefix)
                    || (*it)->type().startsWith(SymmetryPrefix))) {
            stale << (*it)->type();
        }
    }
    Q_FOREACH (const QString &type, stale) {
        image->removeAnnotation(type);
    }

    int n = 0;
    Q_FOREACH (const KisImagePath &p, paths) {
        const QString suffix = p.isWorkPath ? QStringLiteral("work") : QString::number(n++).rightJustified(4, '0');
        image->addAnnotation(new KisAnnotation(KisImagePaths::annotationPrefix + suffix, p.name,
                                               KisImagePaths::toPsdPathRecords(p.path, image->size())));
        if (!p.symmetry.isEmpty()) {
            image->addAnnotation(new KisAnnotation(SymmetryPrefix + suffix, p.name, p.symmetry.toUtf8()));
        }
    }

    notifyLater(image, true);
}

void applySymmetryState(KisImageSP image, const KisImageSymmetryState &state)
{
    image->removeAnnotation(SymmetryStateType);
    const QString text = QStringLiteral("active=") + state.active
        + QStringLiteral("\nlast=") + state.last
        + QStringLiteral("\nhidden=") + (state.hidden ? QStringLiteral("1") : QStringLiteral("0"));
    image->addAnnotation(new KisAnnotation(SymmetryStateType, QStringLiteral("Paint symmetry"), text.toUtf8()));
    notifyLater(image, true);
}

class SetPathsCommand : public KUndo2Command
{
public:
    SetPathsCommand(KisImageSP image, const QList<KisImagePath> &before,
                    const QList<KisImagePath> &after, const KUndo2MagicString &text)
        : KUndo2Command(text), m_image(image), m_before(before), m_after(after) {}

    void setStates(const KisImageSymmetryState &before, const KisImageSymmetryState &after) {
        m_hasStates = true;
        m_stateBefore = before;
        m_stateAfter = after;
    }

    void redo() override {
        if (KisImageSP image = m_image.toStrongRef()) {
            applyPaths(image, m_after);
            if (m_hasStates) applySymmetryState(image, m_stateAfter);
        }
    }
    void undo() override {
        if (KisImageSP image = m_image.toStrongRef()) {
            applyPaths(image, m_before);
            if (m_hasStates) applySymmetryState(image, m_stateBefore);
        }
    }

private:
    KisImageWSP m_image;
    QList<KisImagePath> m_before, m_after;
    bool m_hasStates {false};
    KisImageSymmetryState m_stateBefore, m_stateAfter;
};

} // namespace

QList<KisImagePath> KisImagePaths::paths(KisImageSP image)
{
    QList<KisImagePath> work, saved;
    if (!image) return saved;
    QMap<QString, KisImagePath> ordered;
    for (vKisAnnotationSP_it it = image->beginAnnotations(); it != image->endAnnotations(); ++it) {
        KisAnnotationSP a = *it;
        if (!a || !a->type().startsWith(annotationPrefix)) continue;
        KisImagePath p;
        p.name = a->description();
        p.path = fromPsdPathRecords(a->annotation(), image->size());
        p.isWorkPath = a->type() == annotationPrefix + QStringLiteral("work");
        KisAnnotationSP sym = image->annotation(SymmetryPrefix + a->type().mid(annotationPrefix.size()));
        if (sym) p.symmetry = QString::fromUtf8(sym->annotation());
        if (p.isWorkPath) work << p;
        else ordered.insert(a->type(), p);
    }
    return work + ordered.values();
}

void KisImagePaths::setPaths(KisImageSP image, const QList<KisImagePath> &paths, const KUndo2MagicString &undoText)
{
    if (!image) return;
    setPaths(image, KisImagePaths::paths(image), paths, undoText);
}

void KisImagePaths::setPaths(KisImageSP image, const QList<KisImagePath> &before,
                             const QList<KisImagePath> &paths, const KUndo2MagicString &undoText)
{
    if (!image) return;
    if (undoText.isEmpty()) {
        applyPaths(image, paths);
        return;
    }
    KUndo2CommandSP cmd(new SetPathsCommand(image, before, paths, undoText));
    cmd->redo();
    image->postExecutionUndoAdapter()->addCommand(cmd);
}

QByteArray KisImagePaths::toPsdPathRecords(const QPainterPath &path, const QSize &imageSize)
{
    QByteArray data;
    QBuffer buf(&data);
    buf.open(QIODevice::WriteOnly);
    QDataStream s(&buf);
    s.setByteOrder(QDataStream::BigEndian);

    s << quint16(FillRule);
    writeZeros(s, 24);
    s << quint16(InitialFill) << quint16(0);
    writeZeros(s, 22);

    for (const auto &sub : subpathsOf(path)) {
        const QList<Knot> &knots = sub.first;
        const bool closed = sub.second;
        s << quint16(closed ? ClosedLength : OpenLength) << quint16(knots.size());
        writeZeros(s, 22);
        for (const Knot &k : knots) {
            s << quint16(closed ? ClosedUnlinked : OpenUnlinked);
            writePoint(s, k.in, imageSize);
            writePoint(s, k.anchor, imageSize);
            writePoint(s, k.out, imageSize);
        }
    }
    return data;
}

QPainterPath KisImagePaths::fromPsdPathRecords(const QByteArray &records, const QSize &imageSize)
{
    QPainterPath path;
    QDataStream s(records);
    s.setByteOrder(QDataStream::BigEndian);

    QList<Knot> knots;
    int expected = 0;
    bool closed = false;

    auto flush = [&]() {
        if (knots.isEmpty()) return;
        path.moveTo(knots[0].anchor);
        auto segment = [&](const Knot &a, const Knot &b) {
            if (a.out == a.anchor && b.in == b.anchor) path.lineTo(b.anchor);
            else path.cubicTo(a.out, b.in, b.anchor);
        };
        for (int i = 1; i < knots.size(); ++i) segment(knots[i - 1], knots[i]);
        if (closed) {
            segment(knots.last(), knots.first());
            path.closeSubpath();
        }
        knots.clear();
    };

    while (records.size() - s.device()->pos() >= 26) {
        quint16 selector = 0;
        s >> selector;
        if (selector == ClosedLength || selector == OpenLength) {
            flush();
            quint16 count = 0;
            s >> count;
            expected = count;
            closed = selector == ClosedLength;
            s.skipRawData(22);
        } else if (selector == ClosedLinked || selector == ClosedUnlinked
                   || selector == OpenLinked || selector == OpenUnlinked) {
            Knot k;
            k.in = readPoint(s, imageSize);
            k.anchor = readPoint(s, imageSize);
            k.out = readPoint(s, imageSize);
            if (expected > 0) {
                knots.append(k);
                if (--expected == 0) flush();
            }
        } else {
            s.skipRawData(24);
        }
    }
    flush();
    return path;
}

QList<KisImagePathComponent> KisImagePaths::components(const QPainterPath &path)
{
    QList<KisImagePathComponent> result;
    for (const auto &sub : subpathsOf(path)) {
        KisImagePathComponent c;
        c.knots = sub.first;
        c.closed = sub.second;
        result << c;
    }
    return result;
}

QPainterPath KisImagePaths::fromComponents(const QList<KisImagePathComponent> &components)
{
    QPainterPath path;
    auto segment = [&](const Knot &a, const Knot &b) {
        if (a.out == a.anchor && b.in == b.anchor) path.lineTo(b.anchor);
        else path.cubicTo(a.out, b.in, b.anchor);
    };
    for (const KisImagePathComponent &c : components) {
        if (c.knots.isEmpty()) continue;
        path.moveTo(c.knots.first().anchor);
        for (int i = 1; i < c.knots.size(); ++i) segment(c.knots[i - 1], c.knots[i]);
        if (c.closed && c.knots.size() > 1) {
            segment(c.knots.last(), c.knots.first());
            path.closeSubpath();
        }
    }
    return path;
}

QString KisImagePaths::nextPathName(const QList<KisImagePath> &existing, const QString &base)
{
    int n = 1;
    QStringList names;
    for (const KisImagePath &p : existing) names << p.name;
    while (names.contains(base + QLatin1Char(' ') + QString::number(n))) ++n;
    return base + QLatin1Char(' ') + QString::number(n);
}

KisImageSymmetryState KisImagePaths::symmetryState(KisImageSP image)
{
    KisImageSymmetryState state;
    if (!image) return state;
    KisAnnotationSP a = image->annotation(SymmetryStateType);
    if (!a) return state;
    const QStringList lines = QString::fromUtf8(a->annotation()).split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        if (line.startsWith(QLatin1String("active="))) state.active = line.mid(7);
        else if (line.startsWith(QLatin1String("last="))) state.last = line.mid(5);
        else if (line.startsWith(QLatin1String("hidden="))) state.hidden = line.mid(7) == QLatin1String("1");
    }
    return state;
}

void KisImagePaths::setPathsAndSymmetry(KisImageSP image, const QList<KisImagePath> &paths,
                                        const KisImageSymmetryState &state,
                                        const KUndo2MagicString &undoText)
{
    if (!image) return;
    const QList<KisImagePath> before = KisImagePaths::paths(image);
    const KisImageSymmetryState stateBefore = symmetryState(image);
    if (undoText.isEmpty()) {
        applyPaths(image, paths);
        applySymmetryState(image, state);
        return;
    }
    SetPathsCommand *raw = new SetPathsCommand(image, before, paths, undoText);
    raw->setStates(stateBefore, state);
    KUndo2CommandSP cmd(raw);
    cmd->redo();
    image->postExecutionUndoAdapter()->addCommand(cmd);
}

QString KisImagePaths::nextPathName(const QList<KisImagePath> &existing)
{
    int n = 1;
    QStringList names;
    for (const KisImagePath &p : existing) names << p.name;
    while (names.contains(i18n("Path %1", n))) ++n;
    return i18n("Path %1", n);
}

void KisImagePathsNotifier::setActivePath(const KisImage *image, const QString &name)
{
    if (m_active.value(image) == name && m_active.contains(image)) return;
    m_active.insert(image, name);
    // a different path: its points start unselected
    m_selection.remove(image);
    m_preview.remove(image);
    Q_EMIT selectionChanged(const_cast<KisImage *>(image));
}

void KisImagePathsNotifier::setSelection(const KisImage *image, const KisImagePathSelection &selection)
{
    if (m_selection.value(image) == selection) return;
    if (selection.isEmpty()) m_selection.remove(image);
    else m_selection.insert(image, selection);
    Q_EMIT selectionChanged(const_cast<KisImage *>(image));
}

void KisImagePathsNotifier::setPreview(const KisImage *image, const QPainterPath &path)
{
    m_preview.insert(image, path);
    Q_EMIT selectionChanged(const_cast<KisImage *>(image));
}

void KisImagePathsNotifier::clearPreview(const KisImage *image)
{
    if (m_preview.remove(image)) Q_EMIT selectionChanged(const_cast<KisImage *>(image));
}

void KisImagePathsNotifier::setMarquee(const KisImage *image, const QRectF &rect)
{
    if (m_marquee.value(image) == rect) return;
    if (rect.isNull()) m_marquee.remove(image);
    else m_marquee.insert(image, rect);
    Q_EMIT selectionChanged(const_cast<KisImage *>(image));
}

void KisImagePathsNotifier::forget(const KisImage *image)
{
    m_marquee.remove(image);
    m_active.remove(image);
    m_selection.remove(image);
    m_preview.remove(image);
}

KisImagePathsNotifier *KisImagePathsNotifier::instance()
{
    static KisImagePathsNotifier *s_instance = new KisImagePathsNotifier();
    return s_instance;
}
