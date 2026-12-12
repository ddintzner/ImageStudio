/*
 *  SPDX-FileCopyrightText: 2015 Boudewijn Rempt <boud@valdyas.org>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_CMB_CONTOUR_H
#define KIS_CMB_CONTOUR_H

#include <QWidget>
#include <QString>
#include <QList>

#include <kis_cubic_curve.h>

class QToolButton;

/**
 * ImageStudio: the layer style contour picker of the classic editor. A
 * thumbnail of the curve (click: Contour Editor) and an arrow (click: the
 * preset picker). The curve becomes the effect's 256-entry lookup table.
 */
class KisCmbContour : public QWidget
{
    Q_OBJECT
public:
    explicit KisCmbContour(QWidget *parent = 0);

    struct Preset {
        QString name;
        KisCubicCurve curve;
    };

    /// built-in presets followed by the ones saved with New... in the editor
    static QList<Preset> presets();
    static void addUserPreset(const QString &name, const KisCubicCurve &curve);

    /// renders a curve as the classic editor's thumbnail: dark under the curve
    static QPixmap thumbnail(const KisCubicCurve &curve, const QSize &size, qreal dpr = 1.0);
    static void curveToLookupTable(const KisCubicCurve &curve, quint8 *table);

    KisCubicCurve curve() const;
    void setCurve(const KisCubicCurve &curve);

    /// sets the curve from an effect's lookup table (presets are recognized)
    void setLookupTable(const quint8 *table);
    void lookupTable(quint8 *table) const;

Q_SIGNALS:
    void contourChanged();

private Q_SLOTS:
    void slotShowPresets();
    void slotEditCurve();

private:
    void updateThumbnail();

    QToolButton *m_thumb {nullptr};
    QToolButton *m_arrow {nullptr};
    KisCubicCurve m_curve;
};

#endif // KIS_CMB_CONTOUR_H
