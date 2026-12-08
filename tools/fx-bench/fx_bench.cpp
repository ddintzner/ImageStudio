/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

/**
 * fx_bench: the CI speed test's photo case without the GUI, for measuring
 * layer-effect rendering in minutes on Linux (see README.md).
 *
 * A photo layer, a copy of it with an elliptical transparency mask and the
 * speed test's five large effects (Drop Shadow, Inner Shadow, Outer Glow,
 * Stroke, Bevel). Each step changes something and waits until the image is
 * done; it prints the time and where it went (performance recorder), and
 * saves a hash (and optionally a PNG) of the result so two builds can be
 * compared pixel for pixel.
 *
 * usage: fx_bench <photo.jpg or WxH> <styles dir> [out dir] [repeat]
 */

#ifdef FXBENCH_CALLGRIND
#include <valgrind/callgrind.h>
#endif
#include <QApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QDomDocument>
#include <QElapsedTimer>
#include <QFile>
#include <QHash>
#include <QImage>
#include <QRandomGenerator>
#include <QTextStream>

#include <KoColorSpaceRegistry.h>
#include <KisPerfRecorder.h>
#include <kis_asl_layer_style_serializer.h>
#include <kis_image.h>
#include <kis_layer_utils.h>
#include <kis_abstract_projection_plane.h>
#include <kis_paint_device.h>
#include <kis_paint_layer.h>
#include <kis_pixel_selection.h>
#include <kis_psd_layer_style.h>
#include <kis_selection.h>
#include <kis_sequential_iterator.h>
#include <kis_undo_stores.h>
#include <kis_transparency_mask.h>
#include <kis_image_config.h>
#include <commands_new/kis_set_layer_style_command.h>
#include <KisLayerStyleChangeStroke.h>
#include <KisLodPreferences.h>
#include <kis_processing_applicator.h>
#include <commands/kis_image_layer_add_command.h>
#include <commands/kis_node_property_list_command.h>
#include <kis_layer_properties_icons.h>
#include <kundo2command.h>
#include <atomic>
#include <KisGlobalResourcesInterface.h>

#include <cstdio>
#include <cmath>

namespace {

QTextStream out(stdout);

KisPSDLayerStyleSP loadStyle(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) qFatal("cannot read %s", qPrintable(path));
    QDomDocument doc;
    doc.setContent(f.readAll());
    KisAslLayerStyleSerializer s;
    s.registerPSDPattern(doc);
    s.readFromPSDXML(doc);
    if (s.styles().size() != 1) qFatal("no style in %s", qPrintable(path));
    return s.styles().first()->cloneWithResourcesSnapshot(KisGlobalResourcesInterface::instance(), nullptr);
}

void fillNoise(KisPaintDeviceSP dev, const QRect &rc)
{
    // a stand-in "photo": smooth colour bands plus noise, fully opaque
    QRandomGenerator rnd(42);
    KisSequentialIterator it(dev, rc);
    while (it.nextPixel()) {
        quint8 *p = it.rawData();
        const int x = it.x(), y = it.y();
        p[0] = quint8((x / 7 + rnd.bounded(24)) & 0xff);
        p[1] = quint8((y / 3 + rnd.bounded(24)) & 0xff);
        p[2] = quint8(((x + y) / 11 + rnd.bounded(24)) & 0xff);
        p[3] = 255;
    }
}

void ellipseMask(KisPixelSelectionSP sel, int w, int h)
{
    // FXBENCH_HARD_MASK=1: a hard-edged ellipse instead of an antialiased one
    static const bool soft = !qEnvironmentVariableIsSet("FXBENCH_HARD_MASK");
    // the speed test's mask: x 20-80%, y 8-92%
    const double cx = w * 0.5, cy = h * 0.5, rx = w * 0.3, ry = h * 0.42;
    const QRect rc(int(cx - rx) - 1, int(cy - ry) - 1, int(2 * rx) + 2, int(2 * ry) + 2);
    KisSequentialIterator it(sel, rc);
    while (it.nextPixel()) {
        const double dx = (it.x() + 0.5 - cx) / rx, dy = (it.y() + 0.5 - cy) / ry;
        if (soft) {
            // antialiased like a marquee selection: coverage of the pixel
            // from the distance to the edge
            const double d = (std::sqrt(dx * dx + dy * dy) - 1.0) * qMin(rx, ry);
            *it.rawData() = quint8(qBound(0.0, 0.5 - d, 1.0) * 255.0 + 0.5);
        } else {
            *it.rawData() = (dx * dx + dy * dy <= 1.0) ? 255 : 0;
        }
    }
}

struct Breakdown {
    QMap<QString, KisPerfRecorder::Stat> fx;
    qint64 fxMpix10 = 0;
    KisPerfRecorder::Stat recomposite;
    qint64 recompositeMpix10 = 0;
    qint64 busyUs = 0;
};

Breakdown breakdown(qint64 sinceUs)
{
    Breakdown b;
    Q_FOREACH (const KisPerfRecorder::Event &e, KisPerfRecorder::snapshot()) {
        if (e.startUs < sinceUs) continue;
        const QStringList parts = e.detail.split(' ', Qt::SkipEmptyParts);
        const QStringList wh = parts.isEmpty() ? QStringList() : parts.last().split('x');
        const qint64 px = wh.size() == 2 ? qint64(wh[0].toInt()) * wh[1].toInt() : 0;
        if (e.category == KisPerfRecorder::LayerStyle) {
            const QString lodTag = parts.size() >= 2 && parts[parts.size() - 2].startsWith("lod") ? parts[parts.size() - 2] : QString();
            KisPerfRecorder::Stat &s = b.fx[lodTag.isEmpty() || lodTag == "lod0" ? e.name : e.name + " " + lodTag];
            s.count++;
            s.totalUs += e.durationUs;
            s.maxUs += px; // (pixels, abused)
        } else if (e.category == KisPerfRecorder::Recomposite) {
            b.recomposite.count++;
            b.recomposite.totalUs += e.durationUs;
            b.recompositeMpix10 += px;
            b.busyUs += e.durationUs;
        } else if (e.category == KisPerfRecorder::StrokeJob) {
            b.busyUs += e.durationUs;
        }
    }
    return b;
}

QByteArray projectionHash(KisImageSP image, const QString &pngPath)
{
    KisPaintDeviceSP proj = image->projection();
    const QRect rc = image->bounds();
    QByteArray bytes(rc.width() * rc.height() * 4, 0);
    proj->readBytes(reinterpret_cast<quint8*>(bytes.data()), rc);
    if (!pngPath.isEmpty() && qEnvironmentVariableIsSet("FXBENCH_RAW")) {
        // full-resolution BGRA bytes, for compare.py
        QFile f(QString(pngPath).replace(".png", ".bgra"));
        if (f.open(QIODevice::WriteOnly)) f.write(bytes);
    } else if (!pngPath.isEmpty()) {
        QImage img(reinterpret_cast<const uchar*>(bytes.constData()), rc.width(), rc.height(), QImage::Format_ARGB32);
        img.scaled(rc.width() / 2, rc.height() / 2, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).save(pngPath);
    }
    return QCryptographicHash::hash(bytes, QCryptographicHash::Sha1).toHex().left(12);
}

} // namespace

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    const QStringList args = app.arguments();
    if (args.size() < 3) {
        fprintf(stderr, "usage: fx_bench <photo.jpg|WxH> <styles dir> [out dir] [repeat]\n");
        return 2;
    }
    const QString source = args[1];
    const QDir styles(args[2]);
    const QString outDir = args.size() > 3 ? args[3] : QString();
    const int repeat = args.size() > 4 ? args[4].toInt() : 2;
    if (!outDir.isEmpty()) QDir().mkpath(outDir);

    const KoColorSpace *cs = KoColorSpaceRegistry::instance()->rgb8();
    if (cs->name().contains("unmanaged")) {
        qFatal("the LCMS colour engine plugin was not found; set KRITA_PLUGIN_PATH (see README.md)");
    }

    QImage photo;
    int w = 6999, h = 1732;
    if (source.contains('x') && !QFile::exists(source)) {
        const QStringList wh = source.split('x');
        w = wh[0].toInt(); h = wh[1].toInt();
    } else {
        photo = QImage(source).convertToFormat(QImage::Format_ARGB32);
        if (photo.isNull()) qFatal("cannot read %s", qPrintable(source));
        w = photo.width(); h = photo.height();
    }

    KisSurrogateUndoStore *undoStore = new KisSurrogateUndoStore();
    KisImageSP image = new KisImage(undoStore, w, h, cs, "fx-bench");
    KisPaintLayerSP base = new KisPaintLayer(image, "Background", OPACITY_OPAQUE_U8);
    if (!photo.isNull()) base->paintDevice()->convertFromQImage(photo, nullptr);
    else fillNoise(base->paintDevice(), QRect(0, 0, w, h));
    image->addNode(base, image->root());

    KisPaintLayerSP copy = new KisPaintLayer(image, "Layer copy", OPACITY_OPAQUE_U8);
    copy->paintDevice()->makeCloneFrom(base->paintDevice(), QRect(0, 0, w, h));
    image->addNode(copy, image->root());

    KisTransparencyMaskSP mask = new KisTransparencyMask(image, "Layer Mask");
    mask->initSelection(copy);
    ellipseMask(mask->selection()->pixelSelection(), w, h);
    image->addNode(mask, copy);

    const KisPSDLayerStyleSP baseStyle = loadStyle(styles.filePath("base.xml"));
    copy->setLayerStyle(baseStyle->cloneWithResourcesSnapshot(KisGlobalResourcesInterface::instance(), nullptr));

    out << "fx_bench: " << w << "x" << h << ", " << KisImageConfig(true).maxNumberOfThreads()
        << " threads, " << repeat << " samples per step" << Qt::endl;

    QElapsedTimer t;
    t.start();
    image->initialRefreshGraph();
    image->waitForDone();
    out << QString("%1 %2 ms").arg("initial_refresh", -26).arg(t.elapsed()) << Qt::endl;

    KisPerfRecorder::setEnabled(true);

    struct Step {
        QString name;
        std::function<void(int)> doIt;
    };

    // FXBENCH_STROKE=1: style changes go through KisLayerStyleChangeStroke
    // (the app's path); FXBENCH_LOD=N turns on Instant Preview at level N
    const bool useStroke = qEnvironmentVariableIntValue("FXBENCH_STROKE") > 0;
    const int lod = qEnvironmentVariableIntValue("FXBENCH_LOD");
    if (lod > 0) {
        image->setLodPreferences(KisLodPreferences(lod));
    }
    auto setStyle = [&] (KisPSDLayerStyleSP style) {
        KisPSDLayerStyleSP clone = style->cloneWithResourcesSnapshot(KisGlobalResourcesInterface::instance(), nullptr);
        if (useStroke) {
            KisLayerStyleChangeStroke::run(image, copy, copy->layerStyle(), clone);
        } else {
            KisSetLayerStyleCommand::updateLayerStyle(copy, clone);
        }
    };

    // time of the first projection update that reaches the "canvas"
    std::atomic<qint64> firstUpdateUs{-1};
    std::atomic<qint64> stepStartUs{0};
    QObject::connect(image.data(), &KisImage::sigImageUpdated, [&] (const QRect &) {
        qint64 expected = -1;
        firstUpdateUs.compare_exchange_strong(expected, KisPerfRecorder::nowUs() - stepStartUs.load());
    });

    QVector<Step> steps;

    // the speed test's order: many style edits, a duplicate of the layer
    // with effects, then a visibility toggle and undo/redo of it
    steps << Step{"speedtest_undo_sequence", [&] (int i) {
        if (i == 0) {
            const QStringList edits = {"ds_opacity", "ds_distance", "ds_size", "ds_spread", "stroke_size"};
            for (int k = 0; k < 12; k++) {
                setStyle(loadStyle(styles.filePath(edits[k % edits.size()] + ".xml")));
                if (k % 3 == 2) { image->waitForDone(); undoStore->undo(); }
            }
            image->waitForDone();
            KisNodeSP dup = copy->clone();
            KisProcessingApplicator::runSingleCommandStroke(image,
                new KisImageLayerAddCommand(image, dup, image->root(), copy, true, true));
            image->waitForDone();
            KisBaseNode::PropertyList props = dup->sectionModelProperties();
            KisLayerPropertiesIcons::setNodeProperty(&props, KisLayerPropertiesIcons::visible, false);
            KisProcessingApplicator::runSingleCommandStroke(image, new KisNodePropertyListCommand(dup, props));
            image->waitForDone();
        }
        if (i % 2 == 0) undoStore->undo(); else undoStore->redo();
    }};

    // undo/redo of style changes and other strokes, as in the speed test's
    // undo_redo step (checks the low-res style stroke against undo)
    steps << Step{"undo_redo_after_styles", [&] (int i) {
        if (i == 0) {
            setStyle(loadStyle(styles.filePath("ds_size.xml")));
            image->waitForDone();
            KisProcessingApplicator::runSingleCommandStroke(image, new KUndo2Command());
            image->waitForDone();
        }
        fprintf(stderr, "UNDO canUndo=%d canRedo=%d present=%s\n", undoStore->canUndo(), undoStore->canRedo(),
                undoStore->presentCommand() ? qPrintable(undoStore->presentCommand()->text().toString()) : "-");
        for (int k = 0; k < 2; k++) {
            if (i % 2 == 0) undoStore->undo(); else undoStore->redo();
            image->waitForDone();
        }
    }};

    // a per-pixel change of the whole layer (like Hue/Saturation): every
    // effect has to follow it
    steps << Step{"content_change_whole_layer", [&] (int i) {
        KisPaintDeviceSP dev = copy->paintDevice();
        KisSequentialIterator it(dev, QRect(0, 0, w, h));
        while (it.nextPixel()) {
            quint8 *p = it.rawData();
            p[0] = quint8(p[0] + (i % 2 ? 9 : -9));
        }
        copy->setDirty(QRect(0, 0, w, h));
    }};

    // a small change: 200x200 brush-sized area near the mask edge
    steps << Step{"content_change_small", [&] (int i) {
        const QRect rc(int(w * 0.25), int(h * 0.5) - 100, 200, 200);
        KisPaintDeviceSP dev = copy->paintDevice();
        KisSequentialIterator it(dev, rc);
        while (it.nextPixel()) it.rawData()[1] = quint8(it.rawData()[1] + (i % 2 ? 40 : -40));
        copy->setDirty(rc);
    }};

    // cut a box out of the mask (photo_mask_cut), then put it back
    steps << Step{"mask_cut", [&] (int i) {
        const QRect rc(int(w * 0.40), int(h * 0.30), int(w * 0.10), int(h * 0.30));
        KisPixelSelectionSP sel = mask->selection()->pixelSelection();
        if (i % 2 == 0) sel->clear(rc);
        else {
            ellipseMask(sel, w, h);
        }
        mask->setDirty(rc);
    }};

    // effect eye off / on (Drop Shadow)
    steps << Step{"effect_toggle_drop_shadow", [&] (int i) {
        KisPSDLayerStyleSP s = baseStyle->cloneWithResourcesSnapshot(KisGlobalResourcesInterface::instance(), nullptr);
        s->dropShadow()->setEffectEnabled(i % 2 == 1);
        setStyle(s);
    }};

    // Layer Style edits, switching between the edit value and the base
    for (const QString &edit : {"ds_opacity", "ds_distance", "ds_size", "ds_spread", "stroke_size"}) {
        const KisPSDLayerStyleSP edited = loadStyle(styles.filePath(edit + ".xml"));
        steps << Step{"edit_" + edit, [&, edited] (int i) {
            setStyle(i % 2 == 0 ? edited : baseStyle);
        }};
    }

    // nudge the layer (with its mask) by 10 px
    steps << Step{"move_layer_10px", [&] (int i) {
        const int dx = i % 2 == 0 ? 10 : -10;
        const QRect before = copy->projectionPlane()->changeRect(copy->extent(), KisLayer::N_FILTHY);
        copy->setX(copy->x() + dx);
        mask->setX(mask->x() + dx);
        const QRect after = copy->projectionPlane()->changeRect(copy->extent(), KisLayer::N_FILTHY);
        copy->setDirty(before | after);
    }};

    // sanity: the result must not depend on the path. Every step's last
    // sample returns the document to the base state when repeat is even.
    // FXBENCH_STEPS=name,name runs only those steps
    const QStringList only = QString::fromLocal8Bit(qgetenv("FXBENCH_STEPS")).split(',', Qt::SkipEmptyParts);

    for (const Step &step : steps) {
        if (!only.isEmpty() && !only.contains(step.name)) continue;
        QVector<qint64> times;
        QVector<qint64> firstTimes;
        Breakdown worst;
        qint64 worstMs = -1;
        for (int i = 0; i < repeat; i++) {
            if (qEnvironmentVariableIsSet("FXBENCH_SYNC_EACH")) {
                // a stroke without a low-res twin: the next low-res stroke
                // has to sync the low-res copies first (like after painting)
                KisProcessingApplicator::runSingleCommandStroke(image, new KUndo2Command());
            }
            image->waitForDone();
            const qint64 since = KisPerfRecorder::nowUs();
            stepStartUs = since;
            firstUpdateUs = -1;
            t.restart();
#ifdef FXBENCH_CALLGRIND
            CALLGRIND_START_INSTRUMENTATION;
#endif
            step.doIt(i);
            image->waitForDone();
#ifdef FXBENCH_CALLGRIND
            CALLGRIND_STOP_INSTRUMENTATION;
#endif
            const qint64 ms = t.elapsed();
            times << ms;
            firstTimes << firstUpdateUs.load() / 1000;
            if (qEnvironmentVariableIsSet("FXBENCH_VERBOSE")) {
                const Breakdown b = breakdown(since);
                QStringList fx;
                for (auto it = b.fx.constBegin(); it != b.fx.constEnd(); ++it) {
                    fx << QString("%1 %2x %3ms").arg(it.key()).arg(it.value().count).arg(it.value().totalUs / 1000);
                }
                out << QString("  %1 #%2 %3 ms (first update %5 ms) | %4").arg(step.name).arg(i).arg(ms).arg(fx.join("; ")).arg(firstUpdateUs.load() / 1000) << Qt::endl;
            }
            if (ms > worstMs) { worstMs = ms; worst = breakdown(since); }
        }
        std::sort(times.begin(), times.end());
        const qint64 median = times[times.size() / 2];

        QStringList fx;
        qint64 fxUs = 0;
        for (auto it = worst.fx.constBegin(); it != worst.fx.constEnd(); ++it) {
            fxUs += it.value().totalUs;
            fx << QString("%1 %2x %3ms %4MP").arg(it.key()).arg(it.value().count)
                  .arg(it.value().totalUs / 1000).arg(it.value().maxUs / 1e6, 0, 'f', 1);
        }
        const QString hash = projectionHash(image, outDir.isEmpty() ? QString()
                                            : QDir(outDir).filePath(step.name + ".png"));
        out << QString("%1 median %2 ms (worst %3) | recomposite %4x %5 ms %6 MP | fx %7 ms | cores busy %8 | %9")
               .arg(step.name, -26).arg(median, 6).arg(worstMs, 6)
               .arg(worst.recomposite.count).arg(worst.recomposite.totalUs / 1000)
               .arg(worst.recompositeMpix10 / 1e6, 0, 'f', 1)
               .arg(fxUs / 1000)
               .arg(double(worst.busyUs) / 1000.0 / qMax<qint64>(1, worstMs), 0, 'f', 1)
               .arg(hash) << Qt::endl;
        std::sort(firstTimes.begin(), firstTimes.end());
        out << "    first update median " << firstTimes[firstTimes.size() / 2] << " ms | " << fx.join("; ") << Qt::endl;
    }
    return 0;
}
