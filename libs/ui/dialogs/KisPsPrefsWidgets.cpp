/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "KisPsPrefsWidgets.h"

#include <QAbstractButton>
#include <QCheckBox>
#include <QComboBox>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QScrollArea>
#include <QStyle>
#include <QVBoxLayout>

#include <klocalizedstring.h>

namespace KisPsPrefs
{

QWidget *createPage(QVBoxLayout **layout)
{
    QScrollArea *scroll = new QScrollArea();
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    QWidget *content = new QWidget(scroll);
    QVBoxLayout *l = new QVBoxLayout(content);
    l->setContentsMargins(4, 0, 8, 8);
    l->setSpacing(10);
    scroll->setWidget(content);
    if (layout) *layout = l;
    return scroll;
}

QLabel *ownTag()
{
    QLabel *tag = new QLabel();
    tag->setObjectName("imagestudioOwnSettingTag");
    tag->setVisible(false);
    return tag;
}

QGroupBox *group(const QString &title, bool ownSetting, QVBoxLayout **layout)
{
    Q_UNUSED(ownSetting);
    QGroupBox *box = new QGroupBox(title);
    QVBoxLayout *l = new QVBoxLayout(box);
    l->setSpacing(4);
    l->setContentsMargins(10, 6, 10, 8);
    if (layout) *layout = l;
    return box;
}

static QString plannedTip()
{
    return i18n("Not available yet. This Photoshop setting is planned for a later ImageStudio build.");
}

QCheckBox *plannedCheck(const QString &text)
{
    QCheckBox *c = new QCheckBox(text);
    c->setEnabled(false);
    c->setToolTip(plannedTip());
    return c;
}

QComboBox *plannedCombo(const QStringList &items)
{
    QComboBox *c = new QComboBox();
    c->addItems(items);
    c->setEnabled(false);
    c->setToolTip(plannedTip());
    c->setMinimumWidth(200);
    return c;
}

QLayout *row(const QString &label, QWidget *field, int labelWidth, QWidget *extra)
{
    QHBoxLayout *l = new QHBoxLayout();
    l->setContentsMargins(0, 0, 0, 0);
    QLabel *lbl = new QLabel(label);
    lbl->setMinimumWidth(labelWidth);
    lbl->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    lbl->setBuddy(field);
    if (!field->isEnabled()) {
        lbl->setEnabled(false);
    }
    l->addWidget(lbl);
    l->addWidget(field);
    if (extra) {
        l->addWidget(extra);
    }
    l->addStretch(1);
    return l;
}

void adopt(QWidget *widget, QBoxLayout *into)
{
    if (!widget || !into) return;
    const bool wasHidden = widget->isHidden();
    into->addWidget(widget); // reparents; the old layout forgets the widget
    widget->setHidden(wasHidden);
}

QWidget *infoNote(const QString &text)
{
    QWidget *w = new QWidget();
    QHBoxLayout *l = new QHBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    QLabel *icon = new QLabel();
    icon->setPixmap(w->style()->standardIcon(QStyle::SP_MessageBoxInformation).pixmap(22, 22));
    icon->setAlignment(Qt::AlignTop);
    QLabel *lbl = new QLabel(text);
    lbl->setWordWrap(true);
    l->addWidget(icon);
    l->addWidget(lbl, 1);
    return w;
}

void setDescription(QWidget *widget, const QString &title, const QString &text)
{
    widget->setProperty("isDescriptionTitle", title);
    widget->setProperty("isDescriptionText", text);
}


QListWidget *createPageList()
{
    QListWidget *list = new QListWidget();
    list->setObjectName("imagestudioPrefsPageList");
    list->setFrameShape(QFrame::StyledPanel);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setSelectionMode(QAbstractItemView::SingleSelection);
    list->setUniformItemSizes(false);
    list->setFocusPolicy(Qt::StrongFocus);
    list->setFixedWidth(170);
    list->setSpacing(0);
    // Photoshop: small left-aligned text, a plain grey bar for the selection
    list->setStyleSheet(QStringLiteral(
        "QListWidget#imagestudioPrefsPageList { background: palette(window); padding: 3px 0px; }"
        "QListWidget#imagestudioPrefsPageList::item { padding: 2px 6px; border: none; }"
        "QListWidget#imagestudioPrefsPageList::item:selected { background: rgba(255,255,255,40); color: palette(bright-text); }"
        "QListWidget#imagestudioPrefsPageList::item:hover:!selected { background: rgba(255,255,255,14); }"
        "QListWidget#imagestudioPrefsPageList::item:disabled { color: palette(mid); }"));
    return list;
}

void addPageListHeading(QListWidget *list, const QString &text)
{
    QListWidgetItem *spacer = new QListWidgetItem();
    spacer->setFlags(Qt::NoItemFlags);
    spacer->setSizeHint(QSize(10, 8));
    list->addItem(spacer);
    QListWidgetItem *heading = new QListWidgetItem(text);
    heading->setFlags(Qt::NoItemFlags);
    QFont f = list->font();
    if (f.pixelSize() > 0) {
        f.setPixelSize(qMax(8, qRound(f.pixelSize() * 0.9)));
    } else if (f.pointSizeF() > 0) {
        f.setPointSizeF(f.pointSizeF() * 0.9);
    }
    heading->setFont(f);
    list->addItem(heading);
}

QPushButton *roundButton(const QString &text, bool isDefault)
{
    QPushButton *b = new QPushButton(text);
    b->setObjectName("imagestudioRoundButton");
    b->setAutoDefault(false);
    b->setDefault(isDefault);
    b->setFixedSize(76, 24);
    b->setStyleSheet(QStringLiteral(
        "QPushButton#imagestudioRoundButton { border: 1px solid palette(mid); border-radius: 11px;"
        " background: transparent; padding: 0px 8px; }"
        "QPushButton#imagestudioRoundButton:default { border: 2px solid palette(light); }"
        "QPushButton#imagestudioRoundButton:hover { background: rgba(255,255,255,18); }"
        "QPushButton#imagestudioRoundButton:pressed { background: rgba(255,255,255,36); }"
        "QPushButton#imagestudioRoundButton:focus { border-color: palette(highlight); }"));
    return b;
}

static QString withoutMnemonics(QString t)
{
    QString out;
    for (int i = 0; i < t.size(); i++) {
        if (t[i] == QLatin1Char('&')) {
            if (i + 1 < t.size() && t[i + 1] == QLatin1Char('&')) {
                out += QLatin1Char('&');
                i++;
            }
            continue;
        }
        out += t[i];
    }
    return out;
}

void stripMnemonics(QWidget *root)
{
    if (!root) return;
    const QList<QWidget *> all = root->findChildren<QWidget *>();
    for (QWidget *w : all) {
        if (QAbstractButton *b = qobject_cast<QAbstractButton *>(w)) {
            if (b->text().contains(QLatin1Char('&'))) b->setText(withoutMnemonics(b->text()));
        } else if (QLabel *l = qobject_cast<QLabel *>(w)) {
            if (l->textFormat() != Qt::RichText && !l->text().startsWith(QLatin1Char('<')) && l->text().contains(QLatin1Char('&'))) {
                l->setText(withoutMnemonics(l->text()));
            }
        } else if (QGroupBox *g = qobject_cast<QGroupBox *>(w)) {
            if (g->title().contains(QLatin1Char('&'))) g->setTitle(withoutMnemonics(g->title()));
        }
    }
}

} // namespace KisPsPrefs
