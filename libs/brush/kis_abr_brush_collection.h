/*
 *  SPDX-FileCopyrightText: 2010 Boudewijn Rempt <boud@valdyas.org>
 *  SPDX-FileCopyrightText: 2010 Lukáš Tvrdý <lukast.dev@gmail.com>
 *  SPDX-FileCopyrightText: 2007 Eric Lamarque <eric.lamarque@free.fr>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_ABR_BRUSH_COLLECTION_H
#define KIS_ABR_BRUSH_COLLECTION_H

#include <QImage>
#include <QDataStream>
#include <QString>
#include <kis_debug.h>

#include <kis_scaling_size_brush.h>
#include <kis_types.h>
#include <kis_shared.h>
#include <brushengine/kis_paint_information.h>
#include <kis_abr_brush.h>
#include <KoResource.h>


class QString;
class QIODevice;


struct AbrInfo;

/**
 * load a collection of brushes from an abr file
 */
class BRUSH_EXPORT KisAbrBrushCollection
{

protected:

public:

    /// Construct brush to load filename later as brush
    KisAbrBrushCollection(const QString& filename);

    ~KisAbrBrushCollection() {}

    bool load();

    bool loadFromDevice(QIODevice *dev);

    bool save();

    bool saveToDevice(QIODevice* dev) const;

    bool isLoaded() const;

    /**
     * @return a preview of the brush
     */
    QImage image() const;

    /**
     * @return default file extension for saving the brush
     */
    QString defaultFileExtension() const;

    QList<KisAbrBrushSP> brushes() const {
        return m_abrBrushes->values();
    }

    QSharedPointer<QMap<QString, KisAbrBrushSP>> brushesMap() const {
        return m_abrBrushes;
    }

    KisAbrBrushSP brushByName(QString name) const {
        if (m_abrBrushes->contains(name)) {
            return m_abrBrushes.data()->operator[](name);
        }
        return KisAbrBrushSP();
    }

    /**
     * Brush presets with the Photoshop dynamics, translated to Krita
     * "paintbrush" presets. Only .abr files of version 6 and newer store
     * presets; keys are the resource filenames ("<file>_preset_<n>.kpp").
     */
    QSharedPointer<QMap<QString, KoResourceSP>> presetsMap() const {
        return m_presets;
    }

    /// patterns used by the Texture option of the presets
    QSharedPointer<QMap<QString, KoResourceSP>> patternsMap() const {
        return m_patterns;
    }

    /// what could not be translated, per preset filename
    QMap<QString, QStringList> translationNotes() const {
        return m_translationNotes;
    }

    QDateTime lastModified() const {
        return m_lastModified;
    }

    QString filename() const {
        return m_filename;
    }

protected:
    KisAbrBrushCollection(const KisAbrBrushCollection& rhs);

    void toXML(QDomDocument& d, QDomElement& e) const;

private:

    qint32 abr_brush_load(QDataStream & abr, AbrInfo *abr_hdr, const QString filename, qint32 image_ID, qint32 id);
    qint32 abr_brush_load_v12(QDataStream & abr, AbrInfo *abr_hdr, const QString filename, qint32 image_ID, qint32 id);
    bool loadSectionedFile(const QByteArray &data);
    void loadPatterns(const QByteArray &pattSection);
    void loadPresets(const QByteArray &descSection, const QMap<QString, KisAbrBrushSP> &tipsById);

    bool m_isLoaded;
    QDateTime m_lastModified;
    QString m_filename;
    QSharedPointer<QMap<QString, KisAbrBrushSP>> m_abrBrushes;
    QSharedPointer<QMap<QString, KoResourceSP>> m_presets;
    QSharedPointer<QMap<QString, KoResourceSP>> m_patterns;
    QMap<QString, QByteArray> m_patternData;   ///< .pat bytes by pattern UUID
    QMap<QString, QStringList> m_translationNotes;
};

typedef QSharedPointer<KisAbrBrushCollection> KisAbrBrushCollectionSP;

#endif

