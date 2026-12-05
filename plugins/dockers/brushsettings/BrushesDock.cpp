/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "BrushesDock.h"
#include <QSet>
#include <functional>
#include <kis_action_manager.h>
#include <kis_action.h>
#include "BrushSettingsDock.h"

#include <QActionGroup>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QEvent>
#include <QFileInfo>
#include <QInputDialog>
#include <QLineEdit>
#include <QMainWindow>
#include <QMenu>
#include <QMessageBox>
#include <QPointer>
#include <QSlider>
#include <QStandardPaths>
#include <QTimer>
#include <QToolButton>

#include <kconfiggroup.h>
#include <ksharedconfig.h>
#include <klocalizedstring.h>

#include <KoFileDialog.h>
#include <KisResourceModel.h>
#include <KisResourceTypes.h>
#include <KisResourceUserOperations.h>
#include <KisStorageModel.h>
#include <KisAbrWriter.h>
#include <kis_brush_registry.h>
#include <kis_gbr_brush.h>
#include <KisGlobalResourcesInterface.h>
#include <QDomDocument>
#include <QtMath>
#include <kis_selection.h>
#include <kis_image.h>
#include <kis_paint_device.h>
#include <KisResourceServerProvider.h>
#include <KisTag.h>
#include <KisTagModel.h>
#include <KisTagResourceModel.h>
#include <KisViewManager.h>
#include <KisMainWindow.h>
#include <kis_canvas_resource_provider.h>
#include <kis_paintop_box.h>
#include <kis_signal_compressor.h>
#include <brushengine/kis_paintop_settings.h>
#include <brushengine/KisPaintOpPresetUpdateProxy.h>

const char *BrushSettingsDockId = "BrushSettings";
const char *BrushesDockId = "BrushesPanel";

namespace
{

const int MaxRecent = 12;
const QString ConfigGroup = QStringLiteral("BrushesPanel");

QMainWindow *mainWindowOf(QDockWidget *dock)
{
    QWidget *w = dock->parentWidget();
    while (w && !qobject_cast<QMainWindow *>(w)) {
        w = w->parentWidget();
    }
    return qobject_cast<QMainWindow *>(w);
}

BrushPanelIcons::Kind toolForPreset(const QString &engine, const QString &name)
{
    if (engine == QLatin1String("colorsmudge")) return BrushPanelIcons::SmudgeTool;
    if (name.contains(QLatin1String("eraser"), Qt::CaseInsensitive)) return BrushPanelIcons::EraserTool;
    return BrushPanelIcons::BrushTool;
}

}

void showBrushPanel(QDockWidget *dock, bool show)
{
    if (!dock) return;
    if (!show) {
        dock->hide();
        return;
    }

    QMainWindow *window = mainWindowOf(dock);
    const bool isSettings = dock->objectName() == QLatin1String(BrushSettingsDockId);
    QDockWidget *other = window ? window->findChild<QDockWidget *>(isSettings ? BrushesDockId : BrushSettingsDockId) : nullptr;

    if (window && other && !dock->isFloating()) {
        const bool together = window->tabifiedDockWidgets(dock).contains(other);
        if (!together) {
            if (other->isVisible() && !other->isFloating()) {
                window->tabifyDockWidget(other, dock);
            } else if (!other->isVisible()) {
                // open as one panel: Brush Settings | Brushes
                QDockWidget *settings = isSettings ? dock : other;
                QDockWidget *brushes = isSettings ? other : dock;
                Qt::DockWidgetArea area = window->dockWidgetArea(dock);
                if (area == Qt::NoDockWidgetArea) area = Qt::RightDockWidgetArea;
                window->removeDockWidget(settings);
                window->removeDockWidget(brushes);
                window->addDockWidget(area, settings);
                window->tabifyDockWidget(settings, brushes);
                settings->show();
                brushes->show();
            }
        } else if (!other->isVisible()) {
            other->show();
        }
    }

    dock->show();
    dock->raise();
}

BrushesDock::BrushesDock()
    : QDockWidget(i18n("Brushes"))
{
    m_panel = new BrushesPanel(this);
    setWidget(m_panel);

    m_presets = new KisResourceModel(ResourceType::PaintOpPresets, this);
    m_tags = new KisTagModel(ResourceType::PaintOpPresets, this);

    m_rebuildCompressor = new KisSignalCompressor(150, KisSignalCompressor::POSTPONE, this);
    connect(m_rebuildCompressor, SIGNAL(timeout()), this, SLOT(slotRebuild()));
    Q_FOREACH (QAbstractItemModel *model, QList<QAbstractItemModel *>({m_presets, m_tags})) {
        connect(model, SIGNAL(modelReset()), m_rebuildCompressor, SLOT(start()));
        connect(model, SIGNAL(rowsInserted(QModelIndex,int,int)), m_rebuildCompressor, SLOT(start()));
        connect(model, SIGNAL(rowsRemoved(QModelIndex,int,int)), m_rebuildCompressor, SLOT(start()));
        connect(model, SIGNAL(dataChanged(QModelIndex,QModelIndex,QVector<int>)), m_rebuildCompressor, SLOT(start()));
    }

    m_renderTimer = new QTimer(this);
    m_renderTimer->setSingleShot(true);
    m_renderTimer->setInterval(0);
    connect(m_renderTimer, &QTimer::timeout, this, &BrushesDock::slotRenderPending);

    BrushGroupView *view = m_panel->groupView();
    view->setThumbnailProvider([this](const BrushesPanelItem &item, const QSize &size) {
        return thumbnail(item, size, StrokeThumb);
    });
    m_panel->recentStrip()->setTipProvider([this](const BrushesPanelItem &item, const QSize &size) {
        return thumbnail(item, size, TipThumb);
    });

    connect(view, &BrushGroupView::brushActivated, this, &BrushesDock::slotBrushActivated);
    connect(view, &BrushGroupView::brushRenameRequested, this, &BrushesDock::slotRenameBrush);
    connect(view, &BrushGroupView::groupRenameRequested, this, &BrushesDock::slotRenameGroup);
    connect(view, &BrushGroupView::contextMenuRequested, this, &BrushesDock::slotContextMenu);
    connect(view, &BrushGroupView::brushDropped, this, &BrushesDock::slotBrushDropped);
    view->setTipProvider([this](const BrushesPanelItem &item, const QSize &size) {
        return thumbnail(item, size, TipThumb);
    });
    view->setInfoProvider([this](const BrushesPanelItem &item) { return presetInfo(item.resourceId); });
    connect(view, &BrushGroupView::brushDeleteRequested, this, [this](int resourceId) {
        const KisPaintOpPresetSP preset = presetForId(resourceId);
        if (preset) m_presets->setResourceInactive(m_presets->indexForResource(preset));
    });
    connect(view, &BrushGroupView::expandedGroupsChanged, this, [this]() { saveViewState(); });
    connect(m_panel->recentStrip(), &BrushRecentStrip::brushActivated, this, &BrushesDock::slotBrushActivated);
    connect(m_panel->sizeSlider(), &BrushSettingsSlider::valueChanged, this, &BrushesDock::slotSizeEdited);
    connect(m_panel->settingsButton(), &QToolButton::clicked, this, &BrushesDock::slotToggleBrushSettings);
    connect(m_panel->thumbnailSlider(), &QSlider::valueChanged, this, [this]() { saveViewState(); });
    connect(m_panel, &BrushesPanel::newGroupRequested, this, &BrushesDock::slotNewGroup);
    connect(m_panel, &BrushesPanel::newBrushRequested, this, &BrushesDock::slotNewBrush);
    connect(m_panel, &BrushesPanel::deleteRequested, this, &BrushesDock::slotDeleteCurrent);

    buildMenu();
    loadViewState();
    slotRebuild();
    setEnabled(false);
}

BrushesDock::~BrushesDock()
{
    disconnect(m_presetConnection);
}

void BrushesDock::setViewManager(KisViewManager *viewManager)
{
    m_viewManager = viewManager;
    if (!viewManager) return;

    // Window > Brushes opens Brush Settings alongside, as one panel
    connect(toggleViewAction(), &QAction::triggered, this, [this](bool on) {
        if (on) showBrushPanel(this, true);
    });

    KisCanvasResourceProvider *provider = viewManager->canvasResourceProvider();
    connect(provider, &KisCanvasResourceProvider::sigPaintOpPresetChanged, this, &BrushesDock::slotPresetChanged);
    slotPresetChanged(provider->currentPreset());

    setupPicker();

    // , . Shift+, Shift+. walk the brushes in the order the panel shows them
    const QList<QPair<const char *, int>> steps = {
        {"is_previous_brush", -1}, {"is_next_brush", 1}, {"is_first_brush", -100000}, {"is_last_brush", 100000}};
    for (const auto &step : steps) {
        if (KisAction *action = viewManager->actionManager()->createAction(step.first)) {
            const int delta = step.second;
            connect(action, &QAction::triggered, this, [this, delta]() { stepBrush(delta); });
        }
    }
    if (KisAction *define = viewManager->actionManager()->createAction("is_define_brush_preset")) {
        connect(define, &QAction::triggered, this, &BrushesDock::slotDefineBrushPreset);
    }
}

void BrushesDock::stepBrush(int step)
{
    const BrushesPanelContent &content = m_panel->groupView()->content();

    // panel order: a group's inner groups, then its brushes; loose brushes last
    QVector<int> order;
    QSet<int> seen;
    std::function<void(int)> addGroup = [&](int group) {
        const BrushesPanelGroup &g = content.groups[group];
        Q_FOREACH (int child, g.children) addGroup(child);
        Q_FOREACH (int item, g.items) {
            const int id = content.items[item].resourceId;
            if (!seen.contains(id)) {
                seen.insert(id);
                order << id;
            }
        }
    };
    Q_FOREACH (int group, content.topGroups) addGroup(group);
    Q_FOREACH (int item, content.looseItems) {
        const int id = content.items[item].resourceId;
        if (!seen.contains(id)) {
            seen.insert(id);
            order << id;
        }
    }
    if (order.isEmpty()) return;

    int index = m_preset ? order.indexOf(m_preset->resourceId()) : -1;
    if (step <= -100000) {
        index = 0;
    } else if (step >= 100000) {
        index = order.size() - 1;
    } else if (index < 0) {
        index = step > 0 ? 0 : order.size() - 1;
    } else {
        index = qBound(0, index + step, order.size() - 1);
    }
    slotBrushActivated(order[index]);
}

void BrushesDock::setCanvas(KoCanvasBase *canvas)
{
    setEnabled(canvas != nullptr);
}

void BrushesDock::unsetCanvas()
{
    setEnabled(false);
}

// ---- content ------------------------------------------------------------------------

void BrushesDock::slotRebuild()
{
    m_infoCache.clear();
    BrushesPanelContent content;
    QHash<QString, int> groupByKey;     // "tag:<path>" or "storage:<location>"
    QHash<QString, int> groupByTagUrl;

    // tag groups; "a/b" in a tag name makes b a group inside a
    auto groupForPath = [&](const QStringList &path, KisTagSP tag) {
        int parent = -1;
        int group = -1;
        for (int depth = 0; depth < path.size(); depth++) {
            const QString key = QStringLiteral("tag:") + path.mid(0, depth + 1).join('/');
            group = groupByKey.value(key, -1);
            if (group < 0) {
                BrushesPanelGroup g;
                g.key = key;
                g.name = path[depth];
                g.depth = depth;
                content.groups << g;
                group = content.groups.size() - 1;
                groupByKey.insert(key, group);
                if (parent < 0) {
                    content.topGroups << group;
                } else {
                    content.groups[parent].children << group;
                }
            }
            parent = group;
        }
        if (tag && group >= 0) {
            content.groups[group].editable = true;
            groupByTagUrl.insert(tag->url(), group);
        }
        return group;
    };

    // the classic editor's default groups come first, in its order; the
    // groups Krita ships go into one Extras group at the end
    m_tagPathForKey.clear();
    for (const QString &url : defaultGroupUrls()) {
        const KisTagSP tag = m_tags->tagForUrl(url);
        if (tag && tag->id() >= 0 && tag->active()) {
            groupForPath({tag->name()}, tag);
            m_tagPathForKey.insert(QStringLiteral("tag:") + tag->name(), tag->name());
        }
    }
    QVector<KisTagSP> extras;
    for (int row = 0; row < m_tags->rowCount(); row++) {
        const KisTagSP tag = m_tags->tagForIndex(m_tags->index(row, 0));
        if (!tag || tag->id() < 0) continue;   // "All" and "All untagged"
        if (defaultGroupUrls().contains(tag->url())) continue;
        if (extrasGroupUrls().contains(tag->url())) {
            extras << tag;
            continue;
        }
        QStringList path = tag->name().split('/', Qt::SkipEmptyParts);
        if (path.isEmpty()) path << tag->name();
        const int group = groupForPath(path, tag);
        m_tagPathForKey.insert(content.groups[group].key, tag->name());
    }
    Q_FOREACH (const KisTagSP &tag, extras) {
        const int group = groupForPath({i18nc("brush group of the extra brushes", "Extras"), tag->name()}, tag);
        m_tagPathForKey.insert(content.groups[group].key, tag->name());
    }

    for (int row = 0; row < m_presets->rowCount(); row++) {
        const QModelIndex index = m_presets->index(row, 0);
        BrushesPanelItem item;
        item.resourceId = index.data(Qt::UserRole + KisAbstractResourceModel::Id).toInt();
        item.name = index.data(Qt::UserRole + KisAbstractResourceModel::Name).toString();
        item.md5 = index.data(Qt::UserRole + KisAbstractResourceModel::MD5).toString();
        const QMap<QString, QVariant> meta = index.data(Qt::UserRole + KisAbstractResourceModel::MetaData).toMap();
        item.tool = toolForPreset(meta.value("paintopid").toString(), item.name);
        item.name.replace('_', ' ');
        content.items << item;
        const int itemIndex = content.items.size() - 1;

        bool grouped = false;
        Q_FOREACH (const KisTagSP &tag, m_presets->tagsForResource(item.resourceId)) {
            const int group = tag ? groupByTagUrl.value(tag->url(), -1) : -1;
            if (group >= 0) {
                content.groups[group].items << itemIndex;
                grouped = true;
            }
        }

        // the brushes of an imported .abr file
        const QString location = index.data(Qt::UserRole + KisAbstractResourceModel::Location).toString();
        if (location.endsWith(QLatin1String(".abr"), Qt::CaseInsensitive)) {
            const QString key = QStringLiteral("storage:") + location;
            int group = groupByKey.value(key, -1);
            if (group < 0) {
                BrushesPanelGroup g;
                g.key = key;
                g.name = QFileInfo(location).completeBaseName();
                content.groups << g;
                group = content.groups.size() - 1;
                groupByKey.insert(key, group);
                content.topGroups << group;
            }
            content.groups[group].items << itemIndex;
            grouped = true;
        }

        if (!grouped) content.looseItems << itemIndex;
    }

    // keep the classic order inside the default groups; Extras and the
    // groups of imported .abr files go after the user's own groups
    const QStringList order = defaultBrushFiles();
    for (const QString &url : defaultGroupUrls()) {
        const int group = groupByTagUrl.value(url, -1);
        if (group < 0) continue;
        QVector<int> &items = content.groups[group].items;
        std::stable_sort(items.begin(), items.end(), [&](int a, int b) {
            auto rank = [&](int item) {
                const int r = order.indexOf(QStringLiteral("is_") + QString(content.items[item].name).replace(' ', '_') + QStringLiteral(".kpp"));
                return r < 0 ? order.size() : r;
            };
            return rank(a) < rank(b);
        });
    }
    const QString extrasKey = QStringLiteral("tag:") + i18nc("brush group of the extra brushes", "Extras");
    const int extrasGroup = groupByKey.value(extrasKey, -1);
    if (extrasGroup >= 0 && content.topGroups.removeAll(extrasGroup)) {
        content.topGroups << extrasGroup;
    }

    m_panel->groupView()->setContent(content);
    if (m_preset) {
        m_panel->groupView()->setCurrentResource(m_preset->resourceId());
    }
    if (m_picker) {
        m_picker->groupView()->setContent(content);
        if (m_preset) m_picker->groupView()->setCurrentResource(m_preset->resourceId());
    }
    updateRecent();
}

QStringList BrushesDock::defaultGroupUrls()
{
    // the URLs of the default group tags (krita/data/paintoppresets/*.tag)
    static const QStringList urls = {
        QStringLiteral("General Brushes"), QStringLiteral("Dry Media Brushes"),
        QStringLiteral("Wet Media Brushes"), QStringLiteral("Special Effects Brushes"),
    };
    return urls;
}

QStringList BrushesDock::extrasGroupUrls()
{
    // the brush tags Krita ships; shown inside Extras
    static const QStringList urls = {
        QStringLiteral("Digital"), QStringLiteral("Erasers"), QStringLiteral("FX"), QStringLiteral("Ink"),
        QStringLiteral("Paint"), QStringLiteral("Pixel Art"), QStringLiteral("Sketch"), QStringLiteral("Textures"),
        QString(QChar(0x2605)) + QStringLiteral(" My Favorites"),
    };
    return urls;
}

QStringList BrushesDock::defaultBrushFiles()
{
    // tools/imagestudio/make_default_brushes.py writes these, in this order
    static const QStringList files = {
        "is_Soft_Round.kpp", "is_Hard_Round.kpp", "is_Soft_Round_Pressure_Size.kpp",
        "is_Soft_Round_Pressure_Opacity.kpp", "is_Hard_Round_Pressure_Size.kpp", "is_Hard_Round_Pressure_Opacity.kpp",
        "is_Hard_Pencil.kpp", "is_Soft_Pencil.kpp", "is_Shading_Pencil.kpp", "is_Charcoal_Pencil.kpp",
        "is_Soft_Charcoal.kpp", "is_Grainy_Chalk.kpp", "is_Soft_Pastel.kpp", "is_Dry_Marker.kpp",
        "is_Fine_Ink_Pen.kpp", "is_Nib_Pen.kpp", "is_Rough_Brush_Pen.kpp", "is_Watercolor_Wash.kpp",
        "is_Soft_Watercolor.kpp", "is_Flat_Bristle.kpp", "is_Wet_Paint.kpp", "is_Palette_Knife.kpp",
        "is_Spray.kpp", "is_Spatter.kpp", "is_Large_Spatter.kpp", "is_Grass.kpp",
        "is_Scattered_Leaves.kpp", "is_Sparkles.kpp", "is_Bokeh_Dots.kpp", "is_Snow.kpp",
    };
    return files;
}

QString BrushesDock::tagPath(const QString &groupKey) const
{
    return m_tagPathForKey.value(groupKey, groupKey.mid(4));
}

void BrushesDock::slotRestoreDefaultBrushes()
{
    if (QMessageBox::question(this, i18n("Restore Default Brushes"),
                              i18n("Bring back the default brushes and brush groups? "
                                   "Your own brushes and groups are kept."))
        != QMessageBox::Yes) {
        return;
    }

    // groups that were deleted come back
    KisTagModel allTags(ResourceType::PaintOpPresets);
    allTags.setTagFilter(KisTagModel::ShowAllTags);
    QStringList urls = defaultGroupUrls() + extrasGroupUrls();
    for (const QString &url : urls) {
        const KisTagSP tag = allTags.tagForUrl(url);
        if (tag && !tag->active()) {
            allTags.setTagActive(tag);
        }
    }

    // deleted default brushes come back, each into its group
    KisResourceModel allPresets(ResourceType::PaintOpPresets);
    allPresets.setResourceFilter(KisResourceModel::ShowAllResources);
    KisTagResourceModel tagResources(ResourceType::PaintOpPresets);
    const QStringList files = defaultBrushFiles();
    for (int i = 0; i < files.size(); i++) {
        Q_FOREACH (const KoResourceSP &resource, allPresets.resourcesForFilename(files[i])) {
            if (!resource) continue;
            const QModelIndex index = allPresets.indexForResource(resource);
            if (!resource->active() && index.isValid()) {
                allPresets.setResourceActive(index, true);
            }
            const int groupIndex = i < 6 ? 0 : i < 14 ? 1 : i < 22 ? 2 : 3;
            const KisTagSP tag = allTags.tagForUrl(defaultGroupUrls()[groupIndex]);
            if (tag) {
                tagResources.tagResources(tag, {resource->resourceId()});
            }
        }
    }
    m_rebuildCompressor->start();
}

KisPaintOpPresetSP BrushesDock::presetForId(int resourceId) const
{
    return m_presets->resourceForId(resourceId).dynamicCast<KisPaintOpPreset>();
}

// ---- the brush in use ------------------------------------------------------------------

void BrushesDock::slotPresetChanged(KisPaintOpPresetSP preset)
{
    disconnect(m_presetConnection);
    m_preset = preset;
    if (!preset) return;

    if (preset->updateProxy()) {
        m_presetConnection = connect(preset->updateProxy(), &KisPaintOpPresetUpdateProxy::sigSettingsChanged,
                                     this, &BrushesDock::slotPresetSettingsChanged);
    }
    m_panel->groupView()->setCurrentResource(preset->resourceId());
    if (m_picker) m_picker->groupView()->setCurrentResource(preset->resourceId());
    slotPresetSettingsChanged();

    // newest first, one entry per brush
    const QString md5 = preset->md5Sum(false);
    if (!md5.isEmpty()) {
        const int size = preset->settings() ? qRound(preset->settings()->paintOpSize()) : 0;
        for (int i = m_recent.size() - 1; i >= 0; i--) {
            if (m_recent[i].first == md5) m_recent.removeAt(i);
        }
        m_recent.prepend(qMakePair(md5, size));
        while (m_recent.size() > MaxRecent) m_recent.removeLast();
        updateRecent();
        saveViewState();
    }
}

void BrushesDock::slotPresetSettingsChanged()
{
    if (m_settingSize || !m_preset || !m_preset->settings()) return;
    m_panel->sizeSlider()->setValue(qRound(m_preset->settings()->paintOpSize()));
    if (m_picker) m_picker->sizeSlider()->setValue(qRound(m_preset->settings()->paintOpSize()));
}

void BrushesDock::slotSizeEdited(int size)
{
    if (!m_preset || !m_preset->settings()) return;
    m_settingSize = true;
    {
        KisPaintOpPreset::UpdatedPostponer postponer(m_preset);
        m_preset->settings()->setPaintOpSize(size);
    }
    m_settingSize = false;
}

void BrushesDock::slotBrushActivated(int resourceId)
{
    const KisPaintOpPresetSP preset = presetForId(resourceId);
    if (!preset || !m_viewManager) return;
    if (KisPaintopBox *box = m_viewManager->paintOpBox()) {
        box->resourceSelected(preset);
    } else {
        m_viewManager->canvasResourceProvider()->setPaintOpPreset(preset);
    }
}

void BrushesDock::updateRecent()
{
    QHash<QString, int> byMd5;
    const BrushesPanelContent &content = m_panel->groupView()->content();
    for (int i = 0; i < content.items.size(); i++) {
        byMd5.insert(content.items[i].md5, i);
    }
    QVector<BrushRecentStrip::Entry> entries;
    Q_FOREACH (const auto &recent, m_recent) {
        const int i = byMd5.value(recent.first, -1);
        if (i < 0) continue;
        BrushRecentStrip::Entry entry;
        entry.item = content.items[i];
        entry.size = recent.second;
        entries << entry;
    }
    m_panel->recentStrip()->setEntries(entries);
    if (m_picker) m_picker->recentStrip()->setEntries(entries);
}

// ---- thumbnails ---------------------------------------------------------------------

QString BrushesDock::thumbnailFile(const QString &key) const
{
    static const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/brush-thumbnails/";
    const QByteArray hash = QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Md5).toHex();
    // v2: v1 thumbnails of pixel-engine brushes were saved empty
    return dir + "v2-" + QString::fromLatin1(hash) + ".png";
}

QImage BrushesDock::thumbnail(const BrushesPanelItem &item, const QSize &size, ThumbMode mode)
{
    if (item.md5.isEmpty() || size.isEmpty()) return QImage();
    const QString key = QString("%1|%2|%3x%4").arg(item.md5).arg(int(mode)).arg(size.width()).arg(size.height());

    auto it = m_thumbs.constFind(key);
    if (it != m_thumbs.constEnd()) return it.value();

    if (!m_pending.contains(key)) {
        // painted in an earlier session
        QImage cached(thumbnailFile(key));
        if (!cached.isNull() && cached.size() == size) {
            m_thumbs.insert(key, cached);
            return cached;
        }
        m_pending.insert(key, Request{item.resourceId, item.md5, size, mode});
    }
    // the most recently asked for is painted first: it is on screen
    m_pendingOrder.removeAll(key);
    m_pendingOrder.append(key);
    if (!m_renderTimer->isActive()) m_renderTimer->start();
    return QImage();
}

void BrushesDock::slotRenderPending()
{
    QElapsedTimer clock;
    clock.start();
    bool painted = false;

    while (!m_pendingOrder.isEmpty() && clock.elapsed() < 20) {
        const QString key = m_pendingOrder.takeLast();
        const Request request = m_pending.take(key);
        const KisPaintOpPresetSP preset = presetForId(request.resourceId);

        QImage image;
        if (preset) {
            image = request.mode == StrokeThumb ? m_renderer.renderStroke(preset, request.size)
                                                : m_renderer.renderTip(preset, request.size);
        }
        if (image.isNull()) {
            image = QImage(request.size, QImage::Format_ARGB32_Premultiplied);
            image.fill(Qt::transparent);
        } else {
            const QString file = thumbnailFile(key);
            QDir().mkpath(QFileInfo(file).absolutePath());
            image.save(file, "PNG");
        }
        m_thumbs.insert(key, image);
        painted = true;
    }

    if (painted) {
        m_panel->groupView()->thumbnailsChanged();
        m_panel->recentStrip()->update();
        if (m_picker) {
            m_picker->groupView()->thumbnailsChanged();
            m_picker->recentStrip()->update();
        }
    }
    if (!m_pendingOrder.isEmpty()) {
        m_renderTimer->start();
    }
}

// ---- groups and brushes --------------------------------------------------------------

void BrushesDock::slotContextMenu(int group, int resourceId, const QPoint &globalPos)
{
    const BrushesPanelContent &content = m_panel->groupView()->content();
    const bool editableGroup = group >= 0 && content.groups[group].editable;

    QMenu menu(this);
    if (resourceId >= 0) {
        menu.addAction(i18n("Rename Brush..."), this, [this, resourceId]() { slotRenameBrush(resourceId); });
        menu.addAction(i18n("Delete Brush"), this, [this, resourceId]() { deleteBrush(resourceId); });
        menu.addSeparator();
    }
    menu.addAction(i18n("New Brush Preset..."), this, &BrushesDock::slotNewBrush);
    menu.addAction(i18n("New Group..."), this, &BrushesDock::slotNewGroup);
    if (resourceId >= 0) {
        menu.addAction(i18n("Export Selected Brushes..."), this, [this, resourceId]() { exportBrushes(-1, resourceId); });
    } else if (group >= 0) {
        menu.addAction(i18n("Export Selected Brushes..."), this, [this, group]() { exportBrushes(group); });
    }
    if (editableGroup) {
        menu.addSeparator();
        menu.addAction(i18n("Rename Group..."), this, [this, group]() { slotRenameGroup(group); });
        menu.addAction(i18n("Delete Group"), this, [this, group]() { deleteGroup(group); });
    }
    menu.exec(globalPos);
}

void BrushesDock::slotBrushDropped(int resourceId, int fromGroup, int toGroup)
{
    const BrushesPanelContent &content = m_panel->groupView()->content();
    if (toGroup < 0 || toGroup >= content.groups.size() || fromGroup == toGroup) return;

    auto tagOf = [this, &content](int group) -> KisTagSP {
        if (group < 0 || group >= content.groups.size() || !content.groups[group].editable) return KisTagSP();
        const QString path = tagPath(content.groups[group].key);
        for (int row = 0; row < m_tags->rowCount(); row++) {
            const KisTagSP tag = m_tags->tagForIndex(m_tags->index(row, 0));
            if (tag && tag->id() >= 0 && tag->name() == path) return tag;
        }
        return KisTagSP();
    };

    const KisTagSP target = tagOf(toGroup);
    if (!target) return;
    KisTagResourceModel tagResources(ResourceType::PaintOpPresets);
    tagResources.tagResources(target, {resourceId});
    // moving out of one group into another, as in Photoshop
    if (const KisTagSP source = tagOf(fromGroup)) {
        tagResources.untagResources(source, {resourceId});
    }
    m_rebuildCompressor->start();
}

void BrushesDock::slotNewGroup()
{
    bool ok = false;
    const QString name = QInputDialog::getText(this, i18n("Group Name"), i18n("Name:"), QLineEdit::Normal,
                                               i18n("Group 1"), &ok).trimmed();
    if (!ok || name.isEmpty()) return;
    m_tags->addTag(name, false, {});
    QSet<QString> expanded = m_panel->groupView()->expandedGroups();
    expanded.insert(QStringLiteral("tag:") + name);
    m_panel->groupView()->setExpandedGroups(expanded);
}

void BrushesDock::slotNewBrush()
{
    if (!m_preset || !m_viewManager) return;

    bool ok = false;
    const QString name = QInputDialog::getText(this, i18n("New Brush Preset"), i18n("Name:"),
                                               QLineEdit::Normal, m_preset->name(), &ok).trimmed();
    if (!ok || name.isEmpty()) return;

    KisPaintOpPresetSP preset = m_preset->clone().dynamicCast<KisPaintOpPreset>();
    preset->setName(name);
    preset->setFilename(name + preset->defaultFileExtension());
    preset->setResourceId(-1);
    preset->setDirty(false);
    if (!KisResourceUserOperations::addResourceWithUserInput(this, preset)) return;

    // a new brush goes into the group that is selected, as in Photoshop
    const int group = m_panel->groupView()->currentGroup();
    const BrushesPanelContent &content = m_panel->groupView()->content();
    if (group >= 0 && group < content.groups.size() && content.groups[group].editable && preset->resourceId() >= 0) {
        const QString path = tagPath(content.groups[group].key);
        for (int row = 0; row < m_tags->rowCount(); row++) {
            const KisTagSP tag = m_tags->tagForIndex(m_tags->index(row, 0));
            if (tag && tag->id() >= 0 && tag->name() == path) {
                KisTagResourceModel(ResourceType::PaintOpPresets).tagResources(tag, {preset->resourceId()});
                break;
            }
        }
    }
    m_viewManager->canvasResourceProvider()->setPaintOpPreset(preset);
}

void BrushesDock::slotDeleteCurrent()
{
    if (m_preset && m_preset->resourceId() >= 0) {
        deleteBrush(m_preset->resourceId());
    }
}

void BrushesDock::deleteBrush(int resourceId)
{
    const KisPaintOpPresetSP preset = presetForId(resourceId);
    if (!preset) return;
    if (QMessageBox::question(this, i18n("Delete Brush"), i18n("Delete the brush \"%1\"?", preset->name()))
        != QMessageBox::Yes) {
        return;
    }
    m_presets->setResourceInactive(m_presets->indexForResource(preset));
}

void BrushesDock::deleteGroup(int group)
{
    const BrushesPanelContent &content = m_panel->groupView()->content();
    if (group < 0 || group >= content.groups.size() || !content.groups[group].editable) return;
    const QString path = tagPath(content.groups[group].key);
    if (QMessageBox::question(this, i18n("Delete Group"),
                              i18n("Delete the group \"%1\"? Its brushes are kept.", content.groups[group].name))
        != QMessageBox::Yes) {
        return;
    }
    for (int row = 0; row < m_tags->rowCount(); row++) {
        const KisTagSP tag = m_tags->tagForIndex(m_tags->index(row, 0));
        if (tag && tag->id() >= 0 && tag->name() == path) {
            m_tags->setTagInactive(tag);
            break;
        }
    }
}

void BrushesDock::slotRenameBrush(int resourceId)
{
    const KisPaintOpPresetSP preset = presetForId(resourceId);
    if (!preset) return;
    bool ok = false;
    const QString name = QInputDialog::getText(this, i18n("Brush Name"), i18n("Name:"), QLineEdit::Normal,
                                               preset->name(), &ok).trimmed();
    if (!ok || name.isEmpty() || name == preset->name()) return;
    KisResourceUserOperations::renameResourceWithUserInput(this, preset, name);
}

void BrushesDock::slotRenameGroup(int group)
{
    const BrushesPanelContent &content = m_panel->groupView()->content();
    if (group < 0 || group >= content.groups.size() || !content.groups[group].editable) return;
    const QString path = tagPath(content.groups[group].key);
    bool ok = false;
    const QString name = QInputDialog::getText(this, i18n("Group Name"), i18n("Name:"), QLineEdit::Normal,
                                               content.groups[group].name, &ok).trimmed();
    if (!ok || name.isEmpty() || name == content.groups[group].name) return;

    // a group inside another keeps its place: only the last part of the path changes
    QStringList parts = path.split('/');
    parts.last() = name;
    for (int row = 0; row < m_tags->rowCount(); row++) {
        const KisTagSP tag = m_tags->tagForIndex(m_tags->index(row, 0));
        if (tag && tag->id() >= 0 && tag->name() == path) {
            m_tags->renameTag(tag, parts.join('/'), false);
            break;
        }
    }
}

void BrushesDock::slotImportBrushes()
{
    KoFileDialog dialog(this, KoFileDialog::OpenFiles, "ImportBrushes");
    dialog.setCaption(i18n("Import Brushes"));
    dialog.setNameFilter(i18n("Photoshop brushes (*.abr)"));
    Q_FOREACH (const QString &file, dialog.filenames()) {
        if (!KisStorageModel::instance()->importStorage(file, KisStorageModel::None)) {
            QMessageBox::warning(this, i18n("Import Brushes"),
                                 i18n("Could not import \"%1\".", QFileInfo(file).fileName()));
        }
    }
}

void BrushesDock::slotToggleBrushSettings()
{
    QMainWindow *window = mainWindowOf(this);
    QDockWidget *settings = window ? window->findChild<QDockWidget *>(BrushSettingsDockId) : nullptr;
    if (!settings) return;
    const bool showing = settings->isVisible() && !settings->visibleRegion().isEmpty();
    showBrushPanel(settings, !showing);
}

// ---- panel menu and view state ------------------------------------------------------

void BrushesDock::buildMenu()
{
    m_menu = new QMenu(this);
    m_menu->addAction(i18n("New Brush Preset..."), this, &BrushesDock::slotNewBrush);
    m_menu->addAction(i18n("New Brush Group..."), this, &BrushesDock::slotNewGroup);
    m_menu->addAction(i18n("Rename Brush..."), this, [this]() {
        if (m_preset) slotRenameBrush(m_preset->resourceId());
    });
    m_menu->addAction(i18n("Delete Brush"), this, &BrushesDock::slotDeleteCurrent);
    m_menu->addSeparator();

    // the view options combine, as in the classic panel
    QAction *names = m_menu->addAction(i18n("Brush Name"));
    QAction *strokes = m_menu->addAction(i18n("Brush Stroke"));
    QAction *tips = m_menu->addAction(i18n("Brush Tip"));
    QAction *info = m_menu->addAction(i18n("Show Additional Preset Info"));
    Q_FOREACH (QAction *a, QList<QAction *>({names, strokes, tips, info})) {
        a->setCheckable(true);
        connect(a, &QAction::triggered, this, [this]() {
            applyViewOptions();
            saveViewState();
        });
    }
    names->setChecked(true);
    strokes->setChecked(true);
    tips->setObjectName("viewTips");
    info->setObjectName("viewInfo");
    m_menu->addSeparator();

    QAction *search = m_menu->addAction(i18n("Show Search Bar"));
    search->setCheckable(true);
    search->setChecked(true);
    search->setObjectName("showSearch");
    connect(search, &QAction::toggled, this, [this](bool on) {
        m_panel->setSearchVisible(on);
        saveViewState();
    });
    QAction *recent = m_menu->addAction(i18n("Show Recent Brushes"));
    recent->setCheckable(true);
    recent->setChecked(true);
    recent->setObjectName("showRecent");
    connect(recent, &QAction::toggled, this, [this](bool on) {
        m_panel->setRecentVisible(on);
        saveViewState();
    });
    m_menu->addSeparator();
    m_menu->addAction(i18n("Import Brushes..."), this, &BrushesDock::slotImportBrushes);
    m_menu->addAction(i18n("Export Selected Brushes..."), this, [this]() { exportBrushes(-1); });
    m_menu->addAction(i18n("Restore Default Brushes..."), this, &BrushesDock::slotRestoreDefaultBrushes);

    // the menu button at the right of the panel's tab strip
    setProperty("imagestudioPanelMenu", QVariant::fromValue<QObject *>(m_menu));

    names->setObjectName("viewNames");
    strokes->setObjectName("viewStrokes");
}

void BrushesDock::saveViewState() const
{
    if (m_loadingState) return;
    KConfigGroup group = KSharedConfig::openConfig()->group(ConfigGroup);
    group.writeEntry("openGroups", QStringList(m_panel->groupView()->expandedGroups().values()));
    group.writeEntry("thumbnailHeight", m_panel->thumbnailSlider()->value());
    group.writeEntry("view", m_panel->groupView()->viewMode() == BrushGroupView::NameView ? "names" : "strokes");
    group.writeEntry("viewShowNames", m_panel->groupView()->showNames());
    group.writeEntry("viewShowStrokes", m_panel->groupView()->showStrokes());
    group.writeEntry("viewShowTips", m_panel->groupView()->showTips());
    group.writeEntry("viewShowInfo", m_panel->groupView()->showInfo());
    QAction *search = m_menu ? m_menu->findChild<QAction *>("showSearch") : nullptr;
    QAction *recent = m_menu ? m_menu->findChild<QAction *>("showRecent") : nullptr;
    if (search) group.writeEntry("showSearch", search->isChecked());
    if (recent) group.writeEntry("showRecent", recent->isChecked());
    QStringList recentList;
    Q_FOREACH (const auto &entry, m_recent) {
        recentList << entry.first + ':' + QString::number(entry.second);
    }
    group.writeEntry("recent", recentList);

    if (m_picker) {
        group.writeEntry("pickerOpenGroups", QStringList(m_picker->groupView()->expandedGroups().values()));
        group.writeEntry("pickerThumbnailHeight", m_picker->thumbnailSlider()->value());
        group.writeEntry("pickerView", m_picker->groupView()->viewMode() == BrushGroupView::NameView ? "names" : "strokes");
        group.writeEntry("pickerShowSearch", !m_picker->searchField()->parentWidget()->isHidden());
        group.writeEntry("pickerShowRecent", !m_picker->recentStrip()->isHidden());
        if (m_picker->window() != m_picker && m_picker->width() > 100 && m_picker->height() > 100) {
            group.writeEntry("pickerSize", m_picker->size());
        }
    }
}

void BrushesDock::loadViewState()
{
    m_loadingState = true;
    const KConfigGroup group = KSharedConfig::openConfig()->group(ConfigGroup);
    const QStringList open = group.readEntry("openGroups", QStringList());
    m_panel->groupView()->setExpandedGroups(QSet<QString>(open.begin(), open.end()));
    m_panel->thumbnailSlider()->setValue(group.readEntry("thumbnailHeight", 45));

    const bool namesOnly = group.readEntry("view", QString("strokes")) == QLatin1String("names");
    const bool showNames = group.readEntry("viewShowNames", true);
    const bool showStrokes = group.readEntry("viewShowStrokes", !namesOnly);
    const bool showTips = group.readEntry("viewShowTips", false);
    const bool showInfo = group.readEntry("viewShowInfo", false);
    if (QAction *a = m_menu->findChild<QAction *>("viewNames")) a->setChecked(showNames);
    if (QAction *a = m_menu->findChild<QAction *>("viewStrokes")) a->setChecked(showStrokes);
    if (QAction *a = m_menu->findChild<QAction *>("viewTips")) a->setChecked(showTips);
    if (QAction *a = m_menu->findChild<QAction *>("viewInfo")) a->setChecked(showInfo);
    m_panel->groupView()->setViewOptions(showNames, showStrokes, showTips, showInfo);

    const bool showSearch = group.readEntry("showSearch", true);
    const bool showRecent = group.readEntry("showRecent", true);
    if (QAction *a = m_menu->findChild<QAction *>("showSearch")) a->setChecked(showSearch);
    if (QAction *a = m_menu->findChild<QAction *>("showRecent")) a->setChecked(showRecent);
    m_panel->setSearchVisible(showSearch);
    m_panel->setRecentVisible(showRecent);

    m_recent.clear();
    Q_FOREACH (const QString &entry, group.readEntry("recent", QStringList())) {
        const int colon = entry.lastIndexOf(':');
        if (colon > 0) m_recent << qMakePair(entry.left(colon), entry.mid(colon + 1).toInt());
    }
    m_loadingState = false;
}

// ---- the brush picker of the options bar ----------------------------------------------

void BrushesDock::setupPicker()
{
    if (m_picker || !m_viewManager) return;
    KisPaintopBox *box = m_viewManager->paintOpBox();
    if (!box) return;

    m_picker = new BrushPresetPicker();
    BrushGroupView *view = m_picker->groupView();
    view->setThumbnailProvider([this](const BrushesPanelItem &item, const QSize &size) {
        return thumbnail(item, size, StrokeThumb);
    });
    m_picker->recentStrip()->setTipProvider([this](const BrushesPanelItem &item, const QSize &size) {
        return thumbnail(item, size, TipThumb);
    });

    connect(view, &BrushGroupView::brushActivated, this, &BrushesDock::slotBrushActivated);
    connect(view, &BrushGroupView::brushDropped, this, &BrushesDock::slotBrushDropped);
    connect(view, &BrushGroupView::expandedGroupsChanged, this, [this]() { saveViewState(); });
    connect(view, &BrushGroupView::groupRenameRequested, this, [this](int group) {
        hidePicker();
        slotRenameGroup(group);
    });
    connect(view, &BrushGroupView::contextMenuRequested, this, &BrushesDock::slotContextMenu);
    connect(m_picker->recentStrip(), &BrushRecentStrip::brushActivated, this, &BrushesDock::slotBrushActivated);
    connect(m_picker->sizeSlider(), &BrushSettingsSlider::valueChanged, this, &BrushesDock::slotSizeEdited);
    connect(m_picker->thumbnailSlider(), &QSlider::valueChanged, this, [this]() { saveViewState(); });
    connect(m_picker, &BrushPresetPicker::closeRequested, this, &BrushesDock::hidePicker);
    connect(m_picker, &BrushPresetPicker::newBrushRequested, this, [this]() {
        hidePicker();
        slotNewBrush();
    });

    BrushTipAngleWidget *angle = m_picker->angleWidget();
    connect(angle, &BrushTipAngleWidget::angleChanged, this, [this](qreal degrees) {
        if (m_settingTip) return;
        if (BrushSettingsDock *dock = settingsDock()) dock->setTipValue(QStringLiteral("Angl"), degrees);
    });
    connect(angle, &BrushTipAngleWidget::roundnessChanged, this, [this](qreal percent) {
        if (m_settingTip) return;
        if (BrushSettingsDock *dock = settingsDock()) dock->setTipValue(QStringLiteral("Rndn"), percent);
    });
    connect(m_picker->hardnessSlider(), &BrushSettingsSlider::valueChanged, this, [this](int percent) {
        if (m_settingTip) return;
        if (BrushSettingsDock *dock = settingsDock()) dock->setTipValue(QStringLiteral("Hrdn"), percent);
    });

    buildPickerMenu();

    // view state of the picker, kept apart from the panel's
    {
        m_loadingState = true;
        const KConfigGroup group = KSharedConfig::openConfig()->group(ConfigGroup);
        const QStringList open = group.readEntry("pickerOpenGroups", group.readEntry("openGroups", QStringList()));
        view->setExpandedGroups(QSet<QString>(open.begin(), open.end()));
        m_picker->thumbnailSlider()->setValue(group.readEntry("pickerThumbnailHeight", 45));
        const bool names = group.readEntry("pickerView", QString("strokes")) == QLatin1String("names");
        view->setViewMode(names ? BrushGroupView::NameView : BrushGroupView::StrokeView);
        if (QAction *a = m_pickerMenu->findChild<QAction *>(names ? "viewNames" : "viewStrokes")) a->setChecked(true);
        const bool showSearch = group.readEntry("pickerShowSearch", true);
        const bool showRecent = group.readEntry("pickerShowRecent", true);
        if (QAction *a = m_pickerMenu->findChild<QAction *>("showSearch")) a->setChecked(showSearch);
        if (QAction *a = m_pickerMenu->findChild<QAction *>("showRecent")) a->setChecked(showRecent);
        m_picker->setSearchVisible(showSearch);
        m_picker->setRecentVisible(showRecent);
        const QSize size = group.readEntry("pickerSize", m_picker->sizeHint());
        m_picker->setPreferredSize(size.expandedTo(QSize(300, 300)));
        m_loadingState = false;
    }

    m_picker->installEventFilter(this);
    box->setPresetPicker(m_picker);
    // the options bar's tip button shows the tip itself, filling the button
    QPointer<BrushesDock> self(this);
    box->setPresetTipRenderer([self](KisPaintOpPresetSP preset, const QSize &size) {
        if (!self || !preset || !preset->settings()) return QImage();
        KisPaintOpPresetSP fitted = preset->clone().dynamicCast<KisPaintOpPreset>();
        KisPaintOpSettingsSP settings = fitted->settings();
        settings->setPaintOpSize(qMin(size.width(), size.height()) * 0.86);
        fitted->setSettings(settings);
        return self->m_renderer.renderTip(fitted, size);
    });

    slotRebuild();
    if (m_preset) {
        view->setCurrentResource(m_preset->resourceId());
        slotPresetSettingsChanged();
    }
}

void BrushesDock::buildPickerMenu()
{
    m_pickerMenu = new QMenu(m_picker);
    m_pickerMenu->addAction(i18n("New Brush Preset..."), this, [this]() {
        hidePicker();
        slotNewBrush();
    });
    m_pickerMenu->addAction(i18n("New Brush Group..."), this, [this]() {
        hidePicker();
        slotNewGroup();
    });
    m_pickerMenu->addAction(i18n("Rename Brush..."), this, [this]() {
        hidePicker();
        if (m_preset) slotRenameBrush(m_preset->resourceId());
    });
    m_pickerMenu->addAction(i18n("Delete Brush"), this, [this]() {
        hidePicker();
        slotDeleteCurrent();
    });
    m_pickerMenu->addSeparator();

    QActionGroup *views = new QActionGroup(m_pickerMenu);
    QAction *names = m_pickerMenu->addAction(i18n("Brush Name"));
    QAction *strokes = m_pickerMenu->addAction(i18n("Brush Stroke"));
    Q_FOREACH (QAction *a, QList<QAction *>({names, strokes})) {
        a->setCheckable(true);
        views->addAction(a);
    }
    strokes->setChecked(true);
    names->setObjectName("viewNames");
    strokes->setObjectName("viewStrokes");
    connect(names, &QAction::triggered, this, [this]() {
        m_picker->groupView()->setViewMode(BrushGroupView::NameView);
        saveViewState();
    });
    connect(strokes, &QAction::triggered, this, [this]() {
        m_picker->groupView()->setViewMode(BrushGroupView::StrokeView);
        saveViewState();
    });
    m_pickerMenu->addSeparator();

    QAction *search = m_pickerMenu->addAction(i18n("Show Search Bar"));
    search->setCheckable(true);
    search->setChecked(true);
    search->setObjectName("showSearch");
    connect(search, &QAction::toggled, this, [this](bool on) {
        m_picker->setSearchVisible(on);
        saveViewState();
    });
    QAction *recent = m_pickerMenu->addAction(i18n("Show Recent Brushes"));
    recent->setCheckable(true);
    recent->setChecked(true);
    recent->setObjectName("showRecent");
    connect(recent, &QAction::toggled, this, [this](bool on) {
        m_picker->setRecentVisible(on);
        saveViewState();
    });
    m_pickerMenu->addSeparator();
    m_pickerMenu->addAction(i18n("Import Brushes..."), this, [this]() {
        hidePicker();
        slotImportBrushes();
    });

    m_picker->menuButton()->setMenu(m_pickerMenu);
}

void BrushesDock::hidePicker()
{
    if (m_picker && m_picker->isVisible()) saveViewState();
    if (m_viewManager && m_viewManager->paintOpBox()) {
        m_viewManager->paintOpBox()->hidePresetPicker();
    }
}

BrushSettingsDock *BrushesDock::settingsDock() const
{
    if (!m_viewManager || !m_viewManager->mainWindow()) return nullptr;
    return qobject_cast<BrushSettingsDock *>(m_viewManager->mainWindow()->dockWidget(BrushSettingsDockId));
}

void BrushesDock::slotPickerTipChanged()
{
    if (!m_picker) return;
    BrushSettingsDock *dock = settingsDock();
    const QVariantMap tip = dock ? dock->currentTip() : QVariantMap();
    const bool round = tip.value("_class").toString() == QLatin1String("computedBrush");

    m_settingTip = true;
    m_picker->setTipControlsEnabled(round, !tip.isEmpty());
    m_picker->angleWidget()->setAngle(tip.value("Angl", 0.0).toDouble());
    m_picker->angleWidget()->setRoundness(tip.value("Rndn", 100.0).toDouble());
    m_picker->hardnessSlider()->setValue(round ? qRound(tip.value("Hrdn", 100.0).toDouble()) : 100);
    m_settingTip = false;
}

bool BrushesDock::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_picker) {
        if (event->type() == QEvent::Show) {
            // the Brush Settings dock exists by now: follow its tip
            BrushSettingsDock *dock = settingsDock();
            if (dock && dock != m_tipSource) {
                if (m_tipSource) disconnect(m_tipSource, nullptr, this, nullptr);
                m_tipSource = dock;
                connect(dock, &BrushSettingsDock::tipChanged, this, &BrushesDock::slotPickerTipChanged);
            }
            slotPickerTipChanged();
            if (m_preset) m_picker->groupView()->setCurrentResource(m_preset->resourceId());
        } else if (event->type() == QEvent::Hide) {
            saveViewState();
        }
    }
    return QDockWidget::eventFilter(watched, event);
}

// ---- views, preset info, export, Define Brush Preset ------------------------------

void BrushesDock::applyViewOptions()
{
    auto checked = [this](const char *name) {
        QAction *a = m_menu->findChild<QAction *>(name);
        return a && a->isChecked();
    };
    m_panel->groupView()->setViewOptions(checked("viewNames"), checked("viewStrokes"),
                                         checked("viewTips"), checked("viewInfo"));
}

QString BrushesDock::presetInfo(int resourceId)
{
    // the size, as the classic panel shows it under the tip
    auto it = m_infoCache.constFind(resourceId);
    if (it != m_infoCache.constEnd()) return it.value();
    const KisPaintOpPresetSP preset = presetForId(resourceId);
    QString info;
    if (preset && preset->settings()) {
        info = i18nc("brush size in pixels", "%1 px", qRound(preset->settings()->paintOpSize()));
    }
    m_infoCache.insert(resourceId, info);
    return info;
}

bool BrushesDock::abrBrushFor(KisPaintOpPresetSP preset, KisAbrWriter::Brush *out)
{
    if (!preset || !preset->settings()) return false;
    const KisPaintOpSettingsSP settings = preset->settings();
    out->name = preset->name();
    out->diameter = settings->paintOpSize();
    out->pressureSize = settings->getBool("PressureSize", false);
    out->pressureOpacity = settings->getBool("OpacityUseCurve", false) && settings->getBool("PressureOpacity", true);

    QDomDocument doc;
    if (!doc.setContent(settings->getString("brush_definition"))) return false;
    const QDomElement brush = doc.documentElement();
    out->angle = qRadiansToDegrees(brush.attribute("angle", "0").toDouble());
    out->spacing = brush.attribute("spacing", "0.25").toDouble();
    if (brush.attribute("type") == QLatin1String("auto_brush")) {
        const QDomElement mask = brush.firstChildElement("MaskGenerator");
        out->diameter = mask.attribute("diameter", QString::number(out->diameter)).toDouble();
        out->hardness = mask.attribute("hfade", "1").toDouble();
        out->roundness = mask.attribute("ratio", "1").toDouble();
        return true;
    }

    // a sampled tip: its image, at its own size
    KoResourceLoadResult result = KisBrushRegistry::instance()->createBrush(brush, KisGlobalResourcesInterface::instance());
    KisBrushSP tip = result.resource<KisBrush>();
    if (!tip) return false;
    QImage image = tip->brushTipImage();
    if (image.isNull()) return false;
    if (image.width() > 2500 || image.height() > 2500) {
        image = image.scaled(2500, 2500, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    out->tip = image;
    out->diameter = qMax(image.width(), image.height()) * brush.attribute("scale", "1").toDouble();
    return true;
}

void BrushesDock::exportBrushes(int group, int resourceId)
{
    const BrushesPanelContent &content = m_panel->groupView()->content();
    QVector<int> ids;
    if (resourceId >= 0) {
        ids << resourceId;
    } else {
        if (group < 0) group = m_panel->groupView()->currentGroup();
        if (group >= 0 && group < content.groups.size()) {
            Q_FOREACH (int item, content.groups[group].items) ids << content.items[item].resourceId;
        } else if (m_preset) {
            ids << m_preset->resourceId();
        }
    }
    if (ids.isEmpty()) return;

    QVector<KisAbrWriter::Brush> brushes;
    QStringList skipped;
    Q_FOREACH (int id, ids) {
        const KisPaintOpPresetSP preset = presetForId(id);
        KisAbrWriter::Brush brush;
        if (preset && abrBrushFor(preset, &brush)) {
            brushes << brush;
        } else if (preset) {
            skipped << preset->name();
        }
    }
    if (brushes.isEmpty()) {
        QMessageBox::warning(this, i18n("Export Brushes"), i18n("These brushes have no tip that a brush file can hold."));
        return;
    }

    KoFileDialog dialog(this, KoFileDialog::SaveFile, "ExportBrushes");
    dialog.setCaption(i18n("Export Brushes"));
    dialog.setNameFilter(i18n("Photoshop brushes (*.abr)"));
    const QString suggested = group >= 0 && group < content.groups.size() ? content.groups[group].name : brushes.first().name;
    dialog.setDefaultDir(QDir::home().filePath(suggested + QStringLiteral(".abr")));
    QString path = dialog.filename();
    if (path.isEmpty()) return;
    if (!path.endsWith(QLatin1String(".abr"), Qt::CaseInsensitive)) path += QStringLiteral(".abr");

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(KisAbrWriter::write(brushes)) < 0) {
        QMessageBox::warning(this, i18n("Export Brushes"), i18n("Could not write \"%1\".", QFileInfo(path).fileName()));
        return;
    }
    if (!skipped.isEmpty()) {
        QMessageBox::information(this, i18n("Export Brushes"),
                                 i18n("Exported %1 brushes. Left out, because a brush file cannot hold them: %2",
                                      brushes.size(), skipped.join(QStringLiteral(", "))));
    }
}

void BrushesDock::slotDefineBrushPreset()
{
    if (!m_viewManager || !m_viewManager->image()) return;
    KisImageSP image = m_viewManager->image();
    KisSelectionSP selection = m_viewManager->selection();
    QRect rect = selection ? selection->selectedExactRect() : image->bounds();
    rect &= image->bounds();
    if (rect.isEmpty()) return;
    if (rect.width() > 5000 || rect.height() > 5000) {
        QMessageBox::warning(this, i18n("Define Brush Preset"), i18n("The selection is larger than 5000 pixels; select a smaller area."));
        return;
    }

    // the selected pixels of the visible image, as gray ink: dark is paint
    image->barrierLock(true);
    QImage pixels = image->projection()->convertToQImage(nullptr, rect);
    image->unlock();
    QImage tipImage(pixels.size(), QImage::Format_RGB32);
    for (int y = 0; y < pixels.height(); y++) {
        const QRgb *src = reinterpret_cast<const QRgb *>(pixels.constScanLine(y));
        QRgb *dst = reinterpret_cast<QRgb *>(tipImage.scanLine(y));
        for (int x = 0; x < pixels.width(); x++) {
            // transparent pixels count as white, as on the classic editor's canvas
            const int a = qAlpha(src[x]);
            int gray = (qGray(src[x]) * a + 255 * (255 - a)) / 255;
            if (selection) {
                const quint8 sel = selection->projection()->pixel(QPoint(rect.x() + x, rect.y() + y)).opacityU8();
                gray = (gray * sel + 255 * (255 - sel)) / 255;
            }
            dst[x] = qRgb(gray, gray, gray);
        }
    }

    bool ok = false;
    const QString name = QInputDialog::getText(this, i18n("Brush Name"), i18n("Name:"), QLineEdit::Normal,
                                               i18n("Sampled Brush"), &ok).trimmed();
    if (!ok || name.isEmpty()) return;

    KisGbrBrushSP tip(new KisGbrBrush(tipImage, name));
    tip->setFilename(name + tip->defaultFileExtension());
    if (!KisResourceUserOperations::addResourceWithUserInput(this, tip)) return;

    KisPaintOpPresetSP base = m_preset && m_preset->paintOp().id() == QLatin1String("paintbrush") ? m_preset : KisPaintOpPresetSP();
    if (!base) {
        KisPaintOpPresetResourceServer *server = KisResourceServerProvider::instance()->paintOpPresetServer();
        base = server->resource("", "", QStringLiteral("Hard Round"));
    }
    if (!base) return;
    KisPaintOpPresetSP preset = base->clone().dynamicCast<KisPaintOpPreset>();
    QDomDocument doc;
    QDomElement element = doc.createElement("Brush");
    static_cast<const KisBrush *>(tip.data())->toXML(doc, element);
    doc.appendChild(element);
    preset->settings()->setProperty("brush_definition", doc.toString());
    preset->settings()->setPaintOpSize(qMax(rect.width(), rect.height()));
    preset->setName(name);
    preset->setFilename(name + preset->defaultFileExtension());
    preset->setResourceId(-1);
    preset->setDirty(false);
    if (!KisResourceUserOperations::addResourceWithUserInput(this, preset)) return;
    m_viewManager->canvasResourceProvider()->setPaintOpPreset(preset);
}
