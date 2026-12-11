/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisEmbeddedObjectLayer.h"

#include <QApplication>
#include <QCheckBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMessageBox>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUuid>

#include <KConfigGroup>
#include <KSharedConfig>
#include <klocalizedstring.h>

#include "kis_icon_utils.h"
#include "kis_image.h"
#include "kis_paint_device.h"
#include "kis_layer_properties_icons.h"

namespace {
const char *CONFIG_GROUP = "ImageStudioEmbeddedObjects";
const char *DONT_SHOW_EDIT_NOTE = "DontShowEditContentsNote";
}

KisEmbeddedObjectLayer::KisEmbeddedObjectLayer(KisImageWSP image, const QString &contentsId, const QString &contentsPath,
                                               const QString &name, quint8 opacity, const KoColorSpace *fallbackColorSpace)
    : KisFileLayer(image,
                   contentsPath.isEmpty() ? QString() : QFileInfo(contentsPath).absolutePath(),
                   contentsPath.isEmpty() ? QString() : QFileInfo(contentsPath).fileName(),
                   KisFileLayer::None, QStringLiteral("Bicubic"), name, opacity, fallbackColorSpace)
    , m_contentsId(contentsId)
{
}

KisEmbeddedObjectLayer::KisEmbeddedObjectLayer(const KisEmbeddedObjectLayer &rhs)
    : KisFileLayer(rhs)
    , m_contentsId(rhs.m_contentsId)
    , m_storedContentsName(rhs.m_storedContentsName)
{
}

KisEmbeddedObjectLayer::~KisEmbeddedObjectLayer()
{
}

KisNodeSP KisEmbeddedObjectLayer::clone() const
{
    // copies share the contents, like Layer Via Copy in the classic editor
    return KisNodeSP(new KisEmbeddedObjectLayer(*this));
}

QIcon KisEmbeddedObjectLayer::icon() const
{
    return KisIconUtils::loadIcon("fileLayer");
}

KisBaseNode::PropertyList KisEmbeddedObjectLayer::sectionModelProperties() const
{
    // no file path / "open file" button on the row: the box badge on the
    // thumbnail marks the object, and double-clicking it edits the contents
    return KisLayer::sectionModelProperties();
}

void KisEmbeddedObjectLayer::setSectionModelProperties(const KisBaseNode::PropertyList &properties)
{
    KisLayer::setSectionModelProperties(properties);
}

QString KisEmbeddedObjectLayer::contentsId() const
{
    return m_contentsId;
}

QString KisEmbeddedObjectLayer::contentsPath() const
{
    return path();
}

QString KisEmbeddedObjectLayer::contentsFileName() const
{
    return fileName();
}

QSize KisEmbeddedObjectLayer::contentsSize() const
{
    KisPaintDeviceSP dev = original();
    return dev ? dev->exactBounds().size() : QSize();
}

QByteArray KisEmbeddedObjectLayer::contentsBytes() const
{
    QFile f(contentsPath());
    if (!f.open(QIODevice::ReadOnly)) return QByteArray();
    return f.readAll();
}

void KisEmbeddedObjectLayer::setContents(const QString &contentsId, const QString &contentsPath)
{
    m_contentsId = contentsId;
    const QFileInfo fi(contentsPath);
    setFileName(fi.absolutePath(), fi.fileName());
}

void KisEmbeddedObjectLayer::setStoredContentsName(const QString &fileName)
{
    m_storedContentsName = fileName;
}

QString KisEmbeddedObjectLayer::storedContentsName() const
{
    return !m_storedContentsName.isEmpty() ? m_storedContentsName : contentsFileName();
}

void KisEmbeddedObjectLayer::editContents()
{
    KConfigGroup group = KSharedConfig::openConfig()->group(CONFIG_GROUP);
    if (!group.readEntry(DONT_SHOW_EDIT_NOTE, false)) {
        QMessageBox box(QMessageBox::Information, i18n("ImageStudio"),
                        i18n("After editing the contents, choose File > Save to commit your changes. "
                             "They'll show up in every copy of this Embedded Object when you return to the document."),
                        QMessageBox::Ok, qApp->activeWindow());
        QCheckBox *dontShow = new QCheckBox(i18n("Don't show again"), &box);
        box.setCheckBox(dontShow);
        box.exec();
        if (dontShow->isChecked()) {
            group.writeEntry(DONT_SHOW_EDIT_NOTE, true);
        }
    }

    m_editRequested = true;
    Q_EMIT sigRequestOpenFile();
}

void KisEmbeddedObjectLayer::contentsReloaded()
{
    if (!m_editRequested) return;

    // saved from Edit Contents: the document now differs from its file
    KisImageSP image = this->image();
    if (image) {
        image->setModifiedWithoutUndo();
    }
}

QString KisEmbeddedObjectLayer::newContentsId()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

QString KisEmbeddedObjectLayer::contentsFolder(const QString &contentsId)
{
    const QString base = QStandardPaths::writableLocation(QStandardPaths::TempLocation)
            + QStringLiteral("/ImageStudio-embedded/") + contentsId;
    QDir().mkpath(base);
    return base;
}

QString KisEmbeddedObjectLayer::storeContents(const QString &contentsId, const QString &fileName, const QByteArray &bytes)
{
    const QString path = contentsFolder(contentsId) + QLatin1Char('/') + fileName;
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return QString();
    if (f.write(bytes) != bytes.size()) return QString();
    f.close();
    return path;
}

QString KisEmbeddedObjectLayer::storeContentsFile(const QString &contentsId, const QString &sourcePath, const QString &fileName)
{
    const QString name = fileName.isEmpty() ? QFileInfo(sourcePath).fileName() : fileName;
    const QString path = contentsFolder(contentsId) + QLatin1Char('/') + name;
    QFile::remove(path);
    if (!QFile::copy(sourcePath, path)) return QString();
    QFile::setPermissions(path, QFile::permissions(path) | QFileDevice::WriteOwner);
    return path;
}

QString KisEmbeddedObjectLayer::safeFileName(const QString &layerName, const QString &suffix)
{
    QString base = layerName.trimmed();
    base.replace(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|]")), QStringLiteral("_"));
    if (base.isEmpty()) base = QStringLiteral("Embedded Object");
    if (base.size() > 80) base.truncate(80);
    return base + QLatin1Char('.') + suffix;
}
