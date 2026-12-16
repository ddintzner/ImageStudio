/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisPerfReport.h"

#include <QApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QMessageBox>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QStandardPaths>
#include <QSysInfo>
#include <QThread>
#include <QUrl>

#include <algorithm>

#include <klocalizedstring.h>

#include <KisPerfRecorder.h>
#include <KisUsageLogger.h>
#include <KoFileDialog.h>
#include <KoColorSpace.h>

#include "KisDocument.h"
#include "KisMainWindow.h"
#include "KisPart.h"
#include "KisView.h"
#include "kis_canvas2.h"
#include "kis_config.h"
#include "kis_image.h"
#include "kis_image_config.h"
#include "kis_layer.h"
#include "kis_memory_statistics_server.h"
#include "kis_node.h"
#include "opengl/kis_opengl.h"

namespace {

using Event = KisPerfRecorder::Event;

QString ms(qint64 us)
{
    if (us >= 100000) return QString::number(us / 1000);
    return QString::number(us / 1000.0, 'f', 1);
}

QString clockTime(qint64 us, qint64 originUs)
{
    const qint64 s = qMax<qint64>(0, us - originUs) / 1000000;
    return QString("%1:%2").arg(s / 60, 2, 10, QLatin1Char('0')).arg(s % 60, 2, 10, QLatin1Char('0'));
}

QString rendererName()
{
    switch (KisOpenGL::getCurrentOpenGLRenderer()) {
    case KisOpenGL::RendererDesktopGL: return QStringLiteral("OpenGL (native)");
#ifdef Q_OS_WIN
    case KisOpenGL::RendererOpenGLES: return QStringLiteral("Direct3D 11 via ANGLE");
#else
    case KisOpenGL::RendererOpenGLES: return QStringLiteral("OpenGL ES");
#endif
    case KisOpenGL::RendererSoftware: return QStringLiteral("Software rendering");
    case KisOpenGL::RendererAuto: return QStringLiteral("Automatic");
    default: return QStringLiteral("None");
    }
}

QString cpuName()
{
#ifdef Q_OS_WIN
    QSettings reg("HKEY_LOCAL_MACHINE\\HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
                  QSettings::NativeFormat);
    const QString name = reg.value("ProcessorNameString").toString().trimmed();
    if (!name.isEmpty()) return name;
#endif
    return QSysInfo::currentCpuArchitecture();
}

struct NodeCounts {
    QMap<QString, int> byType;
    int layers = 0;
    int hidden = 0;
    int withStyles = 0;
    int effects = 0;
};

void countNodes(KisNodeSP node, NodeCounts *c)
{
    for (KisNodeSP child = node->firstChild(); child; child = child->nextSibling()) {
        c->byType[QString::fromLatin1(child->metaObject()->className())]++;
        if (KisLayer *layer = qobject_cast<KisLayer*>(child.data())) {
            c->layers++;
            if (layer->layerStyle()) {
                c->withStyles++;
            }
        }
        if (!child->visible()) c->hidden++;
        countNodes(child, c);
    }
}

QJsonObject systemInfo()
{
    QJsonObject o;
    o["os"] = QSysInfo::prettyProductName();
    o["kernel"] = QSysInfo::kernelVersion();
    o["cpu"] = cpuName();
    o["cpu_threads"] = QThread::idealThreadCount();
    o["ram_mib"] = KisImageConfig::totalRAM();
    o["app_version"] = QApplication::applicationVersion();
    o["qt_version"] = QString::fromLatin1(qVersion());

    QJsonArray screens;
    Q_FOREACH (QScreen *screen, QGuiApplication::screens()) {
        QJsonObject s;
        s["name"] = screen->name();
        s["size"] = QString("%1x%2").arg(screen->size().width()).arg(screen->size().height());
        s["scale"] = screen->devicePixelRatio();
        s["refresh_hz"] = screen->refreshRate();
        screens.append(s);
    }
    o["screens"] = screens;

    QJsonObject gpu;
    gpu["renderer"] = KisOpenGL::currentRenderer();
    gpu["vendor"] = KisOpenGL::currentVendor();
    gpu["driver"] = KisOpenGL::currentDriver();
    gpu["gl_version"] = KisOpenGL::currentGLVersion();
    gpu["backend"] = rendererName();
    gpu["backend_preference"] = KisOpenGL::convertOpenGLRendererToConfig(KisOpenGL::getUserPreferredOpenGLRendererConfig());
    gpu["supports_lod"] = KisOpenGL::supportsLoD();
    gpu["auto_note"] = KisOpenGL::autoRendererNote();
    gpu["warnings"] = QJsonArray::fromStringList(KisOpenGL::getOpenGLWarnings());
    o["gpu"] = gpu;
    return o;
}

QJsonObject settingsInfo()
{
    KisConfig cfg(true);
    KisImageConfig icfg(true);

    QJsonObject o;
    o["canvas_acceleration"] = KisOpenGL::hasOpenGL() && cfg.useOpenGL();
    o["instant_preview"] = cfg.levelOfDetailEnabled();
    o["texture_filtering_mode"] = cfg.openGLFilteringMode();
    o["texture_buffer"] = cfg.useOpenGLTextureBuffer();
    o["cpu_limit_threads"] = icfg.maxNumberOfThreads();
    o["memory_limit_percent"] = icfg.memoryHardLimitPercent();
    o["undo_swap_percent"] = icfg.memorySoftLimitPercent();
    o["swap_limit_mib"] = icfg.maxSwapSize();
    o["fps_limit"] = icfg.fpsLimit();
    o["disable_vector_optimizations"] = cfg.disableVectorOptimizations();
    return o;
}

QJsonArray documentsInfo(QStringList *summaryLines)
{
    QJsonArray docs;
    KisMainWindow *mainWindow = KisPart::instance()->currentMainwindow();
    KisView *activeView = mainWindow ? mainWindow->activeView() : nullptr;

    Q_FOREACH (QPointer<KisDocument> doc, KisPart::instance()->documents()) {
        if (!doc || !doc->image()) continue;
        KisImageSP image = doc->image();

        NodeCounts counts;
        countNodes(image->root(), &counts);

        QJsonObject o;
        const QString name = doc->path().isEmpty() ? i18n("Untitled") : QFileInfo(doc->path()).fileName();
        o["name"] = name;
        o["active"] = activeView && activeView->document() == doc;
        o["width"] = image->width();
        o["height"] = image->height();
        o["ppi"] = qRound(image->xRes() * 72.0);
        o["color_space"] = image->colorSpace()->name();
        o["layers"] = counts.layers;
        o["hidden_nodes"] = counts.hidden;
        o["layers_with_styles"] = counts.withStyles;
        QJsonObject types;
        for (auto it = counts.byType.constBegin(); it != counts.byType.constEnd(); ++it) {
            types[it.key()] = it.value();
        }
        o["node_types"] = types;
        o["current_level_of_detail"] = image->currentLevelOfDetail();

        const KisMemoryStatisticsServer::Statistics mem =
            KisMemoryStatisticsServer::instance()->fetchMemoryStatistics(image);
        o["image_memory_mib"] = double(mem.imageSize) / (1024.0 * 1024.0);
        o["total_memory_mib"] = double(mem.totalMemorySize) / (1024.0 * 1024.0);
        o["undo_memory_mib"] = double(mem.historicalMemorySize) / (1024.0 * 1024.0);
        o["swap_mib"] = double(mem.swapSize) / (1024.0 * 1024.0);

        if (activeView && activeView->document() == doc && activeView->canvasBase()) {
            o["instant_preview_in_view"] = activeView->canvasBase()->lodPreferredInCanvas();
        }
        docs.append(o);

        *summaryLines << QString("  %1%2: %3 x %4 px, %5, %6 layers (%7 with layer styles, %8 hidden), %9 MiB")
                             .arg(name)
                             .arg(o["active"].toBool() ? QStringLiteral(" (active)") : QString())
                             .arg(image->width()).arg(image->height())
                             .arg(image->colorSpace()->name())
                             .arg(counts.layers).arg(counts.withStyles).arg(counts.hidden)
                             .arg(o["total_memory_mib"].toDouble(), 0, 'f', 0);
    }
    return docs;
}

QStringList startupTimingLines()
{
    QFile log(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/imagestudio.log");
    if (!log.open(QIODevice::ReadOnly)) return QStringList();
    const QString text = QString::fromUtf8(log.readAll());
    const int start = text.lastIndexOf(QStringLiteral("Startup timing"));
    if (start < 0) return QStringList();

    QStringList lines = text.mid(start).split(QLatin1Char('\n'));
    QStringList result;
    result << lines.value(0).trimmed();
    for (int i = 1; i < lines.size(); i++) {
        if (!lines[i].startsWith(QLatin1Char(' '))) break;
        result << lines[i].trimmed();
    }
    return result;
}

struct Row {
    KisPerfRecorder::Category category;
    QString name;
    qint64 count = 0;
    qint64 totalUs = 0;
    qint64 maxUs = 0;
    qint64 p95Us = 0;
};

QVector<Row> buildRows(const QVector<Event> &events)
{
    // totals (survive the ring wrapping) plus a p95 from the events we still have
    QHash<QPair<int, QString>, QVector<qint64>> samples;
    for (const Event &e : events) {
        samples[qMakePair(int(e.category), e.name)].append(e.durationUs);
    }

    QVector<Row> rows;
    const auto totals = KisPerfRecorder::totals();
    for (auto it = totals.constBegin(); it != totals.constEnd(); ++it) {
        Row r;
        r.category = KisPerfRecorder::Category(it.key().first);
        r.name = it.key().second;
        r.count = it.value().count;
        r.totalUs = it.value().totalUs;
        r.maxUs = it.value().maxUs;
        QVector<qint64> s = samples.value(it.key());
        if (!s.isEmpty()) {
            std::sort(s.begin(), s.end());
            r.p95Us = s[qMin<int>(s.size() - 1, int(s.size() * 0.95))];
        }
        rows.append(r);
    }
    std::sort(rows.begin(), rows.end(), [](const Row &a, const Row &b) { return a.totalUs > b.totalUs; });
    return rows;
}

/// What else was running while [startUs, endUs] was frozen
QString overlapping(const QVector<Event> &events, qint64 startUs, qint64 endUs)
{
    QHash<QString, qint64> busy;
    for (const Event &e : events) {
        if (e.category == KisPerfRecorder::UiStall ||
            e.category == KisPerfRecorder::CanvasPaint ||
            e.category == KisPerfRecorder::Stroke ||
            e.category == KisPerfRecorder::Note) continue;
        const qint64 s = qMax(startUs, e.startUs);
        const qint64 t = qMin(endUs, e.startUs + qMax<qint64>(e.durationUs, 1));
        if (t <= s) continue;
        busy[KisPerfRecorder::categoryName(e.category) + QStringLiteral(" ") + e.name] += t - s;
    }
    QVector<QPair<qint64, QString>> sorted;
    for (auto it = busy.constBegin(); it != busy.constEnd(); ++it) {
        sorted.append(qMakePair(it.value(), it.key()));
    }
    std::sort(sorted.begin(), sorted.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
    QStringList parts;
    for (int i = 0; i < qMin(3, sorted.size()); i++) {
        parts << QString("%1 (%2 ms)").arg(sorted[i].second, ms(sorted[i].first));
    }
    return parts.join(QStringLiteral(", "));
}

QStringList summaryLines(const QVector<Event> &events, const QVector<Row> &rows, const QStringList &docLines)
{
    QStringList out;
    const qint64 nowUs = KisPerfRecorder::nowUs();
    const qint64 sinceUs = KisPerfRecorder::recordedSinceUs();
    const qint64 originUs = events.isEmpty() ? sinceUs : qMin(sinceUs, events.first().startUs);

    KisConfig cfg(true);
    KisImageConfig icfg(true);

    out << QStringLiteral("ImageStudio Performance Report");
    out << QString("Saved %1. Recording %2 for %3 min %4 s.")
               .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm")))
               .arg(KisPerfRecorder::isEnabled() ? QStringLiteral("on") : QStringLiteral("off"))
               .arg((nowUs - sinceUs) / 60000000)
               .arg(((nowUs - sinceUs) / 1000000) % 60);
    if (KisPerfRecorder::droppedEvents() > 0) {
        out << QString("Only the last %1 events are listed one by one (%2 older ones were dropped); the totals cover everything.")
                   .arg(events.size()).arg(KisPerfRecorder::droppedEvents());
    }
    out << QString();
    out << QString("System: %1, %2 (%3 threads), %4 GB RAM")
               .arg(QSysInfo::prettyProductName(), cpuName())
               .arg(QThread::idealThreadCount())
               .arg(KisImageConfig::totalRAM() / 1024);
    out << QString("GPU: %1 (driver %2), %3, canvas acceleration %4")
               .arg(KisOpenGL::currentRenderer(), KisOpenGL::currentDriver(), rendererName(),
                    KisOpenGL::hasOpenGL() && cfg.useOpenGL() ? QStringLiteral("on") : QStringLiteral("off"));
    out << QString("Settings: Instant Preview %1, CPU limit %2 threads, memory limit %3%, FPS limit %4")
               .arg(cfg.levelOfDetailEnabled() ? QStringLiteral("on") : QStringLiteral("off"))
               .arg(icfg.maxNumberOfThreads())
               .arg(icfg.memoryHardLimitPercent(), 0, 'f', 0)
               .arg(icfg.fpsLimit());
    out << QStringLiteral("Open documents:");
    out << (docLines.isEmpty() ? QStringList(QStringLiteral("  (none)")) : docLines);
    out << QString();

    // Freezes
    QVector<Event> stalls;
    qint64 stallTotal = 0;
    for (const Event &e : events) {
        if (e.category == KisPerfRecorder::UiStall) {
            stalls.append(e);
            stallTotal += e.durationUs;
        }
    }
    std::sort(stalls.begin(), stalls.end(), [](const Event &a, const Event &b) { return a.durationUs > b.durationUs; });
    out << QString("SCREEN FREEZES (the window could not react for 50 ms or more): %1, %2 s in total")
               .arg(stalls.size()).arg(stallTotal / 1000000.0, 0, 'f', 1);
    for (int i = 0; i < qMin(20, stalls.size()); i++) {
        const Event &e = stalls[i];
        out << QString("  %1 ms at %2  %3").arg(ms(e.durationUs), 7).arg(clockTime(e.startUs, originUs)).arg(e.name);
        const QString during = overlapping(events, e.startUs, e.startUs + e.durationUs);
        if (!during.isEmpty()) out << QStringLiteral("        busy meanwhile: ") + during;
        if (!e.detail.isEmpty()) out << QStringLiteral("        ") + e.detail;
    }
    out << QString();

    auto section = [&](KisPerfRecorder::Category category, const QString &title, int limit) {
        QStringList lines;
        for (const Row &r : rows) {
            if (r.category != category) continue;
            if (lines.size() >= limit) break;
            lines << QString("  %1 x%2  total %3 ms, avg %4, p95 %5, max %6")
                         .arg(r.name.isEmpty() ? QStringLiteral("(unnamed)") : r.name, -34)
                         .arg(r.count, -6)
                         .arg(ms(r.totalUs)).arg(ms(r.totalUs / qMax<qint64>(1, r.count)))
                         .arg(ms(r.p95Us)).arg(ms(r.maxUs));
        }
        if (lines.isEmpty()) return;
        out << title;
        out << lines;
        out << QString();
    };

    section(KisPerfRecorder::GuiWait, QStringLiteral("WAITS ON THE IMAGE (screen blocked until the image finished)"), 5);
    section(KisPerfRecorder::BusyDialog, QStringLiteral("\"WAITING FOR IMAGE OPERATION\" POPUP"), 5);
    section(KisPerfRecorder::Stroke, QStringLiteral("STROKES AND ACTIONS (start to finish, includes time the pen was down)"), 20);
    section(KisPerfRecorder::StrokeJob, QStringLiteral("WORK INSIDE STROKES (worker threads)"), 20);
    section(KisPerfRecorder::Recomposite, QStringLiteral("LAYER RECOMPOSITES (by the layer that changed)"), 15);
    section(KisPerfRecorder::LayerStyle, QStringLiteral("LAYER STYLE PASSES"), 15);
    section(KisPerfRecorder::Command, QStringLiteral("HISTORY STEPS ADDED"), 15);
    section(KisPerfRecorder::UndoRedo, QStringLiteral("UNDO / REDO"), 5);
    section(KisPerfRecorder::CanvasPaint, QStringLiteral("CANVAS REPAINTS"), 3);

    const QStringList startup = startupTimingLines();
    if (!startup.isEmpty()) {
        out << QStringLiteral("LAST STARTUP");
        for (const QString &line : startup) out << QStringLiteral("  ") + line;
    }
    return out;
}

} // namespace

QString KisPerfReport::summaryText()
{
    const QVector<Event> events = KisPerfRecorder::snapshot();
    QStringList docLines;
    documentsInfo(&docLines);
    return summaryLines(events, buildRows(events), docLines).join(QLatin1Char('\n'));
}

bool KisPerfReport::write(const QString &jsonPath, QString *summaryPath, QString *errorMessage)
{
    const QVector<Event> events = KisPerfRecorder::snapshot();
    const QVector<Row> rows = buildRows(events);

    QStringList docLines;
    QJsonObject root;
    root["format"] = QStringLiteral("imagestudio-performance-report");
    root["format_version"] = 1;
    root["saved"] = QDateTime::currentDateTime().toString(Qt::ISODate);
    root["system"] = systemInfo();
    root["settings"] = settingsInfo();
    root["documents"] = documentsInfo(&docLines);

    const QStringList summary = summaryLines(events, rows, docLines);
    root["summary"] = QJsonArray::fromStringList(summary);

    QJsonObject recording;
    recording["enabled"] = KisPerfRecorder::isEnabled();
    recording["recorded_seconds"] = (KisPerfRecorder::nowUs() - KisPerfRecorder::recordedSinceUs()) / 1e6;
    recording["events_in_file"] = events.size();
    recording["events_dropped"] = KisPerfRecorder::droppedEvents();
    recording["ring_capacity"] = KisPerfRecorder::capacity();
    recording["freeze_threshold_ms"] = 50;
    root["recording"] = recording;

    QJsonArray totals;
    for (const Row &r : rows) {
        QJsonObject t;
        t["category"] = KisPerfRecorder::categoryName(r.category);
        t["name"] = r.name;
        t["count"] = double(r.count);
        t["total_ms"] = r.totalUs / 1000.0;
        t["avg_ms"] = r.totalUs / 1000.0 / qMax<qint64>(1, r.count);
        t["p95_ms"] = r.p95Us / 1000.0;
        t["max_ms"] = r.maxUs / 1000.0;
        totals.append(t);
    }
    root["totals"] = totals;

    root["event_columns"] = QJsonArray({QStringLiteral("t_ms"), QStringLiteral("dur_ms"),
                                        QStringLiteral("category"), QStringLiteral("thread"),
                                        QStringLiteral("name"), QStringLiteral("detail")});
    const qint64 originUs = KisPerfRecorder::recordedSinceUs();
    QJsonArray eventArray;
    for (const Event &e : events) {
        eventArray.append(QJsonArray({double(e.startUs - originUs) / 1000.0,
                                      double(e.durationUs) / 1000.0,
                                      KisPerfRecorder::categoryName(e.category),
                                      int(e.thread),
                                      e.name,
                                      e.detail}));
    }
    root["events"] = eventArray;
    root["startup_timing"] = QJsonArray::fromStringList(startupTimingLines());

    QFile file(jsonPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (errorMessage) *errorMessage = file.errorString();
        return false;
    }
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    file.close();

    QFileInfo info(jsonPath);
    const QString txtPath = info.absolutePath() + QLatin1Char('/') + info.completeBaseName() + QStringLiteral("-summary.txt");
    QFile txt(txtPath);
    if (txt.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        txt.write(summary.join(QLatin1Char('\n')).toUtf8());
        txt.write("\n");
        if (summaryPath) *summaryPath = txtPath;
    }
    return true;
}

void KisPerfReport::saveInteractive(QWidget *parent)
{
    const QString title = i18n("Save Performance Report");

    if (!KisPerfRecorder::isEnabled() && KisPerfRecorder::snapshot().isEmpty()) {
        QMessageBox box(QMessageBox::Information, title,
                        i18n("Performance recording is off, so there is nothing to save yet."),
                        QMessageBox::Cancel, parent);
        box.setInformativeText(i18n("Turn it on, work as usual, then choose Help > Save Performance Report again. "
                                    "Timings are kept in memory only and are never sent anywhere. "
                                    "You can switch recording off in Preferences > Performance."));
        QPushButton *turnOn = box.addButton(i18n("Turn On Recording"), QMessageBox::AcceptRole);
        box.setDefaultButton(turnOn);
        box.exec();
        if (box.clickedButton() == turnOn) {
            KisConfig(false).setRecordPerformanceReport(true);
            KisPerfRecorder::setEnabled(true);
        }
        return;
    }

    KoFileDialog dialog(parent, KoFileDialog::SaveFile, "imagestudio_performance_report");
    dialog.setCaption(title);
    dialog.setDefaultDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + QLatin1Char('/') +
                         QStringLiteral("ImageStudio Performance Report ") +
                         QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HHmm")) +
                         QStringLiteral(".json"));
    dialog.setNameFilter(i18n("Performance report (*.json)"));
    QString path = dialog.filename();
    if (path.isEmpty()) return;
    if (QFileInfo(path).suffix().isEmpty()) path += QStringLiteral(".json");

    QApplication::setOverrideCursor(Qt::WaitCursor);
    QString summaryPath;
    QString error;
    const bool ok = write(path, &summaryPath, &error);
    QApplication::restoreOverrideCursor();

    if (!ok) {
        QMessageBox::warning(parent, title, i18n("The report could not be saved:\n%1", error));
        return;
    }

    QMessageBox box(QMessageBox::Information, title, i18n("Performance report saved."), QMessageBox::Ok, parent);
    box.setInformativeText(i18n("%1\n\nA readable summary was saved next to it:\n%2",
                                QDir::toNativeSeparators(path),
                                QDir::toNativeSeparators(summaryPath)));
    QPushButton *showFolder = box.addButton(i18n("Show in Folder"), QMessageBox::ActionRole);
    box.exec();
    if (box.clickedButton() == showFolder) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
    }
}
