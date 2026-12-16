/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "IsAddNoiseFilter.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QGroupBox>
#include <QRadioButton>
#include <QVBoxLayout>
#include <QtMath>

#include <random>
#include <vector>

#include <KoColorConversionTransformation.h>
#include <KoColorModelStandardIds.h>
#include <KoColorSpace.h>
#include <KoColorSpaceRegistry.h>
#include <KoUpdater.h>
#include <KisGlobalResourcesInterface.h>
#include <KisRandomGenerator2D.h>
#include <KisSequentialIteratorProgress.h>
#include <filter/kis_filter_category_ids.h>
#include <filter/kis_filter_configuration.h>
#include <kis_config_widget.h>
#include <kis_paint_device.h>
#include <widgets/IsPsValueField.h>

namespace {

class IsAddNoiseWidget : public KisConfigWidget
{
public:
    explicit IsAddNoiseWidget(QWidget *parent)
        : KisConfigWidget(parent)
    {
        QVBoxLayout *l = new QVBoxLayout(this);
        l->setContentsMargins(0, 0, 0, 0);
        l->setSpacing(10);

        m_amount = new IsPsValueField(i18n("Amount:"), i18n("%"), 0.1, 400.0, 2, 2.0, this);
        m_amount->setValue(12.5);
        l->addWidget(m_amount);

        QGroupBox *dist = new QGroupBox(i18n("Distribution"), this);
        QVBoxLayout *dl = new QVBoxLayout(dist);
        m_uniform = new QRadioButton(i18n("Uniform"), dist);
        m_gaussian = new QRadioButton(i18n("Gaussian"), dist);
        m_uniform->setChecked(true);
        dl->addWidget(m_uniform);
        dl->addWidget(m_gaussian);
        QButtonGroup *g = new QButtonGroup(this);
        g->addButton(m_uniform);
        g->addButton(m_gaussian);
        l->addWidget(dist);

        m_mono = new QCheckBox(i18n("Monochromatic"), this);
        l->addWidget(m_mono);
        l->addStretch(1);

        connect(m_amount, &IsPsValueField::valueChanged, this, &KisConfigWidget::sigConfigurationItemChanged);
        connect(m_gaussian, &QRadioButton::toggled, this, &KisConfigWidget::sigConfigurationItemChanged);
        connect(m_mono, &QCheckBox::toggled, this, &KisConfigWidget::sigConfigurationItemChanged);
    }

    void setConfiguration(const KisPropertiesConfigurationSP config) override
    {
        m_amount->setValue(config->getDouble("amount", 12.5));
        const bool gauss = config->getInt("distribution", 0) == 1;
        m_gaussian->setChecked(gauss);
        m_uniform->setChecked(!gauss);
        m_mono->setChecked(config->getBool("monochromatic", false));
        m_seed = config->getInt("seed", m_seed);
    }

    KisPropertiesConfigurationSP configuration() const override
    {
        KisFilterConfigurationSP config = new KisFilterConfiguration(IsAddNoiseFilter::id().id(), 1,
                                                                     KisGlobalResourcesInterface::instance());
        config->setProperty("amount", m_amount->value());
        config->setProperty("distribution", m_gaussian->isChecked() ? 1 : 0);
        config->setProperty("monochromatic", m_mono->isChecked());
        // the same seed while the dialog is open, so the preview doesn't flicker
        config->setProperty("seed", m_seed);
        return config;
    }

private:
    IsPsValueField *m_amount;
    QRadioButton *m_uniform;
    QRadioButton *m_gaussian;
    QCheckBox *m_mono;
    int m_seed = int(std::random_device{}() & 0x7fffffff);
};

inline quint16 clamp16(double v)
{
    return quint16(qBound(0.0, v, 65535.0));
}

} // namespace

IsAddNoiseFilter::IsAddNoiseFilter()
    : KisFilter(id(), FiltersCategoryOtherId, i18n("Add &Noise..."))
{
    setColorSpaceIndependence(FULLY_INDEPENDENT);
    setSupportsPainting(true);
    setSupportsThreading(true);
    setSupportsAdjustmentLayers(true);
    setSupportsLevelOfDetail(false);
}

KisFilterConfigurationSP IsAddNoiseFilter::defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const
{
    KisFilterConfigurationSP config = factoryConfiguration(resourcesInterface);
    config->setProperty("amount", 12.5);
    config->setProperty("distribution", 0);
    config->setProperty("monochromatic", false);
    config->setProperty("seed", int(std::random_device{}() & 0x7fffffff));
    return config;
}

KisConfigWidget *IsAddNoiseFilter::createConfigurationWidget(QWidget *parent, const KisPaintDeviceSP, bool) const
{
    return new IsAddNoiseWidget(parent);
}

void IsAddNoiseFilter::processImpl(KisPaintDeviceSP device,
                                   const QRect &rect,
                                   const KisFilterConfigurationSP config,
                                   KoUpdater *progressUpdater) const
{
    if (!device || rect.isEmpty()) return;

    const double amount = config ? config->getDouble("amount", 12.5) : 12.5;
    const bool gaussian = config ? config->getInt("distribution", 0) == 1 : false;
    const KoColorSpace *cs = device->colorSpace();
    const bool gray = cs->colorModelId() == GrayAColorModelID || cs->colorModelId() == GrayColorModelID;
    const bool mono = gray || (config ? config->getBool("monochromatic", false) : false);
    const quint64 seed = quint64(config ? config->getInt("seed", 1) : 1);

    // Work in 16-bit RGBA with the layer's own profile when it is RGB, so the
    // round trip is only a bit-depth change.
    const KoColorSpace *work = (cs->colorModelId() == RGBAColorModelID)
        ? KoColorSpaceRegistry::instance()->colorSpace(RGBAColorModelID.id(), Integer16BitsColorDepthID.id(), cs->profile())
        : KoColorSpaceRegistry::instance()->rgb16();
    if (!work) work = KoColorSpaceRegistry::instance()->rgb16();

    const auto intent = KoColorConversionTransformation::internalRenderingIntent();
    const auto flags = KoColorConversionTransformation::internalConversionFlags();
    QScopedPointer<KoColorConversionTransformation> toWork(cs->createColorConverter(work, intent, flags));
    QScopedPointer<KoColorConversionTransformation> fromWork(work->createColorConverter(cs, intent, flags));

    // Uniform: offsets up to +/- amount% of full range.
    // Gaussian: a bell curve whose spread is about half of that, which is
    // close to how PS's Gaussian looks at the same Amount.
    const double range = amount / 100.0 * 65535.0;
    const double sigma = range * 0.5;

    KisRandomGenerator2D gen[6] = {seed, seed + 101, seed + 202, seed + 303, seed + 404, seed + 505};

    const int pixelSize = int(cs->pixelSize());
    std::vector<quint16> buf;

    KisSequentialIteratorProgress it(device, rect, progressUpdater);
    int n = it.nConseqPixels();
    while (it.nextPixels(n)) {
        n = it.nConseqPixels();
        quint8 *dst = it.rawData();
        const int x0 = it.x();
        const int y = it.y();

        buf.resize(size_t(n) * 4);
        toWork->transform(dst, reinterpret_cast<quint8 *>(buf.data()), n);

        for (int i = 0; i < n; ++i) {
            const qint64 x = x0 + i;
            quint16 *px = buf.data() + 4 * i;
            if (px[3] == 0) continue;   // fully transparent: nothing to show

            double off[3];
            const int channels = mono ? 1 : 3;
            for (int c = 0; c < channels; ++c) {
                if (gaussian) {
                    const double u1 = qMax(1e-12, gen[c].doubleRandomAt(x, y));
                    const double u2 = gen[c + 3].doubleRandomAt(x, y);
                    off[c] = qSqrt(-2.0 * qLn(u1)) * qCos(2.0 * M_PI * u2) * sigma;
                } else {
                    off[c] = (gen[c].doubleRandomAt(x, y) * 2.0 - 1.0) * range;
                }
            }
            if (mono) off[1] = off[2] = off[0];
            // channel order in RGBA16 is B, G, R, A for integer RGB
            px[0] = clamp16(px[0] + off[2]);
            px[1] = clamp16(px[1] + off[1]);
            px[2] = clamp16(px[2] + off[0]);
        }

        fromWork->transform(reinterpret_cast<const quint8 *>(buf.data()), dst, n);
        Q_UNUSED(pixelSize);
    }
}
