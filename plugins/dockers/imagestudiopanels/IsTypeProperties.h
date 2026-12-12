/*
 * ImageStudio: the type layer sections of the Properties panel
 * (Character, Type Options, Paragraph, Text to Shape), as in the
 * classic editor.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef IS_TYPE_PROPERTIES_H
#define IS_TYPE_PROPERTIES_H

#include <QList>
#include <QObject>
#include <QPointer>

class KisViewManager;
class QComboBox;
class QToolButton;
class QWidget;

class IsTypeProperties : public QObject
{
    Q_OBJECT
public:
    IsTypeProperties(KisViewManager *view, QObject *parent = nullptr);

    QWidget *characterBody();
    QWidget *typeOptionsBody();
    QWidget *paragraphBody();
    QWidget *textToShapeBody();

public Q_SLOTS:
    void refresh();

private:
    void apply(const class KoSvgTextProperties &props);
    bool busy() const;

    QPointer<KisViewManager> m_view;
    QComboBox *m_family {nullptr};
    QComboBox *m_style {nullptr};
    QComboBox *m_size {nullptr};
    QComboBox *m_leading {nullptr};
    QComboBox *m_kerning {nullptr};
    QComboBox *m_tracking {nullptr};
    QToolButton *m_color {nullptr};
    QList<QToolButton *> m_options;
    QList<QToolButton *> m_aligns;
    QString m_styleFamily;
    bool m_updating {false};
};

#endif
