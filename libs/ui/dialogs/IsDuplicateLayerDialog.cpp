/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "IsDuplicateLayerDialog.h"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QVBoxLayout>

#include <klocalizedstring.h>

QString IsDuplicateLayerDialog::copyName(const QString &name, const QStringList &taken)
{
    // "Layer 1 copy 2" duplicates to "Layer 1 copy 3", not "... copy 2 copy"
    QString base = name;
    static const QRegularExpression re(QStringLiteral("^(.*) copy( \\d+)?$"));
    const QRegularExpressionMatch m = re.match(name);
    if (m.hasMatch()) base = m.captured(1);

    QString candidate = base + QStringLiteral(" copy");
    if (!taken.contains(candidate)) return candidate;
    for (int i = 2; i < 10000; ++i) {
        candidate = base + QStringLiteral(" copy %1").arg(i);
        if (!taken.contains(candidate)) return candidate;
    }
    return candidate;
}

bool IsDuplicateLayerDialog::ask(QWidget *parent, const QString &layerName, int count,
                                 const QString &documentName, QString *asName)
{
    QDialog dlg(parent);
    dlg.setWindowTitle(count > 1 ? i18n("Duplicate Layers") : i18n("Duplicate Layer"));

    QHBoxLayout *root = new QHBoxLayout(&dlg);
    root->setContentsMargins(12, 12, 12, 12);
    root->setSpacing(18);

    QVBoxLayout *left = new QVBoxLayout();
    QFormLayout *top = new QFormLayout();
    top->setLabelAlignment(Qt::AlignRight);
    top->addRow(i18n("Duplicate:"), new QLabel(count > 1 ? i18np("%1 layer", "%1 layers", count) : layerName, &dlg));
    QLineEdit *as = new QLineEdit(asName ? *asName : QString(), &dlg);
    as->setMinimumWidth(260);
    if (count <= 1) {
        top->addRow(i18n("As:"), as);
    } else {
        as->hide();
    }
    left->addLayout(top);

    QGroupBox *dest = new QGroupBox(i18n("Destination"), &dlg);
    QFormLayout *df = new QFormLayout(dest);
    df->setLabelAlignment(Qt::AlignRight);
    QComboBox *doc = new QComboBox(dest);
    doc->addItem(documentName);
    doc->setEnabled(false);   // copying into another document isn't built yet
    QLineEdit *newName = new QLineEdit(dest);
    newName->setEnabled(false);
    df->addRow(i18n("Document:"), doc);
    df->addRow(i18n("Name:"), newName);
    left->addWidget(dest);
    left->addStretch(1);
    root->addLayout(left, 1);

    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                                     Qt::Vertical, &dlg);
    for (QAbstractButton *b : buttons->buttons()) b->setMinimumWidth(80);
    buttons->button(QDialogButtonBox::Ok)->setDefault(true);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    root->addWidget(buttons, 0, Qt::AlignTop);
    dlg.layout()->setSizeConstraint(QLayout::SetFixedSize);

    as->selectAll();
    as->setFocus();
    if (dlg.exec() != QDialog::Accepted) return false;
    if (asName) *asName = as->text().trimmed().isEmpty() ? *asName : as->text().trimmed();
    return true;
}
