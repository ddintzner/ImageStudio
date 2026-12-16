/*
 * ImageStudio: Photoshop-style adjustment filters.
 *
 * Brightness/Contrast, Exposure, Vibrance, Black & White, Photo Filter,
 * Channel Mixer, Color Lookup and Selective Color, written as colour
 * transformation filters so they work as menu commands, filter masks
 * and adjustment layers.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef IS_ADJUSTMENT_FILTERS_H
#define IS_ADJUSTMENT_FILTERS_H

#include <QObject>
#include <QStringList>
#include <QVariant>
#include <QVector>
#include <QColor>

#include <filter/kis_color_transformation_filter.h>

class KritaImageStudioAdjustments : public QObject
{
    Q_OBJECT
public:
    KritaImageStudioAdjustments(QObject *parent, const QVariantList &);
    ~KritaImageStudioAdjustments() override;
};

/**
 * One user-facing setting of an adjustment. The generic configuration
 * widget builds its controls from a list of these.
 */
struct IsParam {
    enum Type { Int, Double, Bool, Combo, Color, File, Header };

    Type type = Int;
    QString key;
    QString label;
    double min = 0;
    double max = 100;
    double def = 0;
    int decimals = 0;
    QStringList items;  // Combo items; File: name filter
    QColor defColor;    // Color default
    int page = -1;      // -1: always shown; otherwise index into IsAdjustmentFilter::pages()
    QString suffix;
    bool hidden = false; // stored in the config but edited by a custom widget

    static IsParam intParam(const QString &key, const QString &label, int min, int max, int def, const QString &suffix = QString(), int page = -1);
    static IsParam doubleParam(const QString &key, const QString &label, double min, double max, double def, int decimals, int page = -1);
    static IsParam boolParam(const QString &key, const QString &label, bool def, int page = -1);
    static IsParam comboParam(const QString &key, const QString &label, const QStringList &items, int def, int page = -1);
    static IsParam colorParam(const QString &key, const QString &label, const QColor &def, int page = -1);
    static IsParam fileParam(const QString &key, const QString &label, const QString &nameFilter, int page = -1);
    static IsParam header(const QString &label, int page = -1);
};

/**
 * Base for all ImageStudio adjustments. Pixels are handed to
 * processRgb() as normalised RGB floats (0..1 for integer images,
 * scene-linear values for float images).
 */
class IsAdjustmentFilter : public KisColorTransformationFilter
{
public:
    IsAdjustmentFilter(const KoID &id, const QString &menuEntry);

    /// The settings shown in the Properties panel and the filter dialog.
    virtual QVector<IsParam> params() const = 0;

    /// Optional pages (e.g. "Reds", "Yellows"...) chosen from a combo box
    /// at the top of the settings, like Photoshop's "Colors:" menu.
    virtual QStringList pages() const { return QStringList(); }
    virtual QString pagesLabel() const { return QString(); }

    KoColorTransformation *createTransformation(const KoColorSpace *cs, const KisFilterConfigurationSP config) const override;
    KisConfigWidget *createConfigurationWidget(QWidget *parent, const KisPaintDeviceSP dev, bool useForMasks) const override;
    KisFilterConfigurationSP defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const override;

    /**
     * Per-pixel operation, created once per transformation.
     */
    class PixelOp
    {
    public:
        virtual ~PixelOp() {}
        /// rgb in/out. linear is true when the values are scene-linear.
        virtual void process(float &r, float &g, float &b, bool linear) const = 0;
    };

    virtual PixelOp *createOp(const KisFilterConfigurationSP config) const = 0;
};

#define IS_DECLARE_FILTER(ClassName)                                                    \
    class ClassName : public IsAdjustmentFilter                                         \
    {                                                                                   \
    public:                                                                             \
        ClassName();                                                                    \
        static KoID id();                                                               \
        QVector<IsParam> params() const override;                                       \
        PixelOp *createOp(const KisFilterConfigurationSP config) const override;        \
        QStringList pages() const override;                                             \
        QString pagesLabel() const override;                                            \
    };

IS_DECLARE_FILTER(IsBrightnessContrastFilter)
IS_DECLARE_FILTER(IsExposureFilter)
IS_DECLARE_FILTER(IsVibranceFilter)
IS_DECLARE_FILTER(IsBlackWhiteFilter)
IS_DECLARE_FILTER(IsPhotoFilterFilter)
IS_DECLARE_FILTER(IsChannelMixerFilter)
IS_DECLARE_FILTER(IsColorLookupFilter)
IS_DECLARE_FILTER(IsSelectiveColorFilter)
class IsHueSaturationFilter : public IsAdjustmentFilter
{
public:
    IsHueSaturationFilter();
    static KoID id();
    QVector<IsParam> params() const override;
    PixelOp *createOp(const KisFilterConfigurationSP config) const override;
    QStringList pages() const override;
    QString pagesLabel() const override;
    /// PS layout with colour ranges, range slider and eyedroppers.
    KisConfigWidget *createConfigurationWidget(QWidget *parent, const KisPaintDeviceSP dev, bool useForMasks) const override;
};

/**
 * Photoshop-style Hue/Saturation helpers shared by the filter and its
 * settings widget. Range 0 is Master; ranges 1..6 are Reds, Yellows,
 * Greens, Cyans, Blues, Magentas. Each colour range has four hue points
 * in degrees: fall-off start, range start, range end, fall-off end.
 */
namespace IsHueSat {
    const int RangeCount = 7;
    QString rangeKey(int range);                 // "master", "reds", ...
    void defaultPoints(int range, int pts[4]);   // degrees, may wrap past 360
    /// Weight (0..1) of hue h (degrees) inside a range's points.
    float rangeWeight(float h, const int pts[4]);
}

#endif
