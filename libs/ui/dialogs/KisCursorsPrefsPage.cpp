/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "KisCursorsPrefsPage.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPixmap>
#include <QRadioButton>
#include <QVBoxLayout>

#include <klocalizedstring.h>

#include <KoColor.h>
#include <KoColorSpaceRegistry.h>
#include <kis_color_button.h>
#include <kis_icon.h>

#include "tool/KisImageStudioCursors.h"

namespace C = KisImageStudioCursors;

namespace {
const int SampleSize = 48;

QPixmap crosshair()
{
    QPixmap pm(SampleSize, SampleSize);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    const int c = SampleSize / 2;
    for (int pass = 0; pass < 2; pass++) {
        p.setPen(QPen(pass ? Qt::black : Qt::white, pass ? 1 : 3));
        p.drawLine(c - 9, c, c - 2, c);
        p.drawLine(c + 2, c, c + 9, c);
        p.drawLine(c, c - 9, c, c - 2);
        p.drawLine(c, c + 2, c, c + 9);
    }
    return pm;
}

QPixmap brushTip(qreal radius, bool withCrosshair)
{
    QPixmap pm(SampleSize, SampleSize);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QPointF c(SampleSize / 2.0, SampleSize / 2.0);
    p.setPen(QPen(Qt::white, 3));
    p.drawEllipse(c, radius, radius);
    p.setPen(QPen(Qt::black, 1));
    p.drawEllipse(c, radius, radius);
    if (withCrosshair) {
        p.setRenderHint(QPainter::Antialiasing, false);
        p.drawLine(QPointF(c.x() - 4, c.y()), QPointF(c.x() + 4, c.y()));
        p.drawLine(QPointF(c.x(), c.y() - 4), QPointF(c.x(), c.y() + 4));
    }
    return pm;
}
}

KisCursorsPrefsPage::KisCursorsPrefsPage(QWidget *parent)
    : QWidget(parent)
{
    QVBoxLayout *layout = new QVBoxLayout(this);
    QHBoxLayout *groups = new QHBoxLayout();

    // Painting Cursors
    QGroupBox *paintingBox = new QGroupBox(i18n("Painting Cursors"), this);
    QVBoxLayout *pl = new QVBoxLayout(paintingBox);
    m_paintingSample = new QLabel(paintingBox);
    m_paintingSample->setFixedSize(SampleSize, SampleSize);
    pl->addWidget(m_paintingSample, 0, Qt::AlignHCenter);
    m_painting = new QButtonGroup(this);
    const QList<QPair<int, QString>> paintingChoices = {
        {C::Standard, i18n("Standard")},
        {C::Precise, i18n("Precise")},
        {C::NormalBrushTip, i18n("Normal Brush Tip")},
        {C::FullSizeBrushTip, i18n("Full Size Brush Tip")},
    };
    for (const auto &choice : paintingChoices) {
        QRadioButton *button = new QRadioButton(choice.second, paintingBox);
        m_painting->addButton(button, choice.first);
        pl->addWidget(button);
    }
    m_crosshairInTip = new QCheckBox(i18n("Show Crosshair in Brush Tip"), paintingBox);
    m_crosshairWhilePainting = new QCheckBox(i18n("Show Only Crosshair While Painting"), paintingBox);
    pl->addSpacing(6);
    pl->addWidget(m_crosshairInTip);
    pl->addWidget(m_crosshairWhilePainting);
    pl->addStretch(1);
    groups->addWidget(paintingBox, 1);

    // Other Cursors
    QGroupBox *otherBox = new QGroupBox(i18n("Other Cursors"), this);
    QVBoxLayout *ol = new QVBoxLayout(otherBox);
    m_otherSample = new QLabel(otherBox);
    m_otherSample->setFixedSize(SampleSize, SampleSize);
    ol->addWidget(m_otherSample, 0, Qt::AlignHCenter);
    m_other = new QButtonGroup(this);
    QRadioButton *standard = new QRadioButton(i18n("Standard"), otherBox);
    QRadioButton *precise = new QRadioButton(i18n("Precise"), otherBox);
    m_other->addButton(standard, 0);
    m_other->addButton(precise, 1);
    ol->addWidget(standard);
    ol->addWidget(precise);
    ol->addStretch(1);
    groups->addWidget(otherBox, 1);

    layout->addLayout(groups);

    // Brush Preview
    QGroupBox *previewBox = new QGroupBox(i18n("Brush Preview"), this);
    QFormLayout *fl = new QFormLayout(previewBox);
    m_previewColor = new KisColorButton(previewBox);
    m_previewColor->setFixedSize(40, 22);
    fl->addRow(i18n("Color:"), m_previewColor);
    layout->addWidget(previewBox);

    QLabel *note = new QLabel(i18n("Caps Lock switches a painting cursor to Precise while it is on."), this);
    note->setWordWrap(true);
    layout->addWidget(note);
    layout->addStretch(1);

    connect(m_painting, &QButtonGroup::idClicked, this, [this]() { updateSamples(); });
    connect(m_other, &QButtonGroup::idClicked, this, [this]() { updateSamples(); });
    connect(m_crosshairInTip, &QCheckBox::toggled, this, [this]() { updateSamples(); });

    load(false);
}

void KisCursorsPrefsPage::updateSamples()
{
    const int painting = m_painting->checkedId();
    const bool tip = painting == C::NormalBrushTip || painting == C::FullSizeBrushTip;
    m_crosshairInTip->setEnabled(tip);
    m_crosshairWhilePainting->setEnabled(tip);

    QPixmap sample;
    switch (painting) {
    case C::Standard:
        sample = KisIconUtils::loadIcon("krita_tool_freehand").pixmap(24, 24);
        break;
    case C::Precise:
        sample = crosshair();
        break;
    case C::FullSizeBrushTip:
        sample = brushTip(20, m_crosshairInTip->isChecked());
        break;
    case C::NormalBrushTip:
    default:
        sample = brushTip(13, m_crosshairInTip->isChecked());
        break;
    }
    m_paintingSample->setPixmap(sample);
    m_otherSample->setPixmap(m_other->checkedId() == 1 ? crosshair()
                                                       : KisIconUtils::loadIcon("tool_rect_selection").pixmap(24, 24));
}

void KisCursorsPrefsPage::load(bool defaults)
{
    const int painting = defaults ? int(C::NormalBrushTip) : int(C::paintingCursor());
    if (QAbstractButton *b = m_painting->button(painting)) b->setChecked(true);
    m_crosshairInTip->setChecked(defaults ? false : C::crosshairInBrushTip());
    m_crosshairWhilePainting->setChecked(defaults ? false : C::onlyCrosshairWhilePainting());
    if (QAbstractButton *b = m_other->button(defaults ? 0 : (C::otherCursorsPrecise() ? 1 : 0))) b->setChecked(true);
    const QColor color = defaults ? QColor(255, 0, 0) : C::brushPreviewColor();
    m_previewColor->setColor(KoColor(color, KoColorSpaceRegistry::instance()->rgb8()));
    updateSamples();
}

void KisCursorsPrefsPage::apply()
{
    C::setPaintingCursor(C::PaintingCursor(qMax(0, m_painting->checkedId())));
    C::setCrosshairInBrushTip(m_crosshairInTip->isChecked());
    C::setOnlyCrosshairWhilePainting(m_crosshairWhilePainting->isChecked());
    C::setOtherCursorsPrecise(m_other->checkedId() == 1);
    C::setBrushPreviewColor(m_previewColor->color().toQColor());
}
