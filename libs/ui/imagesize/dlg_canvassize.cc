/*
 *  SPDX-FileCopyrightText: 2009 Edward Apap <schumifer@hotmail.com>
 *  SPDX-FileCopyrightText: 2013 Juan Palacios <jpalaciosdev@gmail.com>
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "dlg_canvassize.h"

#include <QCheckBox>
#include <QComboBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>
#include <QtMath>

#include <klocalizedstring.h>

#include "imagesize_ps_common.h"

using namespace ImageSizePs;

namespace {

const int maxCanvasPixelSize = 100000000;
int lastWidthUnit = Pixels;
int lastHeightUnit = Pixels;
bool lastRelative = false;

QLabel *rightLabel(const QString &text, QWidget *parent)
{
    QLabel *l = new QLabel(text, parent);
    l->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    return l;
}

/// Anchor cell art: a dot (dx = dy = 0) or an arrow pointing along (dx, dy).
QIcon anchorIcon(int dx, int dy, bool dot, const QColor &color, qreal dpr)
{
    const int s = 22;
    QPixmap pm(QSize(s, s) * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.translate(s / 2.0, s / 2.0);
    if (dot) {
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawEllipse(QPointF(0, 0), 3.2, 3.2);
    } else if (dx || dy) {
        const qreal angle = qRadiansToDegrees(qAtan2(dy, dx));
        p.rotate(angle);
        p.setPen(QPen(color, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawLine(QPointF(-6.5, 0), QPointF(4.5, 0));
        QPainterPath head;
        head.moveTo(7.5, 0);
        head.lineTo(1.5, -4.5);
        head.lineTo(1.5, 4.5);
        head.closeSubpath();
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawPath(head);
    }
    p.end();
    return QIcon(pm);
}

int sign(double v)
{
    return v > 0.5 ? 1 : (v < -0.5 ? -1 : 0);
}

} // namespace

DlgCanvasSize::DlgCanvasSize(QWidget *parent, int width, int height, double resolution, double bytesPerPixel)
    : QDialog(parent)
    , m_origWidth(qMax(1, width))
    , m_origHeight(qMax(1, height))
    , m_ppi(resolution > 0 ? resolution * 72.0 : 72.0)
    , m_bytesPerPixel(bytesPerPixel > 0 ? bytesPerPixel : 3.0)
    , m_widthPx(m_origWidth)
    , m_heightPx(m_origHeight)
    , m_widthUnit(lastWidthUnit)
    , m_heightUnit(lastHeightUnit)
{
    setWindowTitle(i18n("Canvas Size"));

    const QStringList unitNames = lengthUnitNames();
    const QString origSize = formatByteSize(double(m_origWidth) * m_origHeight * m_bytesPerPixel);

    QHBoxLayout *main = new QHBoxLayout(this);
    main->setContentsMargins(16, 14, 16, 16);
    main->setSpacing(16);

    QVBoxLayout *left = new QVBoxLayout();
    left->setSpacing(12);
    main->addLayout(left, 1);

    // Current Size
    QGroupBox *current = new QGroupBox(i18n("Current Size: %1", origSize), this);
    {
        QGridLayout *g = new QGridLayout(current);
        g->setHorizontalSpacing(12);
        g->setColumnMinimumWidth(0, 130);
        g->addWidget(rightLabel(i18n("Width:"), current), 0, 0);
        g->addWidget(new QLabel(i18n("%1 Pixels", m_origWidth), current), 0, 1);
        g->addWidget(rightLabel(i18n("Height:"), current), 1, 0);
        g->addWidget(new QLabel(i18n("%1 Pixels", m_origHeight), current), 1, 1);
        g->setColumnStretch(1, 1);
    }
    left->addWidget(current);

    // New Size
    m_newSizeGroup = new QGroupBox(this);
    {
        QGridLayout *g = new QGridLayout(m_newSizeGroup);
        g->setHorizontalSpacing(8);
        g->setVerticalSpacing(8);
        g->setColumnMinimumWidth(0, 130);

        g->addWidget(rightLabel(i18n("Width:"), m_newSizeGroup), 0, 0);
        m_widthEdit = makeNumberField(m_newSizeGroup);
        g->addWidget(m_widthEdit, 0, 1);
        m_widthUnitCombo = new QComboBox(m_newSizeGroup);
        m_widthUnitCombo->addItems(unitNames);
        m_widthUnitCombo->setCurrentIndex(m_widthUnit);
        m_widthUnitCombo->setMinimumWidth(130);
        g->addWidget(m_widthUnitCombo, 0, 2);

        g->addWidget(rightLabel(i18n("Height:"), m_newSizeGroup), 1, 0);
        m_heightEdit = makeNumberField(m_newSizeGroup);
        g->addWidget(m_heightEdit, 1, 1);
        m_heightUnitCombo = new QComboBox(m_newSizeGroup);
        m_heightUnitCombo->addItems(unitNames);
        m_heightUnitCombo->setCurrentIndex(m_heightUnit);
        m_heightUnitCombo->setMinimumWidth(130);
        g->addWidget(m_heightUnitCombo, 1, 2);

        m_relative = new QCheckBox(i18n("Relative"), m_newSizeGroup);
        m_relative->setToolTip(i18n("Enter the amount to add (or remove, with a negative number) instead of the total size"));
        g->addWidget(m_relative, 2, 1, 1, 2);

        QLabel *anchorLabel = rightLabel(i18n("Anchor:"), m_newSizeGroup);
        anchorLabel->setAlignment(Qt::AlignRight | Qt::AlignTop);
        g->addWidget(anchorLabel, 3, 0);
        QWidget *anchorGrid = new QWidget(m_newSizeGroup);
        QGridLayout *ag = new QGridLayout(anchorGrid);
        ag->setContentsMargins(0, 0, 0, 0);
        ag->setSpacing(1);
        for (int i = 0; i < 9; ++i) {
            QToolButton *b = new QToolButton(anchorGrid);
            b->setFixedSize(34, 34);
            b->setIconSize(QSize(22, 22));
            b->setAutoRaise(false);
            b->setProperty("anchorIndex", i);
            b->setToolTip(i18n("Keep the image at this side or corner"));
            connect(b, SIGNAL(clicked()), this, SLOT(slotAnchorClicked()));
            ag->addWidget(b, i / 3, i % 3);
            m_anchorButtons[i] = b;
        }
        g->addWidget(anchorGrid, 3, 1, 1, 2, Qt::AlignLeft | Qt::AlignTop);
        g->setColumnStretch(2, 1);
    }
    left->addWidget(m_newSizeGroup);

    // Canvas extension color. The new area is transparent on layers; a
    // separate fill colour needs a Background layer, which is not built yet.
    {
        QHBoxLayout *h = new QHBoxLayout();
        h->setSpacing(8);
        QLabel *l = new QLabel(i18n("Canvas extension color:"), this);
        QComboBox *c = new QComboBox(this);
        c->addItems(QStringList() << i18n("Transparent") << i18n("Foreground") << i18n("Background")
                    << i18n("White") << i18n("Black") << i18n("Gray") << i18n("Other..."));
        c->setMinimumWidth(170);
        QLabel *swatch = new QLabel(this);
        swatch->setFixedSize(22, 22);
        swatch->setFrameShape(QFrame::Box);
        const QString tip = i18n("The added canvas is transparent. A fill colour applies to a Background layer, which ImageStudio does not have yet.");
        for (QWidget *w : {static_cast<QWidget*>(l), static_cast<QWidget*>(c), static_cast<QWidget*>(swatch)}) {
            w->setEnabled(false);
            w->setToolTip(tip);
        }
        h->addWidget(l);
        h->addWidget(c);
        h->addWidget(swatch);
        h->addStretch(1);
        left->addLayout(h);
    }
    left->addStretch(1);

    // OK / Cancel stacked at the top right
    QVBoxLayout *buttons = new QVBoxLayout();
    buttons->setSpacing(10);
    buttons->setContentsMargins(0, 8, 0, 0);
    QPushButton *ok = new QPushButton(i18n("OK"), this);
    QPushButton *cancel = new QPushButton(i18n("Cancel"), this);
    ok->setDefault(true);
    ok->setMinimumWidth(96);
    cancel->setMinimumWidth(96);
    buttons->addWidget(ok);
    buttons->addWidget(cancel);
    buttons->addStretch(1);
    main->addLayout(buttons, 0);
    connect(ok, SIGNAL(clicked()), this, SLOT(accept()));
    connect(cancel, SIGNAL(clicked()), this, SLOT(reject()));

    connect(m_widthEdit, SIGNAL(textEdited(QString)), this, SLOT(slotWidthEdited()));
    connect(m_heightEdit, SIGNAL(textEdited(QString)), this, SLOT(slotHeightEdited()));
    connect(m_widthUnitCombo, SIGNAL(activated(int)), this, SLOT(slotWidthUnitChanged(int)));
    connect(m_heightUnitCombo, SIGNAL(activated(int)), this, SLOT(slotHeightUnitChanged(int)));
    connect(m_relative, SIGNAL(toggled(bool)), this, SLOT(slotRelativeToggled(bool)));

    m_relative->setChecked(lastRelative);
    refreshFields();
    updateAnchorButtons();
    m_widthEdit->setFocus();
    m_widthEdit->selectAll();
}

DlgCanvasSize::~DlgCanvasSize()
{
}

void DlgCanvasSize::refreshFields(QLineEdit *skip)
{
    m_updating = true;
    const bool rel = m_relative->isChecked();

    if (skip != m_widthEdit) {
        const double px = rel ? m_widthPx - m_origWidth : m_widthPx;
        m_widthEdit->setText(formatNumber(fromPixels(px, m_widthUnit, m_ppi, m_origWidth), lengthUnitDecimals(m_widthUnit)));
    }
    if (skip != m_heightEdit) {
        const double px = rel ? m_heightPx - m_origHeight : m_heightPx;
        m_heightEdit->setText(formatNumber(fromPixels(px, m_heightUnit, m_ppi, m_origHeight), lengthUnitDecimals(m_heightUnit)));
    }

    m_newSizeGroup->setTitle(i18n("New Size: %1", formatByteSize(double(width()) * height() * m_bytesPerPixel)));
    m_updating = false;
    updateAnchorButtons();
}

void DlgCanvasSize::updateAnchorButtons()
{
    const QColor color = palette().color(QPalette::ButtonText);
    const qreal dpr = devicePixelRatioF();
    const int ax = m_anchor % 3;
    const int ay = m_anchor / 3;
    // arrows point outwards where the canvas grows and inwards where it shrinks
    const int growX = sign(m_widthPx - m_origWidth) >= 0 ? 1 : -1;
    const int growY = sign(m_heightPx - m_origHeight) >= 0 ? 1 : -1;

    for (int i = 0; i < 9; ++i) {
        const int dx = i % 3 - ax;
        const int dy = i / 3 - ay;
        const bool dot = dx == 0 && dy == 0;
        const bool neighbour = qAbs(dx) <= 1 && qAbs(dy) <= 1 && !dot;
        QIcon icon;
        if (dot) {
            icon = anchorIcon(0, 0, true, color, dpr);
        } else if (neighbour) {
            icon = anchorIcon(dx * growX, dy * growY, false, color, dpr);
        }
        m_anchorButtons[i]->setIcon(icon);
    }
}

void DlgCanvasSize::slotWidthEdited()
{
    if (m_updating) return;
    double v = 0;
    if (!parseNumber(m_widthEdit->text(), &v)) return;
    double px = toPixels(v, m_widthUnit, m_ppi, m_origWidth);
    if (m_relative->isChecked()) px += m_origWidth;
    m_widthPx = qBound(1.0, px, double(maxCanvasPixelSize));
    refreshFields(m_widthEdit);
}

void DlgCanvasSize::slotHeightEdited()
{
    if (m_updating) return;
    double v = 0;
    if (!parseNumber(m_heightEdit->text(), &v)) return;
    double px = toPixels(v, m_heightUnit, m_ppi, m_origHeight);
    if (m_relative->isChecked()) px += m_origHeight;
    m_heightPx = qBound(1.0, px, double(maxCanvasPixelSize));
    refreshFields(m_heightEdit);
}

void DlgCanvasSize::slotWidthUnitChanged(int index)
{
    m_widthUnit = qBound(0, index, int(UnitCount) - 1);
    lastWidthUnit = m_widthUnit;
    refreshFields();
}

void DlgCanvasSize::slotHeightUnitChanged(int index)
{
    m_heightUnit = qBound(0, index, int(UnitCount) - 1);
    lastHeightUnit = m_heightUnit;
    refreshFields();
}

void DlgCanvasSize::slotRelativeToggled(bool on)
{
    lastRelative = on;
    refreshFields();
}

void DlgCanvasSize::slotAnchorClicked()
{
    QObject *s = sender();
    if (!s) return;
    m_anchor = qBound(0, s->property("anchorIndex").toInt(), 8);
    updateAnchorButtons();
}

qint32 DlgCanvasSize::width() const
{
    return qMax(1, qRound(m_widthPx));
}

qint32 DlgCanvasSize::height() const
{
    return qMax(1, qRound(m_heightPx));
}

qint32 DlgCanvasSize::xOffset() const
{
    return qRound((width() - m_origWidth) * (m_anchor % 3) * 0.5);
}

qint32 DlgCanvasSize::yOffset() const
{
    return qRound((height() - m_origHeight) * (m_anchor / 3) * 0.5);
}
