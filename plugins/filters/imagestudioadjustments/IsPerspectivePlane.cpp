/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "IsPerspectivePlane.h"
#include "IsPerspectiveEngine.h"

#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDialog>
#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHash>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QMutex>
#include <QMutexLocker>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSpinBox>
#include <QStackedWidget>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QtMath>

#include <KoColor.h>
#include <KoColorSpaceRegistry.h>
#include <kis_color_button.h>
#include <kis_paint_device.h>
#include <filter/kis_filter_category_ids.h>
#include <filter/kis_filter_configuration.h>

#include <KisGlobalResourcesInterface.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>

namespace
{

// ------------------------------------------------------------------ pasted images
// The clipboard image of a session is kept here, not in the configuration:
// the last configuration is written to the settings file and must stay small.

QMutex s_clipMutex;
QHash<QString, QImage> &clipCache()
{
    static QHash<QString, QImage> cache;
    return cache;
}

QString rememberClip(const QImage &img)
{
    if (img.isNull()) return QString();
    const QString key = QString("%1-%2x%3").arg(qHash(QByteArray(reinterpret_cast<const char *>(img.constBits()), int(img.sizeInBytes())))).arg(img.width()).arg(img.height());
    QMutexLocker l(&s_clipMutex);
    if (clipCache().size() > 8) clipCache().clear();
    clipCache().insert(key, img);
    return key;
}

QImage recallClip(const QString &key)
{
    QMutexLocker l(&s_clipMutex);
    return clipCache().value(key);
}

// ------------------------------------------------------------------ tools

enum Tool { EditPlane, CreatePlane, Marquee, Stamp, Brush, Transform, Eyedropper, Measure, Hand, Zoom, ToolCount };

const char *const kToolKeys = "VCMSBTIRHZ";

QString toolTipFor(Tool t)
{
    switch (t) {
    case EditPlane: return i18n("Edit Plane Tool (V)");
    case CreatePlane: return i18n("Create Plane Tool (C)");
    case Marquee: return i18n("Marquee Tool (M)");
    case Stamp: return i18n("Stamp Tool (S)");
    case Brush: return i18n("Brush Tool (B)");
    case Transform: return i18n("Transform Tool (T)");
    case Eyedropper: return i18n("Eyedropper Tool (I)");
    case Measure: return i18n("Measure Tool (R)");
    case Hand: return i18n("Hand Tool (H)");
    case Zoom: return i18n("Zoom Tool (Z)");
    default: return QString();
    }
}

QString toolHint(Tool t)
{
    switch (t) {
    case EditPlane: return i18n("Click a plane to select it. Drag a corner or edge node to reshape or resize it, drag inside to move it. Ctrl-drag an edge node to tear off a new plane; Alt-drag the far edge node of a torn-off plane to change its angle.");
    case CreatePlane: return i18n("Click four corner nodes to define a plane. Backspace removes the last node. Ctrl-drag an edge node to tear off a new plane.");
    case Marquee: return i18n("Drag in a plane to select. Alt-drag a selection to copy it. Ctrl-drag a selection to fill it from where you drag to. Shift constrains to the plane grid. Double-click selects the whole plane.");
    case Stamp: return i18n("Alt-click to set the source point, then drag to paint with it in perspective.");
    case Brush: return i18n("Drag to paint in perspective. Click a point, then Shift-click another to paint a straight line along the plane.");
    case Transform: return i18n("Drag inside the floating selection to move it, drag a corner node to scale it, drag just outside a corner to rotate it.");
    case Eyedropper: return i18n("Click in the image to pick the brush color.");
    case Measure: return i18n("Drag in a plane to measure. Drag an end point to change a measurement. Backspace deletes the selected measurement.");
    case Hand: return i18n("Drag to move the view.");
    case Zoom: return i18n("Click to zoom in, Alt-click to zoom out.");
    default: return QString();
    }
}

/// tool icons, drawn (our own art, PS-like shapes)
QIcon toolIcon(Tool t)
{
    QPixmap pm(44, 44);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.scale(2, 2);
    const QColor ink(221, 221, 221);
    const QColor accent(156, 195, 255);
    QPen pen(ink, 1.4);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    switch (t) {
    case EditPlane: {
        QPainterPath a;
        a.moveTo(5, 3); a.lineTo(5, 16); a.lineTo(8.5, 13); a.lineTo(11, 18); a.lineTo(13, 17);
        a.lineTo(10.5, 12); a.lineTo(15, 12); a.closeSubpath();
        p.fillPath(a, ink);
        p.setPen(QPen(accent, 1));
        p.drawPolygon(QPolygonF({QPointF(12, 3), QPointF(19, 4.5), QPointF(19, 10), QPointF(12, 9)}));
        break;
    }
    case CreatePlane:
        p.drawPolygon(QPolygonF({QPointF(3, 8), QPointF(12, 4), QPointF(19, 7), QPointF(10, 11)}));
        p.drawPolyline(QPolygonF({QPointF(3, 8), QPointF(3, 15), QPointF(10, 19), QPointF(10, 11)}));
        p.setPen(QPen(accent, 1.6));
        p.drawLine(QPointF(15, 15.5), QPointF(20, 15.5));
        p.drawLine(QPointF(17.5, 13), QPointF(17.5, 18));
        break;
    case Marquee:
        p.setPen(QPen(ink, 1.4, Qt::DashLine));
        p.drawRect(QRectF(4, 5, 14, 12));
        break;
    case Stamp: {
        QPainterPath a;
        a.addRect(9, 3, 4, 6);
        a.addRect(5, 9, 12, 3);
        a.addRect(4, 13, 14, 3);
        p.fillPath(a, ink);
        p.drawLine(QPointF(3, 18.5), QPointF(19, 18.5));
        break;
    }
    case Brush: {
        QPainterPath a;
        a.moveTo(17, 3); a.lineTo(19, 5); a.lineTo(11, 14); a.lineTo(9, 12); a.closeSubpath();
        a.moveTo(8, 13); a.cubicTo(6, 13, 4, 15, 4, 18); a.cubicTo(6, 18, 9, 17, 9, 15); a.closeSubpath();
        p.fillPath(a, ink);
        break;
    }
    case Transform:
        p.setPen(QPen(ink, 1.2, Qt::DashLine));
        p.drawRect(QRectF(5, 6, 12, 10));
        p.fillRect(QRectF(3, 4, 4, 4), ink);
        p.fillRect(QRectF(15, 14, 4, 4), ink);
        break;
    case Eyedropper: {
        QPainterPath a;
        a.moveTo(16, 3); a.lineTo(19, 6); a.lineTo(16, 9); a.lineTo(15, 8); a.lineTo(8, 15);
        a.lineTo(5, 16); a.lineTo(6, 13); a.lineTo(13, 6); a.lineTo(12, 5); a.closeSubpath();
        p.fillPath(a, ink);
        break;
    }
    case Measure:
        p.drawPolygon(QPolygonF({QPointF(3, 16), QPointF(16, 3), QPointF(19, 6), QPointF(6, 19)}));
        p.drawLine(QPointF(7, 12), QPointF(9, 14));
        p.drawLine(QPointF(10, 9), QPointF(12, 11));
        p.drawLine(QPointF(13, 6), QPointF(15, 8));
        break;
    case Hand: {
        QPainterPath a;
        a.moveTo(7, 11); a.lineTo(7, 5.5); a.quadTo(8.2, 4.3, 9.4, 5.5); a.lineTo(9.4, 10);
        a.lineTo(9.4, 4); a.quadTo(10.6, 2.8, 11.8, 4); a.lineTo(11.8, 10);
        a.lineTo(11.8, 5); a.quadTo(13, 3.8, 14.2, 5); a.lineTo(14.2, 11);
        a.lineTo(14.2, 7.5); a.quadTo(15.4, 6.3, 16.6, 7.5); a.lineTo(16.6, 14);
        a.cubicTo(16.6, 17, 14.6, 19, 11.6, 19); a.lineTo(10.6, 19);
        a.cubicTo(8.6, 19, 7.6, 18, 6.1, 16); a.lineTo(5, 13); a.quadTo(5.5, 10.5, 7, 11.5);
        a.closeSubpath();
        p.fillPath(a, ink);
        break;
    }
    case Zoom:
        p.setPen(QPen(ink, 1.7));
        p.drawEllipse(QPointF(9, 9), 5.5, 5.5);
        p.setPen(QPen(ink, 2.4));
        p.drawLine(QPointF(13, 13), QPointF(19, 19));
        break;
    default:
        break;
    }
    p.end();
    return QIcon(pm);
}

QComboBox *healBox(QWidget *parent)
{
    QComboBox *c = new QComboBox(parent);
    c->addItems({i18n("Off"), i18n("Luminance"), i18n("On")});
    return c;
}

QSpinBox *spin(QWidget *parent, int lo, int hi, int val, const QString &suffix = QString())
{
    QSpinBox *s = new QSpinBox(parent);
    s->setRange(lo, hi);
    s->setValue(val);
    s->setSuffix(suffix);
    s->setKeyboardTracking(false);
    return s;
}

QWidget *row(QWidget *parent, QList<QPair<QString, QWidget *>> items)
{
    QWidget *w = new QWidget(parent);
    QHBoxLayout *l = new QHBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(6);
    for (const auto &it : items) {
        if (!it.first.isEmpty()) l->addWidget(new QLabel(it.first, w));
        l->addWidget(it.second);
        l->addSpacing(10);
    }
    l->addStretch(1);
    return w;
}

inline QPointF posOf(const QMouseEvent *e)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    return e->position();
#else
    return e->localPos();
#endif
}

QPointF unitOf(const QPointF &p)
{
    const double l = std::hypot(p.x(), p.y());
    return l > 0 ? p / l : QPointF();
}

class Workspace;

class Canvas : public QWidget
{
public:
    explicit Canvas(Workspace *w);
    Workspace *ws;

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
    void resizeEvent(QResizeEvent *) override;
    void leaveEvent(QEvent *) override;
};

class Workspace : public QDialog
{
public:
    Workspace(const KisFilter::WorkspaceContext &ctx);

    // results
    QString sessionJson() const;
    QString documentJson() const { return m_s.toJson(false); }
    QString clipKey() const { return m_clipKey; }
    bool hasEdits() const { return !m_s.ops.empty() || m_renderGrids || m_renderMeasures; }

    // canvas callbacks
    void paintCanvas(QPainter &p);
    void press(QMouseEvent *e);
    void move(QMouseEvent *e);
    void release(QMouseEvent *e);
    void doubleClick(QMouseEvent *e);
    void wheel(QWheelEvent *e);
    void canvasResized();
    void hoverLeft()
    {
        m_hoverValid = false;
        m_canvas->update();
    }

protected:
    void keyPressEvent(QKeyEvent *e) override;
    void keyReleaseEvent(QKeyEvent *e) override;
    void accept() override;

private:
    // ---------- view
    QPointF toImage(const QPointF &v) const { return (v - m_pan) / m_zoom; }
    QPointF toView(const QPointF &i) const { return i * m_zoom + m_pan; }
    void fit();
    void setZoom(double z, const QPointF &anchorView);
    void updateZoomBox();

    // ---------- pixels
    void rebuildWork();
    void applyToWork(const IsPpOp &op);
    void setLive(const IsPpOp *op);
    void refreshShown(const QRect &bufferRect);
    void commitOp(IsPpOp op);

    // ---------- state
    struct Snap {
        std::vector<IsPpPlane> planes;
        std::vector<IsPpOp> ops;
        std::vector<IsPpMeasure> measures;
        std::vector<std::vector<IsPpPlane>> versions;
    };
    Snap snap() const { return Snap{m_s.scene.planes, m_s.ops, m_s.measures, m_s.versions}; }
    void pushUndo();
    void restore(const Snap &s);
    void undo();
    void redo();

    // ---------- tools
    void setTool(Tool t);
    void syncPlaneOptions();
    void planesChanged();
    int nodeAt(const QPointF &view, int plane, bool *edge) const;
    QPointF edgeNode(int plane, int edge) const;
    bool inFloat(const QPointF &img) const;
    int floatCornerAt(const QPointF &view, double radius) const;
    QPolygonF floatOutlineImage() const;
    void commitFloat();
    void startFloatFromSelection(bool fillFrom);
    void paste();
    void repeatDuplicate();
    IsPpOp strokeTemplate(IsPpOp::Type type) const;
    int healFor(Tool t) const;
    double opacityFor(Tool t) const;
    void pickColor(const QPointF &img);
    void setBrushColor(const QColor &c);
    void showMenu();
    QPolygonF metricRectOutline(int plane, const QRectF &r) const;
    int measureAt(const QPointF &view, int *end) const;
    void syncMeasureOptions();

    IsPpSession m_s;
    QImage m_clip;
    QString m_clipKey;
    QSize m_imageSize;

    IsPlanes m_base, m_work, m_live;
    QImage m_shown;
    double m_ws = 1.0;
    QRect m_liveDirty;

    Tool m_tool = CreatePlane;
    Tool m_prevTool = CreatePlane;
    bool m_spaceHand = false;
    int m_cur = -1;
    std::vector<QPointF> m_newNodes;
    QPointF m_hover;
    bool m_hoverValid = false;

    enum Drag { DNone, DCorner, DEdge, DPlaneMove, DTearFar, DAngle, DNewSel, DMoveSel, DFloatMove, DFloatScale,
                DFloatRotate, DFillFrom, DStroke, DMeasureNew, DMeasureEnd, DPan, DZoom };
    Drag m_drag = DNone;
    QPointF m_dragStartView, m_dragStartImg, m_dragLastImg;
    QPointF m_dragStartMetric;
    QPointF m_cornerPos;
    int m_dragIndex = -1;
    int m_dragEnd = 0;
    double m_dragOrigAngle = 0;
    IsPpPlane m_dragOrigPlane;
    std::vector<IsPpPlane> m_dragOrigPlanes;
    bool m_dragUndoPushed = false;

    struct Sel {
        bool on = false;
        int plane = -1;
        QRectF r;
    } m_sel, m_dragOrigSel;

    bool m_hasFloat = false;
    IsPpOp m_float, m_dragOrigFloat;
    bool m_dupValid = false;
    QPointF m_dupDelta;
    int m_dupPlane = -1;

    bool m_strokeOn = false;
    IsPpOp m_stroke;
    bool m_hasLastPaint = false;
    QPointF m_lastPaint;

    bool m_srcSet = false;
    int m_srcPlane = -1;
    QPointF m_srcMetric;
    bool m_anchored = false;
    QPointF m_anchorDst, m_anchorSrc;

    int m_curMeasure = -1;

    std::vector<Snap> m_undo, m_redo;

    double m_zoom = 1.0;
    QPointF m_pan;
    bool m_fitted = false;
    bool m_tempZoom = false;
    double m_savedZoom = 1.0;
    QPointF m_savedPan;

    bool m_showEdges = true;
    bool m_showMeasures = true;
    bool m_multi = true;
    bool m_clipEdges = true;
    bool m_renderGrids = false;
    bool m_renderMeasures = false;

    QColor m_brushColor;
    bool m_syncing = false;

    // widgets
    Canvas *m_canvas = nullptr;
    QLabel *m_hint = nullptr;
    QStackedWidget *m_opts = nullptr;
    QToolButton *m_menuButton = nullptr;
    QToolButton *m_toolButtons[ToolCount] = {};
    QComboBox *m_zoomBox = nullptr;
    // plane options
    QLineEdit *m_planeName = nullptr;
    QSpinBox *m_gridSize = nullptr;
    QDoubleSpinBox *m_angle = nullptr;
    QWidget *m_planePage = nullptr;
    // marquee
    QSpinBox *m_feather = nullptr;
    QSpinBox *m_mqOpacity = nullptr;
    QComboBox *m_mqHeal = nullptr;
    QComboBox *m_moveMode = nullptr;
    // stamp
    QSpinBox *m_stDia = nullptr, *m_stHard = nullptr, *m_stOpacity = nullptr;
    QComboBox *m_stHeal = nullptr;
    QCheckBox *m_aligned = nullptr;
    // brush
    QSpinBox *m_brDia = nullptr, *m_brHard = nullptr, *m_brOpacity = nullptr;
    QComboBox *m_brHeal = nullptr;
    KisColorButton *m_brColor = nullptr;
    KisColorButton *m_eyeColor = nullptr;
    // transform
    QComboBox *m_trHeal = nullptr;
    QCheckBox *m_flip = nullptr, *m_flop = nullptr;
    // measure
    QLineEdit *m_msName = nullptr;
    QDoubleSpinBox *m_msLength = nullptr;
    QDoubleSpinBox *m_msAngle = nullptr;
    QWidget *m_pages[ToolCount] = {};
};

// ------------------------------------------------------------------ canvas

Canvas::Canvas(Workspace *w)
    : QWidget(w)
    , ws(w)
{
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_OpaquePaintEvent, true);
    setMinimumSize(640, 440);
    setCursor(Qt::CrossCursor);
}

void Canvas::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    ws->paintCanvas(p);
}
void Canvas::mousePressEvent(QMouseEvent *e) { ws->press(e); }
void Canvas::mouseMoveEvent(QMouseEvent *e) { ws->move(e); }
void Canvas::mouseReleaseEvent(QMouseEvent *e) { ws->release(e); }
void Canvas::mouseDoubleClickEvent(QMouseEvent *e) { ws->doubleClick(e); }
void Canvas::wheelEvent(QWheelEvent *e) { ws->wheel(e); }
void Canvas::resizeEvent(QResizeEvent *) { ws->canvasResized(); }
void Canvas::leaveEvent(QEvent *) { ws->hoverLeft(); }

// ------------------------------------------------------------------ workspace

Workspace::Workspace(const KisFilter::WorkspaceContext &ctx)
    : QDialog(ctx.parent)
{
    setWindowTitle(ctx.documentName.isEmpty() ? i18n("Perspective Plane")
                                              : i18n("Perspective Plane (%1)", ctx.documentName));
    setSizeGripEnabled(true);
    m_imageSize = ctx.imageBounds.size();
    m_s.scene.imageSize = m_imageSize;
    m_brushColor = ctx.foreground.isValid() ? ctx.foreground : QColor(Qt::black);

    // planes and measurements kept with the document
    if (!ctx.documentData.isEmpty()) {
        IsPpSession saved;
        saved.scene.imageSize = m_imageSize;
        if (saved.fromJson(ctx.documentData)) {
            m_s.scene.planes = saved.scene.planes;
            m_s.measures = saved.measures;
        }
    }
    m_s.scene.solve();
    m_cur = m_s.scene.planes.empty() ? -1 : 0;

    // a scaled working copy of the layer
    {
        const QRect b = ctx.imageBounds;
        const int longest = std::max(b.width(), b.height());
        m_ws = longest > 2400 ? 2400.0 / longest : 1.0;
        QImage full = ctx.device ? ctx.device->convertToQImage(nullptr, b.x(), b.y(), b.width(), b.height()) : QImage();
        if (full.isNull()) {
            full = QImage(std::max(1, b.width()), std::max(1, b.height()), QImage::Format_ARGB32);
            full.fill(Qt::transparent);
        }
        if (m_ws < 1.0) {
            full = full.scaled(std::max(1, int(std::lround(b.width() * m_ws))), std::max(1, int(std::lround(b.height() * m_ws))),
                               Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        }
        IsPp::fromQImage(full, m_base);
        m_work = m_base;
        m_live = m_base;
        m_shown = IsPp::toQImage(m_base);
    }

    // ---------- layout
    QVBoxLayout *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    QWidget *top = new QWidget(this);
    QGridLayout *tl = new QGridLayout(top);
    tl->setContentsMargins(10, 6, 10, 6);
    tl->setHorizontalSpacing(10);
    m_menuButton = new QToolButton(top);
    m_menuButton->setText(QStringLiteral("≡"));
    m_menuButton->setToolTip(i18n("Settings and Commands for Perspective Plane"));
    m_menuButton->setPopupMode(QToolButton::InstantPopup);
    m_menuButton->setFixedSize(34, 24);
    connect(m_menuButton, &QToolButton::clicked, this, [this]() { showMenu(); });
    tl->addWidget(m_menuButton, 0, 0);
    m_opts = new QStackedWidget(top);
    tl->addWidget(m_opts, 0, 1);
    QPushButton *ok = new QPushButton(i18n("OK"), top);
    QPushButton *cancel = new QPushButton(i18n("Cancel"), top);
    ok->setDefault(true);
    ok->setAutoDefault(false);
    cancel->setAutoDefault(false);
    ok->setMinimumWidth(92);
    cancel->setMinimumWidth(92);
    connect(ok, &QPushButton::clicked, this, &QDialog::accept);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    tl->addWidget(ok, 0, 2);
    m_hint = new QLabel(top);
    m_hint->setWordWrap(true);
    m_hint->setStyleSheet("color: #bdbdbd;");
    tl->addWidget(m_hint, 1, 0, 1, 2);
    tl->addWidget(cancel, 1, 2);
    tl->setColumnStretch(1, 1);
    outer->addWidget(top);

    QWidget *mid = new QWidget(this);
    QHBoxLayout *ml = new QHBoxLayout(mid);
    ml->setContentsMargins(0, 0, 0, 0);
    ml->setSpacing(0);
    QWidget *toolbox = new QWidget(mid);
    QVBoxLayout *tb = new QVBoxLayout(toolbox);
    tb->setContentsMargins(3, 6, 3, 6);
    tb->setSpacing(2);
    QButtonGroup *group = new QButtonGroup(this);
    group->setExclusive(true);
    for (int i = 0; i < ToolCount; ++i) {
        QToolButton *b = new QToolButton(toolbox);
        b->setIcon(toolIcon(Tool(i)));
        b->setIconSize(QSize(22, 22));
        b->setCheckable(true);
        b->setAutoRaise(true);
        b->setToolTip(toolTipFor(Tool(i)));
        group->addButton(b, i);
        tb->addWidget(b);
        m_toolButtons[i] = b;
        connect(b, &QToolButton::clicked, this, [this, i]() { setTool(Tool(i)); });
    }
    tb->addStretch(1);
    ml->addWidget(toolbox);
    m_canvas = new Canvas(this);
    ml->addWidget(m_canvas, 1);
    outer->addWidget(mid, 1);

    QWidget *bot = new QWidget(this);
    QHBoxLayout *bl = new QHBoxLayout(bot);
    bl->setContentsMargins(10, 4, 10, 4);
    QToolButton *zoomOut = new QToolButton(bot);
    zoomOut->setText(QStringLiteral("−"));
    QToolButton *zoomIn = new QToolButton(bot);
    zoomIn->setText(QStringLiteral("+"));
    m_zoomBox = new QComboBox(bot);
    m_zoomBox->setEditable(true);
    for (int z : {25, 33, 50, 66, 100, 200, 300, 400, 800, 1600}) m_zoomBox->addItem(QString("%1%").arg(z), z);
    m_zoomBox->addItem(i18n("Fit In View"), 0);
    connect(zoomOut, &QToolButton::clicked, this, [this]() { setZoom(m_zoom / 1.5, QPointF(m_canvas->width() / 2.0, m_canvas->height() / 2.0)); });
    connect(zoomIn, &QToolButton::clicked, this, [this]() { setZoom(m_zoom * 1.5, QPointF(m_canvas->width() / 2.0, m_canvas->height() / 2.0)); });
    connect(m_zoomBox, QOverload<int>::of(&QComboBox::activated), this, [this](int i) {
        const int z = m_zoomBox->itemData(i).toInt();
        if (z <= 0) fit();
        else setZoom(z / 100.0, QPointF(m_canvas->width() / 2.0, m_canvas->height() / 2.0));
    });
    bl->addWidget(zoomOut);
    bl->addWidget(zoomIn);
    bl->addWidget(m_zoomBox);
    bl->addStretch(1);
    outer->addWidget(bot);

    // ---------- option pages
    auto page = [this](Tool t, QWidget *w) {
        m_pages[t] = w;
        m_opts->addWidget(w);
    };
    // planes (Edit + Create share one page)
    m_planeName = new QLineEdit(m_opts);
    m_planeName->setMinimumWidth(110);
    m_gridSize = spin(m_opts, 1, 100000, 100);
    m_angle = new QDoubleSpinBox(m_opts);
    m_angle->setRange(0, 360);
    m_angle->setDecimals(1);
    m_angle->setValue(90);
    m_angle->setSuffix(QStringLiteral("°"));
    m_angle->setKeyboardTracking(false);
    m_planePage = row(m_opts, {{i18n("Name:"), m_planeName}, {i18n("Grid Size:"), m_gridSize}, {i18n("Angle:"), m_angle}});
    page(EditPlane, m_planePage);
    m_pages[CreatePlane] = m_planePage;
    connect(m_planeName, &QLineEdit::editingFinished, this, [this]() {
        if (m_syncing || m_cur < 0) return;
        pushUndo();
        m_s.scene.planes[size_t(m_cur)].name = m_planeName->text();
    });
    connect(m_gridSize, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int v) {
        if (m_syncing || m_cur < 0) return;
        pushUndo();
        m_s.scene.planes[size_t(m_cur)].grid = v;
        m_canvas->update();
    });
    connect(m_angle, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double v) {
        if (m_syncing || m_cur < 0 || m_s.scene.planes[size_t(m_cur)].parent < 0) return;
        pushUndo();
        m_s.scene.planes[size_t(m_cur)].angle = v;
        m_s.scene.applyAngle(m_cur);
        planesChanged();
    });

    m_feather = spin(m_opts, 0, 250, 1);
    m_mqOpacity = spin(m_opts, 1, 100, 100);
    m_mqHeal = healBox(m_opts);
    m_moveMode = new QComboBox(m_opts);
    m_moveMode->addItems({i18n("Destination"), i18n("Source")});
    page(Marquee, row(m_opts, {{i18n("Feather:"), m_feather}, {i18n("Opacity:"), m_mqOpacity}, {i18n("Heal:"), m_mqHeal}, {i18n("Move Mode:"), m_moveMode}}));
    auto liveFloat = [this]() {
        if (!m_hasFloat) return;
        m_float.feather = m_feather->value();
        m_float.opacity = opacityFor(m_tool);
        m_float.heal = healFor(m_tool);
        setLive(&m_float);
    };
    connect(m_feather, QOverload<int>::of(&QSpinBox::valueChanged), this, liveFloat);
    connect(m_mqOpacity, QOverload<int>::of(&QSpinBox::valueChanged), this, liveFloat);
    connect(m_mqHeal, QOverload<int>::of(&QComboBox::currentIndexChanged), this, liveFloat);

    m_stDia = spin(m_opts, 1, 5000, 60);
    m_stHard = spin(m_opts, 0, 100, 50);
    m_stOpacity = spin(m_opts, 1, 100, 100);
    m_stHeal = healBox(m_opts);
    m_aligned = new QCheckBox(i18n("Aligned"), m_opts);
    m_aligned->setChecked(true);
    connect(m_aligned, &QCheckBox::toggled, this, [this]() { m_anchored = false; });
    page(Stamp, row(m_opts, {{i18n("Diameter:"), m_stDia}, {i18n("Hardness:"), m_stHard}, {i18n("Opacity:"), m_stOpacity}, {i18n("Heal:"), m_stHeal}, {QString(), m_aligned}}));

    m_brDia = spin(m_opts, 1, 5000, 60);
    m_brHard = spin(m_opts, 0, 100, 50);
    m_brOpacity = spin(m_opts, 1, 100, 100);
    m_brHeal = healBox(m_opts);
    m_brColor = new KisColorButton(m_opts);
    m_brColor->setFixedWidth(40);
    page(Brush, row(m_opts, {{i18n("Diameter:"), m_brDia}, {i18n("Hardness:"), m_brHard}, {i18n("Opacity:"), m_brOpacity}, {i18n("Heal:"), m_brHeal}, {i18n("Brush Color:"), m_brColor}}));
    connect(m_brColor, &KisColorButton::changed, this, [this](const KoColor &c) { if (!m_syncing) setBrushColor(c.toQColor()); });

    m_trHeal = healBox(m_opts);
    m_flip = new QCheckBox(i18n("Flip"), m_opts);
    m_flop = new QCheckBox(i18n("Flop"), m_opts);
    page(Transform, row(m_opts, {{i18n("Heal:"), m_trHeal}, {QString(), m_flip}, {QString(), m_flop}}));
    connect(m_trHeal, QOverload<int>::of(&QComboBox::currentIndexChanged), this, liveFloat);
    connect(m_flip, &QCheckBox::toggled, this, [this](bool on) {
        if (m_syncing || !m_hasFloat) return;
        m_float.flip = on;
        setLive(&m_float);
    });
    connect(m_flop, &QCheckBox::toggled, this, [this](bool on) {
        if (m_syncing || !m_hasFloat) return;
        m_float.flop = on;
        setLive(&m_float);
    });

    m_eyeColor = new KisColorButton(m_opts);
    m_eyeColor->setFixedWidth(40);
    page(Eyedropper, row(m_opts, {{i18n("Brush Color:"), m_eyeColor}}));
    connect(m_eyeColor, &KisColorButton::changed, this, [this](const KoColor &c) { if (!m_syncing) setBrushColor(c.toQColor()); });

    m_msName = new QLineEdit(m_opts);
    m_msName->setMinimumWidth(110);
    m_msLength = new QDoubleSpinBox(m_opts);
    m_msLength->setRange(0, 1e7);
    m_msLength->setDecimals(1);
    m_msLength->setKeyboardTracking(false);
    m_msAngle = new QDoubleSpinBox(m_opts);
    m_msAngle->setRange(-360, 360);
    m_msAngle->setDecimals(1);
    m_msAngle->setSuffix(QStringLiteral("°"));
    m_msAngle->setKeyboardTracking(false);
    page(Measure, row(m_opts, {{i18n("Name:"), m_msName}, {i18n("Length:"), m_msLength}, {i18n("Angle:"), m_msAngle}}));
    connect(m_msName, &QLineEdit::editingFinished, this, [this]() {
        if (m_syncing || m_curMeasure < 0) return;
        m_s.measures[size_t(m_curMeasure)].name = m_msName->text();
    });
    connect(m_msLength, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double v) {
        if (m_syncing || m_curMeasure < 0) return;
        IsPpMeasure &m = m_s.measures[size_t(m_curMeasure)];
        const QPointF d = m.b - m.a;
        const double l = std::hypot(d.x(), d.y());
        if (l <= 0) return;
        pushUndo();
        m.b = m.a + d * (v / l);
        m_canvas->update();
    });
    connect(m_msAngle, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double v) {
        if (m_syncing || m_curMeasure < 0) return;
        IsPpMeasure &m = m_s.measures[size_t(m_curMeasure)];
        const double l = QLineF(m.a, m.b).length();
        pushUndo();
        const double a = qDegreesToRadians(v);
        m.b = m.a + QPointF(std::cos(a), -std::sin(a)) * l;
        m_canvas->update();
    });

    QWidget *empty = new QWidget(m_opts);
    page(Hand, empty);
    m_pages[Zoom] = empty;

    setBrushColor(m_brushColor);
    setTool(m_s.scene.planes.empty() ? CreatePlane : EditPlane);
    syncPlaneOptions();

    resize(std::max(980, int(ctx.parent ? ctx.parent->width() * 0.8 : 1100)),
           std::max(720, int(ctx.parent ? ctx.parent->height() * 0.85 : 800)));
}

QString Workspace::sessionJson() const
{
    IsPpSession out = m_s;
    out.clipboard = QImage();   // kept in the cache, see rememberClip()
    if (m_renderGrids) {
        IsPpOp g;
        g.type = IsPpOp::Grids;
        g.color = Qt::black;
        out.ops.push_back(g);
    }
    if (m_renderMeasures) {
        IsPpOp g;
        g.type = IsPpOp::Measures;
        g.color = Qt::black;
        out.ops.push_back(g);
    }
    return out.toJson(true);
}

void Workspace::accept()
{
    if (m_hasFloat) commitFloat();
    if (m_strokeOn) {
        m_strokeOn = false;
        commitOp(m_stroke);
    }
    bool uses = false;
    for (const IsPpOp &op : m_s.ops) uses = uses || op.fromClipboard;
    if (uses) m_clipKey = rememberClip(m_clip);
    QDialog::accept();
}

// ---------- view

void Workspace::fit()
{
    if (!m_canvas || m_imageSize.isEmpty()) return;
    const double z = std::min((m_canvas->width() - 20.0) / m_imageSize.width(), (m_canvas->height() - 20.0) / m_imageSize.height());
    m_zoom = std::max(0.01, z);
    m_pan = QPointF((m_canvas->width() - m_imageSize.width() * m_zoom) / 2.0,
                    (m_canvas->height() - m_imageSize.height() * m_zoom) / 2.0);
    updateZoomBox();
    m_canvas->update();
}

void Workspace::setZoom(double z, const QPointF &anchor)
{
    z = qBound(0.01, z, 32.0);
    const QPointF img = toImage(anchor);
    m_zoom = z;
    m_pan = anchor - img * m_zoom;
    updateZoomBox();
    m_canvas->update();
}

void Workspace::updateZoomBox()
{
    if (m_zoomBox) m_zoomBox->setEditText(QString("%1%").arg(qRound(m_zoom * 100.0)));
}

void Workspace::canvasResized()
{
    if (!m_fitted) {
        m_fitted = true;
        fit();
    }
}

// ---------- pixels

void Workspace::refreshShown(const QRect &r0)
{
    const QRect r = r0 & QRect(0, 0, m_live.w, m_live.h);
    if (r.isEmpty()) return;
    for (int y = r.top(); y <= r.bottom(); ++y) {
        QRgb *row = reinterpret_cast<QRgb *>(m_shown.scanLine(y));
        for (int x = r.left(); x <= r.right(); ++x) {
            row[x] = qRgba(m_live.at(2, x, y) >> 8, m_live.at(1, x, y) >> 8, m_live.at(0, x, y) >> 8, m_live.at(3, x, y) >> 8);
        }
    }
    m_canvas->update();
}

void Workspace::setLive(const IsPpOp *op)
{
    const QRect old = m_liveDirty & QRect(0, 0, m_live.w, m_live.h);
    for (int ch = 0; ch < 4 && !old.isEmpty(); ++ch) {
        for (int y = old.top(); y <= old.bottom(); ++y) {
            const size_t o = size_t(y) * m_live.w + old.left();
            std::copy(m_work.c[ch].begin() + long(o), m_work.c[ch].begin() + long(o + old.width()), m_live.c[ch].begin() + long(o));
        }
    }
    m_liveDirty = QRect();
    if (op) {
        IsPpTarget t;
        t.img = &m_live;
        t.scale = m_ws;
        m_liveDirty = IsPp::apply(t, m_s.scene, *op, m_clip, m_s.measures);
        if (op->type == IsPpOp::Float || op->heal > 0) {
            // heal and floats may touch more than the reported box
            const QRectF b = IsPp::opBounds(m_s.scene, *op, m_clip);
            m_liveDirty |= QRectF(b.topLeft() * m_ws, b.size() * m_ws).toAlignedRect().adjusted(-2, -2, 2, 2) & QRect(0, 0, m_live.w, m_live.h);
        }
    }
    refreshShown(old | m_liveDirty);
    m_canvas->update();
}

void Workspace::applyToWork(const IsPpOp &op)
{
    setLive(nullptr);
    IsPpTarget t;
    t.img = &m_work;
    t.scale = m_ws;
    const IsPpScene scene = m_s.sceneFor(op.sceneIndex);
    QRect d = IsPp::apply(t, scene, op, m_clip, m_s.measures);
    if (op.heal > 0 || op.type == IsPpOp::Float) {
        const QRectF b = IsPp::opBounds(scene, op, m_clip);
        d |= QRectF(b.topLeft() * m_ws, b.size() * m_ws).toAlignedRect().adjusted(-2, -2, 2, 2);
    }
    d &= QRect(0, 0, m_work.w, m_work.h);
    for (int ch = 0; ch < 4 && !d.isEmpty(); ++ch) {
        for (int y = d.top(); y <= d.bottom(); ++y) {
            const size_t o = size_t(y) * m_work.w + d.left();
            std::copy(m_work.c[ch].begin() + long(o), m_work.c[ch].begin() + long(o + d.width()), m_live.c[ch].begin() + long(o));
        }
    }
    refreshShown(d);
}

void Workspace::rebuildWork()
{
    m_work = m_base;
    IsPpTarget t;
    t.img = &m_work;
    t.scale = m_ws;
    for (const IsPpOp &op : m_s.ops) IsPp::apply(t, m_s.sceneFor(op.sceneIndex), op, m_clip, m_s.measures);
    m_live = m_work;
    m_liveDirty = QRect();
    m_shown = IsPp::toQImage(m_live);
    m_canvas->update();
}

void Workspace::commitOp(IsPpOp op)
{
    pushUndo();
    op.sceneIndex = m_s.currentVersion();
    m_s.ops.push_back(op);
    applyToWork(op);
}

// ---------- undo

void Workspace::pushUndo()
{
    m_undo.push_back(snap());
    if (m_undo.size() > 200) m_undo.erase(m_undo.begin());
    m_redo.clear();
}

void Workspace::restore(const Snap &s)
{
    const bool opsChanged = s.ops.size() != m_s.ops.size();
    m_s.scene.planes = s.planes;
    m_s.ops = s.ops;
    m_s.measures = s.measures;
    m_s.versions = s.versions;
    m_s.scene.solve();
    if (m_cur >= int(m_s.scene.planes.size())) m_cur = int(m_s.scene.planes.size()) - 1;
    if (m_curMeasure >= int(m_s.measures.size())) m_curMeasure = -1;
    m_hasFloat = false;
    m_sel.on = false;
    if (opsChanged) rebuildWork();
    else setLive(nullptr);
    syncPlaneOptions();
    syncMeasureOptions();
    m_canvas->update();
}

void Workspace::undo()
{
    if (m_hasFloat) {
        // the floating selection goes first, like PS
        m_hasFloat = false;
        setLive(nullptr);
        return;
    }
    if (!m_newNodes.empty()) {
        m_newNodes.pop_back();
        m_canvas->update();
        return;
    }
    if (m_undo.empty()) return;
    m_redo.push_back(snap());
    Snap s = m_undo.back();
    m_undo.pop_back();
    restore(s);
}

void Workspace::redo()
{
    if (m_redo.empty()) return;
    m_undo.push_back(snap());
    Snap s = m_redo.back();
    m_redo.pop_back();
    restore(s);
}

// ---------- tools and options

void Workspace::setTool(Tool t)
{
    if (t != Marquee && t != Transform && m_hasFloat) commitFloat();
    m_tool = t;
    if (m_toolButtons[t]) m_toolButtons[t]->setChecked(true);
    if (m_pages[t]) m_opts->setCurrentWidget(m_pages[t]);
    m_hint->setText(toolHint(t));
    QCursor c(Qt::CrossCursor);
    if (t == Hand) c = QCursor(Qt::OpenHandCursor);
    else if (t == EditPlane || t == Transform) c = QCursor(Qt::ArrowCursor);
    m_canvas->setCursor(c);
    if (t == Transform && m_hasFloat) {
        m_syncing = true;
        m_flip->setChecked(m_float.flip);
        m_flop->setChecked(m_float.flop);
        m_syncing = false;
    }
    m_canvas->update();
}

void Workspace::syncPlaneOptions()
{
    m_syncing = true;
    const bool has = m_cur >= 0 && m_cur < int(m_s.scene.planes.size());
    m_planeName->setEnabled(has);
    m_gridSize->setEnabled(has);
    if (has) {
        const IsPpPlane &p = m_s.scene.planes[size_t(m_cur)];
        m_planeName->setText(p.name);
        m_gridSize->setValue(int(std::lround(p.grid)));
        m_angle->setValue(p.angle);
        // like PS: only a torn-off plane with no planes torn off it can turn
        bool hasChild = false;
        for (const IsPpPlane &q : m_s.scene.planes) hasChild = hasChild || q.parent == m_cur;
        m_angle->setEnabled(p.parent >= 0 && !hasChild);
    } else {
        m_planeName->clear();
        m_angle->setEnabled(false);
    }
    m_syncing = false;
}

void Workspace::planesChanged()
{
    m_s.scene.solve();
    syncPlaneOptions();
    m_canvas->update();
}

QPointF Workspace::edgeNode(int plane, int edge) const
{
    const IsPpSolved &s = m_s.scene.solved()[size_t(plane)];
    const QPointF m = (s.metricQuad[edge] + s.metricQuad[(edge + 1) % 4]) / 2.0;
    return s.toImage.map(m);
}

int Workspace::nodeAt(const QPointF &view, int plane, bool *edge) const
{
    *edge = false;
    if (plane < 0 || plane >= int(m_s.scene.planes.size())) return -1;
    const IsPpPlane &p = m_s.scene.planes[size_t(plane)];
    for (int i = 0; i < 4; ++i) {
        if (QLineF(toView(p.c[i]), view).length() <= 7) return i;
    }
    for (int i = 0; i < 4; ++i) {
        if (QLineF(toView(edgeNode(plane, i)), view).length() <= 7) {
            *edge = true;
            return i;
        }
    }
    return -1;
}

QPolygonF Workspace::metricRectOutline(int plane, const QRectF &r) const
{
    QPolygonF out;
    const QPolygonF corners({r.topLeft(), r.topRight(), r.bottomRight(), r.bottomLeft()});
    for (const QPointF &c : corners) out << m_s.scene.toImage(plane, c);
    return out;
}

QPolygonF Workspace::floatOutlineImage() const
{
    const QPolygonF c = IsPp::floatCorners(m_float, m_clip);
    QPolygonF out;
    for (const QPointF &p : c) out << m_s.scene.toImage(m_float.dstPlane, p);
    return out;
}

bool Workspace::inFloat(const QPointF &img) const
{
    if (!m_hasFloat) return false;
    QPointF m;
    if (!m_s.scene.toMetric(m_float.dstPlane, img, &m)) return false;
    return IsPp::floatCorners(m_float, m_clip).containsPoint(m, Qt::OddEvenFill);
}

int Workspace::floatCornerAt(const QPointF &view, double radius) const
{
    if (!m_hasFloat) return -1;
    const QPolygonF o = floatOutlineImage();
    for (int i = 0; i < o.size(); ++i) {
        if (QLineF(toView(o[i]), view).length() <= radius) return i;
    }
    return -1;
}

int Workspace::healFor(Tool t) const
{
    switch (t) {
    case Stamp: return m_stHeal->currentIndex();
    case Brush: return m_brHeal->currentIndex();
    case Transform: return m_trHeal->currentIndex();
    default: return m_mqHeal->currentIndex();
    }
}

double Workspace::opacityFor(Tool t) const
{
    switch (t) {
    case Stamp: return m_stOpacity->value();
    case Brush: return m_brOpacity->value();
    default: return m_mqOpacity->value();
    }
}

void Workspace::commitFloat()
{
    if (!m_hasFloat) return;
    m_hasFloat = false;
    IsPpOp op = m_float;
    setLive(nullptr);
    commitOp(op);
    m_sel.on = false;
    m_canvas->update();
}

void Workspace::startFloatFromSelection(bool fillFrom)
{
    m_float = IsPpOp();
    m_float.type = IsPpOp::Float;
    m_float.srcPlane = m_sel.plane;
    m_float.srcRect = m_sel.r;
    m_float.dstPlane = m_sel.plane;
    m_float.dstCenter = m_sel.r.center();
    m_float.feather = m_feather->value();
    m_float.opacity = m_mqOpacity->value();
    m_float.heal = m_mqHeal->currentIndex();
    m_float.clip = m_clipEdges;
    m_float.multi = m_multi;
    m_hasFloat = true;
    Q_UNUSED(fillFrom);
}

void Workspace::paste()
{
    const QImage img = QGuiApplication::clipboard()->image();
    if (img.isNull()) {
        QApplication::beep();
        return;
    }
    if (m_hasFloat) commitFloat();
    m_clip = img.convertToFormat(QImage::Format_ARGB32);
    m_float = IsPpOp();
    m_float.type = IsPpOp::Float;
    m_float.fromClipboard = true;
    m_float.srcRect = QRectF(QPointF(0, 0), QSizeF(m_clip.size()));
    m_float.dstPlane = -1;
    // upper-left of the view, like PS
    const QPointF tl = toImage(QPointF(12, 12));
    m_float.dstCenter = tl + QPointF(m_clip.width() / 2.0, m_clip.height() / 2.0);
    m_float.feather = 0;
    m_float.opacity = m_mqOpacity->value();
    m_float.heal = 0;
    m_float.clip = m_clipEdges;
    m_hasFloat = true;
    m_sel.on = false;
    setTool(Marquee);
    setLive(&m_float);
}

void Workspace::repeatDuplicate()
{
    if (!m_dupValid || !m_hasFloat) return;
    IsPpOp next = m_float;
    commitFloat();
    if (next.dstPlane == m_dupPlane) next.dstCenter += m_dupDelta;
    m_float = next;
    m_hasFloat = true;
    setLive(&m_float);
}

IsPpOp Workspace::strokeTemplate(IsPpOp::Type type) const
{
    IsPpOp op;
    op.type = type;
    op.clip = m_clipEdges;
    op.multi = m_multi;
    if (type == IsPpOp::Paint) {
        op.diameter = m_brDia->value();
        op.hardness = m_brHard->value();
        op.opacity = m_brOpacity->value();
        op.heal = m_brHeal->currentIndex();
        op.color = m_brushColor;
    } else {
        op.diameter = m_stDia->value();
        op.hardness = m_stHard->value();
        op.opacity = m_stOpacity->value();
        op.heal = m_stHeal->currentIndex();
    }
    return op;
}

void Workspace::setBrushColor(const QColor &c)
{
    m_brushColor = c;
    m_syncing = true;
    const KoColor kc(c, KoColorSpaceRegistry::instance()->rgb8());
    m_brColor->setColor(kc);
    m_eyeColor->setColor(kc);
    m_syncing = false;
}

void Workspace::pickColor(const QPointF &img)
{
    const QPoint b = (img * m_ws).toPoint();
    if (!QRect(0, 0, m_shown.width(), m_shown.height()).contains(b)) return;
    setBrushColor(QColor::fromRgba(m_shown.pixel(b)));
}

int Workspace::measureAt(const QPointF &view, int *end) const
{
    *end = -1;
    for (int i = int(m_s.measures.size()) - 1; i >= 0; --i) {
        const IsPpMeasure &m = m_s.measures[size_t(i)];
        const QPointF a = toView(m_s.scene.toImage(m.plane, m.a));
        const QPointF b = toView(m_s.scene.toImage(m.plane, m.b));
        if (QLineF(a, view).length() <= 7) { *end = 0; return i; }
        if (QLineF(b, view).length() <= 7) { *end = 1; return i; }
        // near the line
        const QPointF d = b - a;
        const double l2 = d.x() * d.x() + d.y() * d.y();
        if (l2 > 0) {
            const double t = qBound(0.0, QPointF::dotProduct(view - a, d) / l2, 1.0);
            if (QLineF(a + d * t, view).length() <= 5) return i;
        }
    }
    return -1;
}

void Workspace::syncMeasureOptions()
{
    m_syncing = true;
    const bool has = m_curMeasure >= 0 && m_curMeasure < int(m_s.measures.size());
    m_msName->setEnabled(has);
    m_msLength->setEnabled(has);
    m_msAngle->setEnabled(has);
    if (has) {
        const IsPpMeasure &m = m_s.measures[size_t(m_curMeasure)];
        m_msName->setText(m.name);
        m_msLength->setValue(QLineF(m.a, m.b).length());
        const QPointF d = m.b - m.a;
        m_msAngle->setValue(qRadiansToDegrees(std::atan2(-d.y(), d.x())));
    }
    m_syncing = false;
}

void Workspace::showMenu()
{
    QMenu menu(this);
    auto check = [&](const QString &text, bool *flag, bool rebuild) {
        QAction *a = menu.addAction(text);
        a->setCheckable(true);
        a->setChecked(*flag);
        connect(a, &QAction::toggled, this, [this, flag, rebuild](bool on) {
            *flag = on;
            if (rebuild) setLive(m_hasFloat ? &m_float : nullptr);
            m_canvas->update();
        });
    };
    check(i18n("Show Edges"), &m_showEdges, false);
    check(i18n("Show Measurements"), &m_showMeasures, false);
    menu.addSeparator();
    check(i18n("Render Grids to Layer"), &m_renderGrids, false);
    check(i18n("Render Measurements to Layer"), &m_renderMeasures, false);
    menu.addSeparator();
    QAction *dxf = menu.addAction(i18n("Export to DXF..."));
    dxf->setEnabled(false);
    QAction *tds = menu.addAction(i18n("Export to 3DS..."));
    tds->setEnabled(false);
    menu.addSeparator();
    check(i18n("Allow Multi-Surface Operations"), &m_multi, false);
    check(i18n("Clip Operations to Surface Edges"), &m_clipEdges, false);
    menu.exec(m_menuButton->mapToGlobal(QPoint(0, m_menuButton->height())));
}

// ---------- painting

void Workspace::paintCanvas(QPainter &p)
{
    p.fillRect(m_canvas->rect(), QColor(40, 40, 40));
    const QRectF target(m_pan, QSizeF(m_imageSize) * m_zoom);
    p.setRenderHint(QPainter::SmoothPixmapTransform, m_zoom / m_ws < 2.0);
    p.drawImage(target, m_shown, QRectF(m_shown.rect()));
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    QTransform view = QTransform::fromScale(m_zoom, m_zoom) * QTransform::fromTranslate(m_pan.x(), m_pan.y());

    const std::vector<IsPpSolved> &solved = m_s.scene.solved();
    if (m_showEdges) {
        for (int i = 0; i < int(solved.size()); ++i) {
            const IsPpSolved &s = solved[size_t(i)];
            QColor col(61, 139, 255);
            if (s.status == IsPpSolved::NoAspect) col = QColor(235, 50, 50);
            else if (s.status == IsPpSolved::NoVanishing) col = QColor(240, 210, 30);
            // grid
            const double g = std::max(1.0, m_s.scene.planes[size_t(i)].grid);
            const QRectF mb = s.metricQuad.boundingRect();
            p.save();
            p.setTransform(view);
            QPainterPath clipPath;
            clipPath.addPolygon(s.quad);
            clipPath.closeSubpath();
            p.setClipPath(clipPath);
            QColor gc = col;
            gc.setAlpha(150);
            QPen gp(gc, 1);
            gp.setCosmetic(true);
            p.setPen(gp);
            if (mb.width() / g + mb.height() / g < 600) {
                for (double u = std::ceil(mb.left() / g) * g; u <= mb.right(); u += g) {
                    p.drawLine(s.toImage.map(QPointF(u, mb.top())), s.toImage.map(QPointF(u, mb.bottom())));
                }
                for (double v = std::ceil(mb.top() / g) * g; v <= mb.bottom(); v += g) {
                    p.drawLine(s.toImage.map(QPointF(mb.left(), v)), s.toImage.map(QPointF(mb.right(), v)));
                }
            }
            p.restore();
            QPen op(col, i == m_cur ? 2.0 : 1.5);
            p.setPen(op);
            p.setBrush(Qt::NoBrush);
            p.drawPolygon(view.map(s.quad));
            if (i == m_cur && (m_tool == EditPlane || m_tool == CreatePlane)) {
                p.setPen(QPen(QColor(20, 20, 20), 1));
                p.setBrush(Qt::white);
                for (int k = 0; k < 4; ++k) {
                    p.drawRect(QRectF(toView(s.quad[k]) - QPointF(4, 4), QSizeF(8, 8)));
                    p.drawRect(QRectF(toView(edgeNode(i, k)) - QPointF(4, 4), QSizeF(8, 8)));
                }
                p.setBrush(Qt::NoBrush);
            }
        }
    }

    // a plane being created
    if (!m_newNodes.empty()) {
        QPen pen(QColor(61, 139, 255), 1.5);
        p.setPen(pen);
        QPolygonF line;
        for (const QPointF &n : m_newNodes) line << toView(n);
        if (m_hoverValid) line << toView(m_hover);
        p.drawPolyline(line);
        p.setBrush(Qt::white);
        p.setPen(QPen(QColor(20, 20, 20), 1));
        for (const QPointF &n : m_newNodes) p.drawRect(QRectF(toView(n) - QPointF(4, 4), QSizeF(8, 8)));
        p.setBrush(Qt::NoBrush);
    }

    // marching ants
    auto ants = [&](const QPolygonF &imgPoly) {
        const QPolygonF v = view.map(imgPoly);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(Qt::white, 1));
        p.drawPolygon(v);
        QPen dash(Qt::black, 1, Qt::CustomDashLine);
        dash.setDashPattern({4, 4});
        p.setPen(dash);
        p.drawPolygon(v);
    };
    if (m_hasFloat) {
        const QPolygonF o = floatOutlineImage();
        ants(o);
        if (m_tool == Transform || m_tool == Marquee) {
            p.setPen(QPen(QColor(20, 20, 20), 1));
            p.setBrush(Qt::white);
            for (const QPointF &c : o) p.drawRect(QRectF(toView(c) - QPointF(3.5, 3.5), QSizeF(7, 7)));
            p.setBrush(Qt::NoBrush);
        }
    } else if (m_sel.on && (m_showEdges || m_drag != DNone)) {
        ants(metricRectOutline(m_sel.plane, m_sel.r));
    }

    // measurements
    if (m_showMeasures) {
        for (int i = 0; i < int(m_s.measures.size()); ++i) {
            const IsPpMeasure &m = m_s.measures[size_t(i)];
            if (m.plane >= int(solved.size())) continue;
            const QPointF a = toView(m_s.scene.toImage(m.plane, m.a));
            const QPointF b = toView(m_s.scene.toImage(m.plane, m.b));
            p.setPen(QPen(i == m_curMeasure ? QColor(255, 220, 90) : QColor(255, 255, 255), 1.5));
            p.drawLine(a, b);
            p.drawEllipse(a, 3, 3);
            p.drawEllipse(b, 3, 3);
            const QString label = QString::number(QLineF(m.a, m.b).length(), 'f', 1);
            p.setPen(Qt::black);
            p.drawText((a + b) / 2 + QPointF(7, -5), label);
            p.setPen(Qt::white);
            p.drawText((a + b) / 2 + QPointF(6, -6), label);
        }
    }

    // brush footprint in perspective
    if (m_hoverValid && (m_tool == Brush || m_tool == Stamp) && m_drag != DPan) {
        const int q = m_s.scene.planeAt(m_hover, m_cur);
        QPointF mc;
        if (q >= 0 && m_s.scene.toMetric(q, m_hover, &mc)) {
            const double r = (m_tool == Brush ? m_brDia->value() : m_stDia->value()) / 2.0;
            QPolygonF ring;
            for (int k = 0; k < 40; ++k) {
                const double a = k * 2 * M_PI / 40;
                ring << toView(m_s.scene.toImage(q, mc + QPointF(std::cos(a), std::sin(a)) * r));
            }
            p.setPen(QPen(Qt::white, 1));
            p.drawPolygon(ring);
            QPen dash(Qt::black, 1, Qt::CustomDashLine);
            dash.setDashPattern({3, 3});
            p.setPen(dash);
            p.drawPolygon(ring);
        }
    }
    // stamp source
    if (m_srcSet && m_tool == Stamp && m_srcPlane < int(solved.size())) {
        const QPointF s = toView(m_s.scene.toImage(m_srcPlane, m_srcMetric));
        p.setPen(QPen(Qt::white, 1));
        p.drawLine(s - QPointF(6, 0), s + QPointF(6, 0));
        p.drawLine(s - QPointF(0, 6), s + QPointF(0, 6));
        p.drawEllipse(s, 4, 4);
    }
}

// ---------- mouse

void Workspace::press(QMouseEvent *e)
{
    m_canvas->setFocus();
    const QPointF v = posOf(e);
    const QPointF img = toImage(v);
    const Qt::KeyboardModifiers mods = e->modifiers();
    m_dragStartView = v;
    m_dragStartImg = img;
    m_dragLastImg = img;
    m_dragUndoPushed = false;

    if (e->button() == Qt::MiddleButton || m_spaceHand || m_tool == Hand) {
        m_drag = DPan;
        m_canvas->setCursor(Qt::ClosedHandCursor);
        return;
    }
    if (e->button() != Qt::LeftButton) return;

    switch (m_tool) {
    case Zoom:
        setZoom(m_zoom * ((mods & Qt::AltModifier) ? 1 / 1.5 : 1.5), v);
        return;
    case Eyedropper:
        pickColor(img);
        return;
    case CreatePlane:
    case EditPlane: {
        // nodes of the current plane
        bool edge = false;
        const int node = nodeAt(v, m_cur, &edge);
        if (node >= 0 && m_newNodes.empty()) {
            const IsPpPlane &cp = m_s.scene.planes[size_t(m_cur)];
            m_dragIndex = node;
            m_dragOrigPlanes = m_s.scene.planes;
            if (edge && (mods & Qt::ControlModifier)) {
                // tear off a plane at 90 degrees
                pushUndo();
                m_dragUndoPushed = true;
                IsPpPlane child = m_s.scene.tearOff(m_cur, node);
                child.name = i18n("Plane %1", m_s.scene.planes.size() + 1);
                m_s.scene.planes.push_back(child);
                m_cur = int(m_s.scene.planes.size()) - 1;
                planesChanged();
                m_dragOrigPlane = m_s.scene.planes[size_t(m_cur)];
                m_drag = DTearFar;
                return;
            }
            if (edge && (mods & Qt::AltModifier) && cp.parent >= 0 && node == 2) {
                m_dragOrigAngle = cp.angle;
                m_drag = DAngle;
                return;
            }
            m_dragOrigPlane = cp;
            if (edge) {
                QPointF m;
                m_s.scene.toMetric(m_cur, img, &m);
                m_dragStartMetric = m;
                m_drag = DEdge;
            } else {
                m_cornerPos = cp.c[node];
                m_drag = DCorner;
            }
            return;
        }
        if (m_tool == CreatePlane) {
            m_newNodes.push_back(img);
            if (m_newNodes.size() == 4) {
                pushUndo();
                IsPpPlane pl;
                for (int i = 0; i < 4; ++i) pl.c[i] = m_newNodes[size_t(i)];
                pl.name = i18n("Plane %1", m_s.scene.planes.size() + 1);
                if (m_cur >= 0) pl.grid = m_s.scene.planes[size_t(m_cur)].grid;
                m_s.scene.planes.push_back(pl);
                m_newNodes.clear();
                m_cur = int(m_s.scene.planes.size()) - 1;
                planesChanged();
                setTool(EditPlane);   // PS switches to Edit Plane after a new plane
            }
            m_canvas->update();
            return;
        }
        // Edit Plane: select / cycle / move
        const std::vector<int> hits = m_s.scene.planesAt(img);
        if (hits.empty()) {
            m_cur = -1;
            syncPlaneOptions();
            m_canvas->update();
            return;
        }
        if ((mods & Qt::ControlModifier) && hits.size() > 1) {
            auto it = std::find(hits.begin(), hits.end(), m_cur);
            m_cur = (it == hits.end() || it + 1 == hits.end()) ? hits.front() : *(it + 1);
        } else if (std::find(hits.begin(), hits.end(), m_cur) == hits.end()) {
            m_cur = hits.front();
        }
        syncPlaneOptions();
        QPointF m;
        m_s.scene.toMetric(m_cur, img, &m);
        m_dragStartMetric = m;
        m_dragOrigPlanes = m_s.scene.planes;
        m_dragOrigPlane = m_s.scene.planes[size_t(m_cur)];
        m_drag = DPlaneMove;
        m_canvas->update();
        return;
    }
    case Marquee:
    case Transform: {
        if (m_hasFloat) {
            const int corner = floatCornerAt(v, 7);
            const bool inside = inFloat(img);
            if (m_tool == Transform && corner >= 0) {
                m_dragOrigFloat = m_float;
                m_s.scene.toMetric(m_float.dstPlane, img, &m_dragStartMetric);
                m_drag = DFloatScale;
                return;
            }
            if (m_tool == Transform && !inside && floatCornerAt(v, 22) >= 0) {
                m_dragOrigFloat = m_float;
                m_s.scene.toMetric(m_float.dstPlane, img, &m_dragStartMetric);
                m_drag = DFloatRotate;
                return;
            }
            if (inside) {
                if (mods & Qt::AltModifier) {
                    // drop this copy, drag another
                    IsPpOp next = m_float;
                    commitFloat();
                    m_float = next;
                    m_hasFloat = true;
                    m_dupPlane = next.dstPlane;
                    m_dupDelta = QPointF();
                    m_dupValid = true;
                }
                m_dragOrigFloat = m_float;
                m_s.scene.toMetric(m_float.dstPlane, img, &m_dragStartMetric);
                m_drag = DFloatMove;
                return;
            }
            commitFloat();
        }
        if (m_tool == Transform) return;
        // a selection
        if (m_sel.on) {
            QPointF m;
            if (m_s.scene.toMetric(m_sel.plane, img, &m) && m_sel.r.contains(m)) {
                m_dragStartMetric = m;
                m_dragOrigSel = m_sel;
                const bool source = m_moveMode->currentIndex() == 1;
                if (mods & Qt::AltModifier) {
                    startFloatFromSelection(false);
                    m_dragOrigFloat = m_float;
                    m_dupPlane = m_float.dstPlane;
                    m_dupValid = true;
                    m_drag = DFloatMove;
                } else if ((mods & Qt::ControlModifier) || source) {
                    startFloatFromSelection(true);
                    m_dragOrigFloat = m_float;
                    m_drag = DFillFrom;
                } else {
                    m_drag = DMoveSel;
                }
                return;
            }
        }
        const int q = m_s.scene.planeAt(img, m_cur);
        m_sel.on = false;
        if (q < 0) {
            m_canvas->update();
            return;
        }
        QPointF m;
        if (!m_s.scene.toMetric(q, img, &m)) return;
        m_sel.plane = q;
        m_sel.r = QRectF(m, QSizeF(0, 0));
        m_dragStartMetric = m;
        m_drag = DNewSel;
        return;
    }
    case Stamp:
    case Brush: {
        if (m_tool == Stamp && (mods & Qt::AltModifier)) {
            const int q = m_s.scene.planeAt(img, m_cur);
            QPointF m;
            if (q >= 0 && m_s.scene.toMetric(q, img, &m)) {
                m_srcSet = true;
                m_srcPlane = q;
                m_srcMetric = m;
                m_anchored = false;
            }
            m_canvas->update();
            return;
        }
        if (m_tool == Stamp && !m_srcSet) {
            m_hint->setText(i18n("Alt-click in a plane to set the source point first."));
            QApplication::beep();
            return;
        }
        const int q = m_s.scene.planeAt(img, m_cur);
        if (q < 0) return;
        m_stroke = strokeTemplate(m_tool == Brush ? IsPpOp::Paint : IsPpOp::Stamp);
        m_stroke.plane = q;
        if ((mods & Qt::ShiftModifier) && m_hasLastPaint) m_stroke.pts.push_back(m_lastPaint);
        m_stroke.pts.push_back(img);
        if (m_tool == Stamp) {
            QPointF dm;
            m_s.scene.toMetric(q, m_stroke.pts.front(), &dm);
            if (m_aligned->isChecked()) {
                if (!m_anchored) {
                    m_anchorDst = dm;
                    m_anchorSrc = m_srcMetric;
                    m_anchored = true;
                }
                m_stroke.dstAnchor = m_anchorDst;
                m_stroke.srcAnchor = m_anchorSrc;
            } else {
                m_stroke.dstAnchor = dm;
                m_stroke.srcAnchor = m_srcMetric;
            }
            m_stroke.srcPlane = m_srcPlane;
        }
        m_strokeOn = true;
        m_drag = DStroke;
        setLive(&m_stroke);
        return;
    }
    case Measure: {
        int end = -1;
        const int hit = measureAt(v, &end);
        if (hit >= 0) {
            m_curMeasure = hit;
            syncMeasureOptions();
            if (end >= 0) {
                pushUndo();
                m_dragEnd = end;
                m_drag = DMeasureEnd;
            }
            m_canvas->update();
            return;
        }
        const int q = m_s.scene.planeAt(img, m_cur);
        QPointF m;
        if (q < 0 || !m_s.scene.toMetric(q, img, &m)) return;
        pushUndo();
        IsPpMeasure ms;
        ms.plane = q;
        ms.a = ms.b = m;
        ms.name = i18n("Measure %1", m_s.measures.size() + 1);
        m_s.measures.push_back(ms);
        m_curMeasure = int(m_s.measures.size()) - 1;
        m_dragEnd = 1;
        m_drag = DMeasureNew;
        syncMeasureOptions();
        return;
    }
    default:
        return;
    }
}

void Workspace::move(QMouseEvent *e)
{
    const QPointF v = posOf(e);
    const QPointF img = toImage(v);
    const Qt::KeyboardModifiers mods = e->modifiers();
    m_hover = img;
    m_hoverValid = true;

    switch (m_drag) {
    case DNone:
        if (m_tool == CreatePlane || m_tool == Brush || m_tool == Stamp) m_canvas->update();
        if (m_tool == Transform && m_hasFloat) {
            const bool near = floatCornerAt(v, 7) >= 0;
            const bool rot = !near && !inFloat(img) && floatCornerAt(v, 22) >= 0;
            m_canvas->setCursor(near ? Qt::SizeFDiagCursor : rot ? Qt::CrossCursor : Qt::ArrowCursor);
        }
        return;
    case DPan:
        m_pan += v - m_dragStartView;
        m_dragStartView = v;
        m_canvas->update();
        return;
    case DCorner: {
        if (!m_dragUndoPushed) {
            m_undo.push_back(Snap{m_dragOrigPlanes, m_s.ops, m_s.measures, m_s.versions});
            m_redo.clear();
            m_dragUndoPushed = true;
        }
        m_s.scene.moveLinkedCorner(m_cornerPos, img);
        m_cornerPos = img;
        planesChanged();
        return;
    }
    case DEdge: {
        // slide the edge's two corners along the neighbouring edges, in perspective
        if (!m_dragUndoPushed) {
            m_undo.push_back(Snap{m_dragOrigPlanes, m_s.ops, m_s.measures, m_s.versions});
            m_redo.clear();
            m_dragUndoPushed = true;
        }
        IsPpScene orig;
        orig.imageSize = m_imageSize;
        orig.planes = m_dragOrigPlanes;
        orig.solve();
        QPointF m;
        if (!orig.toMetric(m_cur, img, &m)) return;
        const QPolygonF mq = orig.solved()[size_t(m_cur)].metricQuad;
        const int e0 = m_dragIndex, e1 = (m_dragIndex + 1) % 4;
        const QPointF a = mq[e0], b = mq[e1];
        const QPointF a0 = mq[(e0 + 3) % 4], b0 = mq[(e1 + 1) % 4];
        const QPointF edgeDir = unitOf(b - a);
        QPointF nrm(-edgeDir.y(), edgeDir.x());
        if (QPointF::dotProduct(nrm, a - a0) < 0) nrm = -nrm;
        const double d = QPointF::dotProduct(m - m_dragStartMetric, nrm);
        const QPointF da = unitOf(a - a0), db = unitOf(b - b0);
        const double ka = QPointF::dotProduct(da, nrm), kb = QPointF::dotProduct(db, nrm);
        if (std::abs(ka) < 1e-6 || std::abs(kb) < 1e-6) return;
        const QPointF na = orig.toImage(m_cur, a + da * (d / ka));
        const QPointF nb = orig.toImage(m_cur, b + db * (d / kb));
        m_s.scene.planes = m_dragOrigPlanes;
        const QPointF oa = m_dragOrigPlanes[size_t(m_cur)].c[e0], ob = m_dragOrigPlanes[size_t(m_cur)].c[e1];
        m_s.scene.moveLinkedCorner(oa, na);
        m_s.scene.moveLinkedCorner(ob, nb);
        planesChanged();
        return;
    }
    case DPlaneMove: {
        IsPpScene orig;
        orig.imageSize = m_imageSize;
        orig.planes = m_dragOrigPlanes;
        orig.solve();
        QPointF m;
        if (!orig.toMetric(m_cur, img, &m)) return;
        if (QLineF(v, m_dragStartView).length() < 2) return;
        if (!m_dragUndoPushed) {
            m_undo.push_back(Snap{m_dragOrigPlanes, m_s.ops, m_s.measures, m_s.versions});
            m_redo.clear();
            m_dragUndoPushed = true;
        }
        const QPointF dm = m - m_dragStartMetric;
        m_s.scene.planes = m_dragOrigPlanes;
        for (int k = 0; k < 4; ++k) {
            const QPointF from = m_dragOrigPlanes[size_t(m_cur)].c[k];
            QPointF cm;
            orig.toMetric(m_cur, from, &cm);
            m_s.scene.moveLinkedCorner(from, orig.toImage(m_cur, cm + dm));
        }
        planesChanged();
        return;
    }
    case DTearFar: {
        // drag the torn-off plane's far edge
        IsPpPlane &p = m_s.scene.planes[size_t(m_cur)];
        const QPointF d = img - m_dragStartImg;
        p.c[2] = m_dragOrigPlane.c[2] + d;
        p.c[3] = m_dragOrigPlane.c[3] + d;
        planesChanged();
        return;
    }
    case DAngle: {
        if (!m_dragUndoPushed) {
            pushUndo();
            m_dragUndoPushed = true;
        }
        IsPpPlane &p = m_s.scene.planes[size_t(m_cur)];
        double a = m_dragOrigAngle + (v.x() - m_dragStartView.x()) * 0.5;
        a = std::fmod(a + 360.0, 360.0);
        p.angle = a;
        m_s.scene.applyAngle(m_cur);
        planesChanged();
        return;
    }
    case DNewSel: {
        QPointF m;
        if (!m_s.scene.toMetric(m_sel.plane, img, &m)) return;
        QPointF d = m - m_dragStartMetric;
        if (mods & Qt::ShiftModifier) {
            const double s = std::max(std::abs(d.x()), std::abs(d.y()));
            d = QPointF(d.x() < 0 ? -s : s, d.y() < 0 ? -s : s);
        }
        m_sel.r = QRectF(m_dragStartMetric, m_dragStartMetric + d).normalized();
        m_sel.on = m_sel.r.width() > 0.5 && m_sel.r.height() > 0.5;
        m_canvas->update();
        return;
    }
    case DMoveSel: {
        const int q = m_s.scene.planeAt(img, m_sel.plane);
        if (q >= 0 && q != m_sel.plane) {
            // the selection follows into the other plane, same real size
            QPointF m;
            if (m_s.scene.toMetric(q, img, &m)) {
                const QPointF grab = m_dragStartMetric - m_dragOrigSel.r.center();
                m_sel.plane = q;
                m_sel.r.moveCenter(m - grab);
                m_dragOrigSel = m_sel;
                m_dragStartMetric = m;
            }
        } else {
            QPointF m;
            if (!m_s.scene.toMetric(m_sel.plane, img, &m)) return;
            QPointF d = m - m_dragStartMetric;
            if (mods & Qt::ShiftModifier) d = std::abs(d.x()) > std::abs(d.y()) ? QPointF(d.x(), 0) : QPointF(0, d.y());
            m_sel.r = m_dragOrigSel.r.translated(d);
        }
        m_canvas->update();
        return;
    }
    case DFloatMove: {
        const int q = m_s.scene.planeAt(img, m_float.dstPlane);
        if (q >= 0 && q != m_float.dstPlane) {
            QPointF m;
            if (m_s.scene.toMetric(q, img, &m)) {
                QPointF grab = m_dragStartMetric - m_dragOrigFloat.dstCenter;
                if (m_float.dstPlane < 0) grab = QPointF();   // a paste centres on the pointer
                m_float.dstPlane = q;
                m_float.dstCenter = m - grab;
                m_dragOrigFloat = m_float;
                m_dragStartMetric = m;
                m_dupValid = false;
            }
        } else {
            QPointF m;
            if (!m_s.scene.toMetric(m_float.dstPlane, img, &m)) return;
            QPointF d = m - m_dragStartMetric;
            if (mods & Qt::ShiftModifier) d = std::abs(d.x()) > std::abs(d.y()) ? QPointF(d.x(), 0) : QPointF(0, d.y());
            m_float.dstCenter = m_dragOrigFloat.dstCenter + d;
            if (m_dupValid && m_dupPlane == m_float.dstPlane) m_dupDelta = d;
        }
        setLive(&m_float);
        return;
    }
    case DFillFrom: {
        // the selection fills from under the pointer
        const int q = m_s.scene.planeAt(img, m_float.srcPlane);
        QPointF m;
        if (q < 0 || !m_s.scene.toMetric(q, img, &m)) return;
        if (q != m_float.srcPlane) {
            m_float.srcPlane = q;
            m_dragStartMetric = m;
            m_dragOrigFloat = m_float;
        }
        const QPointF d = m - m_dragStartMetric;
        m_float.srcRect = m_dragOrigFloat.srcRect.translated(d);
        setLive(&m_float);
        return;
    }
    case DFloatScale: {
        QPointF m;
        if (!m_s.scene.toMetric(m_float.dstPlane, img, &m)) return;
        const double d0 = QLineF(m_dragStartMetric, m_dragOrigFloat.dstCenter).length();
        const double d1 = QLineF(m, m_dragOrigFloat.dstCenter).length();
        if (d0 < 1e-6) return;
        m_float.scale = qBound(0.01, m_dragOrigFloat.scale * d1 / d0, 100.0);
        setLive(&m_float);
        return;
    }
    case DFloatRotate: {
        QPointF m;
        if (!m_s.scene.toMetric(m_float.dstPlane, img, &m)) return;
        const QPointF c = m_dragOrigFloat.dstCenter;
        const double a0 = std::atan2(m_dragStartMetric.y() - c.y(), m_dragStartMetric.x() - c.x());
        const double a1 = std::atan2(m.y() - c.y(), m.x() - c.x());
        double deg = m_dragOrigFloat.rotation + qRadiansToDegrees(a1 - a0);
        if (mods & Qt::ShiftModifier) deg = std::round(deg / 15.0) * 15.0;
        m_float.rotation = deg;
        setLive(&m_float);
        return;
    }
    case DStroke: {
        if (QLineF(m_stroke.pts.back(), img).length() * m_zoom < 1.0) return;
        if (mods & Qt::ShiftModifier && m_stroke.pts.size() >= 1) {
            // a straight line along the plane's grid
            const QPointF first = m_stroke.pts.front();
            QPointF a, b;
            if (m_s.scene.toMetric(m_stroke.plane, first, &a) && m_s.scene.toMetric(m_stroke.plane, img, &b)) {
                const QPointF d = b - a;
                const QPointF c = std::abs(d.x()) > std::abs(d.y()) ? QPointF(b.x(), a.y()) : QPointF(a.x(), b.y());
                m_stroke.pts = {first, m_s.scene.toImage(m_stroke.plane, c)};
            }
        } else {
            m_stroke.pts.push_back(img);
        }
        setLive(&m_stroke);
        return;
    }
    case DMeasureNew:
    case DMeasureEnd: {
        IsPpMeasure &ms = m_s.measures[size_t(m_curMeasure)];
        QPointF m;
        if (!m_s.scene.toMetric(ms.plane, img, &m)) return;
        if (mods & Qt::ShiftModifier) {
            const QPointF other = m_dragEnd == 1 ? ms.a : ms.b;
            const QPointF d = m - other;
            const double ang = std::round(std::atan2(d.y(), d.x()) / (M_PI / 12)) * (M_PI / 12);
            const double l = std::hypot(d.x(), d.y());
            m = other + QPointF(std::cos(ang), std::sin(ang)) * l;
        }
        (m_dragEnd == 1 ? ms.b : ms.a) = m;
        syncMeasureOptions();
        m_canvas->update();
        return;
    }
    default:
        return;
    }
}

void Workspace::release(QMouseEvent *e)
{
    Q_UNUSED(e);
    const Drag d = m_drag;
    m_drag = DNone;
    switch (d) {
    case DPan:
        setTool(m_tool);
        break;
    case DStroke:
        if (m_strokeOn) {
            m_strokeOn = false;
            m_hasLastPaint = true;
            m_lastPaint = m_stroke.pts.back();
            const IsPpOp op = m_stroke;
            setLive(nullptr);
            commitOp(op);
        }
        break;
    case DMeasureNew:
        if (m_curMeasure >= 0) {
            const IsPpMeasure &ms = m_s.measures[size_t(m_curMeasure)];
            if (QLineF(ms.a, ms.b).length() < 1.0) {
                m_s.measures.erase(m_s.measures.begin() + m_curMeasure);
                m_curMeasure = -1;
                if (!m_undo.empty()) m_undo.pop_back();
            }
        }
        syncMeasureOptions();
        break;
    case DTearFar:
        planesChanged();
        break;
    default:
        break;
    }
    m_canvas->update();
}

void Workspace::doubleClick(QMouseEvent *e)
{
    if (m_tool != Marquee || e->button() != Qt::LeftButton) return;
    // select the whole plane
    const QPointF img = toImage(posOf(e));
    const int q = m_s.scene.planeAt(img, m_cur);
    if (q < 0) return;
    if (m_hasFloat) commitFloat();
    m_sel.on = true;
    m_sel.plane = q;
    m_sel.r = m_s.scene.solved()[size_t(q)].metricQuad.boundingRect();
    m_drag = DNone;
    m_canvas->update();
}

void Workspace::wheel(QWheelEvent *e)
{
    const QPointF v = e->position();
    if (e->modifiers() & (Qt::ControlModifier | Qt::AltModifier)) {
        const double steps = e->angleDelta().y() / 120.0;
        setZoom(m_zoom * std::pow(1.25, steps), v);
    } else {
        m_pan += QPointF(e->angleDelta().x(), e->angleDelta().y()) * 0.5;
        m_canvas->update();
    }
}

// ---------- keys

void Workspace::keyPressEvent(QKeyEvent *e)
{
    const Qt::KeyboardModifiers mods = e->modifiers() & ~Qt::KeypadModifier;
    const int key = e->key();

    if (key == Qt::Key_Escape) {
        if (!m_newNodes.empty()) {
            m_newNodes.clear();
            m_canvas->update();
            return;
        }
        QDialog::keyPressEvent(e);
        return;
    }
    if (key == Qt::Key_Return || key == Qt::Key_Enter) {
        accept();
        return;
    }
    if (mods == Qt::ControlModifier && key == Qt::Key_Z) { undo(); return; }
    if ((mods == (Qt::ControlModifier | Qt::ShiftModifier) && key == Qt::Key_Z)
        || (mods == (Qt::ControlModifier | Qt::AltModifier) && key == Qt::Key_Z)) {
        if (mods & Qt::ShiftModifier) redo();
        else undo();
        return;
    }
    if (mods == Qt::ControlModifier && key == Qt::Key_V) { paste(); return; }
    if (mods == (Qt::ControlModifier | Qt::ShiftModifier) && key == Qt::Key_T) { repeatDuplicate(); return; }
    if (mods == Qt::ControlModifier && key == Qt::Key_D) {
        if (m_hasFloat) commitFloat();
        m_sel.on = false;
        m_canvas->update();
        return;
    }
    if (mods == Qt::ControlModifier && (key == Qt::Key_Plus || key == Qt::Key_Equal)) {
        setZoom(m_zoom * 1.5, QPointF(m_canvas->width() / 2.0, m_canvas->height() / 2.0));
        return;
    }
    if (mods == Qt::ControlModifier && key == Qt::Key_Minus) {
        setZoom(m_zoom / 1.5, QPointF(m_canvas->width() / 2.0, m_canvas->height() / 2.0));
        return;
    }
    if (mods == Qt::ControlModifier && key == Qt::Key_0) { fit(); return; }
    if (key == Qt::Key_Space && !e->isAutoRepeat()) {
        m_spaceHand = true;
        m_canvas->setCursor(Qt::OpenHandCursor);
        return;
    }
    if (key == Qt::Key_X && mods == Qt::NoModifier) {
        // hold X: zoom in on the pointer (placing nodes precisely)
        if (!e->isAutoRepeat() && !m_tempZoom) {
            m_tempZoom = true;
            m_savedZoom = m_zoom;
            m_savedPan = m_pan;
            const QPointF anchor = m_hoverValid ? toView(m_hover) : QPointF(m_canvas->width() / 2.0, m_canvas->height() / 2.0);
            setZoom(m_zoom * 2.0, anchor);
        }
        return;
    }
    if (key == Qt::Key_Backspace || key == Qt::Key_Delete) {
        if (!m_newNodes.empty()) {
            m_newNodes.pop_back();
        } else if (m_tool == Measure && m_curMeasure >= 0) {
            pushUndo();
            m_s.measures.erase(m_s.measures.begin() + m_curMeasure);
            m_curMeasure = -1;
            syncMeasureOptions();
        } else if ((m_tool == EditPlane || m_tool == CreatePlane) && m_cur >= 0) {
            pushUndo();
            m_s.scene.removePlane(m_cur);
            m_cur = m_s.scene.planes.empty() ? -1 : std::min(m_cur, int(m_s.scene.planes.size()) - 1);
            planesChanged();
        } else if (m_hasFloat) {
            m_hasFloat = false;
            setLive(nullptr);
        }
        m_canvas->update();
        return;
    }
    if (mods == Qt::NoModifier || mods == Qt::ShiftModifier) {
        const bool shift = mods == Qt::ShiftModifier;
        QSpinBox *dia = m_tool == Stamp ? m_stDia : m_brDia;
        QSpinBox *hard = m_tool == Stamp ? m_stHard : m_brHard;
        if (key == Qt::Key_BracketLeft || key == Qt::Key_BraceLeft) {
            if (shift) hard->setValue(hard->value() - 25);
            else dia->setValue(std::max(1, int(dia->value() * 0.9)));
            m_canvas->update();
            return;
        }
        if (key == Qt::Key_BracketRight || key == Qt::Key_BraceRight) {
            if (shift) hard->setValue(hard->value() + 25);
            else dia->setValue(std::max(dia->value() + 1, int(dia->value() * 1.1)));
            m_canvas->update();
            return;
        }
    }
    if (mods == Qt::NoModifier && !(qobject_cast<QLineEdit *>(focusWidget()) || qobject_cast<QAbstractSpinBox *>(focusWidget()))) {
        const QString t = e->text().toUpper();
        if (t.size() == 1) {
            const char *pos = std::strchr(kToolKeys, t.at(0).toLatin1());
            if (pos && *pos) {
                setTool(Tool(pos - kToolKeys));
                return;
            }
        }
    }
    QDialog::keyPressEvent(e);
}

void Workspace::keyReleaseEvent(QKeyEvent *e)
{
    if (e->isAutoRepeat()) return;
    if (e->key() == Qt::Key_Space) {
        m_spaceHand = false;
        setTool(m_tool);
        return;
    }
    if (e->key() == Qt::Key_X && m_tempZoom) {
        m_tempZoom = false;
        m_zoom = m_savedZoom;
        m_pan = m_savedPan;
        updateZoomBox();
        m_canvas->update();
        return;
    }
    QDialog::keyReleaseEvent(e);
}

} // namespace

// ------------------------------------------------------------------ filter
#ifndef IS_PP_HARNESS

IsPerspectivePlaneFilter::IsPerspectivePlaneFilter()
    : IsPlaneFilter(id(), FiltersCategoryOtherId, i18n("Perspective P&lane..."))
{
    // the session is replayed once over the whole layer
    setSupportsThreading(false);
    setSupportsAdjustmentLayers(false);
    setShowConfigurationWidget(false);
}

KoID IsPerspectivePlaneFilter::id()
{
    return KoID("is_perspective_plane", i18n("Perspective Plane"));
}

KisFilterConfigurationSP IsPerspectivePlaneFilter::defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const
{
    KisFilterConfigurationSP config = factoryConfiguration(resourcesInterface);
    config->setProperty("session", QString());
    config->setProperty("clip_key", QString());
    return config;
}

KisFilterConfigurationSP IsPerspectivePlaneFilter::execWorkspace(WorkspaceContext &context) const
{
    Workspace w(context);
    const int result = w.exec();
    if (result != QDialog::Accepted) return KisFilterConfigurationSP();

    // like PS: planes and measurements stay with the document
    context.documentData = w.documentJson();
    context.documentDataChanged = true;
    if (!w.hasEdits()) return KisFilterConfigurationSP();

    KisFilterConfigurationSP config = defaultConfiguration(KisGlobalResourcesInterface::instance());
    config->setProperty("session", w.sessionJson());
    config->setProperty("clip_key", w.clipKey());
    return config;
}

QRect IsPerspectivePlaneFilter::inputRect(const QRect &applyRect, const QRect &canvas, const KisFilterConfigurationSP, int) const
{
    return canvas.isEmpty() ? applyRect : (canvas | applyRect);
}

void IsPerspectivePlaneFilter::run(const Planes &in, Planes &out, int, const KisFilterConfigurationSP config) const
{
    // start from the layer as it is
    auto copyOut = [&](const Planes &src) {
        for (int y = 0; y < out.h; ++y) {
            const int sy = out.oy + y - src.oy;
            if (sy < 0 || sy >= src.h) continue;
            for (int ch = 0; ch < 4; ++ch) {
                for (int x = 0; x < out.w; ++x) {
                    const int sx = out.ox + x - src.ox;
                    if (sx < 0 || sx >= src.w) continue;
                    out.at(ch, x, y) = src.at(ch, sx, sy);
                }
            }
        }
    };
    const QString json = config ? config->getString("session") : QString();
    IsPpSession session;
    const QRect canvas = context().canvas.isEmpty() ? QRect(in.ox, in.oy, in.w, in.h) : context().canvas;
    session.scene.imageSize = canvas.size();
    if (json.isEmpty() || !session.fromJson(json) || session.ops.empty()) {
        copyOut(in);
        return;
    }
    session.clipboard = recallClip(config->getString("clip_key"));

    // the ops are in image coordinates; the planes start at the canvas origin
    Planes work = in;
    work.ox = in.ox - canvas.x();
    work.oy = in.oy - canvas.y();
    IsPpTarget t;
    t.img = &work;
    t.scale = 1.0;
    QHash<int, IsPpScene> scenes;
    for (const IsPpOp &op : session.ops) {
        if (op.fromClipboard && session.clipboard.isNull()) continue;
        if (!scenes.contains(op.sceneIndex)) scenes.insert(op.sceneIndex, session.sceneFor(op.sceneIndex));
        IsPp::apply(t, scenes[op.sceneIndex], op, session.clipboard, session.measures);
    }
    work.ox = in.ox;
    work.oy = in.oy;
    copyOut(work);
}

#else
// preview harness (tools/pp-harness): open the window without Krita
QString isPpHarnessRun(const KisFilter::WorkspaceContext &ctx, const std::function<void(QDialog *)> &script)
{
    Workspace w(ctx);
    script(&w);
    return w.sessionJson() + QStringLiteral("\n@@\n") + w.documentJson();
}
#endif
