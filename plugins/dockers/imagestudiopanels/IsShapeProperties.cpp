/*
 * ImageStudio: the shape layer sections of the Properties panel.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "IsShapeProperties.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QStandardItemModel>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidgetAction>

#include <klocalizedstring.h>
#include <kis_icon_utils.h>

#include <KisShapeLayerUtils.h>
#include <kis_node.h>
#include <KisViewManager.h>
#include <widgets/KisShapeStylePopups.h>

using namespace KisShapeLayerUtils;

namespace {
QToolButton *swatchButton(QWidget *parent, const QString &tip, int width)
{
    QToolButton *b = new QToolButton(parent);
    b->setToolTip(tip);
    b->setPopupMode(QToolButton::InstantPopup);
    b->setFixedSize(width, 26);
    b->setIconSize(QSize(width - 20, 18));
    b->setMenu(new QMenu(b));
    return b;
}

void addPopup(QToolButton *b, QWidget *popup)
{
    QWidgetAction *wa = new QWidgetAction(b->menu());
    popup->setParent(b->menu());
    wa->setDefaultWidget(popup);
    b->menu()->addAction(wa);
}

QComboBox *combo(QWidget *parent, const QStringList &items)
{
    QComboBox *c = new QComboBox(parent);
    c->addItems(items);
    c->setFixedSize(92, 26);
    return c;
}

Style currentStyle(KisViewManager *view)
{
    const KisNodeList layers = selectedShapeLayers(view);
    return layers.isEmpty() ? nextStyle(view) : styleOf(layers.first());
}
}

IsShapeProperties::IsShapeProperties(KisViewManager *view, QObject *parent)
    : QObject(parent)
    , m_view(view)
{
}

QWidget *IsShapeProperties::appearanceBody()
{
    QWidget *body = new QWidget();
    QVBoxLayout *v = new QVBoxLayout(body);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(8);

    QHBoxLayout *row1 = new QHBoxLayout();
    row1->setSpacing(6);
    m_fill = swatchButton(body, i18n("Set shape fill type"), 46);
    m_stroke = swatchButton(body, i18n("Set shape stroke type"), 46);
    m_width = new QDoubleSpinBox(body);
    m_width->setRange(0, 288);
    m_width->setDecimals(1);
    m_width->setSuffix(i18n(" px"));
    m_width->setFixedSize(76, 26);
    m_width->setToolTip(i18n("Set shape stroke width"));
    m_strokeType = swatchButton(body, i18n("Set shape stroke type"), 70);
    row1->addWidget(m_fill);
    row1->addWidget(m_stroke);
    row1->addWidget(m_width);
    row1->addWidget(m_strokeType);
    row1->addStretch(1);
    v->addLayout(row1);

    QHBoxLayout *row2 = new QHBoxLayout();
    row2->setSpacing(6);
    m_align = combo(body, {i18n("Inside"), i18n("Center"), i18n("Outside")});
    if (QStandardItemModel *m = qobject_cast<QStandardItemModel *>(m_align->model())) {
        m->item(0)->setEnabled(false);   // only centered strokes draw yet
        m->item(2)->setEnabled(false);
    }
    m_align->setToolTip(i18n("Set shape stroke alignment"));
    m_caps = combo(body, {i18n("Butt"), i18n("Round"), i18n("Square")});
    m_caps->setToolTip(i18n("Set shape stroke line caps"));
    m_corners = combo(body, {i18n("Miter"), i18n("Round"), i18n("Bevel")});
    m_corners->setToolTip(i18n("Set shape stroke line corners"));
    row2->addWidget(m_align);
    row2->addWidget(m_caps);
    row2->addWidget(m_corners);
    row2->addStretch(1);
    v->addLayout(row2);

    KisShapeFillPopup *fillPopup = new KisShapeFillPopup(i18n("Color Picker (Fill Color)"));
    addPopup(m_fill, fillPopup);
    connect(m_fill->menu(), &QMenu::aboutToShow, fillPopup, [this, fillPopup]() {
        const Style s = currentStyle(m_view);
        fillPopup->setCurrent(s.fillNone, s.fill);
    });
    connect(fillPopup, &KisShapeFillPopup::picked, this, [this](bool none, const QColor &c) {
        Style s = currentStyle(m_view);
        s.fillNone = none;
        s.fill = c;
        applyToSelection(m_view, s, FieldFill);
        m_fill->menu()->hide();
        refresh();
    });

    KisShapeFillPopup *strokePopup = new KisShapeFillPopup(i18n("Color Picker (Stroke Color)"));
    addPopup(m_stroke, strokePopup);
    connect(m_stroke->menu(), &QMenu::aboutToShow, strokePopup, [this, strokePopup]() {
        const Style s = currentStyle(m_view);
        strokePopup->setCurrent(s.strokeNone, s.stroke);
    });
    connect(strokePopup, &KisShapeFillPopup::picked, this, [this](bool none, const QColor &c) {
        Style s = currentStyle(m_view);
        s.strokeNone = none;
        s.stroke = c;
        applyToSelection(m_view, s, FieldStroke);
        m_stroke->menu()->hide();
        refresh();
    });

    KisShapeStrokePopup *typePopup = new KisShapeStrokePopup();
    addPopup(m_strokeType, typePopup);
    connect(m_strokeType->menu(), &QMenu::aboutToShow, typePopup, [this, typePopup]() {
        const Style s = currentStyle(m_view);
        typePopup->setCurrent(s.strokeType, s.strokeAlign, s.cap, s.join, s.dash, s.gap);
    });
    connect(typePopup, &KisShapeStrokePopup::changed, this,
            [this](int type, int align, int cap, int join, qreal dash, qreal gap) {
        Style s = currentStyle(m_view);
        s.strokeType = type;
        s.strokeAlign = align;
        s.cap = cap;
        s.join = join;
        s.dash = dash;
        s.gap = gap;
        applyToSelection(m_view, s, FieldStrokeType | FieldStrokeOptions);
        refresh();
    });

    connect(m_width, &QDoubleSpinBox::editingFinished, this, [this]() { applyStyleFields(FieldStrokeWidth); });
    for (QComboBox *c : {m_align, m_caps, m_corners}) {
        connect(c, QOverload<int>::of(&QComboBox::activated), this, [this]() { applyStyleFields(FieldStrokeOptions); });
    }
    return body;
}

void IsShapeProperties::applyStyleFields(int fields)
{
    if (m_updating || !m_view) return;
    Style s = currentStyle(m_view);
    if (fields & FieldStrokeWidth) s.strokeWidth = m_width->value();
    if (fields & FieldStrokeOptions) {
        s.strokeAlign = m_align->currentIndex();
        s.cap = m_caps->currentIndex();
        s.join = m_corners->currentIndex();
    }
    applyToSelection(m_view, s, fields);
}

QWidget *IsShapeProperties::cornersBody()
{
    const KisNodeList layers = selectedShapeLayers(m_view);
    if (layers.isEmpty() || cornerRadius(layers.first()) < 0) return nullptr;

    QWidget *body = new QWidget();
    QHBoxLayout *h = new QHBoxLayout(body);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(6);
    QLabel *icon = new QLabel(body);
    icon->setPixmap(KisIconUtils::loadIcon("krita_tool_rectangle").pixmap(18, 18));
    icon->setToolTip(i18n("Corner radius"));
    h->addWidget(icon);
    m_radius = new QDoubleSpinBox(body);
    m_radius->setRange(0, 30000);
    m_radius->setDecimals(0);
    m_radius->setSuffix(i18n(" px"));
    m_radius->setFixedSize(90, 26);
    m_radius->setToolTip(i18n("All four corners share one radius for now"));
    h->addWidget(m_radius);
    h->addStretch(1);
    connect(m_radius, &QDoubleSpinBox::editingFinished, this, [this]() {
        if (!m_updating && m_view) setCornerRadius(m_view, m_radius->value());
    });
    return body;
}

QWidget *IsShapeProperties::pathOperationsBody()
{
    QWidget *body = new QWidget();
    QHBoxLayout *h = new QHBoxLayout(body);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(4);
    const QStringList icons = {"shape_path_op_combine", "shape_path_op_subtract", "shape_path_op_intersect",
                               "shape_path_op_exclude"};
    const QStringList tips = {i18n("Combine Shapes"), i18n("Subtract Front Shape"), i18n("Intersect Shape Areas"),
                              i18n("Exclude Overlapping Shapes")};
    for (int i = 0; i < icons.size(); ++i) {
        QToolButton *b = new QToolButton(body);
        b->setAutoRaise(true);
        b->setIcon(KisIconUtils::loadIcon(icons[i]));
        b->setIconSize(QSize(20, 20));
        b->setFixedSize(30, 28);
        b->setToolTip(tips[i] + QLatin1Char('\n') + i18n("Sets how the next shape drawn on this layer combines with it"));
        connect(b, &QToolButton::clicked, this, [i]() { setPathOperation(i); });
        h->addWidget(b);
    }
    h->addSpacing(8);
    QPushButton *merge = new QPushButton(i18n("Merge Components"), body);
    merge->setToolTip(i18n("Turn this layer's shapes into one path"));
    connect(merge, &QPushButton::clicked, this, [this]() {
        if (m_view) mergeComponents(m_view);
    });
    h->addWidget(merge);
    h->addStretch(1);
    return body;
}

void IsShapeProperties::refresh()
{
    if (!m_view || !m_fill) return;
    m_updating = true;
    const Style s = currentStyle(m_view);
    m_fill->setIcon(QIcon(QPixmap::fromImage(KisShapeFillPopup::swatchImage(s.fillNone, s.fill, m_fill->iconSize()))));
    m_stroke->setIcon(QIcon(QPixmap::fromImage(KisShapeFillPopup::swatchImage(s.strokeNone, s.stroke, m_stroke->iconSize()))));
    m_strokeType->setIcon(QIcon(QPixmap::fromImage(KisShapeStrokePopup::strokeTypeImage(
        s.strokeType, m_strokeType->iconSize(), m_strokeType->palette().color(QPalette::ButtonText)))));
    if (!m_width->hasFocus()) m_width->setValue(s.strokeWidth);
    m_align->setCurrentIndex(s.strokeAlign);
    m_caps->setCurrentIndex(s.cap);
    m_corners->setCurrentIndex(s.join);
    if (m_radius && !m_radius->hasFocus()) {
        const KisNodeList layers = selectedShapeLayers(m_view);
        const qreal r = layers.isEmpty() ? -1 : cornerRadius(layers.first());
        m_radius->setEnabled(r >= 0);
        if (r >= 0) m_radius->setValue(r);
    }
    m_updating = false;
}
