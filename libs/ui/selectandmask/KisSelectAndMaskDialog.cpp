/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisSelectAndMaskDialog.h"

#include <QAbstractSpinBox>
#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScreen>
#include <QSlider>
#include <QSpinBox>
#include <QStandardItemModel>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QWidgetAction>
#include <QtMath>

#include <klocalizedstring.h>
#include <kis_icon_utils.h>

using KisSelectAndMaskRefiner::Edit;
using KisSelectAndMaskRefiner::Params;

namespace {

const int PreviewMaxDim = 1600;
const int PreviewMaxDimHQ = 3200;

QImage checkerboard(const QSize &size)
{
    QImage img(size, QImage::Format_RGB32);
    for (int y = 0; y < size.height(); ++y) {
        QRgb *d = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < size.width(); ++x) {
            d[x] = ((x / 8 + y / 8) % 2) ? qRgb(204, 204, 204) : qRgb(255, 255, 255);
        }
    }
    return img;
}

inline QRgb mix(QRgb f, QRgb b, float k)
{
    return qRgb(int(qRed(f) * k + qRed(b) * (1 - k) + 0.5f),
                int(qGreen(f) * k + qGreen(b) * (1 - k) + 0.5f),
                int(qBlue(f) * k + qBlue(b) * (1 - k) + 0.5f));
}

/// the preview for one view mode; @p amount is the mode's transparency or opacity (0-100)
QImage composeView(const QImage &guide, const QImage &mask, int mode, int amount, const QColor &overlay)
{
    const QSize size = mask.size();
    QImage g = guide.size() == size ? guide : guide.scaled(size);
    g = g.convertToFormat(QImage::Format_RGB32);
    QImage out = checkerboard(size);
    const float t = amount / 100.0f;
    const QRgb ov = overlay.rgb();
    for (int y = 0; y < size.height(); ++y) {
        const QRgb *s = reinterpret_cast<const QRgb *>(g.constScanLine(y));
        const uchar *m = mask.constScanLine(y);
        QRgb *o = reinterpret_cast<QRgb *>(out.scanLine(y));
        for (int x = 0; x < size.width(); ++x) {
            const float a = m[x] / 255.0f;
            switch (mode) {
            case KisSelectAndMaskDialog::OnionSkin:
                // unselected areas fade toward the checkerboard by Transparency
                o[x] = mix(s[x], o[x], a + (1 - a) * (1 - t));
                break;
            case KisSelectAndMaskDialog::Overlay:
                o[x] = mix(s[x], mix(ov, s[x], t), a);
                break;
            case KisSelectAndMaskDialog::OnBlack:
                o[x] = mix(s[x], mix(qRgb(0, 0, 0), s[x], t), a);
                break;
            case KisSelectAndMaskDialog::OnWhite:
                o[x] = mix(s[x], mix(qRgb(255, 255, 255), s[x], t), a);
                break;
            case KisSelectAndMaskDialog::BlackAndWhite:
                o[x] = qRgb(m[x], m[x], m[x]);
                break;
            case KisSelectAndMaskDialog::OnLayers:
                o[x] = mix(s[x], mix(o[x], s[x], t), a);
                break;
            default:
                o[x] = s[x];
                break;
            }
        }
    }
    return out;
}

QString viewName(int mode)
{
    switch (mode) {
    case KisSelectAndMaskDialog::OnionSkin: return i18n("Onion Skin (O)");
    case KisSelectAndMaskDialog::MarchingAnts: return i18n("Marching Ants (M)");
    case KisSelectAndMaskDialog::Overlay: return i18n("Overlay (V)");
    case KisSelectAndMaskDialog::OnBlack: return i18n("On Black (A)");
    case KisSelectAndMaskDialog::OnWhite: return i18n("On White (T)");
    case KisSelectAndMaskDialog::BlackAndWhite: return i18n("Black & White (K)");
    default: return i18n("On Layers (Y)");
    }
}

QFrame *hLine()
{
    QFrame *line = new QFrame;
    line->setFrameShape(QFrame::HLine);
    line->setFrameShadow(QFrame::Plain);
    line->setStyleSheet(QStringLiteral("color: rgba(0,0,0,90);"));
    return line;
}

QFrame *vLine()
{
    QFrame *line = new QFrame;
    line->setFrameShape(QFrame::VLine);
    line->setFrameShadow(QFrame::Plain);
    line->setStyleSheet(QStringLiteral("color: rgba(0,0,0,90);"));
    return line;
}

/// a collapsible Properties section ("▾ Title")
QWidget *section(const QString &title, QWidget *body)
{
    QWidget *w = new QWidget;
    QVBoxLayout *v = new QVBoxLayout(w);
    v->setContentsMargins(0, 6, 0, 6);
    v->setSpacing(4);
    QToolButton *head = new QToolButton;
    head->setText(title);
    head->setCheckable(true);
    head->setChecked(true);
    head->setArrowType(Qt::DownArrow);
    head->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    head->setAutoRaise(true);
    head->setStyleSheet(QStringLiteral("QToolButton { border: none; padding: 2px 0; }"));
    QFont f = head->font();
    f.setBold(true);
    head->setFont(f);
    QObject::connect(head, &QToolButton::toggled, body, [head, body](bool open) {
        body->setVisible(open);
        head->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
    });
    v->addWidget(head);
    body->setContentsMargins(14, 0, 0, 0);
    v->addWidget(body);
    v->addWidget(hLine());
    return w;
}

}

// ---------------------------------------------------------------------------

struct KisSelectAndMaskDialog::SliderField {
    QWidget *widget {nullptr};
    QLabel *label {nullptr};
    QDoubleSpinBox *spin {nullptr};
    QSlider *slider {nullptr};
    double scale {1.0};
    double value() const { return spin->value(); }
    void setValue(double v) { spin->setValue(v); }
    void setEnabled(bool on) { widget->setEnabled(on); }
};

KisSelectAndMaskDialog::SliderField *
KisSelectAndMaskDialog::addSlider(QWidget *parent, const QString &label, double min, double max,
                                  int decimals, const QString &suffix, double value)
{
    SliderField *f = new SliderField;
    f->widget = new QWidget(parent);
    QGridLayout *g = new QGridLayout(f->widget);
    g->setContentsMargins(0, 2, 0, 2);
    g->setHorizontalSpacing(8);
    g->setVerticalSpacing(0);
    f->label = new QLabel(label);
    g->addWidget(f->label, 0, 0);
    f->spin = new QDoubleSpinBox;
    f->spin->setRange(min, max);
    f->spin->setDecimals(decimals);
    f->spin->setSuffix(suffix);
    f->spin->setButtonSymbols(QAbstractSpinBox::NoButtons);
    f->spin->setAlignment(Qt::AlignRight);
    f->spin->setFixedWidth(72);
    f->spin->setKeyboardTracking(false);
    g->addWidget(f->spin, 0, 1, Qt::AlignRight);
    f->slider = new QSlider(Qt::Horizontal);
    f->scale = decimals > 0 ? 10.0 : 1.0;
    f->slider->setRange(int(min * f->scale), int(max * f->scale));
    g->addWidget(f->slider, 1, 0, 1, 2);
    QObject::connect(f->slider, &QSlider::valueChanged, f->spin, [f](int v) {
        if (int(std::round(f->spin->value() * f->scale)) != v) f->spin->setValue(v / f->scale);
    });
    QObject::connect(f->spin, qOverload<double>(&QDoubleSpinBox::valueChanged), f->slider, [f](double v) {
        const QSignalBlocker b(f->slider);
        f->slider->setValue(int(std::round(v * f->scale)));
    });
    f->spin->setValue(value);
    f->slider->setValue(int(std::round(value * f->scale)));
    return f;
}

// ---------------------------------------------------------------------------
// the preview canvas

class KisSelectAndMaskCanvas : public QWidget
{
public:
    explicit KisSelectAndMaskCanvas(KisSelectAndMaskDialog *dialog)
        : QWidget(dialog), d(dialog)
    {
        setMouseTracking(true);
        setFocusPolicy(Qt::StrongFocus);
        setAttribute(Qt::WA_OpaquePaintEvent);
        setMinimumSize(300, 200);
        m_ants.setInterval(120);
        QObject::connect(&m_ants, &QTimer::timeout, this, [this]() {
            m_antsPhase = (m_antsPhase + 1) % 8;
            update();
        });
    }

    void setComposite(const QImage &img, const QImage &antsMask)
    {
        m_composite = img;
        m_edge.clear();
        if (!antsMask.isNull()) {
            const int w = antsMask.width(), h = antsMask.height();
            for (int y = 0; y < h; ++y) {
                const uchar *row = antsMask.constScanLine(y);
                const uchar *up = y > 0 ? antsMask.constScanLine(y - 1) : nullptr;
                for (int x = 0; x < w; ++x) {
                    const bool v = row[x] >= 128;
                    if ((x > 0 && (row[x - 1] >= 128) != v) || (up && (up[x] >= 128) != v)) m_edge << QPoint(x, y);
                }
            }
        }
        if (m_edge.isEmpty()) m_ants.stop(); else if (!m_ants.isActive()) m_ants.start();
        update();
    }

    qreal effectiveZoom() const
    {
        if (m_zoom > 0 || m_composite.isNull()) return m_zoom > 0 ? m_zoom : 1.0;
        return qMin((width() - 40) / qreal(m_composite.width()), (height() - 40) / qreal(m_composite.height()));
    }

    QPointF viewCenter() const
    {
        return m_center.isNull() && !m_composite.isNull() ? QPointF(m_composite.width() / 2.0, m_composite.height() / 2.0) : m_center;
    }

    QTransform toWidget() const
    {
        const qreal z = effectiveZoom();
        const QPointF c = viewCenter();
        QTransform t;
        t.translate(width() / 2.0, height() / 2.0);
        t.scale(z, z);
        t.translate(-c.x(), -c.y());
        return t;
    }

    /// widget point -> image pixel
    QPointF toImage(const QPointF &p) const { return toWidget().inverted().map(p) / d->m_scale; }

    void zoomAt(const QPointF &widgetPos, qreal factor)
    {
        const QPointF before = toWidget().inverted().map(widgetPos);
        m_zoom = qBound(0.02, effectiveZoom() * factor, 32.0);
        const QPointF after = toWidget().inverted().map(widgetPos);
        m_center = viewCenter() + (before - after);
        update();
    }

    void fitOnScreen() { m_zoom = 0; m_center = QPointF(); update(); }

    void setSpaceHeld(bool held) { m_space = held; updateCursor(); }

    void updateCursor()
    {
        const KisSelectAndMaskDialog::Tool t = d->m_tool;
        if (m_space || t == KisSelectAndMaskDialog::Hand) setCursor(m_panning ? Qt::ClosedHandCursor : Qt::OpenHandCursor);
        else if (t == KisSelectAndMaskDialog::Zoom) setCursor(Qt::CrossCursor);
        else if (t == KisSelectAndMaskDialog::Lasso || t == KisSelectAndMaskDialog::ObjectSelection) setCursor(Qt::CrossCursor);
        else setCursor(Qt::BlankCursor);
        update();
    }

    bool brushTool() const
    {
        return !m_space && (d->m_tool == KisSelectAndMaskDialog::RefineEdgeBrush || d->m_tool == KisSelectAndMaskDialog::Brush
                            || d->m_tool == KisSelectAndMaskDialog::QuickSelection);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(rect(), QColor(40, 40, 40));
        if (m_composite.isNull()) return;
        p.setTransform(toWidget());
        p.setRenderHint(QPainter::SmoothPixmapTransform, effectiveZoom() < 1.0);
        p.drawImage(QPointF(0, 0), m_composite);
        p.resetTransform();

        if (!m_edge.isEmpty()) {
            const QTransform t = toWidget();
            const qreal z = effectiveZoom();
            const qreal sz = qMax<qreal>(1.0, z);
            for (const QPoint &pt : m_edge) {
                const QPointF w = t.map(QPointF(pt));
                if (w.x() < -2 || w.y() < -2 || w.x() > width() + 2 || w.y() > height() + 2) continue;
                const bool dark = ((pt.x() + pt.y() + m_antsPhase) / 4) % 2;
                p.fillRect(QRectF(w.x(), w.y(), sz, sz), dark ? Qt::black : Qt::white);
            }
        }

        if (m_drawing && !m_current.points.isEmpty()) {
            QPolygonF poly;
            for (const QPointF &pt : m_current.points) poly << toWidget().map(pt * d->m_scale);
            if (m_current.kind == Edit::ObjectAdd || m_current.kind == Edit::ObjectSubtract) {
                // the rectangle being dragged
                if (poly.size() >= 2) poly = QPolygonF(QRectF(poly.first(), poly.last()).normalized());
                poly << poly.first();
            }
            if (m_current.kind == Edit::LassoAdd || m_current.kind == Edit::LassoSubtract
                || m_current.kind == Edit::ObjectAdd || m_current.kind == Edit::ObjectSubtract) {
                p.setPen(QPen(Qt::black, 1));
                p.drawPolyline(poly);
                p.setPen(QPen(Qt::white, 1, Qt::DashLine));
                p.drawPolyline(poly);
            } else {
                const qreal r = m_current.radius * d->m_scale * effectiveZoom();
                QColor c = (m_current.kind == Edit::RefineAdd || m_current.kind == Edit::PaintAdd
                            || m_current.kind == Edit::QuickAdd)
                    ? QColor(255, 255, 255, 70) : QColor(0, 0, 0, 70);
                p.setRenderHint(QPainter::Antialiasing);
                p.setPen(QPen(c, 2 * r, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                if (poly.size() == 1) poly << poly.first() + QPointF(0.01, 0);
                p.drawPolyline(poly);
            }
        }

        if (brushTool() && underMouse()) {
            const qreal r = d->m_size->value() / 2.0 * d->m_scale * effectiveZoom();
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(QPen(QColor(0, 0, 0, 160), 1));
            p.drawEllipse(m_cursor, r + 1, r + 1);
            p.setPen(QPen(Qt::white, 1));
            p.drawEllipse(m_cursor, r, r);
            const QString sign = d->subtracting() ? QStringLiteral("-") : QStringLiteral("+");
            p.drawLine(m_cursor - QPointF(4, 0), m_cursor + QPointF(4, 0));
            if (sign == QLatin1String("+")) p.drawLine(m_cursor - QPointF(0, 4), m_cursor + QPointF(0, 4));
        }
    }

    void mousePressEvent(QMouseEvent *e) override
    {
        setFocus();
        m_cursor = e->position();
        if (e->button() == Qt::MiddleButton || (e->button() == Qt::LeftButton && (m_space || d->m_tool == KisSelectAndMaskDialog::Hand))) {
            m_panning = true;
            m_last = e->position();
            updateCursor();
            return;
        }
        if (e->button() != Qt::LeftButton) return;
        if (d->m_tool == KisSelectAndMaskDialog::Zoom) {
            zoomAt(e->position(), (e->modifiers() & Qt::AltModifier) ? 0.5 : 2.0);
            return;
        }
        const bool sub = d->subtracting() || (e->modifiers() & Qt::AltModifier);
        m_current = Edit();
        switch (d->m_tool) {
        case KisSelectAndMaskDialog::RefineEdgeBrush:
            m_current.kind = sub ? Edit::RefineErase : Edit::RefineAdd;
            break;
        case KisSelectAndMaskDialog::Brush:
            m_current.kind = sub ? Edit::PaintSubtract : Edit::PaintAdd;
            break;
        case KisSelectAndMaskDialog::Lasso:
            m_current.kind = sub ? Edit::LassoSubtract : Edit::LassoAdd;
            break;
        case KisSelectAndMaskDialog::QuickSelection:
            m_current.kind = sub ? Edit::QuickSubtract : Edit::QuickAdd;
            break;
        case KisSelectAndMaskDialog::ObjectSelection:
            m_current.kind = sub ? Edit::ObjectSubtract : Edit::ObjectAdd;
            break;
        default:
            return;
        }
        m_current.radius = d->m_size->value() / 2.0;
        m_current.points << toImage(e->position());
        m_drawing = true;
        update();
    }

    void mouseMoveEvent(QMouseEvent *e) override
    {
        const QPointF pos = e->position();
        if (m_panning) {
            m_center = viewCenter() - (pos - m_last) / effectiveZoom();
            m_last = pos;
            update();
            return;
        }
        m_cursor = pos;
        if (m_drawing) {
            // the Object Selection rectangle keeps only its two corners
            if ((m_current.kind == Edit::ObjectAdd || m_current.kind == Edit::ObjectSubtract)
                && m_current.points.size() > 1) {
                m_current.points.resize(1);
            }
            m_current.points << toImage(pos);
        }
        update();
    }

    void mouseReleaseEvent(QMouseEvent *e) override
    {
        if (m_panning) {
            m_panning = false;
            updateCursor();
            return;
        }
        if (m_drawing && e->button() == Qt::LeftButton) {
            m_drawing = false;
            if (m_current.kind == Edit::LassoAdd || m_current.kind == Edit::LassoSubtract) {
                if (m_current.points.size() >= 3) d->addEdit(m_current);
            } else if (m_current.kind == Edit::ObjectAdd || m_current.kind == Edit::ObjectSubtract) {
                const QRectF r = m_current.points.size() >= 2
                    ? QRectF(m_current.points.first(), m_current.points.last()).normalized() : QRectF();
                if (r.width() > 2 && r.height() > 2) {
                    m_current.points = {r.topLeft(), r.topRight(), r.bottomRight(), r.bottomLeft()};
                    d->addEdit(m_current);
                }
            } else {
                d->addEdit(m_current);
            }
            m_current = Edit();
            update();
        }
    }

    void wheelEvent(QWheelEvent *e) override
    {
        if (e->modifiers() & (Qt::ControlModifier | Qt::AltModifier)) {
            zoomAt(e->position(), e->angleDelta().y() > 0 ? 1.25 : 0.8);
        } else {
            const qreal z = effectiveZoom();
            QPointF delta = QPointF(e->angleDelta()) / 120.0 * 60.0 / z;
            if (e->modifiers() & Qt::ShiftModifier) delta = QPointF(delta.y(), delta.x());
            m_center = viewCenter() - delta;
            update();
        }
    }

    void leaveEvent(QEvent *) override { update(); }

private:
    KisSelectAndMaskDialog *d;
    QImage m_composite;
    QVector<QPoint> m_edge;
    QTimer m_ants;
    int m_antsPhase {0};
    qreal m_zoom {0};
    QPointF m_center;
    bool m_panning {false};
    bool m_space {false};
    QPointF m_last;
    QPointF m_cursor;
    bool m_drawing {false};
    Edit m_current;
};

// ---------------------------------------------------------------------------

KisSelectAndMaskDialog::KisSelectAndMaskDialog(const Source &source, const Settings &settings, QWidget *parent)
    : QDialog(parent)
    , m_source(source)
    , m_initial(settings)
{
    setWindowTitle(source.title.isEmpty() ? i18n("Select and Mask") : i18n("Select and Mask") + QStringLiteral(" - ") + source.title);
    setWindowFlag(Qt::WindowContextHelpButtonHint, false);
    setSizeGripEnabled(false);

    m_viewAmounts[OnionSkin] = settings.onionTransparency;
    m_viewAmounts[MarchingAnts] = 0;
    m_viewAmounts[Overlay] = settings.overlayOpacity;
    m_viewAmounts[OnBlack] = settings.blackWhiteOpacity;
    m_viewAmounts[OnWhite] = settings.blackWhiteOpacity;
    m_viewAmounts[BlackAndWhite] = 0;
    m_viewAmounts[OnLayers] = settings.layersTransparency;
    m_overlayColorValue = settings.overlayColor;

    m_refineTimer = new QTimer(this);
    m_refineTimer->setSingleShot(true);
    m_refineTimer->setInterval(40);
    connect(m_refineTimer, &QTimer::timeout, this, &KisSelectAndMaskDialog::refineNow);

    QVBoxLayout *main = new QVBoxLayout(this);
    main->setContentsMargins(0, 0, 0, 0);
    main->setSpacing(0);
    main->addWidget(buildOptionsBar());
    main->addWidget(hLine());

    QHBoxLayout *body = new QHBoxLayout;
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(0);
    body->addWidget(buildToolStrip());
    body->addWidget(vLine());
    m_canvas = new KisSelectAndMaskCanvas(this);
    body->addWidget(m_canvas, 1);
    body->addWidget(vLine());
    body->addWidget(buildProperties());
    main->addLayout(body, 1);

    applySettingsToWidgets(settings);
    loadSource();
    setTool(RefineEdgeBrush);

    // take over the window, as the classic editor's workspace does
    if (parent && parent->window()) {
        setGeometry(parent->window()->geometry());
    } else if (QScreen *s = QApplication::primaryScreen()) {
        resize(s->availableGeometry().size() * 0.85);
    }
}

KisSelectAndMaskDialog::~KisSelectAndMaskDialog()
{
    for (SliderField *f : {m_viewAmount, m_radius, m_smooth, m_feather, m_contrast, m_shiftEdge, m_amount}) delete f;
}

QWidget *KisSelectAndMaskDialog::buildOptionsBar()
{
    QWidget *bar = new QWidget;
    bar->setFixedHeight(38);
    QHBoxLayout *h = new QHBoxLayout(bar);
    h->setContentsMargins(8, 3, 8, 3);
    h->setSpacing(8);

    m_toolIcon = new QToolButton;
    m_toolIcon->setAutoRaise(true);
    m_toolIcon->setIconSize(QSize(22, 22));
    h->addWidget(m_toolIcon);
    h->addWidget(vLine());

    m_addMode = new QToolButton;
    m_addMode->setText(QStringLiteral("+"));
    m_subMode = new QToolButton;
    m_subMode->setText(QString::fromUtf8("−"));
    QButtonGroup *modes = new QButtonGroup(this);
    for (QToolButton *b : {m_addMode, m_subMode}) {
        b->setCheckable(true);
        b->setFixedSize(26, 26);
        modes->addButton(b);
        h->addWidget(b);
    }
    m_addMode->setChecked(true);
    m_addMode->setToolTip(i18n("Expand detection area / Add to selection"));
    m_subMode->setToolTip(i18n("Restore original edge / Subtract from selection (Alt)"));
    connect(m_subMode, &QToolButton::toggled, this, [this]() { if (m_canvas) m_canvas->update(); });

    m_sizeBox = new QWidget;
    QHBoxLayout *sh = new QHBoxLayout(m_sizeBox);
    sh->setContentsMargins(0, 0, 0, 0);
    sh->addWidget(new QLabel(i18n("Size:")));
    m_size = new QSpinBox;
    m_size->setRange(1, 2500);
    m_size->setSuffix(i18n(" px"));
    m_size->setFixedWidth(80);
    sh->addWidget(m_size);
    h->addWidget(m_sizeBox);
    h->addWidget(vLine());

    m_sampleAll = new QCheckBox(i18n("Sample All Layers"));
    connect(m_sampleAll, &QCheckBox::toggled, this, [this]() { loadSource(); });
    h->addWidget(m_sampleAll);
    h->addStretch(1);
    return bar;
}

QWidget *KisSelectAndMaskDialog::buildToolStrip()
{
    QWidget *strip = new QWidget;
    strip->setFixedWidth(42);
    QVBoxLayout *v = new QVBoxLayout(strip);
    v->setContentsMargins(5, 8, 5, 8);
    v->setSpacing(3);
    m_tools = new QButtonGroup(this);
    struct T { Tool id; const char *icon; QString tip; bool available; };
    const QList<T> tools = {
        {QuickSelection, "tool_quick_selection", i18n("Quick Selection Tool (W)"), true},
        {RefineEdgeBrush, "tool_refine_edge_brush", i18n("Refine Edge Brush Tool (R)"), true},
        {Brush, "krita_tool_freehand", i18n("Brush Tool (B)"), true},
        {ObjectSelection, "tool_object_selection", i18n("Object Selection Tool (W)"), true},
        {Lasso, "tool_outline_selection", i18n("Lasso Tool (L)"), true},
        {Hand, "tool_pan", i18n("Hand Tool (H)"), true},
        {Zoom, "tool_zoom", i18n("Zoom Tool (Z)"), true},
    };
    for (const T &t : tools) {
        QToolButton *b = new QToolButton;
        b->setIcon(KisIconUtils::loadIcon(t.icon));
        b->setIconSize(QSize(20, 20));
        b->setFixedSize(32, 32);
        b->setAutoRaise(true);
        b->setCheckable(true);
        b->setToolTip(t.tip);
        b->setEnabled(t.available);
        m_tools->addButton(b, t.id);
        v->addWidget(b);
    }
    connect(m_tools, &QButtonGroup::idClicked, this, [this](int id) { setTool(Tool(id)); });
    v->addStretch(1);
    return strip;
}

QWidget *KisSelectAndMaskDialog::buildProperties()
{
    QWidget *panel = new QWidget;
    panel->setFixedWidth(300);
    QVBoxLayout *pv = new QVBoxLayout(panel);
    pv->setContentsMargins(0, 0, 0, 0);
    pv->setSpacing(0);
    QLabel *title = new QLabel(i18n("Properties"));
    title->setContentsMargins(10, 5, 10, 5);
    pv->addWidget(title);
    pv->addWidget(hLine());

    QWidget *inner = new QWidget;
    QVBoxLayout *iv = new QVBoxLayout(inner);
    iv->setContentsMargins(10, 4, 10, 4);
    iv->setSpacing(0);

    // View Mode
    QWidget *vmBody = new QWidget;
    QVBoxLayout *vmb = new QVBoxLayout(vmBody);
    vmb->setContentsMargins(0, 0, 0, 0);
    QGridLayout *vg = new QGridLayout;
    vg->addWidget(new QLabel(i18n("View:")), 0, 0, Qt::AlignTop);
    m_viewButton = new QToolButton;
    m_viewButton->setIconSize(QSize(56, 40));
    m_viewButton->setPopupMode(QToolButton::InstantPopup);
    QMenu *viewMenu = new QMenu(m_viewButton);
    QListWidget *viewList = new QListWidget;
    viewList->setIconSize(QSize(56, 40));
    viewList->setFrameShape(QFrame::NoFrame);
    viewList->setFixedSize(230, ViewModeCount * 46 + 4);
    QWidgetAction *viewAction = new QWidgetAction(viewMenu);
    viewAction->setDefaultWidget(viewList);
    viewMenu->addAction(viewAction);
    connect(viewMenu, &QMenu::aboutToShow, this, [this, viewList]() {
        viewList->clear();
        const QImage g = m_guide.scaled(56, 40, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        const QImage m = m_refined.scaled(56, 40, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        for (int i = 0; i < ViewModeCount; ++i) {
            QImage thumb = composeView(g, m, i, i == MarchingAnts || i == BlackAndWhite ? 0 : 50, m_overlayColorValue);
            QListWidgetItem *it = new QListWidgetItem(QIcon(QPixmap::fromImage(thumb)), viewName(i));
            viewList->addItem(it);
            if (i == m_view) viewList->setCurrentItem(it);
        }
    });
    connect(viewList, &QListWidget::itemClicked, this, [this, viewList, viewMenu](QListWidgetItem *it) {
        setViewMode(ViewMode(viewList->row(it)));
        viewMenu->hide();
    });
    m_viewButton->setMenu(viewMenu);
    vg->addWidget(m_viewButton, 0, 1, Qt::AlignTop);
    QVBoxLayout *checks = new QVBoxLayout;
    checks->setSpacing(2);
    m_showEdge = new QCheckBox(i18n("Show Edge (J)"));
    m_showOriginal = new QCheckBox(i18n("Show Original (P)"));
    m_highQuality = new QCheckBox(i18n("High Quality Preview"));
    checks->addWidget(m_showEdge);
    checks->addWidget(m_showOriginal);
    checks->addWidget(m_highQuality);
    vg->addLayout(checks, 0, 2);
    vg->setColumnStretch(2, 1);
    vmb->addLayout(vg);
    connect(m_showEdge, &QCheckBox::toggled, this, [this]() { recomposite(); });
    connect(m_showOriginal, &QCheckBox::toggled, this, [this]() { recomposite(); });
    connect(m_highQuality, &QCheckBox::toggled, this, [this]() { loadSource(); });

    m_overlayColorRow = new QWidget;
    QHBoxLayout *oc = new QHBoxLayout(m_overlayColorRow);
    oc->setContentsMargins(0, 2, 0, 2);
    oc->addWidget(new QLabel(i18n("Color:")));
    m_overlayColor = new QToolButton;
    m_overlayColor->setFixedSize(40, 20);
    connect(m_overlayColor, &QToolButton::clicked, this, [this]() {
        const QColor c = QColorDialog::getColor(m_overlayColorValue, this, i18n("Overlay Color"));
        if (!c.isValid()) return;
        m_overlayColorValue = c;
        updateViewControls();
        recomposite();
    });
    oc->addWidget(m_overlayColor);
    oc->addStretch(1);
    vmb->addWidget(m_overlayColorRow);
    m_viewAmount = addSlider(vmBody, i18n("Transparency"), 0, 100, 0, QStringLiteral("%"), 50);
    connect(m_viewAmount->spin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double v) {
        m_viewAmounts[m_view] = int(v);
        if (m_view == OnBlack || m_view == OnWhite) m_viewAmounts[OnBlack] = m_viewAmounts[OnWhite] = int(v);
        recomposite();
    });
    vmb->addWidget(m_viewAmount->widget);
    iv->addWidget(section(i18n("View Mode"), vmBody));

    // Edge Detection
    QWidget *ed = new QWidget;
    QVBoxLayout *edl = new QVBoxLayout(ed);
    edl->setContentsMargins(0, 0, 0, 0);
    m_radius = addSlider(ed, i18n("Radius"), 0, 250, 0, i18n(" px"), 0);
    edl->addWidget(m_radius->widget);
    m_smartRadius = new QCheckBox(i18n("Smart Radius"));
    edl->addWidget(m_smartRadius);
    iv->addWidget(section(i18n("Edge Detection"), ed));

    // Global Refinements
    QWidget *gr = new QWidget;
    QVBoxLayout *grl = new QVBoxLayout(gr);
    grl->setContentsMargins(0, 0, 0, 0);
    m_smooth = addSlider(gr, i18n("Smooth"), 0, 100, 0, QString(), 0);
    m_feather = addSlider(gr, i18n("Feather"), 0, 250, 1, i18n(" px"), 0);
    m_contrast = addSlider(gr, i18n("Contrast"), 0, 100, 0, QStringLiteral("%"), 0);
    m_shiftEdge = addSlider(gr, i18n("Shift Edge"), -100, 100, 0, QStringLiteral("%"), 0);
    for (SliderField *f : {m_smooth, m_feather, m_contrast, m_shiftEdge}) grl->addWidget(f->widget);
    QHBoxLayout *gb = new QHBoxLayout;
    gb->addStretch(1);
    QPushButton *clear = new QPushButton(i18n("Clear Selection"));
    QPushButton *invert = new QPushButton(i18n("Invert"));
    clear->setAutoDefault(false);
    invert->setAutoDefault(false);
    connect(clear, &QPushButton::clicked, this, [this]() { Edit e; e.kind = Edit::Clear; addEdit(e); });
    connect(invert, &QPushButton::clicked, this, [this]() { Edit e; e.kind = Edit::Invert; addEdit(e); });
    gb->addWidget(clear);
    gb->addWidget(invert);
    grl->addLayout(gb);
    iv->addWidget(section(i18n("Global Refinements"), gr));

    // Output Settings
    QWidget *os = new QWidget;
    QVBoxLayout *osl = new QVBoxLayout(os);
    osl->setContentsMargins(0, 0, 0, 0);
    m_decontaminate = new QCheckBox(i18n("Decontaminate Colors"));
    osl->addWidget(m_decontaminate);
    m_amount = addSlider(os, i18n("Amount"), 0, 100, 0, QStringLiteral("%"), 100);
    osl->addWidget(m_amount->widget);
    QHBoxLayout *ot = new QHBoxLayout;
    ot->addWidget(new QLabel(i18n("Output To:")));
    m_output = new QComboBox;
    m_output->addItem(i18n("Selection"));
    m_output->addItem(i18n("Layer Mask"));
    m_output->addItem(i18n("New Layer"));
    m_output->addItem(i18n("New Layer with Layer Mask"));
    m_output->addItem(i18n("New Document"));
    m_output->addItem(i18n("New Document with Layer Mask"));
    ot->addWidget(m_output, 1);
    osl->addLayout(ot);
    connect(m_decontaminate, &QCheckBox::toggled, this, [this]() { updateOutputItems(); });
    iv->addWidget(section(i18n("Output Settings"), os));
    iv->addStretch(1);
    pv->addWidget(inner, 1);

    for (SliderField *f : {m_radius, m_smooth, m_feather, m_contrast, m_shiftEdge}) {
        connect(f->spin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this]() { scheduleRefine(); });
    }
    connect(m_smartRadius, &QCheckBox::toggled, this, [this]() { scheduleRefine(); });

    // footer: reset, Remember Settings, Cancel / OK
    QWidget *foot = new QWidget;
    QGridLayout *fg = new QGridLayout(foot);
    fg->setContentsMargins(10, 6, 10, 10);
    QToolButton *reset = new QToolButton;
    reset->setText(QString::fromUtf8("↺"));
    reset->setToolTip(i18n("Reset the Workspace"));
    reset->setAutoRaise(true);
    connect(reset, &QToolButton::clicked, this, [this]() { resetWorkspace(); });
    fg->addWidget(reset, 0, 0);
    m_remember = new QCheckBox(i18n("Remember Settings"));
    fg->addWidget(m_remember, 0, 1, 1, 3);
    QPushButton *cancel = new QPushButton(i18n("Cancel"));
    QPushButton *ok = new QPushButton(i18n("OK"));
    ok->setDefault(true);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(ok, &QPushButton::clicked, this, &QDialog::accept);
    fg->setColumnStretch(1, 1);
    fg->addWidget(cancel, 1, 2);
    fg->addWidget(ok, 1, 3);
    pv->addWidget(foot);
    return panel;
}

void KisSelectAndMaskDialog::applySettingsToWidgets(const Settings &s)
{
    m_radius->setValue(s.params.radius);
    m_smartRadius->setChecked(s.params.smartRadius);
    m_smooth->setValue(s.params.smooth);
    m_feather->setValue(s.params.feather);
    m_contrast->setValue(s.params.contrast);
    m_shiftEdge->setValue(s.params.shiftEdge);
    m_decontaminate->setChecked(s.params.decontaminate);
    m_amount->setValue(s.params.amount);
    {
        const QSignalBlocker b1(m_highQuality), b2(m_sampleAll);
        m_highQuality->setChecked(s.highQuality);
        m_sampleAll->setChecked(s.sampleAllLayers);
    }
    m_size->setValue(s.brushSize);
    m_remember->setChecked(s.remember);
    updateOutputItems();
    m_output->setCurrentIndex(s.output);
    if (!m_output->model()->index(s.output, 0).flags().testFlag(Qt::ItemIsEnabled)) {
        m_output->setCurrentIndex(OutNewLayerWithMask);
    }
    m_view = s.view;
    updateViewControls();
}

void KisSelectAndMaskDialog::loadSource()
{
    const int maxDim = m_highQuality && m_highQuality->isChecked() ? PreviewMaxDimHQ : PreviewMaxDim;
    const QSize full = m_source.imageSize;
    m_scale = qMin<qreal>(1.0, qreal(maxDim) / qMax(1, qMax(full.width(), full.height())));
    m_guide = m_source.guide ? m_source.guide(maxDim, m_sampleAll && m_sampleAll->isChecked()) : QImage();
    m_baseMask = m_source.mask ? m_source.mask(maxDim) : QImage();
    if (m_baseMask.isNull()) {
        m_baseMask = QImage(m_guide.size(), QImage::Format_Grayscale8);
        m_baseMask.fill(0);
    }
    if (m_guide.size() != m_baseMask.size()) m_guide = m_guide.scaled(m_baseMask.size());
    refineNow();
}

void KisSelectAndMaskDialog::addEdit(const Edit &edit)
{
    m_edits << edit;
    scheduleRefine();
}

void KisSelectAndMaskDialog::scheduleRefine()
{
    m_refineTimer->start();
}

Params KisSelectAndMaskDialog::readParams() const
{
    Params p;
    p.radius = m_radius->value();
    p.smartRadius = m_smartRadius->isChecked();
    p.smooth = m_smooth->value();
    p.feather = m_feather->value();
    p.contrast = m_contrast->value();
    p.shiftEdge = m_shiftEdge->value();
    p.decontaminate = m_decontaminate->isChecked();
    p.amount = m_amount->value();
    return p;
}

void KisSelectAndMaskDialog::refineNow()
{
    if (m_baseMask.isNull()) return;
    QApplication::setOverrideCursor(Qt::BusyCursor);
    m_editedMask = m_baseMask.copy();
    m_area = QImage();
    KisSelectAndMaskRefiner::applyEdits(m_editedMask, m_area, m_edits, m_scale, m_guide);
    bool anyArea = false;
    for (int y = 0; y < m_area.height() && !anyArea; ++y) {
        const uchar *r = m_area.constScanLine(y);
        for (int x = 0; x < m_area.width(); ++x) if (r[x]) { anyArea = true; break; }
    }
    m_refined = KisSelectAndMaskRefiner::refine(m_guide, m_editedMask, anyArea ? m_area : QImage(),
                                                readParams().scaled(m_scale), &m_band);
    QApplication::restoreOverrideCursor();
    recomposite();
}

void KisSelectAndMaskDialog::recomposite()
{
    if (!m_canvas || m_refined.isNull()) return;
    QImage mask = m_showOriginal->isChecked() ? m_baseMask : m_refined;
    if (m_showEdge->isChecked() && !m_band.isNull()) {
        // only the refinement area shows
        mask = mask.copy();
        for (int y = 0; y < mask.height(); ++y) {
            uchar *m = mask.scanLine(y);
            const uchar *b = m_band.constScanLine(y);
            for (int x = 0; x < mask.width(); ++x) m[x] = uchar(m[x] * b[x] / 255);
        }
    }
    if (m_viewsOff) {
        m_canvas->setComposite(m_guide.convertToFormat(QImage::Format_RGB32), QImage());
        return;
    }
    const QImage img = composeView(m_guide, mask, m_view, m_viewAmounts[m_view], m_overlayColorValue);
    m_canvas->setComposite(img, m_view == MarchingAnts ? mask : QImage());
    if (m_viewButton) {
        const QImage g = m_guide.scaled(56, 40, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        const QImage m = mask.scaled(56, 40, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        m_viewButton->setIcon(QIcon(QPixmap::fromImage(composeView(g, m, m_view, 50, m_overlayColorValue))));
    }
}

void KisSelectAndMaskDialog::setViewMode(ViewMode mode)
{
    m_view = mode;
    m_viewsOff = false;
    updateViewControls();
    recomposite();
}

void KisSelectAndMaskDialog::updateViewControls()
{
    if (!m_viewAmount) return;
    const bool hasAmount = m_view != MarchingAnts && m_view != BlackAndWhite;
    m_viewAmount->widget->setVisible(hasAmount);
    m_viewAmount->label->setText(m_view == OnionSkin || m_view == OnLayers ? i18n("Transparency") : i18n("Opacity"));
    {
        const QSignalBlocker b(m_viewAmount->spin);
        m_viewAmount->setValue(m_viewAmounts[m_view]);
        m_viewAmount->slider->setValue(m_viewAmounts[m_view]);
    }
    m_overlayColorRow->setVisible(m_view == Overlay);
    QPixmap swatch(36, 16);
    swatch.fill(m_overlayColorValue);
    m_overlayColor->setIcon(QIcon(swatch));
    m_overlayColor->setIconSize(swatch.size());
    m_viewButton->setToolTip(viewName(m_view));
}

void KisSelectAndMaskDialog::updateOutputItems()
{
    // colour decontamination changes pixels, so it needs a new layer or document
    QStandardItemModel *model = qobject_cast<QStandardItemModel *>(m_output->model());
    if (!model) return;
    const bool deco = m_decontaminate->isChecked();
    model->item(OutSelection)->setEnabled(!deco);
    model->item(OutLayerMask)->setEnabled(!deco);
    m_amount->setEnabled(deco);
    if (deco && m_output->currentIndex() <= OutLayerMask) m_output->setCurrentIndex(OutNewLayerWithMask);
}

void KisSelectAndMaskDialog::setTool(Tool tool)
{
    m_tool = tool;
    if (QAbstractButton *b = m_tools->button(tool)) {
        b->setChecked(true);
        m_toolIcon->setIcon(b->icon());
        m_toolIcon->setToolTip(b->toolTip());
    }
    const bool brush = tool == RefineEdgeBrush || tool == Brush || tool == QuickSelection;
    m_addMode->setVisible(brush || tool == Lasso || tool == ObjectSelection);
    m_subMode->setVisible(brush || tool == Lasso || tool == ObjectSelection);
    m_sizeBox->setVisible(brush);
    if (m_canvas) m_canvas->updateCursor();
}

bool KisSelectAndMaskDialog::subtracting() const
{
    return m_subMode->isChecked() != m_altHeld;
}

void KisSelectAndMaskDialog::resetWorkspace()
{
    m_edits.clear();
    applySettingsToWidgets(m_initial);
    m_canvas->fitOnScreen();
    loadSource();
}

void KisSelectAndMaskDialog::keyPressEvent(QKeyEvent *e)
{
    QWidget *focus = QApplication::focusWidget();
    const bool typing = focus && (qobject_cast<QLineEdit *>(focus) || qobject_cast<QAbstractSpinBox *>(focus));
    if (e->key() == Qt::Key_Escape) {
        reject();
        return;
    }
    if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) {
        accept();
        return;
    }
    if (typing) {
        QDialog::keyPressEvent(e);
        return;
    }
    const Qt::KeyboardModifiers mods = e->modifiers() & ~Qt::KeypadModifier;
    if (e->key() == Qt::Key_Alt) {
        m_altHeld = true;
        m_canvas->update();
        return;
    }
    if (e->key() == Qt::Key_Space && !e->isAutoRepeat()) {
        m_canvas->setSpaceHeld(true);
        return;
    }
    if (mods & Qt::ControlModifier) {
        if (e->key() == Qt::Key_0) { m_canvas->fitOnScreen(); return; }
        if (e->key() == Qt::Key_1) { m_canvas->zoomAt(m_canvas->rect().center(), 1.0 / m_canvas->effectiveZoom() / m_scale); return; }
        if (e->key() == Qt::Key_Plus || e->key() == Qt::Key_Equal) { m_canvas->zoomAt(m_canvas->rect().center(), 1.5); return; }
        if (e->key() == Qt::Key_Minus) { m_canvas->zoomAt(m_canvas->rect().center(), 1 / 1.5); return; }
        if (e->key() == Qt::Key_Z) {
            if (!m_edits.isEmpty()) { m_edits.removeLast(); scheduleRefine(); }
            return;
        }
        QDialog::keyPressEvent(e);
        return;
    }
    switch (e->key()) {
    case Qt::Key_O: setViewMode(OnionSkin); return;
    case Qt::Key_M: setViewMode(MarchingAnts); return;
    case Qt::Key_V: setViewMode(Overlay); return;
    case Qt::Key_A: setViewMode(OnBlack); return;
    case Qt::Key_T: setViewMode(OnWhite); return;
    case Qt::Key_K: setViewMode(BlackAndWhite); return;
    case Qt::Key_Y: setViewMode(OnLayers); return;
    case Qt::Key_F: setViewMode(ViewMode((m_view + 1) % ViewModeCount)); return;
    case Qt::Key_X: m_viewsOff = !m_viewsOff; recomposite(); return;
    case Qt::Key_J: m_showEdge->toggle(); return;
    case Qt::Key_P: m_showOriginal->toggle(); return;
    case Qt::Key_R: setTool(RefineEdgeBrush); return;
    case Qt::Key_B: setTool(Brush); return;
    case Qt::Key_L: setTool(Lasso); return;
    // W picks Quick Selection; Shift+W steps to Object Selection and back
    case Qt::Key_W:
        setTool((mods & Qt::ShiftModifier) && m_tool == QuickSelection ? ObjectSelection : QuickSelection);
        return;
    case Qt::Key_H: setTool(Hand); return;
    case Qt::Key_Z: setTool(Zoom); return;
    case Qt::Key_BracketLeft: m_size->setValue(m_size->value() - qMax(1, m_size->value() / 10)); m_canvas->update(); return;
    case Qt::Key_BracketRight: m_size->setValue(m_size->value() + qMax(1, m_size->value() / 10)); m_canvas->update(); return;
    default: break;
    }
    QDialog::keyPressEvent(e);
}

void KisSelectAndMaskDialog::keyReleaseEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Alt) {
        m_altHeld = false;
        m_canvas->update();
        return;
    }
    if (e->key() == Qt::Key_Space && !e->isAutoRepeat()) {
        m_canvas->setSpaceHeld(false);
        return;
    }
    QDialog::keyReleaseEvent(e);
}

KisSelectAndMaskDialog::Settings KisSelectAndMaskDialog::settings() const
{
    Settings s = m_initial;
    s.params = readParams();
    s.view = m_view;
    s.onionTransparency = m_viewAmounts[OnionSkin];
    s.overlayOpacity = m_viewAmounts[Overlay];
    s.blackWhiteOpacity = m_viewAmounts[OnBlack];
    s.layersTransparency = m_viewAmounts[OnLayers];
    s.overlayColor = m_overlayColorValue;
    s.highQuality = m_highQuality->isChecked();
    s.sampleAllLayers = m_sampleAll->isChecked();
    s.output = Output(m_output->currentIndex());
    s.remember = m_remember->isChecked();
    s.brushSize = m_size->value();
    return s;
}
