/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_SHAPE_STYLE_POPUPS_H
#define KIS_SHAPE_STYLE_POPUPS_H

#include <QColor>
#include <QImage>
#include <QWidget>

#include "kritaui_export.h"

class QButtonGroup;
class QComboBox;
class QGridLayout;
class QListWidget;
class QToolButton;
class QVBoxLayout;

/**
 * ImageStudio: the pop-ups of the shape tools' options bar and the Live
 * Shape Properties, laid out like the classic editor's.
 *
 * KisShapeFillPopup     the Fill / Stroke swatch: No Color, Solid Color,
 *                       Gradient, Pattern, the Color Picker button, recently
 *                       used colours and swatches
 * KisShapeStrokePopup   Stroke Options: solid / dashed / dotted, Align,
 *                       Caps, Corners and More Options (dash and gap)
 * KisCustomShapePopup   the Custom Shape picker
 */
class KRITAUI_EXPORT KisShapeFillPopup : public QWidget
{
    Q_OBJECT
public:
    explicit KisShapeFillPopup(const QString &pickerTitle, QWidget *parent = nullptr);
    void setCurrent(bool none, const QColor &color);

    /// The swatch picture the options bar shows: the colour, or white with a red slash for none
    static QImage swatchImage(bool none, const QColor &color, const QSize &size);
    /// Remembers @p color at the front of the recently used colours
    static void addRecentColor(const QColor &color);

Q_SIGNALS:
    void picked(bool none, const QColor &color);

private:
    void rebuildRecent();
    QToolButton *colorCell(const QColor &color);

    QString m_pickerTitle;
    bool m_none {false};
    QColor m_color;
    QButtonGroup *m_types {nullptr};
    QGridLayout *m_recent {nullptr};
};

class KRITAUI_EXPORT KisShapeStrokePopup : public QWidget
{
    Q_OBJECT
public:
    explicit KisShapeStrokePopup(QWidget *parent = nullptr);
    void setCurrent(int type, int align, int cap, int join, qreal dash, qreal gap);

    /// The line picture for the stroke type button
    static QImage strokeTypeImage(int type, const QSize &size, const QColor &color);

Q_SIGNALS:
    void changed(int type, int align, int cap, int join, qreal dash, qreal gap);

private:
    void emitChanged();

    QListWidget *m_presets {nullptr};
    QComboBox *m_align {nullptr};
    QComboBox *m_caps {nullptr};
    QComboBox *m_corners {nullptr};
    qreal m_dash {4.0};
    qreal m_gap {2.0};
};

class KRITAUI_EXPORT KisCustomShapePopup : public QWidget
{
    Q_OBJECT
public:
    explicit KisCustomShapePopup(QWidget *parent = nullptr);
    void setCurrent(const QString &id);
    /// Fills the grid again (after Define Custom Shape)
    void rebuild();

Q_SIGNALS:
    void picked(const QString &id);

private:
    QVBoxLayout *m_layout {nullptr};
    QWidget *m_content {nullptr};
    QButtonGroup *m_buttons {nullptr};
    QString m_current;
};

#endif
