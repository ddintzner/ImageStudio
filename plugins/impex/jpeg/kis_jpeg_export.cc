/*
 *  SPDX-FileCopyrightText: 2005 Cyrille Berger <cberger@cberger.net>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "kis_jpeg_export.h"

#include <QCheckBox>
#include <QSlider>
#include <QComboBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QRadioButton>
#include <QSpinBox>
#include <QVBoxLayout>
#include <KoColor.h>
#include <QColor>
#include <QString>
#include <QApplication>
#include <QScopedPointer>

#include <kpluginfactory.h>

#include <KoColorSpace.h>
#include <KoColorProfile.h>
#include <KoColorSpaceConstants.h>
#include <KoColorSpaceRegistry.h>

#include <KisImportExportManager.h>
#include <kis_slider_spin_box.h>
#include <KisDocument.h>
#include <KoDocumentInfo.h>
#include <kis_image.h>
#include <kis_group_layer.h>
#include <kis_paint_layer.h>
#include <kis_paint_device.h>
#include <kis_properties_configuration.h>
#include <kis_config.h>
#include <kis_meta_data_store.h>
#include <kis_meta_data_entry.h>
#include <kis_meta_data_value.h>
#include <kis_meta_data_schema.h>
#include <kis_meta_data_schema_registry.h>
#include <kis_meta_data_filter_registry_model.h>
#include <kis_exif_info_visitor.h>
#include <generator/kis_generator_layer.h>
#include <KisExportCheckRegistry.h>
#include <KisSpinBoxI18nHelper.h>
#include "kis_jpeg_converter.h"

class KisExternalLayer;

K_PLUGIN_FACTORY_WITH_JSON(KisJPEGExportFactory, "krita_jpeg_export.json", registerPlugin<KisJPEGExport>();)

KisJPEGExport::KisJPEGExport(QObject *parent, const QVariantList &) : KisImportExportFilter(parent)
{
}

KisJPEGExport::~KisJPEGExport()
{
}

KisImportExportErrorCode KisJPEGExport::convert(KisDocument *document, QIODevice *io,  KisPropertiesConfigurationSP configuration)
{
    KisImageSP image = document->savingImage();
    Q_CHECK_PTR(image);

    // An extra option to pass to the config widget to set the state correctly, this isn't saved
    const KoColorSpace* cs = image->projection()->colorSpace();
    bool sRGB = cs->profile()->name().contains(QLatin1String("srgb"), Qt::CaseInsensitive);
    configuration->setProperty("is_sRGB", sRGB);

    KisJPEGOptions options;
    options.progressive = configuration->getBool("progressive", false);
    options.quality = configuration->getInt("quality", 80);
    options.forceSRGB = configuration->getBool("forceSRGB", false);
    options.saveProfile = configuration->getBool("saveProfile", true);
    options.optimize = configuration->getBool("optimize", true);
    options.smooth = configuration->getInt("smoothing", 0);
    options.baseLineJPEG = configuration->getBool("baseline", true);
    options.subsampling = configuration->getInt("subsampling", 0);
    options.exif = configuration->getBool("exif", true);
    options.iptc = configuration->getBool("iptc", true);
    options.xmp = configuration->getBool("xmp", true);
    KoColor c(KoColorSpaceRegistry::instance()->rgb8());
    c.fromQColor(Qt::white);
    options.transparencyFillColor = configuration->getColor("transparencyFillcolor", c).toQColor();
    KisMetaData::FilterRegistryModel m;
    m.setEnabledFilters(configuration->getString("filters").split(","));
    options.filters = m.enabledFilters();
    options.storeAuthor = configuration->getBool("storeAuthor", false);
    options.storeDocumentMetaData = configuration->getBool("storeMetaData", false);

    KisPaintDeviceSP pd = new KisPaintDevice(*image->projection());

    KisJPEGConverter kpc(document, batchMode());
    KisPaintLayerSP l = new KisPaintLayer(image, "projection", OPACITY_OPAQUE_U8, pd);

    KisExifInfoVisitor exivInfoVisitor;
    exivInfoVisitor.visit(image->rootLayer().data());

    QScopedPointer<KisMetaData::Store> metaDataStore;
    if (exivInfoVisitor.metaDataCount() == 1) {
        metaDataStore.reset(new KisMetaData::Store(*exivInfoVisitor.exifInfo()));
    }
    else {
        metaDataStore.reset(new KisMetaData::Store());
    }

    //add extra meta-data here
    const KisMetaData::Schema* dcSchema = KisMetaData::SchemaRegistry::instance()->schemaFromUri(KisMetaData::Schema::DublinCoreSchemaUri);
    Q_ASSERT(dcSchema);
    if (options.storeDocumentMetaData) {
        QString title = document->documentInfo()->aboutInfo("title");
        if (!title.isEmpty()) {
            if (metaDataStore->containsEntry("title")) {
                metaDataStore->removeEntry("title");
            }
            metaDataStore->addEntry(KisMetaData::Entry(dcSchema, "title", KisMetaData::Value(QVariant(title))));
        }
        QString description = document->documentInfo()->aboutInfo("subject");
        if (description.isEmpty()) {
            description = document->documentInfo()->aboutInfo("abstract");
        }
        if (!description.isEmpty()) {
            QString keywords = document->documentInfo()->aboutInfo("keyword");
            if (!keywords.isEmpty()) {
                description = description + " keywords: " + keywords;
            }
            if (metaDataStore->containsEntry("description")) {
                metaDataStore->removeEntry("description");
            }
            metaDataStore->addEntry(KisMetaData::Entry(dcSchema, "description", KisMetaData::Value(QVariant(description))));
        }
        QString license = document->documentInfo()->aboutInfo("license");
        if (!license.isEmpty()) {
            if (metaDataStore->containsEntry("rights")) {
                metaDataStore->removeEntry("rights");
            }
            metaDataStore->addEntry(KisMetaData::Entry(dcSchema, "rights", KisMetaData::Value(QVariant(license))));
        }
        QString date = document->documentInfo()->aboutInfo("date");
        if (!date.isEmpty() && !metaDataStore->containsEntry("rights")) {
            metaDataStore->addEntry(KisMetaData::Entry(dcSchema, "date", KisMetaData::Value(QVariant(date))));
        }
    }
    if (options.storeAuthor) {
        QString author = document->documentInfo()->authorInfo("creator");
        if (!author.isEmpty()) {
            if (!document->documentInfo()->authorContactInfo().isEmpty()) {
                QString contact = document->documentInfo()->authorContactInfo().at(0);
                if (!contact.isEmpty()) {
                    author = author+"("+contact+")";
                }
            }
            if (metaDataStore->containsEntry("creator")) {
                metaDataStore->removeEntry("creator");
            }
            metaDataStore->addEntry(KisMetaData::Entry(dcSchema, "creator", KisMetaData::Value(QVariant(author))));
        }
    }

    KisImportExportErrorCode res = kpc.buildFile(io, l, options, metaDataStore.data());
    return res;
}

KisPropertiesConfigurationSP KisJPEGExport::defaultConfiguration(const QByteArray &/*from*/, const QByteArray &/*to*/) const
{
    KisPropertiesConfigurationSP cfg = new KisPropertiesConfiguration();
    cfg->setProperty("progressive", false);
    cfg->setProperty("quality", 80);
    cfg->setProperty("forceSRGB", false);
    cfg->setProperty("saveProfile", true);
    cfg->setProperty("optimize", true);
    cfg->setProperty("smoothing", 0);
    cfg->setProperty("baseline", true);
    cfg->setProperty("subsampling", 0);
    cfg->setProperty("exif", true);
    cfg->setProperty("iptc", true);
    cfg->setProperty("xmp", true);
    cfg->setProperty("storeAuthor", false);
    cfg->setProperty("storeMetaData", false);

    KoColor fill_color(KoColorSpaceRegistry::instance()->rgb8());
    fill_color = KoColor();
    fill_color.fromQColor(Qt::white);
    QVariant v;
    v.setValue(fill_color);

    cfg->setProperty("transparencyFillcolor", v);
    cfg->setProperty("filters", "");

    return cfg;
}

KisConfigWidget *KisJPEGExport::createConfigurationWidget(QWidget *parent, const QByteArray &/*from*/, const QByteArray &/*to*/) const
{
    return new KisWdgOptionsJPEG(parent);
}

void KisJPEGExport::initializeCapabilities()
{
    addCapability(KisExportCheckRegistry::instance()->get("sRGBProfileCheck")->create(KisExportCheckBase::SUPPORTED));
    addCapability(KisExportCheckRegistry::instance()->get("ExifCheck")->create(KisExportCheckBase::SUPPORTED));

    QList<QPair<KoID, KoID> > supportedColorModels;
    supportedColorModels << QPair<KoID, KoID>()
            << QPair<KoID, KoID>(RGBAColorModelID, Integer8BitsColorDepthID)
            << QPair<KoID, KoID>(GrayAColorModelID, Integer8BitsColorDepthID)
            << QPair<KoID, KoID>(CMYKAColorModelID, Integer8BitsColorDepthID);
    addSupportedColorModels(supportedColorModels, "JPEG");
}


KisWdgOptionsJPEG::KisWdgOptionsJPEG(QWidget *parent)
    : KisConfigWidget(parent)
{
    setupUi(this);

    metaDataFilters->setModel(&m_filterRegistryModel);
    qualityLevel->setRange(0, 100, 0);
    KisSpinBoxI18nHelper::setText(qualityLevel, i18nc("{n} is the number value, % is the percent sign", "{n}%"));
    smoothLevel->setRange(0, 100, 0);
    KisSpinBoxI18nHelper::setText(smoothLevel, i18nc("{n} is the number value, % is the percent sign", "{n}%"));

    buildPsOptions();
}

namespace {
// PS quality 0-12 to libjpeg quality; PS 12 is 100, 10 about 90, 8 about 75
const int kPsToJpeg[13] = {10, 17, 25, 33, 41, 50, 58, 66, 75, 83, 90, 95, 100};

int psFromJpeg(int q)
{
    int best = 0;
    for (int i = 1; i < 13; ++i) {
        if (qAbs(kPsToJpeg[i] - q) < qAbs(kPsToJpeg[best] - q)) best = i;
    }
    return best;
}

int psQualityBand(int ps)   // Low 0-4, Medium 5-7, High 8-9, Maximum 10-12
{
    return ps <= 4 ? 0 : ps <= 7 ? 1 : ps <= 9 ? 2 : 3;
}
}

void KisWdgOptionsJPEG::buildPsOptions()
{
    // ImageStudio: PS's JPEG Options. Krita's tabs stay (hidden) as the
    // storage, so metadata and the other settings keep their defaults.
    setProperty("imagestudioPsDialog", true);
    setProperty("imagestudioDialogTitle", i18n("JPEG Options"));
    tabWidget->hide();

    QWidget *ps = new QWidget(this);
    QVBoxLayout *col = new QVBoxLayout(ps);
    col->setContentsMargins(0, 0, 0, 0);
    col->setSpacing(10);

    QHBoxLayout *matteRow = new QHBoxLayout();
    QLabel *matteLabel = new QLabel(i18n("Matte:"), ps);
    m_psMatte = new QComboBox(ps);
    m_psMatte->addItems({i18n("None"), i18n("White"), i18n("Black"), i18n("50% Gray")});
    matteLabel->setBuddy(m_psMatte);
    matteRow->addWidget(matteLabel);
    matteRow->addWidget(m_psMatte);
    matteRow->addStretch(1);
    col->addLayout(matteRow);

    QGroupBox *image = new QGroupBox(i18n("Image Options"), ps);
    QGridLayout *ig = new QGridLayout(image);
    QLabel *qLabel = new QLabel(i18n("Quality:"), image);
    m_psQuality = new QSpinBox(image);
    m_psQuality->setRange(0, 12);
    m_psQuality->setButtonSymbols(QAbstractSpinBox::NoButtons);
    m_psQuality->setAlignment(Qt::AlignRight);
    m_psQuality->setFixedWidth(40);
    qLabel->setBuddy(m_psQuality);
    m_psBand = new QComboBox(image);
    m_psBand->addItems({i18n("Low"), i18n("Medium"), i18n("High"), i18n("Maximum")});
    m_psSlider = new QSlider(Qt::Horizontal, image);
    m_psSlider->setRange(0, 12);
    m_psSlider->setPageStep(1);
    m_psSlider->setTickPosition(QSlider::TicksBelow);
    QLabel *small = new QLabel(i18n("small file"), image);
    QLabel *large = new QLabel(i18n("large file"), image);
    ig->addWidget(qLabel, 0, 0);
    ig->addWidget(m_psQuality, 0, 1);
    ig->addWidget(m_psBand, 0, 2);
    ig->addWidget(small, 1, 0);
    ig->addWidget(m_psSlider, 1, 1, 1, 2);
    ig->addWidget(large, 1, 3);
    col->addWidget(image);

    QGroupBox *format = new QGroupBox(i18n("Format Options"), ps);
    QVBoxLayout *fl = new QVBoxLayout(format);
    m_psBaseline = new QRadioButton(i18n("Baseline (\"Standard\")"), format);
    m_psOptimized = new QRadioButton(i18n("Baseline Optimized"), format);
    m_psProgressive = new QRadioButton(i18n("Progressive"), format);
    fl->addWidget(m_psBaseline);
    fl->addWidget(m_psOptimized);
    QHBoxLayout *progRow = new QHBoxLayout();
    progRow->addWidget(m_psProgressive);
    QLabel *scansLabel = new QLabel(i18n("Scans:"), format);
    QComboBox *scans = new QComboBox(format);
    scans->addItems({QStringLiteral("3"), QStringLiteral("4"), QStringLiteral("5")});
    scans->setEnabled(false);   // the encoder picks its own scan script
    scansLabel->setEnabled(false);
    progRow->addSpacing(12);
    progRow->addWidget(scansLabel);
    progRow->addWidget(scans);
    progRow->addStretch(1);
    fl->addLayout(progRow);
    col->addWidget(format);
    col->addStretch(1);

    if (QGridLayout *g = qobject_cast<QGridLayout *>(layout())) g->addWidget(ps, 0, 0);
    else layout()->addWidget(ps);

    auto setQuality = [this](int v) {
        m_psQuality->blockSignals(true);
        m_psSlider->blockSignals(true);
        m_psBand->blockSignals(true);
        m_psQuality->setValue(v);
        m_psSlider->setValue(v);
        m_psBand->setCurrentIndex(psQualityBand(v));
        m_psQuality->blockSignals(false);
        m_psSlider->blockSignals(false);
        m_psBand->blockSignals(false);
        qualityLevel->setValue(kPsToJpeg[qBound(0, v, 12)]);
    };
    connect(m_psQuality, qOverload<int>(&QSpinBox::valueChanged), this, setQuality);
    connect(m_psSlider, &QSlider::valueChanged, this, setQuality);
    connect(m_psBand, qOverload<int>(&QComboBox::currentIndexChanged), this, [setQuality](int band) {
        static const int pick[4] = {3, 5, 8, 10};   // PS's values for the four bands
        setQuality(pick[qBound(0, band, 3)]);
    });
    auto setFormat = [this]() {
        progressive->setChecked(m_psProgressive->isChecked());
        optimize->setChecked(m_psOptimized->isChecked() || m_psProgressive->isChecked());
    };
    connect(m_psBaseline, &QRadioButton::toggled, this, setFormat);
    connect(m_psOptimized, &QRadioButton::toggled, this, setFormat);
    connect(m_psProgressive, &QRadioButton::toggled, this, setFormat);
    connect(m_psMatte, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int i) {
        static const QColor colors[4] = {Qt::white, Qt::white, Qt::black, QColor(128, 128, 128)};
        KoColor c(KoColorSpaceRegistry::instance()->rgb8());
        c.fromQColor(colors[qBound(0, i, 3)]);
        bnTransparencyFillColor->setColor(c);
    });
}

void KisWdgOptionsJPEG::syncPsOptions()
{
    const int ps = psFromJpeg(int(qualityLevel->value()));
    m_psQuality->blockSignals(true);
    m_psSlider->blockSignals(true);
    m_psBand->blockSignals(true);
    m_psQuality->setValue(ps);
    m_psSlider->setValue(ps);
    m_psBand->setCurrentIndex(psQualityBand(ps));
    m_psQuality->blockSignals(false);
    m_psSlider->blockSignals(false);
    m_psBand->blockSignals(false);

    QRadioButton *fmt = progressive->isChecked() ? m_psProgressive
                      : optimize->isChecked() ? m_psOptimized : m_psBaseline;
    fmt->blockSignals(true);
    fmt->setChecked(true);
    fmt->blockSignals(false);

    const QColor fill = bnTransparencyFillColor->color().toQColor();
    m_psMatte->blockSignals(true);
    m_psMatte->setCurrentIndex(fill == QColor(Qt::black) ? 2 : fill == QColor(128, 128, 128) ? 3 : 0);
    m_psMatte->blockSignals(false);
}


void KisWdgOptionsJPEG::setConfiguration(const KisPropertiesConfigurationSP cfg)
{
    progressive->setChecked(cfg->getBool("progressive", false));
    qualityLevel->setValue(cfg->getInt("quality", 80));
    optimize->setChecked(cfg->getBool("optimize", true));
    smoothLevel->setValue(cfg->getInt("smoothing", 0));
    baseLineJPEG->setChecked(cfg->getBool("baseline", true));
    subsampling->setCurrentIndex(cfg->getInt("subsampling", 0));
    exif->setChecked(cfg->getBool("exif", true));
    iptc->setChecked(cfg->getBool("iptc", true));
    xmp->setChecked(cfg->getBool("xmp", true));
    chkForceSRGB->setVisible(cfg->getBool("is_sRGB"));
    chkForceSRGB->setChecked(cfg->getBool("forceSRGB", false));
    chkSaveProfile->setChecked(cfg->getBool("saveProfile", true));
    KoColor background(KoColorSpaceRegistry::instance()->rgb8());
    background.fromQColor(Qt::white);
    bnTransparencyFillColor->setDefaultColor(background);
    bnTransparencyFillColor->setColor(cfg->getColor("transparencyFillcolor", background));
    chkAuthor->setChecked(cfg->getBool("storeAuthor", false));
    chkMetaData->setChecked(cfg->getBool("storeMetaData", false));

    m_filterRegistryModel.setEnabledFilters(cfg->getString("filters").split(','));

    syncPsOptions();
}

KisPropertiesConfigurationSP KisWdgOptionsJPEG::configuration() const
{
    KisPropertiesConfigurationSP cfg = new KisPropertiesConfiguration();

    QVariant transparencyFillcolor;
    transparencyFillcolor.setValue(bnTransparencyFillColor->color());

    cfg->setProperty("progressive", progressive->isChecked());
    cfg->setProperty("quality", (int)qualityLevel->value());
    cfg->setProperty("forceSRGB", chkForceSRGB->isChecked());
    cfg->setProperty("saveProfile", chkSaveProfile->isChecked());
    cfg->setProperty("optimize", optimize->isChecked());
    cfg->setProperty("smoothing", (int)smoothLevel->value());
    cfg->setProperty("baseline", baseLineJPEG->isChecked());
    cfg->setProperty("subsampling", subsampling->currentIndex());
    cfg->setProperty("exif", exif->isChecked());
    cfg->setProperty("iptc", iptc->isChecked());
    cfg->setProperty("xmp", xmp->isChecked());
    cfg->setProperty("transparencyFillcolor", transparencyFillcolor);
    cfg->setProperty("storeAuthor", chkAuthor->isChecked());
    cfg->setProperty("storeMetaData", chkMetaData->isChecked());

    QString enabledFilters;
    Q_FOREACH (const KisMetaData::Filter* filter, m_filterRegistryModel.enabledFilters()) {
        enabledFilters = enabledFilters + filter->id() + ',';
    }
    cfg->setProperty("filters", enabledFilters);

    return cfg;
}
#include <kis_jpeg_export.moc>
