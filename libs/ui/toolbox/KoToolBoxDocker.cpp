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
#include "KoToolBoxLook_p.h"

#include <QAction>
#include <QApplication>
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
 * Title bar for the toolbox, laid out like the classic desktop editor's:
 * a dark strip with a double chevron that switches between one and two
 * columns (and a close button when floating), then a short grip in the
 * toolbox body. Dragging anywhere on it moves the toolbox; double-click
 * floats or docks it. When the toolbox is docked along the top or bottom
 * the bar runs down its leading side instead, with the chevron on top.
 */
class KoToolBoxTitleBar : public QWidget
{
public:
    KoToolBoxTitleBar(KoToolBox *toolBox, QDockWidget *dock)
        : QWidget(dock)
        , m_toolBox(toolBox)
        , m_dock(dock)
        , m_toggle(new QToolButton(this))
        , m_close(new QToolButton(this))
    {
        for (QToolButton *button : {m_toggle, m_close}) {
            button->setAutoRaise(true);
            button->setFocusPolicy(Qt::NoFocus);
            button->installEventFilter(this);
        }
        m_close->setToolTip(i18n("Close"));
        QObject::connect(m_toggle, &QToolButton::clicked, toolBox, &KoToolBox::toggleLanes);
        QObject::connect(m_close, &QToolButton::clicked, dock, &QDockWidget::close);
        QObject::connect(toolBox, &KoToolBox::preferredSizeChanged, this, [this]() {
            updateToggle();
            update();
        });
        updateToggle();
        updateButtons();
    }

    /// called by the docker when it floats, docks or turns
    void updateButtons()
    {
        m_close->setVisible(m_dock->isFloating() && !verticalBar());
        layoutButtons();
        updateGeometry();
        update();
    }

    QSize sizeHint() const override
    {
        const int t = strip();
        if (verticalBar()) {
            return QSize(t, t);
        }
        return QSize(t, t + gripZone());
    }

    QSize minimumSizeHint() const override
    {
        return sizeHint();
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if ((watched == m_toggle || watched == m_close) && event->type() == QEvent::Paint) {
            // draw the glyphs ourselves so they follow the theme
            QToolButton *button = static_cast<QToolButton *>(watched);
            QPainter p(button);
            p.setRenderHint(QPainter::Antialiasing, true);
            if (button->underMouse()) {
                QColor hover = palette().color(QPalette::Highlight);
                hover.setAlpha(60);
                p.fillRect(button->rect(), hover);
            }
            QColor ink = qApp->palette().color(QPalette::WindowText);
            if (!button->underMouse()) ink.setAlpha(200);
            p.setPen(QPen(ink, 1.3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            const QRectF r = QRectF(button->rect());
            const qreal s = qMin(r.width(), r.height()) * 0.25;
            const QPointF c = r.center();
            if (button == m_close) {
                p.drawLine(QPointF(c.x() - s, c.y() - s), QPointF(c.x() + s, c.y() + s));
                p.drawLine(QPointF(c.x() + s, c.y() - s), QPointF(c.x() - s, c.y() + s));
                return true;
            }
            // two thin chevrons with a gap; pointing right means "widen to
            // two columns" when the toolbox is vertical
            const bool vertical = m_toolBox->orientation() == Qt::Vertical;
            const bool expand = m_toolBox->lanes() == 1;
            for (int i = 0; i < 2; ++i) {
                const qreal o = (i - 0.5) * s * 1.1;
                QPolygonF chevron;
                if (vertical) {
                    const qreal dir = (expand == isLeftToRight()) ? 1 : -1;
                    chevron << QPointF(c.x() + o - dir * s * 0.45, c.y() - s * 0.9)
                            << QPointF(c.x() + o + dir * s * 0.45, c.y())
                            << QPointF(c.x() + o - dir * s * 0.45, c.y() + s * 0.9);
                } else {
                    const qreal dir = expand ? 1 : -1;
                    chevron << QPointF(c.x() - s * 0.9, c.y() + o - dir * s * 0.45)
                            << QPointF(c.x(), c.y() + o + dir * s * 0.45)
                            << QPointF(c.x() + s * 0.9, c.y() + o - dir * s * 0.45);
                }
                p.drawPolyline(chevron);
            }
            return true;
        }
        return QWidget::eventFilter(watched, event);
    }

    void resizeEvent(QResizeEvent *) override
    {
        layoutButtons();
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        const QPalette theme = qApp->palette();
        const int t = strip();
        if (verticalBar()) {
            p.fillRect(rect(), KoToolBoxLook::header(theme));
            p.fillRect(QRect(width() - 1, 0, 1, height()), KoToolBoxLook::active(theme));
            return;
        }
        // dark strip with a line under it, then the grip in the body color
        p.fillRect(rect(), KoToolBoxLook::base(theme));
        p.fillRect(QRect(0, 0, width(), t), KoToolBoxLook::header(theme));
        p.fillRect(QRect(0, t, width(), 1), KoToolBoxLook::active(theme));

        const qreal unit = t / 20.0;
        const int bars = 10;
        const int barWidth = qMax(1, qRound(2 * unit));
        const int pitch = barWidth + qMax(1, qRound(1 * unit));
        const int barHeight = qMax(3, qRound(6 * unit));
        const int gripWidth = bars * pitch - (pitch - barWidth);
        const int x0 = (width() - gripWidth) / 2;
        const int y0 = t + 1 + qRound(5 * unit);
        for (int i = 0; i < bars; ++i) {
            p.fillRect(QRect(x0 + i * pitch, y0, barWidth, barHeight), KoToolBoxLook::header(theme));
        }
    }

private:
    bool verticalBar() const
    {
        return m_dock->features() & QDockWidget::DockWidgetVerticalTitleBar;
    }

    /// height of the dark strip (20 px at the classic editor's size)
    int strip() const
    {
        return qMax(12, qRound(QFontMetrics(font()).height() * 0.85));
    }

    /// body space between the strip and the first tool, holding the grip
    int gripZone() const
    {
        return qRound(strip() * 1.3);
    }

    void layoutButtons()
    {
        const int t = strip();
        if (verticalBar()) {
            m_toggle->setGeometry(0, 0, width(), t);
            return;
        }
        if (m_dock->isFloating()) {
            // both glyphs on the trailing side, as on a floating panel
            const int closeX = isLeftToRight() ? width() - t : 0;
            const int toggleX = isLeftToRight() ? closeX - t : t;
            m_close->setGeometry(closeX, 0, t, t);
            m_toggle->setGeometry(toggleX, 0, t, t);
        } else {
            m_toggle->setGeometry(isLeftToRight() ? 0 : width() - t, 0, t, t);
        }
    }

    void updateToggle()
    {
        m_toggle->setToolTip(m_toolBox->lanes() == 1 ? i18n("Show the toolbar in two columns")
                                                      : i18n("Show the toolbar in one column"));
        m_toggle->update();
    }

    KoToolBox *m_toolBox;
    QDockWidget *m_dock;
    QToolButton *m_toggle;
    QToolButton *m_close;
};

KoToolBoxDocker::KoToolBoxDocker(KoToolBox *toolBox)
    : QDockWidget(i18n("Toolbox"))
    , m_toolBox(toolBox)
    , m_scrollArea(new KoToolBoxScrollArea(toolBox, this))
    , m_titleBar(new KoToolBoxTitleBar(toolBox, this))
{
    setWidget(m_scrollArea);
    setTitleBarWidget(m_titleBar);
    applyLook();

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
    m_titleBar->updateButtons();
    updateSizeConstraints();
}

bool KoToolBoxDocker::event(QEvent *event)
{
    if (event->type() == QEvent::ApplicationPaletteChange) {
        applyLook();
    }
    return QDockWidget::event(event);
}

void KoToolBoxDocker::applyLook()
{
    // the toolbox body is a shade lighter than the theme's panels
    QPalette pal = m_scrollArea->palette();
    pal.setColor(QPalette::Window, KoToolBoxLook::base(qApp->palette()));
    m_scrollArea->setPalette(pal);
    m_scrollArea->setAutoFillBackground(true);
    m_scrollArea->viewport()->setAutoFillBackground(true);
    m_titleBar->update();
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
    m_titleBar->updateButtons();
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
