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
#include <QtMath>
#include <QScreen>
#include <QStyleOptionToolButton>
#include <QStylePainter>
#include <QTimer>
#include <QToolTip>

#include <klocalizedstring.h>
#include <KoIcon.h>

namespace
{
// two-column (corner) layout, as fractions of the square's side: the
// background square is shifted by CORNER_OFFSET, the default/swap icons are
// CORNER_ICON wide and sit over the free corners, a little outside the
// squares, as in the classic desktop editor
const qreal CORNER_OFFSET = 0.72;
const qreal CORNER_ICON = 0.62;
const qreal CORNER_MARGIN = 0.30;   // room each side for the icons
const qreal CORNER_TOP = 0.18;      // room above for the swap icon
// stacked layout (one-column toolbox), as fractions of the widget width
const qreal STACK_STRIP = 0.34;  // row of the small default/swap icons
const qreal STACK_SIDE = 0.54;   // side of each color square
const qreal STACK_OFFSET = 0.30; // how far the background square is shifted
const int HOLD_DELAY_MS = 300;

void drawSwatch(QPainter &p, const QRectF &r, const QColor &fill, const QPalette &pal, bool enabled)
{
    // dark outer line, a white ring, then the color, readable on any color
    const qreal ring = qMax<qreal>(1.0, qRound(r.width() / 16.0));
    p.setPen(Qt::NoPen);
    p.setBrush(pal.color(QPalette::Shadow));
    p.drawRect(r);
    p.setBrush(Qt::white);
    p.drawRect(r.adjusted(1, 1, -1, -1));
    p.setBrush(enabled ? fill : pal.color(QPalette::Button));
    p.drawRect(r.adjusted(1 + ring, 1 + ring, -1 - ring, -1 - ring));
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

bool KoToolBoxColorSwatch::stackedLayout() const
{
    // In a tall slot (the one-column toolbox) the small default and swap
    // icons sit in their own row above the two squares, as in the 2019-era
    // desktop editor. In a square slot they go in the free corners.
    return height() >= width() * 1.05;
}

void KoToolBoxColorSwatch::stackedGeometry(QRect &fg, QRect &bg, QRect &resetZone, QRect &swapZone) const
{
    const int w = width();
    const int strip = qRound(w * STACK_STRIP);
    const int side = qRound(w * STACK_SIDE);
    const int offset = qRound(w * STACK_OFFSET);
    const int left = (w - side - offset) / 2;
    fg = QRect(left, strip, side, side);
    bg = QRect(left + offset, strip + offset, side, side);
    const int half = w / 2;
    resetZone = QRect(0, 0, half, strip);
    swapZone = QRect(half, 0, w - half, strip);
}

void KoToolBoxColorSwatch::cornerGeometry(QRect &fg, QRect &bg, QRect &resetZone, QRect &swapZone) const
{
    // fit the squares, the shift and the icon margins in the slot
    const qreal across = 1.0 + CORNER_OFFSET + 2 * CORNER_MARGIN;
    const qreal down = CORNER_TOP + 1.0 + CORNER_OFFSET + CORNER_TOP;
    const int side = qMax(4, qFloor(qMin(width() / across, height() / down)));
    const int offset = qRound(side * CORNER_OFFSET);
    const int left = (width() - side - offset) / 2;
    const int top = (height() - side - offset) / 2;
    fg = QRect(left, top, side, side);
    bg = QRect(left + offset, top + offset, side, side);
    const int icon = qMax(8, qRound(side * CORNER_ICON));
    // swap arrow centered on the background square's right edge, near the
    // top of the foreground square; default colors tucked under the
    // foreground square's left edge, dropping a little below the
    // background square
    swapZone = QRect(bg.right() + 1 - icon / 2 - qRound(side * 0.06), fg.top() - qRound(side * 0.12), icon, icon);
    const int resetIcon = qMax(8, qRound(side * 0.55));
    resetZone = QRect(fg.left() - qRound(side * 0.05), bg.bottom() + 1 - resetIcon + qRound(side * 0.10),
                      resetIcon, resetIcon);
}

void KoToolBoxColorSwatch::iconZones(QRect &resetZone, QRect &swapZone) const
{
    QRect fg, bg;
    if (stackedLayout()) {
        stackedGeometry(fg, bg, resetZone, swapZone);
    } else {
        cornerGeometry(fg, bg, resetZone, swapZone);
    }
}

int KoToolBoxColorSwatch::heightForWidth(int w) const
{
    return qRound(w * (STACK_STRIP + STACK_SIDE + STACK_OFFSET)) + 2;
}

int KoToolBoxColorSwatch::cornerHeightForWidth(int w)
{
    const qreal across = 1.0 + CORNER_OFFSET + 2 * CORNER_MARGIN;
    const qreal down = CORNER_TOP + 1.0 + CORNER_OFFSET + CORNER_TOP;
    return qCeil(w * down / across);
}

int KoToolBoxColorSwatch::cornerWidthForSquare(int side)
{
    return qCeil(side * (1.0 + CORNER_OFFSET + 2 * CORNER_MARGIN));
}

bool KoToolBoxColorSwatch::hasHeightForWidth() const
{
    return true;
}

void KoToolBoxColorSwatch::metrics(QRect &foregroundRect, QRect &backgroundRect)
{
    QRect resetZone, swapZone;
    if (stackedLayout()) {
        stackedGeometry(foregroundRect, backgroundRect, resetZone, swapZone);
    } else {
        cornerGeometry(foregroundRect, backgroundRect, resetZone, swapZone);
    }
}

void KoToolBoxColorSwatch::mousePressEvent(QMouseEvent *event)
{
    m_ignoreClick = false;
    {
        QRect fg, bg, resetZone, swapZone;
        metrics(fg, bg);
        iconZones(resetZone, swapZone);
        const QPoint pos = event->pos();
        if (!fg.contains(pos) && !bg.contains(pos)) {
            // KoDualColorButton decides swap/reset by x alone; route the
            // two icons explicitly and ignore the empty corners.
            event->accept();
            m_ignoreClick = true;
            if (swapZone.contains(pos)) {
                const KoColor oldFg = foregroundColor();
                const KoColor oldBg = backgroundColor();
                setForegroundColor(oldBg);
                setBackgroundColor(oldFg);
                Q_EMIT backgroundColorChanged(oldFg);
                Q_EMIT foregroundColorChanged(oldBg);
            } else if (resetZone.contains(pos)) {
                const KoColor black = KoColor(Qt::black, foregroundColor().colorSpace());
                const KoColor white = KoColor(Qt::white, backgroundColor().colorSpace());
                setForegroundColor(black);
                setBackgroundColor(white);
                Q_EMIT backgroundColorChanged(white);
                Q_EMIT foregroundColorChanged(black);
            }
            update();
            return;
        }
    }
    KoDualColorButton::mousePressEvent(event);
}

void KoToolBoxColorSwatch::mouseMoveEvent(QMouseEvent *event)
{
    if (m_ignoreClick) {
        event->accept();
        return;
    }
    KoDualColorButton::mouseMoveEvent(event);
}

void KoToolBoxColorSwatch::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_ignoreClick) {
        m_ignoreClick = false;
        event->accept();
        return;
    }
    KoDualColorButton::mouseReleaseEvent(event);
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
    const QIcon swapIcon = kisIcon("toolbox_swap_colors");
    const QIcon defaultIcon = kisIcon("toolbox_default_colors");
    const QIcon::Mode mode = isEnabled() ? QIcon::Normal : QIcon::Disabled;

    QRect resetZone, swapZone;
    iconZones(resetZone, swapZone);
    if (stackedLayout()) {
        // small icons in a row above the squares: default colors over the
        // left edge of the foreground square, swap over the right edge of
        // the background square
        const int icon = qMax(8, qRound(resetZone.height() * 0.9));
        const int y = (resetZone.height() - icon) / 2;
        defaultIcon.paint(&p, QRect(fgRect.left() - 1, y, icon, icon), Qt::AlignCenter, mode);
        swapIcon.paint(&p, QRect(bgRect.right() - icon + 2, y, icon, icon), Qt::AlignCenter, mode);
        return;
    }
    swapIcon.paint(&p, swapZone, Qt::AlignCenter, mode);
    defaultIcon.paint(&p, resetZone, Qt::AlignCenter, mode);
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
        } else if (stackedLayout() ? pos.x() >= width() / 2 : pos.x() > fgRect.right()) {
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
