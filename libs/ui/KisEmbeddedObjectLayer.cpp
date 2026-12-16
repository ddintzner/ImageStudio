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
#include "kis_transform_worker.h"
#include "kis_filter_strategy.h"
#include "kis_algebra_2d.h"
#include <kundo2command.h>
#include <QtMath>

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
    , m_contents(rhs.m_contents ? new KisPaintDevice(*rhs.m_contents) : nullptr)
    , m_linear(rhs.m_linear)
    , m_renderOffset(rhs.m_renderOffset)
    , m_originFrac(rhs.m_originFrac)
    , m_hasStoredOrigin(rhs.m_hasStoredOrigin)
    , m_storedOrigin(rhs.m_storedOrigin)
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
    KisPaintDeviceSP dev = m_contents ? m_contents : original();
    return dev ? dev->exactBounds().size() : QSize();
}

// ------------------------------------------------------------- transform

namespace {
/// one undo step of an object transform; redo/undo re-render the contents
class EmbeddedObjectTransformCommand : public KUndo2Command
{
public:
    EmbeddedObjectTransformCommand(KisEmbeddedObjectLayer *layer,
                                   const QTransform &oldLinear, const QPointF &oldOrigin,
                                   const QTransform &newLinear, const QPointF &newOrigin,
                                   const KUndo2MagicString &text)
        : KUndo2Command(text)
        , m_layer(layer)
        , m_oldLinear(oldLinear), m_oldOrigin(oldOrigin)
        , m_newLinear(newLinear), m_newOrigin(newOrigin)
    {
    }
    void redo() override { m_layer->applyObjectTransform(m_newLinear, m_newOrigin); }
    void undo() override { m_layer->applyObjectTransform(m_oldLinear, m_oldOrigin); }
private:
    KisSharedPtr<KisEmbeddedObjectLayer> m_layer;
    QTransform m_oldLinear;
    QPointF m_oldOrigin;
    QTransform m_newLinear;
    QPointF m_newOrigin;
};

QTransform linearPart(const QTransform &t)
{
    return QTransform(t.m11(), t.m12(), t.m21(), t.m22(), 0, 0);
}
}

QTransform KisEmbeddedObjectLayer::objectTransform() const
{
    return m_linear;
}

QPointF KisEmbeddedObjectLayer::objectOrigin() const
{
    if (!m_contents && m_hasStoredOrigin) return m_storedOrigin;
    return QPointF(x() - m_renderOffset.x(), y() - m_renderOffset.y()) + m_originFrac;
}

bool KisEmbeddedObjectLayer::hasObjectTransform() const
{
    return !m_linear.isIdentity();
}

qreal KisEmbeddedObjectLayer::objectAngle() const
{
    if (m_linear.isIdentity()) return 0.0;
    // direction of the contents' top edge, in screen degrees (clockwise
    // positive like the classic editor's angle field)
    const QPointF e = m_linear.map(QPointF(1, 0));
    qreal deg = qRadiansToDegrees(std::atan2(e.y(), e.x()));
    if (qAbs(deg) < 1e-6) deg = 0.0;
    return deg;
}

QRectF KisEmbeddedObjectLayer::objectRect() const
{
    const QSize size = contentsSize();
    const QPointF o = objectOrigin();
    return QRectF(o, QSizeF(size));
}

KUndo2Command *KisEmbeddedObjectLayer::transform(const QTransform &t)
{
    // the object keeps its contents: fold the matrix into its own transform
    // and re-render (KisFileLayer refuses transforms)
    if (!m_contents) return nullptr;
    const QPointF oldOrigin = objectOrigin();
    const QTransform newLinear = m_linear * linearPart(t);
    const QPointF newOrigin = t.map(oldOrigin);
    return new EmbeddedObjectTransformCommand(this, m_linear, oldOrigin, newLinear, newOrigin,
                                              kundo2_i18n("Transform"));
}

KUndo2Command *KisEmbeddedObjectLayer::createResetTransformCommand()
{
    if (!m_contents) return nullptr;
    const QPointF oldOrigin = objectOrigin();
    const QSizeF size(contentsSize());
    // keep the centre of the transformed object where it is now
    const QPointF centre = oldOrigin + m_linear.map(QPointF(size.width() / 2.0, size.height() / 2.0));
    // whole pixels, so the reset contents are as crisp as the original
    const QPointF exact = centre - QPointF(size.width() / 2.0, size.height() / 2.0);
    const QPointF newOrigin(qRound(exact.x()), qRound(exact.y()));
    if (m_linear.isIdentity() && newOrigin == oldOrigin) return nullptr;
    return new EmbeddedObjectTransformCommand(this, m_linear, oldOrigin, QTransform(), newOrigin,
                                              kundo2_i18n("Reset Transform"));
}

KUndo2Command *KisEmbeddedObjectLayer::createSetAngleCommand(qreal degrees)
{
    if (!m_contents) return nullptr;
    const qreal delta = degrees - objectAngle();
    if (qFuzzyIsNull(delta)) return nullptr;
    const QPointF oldOrigin = objectOrigin();
    const QSizeF size(contentsSize());
    const QPointF centre = oldOrigin + m_linear.map(QPointF(size.width() / 2.0, size.height() / 2.0));
    QTransform rot;
    rot.translate(centre.x(), centre.y());
    rot.rotate(delta);
    rot.translate(-centre.x(), -centre.y());
    const QTransform newLinear = m_linear * linearPart(rot);
    const QPointF newOrigin = rot.map(oldOrigin);
    return new EmbeddedObjectTransformCommand(this, m_linear, oldOrigin, newLinear, newOrigin,
                                              kundo2_i18n("Rotate"));
}

void KisEmbeddedObjectLayer::applyObjectTransform(const QTransform &linear, const QPointF &origin)
{
    m_linear = linear;
    if (!m_contents) {
        m_hasStoredOrigin = true;
        m_storedOrigin = origin;
        return;
    }
    const QRect oldExtent = paintDevice()->extent();
    renderObject(origin);
    setDirty(oldExtent | paintDevice()->extent());
}

void KisEmbeddedObjectLayer::setStoredObjectTransform(const QTransform &linear, const QPointF &origin)
{
    m_linear = linear;
    m_hasStoredOrigin = true;
    m_storedOrigin = origin;
}

void KisEmbeddedObjectLayer::renderObject(const QPointF &origin)
{
    KisPaintDeviceSP target = paintDevice();
    if (!m_contents || !target) return;

    const QPoint whole(qFloor(origin.x()), qFloor(origin.y()));
    const QPointF frac = origin - QPointF(whole);

    KisPaintDeviceSP dev = new KisPaintDevice(*m_contents);
    const QTransform t = m_linear * QTransform::fromTranslate(frac.x(), frac.y());
    if (!t.isIdentity()) {
        const KisAlgebra2D::DecomposedMatrix m(t);
        if (m.isValid()) {
            KisTransformWorker worker(dev, m.scaleX, m.scaleY, m.shearXY, 0.0,
                                      qDegreesToRadians(m.angle), m.dx, m.dy, nullptr,
                                      KisFilterStrategyRegistry::instance()->get(scalingFilter()));
            worker.run();
        }
    }
    m_renderOffset = QPoint(dev->x(), dev->y());
    m_originFrac = frac;
    target->makeCloneFrom(dev, dev->extent());
    target->setX(m_renderOffset.x() + whole.x());
    target->setY(m_renderOffset.y() + whole.y());
}

void KisEmbeddedObjectLayer::placeLoadedContents(KisPaintDeviceSP device, qint32 oldX, qint32 oldY)
{
    // where the object was before this (re)load
    const QPointF origin = m_hasStoredOrigin
            ? m_storedOrigin
            : QPointF(oldX - m_renderOffset.x(), oldY - m_renderOffset.y()) + m_originFrac;
    m_hasStoredOrigin = false;

    m_contents = new KisPaintDevice(*device);
    m_contents->setX(0);
    m_contents->setY(0);
    renderObject(origin);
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
