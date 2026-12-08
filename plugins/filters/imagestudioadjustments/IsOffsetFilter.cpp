/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "IsOffsetFilter.h"

#include <QButtonGroup>
#include <QGroupBox>
#include <QRadioButton>
#include <QVBoxLayout>

#include <vector>

#include <KoColorSpace.h>
#include <KoUpdater.h>
#include <KisGlobalResourcesInterface.h>
#include <filter/kis_filter_category_ids.h>
#include <filter/kis_filter_configuration.h>
#include <kis_config_widget.h>
#include <kis_default_bounds_base.h>
#include <kis_paint_device.h>
#include <widgets/IsPsValueField.h>

namespace {

QRect wrapRectFrom(const KisFilterConfigurationSP config)
{
    if (!config) return QRect();
    return QRect(config->getInt("wrap_x", 0), config->getInt("wrap_y", 0),
                 config->getInt("wrap_w", 0), config->getInt("wrap_h", 0));
}

inline int wrapMod(int v, int n)
{
    const int r = v % n;
    return r < 0 ? r + n : r;
}

class IsOffsetWidget : public KisConfigWidget
{
public:
    IsOffsetWidget(QWidget *parent, const QRect &canvas)
        : KisConfigWidget(parent)
        , m_canvas(canvas)
    {
        QVBoxLayout *l = new QVBoxLayout(this);
        l->setContentsMargins(0, 0, 0, 0);
        l->setSpacing(8);

        const int limit = 30000;
        m_h = new IsPsValueField(i18n("Horizontal:"), i18n("pixels right"), -limit, limit, 0, 1.0, this);
        m_v = new IsPsValueField(i18n("Vertical:"), i18n("pixels down"), -limit, limit, 0, 1.0, this);
        for (IsPsValueField *f : {m_h, m_v}) {
            f->setSliderVisible(false);   // PS has plain fields here
            f->setLabelWidth(70);
            l->addWidget(f);
            connect(f, &IsPsValueField::valueChanged, this, &KisConfigWidget::sigConfigurationItemChanged);
        }

        QGroupBox *box = new QGroupBox(i18n("Undefined Areas"), this);
        QVBoxLayout *bl = new QVBoxLayout(box);
        m_transparent = new QRadioButton(i18n("Set to Transparent"), box);
        m_repeat = new QRadioButton(i18n("Repeat Edge Pixels"), box);
        m_wrap = new QRadioButton(i18n("Wrap Around"), box);
        QButtonGroup *g = new QButtonGroup(this);
        for (QRadioButton *b : {m_transparent, m_repeat, m_wrap}) {
            bl->addWidget(b);
            g->addButton(b);
            connect(b, &QRadioButton::toggled, this, [this](bool on) {
                if (on) Q_EMIT sigConfigurationItemChanged();
            });
        }
        m_wrap->setChecked(true);
        l->addWidget(box);
        l->addStretch(1);
    }

    void setConfiguration(const KisPropertiesConfigurationSP config) override
    {
        m_h->setValue(config->getInt("horizontal", 0));
        m_v->setValue(config->getInt("vertical", 0));
        switch (config->getInt("undefined", IsOffsetFilter::WrapAround)) {
        case IsOffsetFilter::Transparent: m_transparent->setChecked(true); break;
        case IsOffsetFilter::RepeatEdge: m_repeat->setChecked(true); break;
        default: m_wrap->setChecked(true); break;
        }
    }

    KisPropertiesConfigurationSP configuration() const override
    {
        KisFilterConfigurationSP config = new KisFilterConfiguration(IsOffsetFilter::id().id(), 1,
                                                                     KisGlobalResourcesInterface::instance());
        config->setProperty("horizontal", qRound(m_h->value()));
        config->setProperty("vertical", qRound(m_v->value()));
        config->setProperty("undefined", m_transparent->isChecked() ? int(IsOffsetFilter::Transparent)
                                         : m_repeat->isChecked() ? int(IsOffsetFilter::RepeatEdge)
                                                                 : int(IsOffsetFilter::WrapAround));
        config->setProperty("wrap_x", m_canvas.x());
        config->setProperty("wrap_y", m_canvas.y());
        config->setProperty("wrap_w", m_canvas.width());
        config->setProperty("wrap_h", m_canvas.height());
        return config;
    }

private:
    QRect m_canvas;
    IsPsValueField *m_h;
    IsPsValueField *m_v;
    QRadioButton *m_transparent;
    QRadioButton *m_repeat;
    QRadioButton *m_wrap;
};

} // namespace

IsOffsetFilter::IsOffsetFilter()
    : KisFilter(id(), FiltersCategoryOtherId, i18n("&Offset..."))
{
    setColorSpaceIndependence(FULLY_INDEPENDENT);
    setSupportsPainting(false);
    setSupportsAdjustmentLayers(false);
    // every output pixel may come from anywhere on the canvas
    setSupportsThreading(false);
    setSupportsLevelOfDetail(false);
}

KisFilterConfigurationSP IsOffsetFilter::defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const
{
    KisFilterConfigurationSP config = factoryConfiguration(resourcesInterface);
    config->setProperty("horizontal", 0);
    config->setProperty("vertical", 0);
    config->setProperty("undefined", int(WrapAround));
    return config;
}

KisConfigWidget *IsOffsetFilter::createConfigurationWidget(QWidget *parent, const KisPaintDeviceSP dev, bool) const
{
    QRect canvas;
    if (dev && dev->defaultBounds()) canvas = dev->defaultBounds()->bounds();
    return new IsOffsetWidget(parent, canvas);
}

QRect IsOffsetFilter::neededRect(const QRect &rect, const KisFilterConfigurationSP config, int) const
{
    const QRect canvas = wrapRectFrom(config);
    const int dx = config ? config->getInt("horizontal", 0) : 0;
    const int dy = config ? config->getInt("vertical", 0) : 0;
    QRect r = rect | rect.translated(-dx, -dy);
    if (!canvas.isEmpty()) r |= canvas;
    return r;
}

QRect IsOffsetFilter::changedRect(const QRect &rect, const KisFilterConfigurationSP config, int) const
{
    const QRect canvas = wrapRectFrom(config);
    const int dx = config ? config->getInt("horizontal", 0) : 0;
    const int dy = config ? config->getInt("vertical", 0) : 0;
    QRect r = rect | rect.translated(dx, dy);
    if (!canvas.isEmpty()) r |= canvas;
    return r;
}

void IsOffsetFilter::processImpl(KisPaintDeviceSP device,
                                 const QRect &applyRect,
                                 const KisFilterConfigurationSP config,
                                 KoUpdater *progressUpdater) const
{
    if (!device || applyRect.isEmpty()) return;

    QRect canvas = wrapRectFrom(config);
    if (canvas.isEmpty() && device->defaultBounds()) canvas = device->defaultBounds()->bounds();
    if (canvas.isEmpty()) return;

    const int dx = config ? config->getInt("horizontal", 0) : 0;
    const int dy = config ? config->getInt("vertical", 0) : 0;
    const int mode = config ? config->getInt("undefined", WrapAround) : WrapAround;
    if (dx == 0 && dy == 0) return;

    const QRect rc = applyRect & canvas;
    if (rc.isEmpty()) return;

    // read from an untouched copy: the device is rewritten row by row
    KisPaintDeviceSP src = new KisPaintDevice(*device);

    const int ps = int(device->colorSpace()->pixelSize());
    const int cw = canvas.width();
    std::vector<quint8> srcRow(size_t(cw) * ps);
    std::vector<quint8> dstRow(size_t(rc.width()) * ps);
    std::vector<quint8> clear(static_cast<size_t>(ps), quint8(0));
    device->colorSpace()->setOpacity(clear.data(), quint8(0), 1);

    for (int y = rc.top(); y <= rc.bottom(); ++y) {
        int sy = y - dy;
        bool rowUndefined = false;
        if (sy < canvas.top() || sy > canvas.bottom()) {
            if (mode == WrapAround) sy = canvas.top() + wrapMod(sy - canvas.top(), canvas.height());
            else if (mode == RepeatEdge) sy = qBound(canvas.top(), sy, canvas.bottom());
            else rowUndefined = true;
        }

        if (!rowUndefined) {
            src->readBytes(srcRow.data(), canvas.left(), sy, cw, 1);
        }

        for (int x = rc.left(); x <= rc.right(); ++x) {
            quint8 *out = dstRow.data() + size_t(x - rc.left()) * ps;
            int sx = x - dx;
            bool undefined = rowUndefined;
            if (!undefined && (sx < canvas.left() || sx > canvas.right())) {
                if (mode == WrapAround) sx = canvas.left() + wrapMod(sx - canvas.left(), cw);
                else if (mode == RepeatEdge) sx = qBound(canvas.left(), sx, canvas.right());
                else undefined = true;
            }
            if (undefined) {
                memcpy(out, clear.data(), size_t(ps));
            } else {
                memcpy(out, srcRow.data() + size_t(sx - canvas.left()) * ps, size_t(ps));
            }
        }
        device->writeBytes(dstRow.data(), rc.left(), y, rc.width(), 1);

        if (progressUpdater && rc.height() > 0 && (y - rc.top()) % 64 == 0) {
            progressUpdater->setProgress(100 * (y - rc.top()) / rc.height());
        }
    }
}
