/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef IS_PS_FILTERS_H
#define IS_PS_FILTERS_H

#include <vector>

#include <klocalizedstring.h>
#include <filter/kis_filter.h>

/**
 * Photoshop neighbourhood filters that Krita has no match for:
 * Maximum / Minimum (Other), Median and Dust & Scratches (Noise),
 * Emboss and Find Edges (Stylize).
 *
 * They share one frame: the area plus a border is read into 16-bit RGBA
 * planes (canvas edges repeat), the filter fills the output planes, and the
 * result is written back in the layer's colour space.
 */
class IsPlaneFilter : public KisFilter
{
public:
    IsPlaneFilter(const KoID &id, const KoID &category, const QString &entry);

    struct Planes {
        int w = 0;
        int h = 0;
        int ox = 0;   // image position of the top-left pixel
        int oy = 0;
        std::vector<quint16> c[4];   // B, G, R, A (16-bit integer RGBA order)
        void resize(int width, int height);
        inline quint16 &at(int ch, int x, int y) { return c[ch][size_t(y) * w + x]; }
        inline quint16 at(int ch, int x, int y) const { return c[ch][size_t(y) * w + x]; }
    };

    void processImpl(KisPaintDeviceSP device,
                     const QRect &applyRect,
                     const KisFilterConfigurationSP config,
                     KoUpdater *progressUpdater) const override;

    QRect neededRect(const QRect &rect, const KisFilterConfigurationSP config, int lod) const override;
    QRect changedRect(const QRect &rect, const KisFilterConfigurationSP config, int lod) const override;

protected:
    //! pixels needed around the area
    virtual int border(const KisFilterConfigurationSP config) const = 0;
    //! \p in is the area plus border() on every side; \p out is the area
    virtual void run(const Planes &in, Planes &out, int border,
                     const KisFilterConfigurationSP config) const = 0;
};

class IsMaxMinFilter : public IsPlaneFilter
{
public:
    explicit IsMaxMinFilter(bool maximum);
    static KoID maximumId() { return KoID("is_maximum", i18n("Maximum")); }
    static KoID minimumId() { return KoID("is_minimum", i18n("Minimum")); }

    KisFilterConfigurationSP defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const override;
    KisConfigWidget *createConfigurationWidget(QWidget *parent, const KisPaintDeviceSP dev, bool useForMasks) const override;

protected:
    int border(const KisFilterConfigurationSP config) const override;
    void run(const Planes &in, Planes &out, int border, const KisFilterConfigurationSP config) const override;

private:
    bool m_maximum;
};

class IsMedianFilter : public IsPlaneFilter
{
public:
    //! \p dustAndScratches adds the Threshold field
    explicit IsMedianFilter(bool dustAndScratches);
    static KoID medianId() { return KoID("is_median", i18n("Median")); }
    static KoID dustId() { return KoID("is_dust_scratches", i18n("Dust & Scratches")); }

    KisFilterConfigurationSP defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const override;
    KisConfigWidget *createConfigurationWidget(QWidget *parent, const KisPaintDeviceSP dev, bool useForMasks) const override;

protected:
    int border(const KisFilterConfigurationSP config) const override;
    void run(const Planes &in, Planes &out, int border, const KisFilterConfigurationSP config) const override;

private:
    bool m_dust;
};

class IsEmbossFilter : public IsPlaneFilter
{
public:
    IsEmbossFilter();
    static KoID id() { return KoID("is_emboss", i18n("Emboss")); }

    KisFilterConfigurationSP defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const override;
    KisConfigWidget *createConfigurationWidget(QWidget *parent, const KisPaintDeviceSP dev, bool useForMasks) const override;

protected:
    int border(const KisFilterConfigurationSP config) const override;
    void run(const Planes &in, Planes &out, int border, const KisFilterConfigurationSP config) const override;
};

class IsFindEdgesFilter : public IsPlaneFilter
{
public:
    IsFindEdgesFilter();
    static KoID id() { return KoID("is_find_edges", i18n("Find Edges")); }

protected:
    int border(const KisFilterConfigurationSP) const override { return 1; }
    void run(const Planes &in, Planes &out, int border, const KisFilterConfigurationSP config) const override;
};

/// PS one-step filters with no dialog: Blur More, Sharpen More, Sharpen Edges.
class IsQuickFilter : public IsPlaneFilter
{
public:
    enum Kind { BlurMore, SharpenMore, SharpenEdges };
    explicit IsQuickFilter(Kind kind);
    static KoID idFor(Kind kind);

protected:
    int border(const KisFilterConfigurationSP) const override { return m_kind == BlurMore ? 2 : 1; }
    void run(const Planes &in, Planes &out, int border, const KisFilterConfigurationSP config) const override;

private:
    Kind m_kind;
};

/// PS Color Halftone: one dot screen per channel, Max. Radius and four screen angles.
class IsColorHalftoneFilter : public IsPlaneFilter
{
public:
    IsColorHalftoneFilter();
    static KoID id() { return KoID("is_color_halftone", i18n("Color Halftone")); }

    KisFilterConfigurationSP defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const override;
    KisConfigWidget *createConfigurationWidget(QWidget *parent, const KisPaintDeviceSP dev, bool useForMasks) const override;

protected:
    int border(const KisFilterConfigurationSP config) const override;
    void run(const Planes &in, Planes &out, int border, const KisFilterConfigurationSP config) const override;
};

#endif
