/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef IMAGESIZE_PS_COMMON_H
#define IMAGESIZE_PS_COMMON_H

// Shared pieces of the Photoshop-style Image Size and Canvas Size dialogs:
// length units, size formatting and the chain-link bracket.

#include <QAbstractButton>
#include <QComboBox>
#include <QLineEdit>
#include <QLocale>
#include <QPainter>
#include <QPainterPath>
#include <QString>
#include <QStringList>
#include <QtMath>

#include <klocalizedstring.h>

namespace ImageSizePs {

enum LengthUnit {
    Percent = 0,
    Pixels,
    Inches,
    Centimeters,
    Millimeters,
    Points,
    Picas,
    UnitCount
};

inline QStringList lengthUnitNames()
{
    return QStringList()
        << i18nc("unit", "Percent")
        << i18nc("unit", "Pixels")
        << i18nc("unit", "Inches")
        << i18nc("unit", "Centimeters")
        << i18nc("unit", "Millimeters")
        << i18nc("unit", "Points")
        << i18nc("unit", "Picas");
}

inline QString lengthUnitSymbol(int unit)
{
    switch (unit) {
    case Percent: return QStringLiteral("%");
    case Pixels: return QStringLiteral("px");
    case Inches: return QStringLiteral("in");
    case Centimeters: return QStringLiteral("cm");
    case Millimeters: return QStringLiteral("mm");
    case Points: return QStringLiteral("pt");
    case Picas: return QStringLiteral("pica");
    default: return QString();
    }
}

inline int lengthUnitDecimals(int unit)
{
    switch (unit) {
    case Pixels: return 0;
    case Millimeters: return 1;
    case Points: return 1;
    case Inches: return 3;
    default: return 2;
    }
}

inline bool isPhysicalUnit(int unit)
{
    return unit != Percent && unit != Pixels;
}

/// Inches per unit for physical units (0 for pixels and percent).
inline double inchesPerUnit(int unit)
{
    switch (unit) {
    case Inches: return 1.0;
    case Centimeters: return 1.0 / 2.54;
    case Millimeters: return 1.0 / 25.4;
    case Points: return 1.0 / 72.0;
    case Picas: return 1.0 / 6.0;
    default: return 0.0;
    }
}

/// value in @p unit -> pixels. @p reference is the pixel length that is 100%.
inline double toPixels(double value, int unit, double ppi, double reference)
{
    switch (unit) {
    case Percent: return value / 100.0 * reference;
    case Pixels: return value;
    default: return value * inchesPerUnit(unit) * ppi;
    }
}

inline double fromPixels(double pixels, int unit, double ppi, double reference)
{
    switch (unit) {
    case Percent: return reference > 0 ? pixels / reference * 100.0 : 0.0;
    case Pixels: return pixels;
    default: {
        const double perUnit = inchesPerUnit(unit) * ppi;
        return perUnit > 0 ? pixels / perUnit : 0.0;
    }
    }
}

inline QString formatNumber(double value, int decimals)
{
    QString s = QLocale().toString(value, 'f', decimals);
    if (decimals > 0) {
        const QChar point = QString(QLocale().decimalPoint()).at(0);
        while (s.endsWith(QLatin1Char('0'))) s.chop(1);
        if (s.endsWith(point)) s.chop(1);
    }
    QString group = QLocale().groupSeparator();
    if (!group.isEmpty()) s.remove(group);
    return s;
}

inline bool parseNumber(const QString &text, double *value)
{
    bool ok = false;
    QString t = text.trimmed();
    double v = QLocale().toDouble(t, &ok);
    if (!ok) v = t.toDouble(&ok);
    if (ok && value) *value = v;
    return ok;
}

/// Photoshop's "34.7M" style: the size of the flattened image in memory.
inline QString formatByteSize(double bytes)
{
    const double k = 1024.0;
    if (bytes >= k * k * k) return QLocale().toString(bytes / (k * k * k), 'f', 1) + QStringLiteral("G");
    if (bytes >= k * k) return QLocale().toString(bytes / (k * k), 'f', 1) + QStringLiteral("M");
    return QLocale().toString(bytes / k, 'f', 1) + QStringLiteral("K");
}

/**
 * The bracket with a chain link that joins the Width and Height rows.
 * Checked means the proportions are constrained.
 */
class LinkBracket : public QAbstractButton
{
public:
    explicit LinkBracket(QWidget *parent = nullptr)
        : QAbstractButton(parent)
    {
        setCheckable(true);
        setChecked(true);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::TabFocus);
        setToolTip(i18n("Constrain proportions"));
        setFixedWidth(30);
        setAttribute(Qt::WA_Hover, true); // repaint the hover tint on enter/leave
    }

    QSize sizeHint() const override { return QSize(30, 60); }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        const QColor fg = palette().color(isEnabled() ? QPalette::Active : QPalette::Disabled, QPalette::WindowText);
        QColor line = fg;
        line.setAlphaF(isEnabled() ? 0.55 : 0.3);

        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        const double cx = 11.0;
        const double top = 10.5, bottom = r.bottom() - 10.0;
        const double mid = (top + bottom) / 2.0;

        // bracket: horizontal stubs towards the fields, vertical line joining them
        if (isChecked()) {
            p.setPen(QPen(line, 1.2));
            p.drawLine(QPointF(cx, top), QPointF(r.right() - 2, top));
            p.drawLine(QPointF(cx, bottom), QPointF(r.right() - 2, bottom));
            p.drawLine(QPointF(cx, top), QPointF(cx, mid - 9));
            p.drawLine(QPointF(cx, mid + 9), QPointF(cx, bottom));
        }

        // chain glyph: two rounded links (drawn apart when unlinked)
        const QRectF box(cx - 7, mid - 9, 14, 18);
        if (hasFocus() || underMouse()) {
            p.setPen(Qt::NoPen);
            QColor hl = fg;
            hl.setAlphaF(0.12);
            p.setBrush(hl);
            p.drawRoundedRect(box.adjusted(-1, -1, 1, 1), 3, 3);
        }
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(fg, 1.6, Qt::SolidLine, Qt::RoundCap));
        const double gap = isChecked() ? 0.0 : 2.5;
        QRectF upper(cx - 3, mid - 8 - gap, 6, 9);
        QRectF lower(cx - 3, mid - 1 + gap, 6, 9);
        p.drawRoundedRect(upper, 3, 3);
        p.drawRoundedRect(lower, 3, 3);
        if (isChecked()) {
            p.drawLine(QPointF(cx, mid - 3), QPointF(cx, mid + 3));
        }
    }
};

/// Text field sized like Photoshop's numeric boxes.
inline QLineEdit *makeNumberField(QWidget *parent)
{
    QLineEdit *e = new QLineEdit(parent);
    e->setFixedWidth(92);
    e->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    return e;
}

} // namespace ImageSizePs

#endif // IMAGESIZE_PS_COMMON_H
