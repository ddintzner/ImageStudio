/*
 * ImageStudio: the type layer sections of the Properties panel.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "IsTypeProperties.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QColorDialog>
#include <QComboBox>
#include <QDockWidget>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>

#include <klocalizedstring.h>

#include <KisMainWindow.h>
#include <KisTypeLayerUtils.h>
#include <KisViewManager.h>
#include <KoSvgText.h>
#include <kis_action.h>
#include <kis_action_manager.h>
#include <kis_signals_blocker.h>

namespace {
QToolButton *toggle(QWidget *parent, const QString &icon, const QString &tip)
{
    QToolButton *b = new QToolButton(parent);
    b->setAutoRaise(true);
    b->setCheckable(true);
    b->setIcon(KisTypeLayerUtils::icon(icon, parent));
    b->setIconSize(QSize(20, 20));
    b->setFixedSize(30, 28);
    b->setToolTip(tip);
    return b;
}

QLabel *glyph(QWidget *parent, const QString &icon, const QString &tip)
{
    QLabel *l = new QLabel(parent);
    l->setPixmap(KisTypeLayerUtils::icon(icon, parent).pixmap(20, 20));
    l->setToolTip(tip);
    l->setFixedSize(24, 24);
    return l;
}

QComboBox *field(QWidget *parent, int width, bool editable = true)
{
    QComboBox *c = new QComboBox(parent);
    c->setEditable(editable);
    if (editable) c->setInsertPolicy(QComboBox::NoInsert);
    c->setFixedSize(width, 26);
    return c;
}

QToolButton *moreButton(QWidget *parent, const QString &tip)
{
    QToolButton *b = new QToolButton(parent);
    b->setAutoRaise(true);
    b->setText(QStringLiteral("•••"));
    b->setToolTip(tip);
    return b;
}

qreal parseNumber(QString t)
{
    t.remove(QStringLiteral("pt")).remove(QStringLiteral("px"));
    bool ok = false;
    const qreal v = QLocale().toDouble(t.trimmed(), &ok);
    return ok ? v : -1;
}

QString pt(qreal v)
{
    return QString::number(v, 'f', v == qRound(v) ? 0 : 2) + QStringLiteral(" pt");
}

QIcon swatch(const QColor &c, int w, int h)
{
    QPixmap pm(w, h);
    pm.fill(c);
    QPainter p(&pm);
    p.setPen(QColor(0xbb, 0xbb, 0xbb));
    p.drawRect(pm.rect().adjusted(0, 0, -1, -1));
    return QIcon(pm);
}
}

IsTypeProperties::IsTypeProperties(KisViewManager *view, QObject *parent)
    : QObject(parent)
    , m_view(view)
{
}

bool IsTypeProperties::busy() const
{
    QWidget *f = QApplication::focusWidget();
    for (QComboBox *c : {m_family, m_size, m_leading, m_tracking}) {
        if (c && (f == c->lineEdit() || c->view()->isVisible())) return true;
    }
    return (m_style && m_style->view()->isVisible()) || (m_kerning && m_kerning->view()->isVisible());
}

void IsTypeProperties::apply(const KoSvgTextProperties &props)
{
    if (m_updating || !m_view) return;
    KisTypeLayerUtils::applyProperties(m_view, props);
    refresh();
}

QWidget *IsTypeProperties::characterBody()
{
    QWidget *body = new QWidget();
    QGridLayout *g = new QGridLayout(body);
    g->setContentsMargins(0, 0, 0, 0);
    g->setHorizontalSpacing(8);
    g->setVerticalSpacing(10);

    m_family = field(body, 290);
    m_family->addItems(KisTypeLayerUtils::fontFamilies());
    m_family->setToolTip(i18n("Set the font family"));
    g->addWidget(m_family, 0, 0, 1, 4);
    m_style = field(body, 290, false);
    m_style->setToolTip(i18n("Set the font style"));
    g->addWidget(m_style, 1, 0, 1, 4);

    g->addWidget(glyph(body, "size", i18n("Set the font size")), 2, 0);
    m_size = field(body, 100);
    for (int v : {6, 8, 9, 10, 11, 12, 14, 18, 24, 30, 36, 48, 60, 72}) m_size->addItem(pt(v));
    g->addWidget(m_size, 2, 1);
    g->addWidget(glyph(body, "leading", i18n("Set the leading")), 2, 2);
    m_leading = field(body, 100);
    m_leading->addItem(i18n("(Auto)"));
    for (int v : {6, 8, 9, 10, 11, 12, 14, 18, 24, 30, 36, 48, 60, 72}) m_leading->addItem(pt(v));
    g->addWidget(m_leading, 2, 3);

    g->addWidget(glyph(body, "kern", i18n("Set the kerning between two characters")), 3, 0);
    m_kerning = field(body, 100, false);
    m_kerning->addItems({i18n("Metrics"), i18n("Optical"), QStringLiteral("0")});
    g->addWidget(m_kerning, 3, 1);
    g->addWidget(glyph(body, "track", i18n("Set the tracking for the selected characters")), 3, 2);
    m_tracking = field(body, 100);
    for (int v : {-100, -75, -50, -25, -10, -5, 0, 5, 10, 25, 50, 75, 100, 200}) m_tracking->addItem(QString::number(v));
    g->addWidget(m_tracking, 3, 3);

    QLabel *cl = new QLabel(i18n("Color"), body);
    cl->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    g->addWidget(cl, 4, 2);
    m_color = new QToolButton(body);
    m_color->setAutoRaise(true);
    m_color->setIconSize(QSize(92, 20));
    m_color->setFixedSize(100, 26);
    m_color->setToolTip(i18n("Set the text color"));
    g->addWidget(m_color, 4, 3);

    QToolButton *more = moreButton(body, i18n("More character options"));
    g->addWidget(more, 5, 0, 1, 4, Qt::AlignHCenter);
    g->setColumnStretch(4, 1);

    connect(m_family, qOverload<int>(&QComboBox::activated), this, [this](int i) {
        KoSvgTextProperties p;
        const QString family = m_family->itemText(i);
        p.setProperty(KoSvgTextProperties::FontFamiliesId, QStringList{family});
        const QList<KisTypeLayerUtils::FontStyleEntry> styles = KisTypeLayerUtils::fontStyles(family);
        const int si = KisTypeLayerUtils::matchStyle(styles, KisTypeLayerUtils::currentProperties(m_view));
        if (si >= 0) {
            const KoSvgTextProperties s = KisTypeLayerUtils::styleProperties(styles.at(si));
            Q_FOREACH (KoSvgTextProperties::PropertyId id, s.properties()) p.setProperty(id, s.property(id));
        }
        apply(p);
    });
    connect(m_style, qOverload<int>(&QComboBox::activated), this, [this](int i) {
        const QList<KisTypeLayerUtils::FontStyleEntry> styles = KisTypeLayerUtils::fontStyles(m_styleFamily);
        if (i >= 0 && i < styles.size()) apply(KisTypeLayerUtils::styleProperties(styles.at(i)));
    });
    auto sizeEdited = [this]() {
        const qreal v = parseNumber(m_size->lineEdit()->text());
        if (v <= 0 || v > 1296) { refresh(); return; }
        KoSvgTextProperties p;
        p.setFontSize(KoSvgText::CssLengthPercentage(v));
        apply(p);
    };
    connect(m_size->lineEdit(), &QLineEdit::editingFinished, this, sizeEdited);
    connect(m_size, qOverload<int>(&QComboBox::activated), this, [this, sizeEdited](int i) {
        m_size->lineEdit()->setText(m_size->itemText(i));
        sizeEdited();
    });
    auto leadingEdited = [this]() {
        const QString t = m_leading->lineEdit()->text();
        if (t.contains(i18n("Auto")) || t.trimmed().isEmpty()) { apply(KisTypeLayerUtils::leadingProperties(-1)); return; }
        const qreal v = parseNumber(t);
        if (v <= 0) { refresh(); return; }
        apply(KisTypeLayerUtils::leadingProperties(v));
    };
    connect(m_leading->lineEdit(), &QLineEdit::editingFinished, this, leadingEdited);
    connect(m_leading, qOverload<int>(&QComboBox::activated), this, [this, leadingEdited](int i) {
        m_leading->lineEdit()->setText(m_leading->itemText(i));
        leadingEdited();
    });
    connect(m_kerning, qOverload<int>(&QComboBox::activated), this, [this](int i) {
        KoSvgTextProperties p;
        // Optical kerning isn't in the text engine yet; it uses the font's
        p.setProperty(KoSvgTextProperties::KerningId,
                      QVariant::fromValue(i == 2 ? KoSvgText::AutoValue(0) : KoSvgText::AutoValue()));
        apply(p);
    });
    auto trackingEdited = [this]() {
        bool ok = false;
        const int v = m_tracking->lineEdit()->text().trimmed().toInt(&ok);
        if (!ok) { refresh(); return; }
        KoSvgTextProperties p;
        KoSvgText::AutoLengthPercentage spacing;
        if (v != 0) spacing = KoSvgText::AutoLengthPercentage(v / 1000.0, KoSvgText::CssLengthPercentage::Em);
        p.setProperty(KoSvgTextProperties::LetterSpacingId, QVariant::fromValue(spacing));
        apply(p);
    };
    connect(m_tracking->lineEdit(), &QLineEdit::editingFinished, this, trackingEdited);
    connect(m_tracking, qOverload<int>(&QComboBox::activated), this, [this, trackingEdited](int i) {
        m_tracking->lineEdit()->setText(m_tracking->itemText(i));
        trackingEdited();
    });
    connect(m_color, &QToolButton::clicked, this, [this]() {
        const QColor current = KisTypeLayerUtils::color(KisTypeLayerUtils::currentProperties(m_view));
        const QColor c = QColorDialog::getColor(current, m_color, i18n("Color Picker (Text Color)"));
        if (c.isValid()) apply(KisTypeLayerUtils::colorProperties(c));
    });
    connect(more, &QToolButton::clicked, this, [this]() {
        if (!m_view || !m_view->mainWindow()) return;
        if (QDockWidget *d = m_view->mainWindow()->dockWidget("TextProperties")) {
            d->show();
            d->raise();
        }
    });
    return body;
}

QWidget *IsTypeProperties::typeOptionsBody()
{
    using namespace KisTypeLayerUtils;
    QWidget *body = new QWidget();
    QVBoxLayout *v = new QVBoxLayout(body);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(4);
    const QStringList icons = {"opt_allcaps", "opt_smallcaps", "opt_super", "opt_sub", "opt_underline", "opt_strike",
                               "opt_ordinals", "opt_fractions", "opt_liga", "opt_dlig", "opt_swash", "opt_salt",
                               "opt_titl", "opt_calt", "opt_onum"};
    QHBoxLayout *row = nullptr;
    m_options.clear();
    for (int i = 0; i < TypeOptionCount; ++i) {
        if (i == 0 || i == Ligatures) {
            row = new QHBoxLayout();
            row->setSpacing(2);
            v->addLayout(row);
        }
        QToolButton *b = toggle(body, icons.at(i), typeOptionName(TypeOption(i)));
        row->addWidget(b);
        m_options << b;
        connect(b, &QToolButton::clicked, this, [this, i](bool on) {
            apply(typeOptionProperties(currentProperties(m_view), TypeOption(i), on));
        });
        if (i == Fractions || i == OldStyleFigures) row->addStretch(1);
    }
    QToolButton *more = moreButton(body, i18n("More OpenType options"));
    v->addWidget(more, 0, Qt::AlignHCenter);
    connect(more, &QToolButton::clicked, this, [this]() {
        if (!m_view || !m_view->mainWindow()) return;
        if (QDockWidget *d = m_view->mainWindow()->dockWidget("TextProperties")) {
            d->show();
            d->raise();
        }
    });
    return body;
}

QWidget *IsTypeProperties::paragraphBody()
{
    using namespace KisTypeLayerUtils;
    QWidget *body = new QWidget();
    QVBoxLayout *v = new QVBoxLayout(body);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(4);
    QHBoxLayout *row = new QHBoxLayout();
    row->setSpacing(2);
    v->addLayout(row);
    const QList<QPair<QString, QString>> aligns = {
        {"align_l", i18n("Left align text")}, {"align_c", i18n("Center text")}, {"align_r", i18n("Right align text")},
        {"just_l", i18n("Justify last left")}, {"just_c", i18n("Justify last centered")},
        {"just_r", i18n("Justify last right")}, {"just_all", i18n("Justify all")}};
    m_aligns.clear();
    for (int i = 0; i < aligns.size(); ++i) {
        if (i == JustifyLeft) row->addSpacing(16);
        if (i == JustifyAll) row->addSpacing(10);
        QToolButton *b = toggle(body, aligns[i].first, aligns[i].second);
        row->addWidget(b);
        m_aligns << b;
        connect(b, &QToolButton::clicked, this, [this, i]() { apply(alignProperties(i)); });
    }
    row->addStretch(1);
    QToolButton *more = moreButton(body, i18n("More paragraph options"));
    v->addWidget(more, 0, Qt::AlignHCenter);
    connect(more, &QToolButton::clicked, this, [this]() {
        if (!m_view || !m_view->mainWindow()) return;
        if (QDockWidget *d = m_view->mainWindow()->dockWidget("TextProperties")) {
            d->show();
            d->raise();
        }
    });
    return body;
}

QWidget *IsTypeProperties::textToShapeBody()
{
    QWidget *body = new QWidget();
    QVBoxLayout *v = new QVBoxLayout(body);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(8);
    QPushButton *shape = new QPushButton(i18n("Convert to Shape"), body);
    QPushButton *path = new QPushButton(i18n("Create Work Path"), body);
    QPushButton *raster = new QPushButton(i18n("Rasterize Type"), body);
    shape->setEnabled(false);
    path->setEnabled(false);
    shape->setToolTip(i18n("Coming later"));
    path->setToolTip(i18n("Coming later"));
    for (QPushButton *b : {shape, path, raster}) {
        b->setFixedSize(280, 30);
        v->addWidget(b, 0, Qt::AlignLeft);
    }
    connect(raster, &QPushButton::clicked, this, [this]() {
        if (!m_view || !m_view->actionManager()) return;
        if (KisAction *a = m_view->actionManager()->actionByName("convert_to_paint_layer")) a->trigger();
    });
    return body;
}

void IsTypeProperties::refresh()
{
    using namespace KisTypeLayerUtils;
    if (!m_view || m_updating || !m_family || busy()) return;
    m_updating = true;
    const KoSvgTextProperties props = currentProperties(m_view);
    {
        KisSignalsBlocker b(m_family, m_style, m_size, m_leading, m_kerning, m_tracking);
        const QString family = fontFamily(props);
        const int fi = m_family->findText(family, Qt::MatchFixedString);
        if (fi >= 0) m_family->setCurrentIndex(fi);
        m_family->lineEdit()->setText(family);
        const QList<FontStyleEntry> styles = fontStyles(family);
        if (family != m_styleFamily || m_style->count() == 0) {
            m_style->clear();
            Q_FOREACH (const FontStyleEntry &e, styles) m_style->addItem(e.label);
            m_styleFamily = family;
        }
        const int si = matchStyle(styles, props);
        if (si >= 0) m_style->setCurrentIndex(si);
        m_size->lineEdit()->setText(pt(fontSize(props)));
        const qreal lead = leading(props);
        m_leading->lineEdit()->setText(lead < 0 ? i18n("(Auto)") : pt(lead));
        m_kerning->setCurrentIndex(kerning(props));
        m_tracking->lineEdit()->setText(QString::number(tracking(props)));
    }
    m_color->setIcon(swatch(color(props), 92, 20));
    for (int i = 0; i < m_options.size(); ++i) {
        KisSignalsBlocker b(m_options[i]);
        m_options[i]->setChecked(typeOption(props, TypeOption(i)));
    }
    const int a = align(props);
    for (int i = 0; i < m_aligns.size(); ++i) {
        KisSignalsBlocker b(m_aligns[i]);
        m_aligns[i]->setChecked(i == a);
    }
    m_updating = false;
}
