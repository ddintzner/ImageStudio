/*
 * SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisPasteboardMenu.h"

#include <QAction>
#include <QApplication>
#include <QColorDialog>
#include <QMenu>
#include <QPointer>

#include <klocalizedstring.h>

#include "kis_config.h"
#include "kis_config_notifier.h"

QStringList KisPasteboardMenu::choiceLabels()
{
    return {i18n("Default"), i18n("Black"), i18n("Dark Gray"),
            i18n("Medium Gray"), i18n("Light Gray"), i18n("Custom")};
}

void KisPasteboardMenu::apply(const QString &choice, const QColor &customColor)
{
    KisConfig cfg(false);
    cfg.setPasteboardColorChoice(choice);
    if (customColor.isValid()) {
        cfg.setCanvasBorderColor(customColor);
    }
    KisConfigNotifier::instance()->notifyConfigChanged();
}

bool KisPasteboardMenu::selectCustomColor(QWidget *parent)
{
    KisConfig cfg(true);
    const QColor c = QColorDialog::getColor(cfg.pasteboardCustomColor(), parent,
                                            i18n("Select custom color"));
    if (!c.isValid()) return false;
    apply(QStringLiteral("custom"), c);
    return true;
}

QMenu *KisPasteboardMenu::create(QWidget *parent)
{
    QMenu *menu = new QMenu(parent);
    menu->setAttribute(Qt::WA_DeleteOnClose);

    // the floating contextual task bar does not exist yet, so its toggle is greyed
    QAction *taskBar = menu->addAction(i18n("Hide Contextual Task Bar"));
    taskBar->setEnabled(false);
    menu->addSeparator();

    KisConfig cfg(true);
    const QString current = cfg.pasteboardColorChoice();
    const QStringList choices = KisConfig::pasteboardColorChoices();
    const QStringList labels = choiceLabels();

    // plain check marks, as in the classic editor (an exclusive group would
    // draw radio dots); the menu is rebuilt for every right-click
    for (int i = 0; i < choices.size(); ++i) {
        QAction *a = menu->addAction(labels.value(i));
        a->setCheckable(true);
        a->setChecked(choices[i] == current);
        const QString choice = choices[i];
        QObject::connect(a, &QAction::triggered, menu, [choice]() { apply(choice); });
    }

    QAction *pick = menu->addAction(i18n("Select Custom Color..."));
    QPointer<QWidget> owner(parent);
    QObject::connect(pick, &QAction::triggered, menu, [owner]() {
        // open after the menu has closed, as the classic editor does
        QWidget *w = owner.data();
        QMetaObject::invokeMethod(w ? static_cast<QObject *>(w) : qApp, [owner]() {
            selectCustomColor(owner.data());
        }, Qt::QueuedConnection);
    });
    return menu;
}
