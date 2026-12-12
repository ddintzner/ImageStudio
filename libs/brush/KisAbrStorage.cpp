/*
 * SPDX-FileCopyrightText: 2018 Boudewijn Rempt <boud@valdyas.org>
 * SPDX-FileCopyrightText: 2019 Agata Cacko <cacko.azh@gmail.com>
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

#include "KisAbrStorage.h"
#include "KisResourceStorage.h"

#include <QFileInfo>
#include <KisStaticInitializer.h>

KIS_DECLARE_STATIC_INITIALIZER {
    KisStoragePluginRegistry::instance()->addStoragePluginFactory(KisResourceStorage::StorageType::AdobeBrushLibrary, new KisStoragePluginFactory<KisAbrStorage>());
}

namespace {

/// resource type of an url served by this storage
QString resourceTypeForUrl(const QString &url)
{
    if (url.endsWith(".kpp")) return ResourceType::PaintOpPresets;
    if (url.endsWith(".pat")) return ResourceType::Patterns;
    return ResourceType::Brushes;
}

bool isServedType(const QString &resourceType)
{
    return resourceType == ResourceType::Brushes
        || resourceType == ResourceType::PaintOpPresets
        || resourceType == ResourceType::Patterns;
}

QMap<QString, KoResourceSP> resourcesOfType(KisAbrBrushCollectionSP collection, const QString &resourceType)
{
    QMap<QString, KoResourceSP> result;
    if (resourceType == ResourceType::Brushes) {
        const QSharedPointer<QMap<QString, KisAbrBrushSP>> brushes = collection->brushesMap();
        for (auto it = brushes->constBegin(); it != brushes->constEnd(); ++it) {
            result.insert(it.key(), it.value());
        }
    } else if (resourceType == ResourceType::PaintOpPresets) {
        result = *collection->presetsMap();
    } else if (resourceType == ResourceType::Patterns) {
        result = *collection->patternsMap();
    }
    return result;
}

}

/**
 * One tag per .abr file, so its brush tips and its presets show up as a
 * group named after the file, like Photoshop's brush groups.
 */
class AbrTagIterator : public KisResourceStorage::TagIterator
{
public:
    AbrTagIterator(KisAbrBrushCollectionSP brushCollection, const QString &location, const QString &resourceType)
        : m_brushCollection(brushCollection)
        , m_location(location)
        , m_resourceType(resourceType)
    {}

    bool hasNext() const override {
        if (m_resourceType != ResourceType::Brushes && m_resourceType != ResourceType::PaintOpPresets) return false;
        if (m_taggingDone) return false;

        if (!m_brushCollection->isLoaded()) {
            m_brushCollection->load();
        }
        return !resourcesOfType(m_brushCollection, m_resourceType).isEmpty();
    }

    void next() override { m_taggingDone = true; }

    KisTagSP tag() const override
    {
        KisTagSP abrTag(new KisTag());
        abrTag->setUrl(QFileInfo(m_location).fileName());
        abrTag->setName(QFileInfo(m_location).fileName());
        abrTag->setComment(QFileInfo(m_location).fileName());
        abrTag->setFilename(QFileInfo(m_location).fileName());
        abrTag->setResourceType(m_resourceType);
        abrTag->setValid(true);
        abrTag->setDefaultResources(resourcesOfType(m_brushCollection, m_resourceType).keys());

        return abrTag;
    }

private:

    bool m_taggingDone {false};
    KisAbrBrushCollectionSP m_brushCollection;
    QString m_location;
    QString m_resourceType;
};

class AbrIterator : public KisResourceStorage::ResourceIterator
{
public:
    KisAbrBrushCollectionSP m_brushCollection;
    QMap<QString, KoResourceSP> m_resources;
    QMap<QString, KoResourceSP>::const_iterator m_iterator;
    KoResourceSP m_currentResource;
    bool isLoaded;
    QString m_currentUrl;
    QString m_resourceType;


    AbrIterator(KisAbrBrushCollectionSP brushCollection, const QString& resourceType)
        : m_brushCollection(brushCollection)
        , isLoaded(false)
        , m_resourceType(resourceType)
    {
    }

    bool hasNext() const override
    {
        if (!isServedType(m_resourceType)) {
            return false;
        }

        if (!isLoaded) {
            if (!m_brushCollection->isLoaded()) {
                bool success = m_brushCollection->load();
                Q_UNUSED(success); // brush collection will be empty
            }
            AbrIterator *self = const_cast<AbrIterator*>(this);
            self->m_resources = resourcesOfType(m_brushCollection, m_resourceType);
            self->m_iterator = self->m_resources.constBegin();
            self->isLoaded = true;
        }

        return m_iterator != m_resources.constEnd();
    }

    void next() override
    {
        if (!isServedType(m_resourceType)) {
            return;
        }
        KIS_SAFE_ASSERT_RECOVER_RETURN(m_iterator != m_resources.constEnd());
        m_currentResource = m_iterator.value();
        m_currentUrl = m_iterator.key();
        m_iterator++;
    }

    QString url() const override { return m_currentUrl; }
    QString type() const override { return m_resourceType; }
    QDateTime lastModified() const override { return m_brushCollection->lastModified(); }

    KoResourceSP resourceImpl() const override
    {
        return m_currentResource;
    }
};

KisAbrStorage::KisAbrStorage(const QString &location)
    : KisStoragePlugin(location)
    , m_brushCollection(new KisAbrBrushCollection(location))
{
}

KisAbrStorage::~KisAbrStorage()
{

}

KisResourceStorage::ResourceItem KisAbrStorage::resourceItem(const QString &url)
{
    KisResourceStorage::ResourceItem item;
    item.url = url;
    item.resourceType = resourceTypeForUrl(url);
    // last "_" with index is the suffix added by abr_collection
    int indexOfUnderscore = url.lastIndexOf("_");
    QString filenameUrl = url;
    // filenameUrl contains the name of the collection (filename without .abr, brush name without index)
    filenameUrl.remove(indexOfUnderscore, url.length() - indexOfUnderscore);
    item.folder = filenameUrl;
    item.lastModified = QFileInfo(m_brushCollection->filename()).lastModified();
    return item;
}


KoResourceSP KisAbrStorage::resource(const QString &url)
{
    if (!m_brushCollection->isLoaded()) {
        m_brushCollection->load();
    }
    const QString name = QFileInfo(url).fileName();
    const QString resourceType = resourceTypeForUrl(name);
    if (resourceType == ResourceType::Brushes) {
        return m_brushCollection->brushByName(name);
    }
    return resourcesOfType(m_brushCollection, resourceType).value(name);
}

bool KisAbrStorage::loadVersionedResource(KoResourceSP /*resource*/)
{
    return false;
}

bool KisAbrStorage::supportsVersioning() const
{
    return false;
}

QSharedPointer<KisResourceStorage::ResourceIterator> KisAbrStorage::resources(const QString &resourceType)
{
    return QSharedPointer<KisResourceStorage::ResourceIterator>(new AbrIterator(m_brushCollection, resourceType));
}

QSharedPointer<KisResourceStorage::TagIterator> KisAbrStorage::tags(const QString &resourceType)
{
    return QSharedPointer<KisResourceStorage::TagIterator>(new AbrTagIterator(m_brushCollection, location(), resourceType));
}

QImage KisAbrStorage::thumbnail() const
{
    return m_brushCollection->image();
}
