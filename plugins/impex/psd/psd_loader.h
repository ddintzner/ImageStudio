/*
 *  SPDX-FileCopyrightText: 2009 Boudewijn Rempt <boud@valdyas.org>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef _PSD_LOADER_H_
#define _PSD_LOADER_H_

#include <stdio.h>

#include <QObject>


#include "kis_types.h"
#include <KisImportExportErrorCode.h>
class KisDocument;
class PSDHeader;
class QIODevice;
#include <QStringList>
class KisImportUserFeedbackInterface;

class PSDLoader : public QObject {

    Q_OBJECT

public:

    PSDLoader(KisDocument *doc, KisImportUserFeedbackInterface *feedbackInterface);
    ~PSDLoader() override;

    KisImportExportErrorCode buildImage(QIODevice &io);

    KisImageSP image();

public Q_SLOTS:

    virtual void cancel();

private:
    KisImportExportErrorCode decode(QIODevice &io);

    /// Adds the image data section's channels from @p firstAlpha up as alpha channels
    void loadAlphaChannels(QIODevice &io, const PSDHeader &header, qint64 imageDataPos,
                           int firstAlpha, const QStringList &names);

private:

    KisImageSP m_image;
    KisDocument *m_doc;
    bool m_stop;
    KisImportUserFeedbackInterface *m_feedbackInterface {nullptr};
};

#endif
