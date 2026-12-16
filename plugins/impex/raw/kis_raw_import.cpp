/*
 *  SPDX-FileCopyrightText: 2008 Cyrille Berger <cberger@cberger.net>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "kis_raw_import.h"

#include <cmath>
#include <cstddef>
#include <exiv2/exiv2.hpp>
#include <utility>
#include <kpluginfactory.h>
#include <libkdcraw_version.h>

#include <kdcraw.h>

#include <KisCursorOverrideLock.h>
#include <KisDocument.h>
#include <KisExiv2IODevice.h>
#include <KisImportExportErrorCode.h>
#include <KoColorSpace.h>
#include <KoColorSpaceRegistry.h>
#include <KoColorSpaceTraits.h>
#include <KoUpdater.h>
#include <kis_debug.h>
#include <kis_group_layer.h>
#include <kis_image.h>
#include <kis_meta_data_backend_registry.h>
#include <kis_meta_data_io_backend.h>
#include <kis_meta_data_tags.h>
#include <kis_paint_device.h>
#include <kis_paint_layer.h>
#include <kis_random_accessor_ng.h>
#include <kis_transaction.h>

#include <QFile>
#include <QFileInfo>
#include <QTextStream>

#include <algorithm>
#include <memory>

#include <kconfiggroup.h>
#include <ksharedconfig.h>

#include <dialogs/IsDevelopEngine.h>
#include <dialogs/IsRawDevelopDialog.h>

using namespace KDcrawIface;

class Q_DECL_HIDDEN MyKDcraw : public KDcraw
{
public:
    MyKDcraw(QPointer<KoUpdater> updater)
        : updater(std::move(updater))
    {
    }

    void setWaitingDataProgress(double value) override
    {
        if (updater)
            updater->setProgress(static_cast<int>(value * 100.0));
    }

private:
    QPointer<KoUpdater> updater;
};

K_PLUGIN_FACTORY_WITH_JSON(KisRawImportFactory, "krita_raw_import.json", registerPlugin<KisRawImport>();)

KisRawImport::KisRawImport(QObject *parent, const QVariantList &)
    : KisImportExportFilter(parent)
{
}

KisRawImport::~KisRawImport()
{
}

inline quint16 correctIndian(quint16 v)
{
#if KDCRAW_VERSION < 0x000400
    return ((v & 0x00FF) << 8) | ((v & 0xFF00 >> 8));
#else
    return v;
#endif
}

namespace
{

QString sidecarPath(const QString &raw)
{
    return raw + QStringLiteral(".isdev");
}

/// develop settings saved for this file: our sidecar, else an .xmp sidecar, else the raw defaults
IsDevelop::Settings loadSettings(const QString &raw)
{
    QFile side(sidecarPath(raw));
    if (side.open(QIODevice::ReadOnly)) {
        return IsRawDevelopDialog::fromText(QString::fromUtf8(side.readAll()), true);
    }
    const QFileInfo fi(raw);
    const QStringList xmpNames {QString(fi.path() + QLatin1Char('/') + fi.completeBaseName() + QStringLiteral(".xmp")),
                                QString(raw + QStringLiteral(".xmp"))};
    for (const QString &xmpName : xmpNames) {
        QFile xmp(xmpName);
        if (xmp.open(QIODevice::ReadOnly)) {
            IsDevelop::Settings s = IsRawDevelopDialog::savedDefaults(true);
            if (IsDevelop::readXmpSettings(xmp.readAll().toStdString(), s)) return s;
        }
    }
    return IsRawDevelopDialog::savedDefaults(true);
}

void saveSettings(const QString &raw, const IsDevelop::Settings &s)
{
    QFile side(sidecarPath(raw));
    if (side.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        side.write(IsRawDevelopDialog::toText(s).toUtf8());
    }
}

QString cameraInfo(const DcrawInfoContainer &id)
{
    QString cam = id.make.trimmed();
    const QString model = id.model.trimmed();
    if (!model.isEmpty()) cam = model.startsWith(cam, Qt::CaseInsensitive) || cam.isEmpty() ? model : cam + QLatin1Char(' ') + model;
    return cam;
}

QString shotInfo(const DcrawInfoContainer &id)
{
    QStringList parts;
    if (id.aperture > 0) parts << QStringLiteral("f/%1").arg(double(id.aperture), 0, 'f', id.aperture < 10 ? 1 : 0);
    if (id.exposureTime > 0) {
        parts << (id.exposureTime >= 0.5f ? QStringLiteral("%1 s").arg(double(id.exposureTime), 0, 'g', 3)
                                          : QStringLiteral("1/%1 s").arg(qRound(1.0 / double(id.exposureTime))));
    }
    if (id.sensitivity > 0) parts << QStringLiteral("ISO %1").arg(qRound(double(id.sensitivity)));
    if (id.focalLength > 0) parts << QStringLiteral("%1 mm").arg(qRound(double(id.focalLength)));
    return parts.join(QStringLiteral("  "));
}

KConfigGroup rawConfig()
{
    return KSharedConfig::openConfig()->group(QStringLiteral("RawDevelop"));
}

} // namespace

KisImportExportErrorCode
KisRawImport::convert(KisDocument *document, QIODevice * /*io*/, KisPropertiesConfigurationSP /*configuration*/)
{
    using Pixels = IsRawDevelopDialog::Pixels;

    // ---- decode with fixed settings: the develop settings do the rest
    RawDecodingSettings settings;
    settings.sixteenBitsImage = true;
    settings.outputColorSpace = RawDecodingSettings::SRGB;
    settings.whiteBalance = RawDecodingSettings::CAMERA;
    settings.RAWQuality = RawDecodingSettings::AHD;

    auto full = std::make_shared<Pixels>();
    {
        KisCursorOverrideLock cursorLock(Qt::WaitCursor);
        QByteArray imageData;
        int width = 0;
        int height = 0;
        int rgbmax = 0;
        MyKDcraw dcraw(updater());
        if (!dcraw.decodeRAWImage(filename(), settings, imageData, width, height, rgbmax))
            return ImportExportCodes::FileFormatIncorrect;
        if (width <= 0 || height <= 0 || imageData.size() < qint64(width) * height * 6)
            return ImportExportCodes::FileFormatIncorrect;

        // R,G,B 16-bit -> B,G,R,A
        full->w = width;
        full->h = height;
        full->bgra.resize(size_t(width) * height * 4);
        const auto *src = reinterpret_cast<const quint16 *>(imageData.constData());
        quint16 *dst = full->bgra.data();
        const size_t n = size_t(width) * height;
        for (size_t i = 0; i < n; ++i, src += 3, dst += 4) {
            dst[0] = correctIndian(src[2]);
            dst[1] = correctIndian(src[1]);
            dst[2] = correctIndian(src[0]);
            dst[3] = 0xFFFF;
        }
    }
    const int width = full->w;
    const int height = full->h;

    IsDevelop::Settings develop = loadSettings(filename());
    bool sixteen = rawConfig().readEntry("SixteenBit", true);

    if (!batchMode()) {
        DcrawInfoContainer ident;
        IsRawDevelopDialog::Info info;
        info.fileName = filename();
        if (KDcraw::rawFileIdentify(ident, filename())) {
            info.camera = cameraInfo(ident);
            info.shot = shotInfo(ident);
        }

        // zoomed-in areas come straight from the decoded pixels
        IsRawDevelopDialog::RegionProvider provider = [full](const QRect &r, double scale, Pixels &out) -> bool {
            const QRect area = r.intersected(QRect(0, 0, full->w, full->h));
            if (area.isEmpty()) return false;
            Pixels part;
            part.w = area.width();
            part.h = area.height();
            part.bgra.resize(size_t(part.w) * part.h * 4);
            for (int y = 0; y < part.h; ++y) {
                const quint16 *s = full->bgra.data() + (size_t(area.y() + y) * full->w + area.x()) * 4;
                std::copy(s, s + size_t(part.w) * 4, part.bgra.data() + size_t(y) * part.w * 4);
            }
            if (scale >= 0.999) {
                out = std::move(part);
                return true;
            }
            const int side = std::max(1, int(std::ceil(std::max(part.w, part.h) * scale)));
            out = IsRawDevelopDialog::scaled(part.bgra.data(), part.w, part.h, side);
            return true;
        };

        Pixels proxy = IsRawDevelopDialog::scaled(full->bgra.data(), width, height, 2048);
        IsRawDevelopDialog dlg(IsRawDevelopDialog::OpenMode);
        dlg.setImage(QSize(width, height), std::move(proxy), provider);
        dlg.setInfo(info);
        dlg.setSixteenBit(sixteen);
        dlg.setSettings(develop);
        dlg.exec();

        const IsRawDevelopDialog::OpenResult result = dlg.openResult();
        if (result == IsRawDevelopDialog::Cancelled) {
            return ImportExportCodes::Cancelled;
        }
        develop = dlg.settings();
        sixteen = dlg.sixteenBit();
        rawConfig().writeEntry("SixteenBit", sixteen);
        saveSettings(filename(), develop);
        IsRawDevelopDialog::rememberPrevious(develop);
        if (result == IsRawDevelopDialog::Done) {
            // settings saved, nothing to open (like PS's Done)
            return ImportExportCodes::Cancelled;
        }
    }

    KisCursorOverrideLock cursorLock(Qt::WaitCursor);

    // ---- render the develop settings at full size
    std::vector<quint16> developed(size_t(width) * height * 4);
    {
        IsDevelop::SourceView view;
        view.w = width;
        view.h = height;
        for (int c = 0; c < 4; ++c) view.ch[c] = full->bgra.data() + c;
        view.pixStep = 4;
        view.rowStride = (long long)width * 4;
        const IsDevelop::Analysis a = IsDevelop::analyse(view);
        const IsDevelop::Prepared p = IsDevelop::prepare(develop, a);
        IsDevelop::Frame f;
        f.imageW = width;
        f.imageH = height;
        f.scale = 1.0;
        IsDevelop::render(view, a, p, f, 0, 0, width, height, [&](int y, const float *row, int n) {
            if (y < 0 || y >= height) return;
            quint16 *o = developed.data() + size_t(y) * width * 4;
            for (int x = 0; x < std::min(n, width); ++x) {
                for (int c = 0; c < 3; ++c) {
                    // R,G,B -> B,G,R
                    o[x * 4 + 2 - c] = quint16(std::lround(std::clamp(row[x * 4 + c], 0.f, 1.f) * 65535.f));
                }
                o[x * 4 + 3] = 0xFFFF;
            }
        });
    }
    full.reset();
    if (updater()) updater()->setProgress(80);

    // Init the image (develop output is sRGB, 8 or 16 bits per channel)
    const KoColorProfile *profile = KoColorSpaceRegistry::instance()->p709SRGBProfile();
    const KoColorSpace *cs = sixteen ? KoColorSpaceRegistry::instance()->rgb16(profile)
                                     : KoColorSpaceRegistry::instance()->rgb8(profile);
    KisImageSP image = new KisImage(document->createUndoStore(), width, height, cs, filename());
    KIS_ASSERT_RECOVER_RETURN_VALUE(!image.isNull(), ImportExportCodes::InternalError);

    KisPaintLayerSP layer = new KisPaintLayer(image, image->nextLayerName(), quint8_MAX);
    KIS_ASSERT_RECOVER_RETURN_VALUE(!layer.isNull(), ImportExportCodes::InternalError);
    image->addNode(layer, image->rootLayer());

    KisPaintDeviceSP device = layer->paintDevice();
    KIS_ASSERT_RECOVER_RETURN_VALUE(!device.isNull(), ImportExportCodes::InternalError);

    if (sixteen) {
        device->writeBytes(reinterpret_cast<const quint8 *>(developed.data()), 0, 0, width, height);
    } else {
        std::vector<quint8> eight(developed.size());
        for (size_t i = 0; i < developed.size(); ++i) eight[i] = quint8((developed[i] * 255u + 32767u) / 65535u);
        device->writeBytes(eight.data(), 0, 0, width, height);
    }
    developed.clear();
    developed.shrink_to_fit();
    if (updater()) updater()->setProgress(90);

        {
            // HACK!! Externally parse the Exif metadata
            // libtiff has no way to access the fields wholesale
            try {
                KisExiv2IODevice::ptr_type basicIoDevice(new KisExiv2IODevice(filename()));

#if EXIV2_TEST_VERSION(0,28,0)
                const std::unique_ptr<Exiv2::Image> readImg = Exiv2::ImageFactory::open(std::move(basicIoDevice));
#else
                const std::unique_ptr<Exiv2::Image> readImg(Exiv2::ImageFactory::open(basicIoDevice).release());
#endif

                readImg->readMetadata();

                const KisMetaData::IOBackend *io = KisMetadataBackendRegistry::instance()->value("exif");

                // All IFDs are paint layer children of root
                KisNodeSP node = image->rootLayer()->firstChild();

                QBuffer ioDevice;

                {
                    // Synthesize the Exif blob
                    Exiv2::ExifData tempData;
                    Exiv2::Blob tempBlob;

                    // NOTE: do not use std::copy_if, auto_ptrs beware
                    for (const Exiv2::Exifdatum &i : readImg->exifData()) {
                        const uint16_t tag = i.tag();

                        if (tag == Exif::Image::ImageWidth || tag == Exif::Image::ImageLength
                            || tag == Exif::Image::BitsPerSample || tag == Exif::Image::Compression
                            || tag == Exif::Image::PhotometricInterpretation || tag == Exif::Image::Orientation
                            || tag == Exif::Image::SamplesPerPixel || tag == Exif::Image::PlanarConfiguration
                            || tag == Exif::Image::YCbCrSubSampling || tag == Exif::Image::YCbCrPositioning
                            || tag == Exif::Image::XResolution || tag == Exif::Image::YResolution
                            || tag == Exif::Image::ResolutionUnit || tag == Exif::Image::TransferFunction
                            || tag == Exif::Image::WhitePoint || tag == Exif::Image::PrimaryChromaticities
                            || tag == Exif::Image::YCbCrCoefficients || tag == Exif::Image::ReferenceBlackWhite
                            || tag == Exif::Image::InterColorProfile) {
                            dbgMetaData << "Ignoring TIFF-specific" << i.key().c_str();
                            continue;
                        }

                        tempData.add(i);
                    }

                    // Encode into temporary blob
                    Exiv2::ExifParser::encode(tempBlob, Exiv2::littleEndian, tempData);

                    // Reencode into Qt land
                    ioDevice.setData(reinterpret_cast<char *>(tempBlob.data()), static_cast<int>(tempBlob.size()));
                }

                // Get layer
                KisLayer *layer = qobject_cast<KisLayer *>(node.data());
                KIS_ASSERT_RECOVER(layer)
                {
                    errFile << "Attempted to import metadata on an empty document";
                    return ImportExportCodes::InternalError;
                }

                // Inject the data as any other IOBackend
                io->loadFrom(layer->metaData(), &ioDevice);
#if EXIV2_TEST_VERSION(0,28,0)
            } catch (Exiv2::Error &e) {
                errFile << "Failed injecting TIFF metadata:" << Exiv2::Error(e.code()).what();
#else
            } catch (Exiv2::AnyError &e) {
                errFile << "Failed metadata import:" << e.code() << e.what();
#endif
            }
        }

    document->setCurrentImage(image);
    if (updater()) updater()->setProgress(updater()->maximum());
    return ImportExportCodes::OK;
}

#include "kis_raw_import.moc"
