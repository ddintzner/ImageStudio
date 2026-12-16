/* This file is part of the KDE project
   SPDX-FileCopyrightText: 2007 Marijn Kruisselbrink <mkruisselbrink@kde.org>

   SPDX-License-Identifier: LGPL-2.0-or-later
*/
#ifndef KODOCKWIDGETTITLEBAR_H_
#define KODOCKWIDGETTITLEBAR_H_

#include "kritawidgets_export.h"
#include <QDockWidget>

/**
 * @short A custom title bar for dock widgets.
 *
 * Allow customization such as hidden text.
 * 
 * @see KoDockWidgetTitleBarButton
 */
class KRITAWIDGETS_EXPORT KoDockWidgetTitleBar : public QWidget
{
    Q_OBJECT
public:
    explicit KoDockWidgetTitleBar(QDockWidget *dockWidget);
    ~KoDockWidgetTitleBar() override;

    void updateIcons();

    /// ImageStudio: a hidden title bar takes no room. QDockWidget keeps
    /// the title bar's size hint even while it is hidden, which left an
    /// empty band under the tabs of tabbed panels.
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

    /// ImageStudio: while set, the title bar shows only this widget (the
    /// Photoshop-style tab of a panel that stands alone in its group)
    /// instead of Krita's lock button, title and float/close buttons.
    /// Mouse presses the widget ignores still reach the dock, so the panel
    /// can be dragged by it. Pass nullptr to go back to the normal title.
    void setReplacementWidget(QWidget *widget);
    QWidget *replacementWidget() const;

public Q_SLOTS:
    void setLocked(bool locked);

protected:
    void paintEvent(QPaintEvent* event) override; ///< reimplemented from QWidget
    void resizeEvent(QResizeEvent* event) override; ///< reimplemented from QWidget
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;
private:
    Q_PRIVATE_SLOT(d, void toggleFloating())
    Q_PRIVATE_SLOT(d, void topLevelChanged(bool topLevel))
    Q_PRIVATE_SLOT(d, void featuresChanged(QDockWidget::DockWidgetFeatures))
    Q_PRIVATE_SLOT(d, void dockWidgetTitleChanged(const QString &title))

    class Private;
    Private * const d;
};

#endif // KODOCKWIDGETTITLEBAR_H_
