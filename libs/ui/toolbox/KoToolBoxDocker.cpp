/*
 * SPDX-FileCopyrightText: 2005-2009 Thomas Zander <zander@kde.org>
 * SPDX-FileCopyrightText: 2009 Peter Simonsson <peter.simonsson@gmail.com>
 * SPDX-FileCopyrightText: 2010 Cyrille Berger <cberger@cberger.net>
 * SPDX-FileCopyrightText: 2022 Alvin Wong <alvin@alvinhc.com>
 * SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

#include "KoToolBoxDocker_p.h"
#include "KoToolBox_p.h"
#include "KoToolBoxScrollArea_p.h"

#include <QAction>
#include <QActionGroup>
#include <QContextMenuEvent>
#include <QEvent>
#include <QFontMetrics>
#include <QMainWindow>
#include <QMenu>
#include <QPainter>
#include <QScreen>
#include <QTimer>
#include <QToolButton>

#include <klocalizedstring.h>
#include <kconfiggroup.h>
#include <ksharedconfig.h>

/**
 * Slim title bar for the toolbox: a grip to drag the toolbox out or dock
 * it again (double-click floats/docks it), and a double-chevron button
 * that switches between one and two columns.
 */
class KoToolBoxTitleBar : public QWidget
{
public:
    KoToolBoxTitleBar(KoToolBox *toolBox, QWidget *parent)
        : QWidget(parent)
        , m_toolBox(toolBox)
        , m_toggle(new QToolButton(this))
    {
        m_toggle->setAutoRaise(true);
        m_toggle->setFocusPolicy(Qt::NoFocus);
        m_toggle->installEventFilter(this);
        QObject::connect(m_toggle, &QToolButton::clicked, toolBox, &KoToolBox::toggleLanes);
        QObject::connect(toolBox, &KoToolBox::preferredSizeChanged, this, [this]() {
            updateToggle();
            update();
        });
        updateToggle();
    }

    QSize sizeHint() const override
    {
        const int t = thickness();
        return QSize(t, t);
    }

    QSize minimumSizeHint() const override
    {
        return sizeHint();
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched == m_toggle && event->type() == QEvent::Paint) {
            // draw the chevrons ourselves so they follow the theme
            QPainter p(m_toggle);
            p.setRenderHint(QPainter::Antialiasing, true);
            if (m_toggle->underMouse()) {
                QColor hover = palette().color(QPalette::Highlight);
                hover.setAlpha(60);
                p.fillRect(m_toggle->rect(), hover);
            }
            const QColor ink = palette().color(QPalette::WindowText);
            p.setPen(QPen(ink, 1.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            const QRectF r = QRectF(m_toggle->rect()).adjusted(3, 3, -3, -3);
            const qreal s = qMin(r.width(), r.height()) / 2.0;
            const QPointF c = r.center();
            // pointing right means "widen to two columns" when vertical
            const bool vertical = m_toolBox->orientation() == Qt::Vertical;
            const bool expand = m_toolBox->lanes() == 1;
            for (int i = 0; i < 2; ++i) {
                const qreal o = (i - 0.5) * s * 0.9;
                QPolygonF chevron;
                if (vertical) {
                    const qreal dir = (expand == isLeftToRight()) ? 1 : -1;
                    chevron << QPointF(c.x() + o - dir * s * 0.35, c.y() - s * 0.6)
                            << QPointF(c.x() + o + dir * s * 0.35, c.y())
                            << QPointF(c.x() + o - dir * s * 0.35, c.y() + s * 0.6);
                } else {
                    const qreal dir = expand ? 1 : -1;
                    chevron << QPointF(c.x() - s * 0.6, c.y() + o - dir * s * 0.35)
                            << QPointF(c.x(), c.y() + o + dir * s * 0.35)
                            << QPointF(c.x() + s * 0.6, c.y() + o - dir * s * 0.35);
                }
                p.drawPolyline(chevron);
            }
            return true;
        }
        return QWidget::eventFilter(watched, event);
    }

    void resizeEvent(QResizeEvent *) override
    {
        const int t = thickness();
        if (width() >= height()) {
            // horizontal bar: toggle on the leading side
            m_toggle->setGeometry(isLeftToRight() ? 0 : width() - t, 0, t, height());
        } else {
            m_toggle->setGeometry(0, 0, width(), t);
        }
    }

    void paintEvent(QPaintEvent *) override
    {
        // a row of grip dots next to the toggle
        QPainter p(this);
        p.fillRect(rect(), palette().color(QPalette::Window).darker(108));
        QColor dot = palette().color(QPalette::WindowText);
        dot.setAlpha(110);
        p.setPen(Qt::NoPen);
        p.setBrush(dot);
        const int t = thickness();
        if (width() >= height()) {
            const int start = isLeftToRight() ? t + 2 : 4;
            const int end = isLeftToRight() ? width() - 4 : width() - t - 2;
            for (int x = start; x + 2 <= end; x += 4) {
                p.drawRect(x, height() / 2 - 2, 2, 2);
                p.drawRect(x, height() / 2 + 1, 2, 2);
            }
        } else {
            for (int y = t + 2; y + 2 <= height() - 4; y += 4) {
                p.drawRect(width() / 2 - 2, y, 2, 2);
                p.drawRect(width() / 2 + 1, y, 2, 2);
            }
        }
    }

private:
    int thickness() const
    {
        QFont font = this->font();
        return qMax(12, qRound(QFontMetrics(font).height() * 0.85));
    }

    void updateToggle()
    {
        m_toggle->setToolTip(m_toolBox->lanes() == 1 ? i18n("Show the toolbar in two columns")
                                                      : i18n("Show the toolbar in one column"));
        m_toggle->update();
    }

    KoToolBox *m_toolBox;
    QToolButton *m_toggle;
};

KoToolBoxDocker::KoToolBoxDocker(KoToolBox *toolBox)
    : QDockWidget(i18n("Toolbox"))
    , m_toolBox(toolBox)
    , m_scrollArea(new KoToolBoxScrollArea(toolBox, this))
    , m_titleBar(new KoToolBoxTitleBar(toolBox, this))
{
    setWidget(m_scrollArea);
    setTitleBarWidget(m_titleBar);

    KConfigGroup cfg =  KSharedConfig::openConfig()->group("KoToolBox");
    const int layoutDirUnchecked = cfg.readEntry<int>("layoutDir", Qt::LayoutDirectionAuto);
    switch (layoutDirUnchecked) {
    case Qt::LayoutDirectionAuto:
    case Qt::LeftToRight:
    case Qt::RightToLeft:
        m_layoutDir = static_cast<Qt::LayoutDirection>(layoutDirUnchecked);
        break;
    default:
        m_layoutDir = Qt::LayoutDirectionAuto;
        break;
    }
    updateLayoutDir();

    connect(this, SIGNAL(dockLocationChanged(Qt::DockWidgetArea)),
            this, SLOT(updateToolBoxOrientation(Qt::DockWidgetArea)));
    connect(this, SIGNAL(topLevelChanged(bool)),
            this, SLOT(updateFloating(bool)));
    connect(m_toolBox, &KoToolBox::preferredSizeChanged, this, &KoToolBoxDocker::updateSizeConstraints);
    updateSizeConstraints();
}

void KoToolBoxDocker::setCanvas(KoCanvasBase *canvas)
{
    Q_UNUSED(canvas);
}

void KoToolBoxDocker::unsetCanvas()
{
}

void KoToolBoxDocker::setViewManager(KisViewManager *viewManager)
{
    m_toolBox->setViewManager(viewManager);
    updateSizeConstraints();
}

void KoToolBoxDocker::resizeEvent(QResizeEvent *event)
{
    QDockWidget::resizeEvent(event);
}

void KoToolBoxDocker::updateToolBoxOrientation(Qt::DockWidgetArea area)
{
    m_dockArea = area;
    updateLayoutDir();
    if (area == Qt::TopDockWidgetArea || area == Qt::BottomDockWidgetArea) {
        setToolBoxOrientation(Qt::Horizontal);
    } else {
        setToolBoxOrientation(Qt::Vertical);
    }
}

void KoToolBoxDocker::updateLayoutDir()
{
    if (m_layoutDir == Qt::LayoutDirectionAuto) {
        if (m_dockArea == Qt::RightDockWidgetArea) {
            m_scrollArea->setLayoutDirection(Qt::RightToLeft);
        } else if (m_dockArea == Qt::LeftDockWidgetArea) {
            m_scrollArea->setLayoutDirection(Qt::LeftToRight);
        } else {
            m_scrollArea->unsetLayoutDirection();
        }
    } else {
        m_scrollArea->setLayoutDirection(m_layoutDir);
    }
}

void KoToolBoxDocker::changeLayoutDir(Qt::LayoutDirection dir)
{
    KConfigGroup cfg = KSharedConfig::openConfig()->group("KoToolBox");
    cfg.writeEntry<int>("layoutDir", dir);
    m_layoutDir = dir;
    updateLayoutDir();
}

void KoToolBoxDocker::setToolBoxOrientation(Qt::Orientation orientation)
{
    if (orientation == Qt::Horizontal) {
        setFeatures(features() | QDockWidget::DockWidgetVerticalTitleBar);
        m_scrollArea->setOrientation(Qt::Horizontal);
    } else {
        setFeatures(features() & ~QDockWidget::DockWidgetVerticalTitleBar);
        m_scrollArea->setOrientation(Qt::Vertical);
    }
    updateSizeConstraints();
}

void KoToolBoxDocker::updateFloating(bool v)
{
    m_toolBox->setFloating(v);
    if (v) {
        // a floating toolbox is always a vertical strip
        m_dockArea = Qt::NoDockWidgetArea;
        updateLayoutDir();
        setToolBoxOrientation(Qt::Vertical);
    }
    updateSizeConstraints();
}

void KoToolBoxDocker::updateSizeConstraints()
{
    // The toolbox is exactly one or two buttons thick, like a toolbar; only
    // its length follows the space it gets (it scrolls when that is short).
    const int breadth = m_toolBox->breadthHint();
    if (m_scrollArea->orientation() == Qt::Vertical) {
        m_scrollArea->setMinimumHeight(0);
        m_scrollArea->setMaximumHeight(QWIDGETSIZE_MAX);
        m_scrollArea->setFixedWidth(breadth);
    } else {
        m_scrollArea->setMinimumWidth(0);
        m_scrollArea->setMaximumWidth(QWIDGETSIZE_MAX);
        m_scrollArea->setFixedHeight(breadth);
    }
    m_scrollArea->updateGeometry();

    if (isFloating()) {
        QTimer::singleShot(0, this, [this]() {
            const QSize hint = m_toolBox->sizeHint();
            int h = hint.height() + m_titleBar->sizeHint().height();
            if (QScreen *s = screen()) {
                h = qMin(h, s->availableGeometry().height() - 40);
            }
            resize(hint.width(), h);
        });
    }
}

void KoToolBoxDocker::contextMenuEvent(QContextMenuEvent *event)
{
    if (!m_contextMenu) {
        m_contextMenu = new QMenu(this);
        m_toolBox->setupContextMenu(m_contextMenu);

        m_contextMenu->addSection(i18nc("Toolbox layout", "Layout"));
        QActionGroup *layoutActionGroup = new QActionGroup(m_contextMenu);

        QAction *layoutAuto = m_contextMenu->addAction(i18nc("@item:inmenu Toolbox layout direction", "&Automatic"));
        layoutAuto->setActionGroup(layoutActionGroup);
        layoutAuto->setCheckable(true);
        connect(layoutAuto, &QAction::triggered, this, [this]() {
            changeLayoutDir(Qt::LayoutDirectionAuto);
        });

        QAction *layoutLtr = m_contextMenu->addAction(i18nc("@item:inmenu Toolbox layout direction", "&Left-to-right"));
        layoutLtr->setActionGroup(layoutActionGroup);
        layoutLtr->setCheckable(true);
        connect(layoutLtr, &QAction::triggered, this, [this]() {
            changeLayoutDir(Qt::LeftToRight);
        });

        QAction *layoutRtl = m_contextMenu->addAction(i18nc("@item:inmenu Toolbox layout direction", "&Right-to-left"));
        layoutRtl->setActionGroup(layoutActionGroup);
        layoutRtl->setCheckable(true);
        connect(layoutRtl, &QAction::triggered, this, [this]() {
            changeLayoutDir(Qt::RightToLeft);
        });

        switch (m_layoutDir) {
        case Qt::LayoutDirectionAuto:
            layoutAuto->setChecked(true);
            break;
        case Qt::LeftToRight:
            layoutLtr->setChecked(true);
            break;
        case Qt::RightToLeft:
            layoutRtl->setChecked(true);
            break;
        }
    }

    m_contextMenu->exec(event->globalPos());
}
