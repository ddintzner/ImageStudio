/*
 *  SPDX-FileCopyrightText: 2004, 2006-2007 Cyrille Berger <cberger@cberger.net>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef _KIS_FILTER_H_
#define _KIS_FILTER_H_

#include <list>

#include <QColor>
#include <QList>
#include <QRect>
#include <QString>

class QWidget;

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
    virtual void fixLoadedFilterConfigurationForMasks(KisFilterConfigurationSP config) const;

    /**
     * ImageStudio: what a filter with its own workspace window (Perspective
     * Plane, Adaptive Wide Angle, Liquify) is given when it opens.
     */
    struct WorkspaceContext {
        QWidget *parent = nullptr;
        KisPaintDeviceSP device;            //!< the active layer's pixels
        QRect imageBounds;
        QString documentName;               //!< for the window title
        QColor foreground;
        QString documentData;               //!< in/out: data the filter keeps with the document (.kra)
        bool documentDataChanged = false;
        KisFilterConfigurationSP lastConfiguration;
        // Liquify's Show Backdrop / Mask Options / Show Guides
        KisPaintDeviceSP projection;        //!< all visible layers merged
        KisSelectionSP selection;           //!< active selection, null if none
        QList<qreal> horizontalGuides;      //!< image pixels
        QList<qreal> verticalGuides;
    };

    /**
     * ImageStudio: true if the filter opens its own workspace window instead
     * of the filter dialog (no canvas preview, like PS's Vanishing Point).
     */
    virtual bool hasWorkspace() const;

    /**
     * Shows the workspace (modal). Returns the configuration to apply, or a
     * null one if the user cancelled.
     */
    virtual KisFilterConfigurationSP execWorkspace(WorkspaceContext &context) const;

protected:

    QString configEntryGroup() const;
    void setSupportsLevelOfDetail(bool value);


private:
    bool m_supportsLevelOfDetail;
};


#endif
