/*
 * SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */
#ifndef KO_TOOLBOX_WIDGETS_P_H
#define KO_TOOLBOX_WIDGETS_P_H

#include <QToolButton>
#include <QPointer>

#include <KoDualColorButton.h>

class QMenu;
class QTimer;

/**
 * Foreground/background color swatches for the bottom of the toolbox:
 * the foreground square sits on top of the background square. In a tall
 * slot (one-column toolbox) the small "default colors" and swap icons sit
 * in a row above the squares; in a square slot they go in the top-right
 * and bottom-left corners. Scales with the toolbox button size.
 */
class KoToolBoxColorSwatch : public KoDualColorButton
{
    Q_OBJECT
public:
    KoToolBoxColorSwatch(const KoColor &fg, const KoColor &bg,
                         const KoColorDisplayRendererInterface *displayRenderer,
                         QWidget *parent, QWidget *dialogParent);

    /// Shortcut texts shown in the tooltips; set by the toolbox.
    void setShortcutTexts(const QString &swap, const QString &reset);

    QSize sizeHint() const override;
    int heightForWidth(int w) const override;
    bool hasHeightForWidth() const override;

    /// height and width of a two-column slot whose squares have the given
    /// side; there the icons go in the free corners
    static int cornerHeightForWidth(int w);
    static int cornerWidthForSquare(int side);

protected:
    void metrics(QRect &foregroundRect, QRect &backgroundRect) override;
    void paintEvent(QPaintEvent *event) override;
    bool event(QEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    bool stackedLayout() const;
    void stackedGeometry(QRect &fg, QRect &bg, QRect &resetZone, QRect &swapZone) const;
    void cornerGeometry(QRect &fg, QRect &bg, QRect &resetZone, QRect &swapZone) const;
    void iconZones(QRect &resetZone, QRect &swapZone) const;

    QString m_swapShortcut;
    QString m_resetShortcut;
    bool m_ignoreClick {false};
};

/**
 * Toolbox button that draws its own monochrome glyph, so it follows the
 * theme without needing extra icon files. Used for the quick mask and
 * screen mode buttons. It can carry a flyout menu that opens on
 * click-and-hold or right-click, like the tool group buttons.
 */
class KoToolBoxGlyphButton : public QToolButton
{
    Q_OBJECT
public:
    enum Glyph {
        QuickMask,
        ScreenStandard,
        ScreenFullWithMenu,
        ScreenFull
    };

    explicit KoToolBoxGlyphButton(Glyph glyph, QWidget *parent);

    void setGlyph(Glyph glyph);
    Glyph glyph() const { return m_glyph; }

    void setFlyout(QMenu *menu);

    /// Paints @p glyph into a pixmap, for menus.
    static QIcon glyphIcon(Glyph glyph, const QColor &color, int size);
    static void paintGlyph(QPainter &p, Glyph glyph, const QRectF &r, const QColor &color, bool active);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;

private:
    void showFlyout();

    Glyph m_glyph;
    QPointer<QMenu> m_flyout;
    QTimer *m_holdTimer;
    bool m_flyoutShown {false};
};

#endif
