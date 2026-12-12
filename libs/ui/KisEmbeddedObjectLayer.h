/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_EMBEDDED_OBJECT_LAYER_H
#define KIS_EMBEDDED_OBJECT_LAYER_H

#include "kis_file_layer.h"
#include "kritaui_export.h"

/**
 * ImageStudio: an Embedded Object (the classic editor's "smart object").
 *
 * The contents are a complete file (a .kra made from converted layers, or a
 * placed PNG/JPEG/PSD/...) that lives inside the document. While the document
 * is open the contents are kept in a per-object folder in the temp folder,
 * and the layer renders that file exactly like a file layer does. This means:
 *
 *  - copies made with Duplicate / Ctrl+J share one contents file, so Edit
 *    Contents on one updates every copy (classic behaviour);
 *  - New Embedded Object via Copy makes a new contents folder (independent);
 *  - Edit Contents opens the contents file as its own document; saving it
 *    re-renders every copy through the file layer's file watcher.
 *
 * The .kra stores the contents bytes once per contents id under
 * "<image>/layers/embedded-<id>"; see KisKraSaveVisitor / KisKraLoadVisitor.
 */
class KRITAUI_EXPORT KisEmbeddedObjectLayer : public KisFileLayer
{
    Q_OBJECT

public:
    /**
     * Creates an object whose contents file is \p contentsPath (absolute).
     * \p contentsId names the shared contents; copies keep it.
     */
    KisEmbeddedObjectLayer(KisImageWSP image, const QString &contentsId, const QString &contentsPath,
                           const QString &name, quint8 opacity, const KoColorSpace *fallbackColorSpace = 0);
    KisEmbeddedObjectLayer(const KisEmbeddedObjectLayer &rhs);
    ~KisEmbeddedObjectLayer() override;

    KisNodeSP clone() const override;
    QIcon icon() const override;

    KisBaseNode::PropertyList sectionModelProperties() const override;
    void setSectionModelProperties(const KisBaseNode::PropertyList &properties) override;

    /// id of the shared contents (stable while the document is open and in the .kra)
    QString contentsId() const;
    /// absolute path of the contents file in the temp folder
    QString contentsPath() const;
    /// file name shown in Properties, e.g. "Portrait.kra"
    QString contentsFileName() const;
    /// pixel size of the contents (before any transform)
    QSize contentsSize() const;

    /// reads the contents file (for saving into the .kra or Export Contents)
    QByteArray contentsBytes() const;

    /// points this layer at other contents (Replace Contents, load)
    void setContents(const QString &contentsId, const QString &contentsPath);

    /// file name of the contents as stored in the .kra (used while loading)
    void setStoredContentsName(const QString &fileName);
    QString storedContentsName() const;

    /// Edit Contents: opens the contents file as its own document tab
    void editContents();

    // ----- contents storage helpers ---------------------------------------

    /// new unique contents id
    static QString newContentsId();
    /// folder that holds the contents file of \p contentsId (created if needed)
    static QString contentsFolder(const QString &contentsId);
    /// writes \p bytes as \p fileName into a new contents folder; returns the path
    static QString storeContents(const QString &contentsId, const QString &fileName, const QByteArray &bytes);
    /// copies an existing file into a new contents folder; returns the path
    static QString storeContentsFile(const QString &contentsId, const QString &sourcePath, const QString &fileName = QString());
    /// file name safe for every OS made from a layer name plus \p suffix ("kra", "png", ...)
    static QString safeFileName(const QString &layerName, const QString &suffix);

protected:
    void contentsReloaded() override;

private:
    QString m_contentsId;
    QString m_storedContentsName;
    bool m_editRequested {false};
};

typedef KisSharedPtr<KisEmbeddedObjectLayer> KisEmbeddedObjectLayerSP;

#endif // KIS_EMBEDDED_OBJECT_LAYER_H
