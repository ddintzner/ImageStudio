/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef IS_FILE_INFO_DIALOG_H
#define IS_FILE_INFO_DIALOG_H

#include <QDialog>
#include <QMap>
#include <QString>

#include "kritaui_export.h"

class KisDocument;
class QListWidget;
class QStackedWidget;
class QWidget;

/**
 * File > File Info laid out like the Photoshop 2019 dialog.
 *
 * Left page list (Basic, Camera Data, Origin, IPTC, IPTC Extension, GPS Data,
 * Audio/Video Data, ImageStudio, DICOM, AEM Properties, Raw Data), the page on
 * the right, and Preferences / Template Folder / OK / Cancel along the bottom.
 *
 * Editable fields are stored as KoDocumentInfo "about" tags (saved in .kra)
 * and, on OK, mirrored into the layer metadata store (dc / xmp / photoshop /
 * xmpRights / Iptc4xmpCore entries) so JPEG/PNG/TIFF export with metadata
 * writes them. Camera Data, GPS Data and Raw Data are read-only views of the
 * metadata the file was opened with.
 */
class KRITAUI_EXPORT IsFileInfoDialog : public QDialog
{
    Q_OBJECT
public:
    IsFileInfoDialog(KisDocument *document, QWidget *parent = nullptr);
    ~IsFileInfoDialog() override;

    /// true when OK changed any value
    bool hasChanges() const;

    /// Opens the dialog for @p document; marks the document modified when
    /// something changed. Returns true when OK was pressed.
    static bool showFor(KisDocument *document, QWidget *parent);

    struct Private; // public so the page builders in the .cpp can use it

public Q_SLOTS:
    void accept() override;

private:
    Private *const d;
};

#endif
