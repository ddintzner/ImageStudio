/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef IS_PS_FILTERS_H
#define IS_PS_FILTERS_H

#include <functional>
#include <vector>

#include <klocalizedstring.h>

#include "IsPlanes.h"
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

    using Planes = IsPlanes;

    void processImpl(KisPaintDeviceSP device,
                     const QRect &applyRect,
                     const KisFilterConfigurationSP config,
                     KoUpdater *progressUpdater) const override;

    void processWithSelection(KisPaintDeviceSP device,
                              const QRect &applyRect,
                              KisSelectionSP selection,
                              const KisFilterConfigurationSP config,
                              KoUpdater *progressUpdater) const override;

    QRect neededRect(const QRect &rect, const KisFilterConfigurationSP config, int lod) const override;
    QRect changedRect(const QRect &rect, const KisFilterConfigurationSP config, int lod) const override;

    //! What run() can look up besides its planes (valid only inside run()).
    struct RunContext {
        int lod = 0;                     //!< level of detail of the device (0 = full size)
        QRect canvas;                    //!< image bounds (empty if unknown)
        QRect selectionRect;             //!< exact bounds of the selection, empty if none
        QRect maskRect;                  //!< area covered by \c mask
        std::vector<quint8> mask;        //!< selection values over maskRect (only if wantsSelectionMask())
    };
    static const RunContext &context();

    //! Runs fn(begin, end) over [0, n) on all cores (plain loop when n is small).
    static void parallelFor(int n, const std::function<void(int, int)> &fn, int grain = 8);

protected:
    //! border() for a device at \p lod; radius-based filters scale it
    virtual int borderAt(const KisFilterConfigurationSP config, int lod) const { Q_UNUSED(lod); return border(config); }
    //! the area read into \p in; default applyRect grown by borderAt()
    virtual QRect inputRect(const QRect &applyRect, const QRect &canvas, const KisFilterConfigurationSP config, int lod) const;
    //! read the selection values over applyRect into context().mask
    virtual bool wantsSelectionMask() const { return false; }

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
