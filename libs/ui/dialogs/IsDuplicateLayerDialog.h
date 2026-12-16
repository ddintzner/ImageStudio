/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef IS_DUPLICATE_LAYER_DIALOG_H
#define IS_DUPLICATE_LAYER_DIALOG_H

#include <QString>
#include <QStringList>

class QWidget;

/**
 * Photoshop's Layer > Duplicate Layer... dialog:
 *
 *   Duplicate: Layer 1
 *   As:        [Layer 1 copy]
 *   Destination
 *     Document: [this document]   (other documents: not yet, shown greyed)
 *     Name:     [            ]    (greyed until "New" is possible)
 */
namespace IsDuplicateLayerDialog
{
//! PS naming: "Layer 1 copy", then "Layer 1 copy 2", "Layer 1 copy 3"...
QString copyName(const QString &name, const QStringList &taken);

//! \p count > 1 hides the As field ("Duplicate: 3 layers").
//! Returns false on Cancel; \p asName gets the new name.
bool ask(QWidget *parent, const QString &layerName, int count,
         const QString &documentName, QString *asName);
}

#endif
