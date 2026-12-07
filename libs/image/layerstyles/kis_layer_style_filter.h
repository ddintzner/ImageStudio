/*
 *  SPDX-FileCopyrightText: 2015 Dmitry Kazakov <dimula73@gmail.com>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef __KIS_LAYER_STYLE_FILTER_H
#define __KIS_LAYER_STYLE_FILTER_H

#include "kis_types.h"
#include "kis_shared.h"
#include "kritaimage_export.h"
#include "kis_psd_layer_style.h"
#include <QScopedPointer>

class KisLayerStyleFilterEnvironment;
class KisMultipleProjection;
class KisLayerStyleKnockoutBlower;

class KRITAIMAGE_EXPORT KisLayerStyleFilter : public KisShared
{
public:
    KisLayerStyleFilter(const KoID &id);
    virtual ~KisLayerStyleFilter();

    /**
     * \return Unique identifier for this filter
     */
    QString id() const;

    virtual KisLayerStyleFilter* clone() const = 0;

    virtual void processDirectly(KisPaintDeviceSP src,
                                 KisMultipleProjection *dst,
                                 KisLayerStyleKnockoutBlower *blower,
                                 const QRect &applyRect,
                                 KisPSDLayerStyleSP style,
                                 KisLayerStyleFilterEnvironment *env) const = 0;

    /**
     * Some filters need pixels outside the current processing rect to compute the new
     * value (for instance, convolution filters)
     */
    virtual QRect neededRect(const QRect & rect, KisPSDLayerStyleSP style, KisLayerStyleFilterEnvironment *env) const = 0;

    /**
     * Similar to \ref neededRect: some filters will alter a lot of pixels that are
     * near to each other at the same time. So when you changed a single rectangle
     * in a device, the actual rectangle that will feel the influence of this change
     * might be bigger. Use this function to determine that rect.
     */
    virtual QRect changedRect(const QRect & rect, KisPSDLayerStyleSP style, KisLayerStyleFilterEnvironment *env) const = 0;

    /**
     * ImageStudio: true if moving the layer only moves the effect's result,
     * i.e. the effect depends on the layer's own pixels and nothing tied to
     * the canvas position (no noise, patterns, canvas-aligned gradients).
     * The rendered effect is then shifted when the layer is moved instead
     * of being rendered again. False is always safe.
     */
    virtual bool isTranslationInvariant(KisPSDLayerStyleSP style) const;

    /**
     * ImageStudio: the key of this effect in the layer style XML ("DrSh",
     * "FrFX", ...). When a style changes, effects whose XML is unchanged
     * keep their rendered result. Empty = never kept across style changes.
     */
    virtual QString styleKey() const;

    enum ReuseVerdict {
        ReuseUnknown, ///< no own comparison: the style XML decides
        ReuseNo,      ///< settings that shape the effect changed: render again
        ReuseYes      ///< the result for oldStyle fits newStyle after restyleResult()
    };

    /**
     * ImageStudio: compare this effect in \p oldStyle and \p newStyle
     * field by field. ReuseYes means the rendered result can be kept and
     * only needs restyleResult() (blend mode, opacity, color) and a shift
     * by \p shift (distance/angle). Used while dragging Layer Style
     * sliders, so that Opacity, Color, Blend Mode (and Distance/Angle when
     * the effect allows it) don't render the effect again.
     */
    virtual ReuseVerdict canReuseResult(KisPSDLayerStyleSP oldStyle,
                                        KisPSDLayerStyleSP newStyle,
                                        QPoint *shift) const;

    /**
     * ImageStudio: bring a result rendered for \p oldStyle in line with
     * \p newStyle after canReuseResult() said ReuseYes. False if that
     * is not possible after all (the result must be rendered again).
     */
    virtual bool restyleResult(KisMultipleProjection *dst,
                               KisPSDLayerStyleSP oldStyle,
                               KisPSDLayerStyleSP newStyle) const;

protected:
    KisLayerStyleFilter(const KisLayerStyleFilter &rhs);

private:
    struct Private;
    const QScopedPointer<Private> m_d;
};

#endif /* __KIS_LAYER_STYLE_FILTER_H */
