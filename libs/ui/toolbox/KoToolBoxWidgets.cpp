/*
 * SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */
#include "KoToolBoxWidgets_p.h"

#include <QContextMenuEvent>
#include <QHelpEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QStyleOptionToolButton>
#include <QStylePainter>
#include <QTimer>
#include <QToolTip>

#include <klocalizedstring.h>
#include <KoIcon.h>

namespace
{
const qreal SWATCH_SIZE = 0.64; // each square covers this much of the widget
const int HOLD_DELAY_MS = 300;

void drawSwatch(QPainter &p, const QRectF &r, const QColor &fill, const QPalette &pal, bool enabled)
{
    p.setPen(Qt::NoPen);
    p.setBrush(enabled ? fill : pal.color(QPalette::Button));
    p.drawRect(r);
    // dark outer line and a light inner line, readable on any color
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(pal.color(QPalette::Shadow), 1));
    p.drawRect(r.adjusted(0.5, 0.5, -0.5, -0.5));
    p.setPen(QPen(QColor(255, 255, 255, 140), 1));
    p.drawRect(r.adjusted(1.5, 1.5, -1.5, -1.5));
}
}

// ---------------------------------------------------------------------------
// KoToolBoxColorSwatch

KoToolBoxColorSwatch::KoToolBoxColorSwatch(const KoColor &fg, const KoColor &bg,
                                           const KoColorDisplayRendererInterface *displayRenderer,
                                           QWidget *parent, QWidget *dialogParent)
    : KoDualColorButton(fg, bg, displayRenderer, parent, dialogParent)
{
    setPopDialog(true);
}

void KoToolBoxColorSwatch::setShortcutTexts(const QString &swap, const QString &reset)
{
    m_swapShortcut = swap;
    m_resetShortcut = reset;
}

QSize KoToolBoxColorSwatch::sizeHint() const
{
    return QSize(32, 32);
}

void KoToolBoxColorSwatch::metrics(QRect &foregroundRect, QRect &backgroundRect)
{
    // KoDualColorButton's mouse handling treats the area right of the
    // foreground square as "swap" and the area left of the background
    // square as "reset", so the two corners work with any proportions.
    const int w = qRound(width() * SWATCH_SIZE);
    const int h = qRound(height() * SWATCH_SIZE);
    foregroundRect = QRect(0, 0, w, h);
    backgroundRect = QRect(width() - w, height() - h, w, h);
}

void KoToolBoxColorSwatch::paintEvent(QPaintEvent *)
{
    QRect fgRect, bgRect;
    metrics(fgRect, bgRect);

    QPainter p(this);
    const QPalette pal = palette();
    const QColor fg = getColorFromDisplayRenderer(foregroundColor());
    const QColor bg = getColorFromDisplayRenderer(backgroundColor());

    drawSwatch(p, bgRect, bg, pal, isEnabled());
    drawSwatch(p, fgRect, fg, pal, isEnabled());

    p.setRenderHint(QPainter::Antialiasing, true);
    const QColor ink = pal.color(isEnabled() ? QPalette::Active : QPalette::Disabled, QPalette::WindowText);

    const QIcon swapIcon = kisIcon("toolbox_swap_colors");
    const QIcon defaultIcon = kisIcon("toolbox_default_colors");
    if (!swapIcon.isNull() && !defaultIcon.isNull()) {
        const QRect swapZone(fgRect.right() + 1, 0, width() - fgRect.right() - 1, bgRect.top());
        const QRect resetZone(0, fgRect.bottom() + 1, bgRect.left(), height() - fgRect.bottom() - 1);
        const QIcon::Mode mode = isEnabled() ? QIcon::Normal : QIcon::Disabled;
        swapIcon.paint(&p, swapZone, Qt::AlignCenter, mode);
        defaultIcon.paint(&p, resetZone, Qt::AlignCenter, mode);
        return;
    }

    // swap arrow: a quarter circle with a head on each end, top-right corner
    {
        const QRectF zone(fgRect.right() + 1, 0, width() - fgRect.right() - 1, bgRect.top());
        const qreal s = qMin(zone.width(), zone.height()) * 0.8;
        const QRectF box(zone.center().x() - s / 2, zone.center().y() - s / 2, s, s);
        const qreal head = qMax<qreal>(2.0, s * 0.32);
        QPen pen(ink, qMax<qreal>(1.0, s / 9.0));
        pen.setCapStyle(Qt::FlatCap);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        // arc from the left edge to the bottom edge, bulging to the top-right
        const QRectF arcRect(box.left() - box.width() + head, box.top() + head * 0.5,
                             (box.width() - head) * 2, (box.height() - head) * 2);
        p.drawArc(arcRect, 0 * 16, 90 * 16);
        p.setPen(Qt::NoPen);
        p.setBrush(ink);
        const QPointF leftEnd(arcRect.center().x(), arcRect.top());
        const QPointF bottomEnd(arcRect.right(), arcRect.center().y());
        QPainterPath heads;
        heads.moveTo(leftEnd.x() - head, leftEnd.y());
        heads.lineTo(leftEnd.x(), leftEnd.y() - head * 0.6);
        heads.lineTo(leftEnd.x(), leftEnd.y() + head * 0.6);
        heads.closeSubpath();
        heads.moveTo(bottomEnd.x(), bottomEnd.y() + head);
        heads.lineTo(bottomEnd.x() - head * 0.6, bottomEnd.y());
        heads.lineTo(bottomEnd.x() + head * 0.6, bottomEnd.y());
        heads.closeSubpath();
        p.drawPath(heads);
    }

    // default colors: small black square over a small white one, bottom-left
    {
        p.setRenderHint(QPainter::Antialiasing, false);
        const QRectF zone(0, fgRect.bottom() + 1, bgRect.left(), height() - fgRect.bottom() - 1);
        const qreal s = qMax<qreal>(3.0, qMin(zone.width(), zone.height()) * 0.55);
        const QRectF black(zone.left() + 1, zone.top() + 1, s, s);
        const QRectF white(black.translated(s * 0.5, s * 0.5));
        p.setPen(QPen(pal.color(QPalette::Shadow), 1));
        p.setBrush(Qt::white);
        p.drawRect(white);
        p.setBrush(Qt::black);
        p.drawRect(black);
    }
}

bool KoToolBoxColorSwatch::event(QEvent *e)
{
    if (e->type() == QEvent::ToolTip) {
        QHelpEvent *help = static_cast<QHelpEvent *>(e);
        QRect fgRect, bgRect;
        metrics(fgRect, bgRect);
        const QPoint pos = help->pos();
        QString text;
        if (fgRect.contains(pos)) {
            text = i18n("Set foreground color");
        } else if (bgRect.contains(pos)) {
            text = i18n("Set background color");
        } else if (pos.x() > fgRect.right()) {
            text = m_swapShortcut.isEmpty()
                ? i18n("Switch Foreground and Background Colors")
                : i18n("Switch Foreground and Background Colors (%1)", m_swapShortcut);
        } else {
            text = m_resetShortcut.isEmpty()
                ? i18n("Default Foreground and Background Colors")
                : i18n("Default Foreground and Background Colors (%1)", m_resetShortcut);
        }
        QToolTip::showText(help->globalPos(), text, this);
        return true;
    }
    return KoDualColorButton::event(e);
}

// ---------------------------------------------------------------------------
// KoToolBoxGlyphButton

KoToolBoxGlyphButton::KoToolBoxGlyphButton(Glyph glyph, QWidget *parent)
    : QToolButton(parent)
    , m_glyph(glyph)
    , m_holdTimer(new QTimer(this))
{
    setAutoRaise(true);
    setFocusPolicy(Qt::NoFocus);
    m_holdTimer->setSingleShot(true);
    m_holdTimer->setInterval(HOLD_DELAY_MS);
    connect(m_holdTimer, &QTimer::timeout, this, [this]() {
        if (isDown()) {
            m_flyoutShown = true;
            setDown(false);
            showFlyout();
        }
    });
}

void KoToolBoxGlyphButton::setGlyph(Glyph glyph)
{
    m_glyph = glyph;
    update();
}

void KoToolBoxGlyphButton::setFlyout(QMenu *menu)
{
    m_flyout = menu;
}

void KoToolBoxGlyphButton::paintGlyph(QPainter &p, Glyph glyph, const QRectF &r, const QColor &color, bool active)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    const qreal lw = qMax<qreal>(1.0, r.width() / 14.0);
    QPen pen(color, lw);
    pen.setJoinStyle(Qt::MiterJoin);
    const qreal h = lw / 2;

    switch (glyph) {
    case QuickMask: {
        // a framed rectangle with a circle in it; the circle fills in while
        // the mask is being edited
        const QRectF frame(r.left() + h, r.top() + r.height() * 0.14 + h,
                           r.width() - lw, r.height() * 0.72 - lw);
        p.setPen(pen);
        p.setBrush(active ? QBrush(color) : Qt::NoBrush);
        p.drawRect(frame);
        const qreal d = frame.height() * 0.62;
        const QRectF circle(frame.center().x() - d / 2, frame.center().y() - d / 2, d, d);
        if (active) {
            p.setPen(Qt::NoPen);
            p.setCompositionMode(QPainter::CompositionMode_Clear);
            p.setBrush(Qt::black);
            p.drawEllipse(circle);
        } else {
            p.setBrush(QBrush(color));
            p.setPen(Qt::NoPen);
            p.drawEllipse(circle);
        }
        break;
    }
    case ScreenStandard:
    case ScreenFullWithMenu:
    case ScreenFull: {
        // a monitor: screen, short neck and a foot
        const QRectF screen(r.left() + h, r.top() + r.height() * 0.1 + h,
                            r.width() - lw, r.height() * 0.62 - lw);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        p.drawRect(screen);
        p.drawLine(QPointF(r.center().x(), screen.bottom() + h), QPointF(r.center().x(), r.bottom() - r.height() * 0.12));
        p.drawLine(QPointF(r.left() + r.width() * 0.28, r.bottom() - r.height() * 0.1),
                   QPointF(r.right() - r.width() * 0.28, r.bottom() - r.height() * 0.1));
        const QRectF inner = screen.adjusted(lw * 1.5, lw * 1.5, -lw * 1.5, -lw * 1.5);
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        if (glyph == ScreenStandard) {
            // a small window inside the screen
            p.drawRect(QRectF(inner.left(), inner.top(), inner.width() * 0.62, inner.height() * 0.62));
        } else if (glyph == ScreenFullWithMenu) {
            // a menu bar across the top of a full screen
            p.drawRect(QRectF(inner.left(), inner.top(), inner.width(), qMax(lw, inner.height() * 0.28)));
        } else {
            p.drawRect(inner);
        }
        break;
    }
    }
    p.restore();
}

QIcon KoToolBoxGlyphButton::glyphIcon(Glyph glyph, const QColor &color, int size)
{
    QIcon icon;
    for (int scale = 1; scale <= 2; ++scale) {
        QPixmap pm(size * scale, size * scale);
        pm.setDevicePixelRatio(scale);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        paintGlyph(p, glyph, QRectF(0, 0, size, size), color, false);
        p.end();
        icon.addPixmap(pm);
    }
    return icon;
}

void KoToolBoxGlyphButton::paintEvent(QPaintEvent *)
{
    QStylePainter p(this);
    QStyleOptionToolButton opt;
    initStyleOption(&opt);
    opt.icon = QIcon();
    opt.text.clear();
    p.drawComplexControl(QStyle::CC_ToolButton, opt);

    const QSize is = iconSize();
    const QRectF r(QPointF((width() - is.width()) / 2.0, (height() - is.height()) / 2.0), QSizeF(is));
    const QColor color = palette().color(isEnabled() ? QPalette::Active : QPalette::Disabled, QPalette::ButtonText);

    // prefer the icon set's control icons; the painted glyphs are a fallback
    const QIcon icon = kisIcon(m_glyph == QuickMask ? QLatin1String("toolbox_quick_mask")
                                                    : QLatin1String("toolbox_screen_mode"));
    if (!icon.isNull()) {
        icon.paint(&p, r.toRect(), Qt::AlignCenter, isEnabled() ? QIcon::Normal : QIcon::Disabled);
    } else {
    // draw into a layer so the quick mask "cut out" circle stays transparent
    QPixmap layer(is * devicePixelRatioF());
    layer.setDevicePixelRatio(devicePixelRatioF());
    layer.fill(Qt::transparent);
    {
        QPainter lp(&layer);
        paintGlyph(lp, m_glyph, QRectF(QPointF(0, 0), QSizeF(is)), color, isChecked());
    }
    p.drawPixmap(r.topLeft(), layer);
    }

    if (m_flyout) {
        // same corner triangle as the tool groups
        const qreal s = qMax<qreal>(3.0, is.width() / 4.0);
        QPainterPath path;
        const QPointF corner(width() - 2.0, height() - 2.0);
        path.moveTo(corner);
        path.lineTo(corner.x() - s, corner.y());
        path.lineTo(corner.x(), corner.y() - s);
        path.closeSubpath();
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(Qt::NoPen);
        QColor c = color;
        c.setAlpha(220);
        p.setBrush(c);
        p.drawPath(path);
    }
}

void KoToolBoxGlyphButton::mousePressEvent(QMouseEvent *event)
{
    m_flyoutShown = false;
    if (m_flyout && event->button() == Qt::RightButton) {
        m_flyoutShown = true;
        event->accept();
        showFlyout();
        return;
    }
    if (m_flyout && event->button() == Qt::LeftButton) {
        m_holdTimer->start();
    }
    QToolButton::mousePressEvent(event);
}

void KoToolBoxGlyphButton::mouseReleaseEvent(QMouseEvent *event)
{
    m_holdTimer->stop();
    if (m_flyoutShown) {
        m_flyoutShown = false;
        setDown(false);
        event->accept();
        return;
    }
    QToolButton::mouseReleaseEvent(event);
}

void KoToolBoxGlyphButton::contextMenuEvent(QContextMenuEvent *event)
{
    if (m_flyout) {
        if (event->reason() != QContextMenuEvent::Mouse) {
            showFlyout();
        }
        event->accept();
        return;
    }
    QToolButton::contextMenuEvent(event);
}

void KoToolBoxGlyphButton::showFlyout()
{
    if (!m_flyout) {
        return;
    }
    const QSize menuSize = m_flyout->sizeHint();
    QPoint pos = mapToGlobal(QPoint(width(), 0));
    QScreen *s = screen();
    if (s && pos.x() + menuSize.width() > s->availableGeometry().right()) {
        pos = mapToGlobal(QPoint(-menuSize.width(), 0));
    }
    m_flyout->popup(pos);
}
