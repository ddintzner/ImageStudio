/*
 * SPDX-FileCopyrightText: 2015 Friedrich W. H. Kossebau <kossebau@kde.org>
 * SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

#include "KoToolBoxButton_p.h"
#include "KoToolBoxLook_p.h"

#include <KoToolManager.h>
#include <KoIcon.h>
#include <klocalizedstring.h>

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QContextMenuEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QProxyStyle>
#include <QScreen>
#include <QStyle>
#include <QStyleOptionMenuItem>
#include <QStyleOptionToolButton>
#include <QStylePainter>
#include <QTimer>

namespace
{
// How long the mouse has to stay down before the flyout opens.
const int HOLD_DELAY_MS = 300;

/**
 * Draws the rows of a tool flyout the way the classic desktop editor does:
 * a small square marks the current tool, then the tool's icon, its name and
 * the letter of its group on the right.
 *
 * The application hides icons in menus and the platform style draws a radio
 * bullet for checkable entries, which left the flyout as "bullet + name".
 * This style paints the rows itself so they look the same on every platform.
 */
class FlyoutMenuStyle : public QProxyStyle
{
public:
    FlyoutMenuStyle()
        : QProxyStyle(nullptr)
    {
    }

    static constexpr int MARKER_COLUMN = 14;
    static constexpr int ICON_SIZE = 16;
    static constexpr int GAP = 8;
    static constexpr int SHORTCUT_GAP = 28;
    static constexpr int VPAD = 4;
    static constexpr int HPAD = 4;

    QSize sizeFromContents(ContentsType type, const QStyleOption *option,
                           const QSize &contentsSize, const QWidget *widget) const override
    {
        const QStyleOptionMenuItem *mi = qstyleoption_cast<const QStyleOptionMenuItem *>(option);
        if (type != CT_MenuItem || !mi || mi->menuItemType == QStyleOptionMenuItem::Separator) {
            return QProxyStyle::sizeFromContents(type, option, contentsSize, widget);
        }
        QString name = mi->text;
        QString key;
        splitText(mi->text, name, key);
        const QFontMetrics fm(mi->font);
        int w = HPAD + MARKER_COLUMN + ICON_SIZE + GAP + fm.horizontalAdvance(name) + HPAD;
        if (!key.isEmpty()) {
            w += SHORTCUT_GAP + fm.horizontalAdvance(key);
        }
        const int h = qMax(ICON_SIZE, fm.height()) + 2 * VPAD;
        return QSize(w, h);
    }

    int pixelMetric(PixelMetric metric, const QStyleOption *option, const QWidget *widget) const override
    {
        if (metric == PM_SmallIconSize && widget && widget->inherits("QMenu")) {
            return ICON_SIZE;
        }
        return QProxyStyle::pixelMetric(metric, option, widget);
    }

    void drawControl(ControlElement element, const QStyleOption *option,
                     QPainter *painter, const QWidget *widget) const override
    {
        const QStyleOptionMenuItem *mi = qstyleoption_cast<const QStyleOptionMenuItem *>(option);
        if (element != CE_MenuItem || !mi || mi->menuItemType == QStyleOptionMenuItem::Separator) {
            QProxyStyle::drawControl(element, option, painter, widget);
            return;
        }

        const bool enabled = mi->state & State_Enabled;
        const bool selected = (mi->state & State_Selected) && enabled;
        const QPalette &pal = mi->palette;
        const QRect r = mi->rect;

        painter->save();
        painter->fillRect(r, selected ? pal.brush(QPalette::Highlight) : pal.brush(QPalette::Window));

        const QColor ink = pal.color(enabled ? QPalette::Active : QPalette::Disabled,
                                     selected ? QPalette::HighlightedText : QPalette::WindowText);

        int x = r.left() + HPAD;
        // current tool marker
        if (mi->checked) {
            const int m = 4;
            const QRect marker(x + (MARKER_COLUMN - m) / 2, r.center().y() - m / 2, m, m);
            painter->fillRect(marker, ink);
        }
        x += MARKER_COLUMN;

        if (!mi->icon.isNull()) {
            const QIcon::Mode mode = !enabled ? QIcon::Disabled : (selected ? QIcon::Selected : QIcon::Normal);
            const QRect iconRect(x, r.center().y() - ICON_SIZE / 2 + (ICON_SIZE % 2 ? 0 : 1) - 1, ICON_SIZE, ICON_SIZE);
            mi->icon.paint(painter, iconRect, Qt::AlignCenter, mode);
        }
        x += ICON_SIZE + GAP;

        QString name;
        QString key;
        splitText(mi->text, name, key);
        painter->setPen(ink);
        painter->setFont(mi->font);
        const QRect textRect(x, r.top(), r.right() - HPAD - x, r.height());
        painter->drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine, name);
        if (!key.isEmpty()) {
            painter->drawText(textRect, Qt::AlignVCenter | Qt::AlignRight | Qt::TextSingleLine, key);
        }
        painter->restore();
    }

private:
    static void splitText(const QString &text, QString &name, QString &key)
    {
        const int tab = text.indexOf(QLatin1Char('\t'));
        name = tab < 0 ? text : text.left(tab);
        key = tab < 0 ? QString() : text.mid(tab + 1);
        name.remove(QLatin1Char('&'));
    }
};

QStyle *flyoutMenuStyle()
{
    static QPointer<QStyle> style;
    if (!style) {
        style = new FlyoutMenuStyle();
        style->setParent(qApp);
    }
    return style;
}
}

void KoToolBoxButton::applyFlyoutStyle(QMenu *menu)
{
    menu->setStyle(flyoutMenuStyle());
    // tool flyouts stay dark with icons, like the classic editor's
    menu->setProperty("isDarkMenu", true);
}

KoToolBoxButton::KoToolBoxButton(QWidget *parent)
    : QToolButton(parent)
    , m_holdTimer(new QTimer(this))
{
    setCheckable(true);
    setAutoRaise(true);
    setFocusPolicy(Qt::NoFocus);

    m_holdTimer->setSingleShot(true);
    m_holdTimer->setInterval(HOLD_DELAY_MS);
    connect(m_holdTimer, SIGNAL(timeout()), SLOT(slotHoldTimeout()));

    connect(this, &QToolButton::clicked, this, [this]() {
        if (m_moreButton) {
            return;
        }
        if (KoToolAction *tool = currentTool()) {
            Q_EMIT toolClicked(tool);
        }
    });
}

void KoToolBoxButton::setTools(const QList<KoToolAction *> &tools)
{
    m_tools = tools;
    if (!containsTool(m_currentId)) {
        m_currentId = m_tools.isEmpty() ? QString() : m_tools.first()->id();
    }
    setCurrentTool(m_currentId);
}

QList<KoToolAction *> KoToolBoxButton::visibleTools() const
{
    QList<KoToolAction *> result;
    Q_FOREACH (KoToolAction *tool, m_tools) {
        if (!m_hidden.contains(tool->id())) {
            result << tool;
        }
    }
    return result;
}

bool KoToolBoxButton::containsTool(const QString &id) const
{
    Q_FOREACH (KoToolAction *tool, m_tools) {
        if (tool->id() == id) {
            return true;
        }
    }
    return false;
}

KoToolAction *KoToolBoxButton::currentTool() const
{
    Q_FOREACH (KoToolAction *tool, m_tools) {
        if (tool->id() == m_currentId) {
            return tool;
        }
    }
    return nullptr;
}

void KoToolBoxButton::setCurrentTool(const QString &id)
{
    if (!containsTool(id)) {
        return;
    }
    m_currentId = id;
    if (!m_moreButton) {
        if (KoToolAction *tool = currentTool()) {
            setIcon(kisIcon(tool->iconName()));
            setObjectName(tool->id());
        }
    }
    updateToolTip();
    update();
}

void KoToolBoxButton::setToolHidden(const QString &id, bool hidden)
{
    if (hidden && !m_hidden.contains(id)) {
        m_hidden << id;
    } else if (!hidden) {
        m_hidden.removeAll(id);
    }

    // never show a hidden tool on the button if another one is available
    if (m_hidden.contains(m_currentId)) {
        const QList<KoToolAction *> visible = visibleTools();
        if (!visible.isEmpty()) {
            setCurrentTool(visible.first()->id());
        }
    }
    update();
}

void KoToolBoxButton::setMoreButton(bool value)
{
    m_moreButton = value;
    setIcon(value ? kisIcon("toolbox_edit_toolbar") : QIcon());
    updateToolTip();
}

void KoToolBoxButton::setTextProvider(std::function<QString(const KoToolAction *)> name,
                                      std::function<QString(const KoToolAction *)> shortcut)
{
    m_nameFunc = name;
    m_shortcutFunc = shortcut;
    updateToolTip();
}

void KoToolBoxButton::setExtraMenuActions(const QList<QAction *> &actions)
{
    m_extraMenuActions = actions;
}

QString KoToolBoxButton::nameOf(const KoToolAction *tool) const
{
    return m_nameFunc ? m_nameFunc(tool) : tool->toolTip();
}

QString KoToolBoxButton::shortcutOf(const KoToolAction *tool) const
{
    return m_shortcutFunc ? m_shortcutFunc(tool) : QString();
}

void KoToolBoxButton::updateToolTip()
{
    if (m_moreButton) {
        setToolTip(i18n("Edit Toolbar..."));
        return;
    }
    KoToolAction *tool = currentTool();
    if (!tool) {
        setToolTip(QString());
        return;
    }
    const QString shortcut = shortcutOf(tool);
    setToolTip(shortcut.isEmpty() ? nameOf(tool) : QString("%1 (%2)").arg(nameOf(tool), shortcut));
}

void KoToolBoxButton::setHighlightColor()
{
    // The active tool gets a dark box drawn in paintEvent instead of the
    // theme's highlight color; the button keeps the toolbox palette.
    setPalette(QPalette());
    update();
}

bool KoToolBoxButton::hasFlyout() const
{
    return m_moreButton || visibleTools().size() > 1;
}

void KoToolBoxButton::nextCheckState()
{
    // The toolbox decides which button is checked, from the active tool.
}

void KoToolBoxButton::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    {
        QStylePainter sp(this);
        QStyleOptionToolButton opt;
        initStyleOption(&opt);
        if (isChecked()) {
            // the active tool sits in a flat dark box, without the style's
            // pressed or hover panel on top
            sp.setRenderHint(QPainter::Antialiasing, true);
            sp.setPen(Qt::NoPen);
            sp.setBrush(KoToolBoxLook::active(qApp->palette()));
            sp.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 3, 3);
            opt.state &= ~(QStyle::State_On | QStyle::State_Sunken | QStyle::State_MouseOver | QStyle::State_Raised);
        }
        sp.drawComplexControl(QStyle::CC_ToolButton, opt);
    }

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    QColor c = palette().color(isEnabled() ? QPalette::Active : QPalette::Disabled, QPalette::ButtonText);

    if (m_moreButton && icon().isNull()) {
        // three dots, if the icon set is missing
        const qreal r = qMax<qreal>(1.0, iconSize().width() / 12.0);
        const qreal gap = r * 3.2;
        const QPointF center = QRectF(rect()).center();
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        for (int i = -1; i <= 1; ++i) {
            p.drawEllipse(QPointF(center.x() + i * gap, center.y()), r, r);
        }
        return;
    }
    if (m_moreButton) {
        return;
    }

    if (visibleTools().size() > 1) {
        // small triangle in the bottom corner that says "there is more here"
        const qreal s = qMax<qreal>(3.0, iconSize().width() / 4.0);
        const qreal inset = 2.0;
        QPainterPath path;
        if (isLeftToRight()) {
            const QPointF corner(width() - inset, height() - inset);
            path.moveTo(corner);
            path.lineTo(corner.x() - s, corner.y());
            path.lineTo(corner.x(), corner.y() - s);
        } else {
            const QPointF corner(inset, height() - inset);
            path.moveTo(corner);
            path.lineTo(corner.x() + s, corner.y());
            path.lineTo(corner.x(), corner.y() - s);
        }
        path.closeSubpath();
        c.setAlpha(isEnabled() ? 220 : 120);
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawPath(path);
    }
}

void KoToolBoxButton::mousePressEvent(QMouseEvent *event)
{
    m_flyoutShownDuringPress = false;

    if (event->button() == Qt::RightButton) {
        if (hasFlyout()) {
            event->accept();
            m_flyoutShownDuringPress = true;
            showFlyout();
            return;
        }
        event->ignore();
        return;
    }

    if (event->button() == Qt::LeftButton) {
        if (m_moreButton) {
            event->accept();
            m_flyoutShownDuringPress = true;
            showFlyout();
            return;
        }

        if ((event->modifiers() & Qt::AltModifier) && visibleTools().size() > 1) {
            // Alt+click steps to the next tool of the group
            const QList<KoToolAction *> visible = visibleTools();
            int index = visible.indexOf(currentTool());
            KoToolAction *next = visible.at((index + 1) % visible.size());
            event->accept();
            m_flyoutShownDuringPress = true;
            Q_EMIT toolPicked(next);
            return;
        }

        if (hasFlyout()) {
            m_holdTimer->start();
        }
    }

    QToolButton::mousePressEvent(event);
}

void KoToolBoxButton::mouseReleaseEvent(QMouseEvent *event)
{
    m_holdTimer->stop();
    if (m_flyoutShownDuringPress) {
        m_flyoutShownDuringPress = false;
        setDown(false);
        event->accept();
        return;
    }
    QToolButton::mouseReleaseEvent(event);
}

void KoToolBoxButton::contextMenuEvent(QContextMenuEvent *event)
{
    // A right-click on a group opens its flyout (see mousePressEvent); do not
    // let the toolbox context menu appear on top of it. A keyboard context
    // menu request also opens the flyout.
    if (hasFlyout()) {
        if (event->reason() != QContextMenuEvent::Mouse) {
            showFlyout();
        }
        event->accept();
        return;
    }
    QToolButton::contextMenuEvent(event);
}

void KoToolBoxButton::slotHoldTimeout()
{
    if (!isDown()) {
        return;
    }
    m_flyoutShownDuringPress = true;
    setDown(false);
    showFlyout();
}

void KoToolBoxButton::showFlyout()
{
    if (m_menu) {
        m_menu->deleteLater();
    }
    m_menu = new QMenu(this);
    m_menu->setAttribute(Qt::WA_DeleteOnClose);
    applyFlyoutStyle(m_menu);

    QActionGroup *group = new QActionGroup(m_menu);
    group->setExclusive(true);

    Q_FOREACH (KoToolAction *tool, visibleTools()) {
        QString text = nameOf(tool);
        const QString shortcut = shortcutOf(tool);
        if (!shortcut.isEmpty()) {
            text += QLatin1Char('\t') + shortcut;
        }
        QAction *action = m_menu->addAction(kisIcon(tool->iconName()), text);
        // the application hides icons in menus; tool flyouts always show them
        action->setIconVisibleInMenu(true);
        action->setEnabled(isEnabled());
        if (!m_moreButton) {
            action->setCheckable(true);
            action->setChecked(tool->id() == m_currentId);
            action->setActionGroup(group);
        }
        connect(action, &QAction::triggered, this, [this, tool]() {
            Q_EMIT toolPicked(tool);
        });
    }

    if (!m_extraMenuActions.isEmpty()) {
        if (!m_menu->isEmpty()) {
            m_menu->addSeparator();
        }
        m_menu->addActions(m_extraMenuActions);
    }

    // Open beside the button, on whichever side has room.
    const QSize menuSize = m_menu->sizeHint();
    const QPoint topRight = mapToGlobal(QPoint(width(), 0));
    const QPoint topLeft = mapToGlobal(QPoint(0, 0));
    QScreen *screen = this->screen();
    const QRect available = screen ? screen->availableGeometry() : QRect();
    QPoint pos = topRight;
    const bool preferLeft = !isLeftToRight();
    if (preferLeft || (available.isValid() && topRight.x() + menuSize.width() > available.right())) {
        if (!available.isValid() || topLeft.x() - menuSize.width() >= available.left()) {
            pos = QPoint(topLeft.x() - menuSize.width(), topLeft.y());
        }
    }
    m_menu->popup(pos);
}
