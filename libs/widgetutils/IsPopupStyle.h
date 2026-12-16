/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef ISPOPUPSTYLE_H
#define ISPOPUPSTYLE_H

#include "kritawidgetutils_export.h"
#include <QProxyStyle>
#include <QPalette>

class QMenu;
class QComboBox;

/**
 * ImageStudio: the application style. It wraps the platform style (Fusion)
 * and draws every pop-up menu and drop-down list the way the classic editor
 * shows them on Windows: light, while the panels stay dark (the bible,
 * Patterns: "Pop-up menus and lists are light").
 *
 *  - Menus (menu bar menus, right-click menus, panel menus, options-bar
 *    menus): #f0f0f0 background, 1px #a0a0a0 border, black text, #6d6d6d
 *    for disabled items, 1px #c0c0c0 separators, #0078d7 highlight with
 *    white text, a black tick for checked items, no icons.
 *  - Drop-down lists of combo boxes (blend modes, Kind filter, options-bar
 *    lists): white background, 1px #0078d7 border, #0078d7 highlight with
 *    white text. Item icons are kept (they are content there).
 *  - Both pop up with a 70 ms fade instead of the slow system animation.
 *
 * Stays dark (as in the classic editor):
 *  - a menu with the dynamic property "isDarkMenu" = true (tool flyouts),
 *  - a menu that holds embedded widgets (sliders, colour selectors, line
 *    edits from QWidgetAction): those widgets are drawn for the dark theme,
 *  - the list of a combo box with the property "isDarkPopup" = true,
 *  - every non-menu pop-up (brush picker, slider pop-ups, colour pop-ups).
 *
 * A light menu shows icons only when it has the property "isMenuIcons" =
 * true (the Layers Color submenu swatches).
 */
class KRITAWIDGETUTILS_EXPORT IsPopupStyle : public QProxyStyle
{
public:
    explicit IsPopupStyle(QStyle *baseStyle);

    /// wrap the current application style (no-op if it is already wrapped)
    static void installOnApplication();
    /// a new, unowned IsPopupStyle around a fresh style of the given name
    /// (for widgets that need their own proxy on top), or nullptr
    static QStyle *createWrapped(const QString &baseStyleName);

    static bool isLightMenu(const QWidget *widget);
    static bool isLightList(const QWidget *widget);
    static QPalette lightMenuPalette();
    static QPalette lightListPalette();

    void polish(QWidget *widget) override;
    void unpolish(QWidget *widget) override;
    using QProxyStyle::polish;
    using QProxyStyle::unpolish;

    void drawPrimitive(PrimitiveElement element, const QStyleOption *option,
                       QPainter *painter, const QWidget *widget = nullptr) const override;
    void drawControl(ControlElement element, const QStyleOption *option,
                     QPainter *painter, const QWidget *widget = nullptr) const override;
    QSize sizeFromContents(ContentsType type, const QStyleOption *option,
                           const QSize &contentsSize, const QWidget *widget = nullptr) const override;
    int pixelMetric(PixelMetric metric, const QStyleOption *option = nullptr,
                    const QWidget *widget = nullptr) const override;
    int styleHint(StyleHint hint, const QStyleOption *option = nullptr,
                  const QWidget *widget = nullptr, QStyleHintReturn *returnData = nullptr) const override;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void drawMenuItem(const QStyleOption *option, QPainter *painter, const QWidget *widget) const;
    void drawListItem(const QStyleOption *option, QPainter *painter, const QWidget *widget) const;
    static void fadeIn(QWidget *popup);
};

#endif // ISPOPUPSTYLE_H
