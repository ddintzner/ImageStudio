/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "IsLiquifyDialog.h"

#include "IsLiquifyEngine.h"

#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QElapsedTimer>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QLocale>
#include <QRegularExpression>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QShortcut>
#include <QSlider>
#include <QSpinBox>
#include <QTabletEvent>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <KConfigGroup>
#include <KSharedConfig>
#include <klocalizedstring.h>

#include <filter/kis_filter_configuration.h>
#include <widgets/IsPsValueField.h>

#include <algorithm>
#include <cmath>
#include <deque>

namespace {

enum ToolId {
    T_PushWarp, T_Reconstruct, T_Smooth, T_Twirl, T_Pucker, T_Bloat, T_PushLeft,
    T_Freeze, T_Thaw, T_Face, T_Hand, T_Zoom, T_Count
};

IsLiquifyTool engineTool(int t)
{
    switch (t) {
    case T_Reconstruct: return IsLiquifyTool::Reconstruct;
    case T_Smooth: return IsLiquifyTool::Smooth;
    case T_Twirl: return IsLiquifyTool::TwirlCW;
    case T_Pucker: return IsLiquifyTool::Pucker;
    case T_Bloat: return IsLiquifyTool::Bloat;
    case T_PushLeft: return IsLiquifyTool::PushLeft;
    case T_Freeze: return IsLiquifyTool::Freeze;
    case T_Thaw: return IsLiquifyTool::Thaw;
    default: return IsLiquifyTool::PushWarp;
    }
}

//! tools that keep working while the brush is held still (they use Rate)
bool worksInPlace(int t)
{
    return t == T_Reconstruct || t == T_Smooth || t == T_Twirl || t == T_Pucker || t == T_Bloat;
}

bool isBrushTool(int t) { return t <= T_Thaw; }

// tool icons: ImageStudio's own line art (same as the approved mockup)
const char *toolSvg(int t)
{
    switch (t) {
    case T_PushWarp: return R"(<path d="M3 15c3-1 5-4 6-7l1.5-4"/><path d="M8 5l2.5-1.5L13 6"/><circle cx="14.5" cy="14.5" r="3"/>)";
    case T_Reconstruct: return R"(<path d="M4 10a6 6 0 1 0 2-4.5"/><path d="M3 3v4h4"/>)";
    case T_Smooth: return R"(<path d="M2 12c2-4 4-4 6 0s4 4 6 0"/><path d="M2 16h16"/>)";
    case T_Twirl: return R"(<path d="M10 10a2 2 0 1 1 2 2 4 4 0 1 1-6-3 6 6 0 1 1 7 8"/>)";
    case T_Pucker: return R"(<circle cx="10" cy="10" r="7"/><path d="M10 3.5v3M10 13.5v3M3.5 10h3M13.5 10h3"/><path d="M8.5 5.5L10 7l1.5-1.5M8.5 14.5L10 13l1.5 1.5M5.5 8.5L7 10l-1.5 1.5M14.5 8.5L13 10l1.5 1.5"/>)";
    case T_Bloat: return R"(<circle cx="10" cy="10" r="3"/><path d="M10 1.5v4M10 14.5v4M1.5 10h4M14.5 10h4"/><path d="M8.5 3L10 1.5 11.5 3M8.5 17L10 18.5 11.5 17M3 8.5L1.5 10 3 11.5M17 8.5l1.5 1.5-1.5 1.5"/>)";
    case T_PushLeft: return R"(<path d="M14 17V4"/><path d="M11 7l3-3 3 3"/><path d="M11 11H4M7 8l-3 3 3 3"/>)";
    case T_Freeze: return R"(<path d="M4 16l7-7 3 3-7 7H4z" fill="#d84a4a"/><path d="M11 9l4-6 3 3-4 6"/>)";
    case T_Thaw: return R"(<path d="M4 16l7-7 3 3-7 7H4z"/><path d="M11 9l4-6 3 3-4 6"/>)";
    case T_Face: return R"(<circle cx="10" cy="10" r="7.5"/><circle cx="7.5" cy="8.5" r=".8"/><circle cx="12.5" cy="8.5" r=".8"/><path d="M7 12.5c2 2 4 2 6 0"/>)";
    case T_Hand: return R"(<path d="M6 11V5.5a1.2 1.2 0 0 1 2.4 0V10M8.4 9V4a1.2 1.2 0 0 1 2.4 0v5M10.8 9V4.8a1.2 1.2 0 0 1 2.4 0V10M13.2 10V7a1.2 1.2 0 0 1 2.4 0v5c0 3.5-2 6-5.5 6C7 18 5.5 16 4 13l-1-2a1.2 1.2 0 0 1 2-1.2L6 11"/>)";
    case T_Zoom: return R"(<circle cx="8.5" cy="8.5" r="5.5"/><path d="M12.5 12.5L18 18M6 8.5h5M8.5 6v5"/>)";
    }
    return "";
}

QIcon svgIcon(const QString &body, int px = 40)
{
    const QString svg = QStringLiteral(
        "<svg xmlns='http://www.w3.org/2000/svg' width='%1' height='%1' viewBox='0 0 20 20' fill='none' "
        "stroke='#d8d8d8' stroke-width='1.5' stroke-linecap='round' stroke-linejoin='round'>%2</svg>").arg(px).arg(body);
    QPixmap pm;
    pm.loadFromData(svg.toUtf8(), "SVG");
    QIcon icon(pm);
    // greyed-out look for tools that are not available yet (Face)
    QPixmap dim(pm.size());
    dim.fill(Qt::transparent);
    QPainter p(&dim);
    p.setOpacity(0.35);
    p.drawPixmap(0, 0, pm);
    p.end();
    icon.addPixmap(dim, QIcon::Disabled);
    return icon;
}

QIcon maskOpIcon(int op)
{
    const char *bodies[] = {
        R"(<rect x="4" y="4" width="12" height="12" fill="#bbb" stroke="none"/>)",
        R"(<rect x="2" y="6" width="9" height="9" fill="#bbb" stroke="none"/><rect x="8" y="3" width="9" height="9" fill="#bbb" stroke="none"/>)",
        R"(<rect x="2" y="6" width="9" height="9" fill="#bbb" stroke="none"/><rect x="8" y="3" width="9" height="9" stroke-width="1.2"/>)",
        R"(<rect x="2" y="6" width="9" height="9" stroke-width="1.2"/><rect x="8" y="3" width="9" height="9" stroke-width="1.2"/><rect x="8" y="6" width="3" height="6" fill="#bbb" stroke="none"/>)",
        R"(<rect x="2" y="2" width="16" height="16" fill="#bbb" stroke="none"/><rect x="6" y="6" width="8" height="8" fill="#4b4b4b" stroke="none"/>)",
    };
    return svgIcon(QString::fromLatin1(bodies[qBound(0, op, 4)]), 32);
}

QList<QPair<QString, QColor>> overlayColors()
{
    return {{i18n("Red"), QColor(230, 40, 40)}, {i18n("Orange"), QColor(240, 140, 20)},
            {i18n("Yellow"), QColor(240, 220, 30)}, {i18n("Green"), QColor(40, 190, 60)},
            {i18n("Cyan"), QColor(30, 200, 220)}, {i18n("Blue"), QColor(40, 90, 230)},
            {i18n("Magenta"), QColor(220, 40, 200)}, {i18n("Gray"), QColor(150, 150, 150)},
            {i18n("Black"), QColor(0, 0, 0)}, {i18n("White"), QColor(255, 255, 255)}};
}

// one undo step: the nodes a stroke touched, before and after
struct UndoStep {
    QRect nodes;
    std::vector<float> dx0, dy0, dx1, dy1;
    std::vector<quint8> fr0, fr1;
};

} // namespace

// ====================================================================== canvas

class IsLiquifyCanvas : public QWidget
{
public:
    struct View {
        bool preview = true;
        bool showImage = true;
        bool showGuides = true;
        bool showMesh = false;
        int meshSize = 1;          // 0 small, 1 medium, 2 large
        QColor meshColor = QColor(150, 150, 150);
        bool showMask = true;
        QColor maskColor = QColor(230, 40, 40);
        bool showBackdrop = false;
        int backdropMode = 0;      // 0 in front, 1 behind, 2 blend
        double backdropOpacity = 50;
    };

    IsLiquifyCanvas(const IsLiquifyInput &ctx, QWidget *parent)
        : QWidget(parent)
        , m_ctx(ctx)
    {
        setFocusPolicy(Qt::StrongFocus);
        setMouseTracking(true);
        setAttribute(Qt::WA_OpaquePaintEvent);
        setAttribute(Qt::WA_TabletTracking);
        setMinimumSize(320, 240);

        const QSize size = ctx.layer.size();
        m_layer.build(ctx.layer);
        engine.field.init(size.width(), size.height(), isLiquifyStepFor(size.width(), size.height()));
        m_identity.init(size.width(), size.height(), std::max(size.width(), size.height()));
        // with a selection, Liquify changes only the selected area (the rest starts frozen)
        if (!ctx.selection.isNull()) {
            applySourceToFreeze(selectionNodes(), 0);
        }
        m_before = engine.field;
        rebuildMaskOverlay(QRect(0, 0, engine.field.gw, engine.field.gh));

        m_hold.setInterval(16);
        connect(&m_hold, &QTimer::timeout, this, [this]() { holdTick(); });
    }

    IsLiquifyEngine engine;
    IsLiquifyBrush brush;
    int tool = T_PushWarp;
    bool stylusPressure = false;
    View view;
    std::function<void()> zoomChanged;
    std::function<void(double)> sizeChanged;   // [ and ] keys

    QSize imageSize() const { return m_ctx.layer.size(); }
    double zoom() const { return 1.0 / m_scale; }   // screen px per image px (device px)
    double zoomPercent() const { return 100.0 * devicePixelRatioF() / m_scale; }

    void fitOnScreen()
    {
        const QSizeF dev = QSizeF(size()) * devicePixelRatioF();
        const QSize img = imageSize();
        if (img.isEmpty() || dev.isEmpty()) return;
        const double s = std::max(img.width() / (dev.width() - 40.0 * devicePixelRatioF()),
                                  img.height() / (dev.height() - 40.0 * devicePixelRatioF()));
        setScale(std::max(s, 1.0 / 32.0) , QPointF(), true);
    }

    void setZoomPercent(double pct, const QPointF &anchorWidget = QPointF(-1, -1))
    {
        pct = qBound(1.0, pct, 3200.0);
        setScale(100.0 * devicePixelRatioF() / pct, anchorWidget, false);
    }

    void zoomStep(bool in, const QPointF &anchor = QPointF(-1, -1))
    {
        static const double steps[] = {1, 2, 3, 4, 5, 6.25, 8.33, 12.5, 16.67, 25, 33.33, 50, 66.67, 100, 200, 300, 400, 500, 600, 700, 800, 1200, 1600, 3200};
        const double cur = zoomPercent();
        double next = cur;
        if (in) {
            for (double s : steps) if (s > cur * 1.001) { next = s; break; }
        } else {
            for (int i = int(sizeof(steps) / sizeof(steps[0])) - 1; i >= 0; --i) if (steps[i] < cur * 0.999) { next = steps[i]; break; }
        }
        setZoomPercent(next, anchor);
    }

    void fullRedraw()
    {
        m_bufferValid = false;
        update();
    }

    void fieldChanged(const QRect &imageRect)
    {
        m_meshDirty = true;
        renderImageRect(imageRect);
    }

    // ---- undo (Ctrl+Z / Shift+Ctrl+Z / Ctrl+Alt+Z, like PS 2019)
    void commitStep(const QRect &nodes)
    {
        const QRect r = nodes & QRect(0, 0, engine.field.gw, engine.field.gh);
        if (r.isEmpty()) return;
        UndoStep s;
        s.nodes = r;
        const IsLiquifyField &f = engine.field;
        for (int y = r.top(); y <= r.bottom(); ++y) {
            const size_t a = f.at(r.left(), y), b = a + size_t(r.width());
            s.dx0.insert(s.dx0.end(), m_before.dx.begin() + a, m_before.dx.begin() + b);
            s.dy0.insert(s.dy0.end(), m_before.dy.begin() + a, m_before.dy.begin() + b);
            s.fr0.insert(s.fr0.end(), m_before.freeze.begin() + a, m_before.freeze.begin() + b);
            s.dx1.insert(s.dx1.end(), f.dx.begin() + a, f.dx.begin() + b);
            s.dy1.insert(s.dy1.end(), f.dy.begin() + a, f.dy.begin() + b);
            s.fr1.insert(s.fr1.end(), f.freeze.begin() + a, f.freeze.begin() + b);
            std::copy(f.dx.begin() + a, f.dx.begin() + b, m_before.dx.begin() + a);
            std::copy(f.dy.begin() + a, f.dy.begin() + b, m_before.dy.begin() + a);
            std::copy(f.freeze.begin() + a, f.freeze.begin() + b, m_before.freeze.begin() + a);
        }
        m_undo.push_back(std::move(s));
        m_redo.clear();
        // keep undo memory bounded (~512 MB of steps)
        size_t bytes = 0;
        for (const UndoStep &u : m_undo) bytes += u.dx0.size() * 18;
        while (m_undo.size() > 1 && bytes > (size_t(512) << 20)) {
            bytes -= m_undo.front().dx0.size() * 18;
            m_undo.pop_front();
        }
    }
    void commitAll() { commitStep(QRect(0, 0, engine.field.gw, engine.field.gh)); }

    void undo() { stepHistory(true); }
    void redo() { stepHistory(false); }

    // ---- mask options (op: 0 replace, 1 add, 2 subtract, 3 intersect, 4 invert; source: 0 selection, 1 transparency)
    std::vector<quint8> selectionNodes() const { return sourceNodes(0); }
    std::vector<quint8> sourceNodes(int source) const
    {
        const IsLiquifyField &f = engine.field;
        std::vector<quint8> v(size_t(f.gw) * f.gh, 0);
        const QImage &img = source == 0 ? m_ctx.selection : m_ctx.layer;
        if (img.isNull()) return v;
        for (int y = 0; y < f.gh; ++y) {
            const int iy = std::min(img.height() - 1, y * f.step);
            const uchar *line = img.constScanLine(iy);
            for (int x = 0; x < f.gw; ++x) {
                const int ix = std::min(img.width() - 1, x * f.step);
                quint8 val = 0;
                if (source == 0) val = line[ix];
                else val = quint8(qAlpha(reinterpret_cast<const QRgb *>(line)[ix]));
                v[f.at(x, y)] = val;
            }
        }
        return v;
    }
    bool hasSource(int source) const
    {
        if (source == 0) return !m_ctx.selection.isNull();
        return m_ctx.layer.format() != QImage::Format_RGB32 && m_ctx.layer.hasAlphaChannel();
    }
    void applySourceToFreeze(const std::vector<quint8> &sel, int op)
    {
        std::vector<quint8> &fr = engine.field.freeze;
        for (size_t i = 0; i < fr.size(); ++i) {
            // the area outside the selection is what gets frozen
            const int s = 255 - sel[i];
            switch (op) {
            case 0: fr[i] = quint8(s); break;
            case 1: fr[i] = quint8(std::max<int>(fr[i], s)); break;
            case 2: fr[i] = quint8(fr[i] * (255 - s) / 255); break;
            case 3: fr[i] = quint8(std::min<int>(fr[i], s)); break;
            case 4: fr[i] = quint8(255 - s); break;
            }
        }
    }
    void maskOp(int op, int source)
    {
        std::vector<quint8> sel = sourceNodes(source);
        // PS: the selected / opaque area becomes the frozen area
        for (quint8 &v : sel) v = quint8(255 - v);
        applySourceToFreeze(sel, op);
        maskChanged();
    }
    void maskNone() { std::fill(engine.field.freeze.begin(), engine.field.freeze.end(), 0); maskChanged(); }
    void maskAll() { std::fill(engine.field.freeze.begin(), engine.field.freeze.end(), 255); maskChanged(); }
    void maskInvert() { for (quint8 &v : engine.field.freeze) v = quint8(255 - v); maskChanged(); }
    void maskChanged()
    {
        rebuildMaskOverlay(QRect(0, 0, engine.field.gw, engine.field.gh));
        commitAll();
        update();
    }

protected:
    void resizeEvent(QResizeEvent *) override
    {
        if (!m_fitted) {
            m_fitted = true;
            fitOnScreen();
            return;
        }
        clampOrigin();
        m_bufferValid = false;
    }

    void paintEvent(QPaintEvent *e) override
    {
        const qreal dpr = devicePixelRatioF();
        if (!m_bufferValid) renderAll();
        QPainter p(this);
        p.fillRect(e->rect(), QColor(40, 40, 40));

        const QRectF imgW = imageRectWidget();
        // checkerboard behind the layer
        p.save();
        p.setClipRect(imgW);
        const int cs = 8;
        for (int y = int(imgW.top()) / cs; y * cs < imgW.bottom(); ++y) {
            for (int x = int(imgW.left()) / cs; x * cs < imgW.right(); ++x) {
                p.fillRect(QRect(x * cs, y * cs, cs, cs), ((x + y) & 1) ? QColor(204, 204, 204) : QColor(255, 255, 255));
            }
        }
        p.restore();

        auto drawBackdrop = [&](qreal opacity) {
            if (m_backdropBuffer.isNull()) return;
            p.setOpacity(opacity);
            p.drawImage(QRectF(QPointF(0, 0), QSizeF(m_backdropBuffer.size()) / dpr), m_backdropBuffer);
            p.setOpacity(1.0);
        };
        const bool backdrop = view.showBackdrop && !m_ctx.backdrop.isNull();
        if (backdrop && view.backdropMode == 1) drawBackdrop(view.backdropOpacity / 100.0);
        if (view.showImage) p.drawImage(QRectF(QPointF(0, 0), QSizeF(m_buffer.size()) / dpr), m_buffer);
        if (backdrop && view.backdropMode != 1) drawBackdrop(view.backdropOpacity / 100.0 * (view.backdropMode == 2 ? 0.5 : 1.0));

        if (view.showMask && !m_maskOverlay.isNull()) {
            const IsLiquifyField &f = engine.field;
            const QRectF nodesImg(-0.5 * f.step, -0.5 * f.step, f.gw * f.step, f.gh * f.step);
            p.save();
            p.setClipRect(imgW);
            p.setRenderHint(QPainter::SmoothPixmapTransform, true);
            p.drawImage(imageToWidget(nodesImg), m_maskOverlay);
            p.restore();
        }
        if (view.showMesh) drawMesh(p);
        if (view.showGuides) {
            p.setPen(QPen(QColor(0, 255, 255), 1));
            for (qreal g : m_ctx.horizontalGuides) {
                const qreal y = imageToWidget(QPointF(0, g)).y();
                p.drawLine(QPointF(imgW.left(), y), QPointF(imgW.right(), y));
            }
            for (qreal g : m_ctx.verticalGuides) {
                const qreal x = imageToWidget(QPointF(g, 0)).x();
                p.drawLine(QPointF(x, imgW.top()), QPointF(x, imgW.bottom()));
            }
        }
        p.setPen(QPen(QColor(17, 17, 17), 1));
        p.setBrush(Qt::NoBrush);
        p.drawRect(imgW.adjusted(-0.5, -0.5, 0.5, 0.5));

        // brush outline
        if (isBrushTool(tool) && m_cursorInside && !m_panning && !spaceHeld()) {
            const qreal r = brush.size / 2.0 / m_scale / dpr;
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setPen(QPen(QColor(0, 0, 0, 160), 3));
            p.drawEllipse(m_cursor, r, r);
            p.setPen(QPen(QColor(255, 255, 255), 1));
            p.drawEllipse(m_cursor, r, r);
        }
    }

    void tabletEvent(QTabletEvent *e) override
    {
        m_tabletPressure = e->pressure();
        m_tablet = true;
        e->ignore();   // Qt turns it into mouse events
    }

    void enterEvent(QEnterEvent *) override
    {
        m_cursorInside = true;
        QWidget *f = QApplication::focusWidget();
        if (!f || !(qobject_cast<QLineEdit *>(f) || f->inherits("QAbstractSpinBox"))) setFocus();
        updateCursor();
    }
    void leaveEvent(QEvent *) override
    {
        m_cursorInside = false;
        update();
    }

    void keyPressEvent(QKeyEvent *e) override
    {
        if (e->key() == Qt::Key_Space) {
            if (!e->isAutoRepeat()) {
                m_space = true;
                updateCursor();
                update();
            }
            return;
        }
        if (e->key() == Qt::Key_Alt) updateCursor();
        QWidget::keyPressEvent(e);
    }
    void keyReleaseEvent(QKeyEvent *e) override
    {
        if (e->key() == Qt::Key_Space && !e->isAutoRepeat()) {
            m_space = false;
            updateCursor();
            update();
            return;
        }
        if (e->key() == Qt::Key_Alt) updateCursor();
        QWidget::keyReleaseEvent(e);
    }

    void mousePressEvent(QMouseEvent *e) override
    {
        if (e->button() == Qt::MiddleButton || (e->button() == Qt::LeftButton && (tool == T_Hand || (spaceHeld() && !(e->modifiers() & Qt::ControlModifier))))) {
            m_panning = true;
            m_panStart = e->position();
            m_panOrigin = m_origin;
            updateCursor();
            return;
        }
        if (e->button() != Qt::LeftButton) return;
        const bool zoomOut = e->modifiers() & Qt::AltModifier;
        if (tool == T_Zoom || (spaceHeld() && (e->modifiers() & Qt::ControlModifier))) {
            zoomStep(!zoomOut, e->position());
            return;
        }
        if (!isBrushTool(tool)) return;
        m_stroking = true;
        m_strokeNodes = QRect();
        m_last = widgetToImage(e->position());
        m_cursor = e->position();
        m_clock.start();
        m_lastTick = 0;
        brush.reverse = zoomOut;
        if (tool == T_Freeze || tool == T_Thaw) dabAt(m_last, QPointF(), 0.0);
        if (worksInPlace(tool)) {
            dabAt(m_last, QPointF(), 0.016);
            m_hold.start();
        }
    }

    void mouseMoveEvent(QMouseEvent *e) override
    {
        const QPointF old = m_cursor;
        m_cursor = e->position();
        m_cursorInside = true;
        if (m_panning) {
            m_origin = m_panOrigin - (e->position() - m_panStart) * devicePixelRatioF() * m_scale;
            clampOrigin();
            fullRedraw();
            return;
        }
        if (m_stroking) {
            brush.reverse = e->modifiers() & Qt::AltModifier;
            const QPointF p = widgetToImage(e->position());
            const QPointF d = p - m_last;
            const double len = std::hypot(d.x(), d.y());
            if (len > 0) {
                // spacing about a tenth of the brush, so fast drags stay smooth
                const double spacing = std::max(1.0, brush.size * 0.08);
                const int n = std::max(1, int(std::ceil(len / spacing)));
                const QPointF stepV = d / n;
                QPointF c = m_last;
                for (int i = 0; i < n; ++i) {
                    c += stepV;
                    dabAt(c, stepV, 0.0);
                }
                m_last = p;
            }
            return;
        }
        // just the brush outline
        const qreal r = brush.size / 2.0 / m_scale / devicePixelRatioF() + 3;
        update(QRectF(old.x() - r, old.y() - r, 2 * r, 2 * r).toAlignedRect());
        update(QRectF(m_cursor.x() - r, m_cursor.y() - r, 2 * r, 2 * r).toAlignedRect());
    }

    void mouseReleaseEvent(QMouseEvent *e) override
    {
        if (m_panning && (e->button() == Qt::LeftButton || e->button() == Qt::MiddleButton)) {
            m_panning = false;
            updateCursor();
            return;
        }
        if (m_stroking && e->button() == Qt::LeftButton) {
            m_stroking = false;
            m_hold.stop();
            m_tablet = false;
            commitStep(m_strokeNodes.adjusted(-1, -1, 1, 1));
        }
    }

    void wheelEvent(QWheelEvent *e) override
    {
        const QPoint d = e->angleDelta();
        if (e->modifiers() & (Qt::AltModifier | Qt::ControlModifier)) {
            const int v = d.y() != 0 ? d.y() : d.x();
            if (v != 0) zoomStep(v > 0, e->position());
            return;
        }
        QPointF move(-d.x(), -d.y());
        if (e->modifiers() & Qt::ShiftModifier) move = QPointF(-d.y(), -d.x());
        m_origin += move / 120.0 * 60.0 * devicePixelRatioF() * m_scale;
        clampOrigin();
        fullRedraw();
    }

private:
    bool spaceHeld() const { return m_space; }

    void updateCursor()
    {
        if (m_panning) setCursor(Qt::ClosedHandCursor);
        else if (tool == T_Hand || spaceHeld()) setCursor((QGuiApplication::queryKeyboardModifiers() & Qt::ControlModifier) && spaceHeld() ? Qt::CrossCursor : Qt::OpenHandCursor);
        else if (tool == T_Zoom) setCursor(Qt::CrossCursor);
        else setCursor(Qt::BlankCursor);
    }

    void holdTick()
    {
        if (!m_stroking) return;
        const qint64 now = m_clock.elapsed();
        const double dt = (now - m_lastTick) / 1000.0;
        m_lastTick = now;
        brush.reverse = QGuiApplication::queryKeyboardModifiers() & Qt::AltModifier;
        dabAt(m_last, QPointF(), dt);
    }

    void dabAt(const QPointF &c, const QPointF &motion, double dt)
    {
        brush.stylus = (stylusPressure && m_tablet) ? m_tabletPressure : 1.0;
        const QRect r = engine.dab(engineTool(tool), brush, c, motion, dt);
        if (r.isEmpty()) return;
        const int st = engine.field.step;
        const QRect nodes(QPoint(int(std::floor(double(r.left()) / st)), int(std::floor(double(r.top()) / st))),
                          QPoint(int(std::ceil(double(r.right()) / st)), int(std::ceil(double(r.bottom()) / st))));
        m_strokeNodes |= nodes;
        if (tool == T_Freeze || tool == T_Thaw) {
            rebuildMaskOverlay(nodes);
            update(imageToWidget(QRectF(r)).toAlignedRect().adjusted(-2, -2, 2, 2));
            return;
        }
        fieldChanged(r);
    }

    // ---- coordinates: origin = image position of the buffer's top-left device pixel
    QPointF widgetToImage(const QPointF &w) const { return m_origin + w * devicePixelRatioF() * m_scale; }
    QPointF imageToWidget(const QPointF &i) const { return (i - m_origin) / m_scale / devicePixelRatioF(); }
    QRectF imageToWidget(const QRectF &r) const { return QRectF(imageToWidget(r.topLeft()), imageToWidget(r.bottomRight())); }
    QRectF imageRectWidget() const { return imageToWidget(QRectF(QPointF(0, 0), QSizeF(imageSize()))); }

    void setScale(double s, const QPointF &anchorWidget, bool center)
    {
        const qreal dpr = devicePixelRatioF();
        s = qBound(1.0 / 32.0, s, 100.0);
        if (center) {
            m_scale = s;
            const QSizeF dev = QSizeF(size()) * dpr;
            m_origin = QPointF(imageSize().width() / 2.0 - dev.width() / 2.0 * s, imageSize().height() / 2.0 - dev.height() / 2.0 * s);
        } else {
            const QPointF a = anchorWidget.x() < 0 ? QPointF(width() / 2.0, height() / 2.0) : anchorWidget;
            const QPointF img = widgetToImage(a);
            m_scale = s;
            m_origin = img - a * dpr * s;
        }
        clampOrigin();
        fullRedraw();
        if (zoomChanged) zoomChanged();
    }

    void clampOrigin()
    {
        // keep the image on screen; centre it when it is smaller than the view
        const QSizeF dev = QSizeF(size()) * devicePixelRatioF() * m_scale;
        const QSize img = imageSize();
        auto clampAxis = [](double o, double viewLen, double imgLen) {
            if (imgLen <= viewLen) return (imgLen - viewLen) / 2.0;
            const double margin = viewLen * 0.25;
            return qBound(-margin, o, imgLen - viewLen + margin);
        };
        m_origin.setX(clampAxis(m_origin.x(), dev.width(), img.width()));
        m_origin.setY(clampAxis(m_origin.y(), dev.height(), img.height()));
    }

    const IsLiquifyField &shownField() const { return view.preview ? engine.field : m_identity; }

    void renderAll()
    {
        const qreal dpr = devicePixelRatioF();
        const QSize dev = (QSizeF(size()) * dpr).toSize();
        if (m_buffer.size() != dev) {
            m_buffer = QImage(dev, QImage::Format_ARGB32_Premultiplied);
            m_buffer.setDevicePixelRatio(1.0);
        }
        isLiquifyRender(shownField(), m_layer, m_buffer, m_origin, m_scale, m_buffer.rect(), m_brushPin());
        if (view.showBackdrop && !m_ctx.backdrop.isNull()) {
            if (m_backdrop.isEmpty()) m_backdrop.build(m_ctx.backdrop);
            if (m_backdropBuffer.size() != dev) m_backdropBuffer = QImage(dev, QImage::Format_ARGB32_Premultiplied);
            isLiquifyRender(m_identity, m_backdrop, m_backdropBuffer, m_origin, m_scale, m_backdropBuffer.rect(), true);
        } else {
            m_backdropBuffer = QImage();
        }
        m_bufferValid = true;
    }

    bool m_brushPin() const { return brush.pinEdges; }

    void renderImageRect(const QRect &imageRect)
    {
        if (!m_bufferValid) {
            update();
            return;
        }
        const qreal dpr = devicePixelRatioF();
        const QRectF devF((QPointF(imageRect.topLeft()) - m_origin) / m_scale,
                          (QPointF(imageRect.bottomRight() + QPoint(1, 1)) - m_origin) / m_scale);
        const QRect dev = devF.toAlignedRect().adjusted(-1, -1, 1, 1) & m_buffer.rect();
        if (dev.isEmpty()) return;
        isLiquifyRender(shownField(), m_layer, m_buffer, m_origin, m_scale, dev, m_brushPin());
        update(QRectF(QPointF(dev.topLeft()) / dpr, QSizeF(dev.size()) / dpr).toAlignedRect().adjusted(-1, -1, 1, 1));
        if (view.showMesh) update();
    }

    void rebuildMaskOverlay(const QRect &nodes)
    {
        const IsLiquifyField &f = engine.field;
        if (m_maskOverlay.size() != QSize(f.gw, f.gh)) {
            m_maskOverlay = QImage(f.gw, f.gh, QImage::Format_ARGB32_Premultiplied);
            m_maskOverlay.fill(0);
        }
        const QRect r = nodes & m_maskOverlay.rect();
        const QColor c = view.maskColor;
        for (int y = r.top(); y <= r.bottom(); ++y) {
            QRgb *line = reinterpret_cast<QRgb *>(m_maskOverlay.scanLine(y));
            for (int x = r.left(); x <= r.right(); ++x) {
                const int a = f.freeze[f.at(x, y)] * 128 / 255;   // 50% like PS
                line[x] = qRgba(c.red() * a / 255, c.green() * a / 255, c.blue() * a / 255, a);
            }
        }
    }

public:
    void maskColorChanged()
    {
        rebuildMaskOverlay(QRect(0, 0, engine.field.gw, engine.field.gh));
        update();
    }

private:
    void drawMesh(QPainter &p)
    {
        const QSize img = imageSize();
        const double spacing = std::max(img.width(), img.height()) / (view.meshSize == 0 ? 64.0 : view.meshSize == 1 ? 40.0 : 24.0);
        if (m_meshDirty || m_meshSpacing != spacing) {
            m_meshLines.clear();
            m_meshSpacing = spacing;
            m_meshDirty = false;
            const IsLiquifyField &f = engine.field;
            // a source point s shows at q where q + D(q) = s
            auto shown = [&](double sx, double sy) {
                double qx = sx, qy = sy;
                for (int i = 0; i < 8; ++i) {
                    float ddx = 0, ddy = 0;
                    f.sample(float(qx), float(qy), ddx, ddy);
                    qx = sx - ddx;
                    qy = sy - ddy;
                }
                return QPointF(qx, qy);
            };
            const double seg = spacing / 4.0;
            for (double y = 0; y <= img.height() + 0.01; y += spacing) {
                QPolygonF line;
                for (double x = 0; x <= img.width() + seg; x += seg) line << shown(std::min(x, double(img.width())), y);
                m_meshLines << line;
            }
            for (double x = 0; x <= img.width() + 0.01; x += spacing) {
                QPolygonF line;
                for (double y = 0; y <= img.height() + seg; y += seg) line << shown(x, std::min(y, double(img.height())));
                m_meshLines << line;
            }
        }
        p.save();
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(QPen(view.meshColor, 1));
        const qreal k = 1.0 / m_scale / devicePixelRatioF();
        QTransform t;
        t.scale(k, k);
        t.translate(-m_origin.x(), -m_origin.y());
        for (const QPolygonF &l : m_meshLines) p.drawPolyline(t.map(l));
        p.restore();
    }

    void stepHistory(bool back)
    {
        std::deque<UndoStep> &from = back ? m_undo : m_redo;
        std::deque<UndoStep> &to = back ? m_redo : m_undo;
        if (from.empty()) return;
        UndoStep s = std::move(from.back());
        from.pop_back();
        IsLiquifyField &f = engine.field;
        const QRect r = s.nodes;
        size_t k = 0;
        for (int y = r.top(); y <= r.bottom(); ++y) {
            const size_t a = f.at(r.left(), y);
            for (int x = 0; x < r.width(); ++x, ++k) {
                f.dx[a + x] = m_before.dx[a + x] = back ? s.dx0[k] : s.dx1[k];
                f.dy[a + x] = m_before.dy[a + x] = back ? s.dy0[k] : s.dy1[k];
                f.freeze[a + x] = m_before.freeze[a + x] = back ? s.fr0[k] : s.fr1[k];
            }
        }
        to.push_back(std::move(s));
        rebuildMaskOverlay(r);
        m_meshDirty = true;
        fullRedraw();
    }

    IsLiquifyInput m_ctx;
    IsLiquifyPyramid m_layer;
    IsLiquifyPyramid m_backdrop;
    IsLiquifyField m_identity;
    IsLiquifyField m_before;
    std::deque<UndoStep> m_undo;
    std::deque<UndoStep> m_redo;
    QImage m_buffer;
    QImage m_backdropBuffer;
    QImage m_maskOverlay;
    bool m_bufferValid = false;
    bool m_fitted = false;
    double m_scale = 1.0;      // image px per device px
    QPointF m_origin;
    bool m_stroking = false;
    bool m_panning = false;
    bool m_space = false;
    bool m_cursorInside = false;
    QPointF m_panStart;
    QPointF m_panOrigin;
    QPointF m_last;
    QPointF m_cursor;
    QRect m_strokeNodes;
    QTimer m_hold;
    QElapsedTimer m_clock;
    qint64 m_lastTick = 0;
    bool m_tablet = false;
    double m_tabletPressure = 1.0;
    QList<QPolygonF> m_meshLines;
    double m_meshSpacing = 0;
    bool m_meshDirty = true;
};

// ====================================================================== dialog

/// PS Properties row: "Size:  ----^-----  [ 200 ]" on one line.
class IsLiquifyRow : public QWidget
{
public:
    IsLiquifyRow(const QString &label, double min, double max, double exponent, QWidget *parent)
        : QWidget(parent), m_min(min), m_max(max), m_exp(exponent)
    {
        QHBoxLayout *l = new QHBoxLayout(this);
        l->setContentsMargins(0, 0, 0, 0);
        l->setSpacing(8);
        m_label = new QLabel(label, this);
        m_label->setFixedWidth(62);
        m_slider = new QSlider(Qt::Horizontal, this);
        m_slider->setRange(0, 1000);
        m_spin = new QSpinBox(this);
        m_spin->setRange(int(min), int(max));
        m_spin->setButtonSymbols(QAbstractSpinBox::NoButtons);
        m_spin->setAlignment(Qt::AlignRight);
        m_spin->setFixedWidth(52);
        l->addWidget(m_label);
        l->addWidget(m_slider, 1);
        l->addWidget(m_spin);
        connect(m_slider, &QSlider::valueChanged, this, [this](int v) {
            if (m_sync) return;
            const double t = std::pow(v / 1000.0, m_exp);
            setValue(std::round(m_min + (m_max - m_min) * t));
            if (onChanged) onChanged(value());
        });
        connect(m_spin, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int) {
            if (m_sync) return;
            syncSlider();
            if (onChanged) onChanged(value());
        });
    }
    double value() const { return m_spin->value(); }
    void setValue(double v)
    {
        m_sync = true;
        m_spin->setValue(int(std::round(qBound(m_min, v, m_max))));
        m_sync = false;
        syncSlider();
    }
    void changeEvent(QEvent *e) override
    {
        if (e->type() == QEvent::EnabledChange) m_label->setEnabled(isEnabled());
        QWidget::changeEvent(e);
    }
    std::function<void(double)> onChanged;

private:
    void syncSlider()
    {
        m_sync = true;
        const double t = (m_spin->value() - m_min) / std::max(1e-9, m_max - m_min);
        m_slider->setValue(int(std::round(std::pow(qBound(0.0, t, 1.0), 1.0 / m_exp) * 1000)));
        m_sync = false;
    }
    QLabel *m_label;
    QSlider *m_slider;
    QSpinBox *m_spin;
    double m_min, m_max, m_exp;
    bool m_sync = false;
};

namespace {

// collapsible Properties section with PS's triangle header
QWidget *section(QVBoxLayout *into, const QString &title, QWidget *body, bool open = true, bool enabled = true)
{
    QWidget *box = new QWidget();
    QVBoxLayout *l = new QVBoxLayout(box);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(0);
    QToolButton *head = new QToolButton(box);
    head->setText(title);
    head->setCheckable(true);
    head->setChecked(open && enabled);
    head->setEnabled(enabled);
    head->setAutoRaise(true);
    head->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    head->setArrowType(head->isChecked() ? Qt::DownArrow : Qt::RightArrow);
    head->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    QFont f = head->font();
    f.setBold(true);
    head->setFont(f);
    l->addWidget(head);
    if (body) {
        body->setContentsMargins(18, 0, 6, 8);
        body->setVisible(head->isChecked());
        l->addWidget(body);
        QObject::connect(head, &QToolButton::toggled, body, [head, body](bool on) {
            body->setVisible(on);
            head->setArrowType(on ? Qt::DownArrow : Qt::RightArrow);
        });
    }
    QFrame *line = new QFrame(box);
    line->setFrameShape(QFrame::HLine);
    line->setFrameShadow(QFrame::Plain);
    line->setStyleSheet(QStringLiteral("color: #353535;"));
    l->addWidget(line);
    into->addWidget(box);
    return box;
}

QComboBox *colorCombo(QWidget *parent, const QString &current)
{
    QComboBox *c = new QComboBox(parent);
    for (const auto &e : overlayColors()) {
        QPixmap sw(14, 14);
        sw.fill(e.second);
        c->addItem(QIcon(sw), e.first, e.second);
    }
    const int i = c->findText(current);
    c->setCurrentIndex(i >= 0 ? i : 0);
    return c;
}

QHBoxLayout *labelled(const QString &label, QWidget *w)
{
    QHBoxLayout *h = new QHBoxLayout();
    h->setContentsMargins(0, 0, 0, 0);
    h->addWidget(new QLabel(label));
    h->addStretch(1);
    h->addWidget(w);
    return h;
}

} // namespace

IsLiquifyDialog::IsLiquifyDialog(const IsLiquifyInput &context, QWidget *parent)
    : QDialog(parent)
    , m_ctx(context)
{
    setWindowFlags(Qt::Window | Qt::WindowTitleHint | Qt::WindowSystemMenuHint | Qt::WindowMinMaxButtonsHint | Qt::WindowCloseButtonHint);
    setModal(true);

    m_canvas = new IsLiquifyCanvas(m_ctx, this);

    QHBoxLayout *main = new QHBoxLayout(this);
    main->setContentsMargins(0, 0, 0, 0);
    main->setSpacing(0);

    // left: tools
    QWidget *toolStrip = new QWidget(this);
    toolStrip->setObjectName(QStringLiteral("isLiquifyTools"));
    toolStrip->setFixedWidth(40);
    QVBoxLayout *col = new QVBoxLayout(toolStrip);
    col->setContentsMargins(4, 6, 4, 6);
    col->setSpacing(2);
    buildTools(col);
    main->addWidget(toolStrip);

    // centre: view + zoom row
    QWidget *centre = new QWidget(this);
    QVBoxLayout *cl = new QVBoxLayout(centre);
    cl->setContentsMargins(0, 0, 0, 0);
    cl->setSpacing(0);
    cl->addWidget(m_canvas, 1);
    QWidget *status = new QWidget(centre);
    QHBoxLayout *sl = new QHBoxLayout(status);
    sl->setContentsMargins(8, 3, 8, 3);
    sl->setSpacing(4);
    QToolButton *zoomOut = new QToolButton(status);
    zoomOut->setText(QStringLiteral("−"));
    zoomOut->setToolTip(i18n("Zoom Out"));
    QToolButton *zoomIn = new QToolButton(status);
    zoomIn->setText(QStringLiteral("+"));
    zoomIn->setToolTip(i18n("Zoom In"));
    m_zoom = new QComboBox(status);
    m_zoom->setEditable(true);
    m_zoom->setInsertPolicy(QComboBox::NoInsert);
    m_zoom->addItem(i18n("Fit in View"));
    for (int z : {25, 33, 50, 66, 100, 200, 300, 400, 600, 800, 1600}) m_zoom->addItem(QStringLiteral("%1%").arg(z), z);
    m_zoom->setMinimumWidth(90);
    sl->addWidget(zoomOut);
    sl->addWidget(zoomIn);
    sl->addWidget(m_zoom);
    sl->addStretch(1);
    cl->addWidget(status);
    main->addWidget(centre, 1);

    connect(zoomOut, &QToolButton::clicked, this, [this]() { m_canvas->zoomStep(false); });
    connect(zoomIn, &QToolButton::clicked, this, [this]() { m_canvas->zoomStep(true); });
    connect(m_zoom, QOverload<int>::of(&QComboBox::activated), this, [this](int i) {
        if (i == 0) m_canvas->fitOnScreen();
        else m_canvas->setZoomPercent(m_zoom->itemData(i).toDouble());
    });
    connect(m_zoom->lineEdit(), &QLineEdit::editingFinished, this, [this]() {
        bool ok = false;
        const double v = QString(m_zoom->currentText()).remove(QLatin1Char('%')).trimmed().toDouble(&ok);
        if (ok) m_canvas->setZoomPercent(v);
        updateTitle();
    });
    m_canvas->zoomChanged = [this]() { updateTitle(); };

    // right: Properties
    main->addWidget(buildPanel());

    // keys (PS Liquify)
    const QList<QPair<QKeySequence, int>> keys = {
        {Qt::Key_W, T_PushWarp}, {Qt::Key_R, T_Reconstruct}, {Qt::Key_E, T_Smooth}, {Qt::Key_C, T_Twirl},
        {Qt::Key_S, T_Pucker}, {Qt::Key_B, T_Bloat}, {Qt::Key_O, T_PushLeft}, {Qt::Key_F, T_Freeze},
        {Qt::Key_D, T_Thaw}, {Qt::Key_H, T_Hand}, {Qt::Key_Z, T_Zoom}};
    for (const auto &k : keys) {
        QShortcut *s = new QShortcut(k.first, this);
        const int t = k.second;
        connect(s, &QShortcut::activated, this, [this, t]() { setTool(t); });
    }
    auto shortcut = [this](const QKeySequence &seq, std::function<void()> fn) {
        QShortcut *s = new QShortcut(seq, this);
        connect(s, &QShortcut::activated, this, fn);
    };
    shortcut(QKeySequence(Qt::CTRL | Qt::Key_Z), [this]() { m_canvas->undo(); });
    shortcut(QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_Z), [this]() { m_canvas->undo(); });
    shortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Z), [this]() { m_canvas->redo(); });
    shortcut(QKeySequence(Qt::CTRL | Qt::Key_Plus), [this]() { m_canvas->zoomStep(true); });
    shortcut(QKeySequence(Qt::CTRL | Qt::Key_Equal), [this]() { m_canvas->zoomStep(true); });
    shortcut(QKeySequence(Qt::CTRL | Qt::Key_Minus), [this]() { m_canvas->zoomStep(false); });
    shortcut(QKeySequence(Qt::CTRL | Qt::Key_0), [this]() { m_canvas->fitOnScreen(); });
    shortcut(QKeySequence(Qt::CTRL | Qt::Key_1), [this]() { m_canvas->setZoomPercent(100); });
    shortcut(QKeySequence(Qt::ALT | Qt::CTRL | Qt::Key_0), [this]() { m_canvas->setZoomPercent(100); });
    // [ and ] change the brush size (Shift: 10x faster), like PS
    auto bump = [this](double sign, double factor) {
        const double v = m_size->value();
        const double step = std::max(1.0, std::round(v * 0.1)) * factor;
        m_size->setValue(qBound(1.0, v + sign * step, 15000.0));
        syncBrush();
    };
    shortcut(QKeySequence(Qt::Key_BracketLeft), [bump]() { bump(-1, 1); });
    shortcut(QKeySequence(Qt::Key_BracketRight), [bump]() { bump(1, 1); });
    shortcut(QKeySequence(Qt::SHIFT | Qt::Key_BracketLeft), [bump]() { bump(-1, 3); });
    shortcut(QKeySequence(Qt::SHIFT | Qt::Key_BracketRight), [bump]() { bump(1, 3); });
    shortcut(QKeySequence(Qt::CTRL | Qt::Key_H), [this]() { m_showMesh->toggle(); });
    shortcut(QKeySequence(Qt::Key_P), [this]() { m_preview->toggle(); });

    // Alt turns Cancel into Reset (PS)
    QTimer *alt = new QTimer(this);
    alt->setInterval(100);
    connect(alt, &QTimer::timeout, this, [this]() { updateAltState(); });
    alt->start();

    // restore window size and settings
    KConfigGroup cfg(KSharedConfig::openConfig(), "IsLiquify");
    const QByteArray geo = cfg.readEntry("geometry", QByteArray());
    if (geo.isEmpty() || !restoreGeometry(geo)) {
        const QRect avail = (parent && parent->screen()) ? parent->screen()->availableGeometry()
                                                          : (QGuiApplication::primaryScreen() ? QGuiApplication::primaryScreen()->availableGeometry() : QRect(0, 0, 1400, 900));
        resize(int(avail.width() * 0.9), int(avail.height() * 0.9));
    }
    setTool(cfg.readEntry("tool", int(T_PushWarp)));
    syncBrush();
    updateTitle();
}

IsLiquifyDialog::~IsLiquifyDialog()
{
}

void IsLiquifyDialog::buildTools(QVBoxLayout *column)
{
    m_tools = new QButtonGroup(this);
    m_tools->setExclusive(true);
    const QStringList tips = {
        i18n("Push Warp Tool (W)\nPushes pixels forward as you drag"),
        i18n("Reconstruct Tool (R)\nRestores the distortion under the brush"),
        i18n("Smooth Tool (E)\nSmooths out jagged distortion"),
        i18n("Twirl Clockwise Tool (C)\nTwirls pixels clockwise; Alt for counterclockwise"),
        i18n("Pucker Tool (S)\nMoves pixels toward the centre of the brush"),
        i18n("Bloat Tool (B)\nMoves pixels away from the centre of the brush"),
        i18n("Push Left Tool (O)\nMoves pixels left as you drag up; Alt for right"),
        i18n("Freeze Mask Tool (F)\nProtects areas from changes"),
        i18n("Thaw Mask Tool (D)\nRemoves the freeze mask"),
        i18n("Face Tool (A)\nComing in a later version"),
        i18n("Hand Tool (H)"),
        i18n("Zoom Tool (Z)"),
    };
    for (int t = 0; t < T_Count; ++t) {
        if (t == T_Freeze || t == T_Face || t == T_Hand) {
            QFrame *sep = new QFrame();
            sep->setFrameShape(QFrame::HLine);
            sep->setFrameShadow(QFrame::Plain);
            sep->setStyleSheet(QStringLiteral("color: #2e2e2e;"));
            column->addWidget(sep);
        }
        QToolButton *b = new QToolButton();
        b->setIcon(svgIcon(QString::fromLatin1(toolSvg(t))));
        b->setIconSize(QSize(20, 20));
        b->setFixedSize(30, 28);
        b->setCheckable(true);
        b->setAutoRaise(true);
        b->setToolTip(tips[t]);
        b->setEnabled(t != T_Face);
        m_tools->addButton(b, t);
        column->addWidget(b, 0, Qt::AlignHCenter);
    }
    column->addStretch(1);
    connect(m_tools, &QButtonGroup::idClicked, this, [this](int id) { setTool(id); });
}

QWidget *IsLiquifyDialog::buildPanel()
{
    KConfigGroup cfg(KSharedConfig::openConfig(), "IsLiquify");

    QWidget *panel = new QWidget(this);
    panel->setFixedWidth(300);
    QVBoxLayout *pl = new QVBoxLayout(panel);
    pl->setContentsMargins(0, 0, 0, 0);
    pl->setSpacing(0);
    QLabel *title = new QLabel(i18n("Properties"), panel);
    QFont tf = title->font();
    tf.setBold(true);
    title->setFont(tf);
    title->setContentsMargins(10, 6, 10, 6);
    pl->addWidget(title);

    QScrollArea *scroll = new QScrollArea(panel);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    QWidget *content = new QWidget();
    QVBoxLayout *cl = new QVBoxLayout(content);
    cl->setContentsMargins(0, 0, 0, 0);
    cl->setSpacing(0);

    // --- Brush Tool Options
    {
        QWidget *b = new QWidget();
        QVBoxLayout *l = new QVBoxLayout(b);
        l->setSpacing(6);
        m_size = new IsLiquifyRow(i18n("Size:"), 1, 15000, 3.0, b);
        m_density = new IsLiquifyRow(i18n("Density:"), 0, 100, 1.0, b);
        m_pressure = new IsLiquifyRow(i18n("Pressure:"), 1, 100, 1.0, b);
        m_rate = new IsLiquifyRow(i18n("Rate:"), 0, 100, 1.0, b);
        const QSize img = m_canvas->imageSize();
        const double defSize = qBound(1.0, std::round(std::max(img.width(), img.height()) / 10.0), 15000.0);
        m_size->setValue(cfg.readEntry("size", defSize));
        m_density->setValue(cfg.readEntry("density", 50.0));
        m_pressure->setValue(cfg.readEntry("pressure", 100.0));
        m_rate->setValue(cfg.readEntry("rate", 80.0));
        for (IsLiquifyRow *f : {m_size, m_density, m_pressure, m_rate}) {
            l->addWidget(f);
            f->onChanged = [this](double) { syncBrush(); };
        }
        m_stylus = new QCheckBox(i18n("Stylus Pressure"), b);
        m_stylus->setChecked(cfg.readEntry("stylus", false));
        m_pin = new QCheckBox(i18n("Pin Edges"), b);
        m_pin->setChecked(cfg.readEntry("pinEdges", true));
        m_pin->setToolTip(i18n("Keeps the edges of the layer in place, so no transparent gaps open up"));
        l->addWidget(m_stylus);
        l->addWidget(m_pin);
        connect(m_stylus, &QCheckBox::toggled, this, [this]() { syncBrush(); });
        connect(m_pin, &QCheckBox::toggled, this, [this]() { syncBrush(); m_canvas->fullRedraw(); });
        section(cl, i18n("Brush Tool Options"), b);
    }

    // --- Face-Aware Liquify (later: needs face detection)
    {
        QWidget *s = section(cl, i18n("Face-Aware Liquify"), nullptr, false, false);
        s->setToolTip(i18n("Coming in a later version"));
    }

    // --- Load Mesh Options
    {
        QWidget *b = new QWidget();
        QGridLayout *g = new QGridLayout(b);
        g->setSpacing(6);
        QPushButton *load = new QPushButton(i18n("Load Mesh..."), b);
        m_loadLast = new QPushButton(i18n("Load Last Mesh"), b);
        QPushButton *save = new QPushButton(i18n("Save Mesh..."), b);
        m_loadLast->setEnabled(m_ctx.lastConfiguration && !m_ctx.lastConfiguration->getString("mesh").isEmpty());
        g->addWidget(load, 0, 0);
        g->addWidget(m_loadLast, 0, 1);
        g->addWidget(save, 1, 0);
        connect(load, &QPushButton::clicked, this, [this]() { loadMesh(); });
        connect(m_loadLast, &QPushButton::clicked, this, [this]() { loadLastMesh(); });
        connect(save, &QPushButton::clicked, this, [this]() { saveMesh(); });
        section(cl, i18n("Load Mesh Options"), b);
    }

    // --- Mask Options
    {
        QWidget *b = new QWidget();
        QVBoxLayout *l = new QVBoxLayout(b);
        l->setSpacing(6);
        QHBoxLayout *ops = new QHBoxLayout();
        ops->setSpacing(4);
        const QStringList names = {i18n("Replace Selection"), i18n("Add to Selection"), i18n("Subtract from Selection"),
                                   i18n("Intersect with Selection"), i18n("Invert Selection")};
        for (int op = 0; op < 5; ++op) {
            QToolButton *t = new QToolButton(b);
            t->setIcon(maskOpIcon(op));
            t->setIconSize(QSize(16, 16));
            t->setToolTip(names[op]);
            t->setPopupMode(QToolButton::MenuButtonPopup);
            QMenu *m = new QMenu(t);
            QAction *sel = m->addAction(i18n("Selection"));
            QAction *tr = m->addAction(i18n("Layer Transparency"));
            sel->setEnabled(m_canvas->hasSource(0));
            tr->setEnabled(m_canvas->hasSource(1));
            connect(sel, &QAction::triggered, this, [this, op]() { maskOp(op, 0); });
            connect(tr, &QAction::triggered, this, [this, op]() { maskOp(op, 1); });
            t->setMenu(m);
            t->setEnabled(m_canvas->hasSource(0) || m_canvas->hasSource(1));
            connect(t, &QToolButton::clicked, this, [this, op]() { maskOp(op, m_canvas->hasSource(0) ? 0 : 1); });
            ops->addWidget(t);
        }
        ops->addStretch(1);
        l->addLayout(ops);
        QHBoxLayout *all = new QHBoxLayout();
        all->setSpacing(4);
        QPushButton *none = new QPushButton(i18n("None"), b);
        QPushButton *maskAll = new QPushButton(i18n("Mask All"), b);
        QPushButton *invert = new QPushButton(i18n("Invert All"), b);
        all->addWidget(none);
        all->addWidget(maskAll);
        all->addWidget(invert);
        l->addLayout(all);
        connect(none, &QPushButton::clicked, this, [this]() { m_canvas->maskNone(); });
        connect(maskAll, &QPushButton::clicked, this, [this]() { m_canvas->maskAll(); });
        connect(invert, &QPushButton::clicked, this, [this]() { m_canvas->maskInvert(); });
        section(cl, i18n("Mask Options"), b);
    }

    // --- View Options
    {
        QWidget *b = new QWidget();
        QVBoxLayout *l = new QVBoxLayout(b);
        l->setSpacing(5);
        m_showGuides = new QCheckBox(i18n("Show Guides"), b);
        m_showGuides->setChecked(cfg.readEntry("showGuides", true));
        m_showGuides->setEnabled(!m_ctx.horizontalGuides.isEmpty() || !m_ctx.verticalGuides.isEmpty());
        QCheckBox *face = new QCheckBox(i18n("Show Face Overlay"), b);
        face->setEnabled(false);
        face->setToolTip(i18n("Coming in a later version"));
        m_showImage = new QCheckBox(i18n("Show Image"), b);
        m_showImage->setChecked(true);
        m_showMesh = new QCheckBox(i18n("Show Mesh"), b);
        m_showMesh->setChecked(cfg.readEntry("showMesh", false));
        m_meshSize = new QComboBox(b);
        m_meshSize->addItems({i18n("Small"), i18n("Medium"), i18n("Large")});
        m_meshSize->setCurrentIndex(cfg.readEntry("meshSize", 1));
        m_meshColor = colorCombo(b, cfg.readEntry("meshColor", i18n("Gray")));
        m_showMask = new QCheckBox(i18n("Show Mask"), b);
        m_showMask->setChecked(cfg.readEntry("showMask", true));
        m_maskColor = colorCombo(b, cfg.readEntry("maskColor", i18n("Red")));
        m_showBackdrop = new QCheckBox(i18n("Show Backdrop"), b);
        m_showBackdrop->setChecked(false);
        m_backdropUse = new QComboBox(b);
        m_backdropUse->addItem(i18n("All Layers"));
        m_backdropMode = new QComboBox(b);
        m_backdropMode->addItems({i18n("In Front"), i18n("Behind"), i18n("Blend")});
        m_backdropMode->setCurrentIndex(cfg.readEntry("backdropMode", 0));
        m_backdropOpacity = new IsLiquifyRow(i18n("Opacity:"), 0, 100, 1.0, b);
        m_backdropOpacity->setValue(cfg.readEntry("backdropOpacity", 50.0));

        l->addWidget(m_showGuides);
        l->addWidget(face);
        l->addWidget(m_showImage);
        l->addWidget(m_showMesh);
        l->addLayout(labelled(i18n("Mesh Size:"), m_meshSize));
        l->addLayout(labelled(i18n("Mesh Color:"), m_meshColor));
        l->addWidget(m_showMask);
        l->addLayout(labelled(i18n("Mask Color:"), m_maskColor));
        l->addWidget(m_showBackdrop);
        l->addLayout(labelled(i18n("Use:"), m_backdropUse));
        l->addLayout(labelled(i18n("Mode:"), m_backdropMode));
        l->addWidget(m_backdropOpacity);

        auto sync = [this]() {
            IsLiquifyCanvas::View &v = m_canvas->view;
            v.showGuides = m_showGuides->isChecked();
            v.showImage = m_showImage->isChecked();
            v.showMesh = m_showMesh->isChecked();
            v.meshSize = m_meshSize->currentIndex();
            v.meshColor = m_meshColor->currentData().value<QColor>();
            v.showMask = m_showMask->isChecked();
            v.showBackdrop = m_showBackdrop->isChecked();
            v.backdropMode = m_backdropMode->currentIndex();
            v.backdropOpacity = m_backdropOpacity->value();
            m_meshSize->setEnabled(v.showMesh);
            m_meshColor->setEnabled(v.showMesh);
            m_maskColor->setEnabled(v.showMask);
            m_backdropUse->setEnabled(v.showBackdrop);
            m_backdropMode->setEnabled(v.showBackdrop);
            m_backdropOpacity->setEnabled(v.showBackdrop);
            const QColor mc = m_maskColor->currentData().value<QColor>();
            if (mc != v.maskColor) {
                v.maskColor = mc;
                m_canvas->maskColorChanged();
            }
            m_canvas->fullRedraw();
        };
        for (QCheckBox *c : {m_showGuides, m_showImage, m_showMesh, m_showMask, m_showBackdrop}) connect(c, &QCheckBox::toggled, this, sync);
        for (QComboBox *c : {m_meshSize, m_meshColor, m_maskColor, m_backdropMode}) connect(c, QOverload<int>::of(&QComboBox::currentIndexChanged), this, sync);
        m_backdropOpacity->onChanged = [sync](double) { sync(); };
        sync();
        section(cl, i18n("View Options"), b);
    }

    // --- Brush Reconstruct Options
    {
        QWidget *b = new QWidget();
        QHBoxLayout *l = new QHBoxLayout(b);
        l->setSpacing(6);
        QPushButton *rec = new QPushButton(i18n("Reconstruct..."), b);
        QPushButton *all = new QPushButton(i18n("Restore All"), b);
        l->addWidget(rec);
        l->addWidget(all);
        l->addStretch(1);
        connect(rec, &QPushButton::clicked, this, [this]() { reconstructDialog(); });
        connect(all, &QPushButton::clicked, this, [this]() {
            m_canvas->engine.restoreAll();
            m_canvas->commitAll();
            m_canvas->fieldChanged(QRect(QPoint(0, 0), m_canvas->imageSize()));
        });
        section(cl, i18n("Brush Reconstruct Options"), b);
    }
    cl->addStretch(1);
    scroll->setWidget(content);
    pl->addWidget(scroll, 1);

    // --- Preview / Cancel / OK
    QWidget *foot = new QWidget(panel);
    QHBoxLayout *fl = new QHBoxLayout(foot);
    fl->setContentsMargins(10, 8, 10, 10);
    m_preview = new QCheckBox(i18n("Preview"), foot);
    m_preview->setChecked(true);
    m_cancel = new QPushButton(i18n("Cancel"), foot);
    QPushButton *ok = new QPushButton(i18n("OK"), foot);
    ok->setDefault(true);
    fl->addWidget(m_preview);
    fl->addStretch(1);
    fl->addWidget(m_cancel);
    fl->addWidget(ok);
    pl->addWidget(foot);
    connect(m_preview, &QCheckBox::toggled, this, [this](bool on) {
        m_canvas->view.preview = on;
        m_canvas->fullRedraw();
    });
    connect(ok, &QPushButton::clicked, this, &QDialog::accept);
    connect(m_cancel, &QPushButton::clicked, this, [this]() {
        if (m_altShown) resetAll();
        else reject();
    });
    return panel;
}

void IsLiquifyDialog::setTool(int tool)
{
    if (tool < 0 || tool >= T_Count || tool == T_Face) return;
    if (QAbstractButton *b = m_tools->button(tool)) b->setChecked(true);
    m_canvas->tool = tool;
    if (m_rate) m_rate->setEnabled(worksInPlace(tool));
    if (m_pressure) m_pressure->setEnabled(isBrushTool(tool));
    m_canvas->update();
}

void IsLiquifyDialog::syncBrush()
{
    IsLiquifyBrush &b = m_canvas->brush;
    b.size = m_size->value();
    b.density = m_density->value();
    b.pressure = m_pressure->value();
    b.rate = m_rate->value();
    b.pinEdges = m_pin->isChecked();
    m_canvas->stylusPressure = m_stylus->isChecked();
    m_canvas->update();
}

void IsLiquifyDialog::updateTitle()
{
    const double pct = m_canvas->zoomPercent();
    const QString z = QLocale().toString(pct, 'f', pct < 10 ? 2 : 1).remove(QRegularExpression(QStringLiteral("[.,]0+$"))) + QStringLiteral("%");
    setWindowTitle(i18n("Liquify (%1 @ %2)", m_ctx.title, z));
    if (m_zoom && !m_zoom->lineEdit()->hasFocus()) m_zoom->setEditText(z);
}

void IsLiquifyDialog::updateAltState()
{
    const bool alt = QGuiApplication::queryKeyboardModifiers() & Qt::AltModifier;
    if (alt == m_altShown || !isActiveWindow()) return;
    m_altShown = alt;
    m_cancel->setText(alt ? i18n("Reset") : i18n("Cancel"));
}

void IsLiquifyDialog::resetAll()
{
    m_canvas->engine.restoreAll();
    m_canvas->maskNone();
    m_canvas->fieldChanged(QRect(QPoint(0, 0), m_canvas->imageSize()));
}

void IsLiquifyDialog::maskOp(int op, int source)
{
    m_canvas->maskOp(op, source);
}

void IsLiquifyDialog::loadMesh()
{
    const QString path = QFileDialog::getOpenFileName(this, i18n("Load Mesh"), QString(), i18n("Liquify Mesh (*.lqmesh)"));
    if (path.isEmpty()) return;
    QFile f(path);
    IsLiquifyField field;
    if (!f.open(QIODevice::ReadOnly) || !field.fromBytes(f.readAll(), m_canvas->imageSize().width(), m_canvas->imageSize().height())) {
        QMessageBox::warning(this, i18n("Load Mesh"), i18n("Could not read the mesh in %1.", QFileInfo(path).fileName()));
        return;
    }
    // the current freeze mask stays
    field.freeze = m_canvas->engine.field.freeze;
    if (field.gw != m_canvas->engine.field.gw || field.gh != m_canvas->engine.field.gh) field.freeze.assign(size_t(field.gw) * field.gh, 0);
    m_canvas->engine.field = field;
    m_canvas->commitAll();
    m_canvas->maskColorChanged();
    m_canvas->fieldChanged(QRect(QPoint(0, 0), m_canvas->imageSize()));
}

void IsLiquifyDialog::loadLastMesh()
{
    if (!m_ctx.lastConfiguration) return;
    IsLiquifyField field;
    const QByteArray bytes = QByteArray::fromBase64(m_ctx.lastConfiguration->getString("mesh").toLatin1());
    if (!field.fromBytes(bytes, m_canvas->imageSize().width(), m_canvas->imageSize().height())) return;
    field.freeze = m_canvas->engine.field.freeze;
    m_canvas->engine.field = field;
    m_canvas->commitAll();
    m_canvas->fieldChanged(QRect(QPoint(0, 0), m_canvas->imageSize()));
}

void IsLiquifyDialog::saveMesh()
{
    QString path = QFileDialog::getSaveFileName(this, i18n("Save Mesh"), QString(), i18n("Liquify Mesh (*.lqmesh)"));
    if (path.isEmpty()) return;
    if (!path.endsWith(QLatin1String(".lqmesh"), Qt::CaseInsensitive)) path += QStringLiteral(".lqmesh");
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(m_canvas->engine.field.toBytes(true)) < 0) {
        QMessageBox::warning(this, i18n("Save Mesh"), i18n("Could not save the mesh to %1.", QFileInfo(path).fileName()));
    }
}

void IsLiquifyDialog::reconstructDialog()
{
    // PS "Revert Reconstruction": one Amount slider, previewed live
    QDialog d(this);
    d.setWindowTitle(i18n("Revert Reconstruction"));
    QVBoxLayout *l = new QVBoxLayout(&d);
    IsPsValueField *amount = new IsPsValueField(i18n("Amount:"), QString(), 0, 100, 0, 1.0, &d);
    amount->setValue(100);
    l->addWidget(amount);
    QHBoxLayout *bl = new QHBoxLayout();
    bl->addStretch(1);
    QPushButton *ok = new QPushButton(i18n("OK"), &d);
    QPushButton *cancel = new QPushButton(i18n("Cancel"), &d);
    ok->setDefault(true);
    bl->addWidget(ok);
    bl->addWidget(cancel);
    l->addLayout(bl);
    connect(ok, &QPushButton::clicked, &d, &QDialog::accept);
    connect(cancel, &QPushButton::clicked, &d, &QDialog::reject);

    const IsLiquifyField saved = m_canvas->engine.field;
    const QRect all(QPoint(0, 0), m_canvas->imageSize());
    auto apply = [&]() {
        m_canvas->engine.field.dx = saved.dx;
        m_canvas->engine.field.dy = saved.dy;
        m_canvas->engine.reconstructAll(amount->value());
        m_canvas->fieldChanged(all);
    };
    connect(amount, &IsPsValueField::valueChanged, &d, apply);
    apply();
    if (d.exec() == QDialog::Accepted) {
        m_canvas->commitAll();
    } else {
        m_canvas->engine.field.dx = saved.dx;
        m_canvas->engine.field.dy = saved.dy;
        m_canvas->fieldChanged(all);
    }
}

QByteArray IsLiquifyDialog::meshBytes() const
{
    return m_canvas->engine.field.toBytes(false);
}

bool IsLiquifyDialog::pinEdges() const
{
    return m_pin->isChecked();
}

void IsLiquifyDialog::saveSettings()
{
    KConfigGroup cfg(KSharedConfig::openConfig(), "IsLiquify");
    cfg.writeEntry("geometry", saveGeometry());
    cfg.writeEntry("tool", m_canvas->tool);
    cfg.writeEntry("size", m_size->value());
    cfg.writeEntry("density", m_density->value());
    cfg.writeEntry("pressure", m_pressure->value());
    cfg.writeEntry("rate", m_rate->value());
    cfg.writeEntry("stylus", m_stylus->isChecked());
    cfg.writeEntry("pinEdges", m_pin->isChecked());
    cfg.writeEntry("showGuides", m_showGuides->isChecked());
    cfg.writeEntry("showMesh", m_showMesh->isChecked());
    cfg.writeEntry("meshSize", m_meshSize->currentIndex());
    cfg.writeEntry("meshColor", m_meshColor->currentText());
    cfg.writeEntry("showMask", m_showMask->isChecked());
    cfg.writeEntry("maskColor", m_maskColor->currentText());
    cfg.writeEntry("backdropMode", m_backdropMode->currentIndex());
    cfg.writeEntry("backdropOpacity", m_backdropOpacity->value());
}

void IsLiquifyDialog::done(int r)
{
    saveSettings();
    QDialog::done(r);
}
