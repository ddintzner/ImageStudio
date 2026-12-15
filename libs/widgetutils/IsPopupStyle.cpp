/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "IsPopupStyle.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QComboBox>
#include <QEvent>
#include <QFrame>
#include <QDynamicPropertyChangeEvent>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QPolygonF>
#include <QStyleFactory>
#include <QStyleOptionMenuItem>
#include <QVariantAnimation>
#include <QWidgetAction>

namespace {

// colours measured from the classic editor on Windows (2019/2025 builds)
const QColor MenuBackground(0xf0, 0xf0, 0xf0);
const QColor MenuBorder(0xa0, 0xa0, 0xa0);
const QColor MenuSeparator(0xc0, 0xc0, 0xc0);
const QColor DisabledText(0x6d, 0x6d, 0x6d);
const QColor Highlight(0x00, 0x78, 0xd7);
const QColor ListBackground(0xff, 0xff, 0xff);

// menu geometry, logical pixels
constexpr int Gutter = 20;         // tick column; text starts here
constexpr int IconColumn = 20;     // 16px icon + 4px gap, only with isMenuIcons
constexpr int RowExtra = 2;        // row height = font height + 2
constexpr int SeparatorHeight = 9;
constexpr int ShortcutGap = 16;    // min gap between text and shortcut
constexpr int ShortcutRight = 15;  // shortcut right edge to menu edge
constexpr int RightPad = 32;       // after the text when there is no shortcut
constexpr int ArrowRight = 6;      // submenu arrow tip to menu edge
constexpr int VMargin = 2;         // above the first and below the last row

// list geometry
constexpr int ListPadLeft = 4;
constexpr int ListPadRight = 12;
constexpr int ListRowExtra = 1;

constexpr int FadeMs = 70;

const char *LightCacheProperty = "_isLightMenu";

bool menuHasEmbeddedWidgets(const QMenu *menu)
{
    Q_FOREACH (QAction *a, menu->actions()) {
        if (QWidgetAction *wa = qobject_cast<QWidgetAction *>(a)) {
            if (wa->defaultWidget()) return true;
        }
    }
    Q_FOREACH (QObject *o, menu->children()) {
        QWidget *w = qobject_cast<QWidget *>(o);
        if (w && !w->isWindow()) return true;
    }
    return false;
}

const QComboBox *comboFor(const QWidget *widget)
{
    for (const QWidget *w = widget; w; w = w->parentWidget()) {
        if (const QComboBox *combo = qobject_cast<const QComboBox *>(w)) return combo;
        if (w->isWindow() && !w->inherits("QComboBoxPrivateContainer")) return nullptr;
    }
    return nullptr;
}

void drawTick(QPainter *p, const QPointF &centre, const QColor &color)
{
    p->save();
    p->setRenderHint(QPainter::Antialiasing, true);
    p->setPen(QPen(color, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p->setBrush(Qt::NoBrush);
    p->drawPolyline(QPolygonF({centre + QPointF(-4.5, 0.5),
                               centre + QPointF(-1.5, 3.5),
                               centre + QPointF(4.5, -3.5)}));
    p->restore();
}

void drawSubmenuArrow(QPainter *p, const QRect &r, const QColor &color)
{
    const qreal tipX = r.right() + 1 - ArrowRight;
    const qreal cy = r.top() + r.height() / 2.0;
    QPainterPath path;
    path.moveTo(tipX - 4, cy - 4);
    path.lineTo(tipX, cy);
    path.lineTo(tipX - 4, cy + 4);
    path.closeSubpath();
    p->save();
    p->setRenderHint(QPainter::Antialiasing, true);
    p->fillPath(path, color);
    p->restore();
}

// The classic editor writes modifiers as Alt+Shift+Ctrl+X; Qt writes
// Ctrl+Alt+Shift+X. Reorder for display only (same characters, same width).
QString classicShortcutText(const QString &text)
{
    if (text.contains(QLatin1String(", "))) return text; // multi-key sequence
    QString key;
    QString mods = text;
    if (text.endsWith(QLatin1String("++"))) {
        key = QStringLiteral("+");
        mods.chop(2);
    } else {
        const int last = text.lastIndexOf(QLatin1Char('+'));
        if (last <= 0) return text;
        key = text.mid(last + 1);
        mods = text.left(last);
    }
    const QStringList parts = mods.split(QLatin1Char('+'));
    static const QStringList order = {QStringLiteral("Alt"), QStringLiteral("Shift"),
                                      QStringLiteral("Ctrl"), QStringLiteral("Meta")};
    QStringList sorted;
    for (const QString &m : order) {
        if (parts.contains(m)) sorted << m;
    }
    if (sorted.size() != parts.size()) return text; // unknown (translated) names
    sorted << key;
    return sorted.join(QLatin1Char('+'));
}

} // namespace

IsPopupStyle::IsPopupStyle(QStyle *baseStyle)
    : QProxyStyle(baseStyle)
{
    if (baseStyle) setObjectName(baseStyle->objectName());
}

void IsPopupStyle::installOnApplication()
{
    QStyle *current = QApplication::style();
    if (!current || dynamic_cast<IsPopupStyle *>(current)) return;
    QStyle *wrapped = createWrapped(current->objectName());
    if (!wrapped) return;
    QApplication::setStyle(wrapped);

    // the system menu/list animations (a slow slide or fade on Windows)
    // are replaced by the short fade in fadeIn()
    QApplication::setEffectEnabled(Qt::UI_AnimateMenu, false);
    QApplication::setEffectEnabled(Qt::UI_FadeMenu, false);
    QApplication::setEffectEnabled(Qt::UI_AnimateCombo, false);
}

QStyle *IsPopupStyle::createWrapped(const QString &baseStyleName)
{
    QStyle *base = QStyleFactory::create(baseStyleName);
    if (!base) base = QStyleFactory::create(QStringLiteral("fusion"));
    if (!base) return nullptr;
    return new IsPopupStyle(base);
}

bool IsPopupStyle::isLightMenu(const QWidget *widget)
{
    const QMenu *menu = qobject_cast<const QMenu *>(widget);
    if (!menu) return false;
    const QVariant cached = menu->property(LightCacheProperty);
    if (cached.isValid()) return cached.toBool();
    const bool light = !menu->property("isDarkMenu").toBool() && !menuHasEmbeddedWidgets(menu);
    const_cast<QMenu *>(menu)->setProperty(LightCacheProperty, light);
    return light;
}

bool IsPopupStyle::isLightList(const QWidget *widget)
{
    const QComboBox *combo = comboFor(widget);
    return combo && !combo->property("isDarkPopup").toBool();
}

QPalette IsPopupStyle::lightMenuPalette()
{
    QPalette pal;
    for (QPalette::ColorGroup g : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
        const QColor text = g == QPalette::Disabled ? DisabledText : QColor(Qt::black);
        pal.setColor(g, QPalette::Window, MenuBackground);
        pal.setColor(g, QPalette::Base, MenuBackground);
        pal.setColor(g, QPalette::Button, MenuBackground);
        pal.setColor(g, QPalette::WindowText, text);
        pal.setColor(g, QPalette::Text, text);
        pal.setColor(g, QPalette::ButtonText, text);
        pal.setColor(g, QPalette::Highlight, Highlight);
        pal.setColor(g, QPalette::HighlightedText, Qt::white);
    }
    return pal;
}

QPalette IsPopupStyle::lightListPalette()
{
    QPalette pal = lightMenuPalette();
    for (QPalette::ColorGroup g : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
        pal.setColor(g, QPalette::Window, ListBackground);
        pal.setColor(g, QPalette::Base, ListBackground);
        pal.setColor(g, QPalette::AlternateBase, ListBackground);
    }
    return pal;
}

void IsPopupStyle::polish(QWidget *widget)
{
    QProxyStyle::polish(widget);
    if (!widget) return;
    if (qobject_cast<QMenu *>(widget)) {
        widget->removeEventFilter(this);
        widget->installEventFilter(this);
    } else if (widget->inherits("QComboBoxPrivateContainer") || widget->inherits("QComboBoxListView")) {
        if (isLightList(widget)) {
            // editable combos and combos with their own style draw the list
            // as an item view: the palette gives it the light look
            widget->setPalette(lightListPalette());
            if (widget->inherits("QComboBoxPrivateContainer")) {
                widget->removeEventFilter(this);
                widget->installEventFilter(this);
            }
        }
    }
}

void IsPopupStyle::unpolish(QWidget *widget)
{
    if (widget) widget->removeEventFilter(this);
    QProxyStyle::unpolish(widget);
}

bool IsPopupStyle::eventFilter(QObject *watched, QEvent *event)
{
    QWidget *widget = qobject_cast<QWidget *>(watched);
    if (!widget) return QProxyStyle::eventFilter(watched, event);

    switch (event->type()) {
    case QEvent::ActionAdded:
    case QEvent::ActionRemoved:
    case QEvent::ChildAdded:
    case QEvent::ChildRemoved:
        if (qobject_cast<QMenu *>(widget)) widget->setProperty(LightCacheProperty, QVariant());
        break;
    case QEvent::DynamicPropertyChange: {
        QDynamicPropertyChangeEvent *e = static_cast<QDynamicPropertyChangeEvent *>(event);
        if (e->propertyName() == "isDarkMenu") widget->setProperty(LightCacheProperty, QVariant());
        break;
    }
    case QEvent::Show:
        if (widget->isWindow() && (isLightMenu(widget) || widget->inherits("QComboBoxPrivateContainer"))) {
            fadeIn(widget);
        }
        break;
    default:
        break;
    }
    return QProxyStyle::eventFilter(watched, event);
}

void IsPopupStyle::fadeIn(QWidget *popup)
{
    // the show event comes before the window is mapped, so it never
    // appears at full opacity first
    popup->setWindowOpacity(0.0);
    QVariantAnimation *fade = new QVariantAnimation(popup);
    fade->setStartValue(0.0);
    fade->setEndValue(1.0);
    fade->setDuration(FadeMs);
    QPointer<QWidget> guard(popup);
    QObject::connect(fade, &QVariantAnimation::valueChanged, popup, [guard](const QVariant &v) {
        if (guard) guard->setWindowOpacity(v.toReal());
    });
    fade->start(QAbstractAnimation::DeleteWhenStopped);
}

void IsPopupStyle::drawPrimitive(PrimitiveElement element, const QStyleOption *option,
                                 QPainter *painter, const QWidget *widget) const
{
    if (element == PE_PanelMenu || element == PE_FrameMenu) {
        const bool menu = isLightMenu(widget);
        const bool list = !menu && widget && widget->inherits("QComboBoxPrivateContainer") && isLightList(widget);
        if (menu || list) {
            const QRect r = option->rect;
            if (element == PE_PanelMenu) {
                painter->fillRect(r, menu ? MenuBackground : ListBackground);
            } else {
                painter->save();
                painter->setRenderHint(QPainter::Antialiasing, false);
                painter->setPen(QPen(menu ? MenuBorder : Highlight, 1));
                painter->setBrush(Qt::NoBrush);
                painter->drawRect(r.adjusted(0, 0, -1, -1));
                painter->restore();
            }
            return;
        }
    }
    QProxyStyle::drawPrimitive(element, option, painter, widget);
}

void IsPopupStyle::drawControl(ControlElement element, const QStyleOption *option,
                               QPainter *painter, const QWidget *widget) const
{
    if (element == CE_MenuItem) {
        if (isLightMenu(widget)) {
            drawMenuItem(option, painter, widget);
            return;
        }
        if (qobject_cast<const QComboBox *>(widget) && isLightList(widget)) {
            drawListItem(option, painter, widget);
            return;
        }
    } else if (element == CE_ShapedFrame && widget && widget->inherits("QComboBoxPrivateContainer")
               && isLightList(widget)) {
        // the 1px blue edge of the drop-down list
        painter->save();
        painter->setPen(QPen(Highlight, 1));
        painter->setBrush(Qt::NoBrush);
        painter->drawRect(option->rect.adjusted(0, 0, -1, -1));
        painter->restore();
        return;
    } else if (element == CE_MenuEmptyArea || element == CE_MenuTearoff) {
        if (isLightMenu(widget)) {
            if (element == CE_MenuEmptyArea) painter->fillRect(option->rect, MenuBackground);
            return;
        }
    }
    QProxyStyle::drawControl(element, option, painter, widget);
}

void IsPopupStyle::drawMenuItem(const QStyleOption *option, QPainter *p, const QWidget *widget) const
{
    const QStyleOptionMenuItem *mi = qstyleoption_cast<const QStyleOptionMenuItem *>(option);
    if (!mi) return;
    const QRect r = mi->rect;
    p->save();
    p->fillRect(r, MenuBackground);

    if (mi->menuItemType == QStyleOptionMenuItem::Separator) {
        if (mi->text.isEmpty()) {
            p->fillRect(QRect(r.left() + 1, r.top() + r.height() / 2, r.width() - 2, 1), MenuSeparator);
        } else {
            // a section title
            p->setPen(DisabledText);
            p->setFont(mi->font);
            p->drawText(r.adjusted(Gutter, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine, mi->text);
        }
        p->restore();
        return;
    }

    const bool enabled = mi->state & State_Enabled;
    const bool selected = enabled && (mi->state & State_Selected);
    if (selected) p->fillRect(r, Highlight);
    const QColor fg = !enabled ? DisabledText : (selected ? QColor(Qt::white) : QColor(Qt::black));

    if (mi->checkType != QStyleOptionMenuItem::NotCheckable && mi->checked) {
        drawTick(p, QPointF(r.left() + Gutter / 2.0, r.top() + r.height() / 2.0), fg);
    }

    int x = r.left() + Gutter;
    if (widget && widget->property("isMenuIcons").toBool()) {
        if (!mi->icon.isNull()) {
            const QPixmap pm = mi->icon.pixmap(QSize(16, 16), enabled ? QIcon::Normal : QIcon::Disabled);
            const QSizeF s = QSizeF(pm.size()) / pm.devicePixelRatio();
            p->drawPixmap(QPointF(x + (16 - s.width()) / 2.0, r.top() + (r.height() - s.height()) / 2.0), pm);
        }
        x += IconColumn;
    }

    QString text = mi->text;
    QString shortcut;
    const int tab = text.indexOf(QLatin1Char('\t'));
    if (tab >= 0) {
        shortcut = classicShortcutText(text.mid(tab + 1));
        text = text.left(tab);
    }
    QFont font = mi->font;
    if (mi->menuItemType == QStyleOptionMenuItem::DefaultItem) font.setBold(true);
    p->setFont(font);
    p->setPen(fg);
    int flags = Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine;
    flags |= proxy()->styleHint(SH_UnderlineShortcut, mi, widget) ? Qt::TextShowMnemonic : Qt::TextHideMnemonic;
    p->drawText(QRect(x, r.top(), r.right() + 1 - x, r.height()), flags, text);
    if (!shortcut.isEmpty()) {
        p->drawText(QRect(x, r.top(), r.right() + 1 - ShortcutRight - x, r.height()),
                    Qt::AlignRight | Qt::AlignVCenter | Qt::TextSingleLine, shortcut);
    }
    if (mi->menuItemType == QStyleOptionMenuItem::SubMenu) {
        drawSubmenuArrow(p, r, fg);
    }
    p->restore();
}

void IsPopupStyle::drawListItem(const QStyleOption *option, QPainter *p, const QWidget *widget) const
{
    Q_UNUSED(widget);
    const QStyleOptionMenuItem *mi = qstyleoption_cast<const QStyleOptionMenuItem *>(option);
    if (!mi) return;
    const QRect r = mi->rect;
    p->save();
    p->fillRect(r, ListBackground);
    if (mi->menuItemType == QStyleOptionMenuItem::Separator) {
        p->fillRect(QRect(r.left() + 2, r.top() + r.height() / 2, r.width() - 4, 1), MenuSeparator);
        p->restore();
        return;
    }
    const bool enabled = mi->state & State_Enabled;
    const bool selected = enabled && (mi->state & State_Selected);
    if (selected) p->fillRect(r, Highlight);
    const QColor fg = !enabled ? DisabledText : (selected ? QColor(Qt::white) : QColor(Qt::black));

    int x = r.left() + ListPadLeft;
    if (!mi->icon.isNull()) {
        const int side = qMax(mi->maxIconWidth, 16);
        const QPixmap pm = mi->icon.pixmap(QSize(side, side).boundedTo(QSize(side, r.height())),
                                           enabled ? QIcon::Normal : QIcon::Disabled);
        const QSizeF s = QSizeF(pm.size()) / pm.devicePixelRatio();
        p->drawPixmap(QPointF(x, r.top() + (r.height() - s.height()) / 2.0), pm);
        x += int(s.width()) + 4;
    }
    p->setFont(mi->font);
    p->setPen(fg);
    p->drawText(QRect(x, r.top(), r.right() + 1 - x, r.height()),
                Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine | Qt::TextHideMnemonic, mi->text);
    p->restore();
}

QSize IsPopupStyle::sizeFromContents(ContentsType type, const QStyleOption *option,
                                     const QSize &contentsSize, const QWidget *widget) const
{
    if (type == CT_MenuItem) {
        const QStyleOptionMenuItem *mi = qstyleoption_cast<const QStyleOptionMenuItem *>(option);
        if (mi && isLightMenu(widget)) {
            if (mi->menuItemType == QStyleOptionMenuItem::Separator) {
                return QSize(contentsSize.width(), mi->text.isEmpty() ? SeparatorHeight
                                                                      : mi->fontMetrics.height() + RowExtra);
            }
            int w = Gutter + contentsSize.width();
            if (widget->property("isMenuIcons").toBool()) w += IconColumn;
            // the menu adds the widest shortcut after this
            w += mi->text.contains(QLatin1Char('\t')) ? ShortcutGap + ShortcutRight : RightPad;
            return QSize(w, mi->fontMetrics.height() + RowExtra);
        }
        if (mi && qobject_cast<const QComboBox *>(widget) && isLightList(widget)) {
            const int h = mi->fontMetrics.height() + ListRowExtra;
            if (mi->menuItemType == QStyleOptionMenuItem::Separator) {
                return QSize(contentsSize.width(), 7);
            }
            int w = ListPadLeft + mi->fontMetrics.horizontalAdvance(mi->text) + ListPadRight;
            if (!mi->icon.isNull()) w += qMax(mi->maxIconWidth, 16) + 4;
            return QSize(qMax(w, contentsSize.width()), qMax(h, mi->icon.isNull() ? 0 : 18));
        }
    }
    return QProxyStyle::sizeFromContents(type, option, contentsSize, widget);
}

int IsPopupStyle::pixelMetric(PixelMetric metric, const QStyleOption *option, const QWidget *widget) const
{
    if (isLightMenu(widget)) {
        switch (metric) {
        case PM_MenuPanelWidth: return 1;
        case PM_MenuHMargin: return 0;
        case PM_MenuVMargin: return VMargin;
        case PM_MenuTearoffHeight: return 0;
        default: break;
        }
    }
    if (metric == PM_DefaultFrameWidth && widget && widget->inherits("QComboBoxPrivateContainer")
        && isLightList(widget)) {
        return 1;
    }
    return QProxyStyle::pixelMetric(metric, option, widget);
}

int IsPopupStyle::styleHint(StyleHint hint, const QStyleOption *option, const QWidget *widget,
                            QStyleHintReturn *returnData) const
{
    if (hint == SH_ComboBox_PopupFrameStyle && isLightList(widget)) {
        // a plain 1px frame (drawn in drawControl(CE_ShapedFrame))
        return QFrame::StyledPanel | QFrame::Plain;
    }
    return QProxyStyle::styleHint(hint, option, widget, returnData);
}
