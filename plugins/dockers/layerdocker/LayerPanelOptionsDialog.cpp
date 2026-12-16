/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "LayerPanelOptionsDialog.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPushButton>
#include <QRadioButton>
#include <QVBoxLayout>

#include <klocalizedstring.h>

namespace {

// Our own sample picture for the size choices: a sun over two hills.
QPixmap samplePicture(int size)
{
    const int w = size, h = size;
    QPixmap pm(w, h);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    QLinearGradient sky(0, 0, 0, h);
    sky.setColorAt(0, QColor(0x9a, 0x9a, 0x9a));
    sky.setColorAt(1, QColor(0xe4, 0xe4, 0xe4));
    p.fillRect(pm.rect(), sky);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0xfa, 0xfa, 0xfa));
    p.drawEllipse(QPointF(w * 0.68, h * 0.30), w * 0.13, w * 0.13);
    QPainterPath far;
    far.moveTo(0, h * 0.70);
    far.cubicTo(w * 0.25, h * 0.42, w * 0.55, h * 0.62, w, h * 0.50);
    far.lineTo(w, h);
    far.lineTo(0, h);
    p.setBrush(QColor(0x6e, 0x6e, 0x6e));
    p.drawPath(far);
    QPainterPath near;
    near.moveTo(0, h * 0.86);
    near.cubicTo(w * 0.35, h * 0.68, w * 0.70, h * 0.92, w, h * 0.78);
    near.lineTo(w, h);
    near.lineTo(0, h);
    p.setBrush(QColor(0x3c, 0x3c, 0x3c));
    p.drawPath(near);
    return pm;
}

QWidget *sizeChoice(QRadioButton *button, int px)
{
    QWidget *row = new QWidget();
    QHBoxLayout *l = new QHBoxLayout(row);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(14);
    l->addWidget(button, 0, Qt::AlignVCenter);
    if (px > 0) {
        QLabel *pic = new QLabel(row);
        pic->setPixmap(samplePicture(px));
        l->addWidget(pic, 0, Qt::AlignVCenter);
    }
    l->addStretch(1);
    return row;
}

} // namespace

LayerPanelOptionsDialog::LayerPanelOptionsDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(i18n("Layers Panel Options"));

    // ---- Thumbnail Size ----------------------------------------------------
    QGroupBox *sizeBox = new QGroupBox(i18n("Thumbnail Size"), this);
    QVBoxLayout *sizeLayout = new QVBoxLayout(sizeBox);
    sizeLayout->setContentsMargins(28, 14, 28, 14);
    sizeLayout->setSpacing(10);
    m_none = new QRadioButton(i18n("None"), sizeBox);
    m_none->setEnabled(false);
    m_none->setToolTip(i18n("Not available yet"));
    m_small = new QRadioButton(sizeBox);
    m_medium = new QRadioButton(sizeBox);
    m_large = new QRadioButton(sizeBox);
    m_small->setToolTip(i18n("Small thumbnails"));
    m_medium->setToolTip(i18n("Medium thumbnails"));
    m_large->setToolTip(i18n("Large thumbnails"));
    sizeLayout->addWidget(sizeChoice(m_none, 0));
    sizeLayout->addWidget(sizeChoice(m_small, SmallThumbnail + 14));
    sizeLayout->addWidget(sizeChoice(m_medium, MediumThumbnail + 34));
    sizeLayout->addWidget(sizeChoice(m_large, LargeThumbnail + 42));
    QButtonGroup *sizes = new QButtonGroup(this);
    for (QRadioButton *b : {m_none, m_small, m_medium, m_large}) sizes->addButton(b);

    // ---- Thumbnail Contents --------------------------------------------------
    QGroupBox *contentsBox = new QGroupBox(i18n("Thumbnail Contents"), this);
    QVBoxLayout *contentsLayout = new QVBoxLayout(contentsBox);
    contentsLayout->setContentsMargins(28, 14, 28, 14);
    contentsLayout->setSpacing(10);
    m_layerBounds = new QRadioButton(i18n("Layer Bounds"), contentsBox);
    m_layerBounds->setEnabled(false);
    m_layerBounds->setToolTip(i18n("Not available yet"));
    m_entireDocument = new QRadioButton(i18n("Entire Document"), contentsBox);
    m_entireDocument->setChecked(true);
    contentsLayout->addWidget(m_layerBounds);
    contentsLayout->addWidget(m_entireDocument);

    // ---- check boxes -----------------------------------------------------------
    // The engine can't do these yet; they show the planned defaults.
    auto planned = [this](const QString &text, bool on) {
        QCheckBox *c = new QCheckBox(text, this);
        c->setChecked(on);
        c->setEnabled(false);
        c->setToolTip(i18n("Not available yet"));
        return c;
    };
    m_defaultMasks = planned(i18n("Use Default Masks on Fill Layers"), true);
    m_expandEffects = planned(i18n("Expand New Effects"), true);
    m_addCopy = planned(i18n("Add “copy” to Copied Layers and Groups"), true);
    m_previewReorder = planned(i18n("Preview on canvas when reordering layers"), true);
    m_maskBadges = planned(i18n("Show layer mask badges"), false);

    QVBoxLayout *left = new QVBoxLayout();
    left->setSpacing(14);
    left->addWidget(sizeBox);
    left->addWidget(contentsBox);
    left->addSpacing(4);
    for (QCheckBox *c : {m_defaultMasks, m_expandEffects, m_addCopy, m_previewReorder, m_maskBadges}) {
        left->addWidget(c);
    }

    // ---- OK / Cancel on the right ------------------------------------------------
    QVBoxLayout *right = new QVBoxLayout();
    right->setSpacing(10);
    QPushButton *ok = new QPushButton(i18n("OK"), this);
    QPushButton *cancel = new QPushButton(i18n("Cancel"), this);
    ok->setDefault(true);
    ok->setMinimumWidth(90);
    cancel->setMinimumWidth(90);
    connect(ok, &QPushButton::clicked, this, &QDialog::accept);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    right->addWidget(ok);
    right->addWidget(cancel);
    right->addStretch(1);

    QHBoxLayout *main = new QHBoxLayout(this);
    main->setContentsMargins(16, 16, 16, 16);
    main->setSpacing(24);
    main->addLayout(left, 1);
    main->addLayout(right);
}

void LayerPanelOptionsDialog::setThumbnailSize(int px)
{
    if (px <= (SmallThumbnail + MediumThumbnail) / 2) {
        m_small->setChecked(true);
    } else if (px <= (MediumThumbnail + LargeThumbnail) / 2) {
        m_medium->setChecked(true);
    } else {
        m_large->setChecked(true);
    }
}

int LayerPanelOptionsDialog::thumbnailSize() const
{
    if (m_small->isChecked()) return SmallThumbnail;
    if (m_medium->isChecked()) return MediumThumbnail;
    return LargeThumbnail;
}
