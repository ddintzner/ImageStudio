/*
 *  SPDX-FileCopyrightText: 2011 Sven Langkamp <sven.langkamp@gmail.com>
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: LGPL-2.0-or-later
 */

#include <QToolTip>
#include <QHelpEvent>
#include "ChannelDockerWidget.h"

#include <QApplication>
#include <QDockWidget>
#include <QFrame>
#include <QHBoxLayout>
#include <QMainWindow>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollArea>
#include <QToolButton>
#include <QVBoxLayout>

#include <klocalizedstring.h>
#include <kundo2magicstring.h>

#include <KoChannelInfo.h>
#include <KoColorSpace.h>

#include "channelmodel.h"
#include <KisViewManager.h>
#include <kis_canvas2.h>
#include "KisChannelsThumbnailsStrokeStrategy.h"
#include <kis_display_color_converter.h>
#include <KisDisplayConfig.h>
#include <kis_action.h>
#include <kis_action_manager.h>
#include <kis_default_bounds.h>
#include <kis_group_layer.h>
#include <kis_icon_utils.h>
#include <kis_image.h>
#include <kis_layer_utils.h>
#include <kis_node_manager.h>
#include <kis_paint_device.h>
#include <kis_pixel_selection.h>
#include <kis_selection.h>
#include <kis_selection_mask.h>
#include <kis_sequential_iterator.h>
#include <tool/kis_selection_tool_helper.h>
#include <KisSelectionTags.h>
#include <KisAlphaChannels.h>
#include <kis_node_view_color_scheme.h>
#include <dialogs/KisDlgLoadSaveSelection.h>

namespace {
constexpr int ROW_HEIGHT = 56;
constexpr int ROW_GAP = 2;
constexpr int EYE_WIDTH = 32;
constexpr int MARGIN = 8;
constexpr int BAR_ICON = 20;
constexpr int THUMB_HEIGHT = ROW_HEIGHT - 10;

/// The thumbnail box for the document, shaped like the Layers panel's
QSize thumbnailBox(const QSize &imageSize)
{
    return KisNodeViewColorScheme::thumbnailBoxFor(imageSize, THUMB_HEIGHT);
}

/// Thumbnail pixels: the document's shape fitted in its box, at screen density
QSize thumbnailPixels(const QSize &imageSize, qreal devicePixelRatio)
{
    if (imageSize.isEmpty()) return QSize(1, 1);
    const QSize box = thumbnailBox(imageSize) * devicePixelRatio;
    return imageSize.scaled(box, Qt::KeepAspectRatio).expandedTo(QSize(1, 1));
}
}

/// Paints the channel rows like the Layers panel and reports clicks.
class ChannelRowsView : public QWidget
{
public:
    explicit ChannelRowsView(QWidget *parent) : QWidget(parent) {
        setMouseTracking(false);
    }

    QVector<ChannelDockerWidget::Row> rows;
    int selected {-1};
    QSize thumbBox {THUMB_HEIGHT, THUMB_HEIGHT};
    std::function<void(int, bool, Qt::KeyboardModifiers)> onClick;
    std::function<void(QPoint)> onContextMenu;

    QSize sizeHint() const override {
        return QSize(200, MARGIN + rows.size() * (ROW_HEIGHT + ROW_GAP));
    }

    int rowAt(const QPoint &pos) const {
        const int y = pos.y() - MARGIN;
        if (y < 0) return -1;
        const int row = y / (ROW_HEIGHT + ROW_GAP);
        return row < rows.size() ? row : -1;
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        const QPalette &pal = palette();
        const QColor window = pal.color(QPalette::Window);
        const QColor gap = window.darker(135);
        const QColor text = pal.color(QPalette::Text);
        auto blend = [](const QColor &a, const QColor &b, qreal r) {
            return QColor::fromRgbF(a.redF() * r + b.redF() * (1 - r),
                                    a.greenF() * r + b.greenF() * (1 - r),
                                    a.blueF() * r + b.blueF() * (1 - r));
        };
        const QColor tile = blend(text, window, 0.10);
        const QColor activeTile = blend(text, window, 0.20);
        const QIcon eyeIcon = KisIconUtils::loadIcon("layer_visible");

        for (int i = 0; i < rows.size(); ++i) {
            const ChannelDockerWidget::Row &r = rows[i];
            const QRect rr(MARGIN, MARGIN + i * (ROW_HEIGHT + ROW_GAP), width() - 2 * MARGIN, ROW_HEIGHT);
            p.fillRect(rr.adjusted(0, 0, 0, ROW_GAP), gap);
            p.fillRect(rr, r.active ? activeTile : tile);
            if (i == selected) {
                p.setPen(pal.color(QPalette::Highlight));
                p.drawRect(rr.adjusted(0, 0, -1, -1));
            }

            if (r.visible) {
                eyeIcon.paint(&p, QRect(rr.left() + (EYE_WIDTH - 20) / 2, rr.center().y() - 10, 20, 20));
            }
            p.setPen(gap);
            p.drawLine(rr.left() + EYE_WIDTH, rr.top(), rr.left() + EYE_WIDTH, rr.bottom());

            // the document's shape in a box as wide as the Layers panel's
            QRect thumb(rr.left() + EYE_WIDTH + 8, rr.top() + 5, thumbBox.width(), thumbBox.height());
            if (!r.thumbnail.isNull()) {
                const QSize s = r.thumbnail.size().scaled(thumb.size(), Qt::KeepAspectRatio);
                thumb = QRect(thumb.left() + (thumb.width() - s.width()) / 2,
                              thumb.top() + (thumb.height() - s.height()) / 2, s.width(), s.height());
                p.drawImage(thumb, r.thumbnail);
            } else {
                p.fillRect(thumb, Qt::white);
            }
            p.setPen(QColor(0x30, 0x30, 0x30));
            p.drawRect(thumb.adjusted(0, 0, -1, -1));

            const int textLeft = rr.left() + EYE_WIDTH + 8 + thumbBox.width() + 10;
            p.setPen(text);
            p.drawText(QRect(textLeft, rr.top(), rr.right() - textLeft - 100, rr.height()),
                       Qt::AlignVCenter | Qt::AlignLeft, r.name);
            p.drawText(QRect(rr.right() - 100, rr.top(), 88, rr.height()),
                       Qt::AlignVCenter | Qt::AlignRight, r.shortcut);
        }
    }

    bool event(QEvent *e) override {
        if (e->type() == QEvent::ToolTip) {
            // the classic editor's labels for the eye and the thumbnail
            QHelpEvent *help = static_cast<QHelpEvent *>(e);
            const int row = rowAt(help->pos());
            const int x = help->pos().x();
            QString label;
            if (row >= 0 && x < MARGIN + EYE_WIDTH) {
                label = i18n("Indicates channel visibility");
            } else if (row >= 0 && x >= MARGIN + EYE_WIDTH + 8 && x < MARGIN + EYE_WIDTH + 8 + thumbBox.width()) {
                label = i18n("Channel thumbnail");
            }
            if (label.isEmpty()) {
                QToolTip::hideText();
                e->ignore();
            } else {
                QToolTip::showText(help->globalPos(), label, this);
            }
            return true;
        }
        return QWidget::event(e);
    }

    void mousePressEvent(QMouseEvent *e) override {
        const int row = rowAt(e->pos());
        if (e->button() == Qt::RightButton) {
            if (onContextMenu) onContextMenu(e->globalPosition().toPoint());
            return;
        }
        if (row < 0 || e->button() != Qt::LeftButton) return;
        const bool onEye = e->pos().x() < MARGIN + EYE_WIDTH;
        if (onClick) onClick(row, onEye, e->modifiers());
    }
};

ChannelDockerWidget::ChannelDockerWidget(QWidget *parent, const char *name)
    : KisWidgetWithIdleTask<QWidget>(parent)
    , m_refreshCompressor(100, KisSignalCompressor::FIRST_ACTIVE)
{
    setObjectName(name);

    m_model = new ChannelModel(this);
    m_model->setThumbnailSizeLimit(QSize(THUMB_HEIGHT, THUMB_HEIGHT));

    m_view = new ChannelRowsView(this);
    m_view->onClick = [this](int row, bool onEye, Qt::KeyboardModifiers mods) { rowClicked(row, onEye, mods); };
    m_view->onContextMenu = [this](QPoint global) {
        fillPanelMenu();
        m_panelMenu->exec(global);
    };

    m_scroll = new QScrollArea(this);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setWidgetResizable(true);
    m_scroll->setWidget(m_view);

    QScroller *scroller = KisKineticScroller::createPreconfiguredScroller(m_scroll);
    if (scroller){
        connect(scroller, SIGNAL(stateChanged(QScroller::State)),
                this, SLOT(slotScrollerStateChanged(QScroller::State)));
    }

    m_bnLoad = makeBarButton("channel_load_selection", i18n("Load channel as selection"));
    m_bnSave = makeBarButton("layer_mask", i18n("Save selection as channel"));
    m_bnNew = makeBarButton("layer_new", i18n("Create new channel"));
    m_bnNew->setEnabled(false);
    m_bnDelete = makeBarButton("layer_delete", i18n("Delete current channel"));
    connect(m_bnLoad, &QToolButton::clicked, this, [this]() { loadAsSelection(m_selectedRow >= 0 ? m_selectedRow : 0); });
    connect(m_bnSave, &QToolButton::clicked, this, [this]() {
        // Alt-click sets the options first, in the Save Selection dialog
        if ((QApplication::keyboardModifiers() & Qt::AltModifier) && m_canvas) {
            if (KisAction *save = m_canvas->viewManager()->actionManager()->actionByName("is_save_selection")) {
                save->trigger();
                m_refreshCompressor.start();
                return;
            }
        }
        saveSelectionAsChannel();
    });
    connect(m_bnDelete, &QToolButton::clicked, this, &ChannelDockerWidget::deleteChannel);

    QHBoxLayout *bar = new QHBoxLayout();
    bar->setContentsMargins(6, 5, 8, 5);
    bar->setSpacing(0);
    bar->addStretch(1);
    for (QToolButton *b : {m_bnLoad, m_bnSave, m_bnNew, m_bnDelete}) bar->addWidget(b);

    QFrame *rule = new QFrame(this);
    rule->setFixedHeight(1);
    rule->setAutoFillBackground(true);
    QPalette rulePalette = rule->palette();
    rulePalette.setColor(QPalette::Window, palette().color(QPalette::Window).darker(135));
    rule->setPalette(rulePalette);

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(m_scroll, 1);
    layout->addWidget(rule);
    layout->addLayout(bar);

    // the panel menu; the dock's tab strip shows it from this property
    m_panelMenu = new QMenu(this);
    connect(m_panelMenu, &QMenu::aboutToShow, this, &ChannelDockerWidget::fillPanelMenu);
    setProperty("imagestudioPanelMenu", QVariant::fromValue<QObject *>(m_panelMenu));

    connect(m_model, &QAbstractItemModel::modelReset, &m_refreshCompressor, &KisSignalCompressor::start);
    connect(m_model, &QAbstractItemModel::dataChanged, &m_refreshCompressor, &KisSignalCompressor::start);
    connect(&m_refreshCompressor, SIGNAL(timeout()), SLOT(refreshRows()));
}

QToolButton *ChannelDockerWidget::makeBarButton(const QString &icon, const QString &toolTip)
{
    QToolButton *b = new QToolButton(this);
    b->setAutoRaise(true);
    b->setIconSize(QSize(BAR_ICON, BAR_ICON));
    b->setFixedSize(32, 30);
    b->setToolTip(toolTip);
    b->setIcon(KisIconUtils::loadIcon(icon));
    return b;
}

void ChannelDockerWidget::setCanvas(KisCanvas2 * canvas)
{
    if(m_canvas == canvas)
        return;
    m_canvas = canvas;

    m_model->setCanvas(m_canvas);
    m_imageConnections.clear();

    KisWidgetWithIdleTask<QWidget>::setCanvas(canvas);

    if (m_canvas) {
        connect(m_canvas->displayColorConverter(), SIGNAL(displayConfigurationChanged()), SLOT(startUpdateCanvasProjection()));
        connect(m_model, SIGNAL(channelFlagsChanged()), m_canvas, SLOT(channelSelectionChanged()));
        KisImageSP image = m_canvas->image();
        m_imageConnections.addConnection(image.data(), SIGNAL(sigLayersChangedAsync()), &m_refreshCompressor, SLOT(start()));
        m_imageConnections.addConnection(image.data(), SIGNAL(sigNodeChanged(KisNodeSP)), &m_refreshCompressor, SLOT(start()));
        m_imageConnections.addConnection(image.data(), SIGNAL(sigRemoveNodeAsync(KisNodeSP)), &m_refreshCompressor, SLOT(start()));
        m_imageConnections.addConnection(image.data(), SIGNAL(sigNodeAddedAsync(KisNodeSP, KisNodeAdditionFlags)), &m_refreshCompressor, SLOT(start()));
    }
    m_selectedRow = -1;
    refreshRows();
    createChannelActions();
}

void ChannelDockerWidget::createChannelActions()
{
    if (m_actionsCreated || !m_canvas) return;
    KisActionManager *manager = m_canvas->viewManager()->actionManager();
    if (!manager) return;
    m_actionsCreated = true;
    for (int number = 2; number <= 9; ++number) {
        KisAction *select = manager->createAction(QStringLiteral("is_channel_%1").arg(number));
        connect(select, &QAction::triggered, this, [this, number]() { channelKey(number, false); });
        KisAction *load = manager->createAction(QStringLiteral("is_channel_load_%1").arg(number));
        connect(load, &QAction::triggered, this, [this, number]() { channelKey(number, true); });
    }
}

void ChannelDockerWidget::channelKey(int number, bool load)
{
    if (!m_canvas) return;
    refreshRows();
    const int row = number - 2; // the first row is Ctrl+2
    if (row < 0 || row >= m_view->rows.size()) return;
    if (load) {
        loadAsSelection(row, SELECTION_REPLACE);
    } else {
        rowClicked(row, false, Qt::NoModifier);
    }
}

void ChannelDockerWidget::startUpdateCanvasProjection()
{
    triggerCacheUpdate();
}

KisIdleTasksManager::TaskGuard ChannelDockerWidget::registerIdleTask(KisCanvas2 *canvas)
{
    return
        canvas->viewManager()->idleTasksManager()->
        addIdleTaskWithGuard([this](KisImageSP image) {
            const KisDisplayConfig config = m_canvas->displayColorConverter()->displayConfig();

            // the document's shape, like the Layers thumbnails (a square
            // size here squashed the image)
            const QSize previewSize = thumbnailPixels(image->size(), devicePixelRatioF());

            KisChannelsThumbnailsStrokeStrategy *strategy =
                new KisChannelsThumbnailsStrokeStrategy(image->projection(), image->bounds(),
                                                        previewSize, false, config.profile,
                                                        config.intent, config.conversionFlags);

            connect(strategy, &KisChannelsThumbnailsStrokeStrategy::compositeUpdated, this,
                    [this](const QImage &composite) { m_compositeThumbnail = composite; });
            connect(strategy, SIGNAL(thumbnailsUpdated(QVector<QImage>, const KoColorSpace*)), this, SLOT(updateImageThumbnails(QVector<QImage>, const KoColorSpace*)));

            return strategy;
        });
}

void ChannelDockerWidget::updateImageThumbnails(const QVector<QImage> &channels, const KoColorSpace *cs)
{
    // m_compositeThumbnail arrived just before, from compositeUpdated
    m_model->setChannelThumbnails(channels, cs);
    refreshRows();
}

void ChannelDockerWidget::clearCachedState()
{
    m_compositeThumbnail = QImage();
    m_model->setChannelThumbnails({}, nullptr);
}

static QString compositeName(const KoColorSpace *cs)
{
    const QString model = cs->colorModelId().id();
    if (model.startsWith("RGB")) return i18n("RGB");
    if (model.startsWith("CMYK")) return i18n("CMYK");
    if (model.startsWith("LAB")) return i18n("Lab");
    if (model.startsWith("XYZ")) return i18n("XYZ");
    if (model.startsWith("YCbCr")) return i18n("YCbCr");
    return cs->colorModelId().name();
}

void ChannelDockerWidget::refreshRows()
{
    QVector<Row> rows;
    if (m_canvas && m_canvas->image()) {
        KisImageSP image = m_canvas->image();
        KisGroupLayerSP root = image->rootLayer();
        const KoColorSpace *cs = root->colorSpace();
        const QList<KoChannelInfo *> channels = cs->channels();
        QBitArray flags = root->channelFlags();
        if (flags.isEmpty()) flags = cs->channelFlags(true, true);

        // color channels in display order; transparency is not a channel here
        QList<int> color;
        for (int pos = 0; pos < channels.size(); ++pos) {
            for (int i = 0; i < channels.size(); ++i) {
                if (channels[i]->displayPosition() == pos && channels[i]->channelType() != KoChannelInfo::ALPHA) {
                    color << i;
                }
            }
        }

        bool allVisible = true;
        for (int i : color) allVisible &= flags.testBit(i);

        int key = 2;
        if (color.size() > 1) {
            Row r;
            r.type = Row::Composite;
            r.name = compositeName(cs);
            r.shortcut = i18n("Ctrl+%1", key++);
            r.thumbnail = m_compositeThumbnail;
            r.visible = allVisible;
            r.active = allVisible;
            rows << r;
        }
        for (int i : color) {
            Row r;
            r.type = Row::Color;
            r.channel = i;
            r.name = channels[i]->name();
            r.shortcut = key <= 9 ? i18n("Ctrl+%1", key) : QString();
            ++key;
            r.thumbnail = m_model->channelThumbnail(i);
            r.visible = flags.testBit(i);
            r.active = r.visible;
            rows << r;
        }

        // saved selections: the document's alpha channels
        Q_FOREACH (KisSelectionMaskSP mask, KisAlphaChannels::channels(image)) {
            Row r;
            r.type = Row::Alpha;
            r.mask = KisNodeSP(mask);
            r.name = mask->name();
            r.shortcut = key <= 9 ? i18n("Ctrl+%1", key) : QString();
            ++key;
            if (KisSelectionSP sel = mask->selection()) {
                const QSize s = thumbnailPixels(image->size(), devicePixelRatioF());
                r.thumbnail = sel->pixelSelection()->createThumbnailUncached(s.width(), s.height(), image->bounds());
            }
            r.visible = mask->visible();
            r.active = r.visible;
            rows << r;
        }
    }

    if (m_selectedRow >= rows.size()) m_selectedRow = -1;
    m_view->rows = rows;
    m_view->selected = m_selectedRow;
    m_view->thumbBox = thumbnailBox(m_canvas && m_canvas->image() ? m_canvas->image()->size() : QSize());
    m_view->updateGeometry();
    m_view->update();

    const bool alphaSelected = m_selectedRow >= 0 && rows[m_selectedRow].type == Row::Alpha;
    m_bnDelete->setEnabled(alphaSelected);
    m_bnLoad->setEnabled(!rows.isEmpty());
    m_bnSave->setEnabled(bool(m_canvas));
}

void ChannelDockerWidget::setColorChannelsVisible(const QList<int> &visibleChannels)
{
    if (!m_canvas || !m_canvas->image()) return;
    KisGroupLayerSP root = m_canvas->image()->rootLayer();
    const KoColorSpace *cs = root->colorSpace();
    QBitArray flags = root->channelFlags();
    if (flags.isEmpty()) flags = cs->channelFlags(true, true);
    const QList<KoChannelInfo *> channels = cs->channels();
    for (int i = 0; i < channels.size(); ++i) {
        if (channels[i]->channelType() != KoChannelInfo::ALPHA) {
            flags.setBit(i, visibleChannels.contains(i));
        }
    }
    root->setChannelFlags(flags);
    m_canvas->channelSelectionChanged();
    refreshRows();
}

void ChannelDockerWidget::rowClicked(int row, bool onEye, Qt::KeyboardModifiers modifiers)
{
    const QVector<Row> &rows = m_view->rows;
    if (row < 0 || row >= rows.size()) return;
    const Row &r = rows[row];

    QList<int> allColor, visible;
    for (const Row &x : rows) {
        if (x.type == Row::Color) {
            allColor << x.channel;
            if (x.visible) visible << x.channel;
        }
    }

    if (modifiers & Qt::ControlModifier) {
        // Ctrl loads, Ctrl+Shift adds, Ctrl+Alt subtracts, Ctrl+Alt+Shift intersects
        const bool shift = modifiers & Qt::ShiftModifier;
        const bool alt = modifiers & Qt::AltModifier;
        loadAsSelection(row, shift && alt ? SELECTION_INTERSECT
                             : alt ? SELECTION_SUBTRACT
                             : shift ? SELECTION_ADD : SELECTION_REPLACE);
        return;
    }

    m_selectedRow = row;

    if (r.type == Row::Alpha) {
        if (onEye) {
            KisNodeSP mask = r.mask;
            mask->setVisible(!mask->visible());
        }
        refreshRows();
        return;
    }

    if (r.type == Row::Composite) {
        setColorChannelsVisible(onEye && r.visible ? QList<int>() : allColor);
        return;
    }

    if (onEye || (modifiers & Qt::ShiftModifier)) {
        if (visible.contains(r.channel)) visible.removeAll(r.channel);
        else visible << r.channel;
        setColorChannelsVisible(visible);
    } else {
        setColorChannelsVisible({r.channel});
    }
}

void ChannelDockerWidget::loadAsSelection(int row, SelectionAction action)
{
    if (!m_canvas || !m_canvas->image()) return;
    const QVector<Row> &rows = m_view->rows;
    if (row < 0 || row >= rows.size()) return;
    const Row r = rows[row];

    KisImageSP image = m_canvas->image();
    KisPixelSelectionSP selection;

    if (r.type == Row::Alpha) {
        KisNodeSP node = r.mask;
        KisLoadSaveSelection::loadChannel(m_canvas->viewManager(),
                                          KisSelectionMaskSP(dynamic_cast<KisSelectionMask *>(node.data())),
                                          action);
        return;
    } else {
        // brightness of one channel, or of the composite image
        image->waitForDone();
        KisPaintDeviceSP dev = image->projection();
        const KoColorSpace *cs = dev->colorSpace();
        const QRect rc = image->bounds();
        selection = new KisPixelSelection(new KisDefaultBounds(image));
        KisSequentialConstIterator src(dev, rc);
        KisSequentialIterator dst(selection, rc);
        QVector<float> values(cs->channelCount());
        while (src.nextPixel() && dst.nextPixel()) {
            quint8 v;
            if (r.type == Row::Composite) {
                v = cs->intensity8(src.rawDataConst());
            } else {
                cs->normalisedChannelsValue(src.rawDataConst(), values);
                v = quint8(qBound(0, qRound(values[r.channel] * 255.0f), 255));
            }
            *dst.rawData() = v;
        }
        selection->invalidateOutlineCache();
    }

    KisSelectionToolHelper helper(m_canvas, kundo2_i18n("Load Channel as Selection"));
    helper.selectPixelSelection(selection, action);
}

void ChannelDockerWidget::saveSelectionAsChannel()
{
    if (!m_canvas) return;
    KisLoadSaveSelection::saveSelectionToNewChannel(m_canvas->viewManager());
    m_refreshCompressor.start();
}

void ChannelDockerWidget::deleteChannel()
{
    if (!m_canvas || m_selectedRow < 0 || m_selectedRow >= m_view->rows.size()) return;
    const Row r = m_view->rows[m_selectedRow];
    if (r.type != Row::Alpha || !r.mask) return;
    m_canvas->viewManager()->nodeManager()->removeSingleNode(r.mask);
    m_selectedRow = -1;
    m_refreshCompressor.start();
}

void ChannelDockerWidget::fillPanelMenu()
{
    m_panelMenu->clear();
    auto planned = [this](const QString &text) {
        QAction *a = m_panelMenu->addAction(text);
        a->setEnabled(false);
        a->setToolTip(i18n("Not available yet"));
        return a;
    };
    const bool alphaSelected = m_selectedRow >= 0 && m_selectedRow < m_view->rows.size()
        && m_view->rows[m_selectedRow].type == Row::Alpha;

    planned(i18n("New Channel..."));
    planned(i18n("Duplicate Channel..."));
    QAction *del = m_panelMenu->addAction(i18n("Delete Channel"));
    del->setEnabled(alphaSelected);
    connect(del, &QAction::triggered, this, &ChannelDockerWidget::deleteChannel);
    m_panelMenu->addSeparator();
    planned(i18n("New Spot Channel..."));
    planned(i18n("Merge Spot Channel"));
    m_panelMenu->addSeparator();
    planned(i18n("Channel Options..."));
    m_panelMenu->addSeparator();
    {
        KisAction *split = m_canvas ? m_canvas->viewManager()->actionManager()->actionByName("separate") : nullptr;
        QAction *a = m_panelMenu->addAction(i18n("Split Channels"));
        a->setEnabled(split && split->isEnabled());
        if (split) connect(a, &QAction::triggered, split, &QAction::trigger);
    }
    planned(i18n("Merge Channels..."));
    m_panelMenu->addSeparator();
    planned(i18n("Panel Options..."));
    m_panelMenu->addSeparator();

    QDockWidget *dock = nullptr;
    for (QWidget *w = parentWidget(); w && !dock; w = w->parentWidget()) {
        dock = qobject_cast<QDockWidget *>(w);
    }
    QAction *close = m_panelMenu->addAction(i18n("Close"));
    QAction *closeGroup = m_panelMenu->addAction(i18n("Close Tab Group"));
    close->setEnabled(dock);
    closeGroup->setEnabled(dock);
    connect(close, &QAction::triggered, this, [dock]() { if (dock) dock->close(); });
    connect(closeGroup, &QAction::triggered, this, [dock]() {
        if (!dock) return;
        if (QMainWindow *mw = qobject_cast<QMainWindow *>(dock->parentWidget())) {
            Q_FOREACH (QDockWidget *other, mw->tabifiedDockWidgets(dock)) other->close();
        }
        dock->close();
    });
}
