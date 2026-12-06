/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <QToolTip>
#include <QHelpEvent>
#include <tool/KisPaintSymmetryDocument.h>
#include "PathsDockerDock.h"

#include <functional>

#include <QApplication>
#include <QFrame>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QMainWindow>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollArea>
#include <QToolButton>
#include <QVBoxLayout>

#include <klocalizedstring.h>
#include <kundo2magicstring.h>

#include <KoCanvasResourceProvider.h>
#include <KoColor.h>
#include <KoToolManager.h>
#include <KoCanvasController.h>
#include <KisViewManager.h>
#include <KisView.h>
#include <kis_canvas2.h>
#include <kis_canvas_decoration.h>
#include <kis_coordinates_converter.h>
#include <kis_default_bounds.h>
#include <kis_icon_utils.h>
#include <kis_image.h>
#include <kis_node_view_color_scheme.h>
#include <kis_painter.h>
#include <kis_pixel_selection.h>
#include <kis_selection.h>
#include <tool/kis_figure_painting_tool_helper.h>
#include <tool/kis_selection_tool_helper.h>
#include <KisSelectionTags.h>
#include <kis_action.h>
#include <kis_action_manager.h>
#include <kis_node_manager.h>
#include <KisShapeLayerUtils.h>

namespace {
constexpr int ROW_HEIGHT = 56;
constexpr int ROW_GAP = 2;
constexpr int MARGIN = 8;
constexpr int THUMB_LEFT = 12;
constexpr int BAR_ICON = 20;
constexpr int THUMB_HEIGHT = ROW_HEIGHT - 10;
const QString DecorationId = QStringLiteral("imagestudio-paths");

/// The thumbnail box for the document, shaped like the Layers panel's
QSize thumbnailBox(const QSize &imageSize)
{
    return KisNodeViewColorScheme::thumbnailBoxFor(imageSize, THUMB_HEIGHT);
}

/// Gray path area on white, in the document's shape like the Layers
/// thumbnails, at screen density
QImage pathThumbnail(const QPainterPath &path, const QSize &imageSize, qreal devicePixelRatio)
{
    if (imageSize.isEmpty()) return QImage();
    const QSize box = thumbnailBox(imageSize) * devicePixelRatio;
    const QSize s = imageSize.scaled(box, Qt::KeepAspectRatio).expandedTo(QSize(1, 1));
    QImage img(s, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::white);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(qreal(s.width()) / imageSize.width(), qreal(s.height()) / imageSize.height());
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0x80, 0x80, 0x80));
    p.drawPath(path);
    QPen pen(QColor(0x40, 0x40, 0x40), 1);
    pen.setCosmetic(true);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);
    return img;
}
}

/// Draws the selected path on the canvas as a thin blue line. With the Pen
/// tool its anchor points show hollow; with the Path Selection and Direct
/// Selection tools the selected components show their anchor points, solid
/// when selected, with the direction lines of selected anchors.
class PathsDecoration : public KisCanvasDecoration
{
public:
    explicit PathsDecoration(QPointer<KisView> view) : KisCanvasDecoration(DecorationId, view) {
        setVisible(true);
    }

    QPainterPath path;

protected:
    void drawDecoration(QPainter &gc, const QRectF &, const KisCoordinatesConverter *converter, KisCanvas2 *canvas) override {
        if (!canvas) return;
        KisImageSP image = canvas->image().toStrongRef();
        if (!image) return;
        KisImagePathsNotifier *notifier = KisImagePathsNotifier::instance();
        // read the stored path here rather than waiting for the panel to
        // refresh, so a finished drag never flashes the old outline
        QPainterPath shown;
        if (notifier->hasPreview(image.data())) {
            shown = notifier->preview(image.data());
        } else if (!path.isEmpty()) {
            const QString active = notifier->activePath(image.data());
            for (const KisImagePath &p : KisImagePaths::paths(image)) {
                if (p.name == active) { shown = p.path; break; }
            }
        }
        const QRectF marquee = notifier->marquee(image.data());
        if (shown.isEmpty() && marquee.isNull()) return;

        const QTransform toWidget = converter->imageToWidgetTransform();
        const QColor blue(0x2f, 0x8c, 0xff);
        gc.save();
        gc.setRenderHint(QPainter::Antialiasing);

        QPen line(blue, 1);
        line.setCosmetic(true);
        gc.setPen(line);
        gc.setBrush(Qt::NoBrush);
        gc.drawPath(toWidget.map(shown));

        const QString tool = KoToolManager::instance()->activeToolId();
        // the Pen and anchor point tools show every anchor; the selection
        // tools only those of the components they selected
        const bool anchorTool = tool == QLatin1String("PathAddAnchorTool")
            || tool == QLatin1String("PathDeleteAnchorTool") || tool == QLatin1String("PathConvertPointTool");
        const bool pen = tool == QLatin1String("KisToolPath");
        const bool componentTool = tool == QLatin1String("InteractionTool");
        const bool selecting = componentTool || tool == QLatin1String("PathTool") || anchorTool;
        if (pen || selecting) {
            const QList<KisImagePathComponent> comps = KisImagePaths::components(shown);
            const KisImagePathSelection sel = notifier->selection(image.data());
            gc.setRenderHint(QPainter::Antialiasing, false);
            for (int c = 0; c < comps.size(); ++c) {
                if (selecting && !anchorTool && !sel.components.contains(c)) continue;
                const QList<KisImagePathKnot> &knots = comps[c].knots;
                // direction lines first, so the anchors sit on top
                for (int k = 0; k < knots.size(); ++k) {
                    if (!sel.knots.contains(qMakePair(c, k)) || !selecting) continue;
                    if (componentTool) continue;
                    const QPointF a = toWidget.map(knots[k].anchor);
                    for (const QPointF &h : {knots[k].in, knots[k].out}) {
                        if (h == knots[k].anchor) continue;
                        const QPointF w = toWidget.map(h);
                        gc.setRenderHint(QPainter::Antialiasing, true);
                        gc.setPen(line);
                        gc.drawLine(a, w);
                        gc.setPen(Qt::NoPen);
                        gc.setBrush(blue);
                        gc.drawEllipse(w, 3.0, 3.0);
                        gc.setBrush(Qt::NoBrush);
                        gc.setRenderHint(QPainter::Antialiasing, false);
                    }
                }
                for (int k = 0; k < knots.size(); ++k) {
                    const QPointF a = toWidget.map(knots[k].anchor);
                    const bool solid = selecting && sel.knots.contains(qMakePair(c, k));
                    const QRectF box(qRound(a.x()) - 3, qRound(a.y()) - 3, 6, 6);
                    gc.setPen(QPen(blue, 1));
                    gc.setBrush(solid ? QBrush(blue) : QBrush(Qt::white));
                    gc.drawRect(box);
                }
            }
        }

        if (!marquee.isNull()) {
            gc.setRenderHint(QPainter::Antialiasing, false);
            QPen dash(QColor(0x20, 0x20, 0x20), 1, Qt::DashLine);
            dash.setCosmetic(true);
            gc.setBrush(Qt::NoBrush);
            gc.setPen(QPen(QColor(255, 255, 255, 200), 1));
            gc.drawPolygon(toWidget.map(QPolygonF(marquee)));
            gc.setPen(dash);
            gc.drawPolygon(toWidget.map(QPolygonF(marquee)));
        }
        gc.restore();
    }
};

/// Paints the path rows like the Layers panel and reports clicks.
class PathRowsView : public QWidget
{
public:
    struct Row {
        QString name;
        QImage thumbnail;
        bool workPath {false};
        bool symmetry {false};    ///< the active paint symmetry: butterfly badge
    };

    explicit PathRowsView(QWidget *parent) : QWidget(parent) {}

    QVector<Row> rows;
    int selected {-1};
    QSize thumbBox {THUMB_HEIGHT, THUMB_HEIGHT};
    std::function<void(int)> onClick;          ///< -1 for empty space
    std::function<void(int)> onDoubleClick;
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
    bool event(QEvent *e) override {
        if (e->type() == QEvent::ToolTip) {
            // the classic editor's label for the path thumbnail
            QHelpEvent *help = static_cast<QHelpEvent *>(e);
            const int row = rowAt(help->pos());
            const int x = help->pos().x();
            if (row >= 0 && x >= (MARGIN + THUMB_LEFT) && x < (MARGIN + THUMB_LEFT) + thumbBox.width()) {
                QToolTip::showText(help->globalPos(), i18n("Path thumbnail"), this);
            } else {
                QToolTip::hideText();
                e->ignore();
            }
            return true;
        }
        return QWidget::event(e);
    }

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
        const QColor activeTile = blend(text, window, 0.22);

        for (int i = 0; i < rows.size(); ++i) {
            const Row &r = rows[i];
            const QRect rr(MARGIN, MARGIN + i * (ROW_HEIGHT + ROW_GAP), width() - 2 * MARGIN, ROW_HEIGHT);
            p.fillRect(rr.adjusted(0, 0, 0, ROW_GAP), gap);
            p.fillRect(rr, i == selected ? activeTile : tile);

            QRect thumb(rr.left() + THUMB_LEFT, rr.top() + 5, thumbBox.width(), thumbBox.height());
            if (!r.thumbnail.isNull()) {
                const QSize s = r.thumbnail.size().scaled(thumb.size(), Qt::KeepAspectRatio);
                thumb = QRect(thumb.left() + (thumb.width() - s.width()) / 2,
                              thumb.top() + (thumb.height() - s.height()) / 2, s.width(), s.height());
                p.drawImage(thumb, r.thumbnail);
            } else {
                p.fillRect(thumb, Qt::white);
            }
            p.setPen(QColor(0x30, 0x30, 0x30));
            p.setBrush(Qt::NoBrush);
            p.drawRect(thumb.adjusted(0, 0, -1, -1));
            if (r.symmetry) {
                // Photoshop marks the active symmetry path with a butterfly in the thumbnail corner
                const QRect badge(thumb.right() - 15, thumb.bottom() - 15, 16, 16);
                p.save();
                p.setRenderHint(QPainter::Antialiasing);
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(0x2f, 0x2f, 0x2f));
                p.drawRoundedRect(QRectF(badge).adjusted(-1, -1, 1, 1), 3, 3);
                p.restore();
                KisIconUtils::loadIcon(QStringLiteral("symmetry_path_badge")).paint(&p, badge.adjusted(1, 1, -1, -1));
            }

            const int textLeft = rr.left() + THUMB_LEFT + thumbBox.width() + 12;
            QFont f = font();
            f.setItalic(r.workPath);
            p.setFont(f);
            p.setPen(text);
            p.drawText(QRect(textLeft, rr.top(), rr.right() - textLeft - 8, rr.height()),
                       Qt::AlignVCenter | Qt::AlignLeft, r.name);
        }
    }

    void mousePressEvent(QMouseEvent *e) override {
        const int row = rowAt(e->pos());
        if (e->button() == Qt::RightButton) {
            if (row >= 0 && onClick) onClick(row);
            if (onContextMenu) onContextMenu(e->globalPosition().toPoint());
            return;
        }
        if (e->button() == Qt::LeftButton && onClick) onClick(row);
    }

    void mouseDoubleClickEvent(QMouseEvent *e) override {
        const int row = rowAt(e->pos());
        if (row >= 0 && e->button() == Qt::LeftButton && onDoubleClick) onDoubleClick(row);
    }
};

PathsDockerDock::PathsDockerDock()
{
    setWindowTitle(i18n("Paths"));

    QWidget *page = new QWidget(this);

    m_view = new PathRowsView(page);
    m_view->onClick = [this](int row) { selectRow(row); };
    m_view->onDoubleClick = [this](int row) { rowDoubleClicked(row); };
    m_view->onContextMenu = [this](QPoint global) {
        fillPanelMenu();
        m_panelMenu->exec(global);
    };

    QScrollArea *scroll = new QScrollArea(page);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setWidget(m_view);

    m_bnFill = makeBarButton("path_fill", i18n("Fill path with foreground color"));
    m_bnStroke = makeBarButton("path_stroke", i18n("Stroke path with brush"));
    m_bnLoad = makeBarButton("channel_load_selection", i18n("Load path as a selection"));
    m_bnFromSelection = makeBarButton("path_from_selection", i18n("Make work path from selection"));
    m_bnMask = makeBarButton("layer_mask", i18n("Add a mask"));
    m_bnMask->setEnabled(false);
    m_bnNew = makeBarButton("layer_new", i18n("Create new path"));
    m_bnDelete = makeBarButton("layer_delete", i18n("Delete current path"));
    connect(m_bnFill, &QToolButton::clicked, this, [this]() { fillPath(); });
    connect(m_bnStroke, &QToolButton::clicked, this, [this]() { strokePath(); });
    connect(m_bnLoad, &QToolButton::clicked, this, [this]() { loadAsSelection(); });
    connect(m_bnFromSelection, &QToolButton::clicked, this, [this]() { makeWorkPathFromSelection(); });
    connect(m_bnNew, &QToolButton::clicked, this, [this]() {
        newPath();
        // Alt-click names the new path straight away
        if (QApplication::keyboardModifiers() & Qt::AltModifier) renamePath(m_selectedRow);
    });
    connect(m_bnDelete, &QToolButton::clicked, this, [this]() { deletePath(); });

    QHBoxLayout *bar = new QHBoxLayout();
    bar->setContentsMargins(6, 5, 8, 5);
    bar->setSpacing(0);
    bar->addStretch(1);
    for (QToolButton *b : {m_bnFill, m_bnStroke, m_bnLoad, m_bnFromSelection, m_bnMask, m_bnNew, m_bnDelete}) {
        bar->addWidget(b);
    }

    QFrame *rule = new QFrame(page);
    rule->setFixedHeight(1);
    rule->setAutoFillBackground(true);
    QPalette rulePalette = rule->palette();
    rulePalette.setColor(QPalette::Window, palette().color(QPalette::Window).darker(135));
    rule->setPalette(rulePalette);

    QVBoxLayout *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(scroll, 1);
    layout->addWidget(rule);
    layout->addLayout(bar);
    setWidget(page);

    // the panel menu; the dock's tab strip shows it from this property
    m_panelMenu = new QMenu(this);
    connect(m_panelMenu, &QMenu::aboutToShow, this, [this]() { fillPanelMenu(); });
    setProperty("imagestudioPanelMenu", QVariant::fromValue<QObject *>(m_panelMenu));

    connect(KisImagePathsNotifier::instance(), &KisImagePathsNotifier::pathsChanged, this, [this](KisImage *image) {
        if (!m_canvas || !m_canvas->image() || m_canvas->image().data() != image) return;
        // the Pen tool names the path it drew into; select it like the classic editor
        const QString active = KisImagePathsNotifier::instance()->activePath(image);
        const QList<KisImagePath> paths = currentPaths();
        m_selectedRow = -1;
        for (int i = 0; i < paths.size(); ++i) {
            if (!active.isEmpty() && paths[i].name == active) { m_selectedRow = i; break; }
        }
        refreshRows();
    });

    // anchor points follow the tool and the path selection tools' picks
    connect(KisImagePathsNotifier::instance(), &KisImagePathsNotifier::selectionChanged, this, [this](KisImage *image) {
        if (m_canvas && m_canvas->image() && m_canvas->image().data() == image) m_canvas->updateCanvasDecorations();
    });
    connect(KoToolManager::instance(), &KoToolManager::changedTool, this, [this]() {
        if (m_canvas) m_canvas->updateCanvasDecorations();
    });
    connect(KisImagePathsNotifier::instance(), &KisImagePathsNotifier::symmetryChanged, this, [this](KisImage *image) {
        if (m_canvas && m_canvas->image() && m_canvas->image().data() == image) refreshRows();
    });

    refreshRows();
}

QToolButton *PathsDockerDock::makeBarButton(const QString &icon, const QString &toolTip)
{
    QToolButton *b = new QToolButton(this);
    b->setAutoRaise(true);
    b->setIconSize(QSize(BAR_ICON, BAR_ICON));
    b->setFixedSize(32, 30);
    b->setToolTip(toolTip);
    b->setIcon(KisIconUtils::loadIcon(icon));
    return b;
}

void PathsDockerDock::setCanvas(KoCanvasBase *canvas)
{
    if (m_canvas == canvas) return;
    if (m_canvas) {
        m_canvas->disconnectCanvasObserver(this);
        if (m_decoration) {
            m_decoration->path = QPainterPath();
            m_canvas->updateCanvasDecorations();
        }
    }
    m_canvas = canvas ? dynamic_cast<KisCanvas2 *>(canvas) : nullptr;
    m_decoration = nullptr;
    m_selectedRow = -1;

    if (m_canvas) {
        KisCanvasDecorationSP deco = m_canvas->decoration(DecorationId);
        if (!deco) {
            deco = new PathsDecoration(m_canvas->imageView());
            m_canvas->addDecoration(deco);
        }
        m_decoration = dynamic_cast<PathsDecoration *>(deco.data());
    }
    setEnabled(bool(m_canvas));
    for (const QMetaObject::Connection &c : qAsConst(m_canvasConnections)) disconnect(c);
    m_canvasConnections.clear();
    if (m_canvas && m_canvas->viewManager() && m_canvas->viewManager()->nodeManager()) {
        // the shape path row follows the active layer and its edits
        m_canvasConnections << connect(m_canvas->viewManager()->nodeManager(), &KisNodeManager::sigNodeActivated,
                                       this, [this]() {
            if (m_selectedRow >= currentPaths().size()) m_selectedRow = -1;
            refreshRows();
        });
        if (KisImageSP image = m_canvas->image()) {
            m_canvasConnections << connect(image.data(), &KisImage::sigImageModified, this, [this]() {
                if (shapePathNode()) refreshRows();
            });
        }
    }
    refreshRows();
    createPathActions();
}

void PathsDockerDock::createPathActions()
{
    if (m_actionsCreated || !m_canvas) return;
    KisActionManager *manager = m_canvas->viewManager()->actionManager();
    if (!manager) return;
    m_actionsCreated = true;
    // Ctrl+Enter loads the selected path as a selection
    KisAction *load = manager->createAction(QStringLiteral("is_path_to_selection"));
    connect(load, &QAction::triggered, this, [this]() {
        // with no path selected, the Work Path the Pen tool just drew
        if (m_selectedRow < 0) {
            const QList<KisImagePath> paths = currentPaths();
            for (int i = 0; i < paths.size(); ++i) {
                if (paths[i].isWorkPath) { m_selectedRow = i; refreshRows(); break; }
            }
        }
        loadAsSelection();
    });
    connect(KisImagePathsNotifier::instance(), &KisImagePathsNotifier::targetPathShownChanged, this, [this]() { refreshRows(); });
}

KisNodeSP PathsDockerDock::shapePathNode() const
{
    KisNodeSP node = m_canvas && m_canvas->viewManager() ? m_canvas->viewManager()->activeNode() : KisNodeSP();
    return KisShapeLayerUtils::isShapeLayer(node) ? node : KisNodeSP();
}

QString PathsDockerDock::shapePathName() const
{
    KisNodeSP node = shapePathNode();
    return node ? i18nc("Paths panel row of a shape layer", "%1 Shape Path", node->name()) : QString();
}

void PathsDockerDock::unsetCanvas()
{
    setCanvas(nullptr);
}

QList<KisImagePath> PathsDockerDock::currentPaths() const
{
    if (!m_canvas || !m_canvas->image()) return {};
    return KisImagePaths::paths(m_canvas->image());
}

bool PathsDockerDock::selectedPath(KisImagePath *out) const
{
    const QList<KisImagePath> paths = currentPaths();
    if (m_selectedRow >= 0 && m_selectedRow == paths.size() && shapePathNode()) {
        // the active shape layer's outline (its vector mask in the classic editor)
        KisImagePath shapePath;
        shapePath.name = shapePathName();
        shapePath.path = KisShapeLayerUtils::outline(shapePathNode());
        if (shapePath.path.isEmpty()) return false;
        *out = shapePath;
        return true;
    }
    if (m_selectedRow < 0 || m_selectedRow >= paths.size() || paths[m_selectedRow].path.isEmpty()) return false;
    *out = paths[m_selectedRow];
    return true;
}

void PathsDockerDock::setPaths(const QList<KisImagePath> &paths, const KUndo2MagicString &undoText)
{
    if (!m_canvas || !m_canvas->image()) return;
    KisImagePaths::setPaths(m_canvas->image(), paths, undoText);
    refreshRows();
}

void PathsDockerDock::refreshRows()
{
    QVector<PathRowsView::Row> rows;
    const QList<KisImagePath> paths = currentPaths();
    const QSize imageSize = m_canvas && m_canvas->image() ? m_canvas->image()->size() : QSize();
    const QString symmetryPath = m_canvas && m_canvas->image()
        ? KisPaintSymmetryDocument::activeName(m_canvas->image()) : QString();
    for (const KisImagePath &path : paths) {
        PathRowsView::Row r;
        r.name = path.name;
        r.workPath = path.isWorkPath;
        r.symmetry = !symmetryPath.isEmpty() && path.name == symmetryPath;
        r.thumbnail = pathThumbnail(path.path, imageSize, devicePixelRatioF());
        rows << r;
    }
    // ImageStudio: with a shape layer selected its outline is listed last,
    // in italics, as "<layer> Shape Path" like the classic editor
    const bool hasShapeRow = bool(shapePathNode());
    if (hasShapeRow) {
        PathRowsView::Row r;
        r.name = shapePathName();
        r.workPath = true;
        r.thumbnail = pathThumbnail(KisShapeLayerUtils::outline(shapePathNode()), imageSize, devicePixelRatioF());
        rows << r;
    }
    if (m_selectedRow >= rows.size()) m_selectedRow = -1;
    const bool shapeRowSelected = hasShapeRow && m_selectedRow == paths.size();

    m_view->rows = rows;
    m_view->selected = m_selectedRow;
    m_view->thumbBox = thumbnailBox(imageSize);
    if (m_canvas && m_canvas->image()) {
        // the shape path is edited through its layer, so the Pen doesn't target it
        KisImagePathsNotifier::instance()->setActivePath(m_canvas->image().data(),
            m_selectedRow >= 0 && !shapeRowSelected ? paths[m_selectedRow].name : QString());
    }
    m_view->updateGeometry();
    m_view->update();

    const bool hasPath = m_selectedRow >= 0;
    const bool hasSelection = m_canvas && m_canvas->viewManager() && m_canvas->viewManager()->selection();
    m_bnFill->setEnabled(hasPath);
    m_bnStroke->setEnabled(hasPath);
    m_bnLoad->setEnabled(hasPath);
    m_bnFromSelection->setEnabled(hasSelection);
    m_bnNew->setEnabled(bool(m_canvas));
    m_bnDelete->setEnabled(hasPath && !shapeRowSelected);

    if (m_decoration) {
        const bool targetShown = KisImagePathsNotifier::instance()->targetPathShown();
        const QPainterPath shown = hasPath && targetShown && !shapeRowSelected ? paths[m_selectedRow].path : QPainterPath();
        if (shown != m_decoration->path) {
            m_decoration->path = shown;
            m_canvas->updateCanvasDecorations();
        }
    }
}

void PathsDockerDock::selectRow(int row)
{
    const Qt::KeyboardModifiers mods = QApplication::keyboardModifiers();
    if ((mods & Qt::ControlModifier) && row >= 0) {
        // Ctrl loads, Ctrl+Shift adds, Ctrl+Alt subtracts, Ctrl+Shift+Alt intersects
        const bool shift = mods & Qt::ShiftModifier;
        const bool alt = mods & Qt::AltModifier;
        m_selectedRow = row;
        refreshRows();
        loadAsSelection(shift && alt ? SELECTION_INTERSECT
                        : alt ? SELECTION_SUBTRACT
                        : shift ? SELECTION_ADD : SELECTION_REPLACE);
        return;
    }
    m_selectedRow = row;
    refreshRows();
}

void PathsDockerDock::rowDoubleClicked(int row)
{
    const QList<KisImagePath> paths = currentPaths();
    if (row == paths.size() && shapePathNode()) {
        // Save Path: the shape's outline becomes a saved path
        QList<KisImagePath> copy = paths;
        KisImagePath saved;
        saved.name = KisImagePaths::nextPathName(paths);
        saved.path = KisShapeLayerUtils::outline(shapePathNode());
        copy << saved;
        m_selectedRow = copy.size() - 1;
        setPaths(copy, kundo2_i18n("Save Path"));
        return;
    }
    if (row < 0 || row >= paths.size()) return;
    if (paths[row].isWorkPath) savePath(row);
    else renamePath(row);
}

void PathsDockerDock::savePath(int row)
{
    QList<KisImagePath> paths = currentPaths();
    if (row < 0 || row >= paths.size() || !paths[row].isWorkPath) return;
    bool ok = false;
    const QString name = QInputDialog::getText(this, i18n("Save Path"), i18n("Name:"), QLineEdit::Normal,
                                               KisImagePaths::nextPathName(paths), &ok);
    if (!ok || name.isEmpty()) return;
    KisImagePath saved = paths.takeAt(row);
    saved.isWorkPath = false;
    saved.name = name;
    paths.append(saved);
    m_selectedRow = paths.size() - 1;
    setPaths(paths, kundo2_i18n("Save Path"));
}

void PathsDockerDock::renamePath(int row)
{
    QList<KisImagePath> paths = currentPaths();
    if (row < 0 || row >= paths.size() || paths[row].isWorkPath) return;
    bool ok = false;
    const QString name = QInputDialog::getText(this, i18n("Rename Path"), i18n("Name:"), QLineEdit::Normal,
                                               paths[row].name, &ok);
    if (!ok || name.isEmpty() || name == paths[row].name) return;
    const QString old = paths[row].name;
    paths[row].name = name;
    // the active / last used symmetry follows its path's new name
    KisImageSymmetryState state = KisImagePaths::symmetryState(m_canvas->image());
    if (state.active == old || state.last == old) {
        if (state.active == old) state.active = name;
        if (state.last == old) state.last = name;
        KisImagePaths::setPathsAndSymmetry(m_canvas->image(), paths, state, kundo2_i18n("Rename Path"));
        refreshRows();
        return;
    }
    setPaths(paths, kundo2_i18n("Rename Path"));
}

void PathsDockerDock::newPath()
{
    QList<KisImagePath> paths = currentPaths();
    KisImagePath p;
    p.name = KisImagePaths::nextPathName(paths);
    paths.append(p);
    m_selectedRow = paths.size() - 1;
    setPaths(paths, kundo2_i18n("New Path"));
}

void PathsDockerDock::duplicatePath()
{
    QList<KisImagePath> paths = currentPaths();
    if (m_selectedRow < 0 || m_selectedRow >= paths.size()) return;
    KisImagePath copy = paths[m_selectedRow];
    copy.isWorkPath = false;
    copy.name = copy.name + i18n(" copy");
    paths.append(copy);
    m_selectedRow = paths.size() - 1;
    setPaths(paths, kundo2_i18n("Duplicate Path"));
}

void PathsDockerDock::deletePath()
{
    QList<KisImagePath> paths = currentPaths();
    if (m_selectedRow < 0 || m_selectedRow >= paths.size()) return;
    paths.removeAt(m_selectedRow);
    m_selectedRow = -1;
    setPaths(paths, kundo2_i18n("Delete Path"));
}

void PathsDockerDock::fillPath()
{
    KisImagePath path;
    if (!m_canvas || !selectedPath(&path)) return;
    KisNodeSP node = m_canvas->viewManager()->activeNode();
    if (!node || !node->paintDevice() || node->inherits("KisShapeLayer")) return;
    KisFigurePaintingToolHelper helper(kundo2_i18n("Fill Path"), m_canvas->image(), node,
                                       m_canvas->resourceManager(),
                                       KisToolShapeUtils::StrokeStyleNone,
                                       KisToolShapeUtils::FillStyleForegroundColor);
    helper.paintPainterPath(path.path);
}

void PathsDockerDock::strokePath()
{
    KisImagePath path;
    if (!m_canvas || !selectedPath(&path)) return;
    KisNodeSP node = m_canvas->viewManager()->activeNode();
    if (!node || !node->paintDevice() || node->inherits("KisShapeLayer")) return;
    KisFigurePaintingToolHelper helper(kundo2_i18n("Stroke Path"), m_canvas->image(), node,
                                       m_canvas->resourceManager(),
                                       KisToolShapeUtils::StrokeStyleForeground,
                                       KisToolShapeUtils::FillStyleNone);
    helper.paintPainterPath(path.path);
}

void PathsDockerDock::loadAsSelection(SelectionAction action)
{
    KisImagePath path;
    if (!m_canvas || !selectedPath(&path)) return;
    KisImageSP image = m_canvas->image();
    KisPixelSelectionSP selection = new KisPixelSelection(new KisDefaultBounds(image));
    {
        KisPainter painter(selection);
        painter.setPaintColor(KoColor(Qt::black, selection->colorSpace()));
        painter.setAntiAliasPolygonFill(true);
        painter.setFillStyle(KisPainter::FillStyleForegroundColor);
        painter.setStrokeStyle(KisPainter::StrokeStyleNone);
        QPainterPath filled = path.path;
        filled.setFillRule(Qt::WindingFill);
        painter.fillPainterPath(filled);
    }
    selection->invalidateOutlineCache();
    KisSelectionToolHelper helper(m_canvas, kundo2_i18n("Load Path as Selection"));
    helper.selectPixelSelection(selection, action);
}

void PathsDockerDock::makeWorkPathFromSelection()
{
    if (!m_canvas || !m_canvas->image()) return;
    KisSelectionSP selection = m_canvas->viewManager()->selection();
    if (!selection) return;
    KisPixelSelectionSP pixels = selection->projection();
    if (!pixels->outlineCacheValid()) pixels->recalculateOutlineCache();
    const QPainterPath outline = pixels->outlineCache();
    if (outline.isEmpty()) return;

    QList<KisImagePath> paths = currentPaths();
    for (int i = paths.size() - 1; i >= 0; --i) {
        if (paths[i].isWorkPath) paths.removeAt(i);
    }
    KisImagePath work;
    work.isWorkPath = true;
    work.name = i18n("Work Path");
    work.path = outline;
    paths.prepend(work);
    m_selectedRow = 0;
    setPaths(paths, kundo2_i18n("Make Work Path"));
}

void PathsDockerDock::fillPanelMenu()
{
    m_panelMenu->clear();
    auto planned = [this](const QString &text) {
        QAction *a = m_panelMenu->addAction(text);
        a->setEnabled(false);
        a->setToolTip(i18n("Not available yet"));
        return a;
    };
    auto item = [this](const QString &text, bool enabled, std::function<void()> fn) {
        QAction *a = m_panelMenu->addAction(text);
        a->setEnabled(enabled);
        connect(a, &QAction::triggered, this, fn);
        return a;
    };

    const QList<KisImagePath> paths = currentPaths();
    const bool hasPath = m_selectedRow >= 0 && m_selectedRow < paths.size();
    const bool isWork = hasPath && paths[m_selectedRow].isWorkPath;
    const bool hasSelection = m_canvas && m_canvas->viewManager()->selection();

    if (isWork) {
        item(i18n("Save Path..."), true, [this]() { savePath(m_selectedRow); });
    } else {
        item(i18n("New Path..."), bool(m_canvas), [this]() { newPath(); });
    }
    item(i18n("Duplicate Path..."), hasPath && !isWork, [this]() { duplicatePath(); });
    item(i18n("Delete Path"), hasPath, [this]() { deletePath(); });
    m_panelMenu->addSeparator();
    item(i18n("Make Work Path..."), hasSelection, [this]() { makeWorkPathFromSelection(); });
    m_panelMenu->addSeparator();
    item(i18n("Make Selection..."), hasPath, [this]() { loadAsSelection(); });
    item(i18n("Fill Path..."), hasPath, [this]() { fillPath(); });
    item(i18n("Stroke Path..."), hasPath, [this]() { strokePath(); });
    m_panelMenu->addSeparator();
    {
        KisImageSP image = m_canvas ? KisImageSP(m_canvas->image()) : KisImageSP();
        const QString symmetryPath = image ? KisPaintSymmetryDocument::activeName(image) : QString();
        const QString selectedName = hasPath ? paths[m_selectedRow].name : QString();
        const bool selectedIsSymmetry = hasPath && selectedName == symmetryPath;
        item(i18n("Make Symmetry Path"), hasPath && !paths[m_selectedRow].path.isEmpty() && !selectedIsSymmetry,
             [this, selectedName]() {
                 if (m_canvas && m_canvas->image()) KisPaintSymmetryDocument::makeActive(m_canvas->image(), selectedName);
             });
        item(i18n("Disable Symmetry"), !symmetryPath.isEmpty(), [this]() {
            if (m_canvas && m_canvas->image()) KisPaintSymmetryDocument::turnOff(m_canvas->image());
        });
    }
    m_panelMenu->addSeparator();
    planned(i18n("Clipping Path..."));
    m_panelMenu->addSeparator();
    planned(i18n("Panel Options..."));
    m_panelMenu->addSeparator();

    item(i18n("Close"), true, [this]() { close(); });
    item(i18n("Close Tab Group"), true, [this]() {
        if (QMainWindow *mw = qobject_cast<QMainWindow *>(parentWidget())) {
            Q_FOREACH (QDockWidget *other, mw->tabifiedDockWidgets(this)) other->close();
        }
        close();
    });
}
