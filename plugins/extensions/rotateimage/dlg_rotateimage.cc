/*
 *  dlg_rotateimage.cc - part of KimageShop^WKrayon^WKrita
 *
 *  SPDX-FileCopyrightText: 2004 Michael Thaler <michael.thaler@physik.tu-muenchen.de>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "dlg_rotateimage.h"

#include <math.h>

#include <klocalizedstring.h>
#include <kis_debug.h>
#include <kis_icon.h>

#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>

DlgRotateImage::DlgRotateImage(QWidget *  parent,
                               const char * name)
        : KoDialog(parent)
{
    setCaption(i18n("Rotate Canvas"));
    // ImageStudio: PS layout, OK / Cancel stacked on the right
    setButtons(None);
    setObjectName(name);

    m_lock = false;

    QWidget *body = new QWidget(this);
    QHBoxLayout *root = new QHBoxLayout(body);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(18);

    m_page = new WdgRotateImage(body);
    Q_CHECK_PTR(m_page);
    m_page->setObjectName("rotate_image");
    root->addWidget(m_page, 1);

    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                                     Qt::Vertical, body);
    for (QAbstractButton *b : buttons->buttons()) b->setMinimumWidth(80);
    buttons->button(QDialogButtonBox::Ok)->setDefault(true);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons, 0, Qt::AlignTop);

    // PS: "Angle: [ ] o CW  o CCW", nothing else
    m_page->grpAngle->hide();
    m_page->grpDirection->hide();
    m_page->radioCustom->setChecked(true);
    QWidget *row = new QWidget(m_page);
    QHBoxLayout *rl = new QHBoxLayout(row);
    rl->setContentsMargins(0, 0, 0, 0);
    QLabel *lab = new QLabel(i18n("Angle:"), row);
    m_psAngle = new QDoubleSpinBox(row);
    m_psAngle->setRange(-359.99, 359.99);
    m_psAngle->setDecimals(2);
    m_psAngle->setButtonSymbols(QAbstractSpinBox::NoButtons);
    m_psAngle->setAlignment(Qt::AlignRight);
    m_psAngle->setFixedWidth(64);
    lab->setBuddy(m_psAngle);
    QRadioButton *cw = new QRadioButton(QStringLiteral("\u00b0") + i18n("CW"), row);
    QRadioButton *ccw = new QRadioButton(QStringLiteral("\u00b0") + i18n("CCW"), row);
    cw->setChecked(true);
    rl->addWidget(lab);
    rl->addWidget(m_psAngle);
    rl->addSpacing(8);
    rl->addWidget(cw);
    rl->addWidget(ccw);
    rl->addStretch(1);
    if (QGridLayout *gl = qobject_cast<QGridLayout *>(m_page->layout())) gl->addWidget(row, 0, 0, 1, qMax(1, gl->columnCount()));
    else if (QBoxLayout *pl = qobject_cast<QBoxLayout *>(m_page->layout())) pl->insertWidget(0, row);
    else m_page->layout()->addWidget(row);
    connect(m_psAngle, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double v) {
        m_page->radioCustom->setChecked(true);
        m_page->angleSelectorCustom->setAngle(v);
    });
    connect(cw, &QRadioButton::toggled, this, [this](bool on) { if (on) m_page->radioCW->setChecked(true); });
    connect(ccw, &QRadioButton::toggled, this, [this](bool on) { if (on) m_page->radioCCW->setChecked(true); });
    m_page->radioCW->setChecked(true);
    m_page->angleSelectorCustom->setAngle(0);

    setMainWidget(body);
    resize(body->sizeHint());

    m_page->angleSelectorCustom->setIncreasingDirection(KisAngleGauge::IncreasingDirection_Clockwise);

    m_page->radioCCW->setIcon(KisIconUtils::loadIcon("transform_icons_liquify_rotateCCW"));
    m_page->radioCW->setIcon(KisIconUtils::loadIcon("transform_icons_liquify_rotate"));

    connect(this, SIGNAL(okClicked()),
            this, SLOT(okClicked()));
    connect(m_page->angleSelectorCustom, SIGNAL(angleChanged(double)),
            this, SLOT(slotAngleValueChanged(double)));
    connect(m_page->radioCCW, SIGNAL(toggled(bool)), SLOT(slotRadioCCWToggled(bool)));
    connect(m_page->radioCW, SIGNAL(toggled(bool)), SLOT(slotRadioCWToggled(bool)));
}

DlgRotateImage::~DlgRotateImage()
{
    delete m_page;
}

void DlgRotateImage::slotAngleValueChanged(double)
{
    m_page->radioCustom->setChecked(true);
}

void DlgRotateImage::setAngle(quint32 angle)
{
    if (angle == 90) {
        m_page->radio90->setChecked(true);
    } else if (angle == 180) {
        m_page->radio180->setChecked(true);
    } else if (angle == 270) {
        m_page->radio270->setChecked(true);
    } else {
        m_page->radioCustom->setChecked(true);
        m_page->angleSelectorCustom->setAngle(angle);
    }

    if (m_oldAngle != angle)
        resetPreview();

    m_oldAngle = angle;

}

double DlgRotateImage::angle()
{
    double angle = 0;
    if (m_page->radio90->isChecked()) {
        angle = 90;
    } else if (m_page->radio180->isChecked()) {
        angle = 180;
    } else if (m_page->radio270->isChecked()) {
        angle = 270;
    } else {
        angle = m_page->angleSelectorCustom->angle();
    }
    if (m_page->radioCW->isChecked()) {
        return angle;
    } else {
        return -angle;
    }
}

void DlgRotateImage::setDirection(enumRotationDirection direction)
{
    if (direction == CLOCKWISE) {
        m_page->radioCW->setChecked(true);
    } else if (direction == COUNTERCLOCKWISE) {
        m_page->radioCCW->setChecked(true);
    }
}

enumRotationDirection DlgRotateImage::direction()
{
    if (m_page->radioCCW->isChecked()) {
        return COUNTERCLOCKWISE;
    } else {
        return CLOCKWISE;
    }
}

void DlgRotateImage::okClicked()
{
    accept();
}

void DlgRotateImage::resetPreview()
{
    // Code to update preview here.
}

void DlgRotateImage::slotRadioCCWToggled(bool toggled)
{
    if (!toggled) {
        return;
    }
    m_page->angleSelectorCustom->setIncreasingDirection(KisAngleGauge::IncreasingDirection_CounterClockwise);
}

void DlgRotateImage::slotRadioCWToggled(bool toggled)
{
    if (!toggled) {
        return;
    }
    m_page->angleSelectorCustom->setIncreasingDirection(KisAngleGauge::IncreasingDirection_Clockwise);
}
