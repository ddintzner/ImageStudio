/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_DELETE_GROUP_QUESTION_H
#define KIS_DELETE_GROUP_QUESTION_H

#include <QAbstractButton>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QString>

#include <klocalizedstring.h>

/**
 * ImageStudio: the question the classic editor asks before deleting a
 * group that has layers in it.
 */
namespace KisDeleteGroupQuestion {

enum Answer {
    Cancel,
    GroupAndContents,
    GroupOnly
};

/// Builds the question box; ask() runs it. Kept apart so previews can show it.
inline void setup(QMessageBox &box, const QString &groupName,
                  QPushButton **groupAndContents, QPushButton **groupOnly, QPushButton **cancel)
{
    box.setWindowTitle(i18nc("@title:window", "ImageStudio"));
    box.setIcon(QMessageBox::Warning);
    box.setText(i18n("Delete the group “%1” and its contents or delete only the group?", groupName));
    *groupAndContents = box.addButton(i18n("Group and Contents"), QMessageBox::AcceptRole);
    *groupOnly = box.addButton(i18n("Group Only"), QMessageBox::AcceptRole);
    *cancel = box.addButton(i18n("Cancel"), QMessageBox::RejectRole);
    // wide buttons, as in the classic editor
    for (QPushButton *b : {*groupAndContents, *groupOnly, *cancel}) {
        b->setMinimumWidth(150);
        b->setMinimumHeight(28);
    }
    // the question on one line, as in the classic editor
    if (QLabel *label = box.findChild<QLabel *>(QStringLiteral("qt_msgbox_label"))) {
        label->setMinimumWidth(label->fontMetrics().horizontalAdvance(box.text()) + 8);
    }
    box.setDefaultButton(*groupAndContents);
    box.setEscapeButton(*cancel);
}

inline Answer ask(QWidget *parent, const QString &groupName)
{
    QMessageBox box(parent);
    QPushButton *all = nullptr;
    QPushButton *only = nullptr;
    QPushButton *cancel = nullptr;
    setup(box, groupName, &all, &only, &cancel);
    box.exec();
    QAbstractButton *clicked = box.clickedButton();
    if (clicked == all) return GroupAndContents;
    if (clicked == only) return GroupOnly;
    return Cancel;
}

}

#endif
