/*
 *   SPDX-FileCopyrightText: 2011 Siddharth Sharma <siddharth.kde@gmail.com>
 *   SPDX-FileCopyrightText: 2021 L. E. Segovia <amy@amyspark.me>
 *
 *   SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <psd_image_data.h>

#include <QtEndian>

#include <QFile>
#include <kis_debug.h>
#include <QVector>
#include <QBuffer>

#include <KoChannelInfo.h>
#include <KoColorSpace.h>
#include <kis_iterator_ng.h>
#include <kis_paint_device.h>
#include <kis_pixel_selection.h>
#include <cstring>

#include <asl/kis_asl_reader_utils.h>
#include <compression.h>
#include <psd_pixel_utils.h>
#include <psd_utils.h>

PSDImageData::PSDImageData(PSDHeader *header)
{
    m_header = header;
}

PSDImageData::~PSDImageData() {

}

bool PSDImageData::read(QIODevice &io, KisPaintDeviceSP dev)
{
    psdread(io, m_compression);
    quint64 start = io.pos();
    m_channelSize = m_header->channelDepth/8;
    m_channelDataLength = quint64(m_header->height) * m_header->width * m_channelSize;

    dbgFile << "Reading Image Data Block: compression" << m_compression << "channelsize" << m_channelSize << "number of channels" << m_header->nChannels;

    switch (m_compression) {

    case 0: // Uncompressed

        for (int channel = 0; channel < m_header->nChannels; channel++) {
            m_channelOffsets << 0;
            ChannelInfo channelInfo;
            channelInfo.channelId = channel;
            channelInfo.compressionType = psd_compression_type::Uncompressed;
            channelInfo.channelDataStart = start;
            channelInfo.channelDataLength = quint64(m_header->width) * m_header->height * m_channelSize;
            start += channelInfo.channelDataLength;
            m_channelInfoRecords.append(channelInfo);

        }

        break;

    case 1: // RLE
    {
        quint32 rlelength = 0;

        // The start of the actual channel data is _after_ the RLE rowlengths block
        if (m_header->version == 1) {
            start += quint64(m_header->nChannels) * m_header->height * 2;
        }
        else if (m_header->version == 2) {
            start += quint64(m_header->nChannels) * m_header->height * 4;
        }

        for (int channel = 0; channel < m_header->nChannels; channel++) {
            m_channelOffsets << 0;
            quint64 sumrlelength = 0;
            ChannelInfo channelInfo;
            channelInfo.channelId = channel;
            channelInfo.channelDataStart = start;
            channelInfo.compressionType = psd_compression_type::RLE;
            for (quint32 row = 0; row < m_header->height; row++ ) {
                if (m_header->version == 1) {
                    quint16 rlelength16 = 0; // use temporary variable to not cast pointers and not rely on endianness
                    psdread(io, rlelength16);
                    rlelength = rlelength16;
                }
                else if (m_header->version == 2) {
                    psdread(io, rlelength);
                }
                channelInfo.rleRowLengths.append(rlelength);
                sumrlelength += rlelength;
            }
            channelInfo.channelDataLength = sumrlelength;
            start += channelInfo.channelDataLength;
            m_channelInfoRecords.append(channelInfo);
        }

        break;
    }
    case 2: // ZIP without prediction
    case 3: // ZIP with prediction
    default:
        break;
    }

    if (!m_channelInfoRecords.isEmpty()) {
        QVector<ChannelInfo*> infoRecords;

        QVector<ChannelInfo>::iterator it = m_channelInfoRecords.begin();
        QVector<ChannelInfo>::iterator end = m_channelInfoRecords.end();

        for (; it != end; ++it) {
            infoRecords << &(*it);
        }

        const QRect imageRect(0, 0, m_header->width, m_header->height);

        try {
            PsdPixelUtils::readChannels(io, dev,
                                        m_header->colormode,
                                        m_channelSize,
                                        imageRect,
                                        infoRecords);
        } catch (KisAslReaderUtils::ASLParseException &) {
            dev->clear();
            return true;
        }
    }

    return true;
}

bool PSDImageData::write(QIODevice &io, KisPaintDeviceSP dev, bool hasAlpha, psd_compression_type compressionType,
                         const QVector<KisPixelSelectionSP> &alphaChannels)
{
    psdwrite(io, static_cast<quint16>(compressionType));

    // now write all the channels in display order
    // fill in the channel chooser, in the display order, but store the pixel index as well.
    QRect rc(0, 0, m_header->width, m_header->height);

    const int channelSize = m_header->channelDepth / 8;
    const psd_color_mode colorMode = m_header->colormode;

    QVector<PsdPixelUtils::ChannelWritingInfo> writingInfoList;

    bool writeAlpha = hasAlpha &&
        dev->colorSpace()->channelCount() != dev->colorSpace()->colorChannelCount();

    const int numChannels =
        writeAlpha ?
        dev->colorSpace()->channelCount() :
        dev->colorSpace()->colorChannelCount();

    for (int i = 0; i < numChannels; i++) {
        const int rleOffset = io.pos();

        int channelId = writeAlpha && i == numChannels - 1 ? -1 : i;

        writingInfoList <<
            PsdPixelUtils::ChannelWritingInfo(channelId, -1, rleOffset);

        io.seek(io.pos() + rc.height() * sizeof(quint16));
    }

    // RLE row-length tables of the alpha channels follow those of the color channels
    QVector<qint64> alphaRleOffsets;
    for (int i = 0; i < alphaChannels.size(); i++) {
        alphaRleOffsets << io.pos();
        io.seek(io.pos() + rc.height() * sizeof(quint16));
    }

    PsdPixelUtils::writePixelDataCommon(io, dev, rc, colorMode, channelSize, false, false, writingInfoList, compressionType);

    // alpha channel planes, big endian at the image's channel depth
    const int numPixels = rc.width() * rc.height();
    QByteArray bytes8(numPixels, 0);
    QByteArray plane(numPixels * channelSize, 0);
    for (int i = 0; i < alphaChannels.size(); i++) {
        alphaChannels[i]->readBytes(reinterpret_cast<quint8 *>(bytes8.data()), rc);
        const quint8 *src = reinterpret_cast<const quint8 *>(bytes8.constData());
        quint8 *dst = reinterpret_cast<quint8 *>(plane.data());
        for (int p = 0; p < numPixels; p++) {
            const quint8 v = src[p];
            if (channelSize == 1) {
                dst[p] = v;
            } else if (channelSize == 2) {
                qToBigEndian<quint16>(quint16(v) * 257, dst + 2 * p);
            } else {
                const float f = v / 255.0f;
                quint32 u;
                memcpy(&u, &f, sizeof(u));
                qToBigEndian<quint32>(u, dst + 4 * p);
            }
        }
        try {
            PsdPixelUtils::writeChannelDataRLE(io, dst, channelSize, rc, -1, alphaRleOffsets[i], false);
        } catch (...) {
            error = "Failed to write an alpha channel";
            return false;
        }
    }
    return true;
}

QVector<QByteArray> PSDImageData::readExtraChannels(QIODevice &io, const PSDHeader &header, int first)
{
    QVector<QByteArray> planes;
    const int count = int(header.nChannels) - first;
    if (count <= 0 || first < 0) return planes;

    quint16 compression = 0;
    if (!psdread(io, compression)) return planes;

    const int width = header.width;
    const int height = header.height;
    const int channelSize = header.channelDepth / 8;
    if (channelSize != 1 && channelSize != 2 && channelSize != 4) return planes;
    const int rowBytes = width * channelSize;

    // per channel: the row lengths (RLE) and where its data starts
    QVector<QVector<quint32>> rowLengths(header.nChannels);
    QVector<qint64> starts(header.nChannels);
    if (compression == 1) {
        for (int c = 0; c < header.nChannels; c++) {
            rowLengths[c].resize(height);
            for (int r = 0; r < height; r++) {
                if (header.version == 2) {
                    quint32 len = 0;
                    if (!psdread(io, len)) return planes;
                    rowLengths[c][r] = len;
                } else {
                    quint16 len = 0;
                    if (!psdread(io, len)) return planes;
                    rowLengths[c][r] = len;
                }
            }
        }
        qint64 pos = io.pos();
        for (int c = 0; c < header.nChannels; c++) {
            starts[c] = pos;
            for (quint32 len : rowLengths[c]) pos += len;
        }
    } else if (compression == 0) {
        const qint64 base = io.pos();
        for (int c = 0; c < header.nChannels; c++) {
            starts[c] = base + qint64(c) * rowBytes * height;
        }
    } else {
        return planes;
    }

    for (int c = first; c < header.nChannels; c++) {
        QByteArray plane(width * height, 0);
        quint8 *dst = reinterpret_cast<quint8 *>(plane.data());
        if (!io.seek(starts[c])) return QVector<QByteArray>();
        for (int r = 0; r < height; r++) {
            QByteArray row;
            if (compression == 1) {
                row = Compression::uncompress(rowBytes, io.read(rowLengths[c][r]), psd_compression_type::RLE);
            } else {
                row = io.read(rowBytes);
            }
            if (row.size() < rowBytes) return QVector<QByteArray>();
            const quint8 *src = reinterpret_cast<const quint8 *>(row.constData());
            quint8 *out = dst + qint64(r) * width;
            for (int x = 0; x < width; x++) {
                if (channelSize == 1) {
                    out[x] = src[x];
                } else if (channelSize == 2) {
                    out[x] = quint8((qFromBigEndian<quint16>(src + 2 * x) + 128) / 257);
                } else {
                    const quint32 u = qFromBigEndian<quint32>(src + 4 * x);
                    float f;
                    memcpy(&f, &u, sizeof(f));
                    out[x] = quint8(qBound(0, qRound(f * 255.0f), 255));
                }
            }
        }
        planes << plane;
    }
    return planes;
}
