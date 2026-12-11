/*
 *  SPDX-FileCopyrightText: 2004, 2006-2007 Cyrille Berger <cberger@cberger.net>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef _KIS_FILTER_H_
#define _KIS_FILTER_H_

#include <list>

#include <QString>
#include <QImage>
#include <QList>

#include <klocalizedstring.h>

#include "KoID.h"
#include "KoColorSpace.h"

#include "kis_types.h"
#include "kis_base_processor.h"

#include "kritaimage_export.h"

/**
 * Basic interface of a Krita filter.
 */
class KRITAIMAGE_EXPORT KisFilter : public KisBaseProcessor
{
public:

    /**
     * Construct a Krita filter
     */
    KisFilter(const KoID& id, const KoID & category, const QString & entry);
    ~KisFilter() override;

    /**
     * Override this function with the implementation of your filter.
     *
     * This is a low level function that expects all the conditions
     * for the @param device be met. Use usual process() methods
     * instead.
     *
     * @param device the paint device to filter
     * @param applyRect the rectangle where the filter is applied
     * @param config the parameters of the filter
     * @param progressUpdater to pass on the progress the filter is making
     */
    virtual void processImpl(KisPaintDeviceSP device,
                             const QRect& applyRect,
                             const KisFilterConfigurationSP config,
                             KoUpdater* progressUpdater = 0 ) const = 0;

    /**
     * Filter \p src device and write the result into \p dst device.
     * If \p dst is an alpha color space device, it will get special
     * treatment.
     *
     * @param src the source paint device
     * @param dst the destination paint device
     * @param selection the selection
     * @param applyRect the rectangle where the filter is applied
     * @param config the parameters of the filter
     * @param progressUpdater to pass on the progress the filter is making
     */
    void process(const KisPaintDeviceSP src,
                 KisPaintDeviceSP dst,
                 KisSelectionSP selection,
                 const QRect& applyRect,
                 const KisFilterConfigurationSP config,
                 KoUpdater* progressUpdater = 0 ) const;


    /**
     * A convenience method for a two-device process() function
     */
    void process(KisPaintDeviceSP device,
                 const QRect& applyRect,
                 const KisFilterConfigurationSP config,
                 KoUpdater* progressUpdater = 0 ) const;

    /**
     * Some filters need pixels outside the current processing rect to compute the new
     * value (for instance, convolution filters)
     */
    virtual QRect neededRect(const QRect & rect, const KisFilterConfigurationSP config, int lod) const;

    /**
    * Similar to @ref neededRect : some filters will alter a lot of pixels that are
    * near to each other at the same time. So when you changed a single rectangle
    * in a device, the actual rectangle that will feel the influence of this change
    * might be bigger. Use this function to determine that rect.
     */
    virtual QRect changedRect(const QRect & rect, const KisFilterConfigurationSP config, int lod) const;

    /**
     * Returns true if the filter is capable of handling LoD scaled planes
     * when generating preview.
     */
    virtual bool supportsLevelOfDetail(const KisFilterConfigurationSP config, int lod) const;

    virtual bool needsTransparentPixels(const KisFilterConfigurationSP config, const KoColorSpace *cs) const;

    virtual bool configurationAllowedForMask(KisFilterConfigurationSP config) const;

    /**
     * ImageStudio: like processImpl(), but also told the active selection
     * (may be null). Filters that work on the whole selected area at once
     * (Average, Radial Blur's centre) override it; the default ignores the
     * selection. Only the filter stroke calls it, for non-threaded filters.
     */
    virtual void processWithSelection(KisPaintDeviceSP device,
                                      const QRect &applyRect,
                                      KisSelectionSP selection,
                                      const KisFilterConfigurationSP config,
                                      KoUpdater *progressUpdater = 0) const;

    /**
     * ImageStudio: true when the dialog preview may filter only the visible
     * part of the layer. Default: threaded filters (they already work on
     * arbitrary tiles). Non-threaded filters that only look at a fixed
     * neighbourhood can say yes too.
     */
    virtual bool supportsPartialPreview() const;

    /**
     * ImageStudio: filters that open their own full window instead of the
     * filter dialog (Liquify). The filter manager fills the context, calls
     * runWorkspace() (modal) and applies the configuration it returns;
     * a null result means Cancel.
     */
    struct WorkspaceContext {
        QString title;              //!< document name, e.g. "santa.psd"
        QImage layer;               //!< the active layer over the canvas, display colours
        QImage backdrop;            //!< all visible layers merged, same size
        QImage selection;           //!< Grayscale8 selection over the canvas, null if none
        QList<qreal> horizontalGuides;
        QList<qreal> verticalGuides;
        KisFilterConfigurationSP lastConfiguration;   //!< last applied config of this filter, may be null
    };
    virtual bool hasWorkspace() const { return false; }
    virtual KisFilterConfigurationSP runWorkspace(QWidget *parent, const WorkspaceContext &context) const;
    virtual void fixLoadedFilterConfigurationForMasks(KisFilterConfigurationSP config) const;

protected:

    QString configEntryGroup() const;
    void setSupportsLevelOfDetail(bool value);


private:
    bool m_supportsLevelOfDetail;
};


#endif
