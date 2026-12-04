/*
 *  SPDX-FileCopyrightText: 2014 Boudewijn Rempt <boud@valdyas.org>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_PSD_LAYER_STYLE_H
#define KIS_PSD_LAYER_STYLE_H

class QIODevice;
class QUuid;


#include <psd.h>

#include "kis_types.h"
#include "kritaimage_export.h"

class KisPSDLayerStyle;
typedef QSharedPointer<KisPSDLayerStyle> KisPSDLayerStyleSP;


/**
 * @brief The KisPSDLayerStyle class implements loading, saving and applying
 * the PSD layer effects.
 *
 * See https://www.tonton-pixel.com/Photoshop%20Additional%20File%20Formats/styles-file-format.html
 *
 */
class KRITAIMAGE_EXPORT KisPSDLayerStyle : public KoResource
{

public:
    KisPSDLayerStyle(const QString &filename = "", KisResourcesInterfaceSP resourcesInterface = KisResourcesInterfaceSP());
    virtual ~KisPSDLayerStyle();
    KisPSDLayerStyle(const KisPSDLayerStyle& rhs);
    KisPSDLayerStyle operator=(const KisPSDLayerStyle& rhs) = delete;

    KoResourceSP clone() const override;

    bool isSerializable() const override;
    bool loadFromDevice(QIODevice *dev, KisResourcesInterfaceSP resourcesInterface) override;
    bool saveToDevice(QIODevice *dev) const override;

    void clear();

    QString name() const override;
    void setName(const QString &value);

    QUuid uuid() const;
    void setUuid(const QUuid &value);

    QString psdUuid() const;
    void setPsdUuid(const QString &value);

    QPair<QString, QString> resourceType() const override
    {
        return QPair<QString, QString>(ResourceType::LayerStyles, "");
    }

    /**
     * \return true if all the styles are disabled
     */
    bool isEmpty() const;

    bool isEnabled() const;
    void setEnabled(bool value);

    const psd_layer_effects_context* context() const;
    const psd_layer_effects_drop_shadow* dropShadow() const;
    const psd_layer_effects_inner_shadow* innerShadow() const;
    const psd_layer_effects_outer_glow* outerGlow() const;
    const psd_layer_effects_inner_glow* innerGlow() const;
    const psd_layer_effects_satin* satin() const;
    const psd_layer_effects_color_overlay* colorOverlay() const;
    const psd_layer_effects_gradient_overlay* gradientOverlay() const;
    const psd_layer_effects_pattern_overlay* patternOverlay() const;
    const psd_layer_effects_stroke* stroke() const;
    const psd_layer_effects_bevel_emboss* bevelAndEmboss() const;

    psd_layer_effects_context* context();
    psd_layer_effects_drop_shadow* dropShadow();
    psd_layer_effects_inner_shadow* innerShadow();
    psd_layer_effects_outer_glow* outerGlow();
    psd_layer_effects_inner_glow* innerGlow();
    psd_layer_effects_satin* satin();
    psd_layer_effects_color_overlay* colorOverlay();
    psd_layer_effects_gradient_overlay* gradientOverlay();
    psd_layer_effects_pattern_overlay* patternOverlay();
    psd_layer_effects_stroke* stroke();
    psd_layer_effects_bevel_emboss* bevelAndEmboss();

    /**
     * ImageStudio: Stroke, Inner Shadow, Color Overlay, Gradient Overlay and
     * Drop Shadow can be added more than once, like in the classic desktop
     * editor. Instance 0 is the one the single accessors above return. In the
     * Layer Style dialog list, instance 0 is the top row of its kind, and it
     * is drawn above the other instances.
     */
#define KIS_PSD_MULTI_EFFECT_DECL(T, name, Name) \
    int name##Count() const; \
    const T* name(int index) const; \
    T* name(int index); \
    void insert##Name(int index, const T &value); \
    void remove##Name(int index); \
    void move##Name(int from, int to);

    KIS_PSD_MULTI_EFFECT_DECL(psd_layer_effects_drop_shadow, dropShadow, DropShadow)
    KIS_PSD_MULTI_EFFECT_DECL(psd_layer_effects_inner_shadow, innerShadow, InnerShadow)
    KIS_PSD_MULTI_EFFECT_DECL(psd_layer_effects_color_overlay, colorOverlay, ColorOverlay)
    KIS_PSD_MULTI_EFFECT_DECL(psd_layer_effects_gradient_overlay, gradientOverlay, GradientOverlay)
    KIS_PSD_MULTI_EFFECT_DECL(psd_layer_effects_stroke, stroke, Stroke)
#undef KIS_PSD_MULTI_EFFECT_DECL

    /// true if any effect type holds more than one instance
    bool hasMultipleInstances() const;


    /**
     * @return resource interface that is used by KisPSDLayerStyle object for
     * loading linked resources
     */
    KisResourcesInterfaceSP resourcesInterface() const;

    /**
     * Set resource interface that will be used by KisPSDLayerStyle object for
     * loading linked resources
     */
    void setResourcesInterface(KisResourcesInterfaceSP resourcesInterface);

    /**
     * \see KisRequiredResourcesOperators::hasLocalResourcesSnapshot
     */
    bool hasLocalResourcesSnapshot() const;

    /**
     * \see KisRequiredResourcesOperators::cloneWithResourcesSnapshot
     */
    KisPSDLayerStyleSP cloneWithResourcesSnapshot(KisResourcesInterfaceSP globalResourcesInterface, KoCanvasResourcesInterfaceSP canvasResourcesInterface) const;

    QList<KoResourceLoadResult> linkedResources(KisResourcesInterfaceSP globalResourcesInterface) const override;

    QList<KoResourceLoadResult> sideLoadedResources(KisResourcesInterfaceSP globalResourcesInterface) const override;
    void clearSideLoadedResources() override;



    QList<int> requiredCanvasResources() const override;

private:
    friend class KisDlgLayerStyle;
    friend class KisAslLayerStyleSerializer;
    void setSideLoadedResources(const QList<KoEmbeddedResource> &value);

private:
    struct Private;
    Private * const d;
};

#endif // KIS_PSD_LAYER_STYLE_H
