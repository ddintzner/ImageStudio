/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisPaintSymmetryDocument.h"

#include <QVariant>
#include <klocalizedstring.h>
#include <kundo2magicstring.h>

#include <KisImagePaths.h>
#include <kis_image.h>

#include <algorithm>

namespace {

int indexOf(const QList<KisImagePath> &paths, const QString &name)
{
    if (name.isEmpty()) return -1;
    for (int i = 0; i < paths.size(); ++i) {
        if (paths[i].name == name) return i;
    }
    return -1;
}

KisPaintSymmetry symmetryOf(KisImageSP image, const KisImagePath &path)
{
    const QSizeF canvas = image->size();
    if (!path.symmetry.isEmpty()) {
        KisPaintSymmetry s = KisPaintSymmetry::fromString(path.symmetry);
        if (s.kind() == KisPaintSymmetry::CustomPath) {
            // a drawn path mirrors across its current shape, so editing it with the Pen tool counts
            return KisPaintSymmetry::fromPath(path.path, canvas, s.components());
        }
        if (s.isOn()) return s;
    }
    if (path.path.isEmpty()) return KisPaintSymmetry();
    return KisPaintSymmetry::fromPath(path.path, canvas);
}

} // namespace

KisPaintSymmetry KisPaintSymmetryDocument::forPath(KisImageSP image, const QString &pathName)
{
    if (!image) return KisPaintSymmetry();
    const QList<KisImagePath> paths = KisImagePaths::paths(image);
    const int i = indexOf(paths, pathName);
    return i >= 0 ? symmetryOf(image, paths[i]) : KisPaintSymmetry();
}

KisPaintSymmetry KisPaintSymmetryDocument::active(KisImageSP image)
{
    if (!image) return KisPaintSymmetry();
    return forPath(image, KisImagePaths::symmetryState(image).active);
}

bool KisPaintSymmetryDocument::isHidden(KisImageSP image)
{
    return image && KisImagePaths::symmetryState(image).hidden;
}

QString KisPaintSymmetryDocument::activeName(KisImageSP image)
{
    if (!image) return QString();
    const KisImageSymmetryState state = KisImagePaths::symmetryState(image);
    return indexOf(KisImagePaths::paths(image), state.active) >= 0 ? state.active : QString();
}

bool KisPaintSymmetryDocument::hasLastUsed(KisImageSP image)
{
    if (!image) return false;
    const KisImageSymmetryState state = KisImagePaths::symmetryState(image);
    return !state.last.isEmpty() && state.last != state.active
        && indexOf(KisImagePaths::paths(image), state.last) >= 0;
}

QString KisPaintSymmetryDocument::create(KisImageSP image, KisPaintSymmetry::Kind kind, int segments)
{
    if (!image || kind == KisPaintSymmetry::Off || kind == KisPaintSymmetry::CustomPath) return QString();
    QList<KisImagePath> paths = KisImagePaths::paths(image);
    const KisPaintSymmetry s = KisPaintSymmetry::preset(kind, image->size(), segments);

    KisImagePath path;
    path.name = KisImagePaths::nextPathName(paths, KisPaintSymmetry::kindName(kind));
    path.path = s.clippedGuide(QRectF(QPointF(), QSizeF(image->size())));
    path.symmetry = s.toString();
    paths.append(path);

    KisImageSymmetryState state = KisImagePaths::symmetryState(image);
    if (!state.active.isEmpty()) state.last = state.active;
    state.active = path.name;
    state.hidden = false;
    KisImagePaths::setPathsAndSymmetry(image, paths, state, kundo2_i18n("New Symmetry"));
    return path.name;
}

void KisPaintSymmetryDocument::makeActive(KisImageSP image, const QString &pathName)
{
    if (!image) return;
    QList<KisImagePath> paths = KisImagePaths::paths(image);
    const int i = indexOf(paths, pathName);
    if (i < 0 || paths[i].path.isEmpty()) return;
    const KisPaintSymmetry existing = KisPaintSymmetry::fromString(paths[i].symmetry);
    if (paths[i].symmetry.isEmpty() || existing.kind() == KisPaintSymmetry::CustomPath) {
        // a path drawn as several lines mirrors across the lines picked with
        // the Path Selection tool; with none picked, each stroke uses the nearest
        QVector<int> picked;
        KisImagePathsNotifier *notifier = KisImagePathsNotifier::instance();
        if (notifier->activePath(image.data()) == pathName) {
            const QList<int> sel = notifier->selection(image.data()).components.values();
            for (int c : sel) picked << c;
            std::sort(picked.begin(), picked.end());
        }
        KisPaintSymmetry s = KisPaintSymmetry::fromPath(paths[i].path, image->size(), picked);
        paths[i].symmetry = s.toString();
    }
    KisImageSymmetryState state = KisImagePaths::symmetryState(image);
    if (state.active == pathName && !state.hidden && paths == KisImagePaths::paths(image)) return;
    if (!state.active.isEmpty() && state.active != pathName) state.last = state.active;
    state.active = pathName;
    state.hidden = false;
    KisImagePaths::setPathsAndSymmetry(image, paths, state, kundo2_i18n("Make Symmetry Path"));
}

void KisPaintSymmetryDocument::turnOff(KisImageSP image)
{
    if (!image) return;
    KisImageSymmetryState state = KisImagePaths::symmetryState(image);
    if (state.active.isEmpty()) return;
    state.last = state.active;
    state.active.clear();
    KisImagePaths::setPathsAndSymmetry(image, KisImagePaths::paths(image), state, kundo2_i18n("Symmetry Off"));
}

void KisPaintSymmetryDocument::useLast(KisImageSP image)
{
    if (!hasLastUsed(image)) return;
    KisImageSymmetryState state = KisImagePaths::symmetryState(image);
    std::swap(state.active, state.last);
    if (state.last.isEmpty()) state.last = state.active;
    state.hidden = false;
    KisImagePaths::setPathsAndSymmetry(image, KisImagePaths::paths(image), state, kundo2_i18n("Last Used Symmetry"));
}

void KisPaintSymmetryDocument::setHidden(KisImageSP image, bool hidden)
{
    if (!image) return;
    KisImageSymmetryState state = KisImagePaths::symmetryState(image);
    if (state.hidden == hidden) return;
    state.hidden = hidden;
    // showing or hiding a guide is not an edit: no undo step, like Photoshop
    KisImagePaths::setPathsAndSymmetry(image, KisImagePaths::paths(image), state, KUndo2MagicString());
}

void KisPaintSymmetryDocument::commitTransform(KisImageSP image, const KisPaintSymmetry &symmetry)
{
    if (!image) return;
    QList<KisImagePath> paths = KisImagePaths::paths(image);
    const KisImageSymmetryState state = KisImagePaths::symmetryState(image);
    const int i = indexOf(paths, state.active);
    if (i < 0) return;
    if (symmetry.kind() == KisPaintSymmetry::CustomPath) {
        paths[i].path = symmetry.customPath();
    } else {
        paths[i].path = symmetry.clippedGuide(QRectF(QPointF(), QSizeF(image->size())));
    }
    paths[i].symmetry = symmetry.toString();
    KisImagePaths::setPathsAndSymmetry(image, paths, state, kundo2_i18n("Transform Symmetry"));
}
