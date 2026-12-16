/*
 *  SPDX-FileCopyrightText: 2005 Boudewijn Rempt <boud@valdyas.org>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef KIS_RAW_IMPORT_H_
#define KIS_RAW_IMPORT_H_

#include <KisImportExportFilter.h>

#include "ui_wdgrawimport.h"


class Q_DECL_HIDDEN WdgRawImport : public QWidget, public Ui::WdgRawImport
{
    Q_OBJECT

public:
    WdgRawImport(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setupUi(this);
    }

    void showEvent(QShowEvent *event) override
    {
        Q_EMIT paint();
        QWidget::showEvent(event);
    }

Q_SIGNALS:
    void paint();
};

/**
 * Opens camera raw files. ImageStudio: the file opens in the Raw Develop
 * workspace (IsRawDevelopDialog, Open mode) like PS opens raw files in its
 * raw converter: Open Image renders the develop settings into a new
 * document, Done only saves the settings next to the file (<file>.isdev),
 * Cancel opens nothing. In batch mode the saved settings are applied
 * without the window.
 */
class KisRawImport : public KisImportExportFilter
{
    Q_OBJECT

public:
    KisRawImport(QObject *parent, const QVariantList &);
    ~KisRawImport() override;

    KisImportExportErrorCode convert(KisDocument *document, QIODevice *io,  KisPropertiesConfigurationSP configuration = 0) override;
};

#endif // KIS_RAW_IMPORT_H_

