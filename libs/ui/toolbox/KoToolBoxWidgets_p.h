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
 * the foreground square sits on top of the background square, a small
 * swap arrow is in the top-right corner and a small "default colors"
 * icon in the bottom-left. Scales with the toolbox button size.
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

protected:
    void metrics(QRect &foregroundRect, QRect &backgroundRect) override;
    void paintEvent(QPaintEvent *event) override;
    bool event(QEvent *event) override;

private:
    QString m_swapShortcut;
    QString m_resetShortcut;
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
