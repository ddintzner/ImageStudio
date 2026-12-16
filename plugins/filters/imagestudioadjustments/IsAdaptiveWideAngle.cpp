/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "IsAdaptiveWideAngle.h"
#include "IsWideAngleEngine.h"
#include "IsPerspectiveEngine.h"   // IsPp::fromQImage / toQImage

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QCursor>
#include <QDialog>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSettings>
#include <QSlider>
#include <QSpinBox>
#include <QStandardItemModel>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QtMath>

#include <kis_paint_device.h>
#include <filter/kis_filter_category_ids.h>
#include <filter/kis_filter_configuration.h>

#include <KisGlobalResourcesInterface.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <limits>

namespace
{

enum Tool { ConstraintTool, PolygonTool, MoveTool, HandTool, ZoomTool, ToolCount };
const char kToolKeys[] = "CYMHZ";

QString toolTipFor(Tool t)
{
    switch (t) {
    case ConstraintTool: return i18n("Constraint Tool (C)\nClick two points to straighten a line. Shift: horizontal/vertical. Alt-click a constraint to delete it.");
    case PolygonTool: return i18n("Polygon Constraint Tool (Y)\nClick points around an area that must look like a plain perspective view. Click the first point to close.");
    case MoveTool: return i18n("Move Tool (M)\nDrag to move the corrected image in the frame.");
    case HandTool: return i18n("Hand Tool (H)");
    case ZoomTool: return i18n("Zoom Tool (Z)\nClick to zoom in, Alt-click to zoom out.");
    default: return QString();
    }
}

QIcon toolIcon(Tool t)
{
    QPixmap pm(22, 22);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    const QColor ink(220, 220, 220);
    switch (t) {
    case ConstraintTool: {
        // a bent line with two end dots, straightened
        QPainterPath path(QPointF(3, 16));
        path.quadTo(QPointF(11, 6), QPointF(19, 16));
        p.setPen(QPen(QColor(140, 140, 140), 1.2, Qt::DashLine));
        p.drawPath(path);
        p.setPen(QPen(ink, 1.8));
        p.drawLine(QPointF(3, 16), QPointF(19, 16));
        p.setBrush(ink);
        p.drawEllipse(QPointF(3, 16), 2.2, 2.2);
        p.drawEllipse(QPointF(19, 16), 2.2, 2.2);
        break;
    }
    case PolygonTool: {
        QPolygonF poly({QPointF(4, 6), QPointF(17, 4), QPointF(19, 17), QPointF(6, 18)});
        p.setPen(QPen(ink, 1.6));
        p.drawPolygon(poly);
        p.setBrush(ink);
        for (const QPointF &q : poly) p.drawEllipse(q, 1.8, 1.8);
        break;
    }
    case MoveTool: {
        p.setPen(QPen(ink, 1.6));
        p.drawLine(QPointF(11, 2), QPointF(11, 20));
        p.drawLine(QPointF(2, 11), QPointF(20, 11));
        p.setBrush(ink);
        p.drawPolygon(QPolygonF({QPointF(11, 1), QPointF(8, 5), QPointF(14, 5)}));
        p.drawPolygon(QPolygonF({QPointF(11, 21), QPointF(8, 17), QPointF(14, 17)}));
        p.drawPolygon(QPolygonF({QPointF(1, 11), QPointF(5, 8), QPointF(5, 14)}));
        p.drawPolygon(QPolygonF({QPointF(21, 11), QPointF(17, 8), QPointF(17, 14)}));
        break;
    }
    case HandTool: {
        QPainterPath a;
        a.addRoundedRect(QRectF(5, 9, 12, 10), 4, 4);
        for (int i = 0; i < 4; ++i) a.addRoundedRect(QRectF(5 + i * 3, 3 + (i == 0 || i == 3 ? 2 : 0), 2.6, 9), 1.3, 1.3);
        p.fillPath(a.simplified(), ink);
        break;
    }
    case ZoomTool:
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

inline QPointF posOf(const QMouseEvent *e)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    return e->position();
#else
    return e->localPos();
#endif
}

QColor kindColor(IsWaConstraint::Kind k)
{
    switch (k) {
    case IsWaConstraint::Arbitrary: return QColor(70, 220, 90);
    case IsWaConstraint::Horizontal: return QColor(250, 215, 40);
    case IsWaConstraint::Vertical: return QColor(235, 70, 230);
    default: return QColor(40, 220, 235);
    }
}
const QColor kPolygonColor(70, 140, 255);
const QColor kFailedColor(240, 50, 50);

double segDistance(const QPointF &p, const QPointF &a, const QPointF &b)
{
    const QPointF d = b - a;
    const double l2 = d.x() * d.x() + d.y() * d.y();
    const double t = l2 > 0 ? qBound(0.0, QPointF::dotProduct(p - a, d) / l2, 1.0) : 0.0;
    const QPointF q = a + d * t;
    return std::hypot(p.x() - q.x(), p.y() - q.y());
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
    void wheelEvent(QWheelEvent *e) override;
    void resizeEvent(QResizeEvent *) override;
    void leaveEvent(QEvent *) override;
};

class Loupe : public QWidget
{
public:
    explicit Loupe(Workspace *w);
    Workspace *ws;

protected:
    void paintEvent(QPaintEvent *) override;
};

class Workspace : public QDialog
{
public:
    explicit Workspace(const KisFilter::WorkspaceContext &ctx);

    const IsWaSettings &settings() const { return m_s; }
    bool hasEdits() const { return true; }

    void paintCanvas(QPainter &p);
    void paintLoupe(QPainter &p, const QRect &r);
    void press(QMouseEvent *e);
    void move(QMouseEvent *e);
    void release(QMouseEvent *e);
    void wheel(QWheelEvent *e);
    void canvasResized() { if (!m_fitted) fit(); }
    void hoverLeft() { m_hoverValid = false; m_canvas->update(); m_loupe->update(); }

    // harness / tests
    void setToolPublic(int t) { setTool(Tool(t)); }

protected:
    void keyPressEvent(QKeyEvent *e) override;
    void keyReleaseEvent(QKeyEvent *e) override;

private:
    // view: canvas px = preview px * m_zoom + m_pan; preview px = full px * m_ws
    QPointF toPreview(const QPointF &v) const { return (v - m_pan) / m_zoom; }
    QPointF toView(const QPointF &pr) const { return pr * m_zoom + m_pan; }
    void fit();
    void setZoom(double z, const QPointF &anchorView);
    void updateZoomBox();

    //! photo pixel (full size) -> canvas px, through the current mesh when Preview is on
    QPointF photoToView(const QPointF &photo) const;
    //! canvas px -> photo pixel (full size); false outside the image
    bool viewToPhoto(const QPointF &v, QPointF *photo) const;
    QPolygonF constraintView(const IsWaConstraint &c) const;
    QPolygonF polygonView(const IsWaPolygon &poly) const;
    int constraintAt(const QPointF &v) const;
    int polygonAt(const QPointF &v) const;
    bool endpointAt(const QPointF &v, int *index, bool *isB) const;

    void scheduleRefresh() { m_refresh->start(); }
    void refresh();
    void pushUndo();
    void undo();
    void redo();
    void setTool(Tool t);
    void updateHint();
    void syncControls();
    void readControls();
    void showGearMenu();
    void constraintMenu(int index, const QPoint &globalPos);

    // data
    IsWaSettings m_s;
    IsWaMesh m_mesh;
    QSize m_size;              //!< full image size
    double m_ws = 1.0;         //!< preview scale
    IsPlanes m_base;           //!< photo at m_ws
    QImage m_photo;            //!< photo at m_ws
    QImage m_shown;            //!< corrected preview at m_ws
    std::vector<float> m_inv;  //!< photo position (full px) of each preview px
    bool m_hasLens = false;

    std::vector<QString> m_undo, m_redo;

    // view
    double m_zoom = 1.0;
    QPointF m_pan;
    bool m_fitted = false;

    // interaction
    Tool m_tool = ConstraintTool;
    bool m_spaceHand = false;
    enum Drag { None, NewLine, EndPoint, Pan, MoveImage } m_drag = None;
    QPointF m_pressView, m_lastView;
    QPointF m_newA;            //!< photo
    int m_dragIndex = -1;
    bool m_dragB = false;
    QPointF m_moveStartOffset;
    std::vector<QPointF> m_newPoly;   //!< photo
    QPointF m_hover;
    bool m_hoverValid = false;
    bool m_updatingControls = false;

    // widgets
    Canvas *m_canvas = nullptr;
    Loupe *m_loupe = nullptr;
    QLabel *m_hint = nullptr;
    QToolButton *m_toolButtons[ToolCount] = {};
    QComboBox *m_correction = nullptr;
    QSlider *m_scaleSlider = nullptr;
    QSpinBox *m_scaleSpin = nullptr;
    QSlider *m_focalSlider = nullptr;
    QDoubleSpinBox *m_focalSpin = nullptr;
    QSlider *m_cropSlider = nullptr;
    QDoubleSpinBox *m_cropSpin = nullptr;
    QCheckBox *m_asShot = nullptr;
    QComboBox *m_zoomBox = nullptr;
    QCheckBox *m_preview = nullptr;
    QCheckBox *m_showConstraints = nullptr;
    QCheckBox *m_showMesh = nullptr;
    QTimer *m_refresh = nullptr;
};

Canvas::Canvas(Workspace *w)
    : QWidget(w)
    , ws(w)
{
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setMinimumSize(480, 320);
    setAttribute(Qt::WA_OpaquePaintEvent);
}
void Canvas::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    ws->paintCanvas(p);
}
void Canvas::mousePressEvent(QMouseEvent *e) { ws->press(e); }
void Canvas::mouseMoveEvent(QMouseEvent *e) { ws->move(e); }
void Canvas::mouseReleaseEvent(QMouseEvent *e) { ws->release(e); }
void Canvas::wheelEvent(QWheelEvent *e) { ws->wheel(e); }
void Canvas::resizeEvent(QResizeEvent *) { ws->canvasResized(); }
void Canvas::leaveEvent(QEvent *) { ws->hoverLeft(); }

Loupe::Loupe(Workspace *w)
    : QWidget(w)
    , ws(w)
{
    setFixedSize(236, 160);
}
void Loupe::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    ws->paintLoupe(p, rect());
}

// ------------------------------------------------------------------ workspace

QSlider *hSlider(QWidget *parent, int lo, int hi)
{
    QSlider *s = new QSlider(Qt::Horizontal, parent);
    s->setRange(lo, hi);
    return s;
}

Workspace::Workspace(const KisFilter::WorkspaceContext &ctx)
    : QDialog(ctx.parent)
{
    setWindowTitle(ctx.documentName.isEmpty() ? i18n("Adaptive Wide Angle")
                                              : i18n("Adaptive Wide Angle (%1)", ctx.documentName));
    setSizeGripEnabled(true);
    m_size = ctx.imageBounds.size().expandedTo(QSize(1, 1));

    // starting settings: the document's constraints, else the saved default
    bool loaded = false;
    if (!ctx.documentData.isEmpty()) loaded = m_s.fromJson(ctx.documentData);
    if (!loaded) {
        QSettings cfg;
        const QString def = cfg.value("imagestudio/adaptiveWideAngleDefault").toString();
        if (!def.isEmpty() && m_s.fromJson(def)) {
            // a default keeps the lens settings only; constraints are per photo
            m_s.constraints.clear();
            m_s.polygons.clear();
            m_s.offset = QPointF();
        }
    }
    // no EXIF reading in the filter: focal length is set by hand
    m_hasLens = false;

    {
        const QRect b = ctx.imageBounds;
        const int longest = std::max(m_size.width(), m_size.height());
        m_ws = longest > 1600 ? 1600.0 / longest : 1.0;
        QImage full = ctx.device ? ctx.device->convertToQImage(nullptr, b.x(), b.y(), b.width(), b.height()) : QImage();
        if (full.isNull()) {
            full = QImage(m_size, QImage::Format_ARGB32);
            full.fill(Qt::transparent);
        }
        if (m_ws < 1.0) {
            full = full.scaled(std::max(1, int(std::lround(m_size.width() * m_ws))), std::max(1, int(std::lround(m_size.height() * m_ws))),
                               Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        }
        m_photo = full.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        IsPp::fromQImage(full, m_base);
    }

    m_refresh = new QTimer(this);
    m_refresh->setSingleShot(true);
    m_refresh->setInterval(0);
    connect(m_refresh, &QTimer::timeout, this, [this]() { refresh(); });

    // ---------- layout: toolbox | canvas | settings
    QHBoxLayout *outer = new QHBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    QWidget *toolbox = new QWidget(this);
    QVBoxLayout *tb = new QVBoxLayout(toolbox);
    tb->setContentsMargins(3, 8, 3, 8);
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
    outer->addWidget(toolbox);

    QWidget *mid = new QWidget(this);
    QVBoxLayout *ml = new QVBoxLayout(mid);
    ml->setContentsMargins(0, 0, 0, 0);
    ml->setSpacing(0);
    m_hint = new QLabel(mid);
    m_hint->setWordWrap(true);
    m_hint->setContentsMargins(10, 6, 10, 6);
    m_hint->setStyleSheet("color: #bdbdbd;");
    ml->addWidget(m_hint);
    m_canvas = new Canvas(this);
    ml->addWidget(m_canvas, 1);
    QWidget *bot = new QWidget(mid);
    QHBoxLayout *bl = new QHBoxLayout(bot);
    bl->setContentsMargins(10, 4, 10, 4);
    QToolButton *zoomOut = new QToolButton(bot);
    zoomOut->setText(QStringLiteral("−"));
    QToolButton *zoomIn = new QToolButton(bot);
    zoomIn->setText(QStringLiteral("+"));
    m_zoomBox = new QComboBox(bot);
    for (int z : {25, 33, 50, 66, 100, 200, 300, 400, 800}) m_zoomBox->addItem(QString("%1%").arg(z), z);
    m_zoomBox->addItem(i18n("Fit In View"), 0);
    connect(zoomOut, &QToolButton::clicked, this, [this]() { setZoom(m_zoom / 1.5, QPointF(m_canvas->width() / 2.0, m_canvas->height() / 2.0)); });
    connect(zoomIn, &QToolButton::clicked, this, [this]() { setZoom(m_zoom * 1.5, QPointF(m_canvas->width() / 2.0, m_canvas->height() / 2.0)); });
    connect(m_zoomBox, QOverload<int>::of(&QComboBox::activated), this, [this](int i) {
        const int z = m_zoomBox->itemData(i).toInt();
        if (z == 0) fit();
        else setZoom(z / 100.0 / m_ws, QPointF(m_canvas->width() / 2.0, m_canvas->height() / 2.0));
    });
    bl->addWidget(zoomOut);
    bl->addWidget(zoomIn);
    bl->addWidget(m_zoomBox);
    bl->addStretch(1);
    m_preview = new QCheckBox(i18n("Preview"), bot);
    m_showConstraints = new QCheckBox(i18n("Show Constraints"), bot);
    m_showMesh = new QCheckBox(i18n("Show Mesh"), bot);
    m_preview->setChecked(true);
    m_showConstraints->setChecked(true);
    bl->addWidget(m_preview);
    bl->addWidget(m_showConstraints);
    bl->addWidget(m_showMesh);
    for (QCheckBox *c : {m_preview, m_showConstraints, m_showMesh}) connect(c, &QCheckBox::toggled, m_canvas, [this]() { m_canvas->update(); m_loupe->update(); });
    ml->addWidget(bot);
    outer->addWidget(mid, 1);

    QWidget *side = new QWidget(this);
    side->setFixedWidth(260);
    QVBoxLayout *sl = new QVBoxLayout(side);
    sl->setContentsMargins(10, 8, 10, 8);
    sl->setSpacing(8);
    QHBoxLayout *head = new QHBoxLayout();
    QToolButton *gear = new QToolButton(side);
    gear->setText(QStringLiteral("⚙"));
    gear->setToolTip(i18n("Settings and Commands for Adaptive Wide Angle"));
    gear->setFixedSize(30, 24);
    connect(gear, &QToolButton::clicked, this, [this]() { showGearMenu(); });
    head->addWidget(gear);
    head->addStretch(1);
    QVBoxLayout *okc = new QVBoxLayout();
    QPushButton *ok = new QPushButton(i18n("OK"), side);
    QPushButton *cancel = new QPushButton(i18n("Cancel"), side);
    ok->setDefault(true);
    ok->setAutoDefault(false);
    cancel->setAutoDefault(false);
    ok->setMinimumWidth(92);
    cancel->setMinimumWidth(92);
    connect(ok, &QPushButton::clicked, this, &QDialog::accept);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    okc->addWidget(ok);
    okc->addWidget(cancel);
    head->addLayout(okc);
    sl->addLayout(head);

    QGridLayout *g = new QGridLayout();
    g->setHorizontalSpacing(6);
    g->setVerticalSpacing(6);
    g->addWidget(new QLabel(i18n("Correction:"), side), 0, 0);
    m_correction = new QComboBox(side);
    m_correction->addItem(i18n("Fisheye"), int(IsWaSettings::Fisheye));
    m_correction->addItem(i18n("Perspective"), int(IsWaSettings::Perspective));
    m_correction->addItem(i18n("Panorama"), -1);
    m_correction->addItem(i18n("Full Spherical"), int(IsWaSettings::FullSpherical));
    m_correction->addItem(i18n("Auto"), int(IsWaSettings::Auto));
    {
        // Panorama needs the stitching data of a merged panorama
        if (auto *model = qobject_cast<QStandardItemModel *>(m_correction->model())) {
            if (QStandardItem *it = model->item(2)) it->setEnabled(false);
        }
        m_correction->setItemData(2, i18n("Needs the stitching data of a merged panorama"), Qt::ToolTipRole);
    }
    g->addWidget(m_correction, 0, 1, 1, 2);

    g->addWidget(new QLabel(i18n("Scale:"), side), 1, 0);
    m_scaleSlider = hSlider(side, 50, 150);
    m_scaleSpin = new QSpinBox(side);
    m_scaleSpin->setRange(50, 150);
    m_scaleSpin->setSuffix(QStringLiteral(" %"));
    m_scaleSpin->setKeyboardTracking(false);
    g->addWidget(m_scaleSlider, 2, 0, 1, 2);
    g->addWidget(m_scaleSpin, 1, 2);

    g->addWidget(new QLabel(i18n("Focal Length:"), side), 3, 0);
    m_focalSlider = hSlider(side, 10, 1000);
    m_focalSpin = new QDoubleSpinBox(side);
    m_focalSpin->setRange(1.0, 100.0);
    m_focalSpin->setDecimals(2);
    m_focalSpin->setSingleStep(0.1);
    m_focalSpin->setSuffix(i18n(" mm"));
    m_focalSpin->setKeyboardTracking(false);
    g->addWidget(m_focalSlider, 4, 0, 1, 2);
    g->addWidget(m_focalSpin, 3, 2);

    g->addWidget(new QLabel(i18n("Crop Factor:"), side), 5, 0);
    m_cropSlider = hSlider(side, 10, 1000);
    m_cropSpin = new QDoubleSpinBox(side);
    m_cropSpin->setRange(0.1, 10.0);
    m_cropSpin->setDecimals(2);
    m_cropSpin->setSingleStep(0.01);
    m_cropSpin->setKeyboardTracking(false);
    g->addWidget(m_cropSlider, 6, 0, 1, 2);
    g->addWidget(m_cropSpin, 5, 2);

    m_asShot = new QCheckBox(i18n("As Shot"), side);
    m_asShot->setEnabled(m_hasLens);
    m_asShot->setToolTip(i18n("Uses the focal length recorded by the camera (not available for this image)"));
    g->addWidget(m_asShot, 7, 0, 1, 3);
    g->setColumnStretch(1, 1);
    sl->addLayout(g);

    QLabel *lens = new QLabel(m_hasLens ? QString() : i18n("No lens data in this image. Set Focal Length and Crop Factor by hand."), side);
    lens->setWordWrap(true);
    lens->setStyleSheet("color: #9a9a9a;");
    sl->addWidget(lens);
    sl->addStretch(1);
    m_loupe = new Loupe(this);
    sl->addWidget(m_loupe, 0, Qt::AlignHCenter);
    outer->addWidget(side);

    // ---------- control wiring
    connect(m_correction, QOverload<int>::of(&QComboBox::activated), this, [this]() { pushUndo(); readControls(); });
    connect(m_scaleSlider, &QSlider::valueChanged, this, [this](int v) { if (!m_updatingControls) { m_updatingControls = true; m_scaleSpin->setValue(v); m_updatingControls = false; readControls(); } });
    connect(m_scaleSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int v) { if (!m_updatingControls) { m_updatingControls = true; m_scaleSlider->setValue(v); m_updatingControls = false; readControls(); } });
    connect(m_focalSlider, &QSlider::valueChanged, this, [this](int v) { if (!m_updatingControls) { m_updatingControls = true; m_focalSpin->setValue(v / 10.0); m_updatingControls = false; readControls(); } });
    connect(m_focalSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double v) { if (!m_updatingControls) { m_updatingControls = true; m_focalSlider->setValue(int(std::lround(v * 10))); m_updatingControls = false; readControls(); } });
    connect(m_cropSlider, &QSlider::valueChanged, this, [this](int v) { if (!m_updatingControls) { m_updatingControls = true; m_cropSpin->setValue(v / 100.0); m_updatingControls = false; readControls(); } });
    connect(m_cropSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double v) { if (!m_updatingControls) { m_updatingControls = true; m_cropSlider->setValue(int(std::lround(v * 100))); m_updatingControls = false; readControls(); } });
    for (QSlider *s : {m_scaleSlider, m_focalSlider, m_cropSlider}) connect(s, &QSlider::sliderPressed, this, [this]() { pushUndo(); });

    syncControls();
    setTool(ConstraintTool);
    resize(1180, 760);
    refresh();
}

void Workspace::syncControls()
{
    m_updatingControls = true;
    const int idx = m_correction->findData(int(m_s.correction));
    m_correction->setCurrentIndex(idx >= 0 ? idx : 4);
    m_scaleSlider->setValue(int(std::lround(m_s.scale)));
    m_scaleSpin->setValue(int(std::lround(m_s.scale)));
    m_focalSlider->setValue(int(std::lround(m_s.focalLength * 10)));
    m_focalSpin->setValue(m_s.focalLength);
    m_cropSlider->setValue(int(std::lround(m_s.cropFactor * 100)));
    m_cropSpin->setValue(m_s.cropFactor);
    m_updatingControls = false;
}

void Workspace::readControls()
{
    if (m_updatingControls) return;
    const int c = m_correction->currentData().toInt();
    if (c >= 0) m_s.correction = IsWaSettings::Correction(c);
    m_s.scale = m_scaleSpin->value();
    m_s.focalLength = m_focalSpin->value();
    m_s.cropFactor = m_cropSpin->value();
    scheduleRefresh();
}

void Workspace::refresh()
{
    m_mesh.solve(m_s, m_size);
    IsPlanes out;
    out.resize(m_base.w, m_base.h);
    m_mesh.render(m_base, m_ws, out, m_ws, &m_inv);
    m_shown = IsPp::toQImage(out).convertToFormat(QImage::Format_ARGB32_Premultiplied);
    m_canvas->update();
    m_loupe->update();
}

void Workspace::pushUndo()
{
    m_undo.push_back(m_s.toJson());
    if (m_undo.size() > 100) m_undo.erase(m_undo.begin());
    m_redo.clear();
}

void Workspace::undo()
{
    if (m_undo.empty()) return;
    m_redo.push_back(m_s.toJson());
    m_s.fromJson(m_undo.back());
    m_undo.pop_back();
    syncControls();
    refresh();
}

void Workspace::redo()
{
    if (m_redo.empty()) return;
    m_undo.push_back(m_s.toJson());
    m_s.fromJson(m_redo.back());
    m_redo.pop_back();
    syncControls();
    refresh();
}

void Workspace::setTool(Tool t)
{
    if (t != PolygonTool) m_newPoly.clear();
    m_tool = t;
    for (int i = 0; i < ToolCount; ++i) m_toolButtons[i]->setChecked(i == t);
    switch (t) {
    case HandTool: m_canvas->setCursor(Qt::OpenHandCursor); break;
    case MoveTool: m_canvas->setCursor(Qt::SizeAllCursor); break;
    case ZoomTool: m_canvas->setCursor(Qt::PointingHandCursor); break;
    default: m_canvas->setCursor(Qt::CrossCursor); break;
    }
    updateHint();
    m_canvas->update();
}

void Workspace::updateHint()
{
    QString t;
    switch (m_tool) {
    case ConstraintTool: t = i18n("Click a point on a line that should be straight, then click its other end. Shift-click: horizontal or vertical. Drag an end point to adjust it, Alt-click a constraint to delete it, right-click to change its type."); break;
    case PolygonTool: t = i18n("Click around an area that should look like a plain perspective view. Click the first point to close the polygon. Alt-click a polygon to delete it."); break;
    case MoveTool: t = i18n("Drag to move the corrected image in the frame."); break;
    case HandTool: t = i18n("Drag to scroll the view."); break;
    case ZoomTool: t = i18n("Click to zoom in. Alt-click to zoom out."); break;
    default: break;
    }
    m_hint->setText(t);
}

// ---------- view

void Workspace::fit()
{
    if (m_canvas->width() < 10 || m_canvas->height() < 10) return;
    const double w = m_base.w, h = m_base.h;
    m_zoom = std::min((m_canvas->width() - 24) / w, (m_canvas->height() - 24) / h);
    m_zoom = std::max(0.02, m_zoom);
    m_pan = QPointF((m_canvas->width() - w * m_zoom) / 2.0, (m_canvas->height() - h * m_zoom) / 2.0);
    m_fitted = true;
    updateZoomBox();
    m_canvas->update();
}

void Workspace::setZoom(double z, const QPointF &anchorView)
{
    z = qBound(0.02, z, 32.0);
    const QPointF pr = toPreview(anchorView);
    m_zoom = z;
    m_pan = anchorView - pr * m_zoom;
    m_fitted = true;
    updateZoomBox();
    m_canvas->update();
}

void Workspace::updateZoomBox()
{
    const QString text = QString("%1%").arg(qRound(m_zoom * m_ws * 100.0));
    int idx = m_zoomBox->findText(text);
    if (idx < 0) {
        m_zoomBox->setItemText(m_zoomBox->count() - 1, i18n("Fit In View"));
        if (m_zoomBox->count() > 10) m_zoomBox->removeItem(0);
        m_zoomBox->insertItem(0, text, -1);
        idx = 0;
    }
    m_zoomBox->setCurrentIndex(idx);
}

QPointF Workspace::photoToView(const QPointF &photo) const
{
    const QPointF out = m_preview->isChecked() ? m_mesh.forward(photo) : photo;
    return toView(out * m_ws);
}

bool Workspace::viewToPhoto(const QPointF &v, QPointF *photo) const
{
    const QPointF pr = toPreview(v);
    if (!m_preview->isChecked()) {
        const QPointF p = pr / m_ws;
        if (p.x() < 0 || p.y() < 0 || p.x() > m_size.width() || p.y() > m_size.height()) return false;
        *photo = p;
        return true;
    }
    const int x = int(std::floor(pr.x())), y = int(std::floor(pr.y()));
    if (x < 0 || y < 0 || x >= m_base.w || y >= m_base.h || m_inv.empty()) return false;
    const size_t k = (size_t(y) * m_base.w + x) * 2;
    if (std::isnan(m_inv[k])) return false;
    *photo = QPointF(m_inv[k], m_inv[k + 1]);
    return true;
}

QPolygonF Workspace::constraintView(const IsWaConstraint &c) const
{
    QPolygonF pl;
    for (const QPointF &q : m_mesh.constraintCurve(c)) pl << photoToView(q);
    return pl;
}

QPolygonF Workspace::polygonView(const IsWaPolygon &poly) const
{
    // each edge is a straight line in the scene: follow its great circle
    QPolygonF pl;
    for (size_t i = 0; i < poly.pts.size(); ++i) {
        IsWaConstraint e;
        e.a = poly.pts[i];
        e.b = poly.pts[(i + 1) % poly.pts.size()];
        const std::vector<QPointF> curve = m_mesh.constraintCurve(e, 16);
        for (size_t k = 0; k + 1 < curve.size(); ++k) pl << photoToView(curve[k]);
    }
    return pl;
}

int Workspace::constraintAt(const QPointF &v) const
{
    int best = -1;
    double bestD = 6.0;
    for (size_t i = 0; i < m_s.constraints.size(); ++i) {
        const QPolygonF pl = constraintView(m_s.constraints[i]);
        for (int k = 0; k + 1 < pl.size(); ++k) {
            const double d = segDistance(v, pl[k], pl[k + 1]);
            if (d < bestD) {
                bestD = d;
                best = int(i);
            }
        }
    }
    return best;
}

int Workspace::polygonAt(const QPointF &v) const
{
    for (size_t i = 0; i < m_s.polygons.size(); ++i) {
        if (polygonView(m_s.polygons[i]).containsPoint(v, Qt::OddEvenFill)) return int(i);
    }
    return -1;
}

bool Workspace::endpointAt(const QPointF &v, int *index, bool *isB) const
{
    double bestD = 7.0;
    bool found = false;
    for (size_t i = 0; i < m_s.constraints.size(); ++i) {
        for (int e = 0; e < 2; ++e) {
            const QPointF p = photoToView(e ? m_s.constraints[i].b : m_s.constraints[i].a);
            const double d = std::hypot(p.x() - v.x(), p.y() - v.y());
            if (d < bestD) {
                bestD = d;
                *index = int(i);
                *isB = e == 1;
                found = true;
            }
        }
    }
    return found;
}

// ---------- painting

void Workspace::paintCanvas(QPainter &p)
{
    p.fillRect(m_canvas->rect(), QColor(40, 40, 40));
    p.setRenderHint(QPainter::SmoothPixmapTransform, m_zoom < 1.0);
    const QRectF target(m_pan, QSizeF(m_base.w * m_zoom, m_base.h * m_zoom));
    // checkerboard under transparent areas
    {
        QPixmap tile(16, 16);
        tile.fill(QColor(204, 204, 204));
        QPainter tp(&tile);
        tp.fillRect(0, 0, 8, 8, Qt::white);
        tp.fillRect(8, 8, 8, 8, Qt::white);
        tp.end();
        p.fillRect(target, QBrush(tile));
    }
    QPointF moveDelta;
    if (m_drag == MoveImage) moveDelta = m_lastView - m_pressView;
    p.drawImage(target.translated(moveDelta), m_preview->isChecked() ? m_shown : m_photo);
    p.setRenderHint(QPainter::Antialiasing);

    if (m_showMesh->isChecked()) {
        p.setPen(QPen(QColor(255, 255, 255, 90), 1));
        const bool prev = m_preview->isChecked();
        auto vtx = [&](int i, int j) { return toView((prev ? m_mesh.vertexOut(i, j) : m_mesh.vertexIn(i, j)) * m_ws); };
        for (int j = 0; j < m_mesh.ny(); ++j) {
            QPolygonF row;
            for (int i = 0; i < m_mesh.nx(); ++i) row << vtx(i, j);
            p.drawPolyline(row);
        }
        for (int i = 0; i < m_mesh.nx(); ++i) {
            QPolygonF col;
            for (int j = 0; j < m_mesh.ny(); ++j) col << vtx(i, j);
            p.drawPolyline(col);
        }
    }

    if (m_showConstraints->isChecked() && m_drag != MoveImage) {
        for (size_t i = 0; i < m_s.polygons.size(); ++i) {
            const QPolygonF pl = polygonView(m_s.polygons[i]);
            QColor fill = kPolygonColor;
            fill.setAlpha(40);
            p.setPen(QPen(kPolygonColor, 2));
            p.setBrush(fill);
            p.drawPolygon(pl);
        }
        p.setBrush(Qt::NoBrush);
        for (size_t i = 0; i < m_s.constraints.size(); ++i) {
            const IsWaConstraint &c = m_s.constraints[i];
            const QColor col = m_mesh.constraintFailed(int(i)) ? kFailedColor : kindColor(c.kind);
            p.setPen(QPen(QColor(0, 0, 0, 140), 4));
            const QPolygonF pl = constraintView(c);
            p.drawPolyline(pl);
            p.setPen(QPen(col, 2));
            p.drawPolyline(pl);
            p.setBrush(Qt::white);
            p.setPen(QPen(col, 1.5));
            p.drawEllipse(photoToView(c.a), 4, 4);
            p.drawEllipse(photoToView(c.b), 4, 4);
            p.setBrush(Qt::NoBrush);
        }
    }

    // in-progress shapes
    if (m_drag == NewLine) {
        const QColor col = kindColor((QGuiApplication::keyboardModifiers() & Qt::ShiftModifier) ? IsWaConstraint::Horizontal : IsWaConstraint::Unfixed);
        p.setPen(QPen(col, 2, Qt::DashLine));
        p.drawLine(photoToView(m_newA), m_lastView);
        p.setBrush(Qt::white);
        p.drawEllipse(photoToView(m_newA), 4, 4);
        p.setBrush(Qt::NoBrush);
    }
    if (!m_newPoly.empty()) {
        QPolygonF pl;
        for (const QPointF &q : m_newPoly) pl << photoToView(q);
        p.setPen(QPen(kPolygonColor, 2));
        p.drawPolyline(pl);
        if (m_hoverValid) {
            p.setPen(QPen(kPolygonColor, 1.5, Qt::DashLine));
            p.drawLine(pl.last(), photoToView(m_hover));
        }
        p.setBrush(Qt::white);
        for (const QPointF &q : pl) p.drawEllipse(q, 3.5, 3.5);
        p.setBrush(Qt::NoBrush);
    }
}

void Workspace::paintLoupe(QPainter &p, const QRect &r)
{
    p.fillRect(r, QColor(30, 30, 30));
    p.setPen(QColor(90, 90, 90));
    p.drawRect(r.adjusted(0, 0, -1, -1));
    if (!m_hoverValid) {
        p.setPen(QColor(130, 130, 130));
        p.drawText(r, Qt::AlignCenter, i18n("Detail"));
        return;
    }
    // 4x of the full-size pixels around the pointer, shown at preview scale
    const QPointF centre = toPreview(photoToView(m_hover));
    const double mag = 4.0 * m_ws;
    const QImage &src = m_preview->isChecked() ? m_shown : m_photo;
    p.save();
    p.setClipRect(r.adjusted(1, 1, -1, -1));
    p.translate(r.center());
    p.scale(mag / m_ws, mag / m_ws);
    p.translate(-centre);
    p.drawImage(QPointF(0, 0), src);
    p.restore();
    p.setPen(QPen(QColor(255, 255, 255, 180), 1));
    p.drawLine(r.center() - QPoint(6, 0), r.center() + QPoint(6, 0));
    p.drawLine(r.center() - QPoint(0, 6), r.center() + QPoint(0, 6));
}

// ---------- mouse

void Workspace::press(QMouseEvent *e)
{
    const QPointF v = posOf(e);
    m_pressView = m_lastView = v;
    const bool alt = e->modifiers() & Qt::AltModifier;
    const bool shift = e->modifiers() & Qt::ShiftModifier;

    if (e->button() == Qt::MiddleButton || m_spaceHand || (e->button() == Qt::LeftButton && m_tool == HandTool)) {
        m_drag = Pan;
        m_canvas->setCursor(Qt::ClosedHandCursor);
        return;
    }
    if (e->button() == Qt::RightButton) {
        const int c = constraintAt(v);
        if (c >= 0) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
            constraintMenu(c, e->globalPosition().toPoint());
#else
            constraintMenu(c, e->globalPos());
#endif
        }
        return;
    }
    if (e->button() != Qt::LeftButton) return;

    switch (m_tool) {
    case ZoomTool:
        setZoom(alt ? m_zoom / 1.5 : m_zoom * 1.5, v);
        return;
    case MoveTool:
        m_drag = MoveImage;
        m_moveStartOffset = m_s.offset;
        return;
    case ConstraintTool: {
        if (alt) {
            const int c = constraintAt(v);
            if (c >= 0) {
                pushUndo();
                m_s.constraints.erase(m_s.constraints.begin() + c);
                refresh();
            }
            return;
        }
        int idx;
        bool isB;
        if (endpointAt(v, &idx, &isB)) {
            pushUndo();
            m_drag = EndPoint;
            m_dragIndex = idx;
            m_dragB = isB;
            return;
        }
        QPointF photo;
        if (!viewToPhoto(v, &photo)) return;
        m_newA = photo;
        m_drag = NewLine;
        Q_UNUSED(shift);
        return;
    }
    case PolygonTool: {
        if (alt) {
            const int pidx = polygonAt(v);
            if (pidx >= 0) {
                pushUndo();
                m_s.polygons.erase(m_s.polygons.begin() + pidx);
                refresh();
            }
            return;
        }
        if (m_newPoly.size() >= 3) {
            const QPointF first = photoToView(m_newPoly.front());
            if (std::hypot(first.x() - v.x(), first.y() - v.y()) < 8.0) {
                pushUndo();
                IsWaPolygon poly;
                poly.pts = m_newPoly;
                m_s.polygons.push_back(poly);
                m_newPoly.clear();
                refresh();
                return;
            }
        }
        QPointF photo;
        if (viewToPhoto(v, &photo)) m_newPoly.push_back(photo);
        m_canvas->update();
        return;
    }
    default:
        return;
    }
}

void Workspace::move(QMouseEvent *e)
{
    const QPointF v = posOf(e);
    const QPointF delta = v - m_lastView;
    m_lastView = v;
    QPointF photo;
    m_hoverValid = viewToPhoto(v, &photo);
    if (m_hoverValid) m_hover = photo;

    switch (m_drag) {
    case Pan:
        m_pan += delta;
        break;
    case EndPoint:
        if (m_hoverValid) {
            IsWaConstraint &c = m_s.constraints[size_t(m_dragIndex)];
            (m_dragB ? c.b : c.a) = photo;
        }
        break;
    default:
        break;
    }
    m_canvas->update();
    m_loupe->update();
}

void Workspace::release(QMouseEvent *e)
{
    const QPointF v = posOf(e);
    m_lastView = v;
    const Drag d = m_drag;
    m_drag = None;
    switch (d) {
    case Pan:
        setTool(m_tool);
        break;
    case MoveImage: {
        const QPointF dv = v - m_pressView;
        if (dv.manhattanLength() > 0.5) {
            pushUndo();
            m_s.offset = m_moveStartOffset + dv / m_zoom / m_ws;
            refresh();
        }
        break;
    }
    case EndPoint:
        refresh();
        break;
    case NewLine: {
        QPointF photo;
        if ((v - m_pressView).manhattanLength() < 4.0 || !viewToPhoto(v, &photo)) break;
        pushUndo();
        IsWaConstraint c;
        c.a = m_newA;
        c.b = photo;
        if (e->modifiers() & Qt::ShiftModifier) {
            const QPointF dv = v - m_pressView;
            c.kind = std::abs(dv.x()) >= std::abs(dv.y()) ? IsWaConstraint::Horizontal : IsWaConstraint::Vertical;
        }
        m_s.constraints.push_back(c);
        refresh();
        break;
    }
    default:
        break;
    }
    m_canvas->update();
}

void Workspace::wheel(QWheelEvent *e)
{
    const double steps = e->angleDelta().y() / 120.0;
    if (steps == 0.0) return;
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    const QPointF at = e->position();
#else
    const QPointF at = e->posF();
#endif
    if (e->modifiers() & (Qt::ControlModifier | Qt::AltModifier)) {
        setZoom(m_zoom * std::pow(1.25, steps), at);
    } else {
        m_pan += QPointF(0, steps * 40.0);
        m_canvas->update();
    }
}

void Workspace::constraintMenu(int index, const QPoint &globalPos)
{
    QMenu m(this);
    const IsWaConstraint::Kind cur = m_s.constraints[size_t(index)].kind;
    const QList<QPair<QString, IsWaConstraint::Kind>> kinds = {
        {i18n("Unfixed"), IsWaConstraint::Unfixed},
        {i18n("Arbitrary"), IsWaConstraint::Arbitrary},
        {i18n("Horizontal"), IsWaConstraint::Horizontal},
        {i18n("Vertical"), IsWaConstraint::Vertical},
    };
    for (const auto &k : kinds) {
        QAction *a = m.addAction(k.first);
        a->setCheckable(true);
        a->setChecked(k.second == cur);
        a->setData(int(k.second));
    }
    m.addSeparator();
    QAction *del = m.addAction(i18n("Delete"));
    QAction *chosen = m.exec(globalPos);
    if (!chosen) return;
    pushUndo();
    if (chosen == del) {
        m_s.constraints.erase(m_s.constraints.begin() + index);
    } else {
        IsWaConstraint &c = m_s.constraints[size_t(index)];
        c.kind = IsWaConstraint::Kind(chosen->data().toInt());
        if (c.kind == IsWaConstraint::Arbitrary) {
            // keep the angle the line has now in the output
            const QPointF a = m_mesh.forward(c.a), b = m_mesh.forward(c.b);
            c.angle = qRadiansToDegrees(std::atan2(-(b.y() - a.y()), b.x() - a.x()));
        }
    }
    refresh();
}

void Workspace::showGearMenu()
{
    QMenu m(this);
    QAction *prefs = m.addAction(i18n("Preferences..."));
    prefs->setEnabled(false);
    m.addSeparator();
    QAction *load = m.addAction(i18n("Load Constraints..."));
    QAction *save = m.addAction(i18n("Save Constraints..."));
    QAction *saveDef = m.addAction(i18n("Save Constraints as Default"));
    QAction *chosen = m.exec(QCursor::pos());
    if (chosen == load) {
        const QString path = QFileDialog::getOpenFileName(this, i18n("Load Constraints"), QString(), i18n("Wide angle constraints (*.awc)"));
        QFile f(path);
        if (!path.isEmpty() && f.open(QIODevice::ReadOnly)) {
            IsWaSettings s;
            if (s.fromJson(QString::fromUtf8(f.readAll()))) {
                pushUndo();
                m_s = s;
                syncControls();
                refresh();
            }
        }
    } else if (chosen == save) {
        QString path = QFileDialog::getSaveFileName(this, i18n("Save Constraints"), QString(), i18n("Wide angle constraints (*.awc)"));
        if (!path.isEmpty()) {
            if (!path.endsWith(QStringLiteral(".awc"), Qt::CaseInsensitive)) path += QStringLiteral(".awc");
            QFile f(path);
            if (f.open(QIODevice::WriteOnly)) f.write(m_s.toJson().toUtf8());
        }
    } else if (chosen == saveDef) {
        QSettings cfg;
        cfg.setValue("imagestudio/adaptiveWideAngleDefault", m_s.toJson());
    }
}

// ---------- keys

void Workspace::keyPressEvent(QKeyEvent *e)
{
    const Qt::KeyboardModifiers mods = e->modifiers() & ~Qt::KeypadModifier;
    const int key = e->key();
    if (key == Qt::Key_Escape && !m_newPoly.empty()) {
        m_newPoly.clear();
        m_canvas->update();
        return;
    }
    if (key == Qt::Key_Return || key == Qt::Key_Enter) {
        accept();
        return;
    }
    if (mods == Qt::ControlModifier && key == Qt::Key_Z) { undo(); return; }
    if (mods == (Qt::ControlModifier | Qt::ShiftModifier) && key == Qt::Key_Z) { redo(); return; }
    if (mods == (Qt::ControlModifier | Qt::AltModifier) && key == Qt::Key_Z) { undo(); return; }
    if (mods == Qt::ControlModifier && (key == Qt::Key_Plus || key == Qt::Key_Equal)) {
        setZoom(m_zoom * 1.5, QPointF(m_canvas->width() / 2.0, m_canvas->height() / 2.0));
        return;
    }
    if (mods == Qt::ControlModifier && key == Qt::Key_Minus) {
        setZoom(m_zoom / 1.5, QPointF(m_canvas->width() / 2.0, m_canvas->height() / 2.0));
        return;
    }
    if (mods == Qt::ControlModifier && key == Qt::Key_0) { fit(); return; }
    if (mods == Qt::NoModifier && key == Qt::Key_P) { m_preview->toggle(); return; }
    if (key == Qt::Key_Space && !e->isAutoRepeat()) {
        m_spaceHand = true;
        m_canvas->setCursor(Qt::OpenHandCursor);
        return;
    }
    if ((key == Qt::Key_Backspace || key == Qt::Key_Delete) && !m_newPoly.empty()) {
        m_newPoly.pop_back();
        m_canvas->update();
        return;
    }
    if (mods == Qt::NoModifier && !qobject_cast<QAbstractSpinBox *>(focusWidget())) {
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
    if (!e->isAutoRepeat() && e->key() == Qt::Key_Space) {
        m_spaceHand = false;
        setTool(m_tool);
        return;
    }
    QDialog::keyReleaseEvent(e);
}

} // namespace

// ------------------------------------------------------------------ filter
#ifndef IS_PP_HARNESS

IsAdaptiveWideAngleFilter::IsAdaptiveWideAngleFilter()
    : IsPlaneFilter(id(), FiltersCategoryOtherId, i18n("&Adaptive Wide Angle..."))
{
    // one mesh over the whole layer
    setSupportsThreading(false);
    setSupportsAdjustmentLayers(false);
    setShowConfigurationWidget(false);
}

KoID IsAdaptiveWideAngleFilter::id()
{
    return KoID("is_adaptive_wide_angle", i18n("Adaptive Wide Angle"));
}

KisFilterConfigurationSP IsAdaptiveWideAngleFilter::defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const
{
    KisFilterConfigurationSP config = factoryConfiguration(resourcesInterface);
    config->setProperty("awa", QString());
    return config;
}

KisFilterConfigurationSP IsAdaptiveWideAngleFilter::execWorkspace(WorkspaceContext &context) const
{
    Workspace w(context);
    if (w.exec() != QDialog::Accepted) return KisFilterConfigurationSP();

    const QString json = w.settings().toJson();
    // the constraints stay with the document, like the PS filter's
    context.documentData = json;
    context.documentDataChanged = true;

    KisFilterConfigurationSP config = defaultConfiguration(KisGlobalResourcesInterface::instance());
    config->setProperty("awa", json);
    return config;
}

QRect IsAdaptiveWideAngleFilter::inputRect(const QRect &applyRect, const QRect &canvas, const KisFilterConfigurationSP, int) const
{
    return canvas.isEmpty() ? applyRect : (canvas | applyRect);
}

void IsAdaptiveWideAngleFilter::run(const Planes &in, Planes &out, int, const KisFilterConfigurationSP config) const
{
    const QRect canvas = context().canvas.isEmpty() ? QRect(in.ox, in.oy, in.w, in.h) : context().canvas;
    IsWaSettings s;
    const QString json = config ? config->getString("awa") : QString();
    if (json.isEmpty() || !s.fromJson(json)) {
        for (int ch = 0; ch < 4; ++ch) {
            for (int y = 0; y < out.h; ++y) {
                const int sy = out.oy + y - in.oy;
                if (sy < 0 || sy >= in.h) continue;
                for (int x = 0; x < out.w; ++x) {
                    const int sx = out.ox + x - in.ox;
                    if (sx >= 0 && sx < in.w) out.at(ch, x, y) = in.at(ch, sx, sy);
                }
            }
        }
        return;
    }
    IsWaMesh mesh;
    mesh.solve(s, canvas.size());
    // the mesh works in canvas pixels from the canvas origin
    Planes src = in;
    src.ox = in.ox - canvas.x();
    src.oy = in.oy - canvas.y();
    const int ox = out.ox, oy = out.oy;
    out.ox -= canvas.x();
    out.oy -= canvas.y();
    mesh.render(src, 1.0, out, 1.0);
    out.ox = ox;
    out.oy = oy;
}

#else
// preview harness (tools/pp-harness): open the window without Krita
QString isAwaHarnessRun(const KisFilter::WorkspaceContext &ctx, const std::function<void(QDialog *)> &script)
{
    Workspace w(ctx);
    script(&w);
    return w.settings().toJson();
}
void isAwaHarnessSetTool(QDialog *d, int tool) { static_cast<Workspace *>(d)->setToolPublic(tool); }
#endif
