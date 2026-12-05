/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "KisTypeOptionsBar.h"

#include "KisOptionsBarWidgets.h"
#include "KisTypeLayerUtils.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QButtonGroup>
#include <QColorDialog>
#include <QComboBox>
#include <QDockWidget>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QToolButton>

#include <klocalizedstring.h>

#include "KisMainWindow.h"
#include "KisViewManager.h"
#include "kis_canvas_resource_provider.h"
#include "kis_signals_blocker.h"

namespace {
QLabel *iconLabel(QWidget *parent, const QString &icon, const QString &tip)
{
    QLabel *l = new QLabel(parent);
    l->setPixmap(KisTypeLayerUtils::icon(icon, parent).pixmap(KisOptionsBar::IconSize - 2, KisOptionsBar::IconSize - 2));
    l->setToolTip(tip);
    return l;
}

QString sizeText(qreal pt)
{
    return QString::number(pt, 'f', pt == qRound(pt) ? 0 : 2) + QStringLiteral(" pt");
}

QIcon swatch(const QColor &c)
{
    QPixmap pm(30, 18);
    pm.fill(c);
    QPainter p(&pm);
    p.setPen(QColor(0xbb, 0xbb, 0xbb));
    p.drawRect(pm.rect().adjusted(0, 0, -1, -1));
    return QIcon(pm);
}
}

KisTypeOptionsBar::KisTypeOptionsBar(QWidget *parent)
    : QWidget(parent)
{
    QHBoxLayout *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    auto separator = [this, layout]() {
        layout->addSpacing(2);
        layout->addWidget(KisOptionsBar::makeSeparator(this));
        layout->addSpacing(2);
    };
    auto combo = [this](int width, bool editable) {
        QComboBox *c = new QComboBox(this);
        c->setFixedHeight(KisOptionsBar::ControlHeight - 2);
        c->setMinimumWidth(width);
        c->setMaximumWidth(width);
        c->setEditable(editable);
        if (editable) c->setInsertPolicy(QComboBox::NoInsert);
        return c;
    };

    m_orientation = KisOptionsBar::makeButton(this, KisTypeLayerUtils::icon("orient", this),
                                              i18n("Toggle text orientation"));
    layout->addWidget(m_orientation);
    separator();

    m_family = combo(170, true);
    m_family->setToolTip(i18n("Set the font family"));
    layout->addWidget(m_family);
    m_style = combo(120, false);
    m_style->setToolTip(i18n("Set the font style"));
    layout->addWidget(m_style);
    separator();

    layout->addWidget(iconLabel(this, "size", i18n("Set the font size")));
    m_size = combo(84, true);
    m_size->setToolTip(i18n("Set the font size"));
    for (int pt : {6, 8, 9, 10, 11, 12, 14, 18, 24, 30, 36, 48, 60, 72}) {
        m_size->addItem(sizeText(pt), pt);
    }
    layout->addWidget(m_size);
    separator();

    layout->addWidget(iconLabel(this, "aa", i18n("Set the anti-aliasing method")));
    m_antiAlias = combo(84, false);
    m_antiAlias->setToolTip(i18n("Set the anti-aliasing method"));
    m_antiAlias->addItems({i18n("None"), i18n("Sharp"), i18n("Crisp"), i18n("Strong"), i18n("Smooth")});
    layout->addWidget(m_antiAlias);
    separator();

    m_align = new QButtonGroup(this);
    m_align->setExclusive(true);
    const QList<QPair<QString, QString>> aligns = {
        {"align_l", i18n("Left align text")}, {"align_c", i18n("Center text")}, {"align_r", i18n("Right align text")}};
    for (int i = 0; i < aligns.size(); ++i) {
        QToolButton *b = KisOptionsBar::makeButton(this, KisTypeLayerUtils::icon(aligns[i].first, this), aligns[i].second, true);
        m_align->addButton(b, i);
        layout->addWidget(b);
    }
    separator();

    m_color = new QToolButton(this);
    m_color->setAutoRaise(true);
    m_color->setIconSize(QSize(30, 18));
    m_color->setFixedSize(38, KisOptionsBar::ControlHeight + 2);
    m_color->setToolTip(i18n("Set the text color"));
    m_color->setFocusPolicy(Qt::NoFocus);
    layout->addWidget(m_color);
    separator();

    m_warp = KisOptionsBar::makeButton(this, KisTypeLayerUtils::icon("warp", this), i18n("Create warped text (coming later)"));
    m_warp->setEnabled(false);
    layout->addWidget(m_warp);
    m_panels = KisOptionsBar::makeButton(this, KisTypeLayerUtils::icon("panels", this),
                                         i18n("Toggle the Character and Paragraph panels"));
    layout->addWidget(m_panels);

    layout->addStretch(1);
    m_cancel = KisOptionsBar::makeButton(this, KisTypeLayerUtils::icon("cancel", this), i18n("Cancel any current edits (Esc)"));
    m_commit = KisOptionsBar::makeButton(this, KisTypeLayerUtils::icon("commit", this), i18n("Commit any current edits (Ctrl+Enter)"));
    layout->addWidget(m_cancel);
    layout->addWidget(m_commit);
    layout->addSpacing(6);

    connect(m_orientation, &QToolButton::clicked, this, [this]() {
        if (!m_view) return;
        const bool vertical = KisTypeLayerUtils::isVertical(KisTypeLayerUtils::currentProperties(m_view));
        KisTypeLayerUtils::applyProperties(m_view, KisTypeLayerUtils::orientationProperties(!vertical));
        refresh();
    });
    connect(m_family, qOverload<int>(&QComboBox::activated), this, [this](int i) {
        applyFamily(m_family->itemText(i));
    });
    connect(m_family->lineEdit(), &QLineEdit::editingFinished, this, [this]() {
        applyFamily(m_family->lineEdit()->text());
    });
    connect(m_style, qOverload<int>(&QComboBox::activated), this, [this](int i) { applyStyle(i); });
    connect(m_size, qOverload<int>(&QComboBox::activated), this, [this](int i) { applySize(m_size->itemText(i)); });
    connect(m_size->lineEdit(), &QLineEdit::editingFinished, this, [this]() { applySize(m_size->lineEdit()->text()); });
    connect(m_antiAlias, qOverload<int>(&QComboBox::activated), this, [this](int i) {
        if (m_updating || !m_view) return;
        KisTypeLayerUtils::applyProperties(m_view, KisTypeLayerUtils::antiAliasProperties(i));
    });
    connect(m_align, &QButtonGroup::idClicked, this, [this](int id) {
        if (m_updating || !m_view) return;
        KisTypeLayerUtils::applyProperties(m_view, KisTypeLayerUtils::alignProperties(id));
    });
    connect(m_color, &QToolButton::clicked, this, &KisTypeOptionsBar::pickColor);
    connect(m_panels, &QToolButton::clicked, this, &KisTypeOptionsBar::togglePanels);
    connect(m_cancel, &QToolButton::clicked, this, [this]() {
        KisTypeLayerUtils::cancelEdit(m_view);
        refresh();
    });
    connect(m_commit, &QToolButton::clicked, this, [this]() {
        KisTypeLayerUtils::commitEdit(m_view);
        refresh();
    });

    // the text engine has no change signal for undo on an unselected
    // layer, so the bar also re-reads its values while it is shown
    m_refreshTimer.setInterval(400);
    connect(&m_refreshTimer, &QTimer::timeout, this, &KisTypeOptionsBar::refresh);
}

void KisTypeOptionsBar::setViewManager(KisViewManager *view)
{
    m_view = view;
    if (view && view->canvasResourceProvider()) {
        KisCanvasResourceProvider *provider = view->canvasResourceProvider();
        connect(provider, &KisCanvasResourceProvider::sigTextPropertiesChanged, this, &KisTypeOptionsBar::refresh, Qt::UniqueConnection);
        connect(provider, &KisCanvasResourceProvider::sigCharacterPropertiesChanged, this, &KisTypeOptionsBar::refresh, Qt::UniqueConnection);
        connect(provider, &KisCanvasResourceProvider::sigNodeChanged, this, &KisTypeOptionsBar::refresh, Qt::UniqueConnection);
    }
}

void KisTypeOptionsBar::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    refresh();
    m_refreshTimer.start();
}

void KisTypeOptionsBar::hideEvent(QHideEvent *event)
{
    m_refreshTimer.stop();
    QWidget::hideEvent(event);
}

bool KisTypeOptionsBar::userIsEditingAField() const
{
    QWidget *f = QApplication::focusWidget();
    return f && (f == m_family->lineEdit() || f == m_size->lineEdit() || m_family->view()->isVisible() ||
                 m_style->view()->isVisible() || m_size->view()->isVisible() || m_antiAlias->view()->isVisible());
}

void KisTypeOptionsBar::refresh()
{
    if (!isVisible() || !m_view || m_updating || userIsEditingAField()) return;
    m_updating = true;
    const KoSvgTextProperties props = KisTypeLayerUtils::currentProperties(m_view);

    {
        KisSignalsBlocker b(m_family, m_style, m_size, m_antiAlias);

        if (m_family->count() == 0) {
            m_family->addItems(KisTypeLayerUtils::fontFamilies());
        }
        const QString family = KisTypeLayerUtils::fontFamily(props);
        const int fi = m_family->findText(family, Qt::MatchFixedString);
        if (fi >= 0) m_family->setCurrentIndex(fi);
        m_family->lineEdit()->setText(family);

        if (family != m_styleFamily || m_style->count() == 0) {
            m_style->clear();
            Q_FOREACH (const KisTypeLayerUtils::FontStyleEntry &e, KisTypeLayerUtils::fontStyles(family)) {
                m_style->addItem(e.label);
            }
            m_styleFamily = family;
        }
        const int si = KisTypeLayerUtils::matchStyle(KisTypeLayerUtils::fontStyles(family), props);
        if (si >= 0) m_style->setCurrentIndex(si);

        m_size->lineEdit()->setText(sizeText(KisTypeLayerUtils::fontSize(props)));
        m_antiAlias->setCurrentIndex(KisTypeLayerUtils::antiAlias(props));
    }

    const int a = KisTypeLayerUtils::align(props);
    const int id = a == KisTypeLayerUtils::AlignCenter || a == KisTypeLayerUtils::JustifyCenter ? 1
                 : a == KisTypeLayerUtils::AlignRight || a == KisTypeLayerUtils::JustifyRight ? 2 : 0;
    if (QAbstractButton *b = m_align->button(id)) {
        KisSignalsBlocker blocker(b);
        b->setChecked(true);
    }
    m_color->setIcon(swatch(KisTypeLayerUtils::color(props)));

    const bool editing = KisTypeLayerUtils::isEditing(m_view);
    m_cancel->setVisible(editing);
    m_commit->setVisible(editing);
    if (QDockWidget *dock = m_view->mainWindow() ? m_view->mainWindow()->dockWidget("TextProperties") : nullptr) {
        m_panels->setCheckable(true);
        m_panels->setChecked(dock->isVisible());
    }
    m_updating = false;
}

void KisTypeOptionsBar::applyFamily(const QString &family)
{
    if (m_updating || !m_view || family.isEmpty()) return;
    if (m_family->findText(family, Qt::MatchFixedString) < 0) {
        refresh();   // not an installed font: put the old name back
        return;
    }
    KoSvgTextProperties p;
    p.setProperty(KoSvgTextProperties::FontFamiliesId, QStringList{family});
    // keep the style when the new family has it, like the classic editor
    const KoSvgTextProperties current = KisTypeLayerUtils::currentProperties(m_view);
    const QList<KisTypeLayerUtils::FontStyleEntry> styles = KisTypeLayerUtils::fontStyles(family);
    const int si = KisTypeLayerUtils::matchStyle(styles, current);
    if (si >= 0) {
        const KoSvgTextProperties style = KisTypeLayerUtils::styleProperties(styles.at(si));
        Q_FOREACH (KoSvgTextProperties::PropertyId id, style.properties()) {
            p.setProperty(id, style.property(id));
        }
    }
    KisTypeLayerUtils::applyProperties(m_view, p);
    refresh();
}

void KisTypeOptionsBar::applyStyle(int index)
{
    if (m_updating || !m_view) return;
    const QList<KisTypeLayerUtils::FontStyleEntry> styles = KisTypeLayerUtils::fontStyles(m_styleFamily);
    if (index < 0 || index >= styles.size()) return;
    KisTypeLayerUtils::applyProperties(m_view, KisTypeLayerUtils::styleProperties(styles.at(index)));
}

void KisTypeOptionsBar::applySize(const QString &text)
{
    if (m_updating || !m_view) return;
    QString t = text;
    t.remove(QStringLiteral("pt")).remove(QStringLiteral("px"));
    bool ok = false;
    const qreal pt = QLocale().toDouble(t.trimmed(), &ok);
    if (!ok || pt <= 0 || pt > 1296) {   // the classic editor's limit
        refresh();
        return;
    }
    KoSvgTextProperties p;
    p.setFontSize(KoSvgText::CssLengthPercentage(pt));
    KisTypeLayerUtils::applyProperties(m_view, p);
    refresh();
}

void KisTypeOptionsBar::pickColor()
{
    if (!m_view) return;
    const QColor current = KisTypeLayerUtils::color(KisTypeLayerUtils::currentProperties(m_view));
    const QColor c = QColorDialog::getColor(current, this, i18n("Color Picker (Text Color)"));
    if (!c.isValid()) return;
    KisTypeLayerUtils::applyProperties(m_view, KisTypeLayerUtils::colorProperties(c));
    refresh();
}

void KisTypeOptionsBar::togglePanels()
{
    if (!m_view || !m_view->mainWindow()) return;
    if (QDockWidget *dock = m_view->mainWindow()->dockWidget("TextProperties")) {
        dock->setVisible(!dock->isVisible());
        if (dock->isVisible()) dock->raise();
    }
    refresh();
}
