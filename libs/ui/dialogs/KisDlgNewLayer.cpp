/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisDlgNewLayer.h"

#include <QCheckBox>
#include <QComboBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
#include <QStandardItemModel>
#include <QVBoxLayout>

#include <klocalizedstring.h>
#include <KoCompositeOpRegistry.h>

#include "kis_node_view_color_scheme.h"
#include "widgets/KisPopupSliderField.h"

namespace {

// sizes (UI spec, "New Layer dialog")
const int FIELD_HEIGHT = 24;
const int NAME_WIDTH = 200;
const int COLOR_WIDTH = 160;
const int MODE_WIDTH = 160;
const int OPACITY_WIDTH = 52;
const int BUTTON_WIDTH = 88;
const int SWATCH = 16;

struct ModeEntry {
    QString id;
    QString label;
};

// the Layers panel's mode list (KisCompositeOpComboBox, PhotoshopLayerModes),
// in the same groups
QList<QList<ModeEntry>> modeGroups()
{
    return {
        {{COMPOSITE_OVER, i18n("Normal")}, {COMPOSITE_DISSOLVE, i18n("Dissolve")}},
        {{COMPOSITE_DARKEN, i18n("Darken")}, {COMPOSITE_MULT, i18n("Multiply")}, {COMPOSITE_BURN, i18n("Color Burn")},
         {COMPOSITE_LINEAR_BURN, i18n("Linear Burn")}, {COMPOSITE_DARKER_COLOR, i18n("Darker Color")}},
        {{COMPOSITE_LIGHTEN, i18n("Lighten")}, {COMPOSITE_SCREEN, i18n("Screen")}, {COMPOSITE_DODGE, i18n("Color Dodge")},
         {COMPOSITE_LINEAR_DODGE, i18n("Linear Dodge (Add)")}, {COMPOSITE_LIGHTER_COLOR, i18n("Lighter Color")}},
        {{COMPOSITE_OVERLAY, i18n("Overlay")}, {COMPOSITE_SOFT_LIGHT_PHOTOSHOP, i18n("Soft Light")},
         {COMPOSITE_HARD_LIGHT, i18n("Hard Light")}, {COMPOSITE_VIVID_LIGHT, i18n("Vivid Light")},
         {COMPOSITE_LINEAR_LIGHT, i18n("Linear Light")}, {COMPOSITE_PIN_LIGHT, i18n("Pin Light")},
         {COMPOSITE_HARD_MIX_PHOTOSHOP, i18n("Hard Mix")}},
        {{COMPOSITE_DIFF, i18n("Difference")}, {COMPOSITE_EXCLUSION, i18n("Exclusion")},
         {COMPOSITE_SUBTRACT, i18n("Subtract")}, {COMPOSITE_DIVIDE, i18n("Divide")}},
        {{COMPOSITE_HUE, i18n("Hue")}, {COMPOSITE_SATURATION, i18n("Saturation")},
         {COMPOSITE_COLOR, i18n("Color")}, {COMPOSITE_LUMINIZE, i18n("Luminosity")}},
    };
}

QIcon noColorIcon(const QColor &fg)
{
    QPixmap pm(SWATCH, SWATCH);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(fg, 1.2));
    p.drawRect(QRectF(1.5, 1.5, SWATCH - 3, SWATCH - 3));
    p.drawLine(QPointF(4.5, 4.5), QPointF(SWATCH - 4.5, SWATCH - 4.5));
    p.drawLine(QPointF(SWATCH - 4.5, 4.5), QPointF(4.5, SWATCH - 4.5));
    return QIcon(pm);
}

QIcon swatchIcon(const QColor &c)
{
    QPixmap pm(SWATCH, SWATCH);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setPen(QColor(0, 0, 0, 120));
    p.setBrush(c);
    p.drawRect(QRect(1, 1, SWATCH - 3, SWATCH - 3));
    return QIcon(pm);
}

} // namespace

KisDlgNewLayer::KisDlgNewLayer(const QString &defaultName, bool canClip, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(i18n("New Layer"));
    setModal(true);

    const QColor textColor = palette().color(QPalette::WindowText);

    // --- fields
    QLabel *nameLabel = new QLabel(i18n("Name"), this);
    m_name = new QLineEdit(defaultName, this);
    m_name->setFixedSize(NAME_WIDTH, FIELD_HEIGHT);
    m_name->selectAll();
    nameLabel->setBuddy(m_name);

    QLabel *colorLabel = new QLabel(i18n("Color"), this);
    m_color = new QComboBox(this);
    m_color->setFixedSize(COLOR_WIDTH, FIELD_HEIGHT);
    m_color->setIconSize(QSize(SWATCH, SWATCH));
    {
        // classic order; the numbers are the Layers panel's label slots
        const QVector<QColor> labelColors = KisNodeViewColorScheme::instance()->allColorLabels();
        const QList<QPair<QString, int>> colors = {
            {i18n("None"), 0}, {i18n("Red"), 6}, {i18n("Orange"), 4}, {i18n("Yellow"), 3},
            {i18n("Green"), 2}, {i18n("Blue"), 1}, {i18n("Violet"), 7}, {i18n("Gray"), 8},
        };
        for (const auto &c : colors) {
            const QIcon icon = (c.second > 0 && c.second < labelColors.size())
                ? swatchIcon(labelColors[c.second]) : noColorIcon(textColor);
            m_color->addItem(icon, c.first, c.second);
        }
    }
    colorLabel->setBuddy(m_color);

    m_clip = new QCheckBox(i18n("Use previous layer to create clipping mask"), this);
    m_clip->setEnabled(canClip);

    QLabel *modeLabel = new QLabel(i18n("Mode"), this);
    m_mode = new QComboBox(this);
    m_mode->setFixedSize(MODE_WIDTH, FIELD_HEIGHT);
    m_mode->setMaxVisibleItems(40);
    {
        const QList<QList<ModeEntry>> groups = modeGroups();
        for (int g = 0; g < groups.size(); ++g) {
            if (g > 0) m_mode->insertSeparator(m_mode->count());
            for (const ModeEntry &e : groups[g]) {
                m_mode->addItem(e.label, e.id);
            }
        }
    }
    modeLabel->setBuddy(m_mode);

    QLabel *opacityLabel = new QLabel(i18n("Opacity"), this);
    m_opacity = new KisPopupSliderField(this);
    m_opacity->setRange(0, 100, 0);
    m_opacity->setSuffix(i18n(" %"));
    m_opacity->setFieldHeight(FIELD_HEIGHT);
    m_opacity->setFieldWidth(OPACITY_WIDTH);
    m_opacity->setValue(100);
    m_opacity->setScrubLabel(opacityLabel);

    m_fill = new QCheckBox(this);
    m_fillSwatch = new QLabel(this);
    m_fillSwatch->setFixedSize(FIELD_HEIGHT, FIELD_HEIGHT);

    // --- buttons
    QPushButton *ok = new QPushButton(i18n("OK"), this);
    QPushButton *cancel = new QPushButton(i18n("Cancel"), this);
    ok->setDefault(true);
    ok->setFixedWidth(BUTTON_WIDTH);
    cancel->setFixedWidth(BUTTON_WIDTH);
    connect(ok, &QPushButton::clicked, this, &QDialog::accept);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);

    // --- layout
    QGridLayout *grid = new QGridLayout;
    grid->setHorizontalSpacing(10);
    grid->setVerticalSpacing(10);
    const Qt::Alignment labelAlign = Qt::AlignRight | Qt::AlignVCenter;

    QHBoxLayout *nameRow = new QHBoxLayout;
    nameRow->setSpacing(10);
    nameRow->addWidget(m_name);
    nameRow->addSpacing(8);
    nameRow->addWidget(colorLabel);
    nameRow->addWidget(m_color);
    nameRow->addStretch(1);

    QHBoxLayout *modeRow = new QHBoxLayout;
    modeRow->setSpacing(10);
    modeRow->addWidget(m_mode);
    modeRow->addSpacing(8);
    modeRow->addWidget(opacityLabel);
    modeRow->addWidget(m_opacity);
    modeRow->addStretch(1);

    QHBoxLayout *fillRow = new QHBoxLayout;
    fillRow->setSpacing(8);
    fillRow->addWidget(m_fill);
    fillRow->addWidget(m_fillSwatch);
    fillRow->addStretch(1);

    grid->addWidget(nameLabel, 0, 0, labelAlign);
    grid->addLayout(nameRow, 0, 1);
    grid->addWidget(m_clip, 1, 1);
    grid->addItem(new QSpacerItem(0, 6), 2, 1);
    grid->addWidget(modeLabel, 3, 0, labelAlign);
    grid->addLayout(modeRow, 3, 1);
    grid->addLayout(fillRow, 4, 1);

    QVBoxLayout *buttons = new QVBoxLayout;
    buttons->setSpacing(10);
    buttons->addWidget(ok);
    buttons->addWidget(cancel);
    buttons->addStretch(1);

    QHBoxLayout *main = new QHBoxLayout(this);
    main->setContentsMargins(20, 18, 20, 18);
    main->setSpacing(24);
    main->addLayout(grid, 1);
    main->addLayout(buttons);
    main->setSizeConstraint(QLayout::SetFixedSize);

    connect(m_mode, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &KisDlgNewLayer::slotModeChanged);
    slotModeChanged();

    m_name->setFocus();
}

QString KisDlgNewLayer::layerName() const
{
    return m_name->text();
}

int KisDlgNewLayer::colorLabelIndex() const
{
    return m_color->currentData().toInt();
}

void KisDlgNewLayer::setColorLabelIndex(int index)
{
    const int row = m_color->findData(index);
    if (row >= 0) m_color->setCurrentIndex(row);
}

bool KisDlgNewLayer::useAsClippingMask() const
{
    return m_clip->isEnabled() && m_clip->isChecked();
}

QString KisDlgNewLayer::compositeOpId() const
{
    const QString id = m_mode->currentData().toString();
    return id.isEmpty() ? COMPOSITE_OVER : id;
}

void KisDlgNewLayer::setModeById(const QString &compositeOpId)
{
    const int row = m_mode->findData(compositeOpId);
    if (row >= 0) m_mode->setCurrentIndex(row);
}

qreal KisDlgNewLayer::opacityPercent() const
{
    return m_opacity->value();
}

bool KisDlgNewLayer::fillWithNeutralColor() const
{
    return m_fill->isEnabled() && m_fill->isChecked();
}

QColor KisDlgNewLayer::neutralColor() const
{
    return neutralColorForMode(compositeOpId());
}

QColor KisDlgNewLayer::neutralColorForMode(const QString &id)
{
    // the classic editor's rule: darkening modes are neutral on white,
    // lightening and difference modes on black, the contrast group on
    // 50% gray; Normal, Dissolve, Hard Mix and the HSL modes have none
    if (id == COMPOSITE_DARKEN || id == COMPOSITE_MULT || id == COMPOSITE_BURN ||
        id == COMPOSITE_LINEAR_BURN || id == COMPOSITE_DARKER_COLOR || id == COMPOSITE_DIVIDE) {
        return Qt::white;
    }
    if (id == COMPOSITE_LIGHTEN || id == COMPOSITE_SCREEN || id == COMPOSITE_DODGE ||
        id == COMPOSITE_LINEAR_DODGE || id == COMPOSITE_LIGHTER_COLOR ||
        id == COMPOSITE_DIFF || id == COMPOSITE_EXCLUSION || id == COMPOSITE_SUBTRACT) {
        return Qt::black;
    }
    if (id == COMPOSITE_OVERLAY || id == COMPOSITE_SOFT_LIGHT_PHOTOSHOP || id == COMPOSITE_HARD_LIGHT ||
        id == COMPOSITE_VIVID_LIGHT || id == COMPOSITE_LINEAR_LIGHT || id == COMPOSITE_PIN_LIGHT) {
        return QColor(128, 128, 128);
    }
    return QColor();
}

void KisDlgNewLayer::slotModeChanged()
{
    const QColor neutral = neutralColor();
    const bool has = neutral.isValid();
    m_fill->setEnabled(has);
    m_fillSwatch->setEnabled(has);

    if (!has) {
        m_fill->setText(i18n("Fill with neutral color"));
        m_fill->setChecked(false);
    } else {
        QString colorName;
        if (neutral == QColor(Qt::white)) colorName = i18n("white");
        else if (neutral == QColor(Qt::black)) colorName = i18n("black");
        else colorName = i18n("50% gray");
        m_fill->setText(i18nc("Fill with Multiply-neutral color (white)", "Fill with %1-neutral color (%2)",
                              m_mode->currentText(), colorName));
    }

    // the swatch: an empty box when there is no neutral color
    const QColor border = palette().color(QPalette::Mid);
    QPixmap pm(FIELD_HEIGHT, FIELD_HEIGHT);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setPen(has ? border : border.darker(130));
    p.setBrush(has ? QBrush(neutral) : Qt::NoBrush);
    p.drawRoundedRect(QRectF(0.5, 0.5, FIELD_HEIGHT - 1, FIELD_HEIGHT - 1), 3, 3);
    p.end();
    m_fillSwatch->setPixmap(pm);
}
