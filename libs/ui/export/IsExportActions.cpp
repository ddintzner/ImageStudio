/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "IsExportActions.h"

#include <QApplication>
#include <QBuffer>
#include <QClipboard>
#include <QColorSpace>
#include <QDir>
#include <QDomDocument>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QLocale>
#include <QMessageBox>
#include <QMimeData>
#include <QProgressDialog>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QtMath>

#include <klocalizedstring.h>

#include <KoColorProfile.h>
#include <KoColorSpace.h>
#include <KoColorSpaceRegistry.h>
#include <KoColorModelStandardIds.h>
#include <KoDocumentInfo.h>
#include <KoShape.h>
#include <KoSvgTextProperties.h>
#include <KoSvgTextShape.h>
#include <SvgWriter.h>
#include <KisDlgInternalColorSelector.h>
#include <KoColor.h>

#include <kis_action.h>
#include <kis_action_manager.h>
#include <kis_config.h>
#include <kis_config_notifier.h>
#include <kis_filter_strategy.h>
#include <kis_group_layer.h>
#include <kis_image.h>
#include <kis_image_animation_interface.h>
#include <kis_time_span.h>
#include <kis_layer.h>
#include <kis_layer_utils.h>
#include <kis_node.h>
#include <kis_node_manager.h>
#include <kis_paint_device.h>
#include <kis_painter.h>
#include <kis_psd_layer_style.h>
#include <kis_shape_layer.h>
#include <kis_transform_worker.h>
#include <psd.h>

#include "KisDocument.h"
#include "KisShapeLayerUtils.h"
#include "KisTypeLayerUtils.h"
#include "KisViewManager.h"
#include "dialogs/kis_dlg_preferences.h"
#include "IsExportAsDialog.h"
#include "IsSaveForWebDialog.h"

using namespace IsExport;

namespace IsExportActions
{

// ------------------------------------------------------------ preferences

static const char *kQuick = "IsQuickExport/";
static const char *kExportAs = "IsExportAs/";

QuickExportPrefs quickExportPrefs()
{
    KisConfig cfg(true);
    QuickExportPrefs p;
    const QString q = QString::fromLatin1(kQuick);
    p.settings.format = formatFromName(cfg.readEntry<QString>(q + "format", QStringLiteral("png")));
    p.settings.transparency = cfg.readEntry<bool>(q + "transparency", true);
    p.settings.smallerFile = cfg.readEntry<bool>(q + "smallerFile", false);
    p.settings.quality = qBound(1, cfg.readEntry<int>(q + "quality", 90), 100);
    p.settings.copyrightMetadata = cfg.readEntry<bool>(q + "metadata", false);
    p.settings.convertToSrgb = cfg.readEntry<bool>(q + "convertToSrgb", true);
    p.assetsFolder = cfg.readEntry<bool>(q + "assetsFolder", false);
    return p;
}

void setQuickExportPrefs(const QuickExportPrefs &p)
{
    KisConfig cfg(false);
    const QString q = QString::fromLatin1(kQuick);
    cfg.writeEntry(q + "format", extension(p.settings.format));
    cfg.writeEntry(q + "transparency", p.settings.transparency);
    cfg.writeEntry(q + "smallerFile", p.settings.smallerFile);
    cfg.writeEntry(q + "quality", p.settings.quality);
    cfg.writeEntry(q + "metadata", p.settings.copyrightMetadata);
    cfg.writeEntry(q + "convertToSrgb", p.settings.convertToSrgb);
    cfg.writeEntry(q + "assetsFolder", p.assetsFolder);
}

QString quickExportText()
{
    return i18n("Quick Export as %1", formatName(quickExportPrefs().settings.format));
}

static Settings exportAsStart()
{
    KisConfig cfg(true);
    const QString k = QString::fromLatin1(kExportAs);
    Settings s;
    s.format = formatFromName(cfg.readEntry<QString>(k + "format", QStringLiteral("png")));
    s.transparency = cfg.readEntry<bool>(k + "transparency", true);
    s.smallerFile = cfg.readEntry<bool>(k + "smallerFile", false);
    s.quality = qBound(1, cfg.readEntry<int>(k + "quality", 90), 100);
    s.resample = qBound(0, cfg.readEntry<int>(k + "resample", 0), int(ResampleCount) - 1);
    s.copyrightMetadata = cfg.readEntry<bool>(k + "metadata", false);
    s.convertToSrgb = cfg.readEntry<bool>(k + "convertToSrgb", true);
    s.embedProfile = cfg.readEntry<bool>(k + "embedProfile", false);
    return s;
}

static void saveExportAs(const Settings &s, const QVector<Scale> &scales, const QString &dir)
{
    KisConfig cfg(false);
    const QString k = QString::fromLatin1(kExportAs);
    cfg.writeEntry(k + "format", extension(s.format));
    cfg.writeEntry(k + "transparency", s.transparency);
    cfg.writeEntry(k + "smallerFile", s.smallerFile);
    cfg.writeEntry(k + "quality", s.quality);
    cfg.writeEntry(k + "resample", s.resample);
    cfg.writeEntry(k + "metadata", s.copyrightMetadata);
    cfg.writeEntry(k + "convertToSrgb", s.convertToSrgb);
    cfg.writeEntry(k + "embedProfile", s.embedProfile);
    QStringList list;
    for (const Scale &sc : scales) list << QString::number(sc.factor) + QLatin1Char('|') + sc.suffix;
    cfg.writeEntry(k + "scales", list.join(QLatin1Char(';')));
    cfg.writeEntry(k + "directory", dir);
}

static QVector<Scale> savedScales()
{
    KisConfig cfg(true);
    QVector<Scale> out;
    const QString raw = cfg.readEntry<QString>(QString::fromLatin1(kExportAs) + "scales", QString());
    for (const QString &item : raw.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
        const int bar = item.indexOf(QLatin1Char('|'));
        Scale s;
        s.factor = (bar < 0 ? item : item.left(bar)).toDouble();
        if (s.factor <= 0) continue;
        s.suffix = bar < 0 ? QString() : item.mid(bar + 1);
        out.append(s);
    }
    if (out.isEmpty()) out.append(Scale());
    return out;
}

// ------------------------------------------------------------ sources

namespace {

/// Pixels of one asset, taken when the command starts
struct Source {
    QString name;
    KisPaintDeviceSP device;
    QRect rect;
    KisNodeSP node;      ///< null for the whole document
};

QString documentName(KisViewManager *view)
{
    KisDocument *doc = view->document();
    const QString path = doc ? doc->path() : QString();
    if (!path.isEmpty()) return QFileInfo(path).completeBaseName();
    const QString caption = doc ? doc->caption() : QString();
    return caption.isEmpty() ? i18n("Untitled") : caption;
}

/// The layer drawn alone (with its masks and effects), in a copy of the image
KisPaintDeviceSP isolatedProjection(KisImageSP image, KisNodeSP node, QRect *rect)
{
    image->barrierLock(true);
    KisImageSP clone = image->clone(true);
    image->unlock();

    KisNodeSP target = KisLayerUtils::findNodeByUuid(clone->root(), node->uuid());
    if (!target) return nullptr;

    QSet<KisNode *> path;
    for (KisNodeSP n = target; n; n = n->parent()) path.insert(n.data());

    KisLayerUtils::recursiveApplyNodes(clone->root(), [&](KisNodeSP n) {
        if (n == clone->root()) return;
        for (KisNodeSP p = n->parent(); p; p = p->parent()) {
            if (p == target) return;                     // inside the asset: as it is
        }
        if (path.contains(n.data())) {
            n->setVisible(true);                         // the asset and its groups (even if hidden)
            return;
        }
        if (!n->inherits("KisLayer") && n->parent() && path.contains(n->parent().data())) {
            return;                                      // masks of the groups above keep their state
        }
        n->setVisible(false);
    });
    clone->initialRefreshGraph();

    KisPaintDeviceSP device = new KisPaintDevice(*clone->projection());
    *rect = device->exactBounds() & clone->bounds();
    return device;
}

QList<Source> collectSources(KisViewManager *view, bool selectedLayers, QStringList *skipped)
{
    QList<Source> out;
    KisImageSP image = view->image();
    if (!image) return out;

    if (!selectedLayers) {
        image->barrierLock(true);
        Source s;
        s.name = documentName(view);
        s.device = new KisPaintDevice(*image->projection());
        s.rect = image->bounds();
        image->unlock();
        out << s;
        return out;
    }

    KisNodeList nodes = view->nodeManager()->selectedNodes();
    if (nodes.isEmpty() && view->activeNode()) nodes << view->activeNode();
    // top of the Layers panel first, like the classic editor's asset list
    KisNodeList ordered;
    KisLayerUtils::recursiveApplyNodes(image->root(), [&](KisNodeSP n) {
        if (nodes.contains(n) && n->inherits("KisLayer")) ordered.prepend(n);
    });
    QApplication::setOverrideCursor(Qt::WaitCursor);
    for (KisNodeSP n : ordered) {
        Source s;
        s.name = n->name();
        s.node = n;
        s.device = isolatedProjection(image, n, &s.rect);
        if (!s.device || s.rect.isEmpty()) {
            if (skipped) *skipped << n->name();
            continue;
        }
        out << s;
    }
    QApplication::restoreOverrideCursor();
    return out;
}

QString filterId(int resample, bool enlarging)
{
    switch (resample) {
    case PreserveDetails: return QStringLiteral("Lanczos3");
    case BicubicSmoother: return QStringLiteral("Mitchell");
    case BicubicSharper: return QStringLiteral("Lanczos3");
    case Bicubic: return QStringLiteral("Bicubic");
    case Bilinear: return QStringLiteral("Bilinear");
    case NearestNeighbor: return QStringLiteral("NearestNeighbor");
    default: return enlarging ? QStringLiteral("Mitchell") : QStringLiteral("Lanczos3");
    }
}

QImage renderSource(KisImageSP image, const Source &src, const QSize &size, int resample, bool srgb)
{
    const KoColorSpace *cs = image->colorSpace();
    const bool rgb = cs->colorModelId() == RGBAColorModelID;
    const KoColorProfile *profile = (srgb || !rgb || !cs->profile())
        ? KoColorSpaceRegistry::instance()->p709SRGBProfile() : cs->profile();

    KisPaintDeviceSP device = src.device;
    QRect rect = src.rect;
    if (size.isValid() && size != rect.size()) {
        KisPaintDeviceSP tmp = new KisPaintDevice(device->colorSpace());
        KisPainter::copyAreaOptimized(QPoint(0, 0), device, tmp, rect);
        const double sx = double(size.width()) / rect.width();
        const double sy = double(size.height()) / rect.height();
        KisFilterStrategy *strategy =
            KisFilterStrategyRegistry::instance()->value(filterId(resample, sx > 1.0 || sy > 1.0));
        KisTransformWorker worker(tmp, sx, sy, 0, 0, 0, 0, 0, nullptr, strategy);
        worker.run();
        device = tmp;
        rect = QRect(QPoint(0, 0), size);
    }
    QImage img = device->convertToQImage(profile, rect.x(), rect.y(), rect.width(), rect.height());
    if (profile == KoColorSpaceRegistry::instance()->p709SRGBProfile()) {
        img.setColorSpace(QColorSpace(QColorSpace::SRgb));
    } else {
        img.setColorSpace(QColorSpace::fromIccProfile(profile->rawData()));
    }
    const int dpm = int(std::lround(image->xRes() * 72.0 / 0.0254));
    img.setDotsPerMeterX(dpm);
    img.setDotsPerMeterY(dpm);
    return img;
}

/// Vector SVG of a shape or type layer, cropped to @p cropPx (image pixels)
QByteArray vectorSvg(KisImageSP image, KisNodeSP node, const QRect &cropPx, const QSize &outPx)
{
    KisShapeLayer *layer = dynamic_cast<KisShapeLayer *>(node.data());
    if (!layer) return QByteArray();
    QList<KoShape *> shapes = layer->shapes();
    if (shapes.isEmpty()) return QByteArray();
    std::sort(shapes.begin(), shapes.end(), KoShape::compareShapeZIndex);

    const QSizeF pagePt(image->width() / image->xRes(), image->height() / image->yRes());
    QByteArray data;
    QBuffer buffer(&data);
    buffer.open(QIODevice::WriteOnly);
    SvgWriter writer(shapes);
    if (!writer.save(buffer, pagePt)) return QByteArray();
    buffer.close();

    // crop: the page becomes the layer's box, sized in pixels
    QDomDocument dom;
    if (!dom.setContent(data)) return data;
    QDomElement root = dom.documentElement();
    const QRectF boxPt(cropPx.x() / image->xRes(), cropPx.y() / image->yRes(),
                       cropPx.width() / image->xRes(), cropPx.height() / image->yRes());
    root.setAttribute(QStringLiteral("width"), QString::number(outPx.width()));
    root.setAttribute(QStringLiteral("height"), QString::number(outPx.height()));
    root.setAttribute(QStringLiteral("viewBox"), QStringLiteral("%1 %2 %3 %4")
                      .arg(boxPt.x()).arg(boxPt.y()).arg(boxPt.width()).arg(boxPt.height()));
    return dom.toByteArray(2);
}

QMap<QString, QString> metadataOf(KisViewManager *view)
{
    QMap<QString, QString> text;
    KisDocument *doc = view->document();
    KoDocumentInfo *info = doc ? doc->documentInfo() : nullptr;
    if (!info) return text;
    QString author = info->aboutInfo(QStringLiteral("author"));
    if (author.isEmpty()) author = info->authorInfo(QStringLiteral("creator"));
    text.insert(QStringLiteral("Author"), author);
    text.insert(QStringLiteral("Copyright"), info->aboutInfo(QStringLiteral("license")));
    QString contact = info->aboutInfo(QStringLiteral("creator-email"));
    const QString url = info->aboutInfo(QStringLiteral("copyright-url"));
    if (!url.isEmpty()) contact += (contact.isEmpty() ? QString() : QStringLiteral(" ")) + url;
    text.insert(QStringLiteral("Contact"), contact);
    return text;
}

/// "<base>.<ext>"; two layers with one name get "<base> 2.<ext>". Files
/// already there are replaced, so exporting again updates the assets.
QString uniquePath(const QString &dir, const QString &base, const QString &ext, QSet<QString> *used)
{
    QString name = base + QLatin1Char('.') + ext;
    for (int n = 2; used->contains(name.toLower()); ++n) {
        name = QStringLiteral("%1 %2.%3").arg(base).arg(n).arg(ext);
    }
    used->insert(name.toLower());
    return QDir(dir).filePath(name);
}

} // namespace

// ------------------------------------------------------------ commands

void quickExport(KisViewManager *view, bool selectedLayers)
{
    if (!view || !view->image()) return;
    QWidget *parent = view->mainWindowAsQWidget();
    QStringList skipped;
    const QList<Source> sources = collectSources(view, selectedLayers, &skipped);
    if (sources.isEmpty()) {
        view->showFloatingMessage(i18n("Nothing to export: the layer is empty"), QIcon());
        return;
    }

    const QuickExportPrefs prefs = quickExportPrefs();
    Settings s = prefs.settings;
    s.embedProfile = false;
    const QString ext = extension(s.format);
    KisConfig cfg(true);
    QString lastDir = cfg.readEntry<QString>(QString::fromLatin1(kQuick) + "directory",
                                             QStandardPaths::writableLocation(QStandardPaths::PicturesLocation));

    // where the files go
    QString folder;
    QString single;
    const QString docPath = view->document() ? view->document()->path() : QString();
    if (prefs.assetsFolder && !docPath.isEmpty()) {
        const QFileInfo fi(docPath);
        folder = QDir(fi.absolutePath()).filePath(fi.completeBaseName() + QStringLiteral("-assets"));
        if (!QDir().mkpath(folder)) {
            QMessageBox::warning(parent, i18n("Quick Export"), i18n("Could not create the folder %1", folder));
            return;
        }
    } else if (sources.size() == 1) {
        if (!docPath.isEmpty() && lastDir.isEmpty()) lastDir = QFileInfo(docPath).absolutePath();
        single = QFileDialog::getSaveFileName(parent, i18n("Quick Export as %1", formatName(s.format)),
                                              QDir(lastDir).filePath(safeFileName(sources[0].name) + QLatin1Char('.') + ext),
                                              QStringLiteral("%1 (*.%2)").arg(formatName(s.format), ext));
        if (single.isEmpty()) return;
        if (QFileInfo(single).suffix().isEmpty()) single += QLatin1Char('.') + ext;
        lastDir = QFileInfo(single).absolutePath();
    } else {
        folder = QFileDialog::getExistingDirectory(parent, i18n("Choose a Folder for the Exported Files"), lastDir);
        if (folder.isEmpty()) return;
        lastDir = folder;
    }
    KisConfig(false).writeEntry(QString::fromLatin1(kQuick) + "directory", lastDir);

    const QMap<QString, QString> text = metadataOf(view);
    QApplication::setOverrideCursor(Qt::WaitCursor);
    QSet<QString> used;
    QStringList failed;
    int written = 0;
    for (const Source &src : sources) {
        Settings one = s;
        one.imageSize = src.rect.size();
        one.canvasSize = src.rect.size();
        const QImage img = placeOnCanvas(renderSource(view->image(), src, one.imageSize, one.resample, one.convertToSrgb), one);
        QByteArray bytes;
        if (one.format == SVG) {
            bytes = src.node ? vectorSvg(view->image(), src.node, src.rect, src.rect.size()) : QByteArray();
            if (bytes.isEmpty()) bytes = rasterSvg(img);
        } else {
            bytes = encode(img, one, text);
        }
        const QString path = !single.isEmpty() ? single : uniquePath(folder, safeFileName(src.name), ext, &used);
        QFile f(path);
        if (bytes.isEmpty() || !f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size()) {
            failed << QFileInfo(path).fileName();
            continue;
        }
        ++written;
    }
    QApplication::restoreOverrideCursor();

    if (!failed.isEmpty()) {
        QMessageBox::warning(parent, i18n("Quick Export"), i18n("Could not write: %1", failed.join(QStringLiteral(", "))));
    } else {
        QString msg = written == 1 ? i18n("Exported %1", QFileInfo(single.isEmpty() ? folder : single).fileName())
                                   : i18n("Exported %1 files to %2", written, QFileInfo(folder).fileName());
        if (!skipped.isEmpty()) msg += QLatin1Char('\n') + i18n("Skipped empty layers: %1", skipped.join(QStringLiteral(", ")));
        view->showFloatingMessage(msg, QIcon());
    }
}

void exportAs(KisViewManager *view, bool selectedLayers)
{
    if (!view || !view->image()) return;
    KisImageSP image = view->image();
    QStringList skipped;
    const QList<Source> sources = collectSources(view, selectedLayers, &skipped);
    if (sources.isEmpty()) {
        view->showFloatingMessage(i18n("Nothing to export: the layer is empty"), QIcon());
        return;
    }

    QVector<IsExportAsset> assets;
    for (const Source &s : sources) {
        IsExportAsset a;
        a.name = s.name;
        a.size = s.rect.size();
        KisPaintDeviceSP device = s.device;
        a.thumbnail = device->createThumbnailUncached(120, 120, s.rect);
        assets << a;
    }

    auto renderer = [image, sources](int i, const QSize &size, int resample, bool srgb) {
        if (i < 0 || i >= sources.size()) return QImage();
        return renderSource(image, sources[i], size, resample, srgb);
    };
    auto svg = [image, sources](int i, const Settings &s) {
        if (i < 0 || i >= sources.size() || !sources[i].node) return QByteArray();
        // vectors only when the layer is drawn as it is (no resize, no extra canvas)
        if (s.imageSize != sources[i].rect.size() && s.canvasSize != s.imageSize) return QByteArray();
        return vectorSvg(image, sources[i].node, sources[i].rect, s.canvasSize);
    };

    IsExportAsDialog dlg(assets, renderer, svg, view->mainWindowAsQWidget());
    dlg.setStartSettings(exportAsStart());
    dlg.setScales(savedScales());
    dlg.setMetadata(metadataOf(view));
    KisConfig cfg(true);
    QString dir = cfg.readEntry<QString>(QString::fromLatin1(kExportAs) + "directory", QString());
    if (dir.isEmpty()) {
        const QString docPath = view->document() ? view->document()->path() : QString();
        dir = docPath.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::PicturesLocation)
                                : QFileInfo(docPath).absolutePath();
    }
    dlg.setDirectory(dir);
    if (dlg.exec() != QDialog::Accepted) return;

    saveExportAs(dlg.lastSettings(), dlg.scales(), dlg.directory());
    const int n = dlg.writtenFiles().size();
    view->showFloatingMessage(n == 1 ? i18n("Exported %1", QFileInfo(dlg.writtenFiles().first()).fileName())
                                     : i18n("Exported %1 files", n), QIcon());
}

// ------------------------------------------------------------ Save for Web

namespace {
static const char *kSfw = "IsSaveForWeb/";

/// One frame of the document: its pixels (for resizing) and how long it shows
struct WebFrame {
    KisPaintDeviceSP device;
    int delayMs {0};
};

QImage webImage(KisImageSP image, KisPaintDeviceSP device, const QSize &size, int resample, bool srgb)
{
    Source src;
    src.device = device;
    src.rect = image->bounds();
    // Save for Web's Quality menu -> the Export As resample ids
    static const int map[IsSfw::ResampleCount] = {NearestNeighbor, Bilinear, Bicubic, BicubicSmoother, BicubicSharper};
    QImage img = renderSource(image, src, size, map[qBound(0, resample, int(IsSfw::ResampleCount) - 1)], srgb);
    return img.convertToFormat(QImage::Format_ARGB32);
}

/**
 * The document's frames: every frame of the playback range when it is
 * animated (frames that repeat the one before only lengthen its delay),
 * otherwise the image as it is.
 */
QVector<WebFrame> collectWebFrames(KisViewManager *view, bool *cancelled)
{
    QVector<WebFrame> out;
    KisImageSP image = view->image();
    *cancelled = false;
    KisImageAnimationInterface *anim = image->animationInterface();
    if (!anim || !anim->hasAnimation()) {
        image->barrierLock(true);
        out.append({new KisPaintDevice(*image->projection()), 0});
        image->unlock();
        return out;
    }
    const KisTimeSpan range = anim->documentPlaybackRange();
    const int start = range.isValid() ? range.start() : 0;
    const int end = range.isValid() && !range.isInfinite() ? range.end() : start;
    const int frameMs = std::max(10, int(std::lround(1000.0 / std::max(1, anim->framerate()))));

    image->barrierLock(true);
    KisImageSP clone = image->clone(true);
    image->unlock();

    QProgressDialog progress(i18n("Reading animation frames..."), i18n("Cancel"), start, end + 1, view->mainWindowAsQWidget());
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(400);
    QImage previous;
    for (int t = start; t <= end; ++t) {
        progress.setValue(t);
        if (progress.wasCanceled()) { *cancelled = true; return {}; }
        clone->animationInterface()->switchCurrentTimeAsync(t);
        clone->waitForDone();
        clone->initialRefreshGraph();
        KisPaintDeviceSP device = new KisPaintDevice(*clone->projection());
        const QImage check = device->convertToQImage(nullptr, 0, 0, clone->width(), clone->height());
        if (!out.isEmpty() && check == previous) {
            out.last().delayMs += frameMs;
            continue;
        }
        previous = check;
        out.append({device, frameMs});
    }
    progress.setValue(end + 1);
    return out;
}

IsSfw::Settings savedWebSettings()
{
    KisConfig cfg(true);
    return IsSfw::Settings::fromString(cfg.readEntry<QString>(QString::fromLatin1(kSfw) + "settings", QString()));
}
}

void saveForWeb(KisViewManager *view)
{
    if (!view || !view->image()) return;
    KisImageSP image = view->image();
    QWidget *parent = view->mainWindowAsQWidget();

    bool cancelled = false;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const QVector<WebFrame> frames = collectWebFrames(view, &cancelled);
    QApplication::restoreOverrideCursor();
    if (cancelled || frames.isEmpty()) return;

    IsSaveForWebDialog::Source src;
    KisDocument *doc = view->document();
    const QString docPath = doc ? doc->path() : QString();
    src.documentName = docPath.isEmpty() ? documentName(view) : QFileInfo(docPath).fileName();
    QApplication::setOverrideCursor(Qt::WaitCursor);
    for (const WebFrame &f : frames) {
        src.frames.append(IsSfw::Frame{webImage(image, f.device, image->bounds().size(), IsSfw::Bicubic, true), f.delayMs});
    }
    QApplication::restoreOverrideCursor();
    src.resizer = [image, frames](const QSize &size, int resample, bool srgb) {
        QVector<IsSfw::Frame> out;
        for (const WebFrame &f : frames) out.append(IsSfw::Frame{webImage(image, f.device, size, resample, srgb), f.delayMs});
        return out;
    };
    src.metadata = metadataOf(view);
    src.eyedropperColor = Qt::black;

    IsSaveForWebDialog dlg(src, parent);
    dlg.setColorPicker([](const QColor &start, const QString &title, QWidget *p) {
        KisDlgInternalColorSelector::Config config;
        config.modal = true;
        KoColor color(start, KoColorSpaceRegistry::instance()->rgb8());
        KisDlgInternalColorSelector picker(p, color, config, i18n("Color Picker (%1)", title));
        if (picker.exec() != QDialog::Accepted) return QColor();
        return picker.getCurrentColor().toQColor();
    });
    KisConfig cfg(true);
    const QString k = QString::fromLatin1(kSfw);
    dlg.setSettings(savedWebSettings());
    QMap<QString, QString> presets;
    for (const QString &item : cfg.readEntry<QString>(k + "presets", QString()).split(QStringLiteral("\n"), Qt::SkipEmptyParts)) {
        const int tab = item.indexOf(QLatin1Char('\t'));
        if (tab > 0) presets.insert(item.left(tab), item.mid(tab + 1));
    }
    dlg.setUserPresets(presets);
    dlg.setLoops(cfg.readEntry<int>(k + "loops", 0));
    dlg.setConnectionSpeed(cfg.readEntry<double>(k + "kbps", 256.0));
    dlg.setBrowser(cfg.readEntry<QString>(k + "browser", QString()));
    dlg.setViewTab(cfg.readEntry<int>(k + "tab", 1));
    QString dir = cfg.readEntry<QString>(k + "directory", QString());
    if (dir.isEmpty()) {
        dir = docPath.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::PicturesLocation)
                                : QFileInfo(docPath).absolutePath();
    }
    dlg.setDirectory(dir);
    bool openExportAs = false;
    QObject::connect(&dlg, &IsSaveForWebDialog::learnMoreRequested, &dlg, [&dlg, &openExportAs]() {
        openExportAs = true;
        dlg.reject();
    });
    const int result = dlg.exec();

    // the user's saved settings are kept even after Cancel, as presets are files
    KisConfig out(false);
    QStringList presetLines;
    const QMap<QString, QString> after = dlg.userPresets();
    for (auto it = after.constBegin(); it != after.constEnd(); ++it) presetLines << it.key() + QLatin1Char('\t') + it.value();
    out.writeEntry(k + "presets", presetLines.join(QStringLiteral("\n")));
    if (result == QDialog::Accepted) {
        // Save and Done remember the settings; Cancel forgets them
        out.writeEntry(k + "settings", dlg.settings().toString());
        out.writeEntry(k + "loops", dlg.loops());
        out.writeEntry(k + "kbps", dlg.connectionSpeed());
        out.writeEntry(k + "browser", dlg.browser());
        out.writeEntry(k + "tab", dlg.viewTab());
        out.writeEntry(k + "directory", dlg.directory());
        if (!dlg.savedFile().isEmpty()) {
            view->showFloatingMessage(i18n("Saved %1", QFileInfo(dlg.savedFile()).fileName()), QIcon());
        }
    }
    if (openExportAs) exportAs(view, false);
}

// ------------------------------------------------------------ Copy CSS / SVG

namespace {

QString cssNumber(qreal v)
{
    QString s = QString::number(v, 'f', 2);
    while (s.contains(QLatin1Char('.')) && (s.endsWith(QLatin1Char('0')) || s.endsWith(QLatin1Char('.')))) s.chop(1);
    return s;
}

QString cssColor(const QColor &c, qreal extraAlpha = 1.0)
{
    const qreal a = c.alphaF() * extraAlpha;
    if (a >= 0.999) return QStringLiteral("rgb(%1, %2, %3)").arg(c.red()).arg(c.green()).arg(c.blue());
    return QStringLiteral("rgba(%1, %2, %3, %4)").arg(c.red()).arg(c.green()).arg(c.blue()).arg(cssNumber(a));
}

QString className(const QString &name, QSet<QString> *used)
{
    QString s = name.trimmed();
    s.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9_-]+")), QStringLiteral("_"));
    if (s.isEmpty() || s.at(0).isDigit()) s.prepend(QLatin1Char('_'));
    QString out = s;
    for (int n = 2; used->contains(out); ++n) out = s + QLatin1Char('_') + QString::number(n);
    used->insert(out);
    return out;
}

QRect cssBounds(KisNodeSP node)
{
    if (KisShapeLayerUtils::isShapeLayer(node)) {
        const QRectF b = KisShapeLayerUtils::bounds(node);
        if (!b.isEmpty()) return b.toAlignedRect();
    }
    return node->exactBounds();
}

QStringList shadowLines(KisLayer *layer, bool text)
{
    QStringList out;
    KisPSDLayerStyleSP style = layer ? layer->layerStyle() : KisPSDLayerStyleSP();
    if (!style || !style->isEnabled()) return out;
    const psd_layer_effects_drop_shadow *ds = style->dropShadow();
    if (!ds || !ds->effectEnabled()) return out;
    // with Use Global Light the effect already carries the image's light angle
    const qint32 angle = ds->angle();
    const qreal rad = qDegreesToRadians(qreal(angle));
    const qreal dx = -std::cos(rad) * ds->distance();
    const qreal dy = std::sin(rad) * ds->distance();
    const QColor c = ds->color().toQColor();
    const qreal alpha = ds->opacity() / 100.0;
    if (text) {
        out << QStringLiteral("text-shadow: %1px %2px %3px %4;")
               .arg(cssNumber(dx), cssNumber(dy), QString::number(ds->size()), cssColor(c, alpha));
    } else {
        const qreal spread = ds->size() * ds->spread() / 100.0;
        out << QStringLiteral("box-shadow: %1px %2px %3px %4px %5;")
               .arg(cssNumber(dx), cssNumber(dy), cssNumber(ds->size() - spread), cssNumber(spread), cssColor(c, alpha));
    }
    return out;
}

QStringList textLines(KisImageSP image, KisNodeSP node)
{
    QStringList out;
    KoSvgTextShape *shape = KisTypeLayerUtils::textShape(node);
    if (!shape) return out;
    namespace T = KisTypeLayerUtils;
    const KoSvgTextProperties props = shape->textProperties();
    const qreal px = T::fontSize(props) * image->xRes();
    out << QStringLiteral("font-size: %1px;").arg(cssNumber(px));
    const QString family = T::fontFamily(props);
    if (!family.isEmpty()) out << QStringLiteral("font-family: \"%1\";").arg(family);
    out << QStringLiteral("color: %1;").arg(cssColor(T::color(props)));
    const int weight = props.propertyOrDefault(KoSvgTextProperties::FontWeightId).toInt();
    if (weight >= 600) out << QStringLiteral("font-weight: bold;");
    else if (weight > 0 && weight != 400) out << QStringLiteral("font-weight: %1;").arg(weight);
    const qreal lead = T::leading(props);
    if (lead > 0) out << QStringLiteral("line-height: %1px;").arg(cssNumber(lead * image->yRes()));
    QStringList deco;
    if (T::typeOption(props, T::Underline)) deco << QStringLiteral("underline");
    if (T::typeOption(props, T::Strikethrough)) deco << QStringLiteral("line-through");
    if (!deco.isEmpty()) out << QStringLiteral("text-decoration: %1;").arg(deco.join(QLatin1Char(' ')));
    if (T::typeOption(props, T::Superscript)) out << QStringLiteral("vertical-align: super;");
    if (T::typeOption(props, T::Subscript)) out << QStringLiteral("vertical-align: sub;");
    switch (T::align(props)) {
    case T::AlignCenter: case T::JustifyCenter: out << QStringLiteral("text-align: center;"); break;
    case T::AlignRight: case T::JustifyRight: out << QStringLiteral("text-align: right;"); break;
    case T::JustifyLeft: case T::JustifyAll: out << QStringLiteral("text-align: justify;"); break;
    default: out << QStringLiteral("text-align: left;"); break;
    }
    return out;
}

QStringList shapeLines(KisNodeSP node)
{
    QStringList out;
    const KisShapeLayerUtils::Style st = KisShapeLayerUtils::styleOf(node);
    if (!st.strokeNone && st.strokeWidth > 0) {
        const char *type = st.strokeType == KisShapeLayerUtils::StrokeDashed ? "dashed"
                         : st.strokeType == KisShapeLayerUtils::StrokeDotted ? "dotted" : "solid";
        out << QStringLiteral("border-style: %1;").arg(QLatin1String(type));
        out << QStringLiteral("border-width: %1px;").arg(cssNumber(st.strokeWidth));
        out << QStringLiteral("border-color: %1;").arg(cssColor(st.stroke));
    }
    KisShapeLayer *layer = dynamic_cast<KisShapeLayer *>(node.data());
    if (layer && layer->shapes().size() == 1 && layer->shapes().first()->shapeId() == QLatin1String("EllipseShape")) {
        out << QStringLiteral("border-radius: 50%;");
    }
    if (!st.fillNone) out << QStringLiteral("background-color: %1;").arg(cssColor(st.fill));
    return out;
}

void appendRule(QString *css, const QString &cls, const QStringList &lines)
{
    *css += QLatin1Char('.') + cls + QStringLiteral(" {\n");
    for (const QString &l : lines) *css += QStringLiteral("  ") + l + QLatin1Char('\n');
    *css += QStringLiteral("}\n\n");
}

void cssForNode(KisImageSP image, KisNodeSP node, const QPoint &origin, int zIndex, QSet<QString> *used, QString *css)
{
    KisLayer *layer = dynamic_cast<KisLayer *>(node.data());
    const QRect r = cssBounds(node);
    const bool type = KisTypeLayerUtils::isTypeLayer(node);
    QStringList lines;
    if (type) lines << textLines(image, node);
    else if (KisShapeLayerUtils::isShapeLayer(node)) lines << shapeLines(node);
    lines << shadowLines(layer, type);
    if (node->opacity() < 255) lines << QStringLiteral("opacity: %1;").arg(cssNumber(node->opacity() / 255.0));
    lines << QStringLiteral("position: absolute;");
    lines << QStringLiteral("left: %1px;").arg(r.x() - origin.x());
    lines << QStringLiteral("top: %1px;").arg(r.y() - origin.y());
    if (!type) {
        lines << QStringLiteral("width: %1px;").arg(r.width());
        lines << QStringLiteral("height: %1px;").arg(r.height());
    }
    lines << QStringLiteral("z-index: %1;").arg(zIndex);
    appendRule(css, className(node->name(), used), lines);
}

} // namespace

QString cssFor(KisImageSP image, const KisNodeList &nodes)
{
    QString css;
    QSet<QString> used;
    for (KisNodeSP node : nodes) {
        if (!node || !node->inherits("KisLayer")) continue;
        // z-index counts from the bottom of the stack, as in the panel
        const int z = node->parent() ? node->parent()->index(node) + 1 : 1;
        if (KisGroupLayer *group = dynamic_cast<KisGroupLayer *>(node.data())) {
            const QRect gr = group->exactBounds();
            QStringList lines;
            if (group->opacity() < 255) lines << QStringLiteral("opacity: %1;").arg(cssNumber(group->opacity() / 255.0));
            lines << QStringLiteral("position: absolute;")
                  << QStringLiteral("left: %1px;").arg(gr.x()) << QStringLiteral("top: %1px;").arg(gr.y())
                  << QStringLiteral("width: %1px;").arg(gr.width()) << QStringLiteral("height: %1px;").arg(gr.height())
                  << QStringLiteral("z-index: %1;").arg(z);
            appendRule(&css, className(group->name(), &used), lines);
            int childZ = 1;
            for (KisNodeSP child = group->firstChild(); child; child = child->nextSibling()) {
                if (!child->inherits("KisLayer") || !child->visible()) continue;
                cssForNode(image, child, gr.topLeft(), childZ++, &used, &css);
            }
        } else {
            cssForNode(image, node, QPoint(), z, &used, &css);
        }
    }
    return css.trimmed() + QLatin1Char('\n');
}

static KisNodeList selectedLayersOf(KisViewManager *view)
{
    KisNodeList nodes = view->nodeManager()->selectedNodes();
    if (nodes.isEmpty() && view->activeNode()) nodes << view->activeNode();
    KisNodeList ordered;
    KisLayerUtils::recursiveApplyNodes(view->image()->root(), [&](KisNodeSP n) {
        if (nodes.contains(n) && n->inherits("KisLayer")) ordered.append(n);
    });
    return ordered;
}

void copyCss(KisViewManager *view)
{
    if (!view || !view->image()) return;
    const KisNodeList nodes = selectedLayersOf(view);
    if (nodes.isEmpty()) return;
    const QString css = cssFor(view->image(), nodes);
    QApplication::clipboard()->setText(css);
    view->showFloatingMessage(i18n("CSS copied to the clipboard"), QIcon());
}

void copySvg(KisViewManager *view)
{
    if (!view || !view->image()) return;
    KisImageSP image = view->image();
    const KisNodeList nodes = selectedLayersOf(view);
    if (nodes.isEmpty()) return;

    QByteArray svg;
    KisNodeSP only = nodes.size() == 1 ? nodes.first() : KisNodeSP();
    if (only && dynamic_cast<KisShapeLayer *>(only.data())) {
        const QRect r = cssBounds(only) & image->bounds();
        svg = vectorSvg(image, only, r.isEmpty() ? image->bounds() : r, r.isEmpty() ? image->size() : r.size());
    }
    if (svg.isEmpty()) {
        const QList<Source> sources = collectSources(view, true, nullptr);
        if (sources.isEmpty()) return;
        // pixels (or several layers): one raster SVG per layer, in their places
        QRect all;
        for (const Source &s : sources) all |= s.rect;
        svg = "<svg xmlns=\"http://www.w3.org/2000/svg\" xmlns:xlink=\"http://www.w3.org/1999/xlink\" width=\""
            + QByteArray::number(all.width()) + "\" height=\"" + QByteArray::number(all.height())
            + "\" viewBox=\"0 0 " + QByteArray::number(all.width()) + " " + QByteArray::number(all.height()) + "\">\n";
        for (int i = sources.size() - 1; i >= 0; --i) {
            const Source &s = sources[i];
            const QImage img = renderSource(image, s, s.rect.size(), 0, true);
            QByteArray png;
            QBuffer b(&png);
            b.open(QIODevice::WriteOnly);
            img.save(&b, "PNG");
            svg += "  <image x=\"" + QByteArray::number(s.rect.x() - all.x()) + "\" y=\"" + QByteArray::number(s.rect.y() - all.y())
                + "\" width=\"" + QByteArray::number(s.rect.width()) + "\" height=\"" + QByteArray::number(s.rect.height())
                + "\" xlink:href=\"data:image/png;base64," + png.toBase64() + "\"/>\n";
        }
        svg += "</svg>\n";
    }
    QMimeData *mime = new QMimeData();
    mime->setText(QString::fromUtf8(svg));
    mime->setData(QStringLiteral("image/svg+xml"), svg);
    QApplication::clipboard()->setMimeData(mime);
    view->showFloatingMessage(i18n("SVG copied to the clipboard"), QIcon());
}

// ------------------------------------------------------------ actions

void setup(KisViewManager *view, KisActionManager *actionManager)
{
    KisAction *quick = actionManager->createAction(QStringLiteral("is_quick_export"));
    QObject::connect(quick, &QAction::triggered, view, [view]() { quickExport(view, false); });
    KisAction *as = actionManager->createAction(QStringLiteral("is_export_as"));
    QObject::connect(as, &QAction::triggered, view, [view]() { exportAs(view, false); });
    KisAction *layerQuick = actionManager->createAction(QStringLiteral("is_layer_quick_export"));
    QObject::connect(layerQuick, &QAction::triggered, view, [view]() { quickExport(view, true); });
    KisAction *layerAs = actionManager->createAction(QStringLiteral("is_layer_export_as"));
    QObject::connect(layerAs, &QAction::triggered, view, [view]() { exportAs(view, true); });
    KisAction *web = actionManager->createAction(QStringLiteral("is_save_for_web"));
    QObject::connect(web, &QAction::triggered, view, [view]() { saveForWeb(view); });
    KisAction *css = actionManager->createAction(QStringLiteral("is_copy_css"));
    QObject::connect(css, &QAction::triggered, view, [view]() { copyCss(view); });
    KisAction *svg = actionManager->createAction(QStringLiteral("is_copy_svg"));
    QObject::connect(svg, &QAction::triggered, view, [view]() { copySvg(view); });

    KisAction *prefs = actionManager->createAction(QStringLiteral("is_export_preferences"));
    QObject::connect(prefs, &QAction::triggered, view, [actionManager]() {
        KisAction *configure = actionManager->actionByName(QStringLiteral("options_configure"));
        if (!configure) return;
        configure->setData(QVariantList{int(KisDlgPreferences::General), int(KisDlgPreferences::ExportPage)});
        configure->trigger();
    });

    // the menu line names the Quick Export format, as in the classic editor
    auto retitle = [quick, layerQuick]() {
        const QString text = quickExportText();
        quick->setText(text);
        layerQuick->setText(text);
    };
    retitle();
    QObject::connect(KisConfigNotifier::instance(), &KisConfigNotifier::configChanged, quick, retitle);
}

}
