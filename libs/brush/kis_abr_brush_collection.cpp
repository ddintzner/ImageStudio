/*
 *  SPDX-FileCopyrightText: 2010 Boudewijn Rempt <boud@valdyas.org>
 *  SPDX-FileCopyrightText: 2010 Lukáš Tvrdý <lukast.dev@gmail.com>
 *  SPDX-FileCopyrightText: 2007 Eric Lamarque <eric.lamarque@free.fr>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <QtEndian>

#include "kis_abr_brush_collection.h"
#include "kis_abr_brush.h"
#include "KisAbrDescriptorReader.h"
#include "KisAbrFile.h"
#include "KisAbrPresetTranslator.h"
#include "KisBrushSettingsModel.h"

#include <KisGlobalResourcesInterface.h>
#include <KoPattern.h>
#include <KisResourceTypes.h>
#include <asl/kis_asl_reader.h>
#include <brushengine/kis_paintop_preset.h>
#include <brushengine/kis_paintop_settings.h>

#include <QDomElement>
#include <QFile>
#include <QImage>
#include <QPoint>
#include <QColor>
#include <QByteArray>
#include <kis_debug.h>
#include <QString>
#include <QBuffer>
#include <QFileInfo>
#include <KoMD5Generator.h>
#include <klocalizedstring.h>

#include <KoColor.h>


struct AbrInfo {
    //big endian
    short version;
    short subversion;
    // count of the images (brushes) in the abr file
    short count;
};

/// save the QImages as png files to directory image_tests
static QImage convertToQImage(char * buffer, qint32 width, qint32 height)
{
    // create 8-bit indexed image
    QImage img(width, height, QImage::Format_RGB32);
    int pos = 0;
    int value = 0;
    for (int y = 0; y < height; y++) {
        QRgb *pixel = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < width; x++, pos++) {
            value = 255 - buffer[pos];
            pixel[x] = qRgb(value, value , value);
        }

    }

    return img;
}

static qint32 rle_decode(QDataStream & abr, char *buffer, qint32 height)
{
    qint32 n;
    char ptmp;
    char ch;
    int i, j, c;
    short *cscanline_len;
    char *data = buffer;

    // read compressed size foreach scanline
    cscanline_len = new short[ height ];
    for (i = 0; i < height; i++) {
        // short
        abr >> cscanline_len[i];
    }

    // unpack each scanline data
    for (i = 0; i < height; i++) {
        for (j = 0; j < cscanline_len[i];) {
            // char
            if (!abr.device()->getChar(&ptmp)) {
                break;
            }
            n = ptmp;

            j++;
            if (n >= 128)     // force sign
                n -= 256;
            if (n < 0) {      // copy the following char -n + 1 times
                if (n == -128)  // it's a nop
                    continue;
                n = -n + 1;
                // char
                if (!abr.device()->getChar(&ch)) {
                    break;
                }

                j++;
                for (c = 0; c < n; c++, data++) {
                    *data = ch;
                }
            }
            else {
                // read the following n + 1 chars (no compr)
                for (c = 0; c < n + 1; c++, j++, data++) {
                    // char
                    if (!abr.device()->getChar(data))  {
                        break;
                    }
                }
            }
        }
    }
    delete [] cscanline_len;
    return 0;
}


static QString abr_v1_brush_name(const QString filename, qint32 id)
{
    QString result = filename;
    int pos = filename.lastIndexOf('.');
    result.remove(pos, 4);
    QTextStream(&result) << "_" << id;
    return result;
}

static bool abr_supported_content(AbrInfo *abr_hdr)
{
    switch (abr_hdr->version) {
    case 1:
    case 2:
        return true;
        break;
    }
    return false;
}

static bool abr_read_content(QDataStream & abr, AbrInfo *abr_hdr)
{

    abr >> abr_hdr->version;
    abr_hdr->subversion = 0;
    abr_hdr->count = 0;

    switch (abr_hdr->version) {
    case 1:
    case 2:
        abr >> abr_hdr->count;
        break;
    default:
        // unknown versions
        break;
    }
    // next bytes in abr are samples data

    return true;
}


static QString abr_read_ucs2_text(QDataStream & abr)
{
    quint32 name_size;
    quint32 buf_size;
    uint   i;
    /* two-bytes characters encoded (UCS-2)
    *  format:
    *   long : size - number of characters in string
    *   data : zero terminated UCS-2 string
    */

    // long
    abr >> name_size;
    if (name_size == 0) {
        return QString();
    }

    //buf_size = name_size * 2;
    buf_size = name_size;

    //name_ucs2 = (char*) malloc (buf_size * sizeof (char));
    //name_ucs2 = new char[buf_size];

    ushort * name_ucs2 = new ushort[buf_size];
    for (i = 0; i < buf_size ; i++) {
        //* char*/
        //abr >> name_ucs2[i];

        // I will use ushort as that is input to fromUtf16
        abr >>  name_ucs2[i];
    }
    QString name_utf8 = QString::fromUtf16(name_ucs2, buf_size);
    delete [] name_ucs2;

    return name_utf8;
}


qint32 KisAbrBrushCollection::abr_brush_load_v12(QDataStream & abr, AbrInfo *abr_hdr, const QString filename, qint32 image_ID, qint32 id)
{
    Q_UNUSED(image_ID);
    short brush_type;
    qint32 brush_size;
    qint32 next_brush;

    qint32 top, left, bottom, right;
    qint16 depth;
    char compression;
    QString name;

    qint32 width, height;
    qint32 size;

    qint32 layer_ID = -1;
    char   *buffer;

    // short
    abr >> brush_type;
    // long
    abr >> brush_size;
    next_brush = abr.device()->pos() + brush_size;

    if (brush_type == 1) {
        // computed brush
        // FIXME: support it!
        warnKrita  << "WARNING: computed brush unsupported, skipping.";
        abr.device()->seek(abr.device()->pos() + next_brush);
        // TODO: test also this one abr.skipRawData(next_brush);
    }
    else if (brush_type == 2) {
        // sampled brush
        // discard 4 misc bytes and 2 spacing bytes
        abr.device()->seek(abr.device()->pos() + 6);

        if (abr_hdr->version == 2)
            name = abr_read_ucs2_text(abr);
        if (name.isNull()) {
            name = abr_v1_brush_name(filename, id);
        }

        // discard 1 byte for antialiasing and 4 x short for short bounds
        abr.device()->seek(abr.device()->pos() + 9);

        // long
        abr >> top;
        abr >> left;
        abr >> bottom;
        abr >> right;
        // short
        abr >> depth;
        // char
        abr.device()->getChar(&compression);

        width = right - left;
        height = bottom - top;
        size = width * (depth >> 3) * height;

        /* FIXME: support wide brushes */
        if (height > 16384) {
            warnKrita << "WARNING: wide brushes not supported";
            abr.device()->seek(next_brush);
        }
        else {
            buffer = (char*)malloc(size);

            if (!compression) {
                // not compressed - read raw bytes as brush data
                abr.readRawData(buffer, size);
            } else {
                rle_decode(abr, buffer, height);
            }

            KisAbrBrushSP abrBrush;
            QImage brushTipImage = convertToQImage(buffer, width, height);
            if (m_abrBrushes->contains(name)) {
                abrBrush = m_abrBrushes.data()->operator[](name);
            }
            else {
                abrBrush = KisAbrBrushSP(new KisAbrBrush(name, this));
                QBuffer buf;
                buf.open(QFile::ReadWrite);
                brushTipImage.save(&buf, "PNG");
                abrBrush->setMD5Sum(KoMD5Generator::generateHash(buf.data()));
            }

            abrBrush->setBrushTipImage(brushTipImage);
            // XXX: call extra setters on abrBrush for other options of ABR brushes   free (buffer);
            abrBrush->setValid(true);
            abrBrush->setName(name);
            m_abrBrushes.data()->operator[](name) = abrBrush;
            layer_ID = 1;
        }
    }
    else {
        warnKrita << "Unknown ABR brush type, skipping.";
        abr.device()->seek(next_brush);
    }

    return layer_ID;
}


qint32 KisAbrBrushCollection::abr_brush_load(QDataStream & abr, AbrInfo *abr_hdr, const QString filename, qint32 image_ID, qint32 id)
{
    qint32 layer_ID = -1;
    switch (abr_hdr->version) {
    case 1:
        Q_FALLTHROUGH();
        // fall through, version 1 and 2 are compatible
    case 2:
        layer_ID = abr_brush_load_v12(abr, abr_hdr, filename, image_ID, id);
        break;
    }

    return layer_ID;
}


KisAbrBrushCollection::KisAbrBrushCollection(const QString& filename)
    : m_isLoaded(false)
    , m_lastModified()
    , m_filename(filename)
    , m_abrBrushes(new QMap<QString, KisAbrBrushSP>())
    , m_presets(new QMap<QString, KoResourceSP>())
    , m_patterns(new QMap<QString, KoResourceSP>())
{
}

KisAbrBrushCollection::KisAbrBrushCollection(const KisAbrBrushCollection& rhs)
    : m_isLoaded(rhs.m_isLoaded)
    , m_lastModified(rhs.m_lastModified)
    , m_filename(rhs.m_filename)
    , m_presets(rhs.m_presets)
    , m_patterns(rhs.m_patterns)
    , m_patternData(rhs.m_patternData)
    , m_translationNotes(rhs.m_translationNotes)
{
    m_abrBrushes.reset(new QMap<QString, KisAbrBrushSP>());
    for (auto it = rhs.m_abrBrushes->begin();
         it != rhs.m_abrBrushes->end();
         ++it) {

        m_abrBrushes->insert(it.key(), KisAbrBrushSP(new KisAbrBrush(*it.value(), this)));
    }
}

bool KisAbrBrushCollection::load()
{
    m_isLoaded = true;
    QFile file(filename());
    QFileInfo info(file);
    m_lastModified = info.lastModified();
    // check if the file is open correctly
    if (!file.open(QIODevice::ReadOnly)) {
        warnKrita << "Can't open file " << filename();
        return false;
    }

    bool res = loadFromDevice(&file);
    file.close();

    return res;

}

bool KisAbrBrushCollection::loadFromDevice(QIODevice *dev)
{
    AbrInfo abr_hdr;
    qint32 image_ID;
    int i;
    qint32 layer_ID;

    QByteArray ba = dev->readAll();

    if (ba.size() >= 2 && KisAbrFile::isSectionedVersion(qFromBigEndian<qint16>(reinterpret_cast<const uchar*>(ba.constData())))) {
        return loadSectionedFile(ba);
    }

    QBuffer buf(&ba);
    buf.open(QIODevice::ReadOnly);
    QDataStream abr(&buf);


    if (!abr_read_content(abr, &abr_hdr)) {
        warnKrita << "Error: cannot parse ABR file: " << filename();
        return false;
    }

    if (!abr_supported_content(&abr_hdr)) {
        warnKrita << "ERROR: unable to decode abr format version " << abr_hdr.version << "(subver " << abr_hdr.subversion << ")";
        return false;
    }

    if (abr_hdr.count == 0) {
        errKrita << "ERROR: no sample brush found in " << filename();
        return false;
    }

    image_ID = 123456;

    for (i = 0; i < abr_hdr.count; i++) {
        layer_ID = abr_brush_load(abr, &abr_hdr, QFileInfo(filename()).fileName(), image_ID, i + 1);
        if (layer_ID == -1) {
            warnKrita << "Warning: problem loading brush #" << i << " in " << filename();
        }
    }

    return true;

}

namespace {

QString abrBaseName(const QString &filename)
{
    QString result = QFileInfo(filename).fileName();
    const int pos = result.lastIndexOf('.');
    if (pos > 0) {
        result.truncate(pos);
    }
    return result;
}

}

bool KisAbrBrushCollection::loadSectionedFile(const QByteArray &data)
{
    KisAbrFile::Contents contents;
    if (!KisAbrFile::read(data, &contents)) {
        warnKrita << "ERROR: unable to decode abr file" << filename() << contents.warnings;
        return false;
    }

    Q_FOREACH (const QString &warning, contents.warnings) {
        warnKrita << "ABR" << filename() << ":" << warning;
    }

    const QString fileName = QFileInfo(filename()).fileName();
    QMap<QString, KisAbrBrushSP> tipsById;

    for (int i = 0; i < contents.samples.size(); i++) {
        const KisAbrFile::Sample &sample = contents.samples[i];
        if (sample.image.isNull()) continue;

        // remove .abr and add the index, so test.abr -> test_12; existing
        // presets refer to the tips by these names
        const QString name = abr_v1_brush_name(fileName, i + 1);

        KisAbrBrushSP abrBrush;
        if (m_abrBrushes->contains(name)) {
            abrBrush = m_abrBrushes->value(name);
        } else {
            abrBrush = KisAbrBrushSP(new KisAbrBrush(name, this));
            QBuffer buf;
            buf.open(QFile::ReadWrite);
            sample.image.save(&buf, "PNG");
            abrBrush->setMD5Sum(KoMD5Generator::generateHash(buf.data()));
        }

        abrBrush->setBrushTipImage(sample.image);
        abrBrush->setValid(true);
        abrBrush->setName(name);
        m_abrBrushes->insert(name, abrBrush);

        if (!sample.id.isEmpty()) {
            tipsById.insert(sample.id, abrBrush);
        }
    }

    loadPatterns(contents.patt);
    loadPresets(contents.desc, tipsById);

    if (m_abrBrushes->isEmpty() && m_presets->isEmpty()) {
        errKrita << "ERROR: no brush found in " << filename();
        return false;
    }
    return true;
}

void KisAbrBrushCollection::loadPatterns(const QByteArray &pattSection)
{
    if (pattSection.isEmpty()) return;

    QByteArray section(pattSection);
    QBuffer buf(&section);
    buf.open(QIODevice::ReadOnly);
    const QDomDocument doc = KisAslReader::readPsdSectionPattern(buf, section.size());

    const QString base = abrBaseName(filename());
    const QDomNodeList nodes = doc.elementsByTagName("node");

    for (int i = 0; i < nodes.size(); i++) {
        const QDomElement el = nodes.at(i).toElement();
        if (el.attribute("classId") != "KisPattern") continue;

        QString uuid;
        QString name;
        QByteArray patData;

        for (QDomElement child = el.firstChildElement(); !child.isNull(); child = child.nextSiblingElement()) {
            const QString key = child.attribute("key");
            if (key == "Idnt") {
                uuid = child.attribute("value").trimmed();
            } else if (key == "Nm  ") {
                name = child.attribute("value");
            } else if (key == "Data" && child.firstChild().isCDATASection()) {
                patData = qUncompress(QByteArray::fromBase64(child.firstChild().toCDATASection().data().toLatin1()));
            }
        }

        if (uuid.isEmpty() || patData.isEmpty()) continue;

        const QString patternFilename = QString("%1_%2.pat").arg(base, uuid);
        KoPatternSP pattern(new KoPattern(patternFilename));
        QBuffer patBuf(&patData);
        patBuf.open(QIODevice::ReadOnly);
        if (!pattern->loadPatFromDevice(&patBuf) || !pattern->valid()) {
            warnKrita << "ABR" << filename() << ": could not load pattern" << uuid << name;
            continue;
        }
        if (!name.isEmpty()) {
            pattern->setName(name);
        }
        pattern->setFilename(patternFilename);
        pattern->setMD5Sum(KoMD5Generator::generateHash(patData));
        pattern->setValid(true);

        m_patterns->insert(patternFilename, pattern);
        m_patternData.insert(uuid, patData);
    }
}

void KisAbrBrushCollection::loadPresets(const QByteArray &descSection, const QMap<QString, KisAbrBrushSP> &tipsById)
{
    if (descSection.isEmpty()) return;

    bool ok = false;
    const QVariantMap desc = KisAbrDescriptor::readVersionedDescriptor(descSection, &ok);
    if (!ok) {
        warnKrita << "ABR" << filename() << ": the brush presets section is damaged, only brush tips are loaded";
        return;
    }

    const QString base = abrBaseName(filename());

    auto tipResolver = [&tipsById](const QString &sampleId) {
        KisAbrPresetTranslator::TipInfo info;
        KisAbrBrushSP brush = tipsById.value(sampleId);
        if (brush) {
            info.valid = true;
            info.filename = brush->filename();
            info.md5sum = brush->md5Sum();
            info.image = brush->brushTipImage();
            info.size = info.image.size();
        }
        return info;
    };

    auto patternResolver = [this, &base](const QString &patternId, const QString &patternName) {
        KisAbrPresetTranslator::PatternInfo info;
        const QString patternFilename = QString("%1_%2.pat").arg(base, patternId);
        KoResourceSP pattern = m_patterns->value(patternFilename);
        if (pattern) {
            info.valid = true;
            info.name = pattern->name().isEmpty() ? patternName : pattern->name();
            info.filename = patternFilename;
            info.md5sum = pattern->md5Sum(false);
            info.data = m_patternData.value(patternId);
        }
        return info;
    };

    const QVariantList presets = KisAbrDescriptor::list(desc, "Brsh");
    for (int i = 0; i < presets.size(); i++) {
        // the panel model is saved with the preset, so the Brush Settings
        // panel shows the brush exactly as it was in the file
        KisAbrPresetTranslator::Result result =
            KisBrushSettingsModel::toProperties(presets[i].toMap(), tipResolver, patternResolver);
        if (!result.valid) {
            warnKrita << "ABR" << filename() << ": preset" << i + 1 << "skipped:" << result.notes;
            continue;
        }

        const QString presetFilename = QString("%1_preset_%2.kpp").arg(base).arg(i + 1);
        const QDomDocument doc = KisAbrPresetTranslator::toPresetXml(result);

        KisPaintOpPresetSP preset(new KisPaintOpPreset(presetFilename));
        preset->fromXML(doc.documentElement(), KisGlobalResourcesInterface::instance());
        if (!preset->settings() || !preset->settings()->isValid()) {
            // happens when the paintop plugins are not loaded (e.g. in unit tests)
            warnKrita << "ABR" << filename() << ": could not create a preset for" << result.name;
            continue;
        }

        preset->setName(result.name);
        preset->setFilename(presetFilename);
        preset->setImage(result.thumbnail);
        preset->setMD5Sum(KoMD5Generator::generateHash(doc.toByteArray()));
        preset->setDirty(false);
        preset->setValid(true);

        m_presets->insert(presetFilename, preset);
        if (!result.notes.isEmpty()) {
            m_translationNotes.insert(presetFilename, result.notes);
        }
    }
}

bool KisAbrBrushCollection::save()
{
    return false;
}

bool KisAbrBrushCollection::saveToDevice(QIODevice */*dev*/) const
{
    return false;
}

bool KisAbrBrushCollection::isLoaded() const
{
    return m_isLoaded;
}

QImage KisAbrBrushCollection::image() const
{
    if (m_abrBrushes->size() > 0) {
        return m_abrBrushes->values().first()->image();
    }
    return QImage();
}

void KisAbrBrushCollection::toXML(QDomDocument& d, QDomElement& e) const
{
    Q_UNUSED(d);
    Q_UNUSED(e);
    // Do nothing...
}

QString KisAbrBrushCollection::defaultFileExtension() const
{
    return QString(".abr");
}
