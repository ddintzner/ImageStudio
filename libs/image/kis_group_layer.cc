/*
 *  SPDX-FileCopyrightText: 2005 C. Boemann <cbo@boemann.dk>
 *  SPDX-FileCopyrightText: 2007 Boudewijn Rempt <boud@valdyas.org>
 *  SPDX-FileCopyrightText: 2009 Dmitry Kazakov <dimula73@gmail.com>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "kis_group_layer.h"

#include <KoIcon.h>
#include <kis_icon.h>
#include <KoCompositeOpRegistry.h>
#include <KoColorSpace.h>
#include <KoColor.h>


#include "kis_node_visitor.h"
#include "kis_processing_visitor.h"
#include "kis_debug.h"
#include "kis_image.h"
#include "kis_paint_device.h"
#include "kis_painter.h"
#include "kis_lod_transform_base.h"
#include "kis_default_bounds_base.h"
#include <QImage>
#include <QPainter>
#include "kis_default_bounds.h"
#include "kis_clone_layer.h"
#include "kis_selection_mask.h"
#include "kis_psd_layer_style.h"
#include "kis_layer_properties_icons.h"
#include <kis_projection_leaf.h>
#include <kis_abstract_projection_plane.h>


struct Q_DECL_HIDDEN KisGroupLayer::Private
{
public:
    Private()
        : paintDevice(0)
        , x(0)
        , y(0)
        , passThroughMode(false)
    {
    }

    KisPaintDeviceSP paintDevice;
    qint32 x;
    qint32 y;
    bool passThroughMode;
    KisArtboardInfo artboard;
    KisFrameInfo frame;

    std::tuple<KisPaintDeviceSP, bool> originalImpl() const;
};

KisGroupLayer::KisGroupLayer(KisImageWSP image, const QString &name, quint8 opacity, const KoColorSpace * colorSpace) :
    KisLayer(image, name, opacity),
    m_d(new Private())
{
    resetCache(colorSpace);
}

KisGroupLayer::KisGroupLayer(const KisGroupLayer &rhs) :
    KisLayer(rhs),
    m_d(new Private())
{
    m_d->paintDevice = new KisPaintDevice(*rhs.m_d->paintDevice.data());
    m_d->x = rhs.m_d->x;
    m_d->y = rhs.m_d->y;
    m_d->paintDevice->setDefaultPixel(const_cast<KisGroupLayer*>(&rhs)->m_d->paintDevice->defaultPixel());
    m_d->paintDevice->setProjectionDevice(true);
    m_d->passThroughMode = rhs.passThroughMode();
    m_d->artboard = rhs.m_d->artboard;
    m_d->frame = rhs.m_d->frame;
}

KisGroupLayer::~KisGroupLayer()
{
    delete m_d;
}

bool KisGroupLayer::checkCloneLayer(KisCloneLayerSP clone) const
{
    KisNodeSP source = clone->copyFrom();
    if (source) {
        if(!allowAsChild(source)) return false;

        if (source->inherits("KisGroupLayer")) {
            KisNodeSP newParent = const_cast<KisGroupLayer*>(this);
            while (newParent) {
                if (newParent == source) {
                    return false;
                }
                newParent = newParent->parent();
            }
        }
    }

    return true;
}

bool KisGroupLayer::checkNodeRecursively(KisNodeSP node) const
{
    KisCloneLayerSP cloneLayer = dynamic_cast<KisCloneLayer*>(node.data());
    if(cloneLayer) {
        return checkCloneLayer(cloneLayer);
    }
    else if (node->inherits("KisGroupLayer")) {
        KisNodeSP child = node->firstChild();
        while (child) {
            if (!checkNodeRecursively(child)) {
                return false;
            }
            child = child->nextSibling();
        }
    }

    return true;
}

bool KisGroupLayer::allowAsChild(KisNodeSP node) const
{
    if (!checkNodeRecursively(node)) return false;

    // Artboards hold layers and groups, never other artboards, and they
    // only live directly under the root layer.
    if (parent()) {
        KisGroupLayer *group = qobject_cast<KisGroupLayer*>(node.data());
        if (group && group->isArtboard()) {
            return false;
        }
    }

    if (!parent()) {
        // We are the root layer, so we need to check
        // whether the node that's going to be added is
        // a selection mask; that is only allowed if
        // there isn't a global selection. See
        // BUG:294905

        if (node->inherits("KisSelectionMask")) {
            return !qobject_cast<KisSelectionMask*>(node.data())->active() || !selectionMask();
        }

        KisImageSP image = this->image();

        if (!image || !image->allowMasksOnRootNode()) {
            if (node->inherits("KisMask")) {
                return false;
            }
        }
    }

    return checkNodeRecursively(node);

}

const KoColorSpace * KisGroupLayer::colorSpace() const
{
    return m_d->paintDevice->colorSpace();
}

QIcon KisGroupLayer::icon() const
{
    return KisIconUtils::loadIcon("groupLayer");
}

void KisGroupLayer::setImage(KisImageWSP image)
{
    m_d->paintDevice->setDefaultBounds(new KisDefaultBounds(image));
    KisLayer::setImage(image);
}

KisLayerSP KisGroupLayer::createMergedLayerTemplate(KisLayerSP prevLayer)
{
    KisGroupLayer *prevGroup = dynamic_cast<KisGroupLayer*>(prevLayer.data());

    if (prevGroup && canMergeAndKeepBlendOptions(prevLayer)) {
        KisSharedPtr<KisGroupLayer> merged(new KisGroupLayer(*prevGroup));

        KisNodeSP child, cloned;

        for (child = firstChild(); child; child = child->nextSibling()) {
            cloned = child->clone();
            image()->addNode(cloned, merged);
        }

        if (!merged->passThroughMode()) {
            image()->refreshGraphAsync(merged);
        }

        return merged;
    } else
        return KisLayer::createMergedLayerTemplate(prevLayer);
}

void KisGroupLayer::fillMergedLayerTemplate(KisLayerSP dstLayer, KisLayerSP prevLayer, bool skipPaintingThisLayer)
{
    if (!dynamic_cast<KisGroupLayer*>(dstLayer.data())) {
        KisLayer::fillMergedLayerTemplate(dstLayer, prevLayer, skipPaintingThisLayer);
    }
}

void KisGroupLayer::resetCache(const KoColorSpace *colorSpace)
{
    if (!colorSpace)
        colorSpace = image()->colorSpace();

    Q_ASSERT(colorSpace);

    if (!m_d->paintDevice) {

        KisPaintDeviceSP dev = new KisPaintDevice(this, colorSpace, new KisDefaultBounds(image()));
        dev->setX(this->x());
        dev->setY(this->y());
        m_d->paintDevice = dev;
        m_d->paintDevice->setProjectionDevice(true);
    }
    else if(*m_d->paintDevice->colorSpace() != *colorSpace) {

        m_d->paintDevice->clear();
        m_d->paintDevice->convertTo(colorSpace);

    } else {

        m_d->paintDevice->clear();
    }
}

KisLayer* KisGroupLayer::onlyMeaningfulChild() const
{
    KisNode *child = firstChild().data();
    KisLayer *onlyLayer = 0;

    while (child) {
        KisLayer *layer = qobject_cast<KisLayer*>(child);
        if (layer && !layer->isFakeNode()) {
            if (onlyLayer) return 0;
            onlyLayer = layer;
        }
        child = child->nextSibling().data();
    }

    return onlyLayer;
}

KisPaintDeviceSP KisGroupLayer::tryObligeChild() const
{
    // An artboard paints its background into its own projection, so it
    // never borrows a child's device.
    if (m_d->artboard.isValid() || m_d->frame.isValid()) return 0;

    KisLayer *child = onlyMeaningfulChild();

    if (child) {
        KisPaintDeviceSP projection = child->projection();
        if (child->channelFlags().isEmpty() &&
                projection &&
                child->visible() &&
                (child->compositeOpId() == COMPOSITE_OVER ||
                 child->compositeOpId() == COMPOSITE_ALPHA_DARKEN ||
                 child->compositeOpId() == COMPOSITE_COPY) &&
                child->opacity() == OPACITY_OPAQUE_U8 &&
                *projection->colorSpace() == *colorSpace() &&
                !child->layerStyle()) {

            quint8 defaultOpacity =
                    m_d->paintDevice->defaultPixel().opacityU8();

            if(defaultOpacity == OPACITY_TRANSPARENT_U8) {
                return projection;
            }
        }
    }

    return 0;
}

std::tuple<KisPaintDeviceSP, bool> KisGroupLayer::originalImpl() const
{
    /**
     * We are too lazy! Let's our children work for us.
     * Try to use children's paintDevice if it's the only
     * one in stack and meets some conditions
     */
    KisPaintDeviceSP realOriginal = tryObligeChild();
    bool ownsOriginal = false;

    if (!realOriginal) {
        if (!childCount() && !m_d->paintDevice->extent().isEmpty()) {
            m_d->paintDevice->clear();
        }
        realOriginal = m_d->paintDevice;
        ownsOriginal = true;
    }

    return std::make_tuple(realOriginal, ownsOriginal);
}

KisPaintDeviceSP KisGroupLayer::original() const
{
    return std::get<0>(originalImpl());
}

KisPaintDeviceSP KisGroupLayer::lazyDestinationForSubtreeComposition() const
{
    KisPaintDeviceSP originalDev;
    bool ownsOriginal = false;
    std::tie(originalDev, ownsOriginal) = originalImpl();

    return ownsOriginal ? originalDev : nullptr;
}

QRect KisGroupLayer::amortizedProjectionRectForCleanupInChangePass() const
{
    return hasEffectMasks() ? projection()->exactBoundsAmortized() : m_d->paintDevice->exactBoundsAmortized();
}

KisPaintDeviceSP KisGroupLayer::paintDevice() const
{
    return 0;
}

bool KisGroupLayer::projectionIsValid() const
{
    return !tryObligeChild();
}

void KisGroupLayer::setDefaultProjectionColor(KoColor color)
{
    m_d->paintDevice->setDefaultPixel(color);
}

KoColor KisGroupLayer::defaultProjectionColor() const
{
    KoColor color(m_d->paintDevice->defaultPixel(), m_d->paintDevice->colorSpace());
    return color;
}

bool KisGroupLayer::passThroughMode() const
{
    return m_d->passThroughMode;
}

void KisGroupLayer::setPassThroughMode(bool value)
{
    if (value && (m_d->artboard.isValid() || m_d->frame.isValid())) return; // they compose on their own
    if (m_d->passThroughMode == value) return;

    m_d->passThroughMode = value;
    if (m_d->passThroughMode) {
        resetCache(colorSpace());
    }
    baseNodeChangedCallback();
    baseNodeInvalidateAllFramesCallback();
    notifyChildMaskChanged();
}

KisBaseNode::PropertyList KisGroupLayer::sectionModelProperties() const
{
    KisBaseNode::PropertyList l = KisLayer::sectionModelProperties();

    l << KisLayerPropertiesIcons::getProperty(KisLayerPropertiesIcons::passThrough, passThroughMode());

    return l;
}

void KisGroupLayer::setSectionModelProperties(const KisBaseNode::PropertyList &properties)
{
    Q_FOREACH (const KisBaseNode::Property &property, properties) {
        if (property.name == i18n("Pass Through")) {
            setPassThroughMode(property.state.toBool());
        }
    }

    KisLayer::setSectionModelProperties(properties);
}

bool KisGroupLayer::accept(KisNodeVisitor &v)
{
    return v.visit(this);
}

void KisGroupLayer::accept(KisProcessingVisitor &visitor, KisUndoAdapter *undoAdapter)
{
    return visitor.visit(this, undoAdapter);
}

qint32 KisGroupLayer::x() const
{
    return m_d->paintDevice ? m_d->paintDevice->x() : m_d->x;
}

qint32 KisGroupLayer::y() const
{
    return m_d->paintDevice ? m_d->paintDevice->y() : m_d->y;
}

void KisGroupLayer::setX(qint32 x)
{
    m_d->x = x;
    if(m_d->paintDevice) {
        m_d->paintDevice->setX(x);
    }
}

void KisGroupLayer::setY(qint32 y)
{
    m_d->y = y;
    if(m_d->paintDevice) {
        m_d->paintDevice->setY(y);
    }
}

struct ExtentPolicy
{
    inline QRect operator() (const KisNode *node) {
        return node->projectionPlane()->looseUserVisibleBounds();
    }
};

struct ExactBoundsPolicy
{
    inline QRect operator() (const KisNode *node) {
        return node->projectionPlane()->tightUserVisibleBounds();
    }
};

template <class MetricPolicy>
QRect collectRects(const KisNode *node, MetricPolicy policy)
{
    QRect accumulator;

    const KisNode *child = node->firstChild();
    while (child) {
        if (child->projectionLeaf()->isLayer() &&
                child->projectionLeaf()->visible()) {

            accumulator |= policy(child);
        }
        child = child->nextSibling();
    }

    return accumulator;
}

QRect KisGroupLayer::extent() const
{
    if (m_d->artboard.isValid()) {
        return m_d->artboard.rect;
    }
    if (m_d->frame.isValid()) {
        return m_d->frame.rect;
    }
    return m_d->passThroughMode ?
        calculateChildrenLooseUserVisibleBounds() :
        KisLayer::extent();
}

QRect KisGroupLayer::exactBounds() const
{
    if (m_d->artboard.isValid()) {
        return m_d->artboard.rect;
    }
    if (m_d->frame.isValid()) {
        return m_d->frame.rect & KisLayer::exactBounds();
    }
    return m_d->passThroughMode ?
        calculateChildrenTightUserVisibleBounds() :
        KisLayer::exactBounds();
}

bool KisGroupLayer::isArtboard() const
{
    return m_d->artboard.isValid();
}

KisArtboardInfo KisGroupLayer::artboardInfo() const
{
    return m_d->artboard;
}

void KisGroupLayer::setArtboardInfo(const KisArtboardInfo &info, bool update)
{
    if (m_d->artboard == info) return;

    const QRect oldRect = m_d->artboard.rect;
    m_d->artboard = info;
    if (info.isValid()) m_d->frame = KisFrameInfo();

    if (info.isValid() && m_d->passThroughMode) {
        // An artboard is composed on its own, like a normal group.
        m_d->passThroughMode = false;
        resetCache(colorSpace());
    }

    baseNodeChangedCallback();
    if (!update) return;
    baseNodeInvalidateAllFramesCallback();
    notifyChildMaskChanged();

    // Repaint both the old and the new area: the clip and the
    // background both changed. A plain group falls back to its children.
    QRect dirty = oldRect | info.rect;
    if (dirty.isEmpty()) dirty = calculateChildrenLooseUserVisibleBounds();
    if (!dirty.isEmpty()) setDirty(dirty);
}

bool KisGroupLayer::isFrame() const
{
    return m_d->frame.isValid();
}

KisFrameInfo KisGroupLayer::frameInfo() const
{
    return m_d->frame;
}

void KisGroupLayer::setFrameInfo(const KisFrameInfo &info, bool update)
{
    if (m_d->frame == info) return;

    const QRect oldRect = m_d->frame.rect;
    m_d->frame = info;
    if (info.isValid()) {
        m_d->artboard = KisArtboardInfo();
        if (m_d->passThroughMode) {
            m_d->passThroughMode = false;
            resetCache(colorSpace());
        }
    }

    baseNodeChangedCallback();
    if (!update) return;
    baseNodeInvalidateAllFramesCallback();
    notifyChildMaskChanged();

    QRect dirty = oldRect | info.rect | calculateChildrenLooseUserVisibleBounds();
    if (!dirty.isEmpty()) setDirty(dirty);
}

bool KisGroupLayer::needProjection() const
{
    return m_d->artboard.isValid() || m_d->frame.isValid() || KisLayer::needProjection();
}

void KisGroupLayer::copyOriginalToProjection(const KisPaintDeviceSP original,
                                             KisPaintDeviceSP projection,
                                             const QRect& rect) const
{
    if (m_d->frame.isValid()) {
        // A frame shows its content only inside its rectangle or ellipse.
        projection->clear(rect);
        const QRect frameRect = KisLodTransformBase(projection->defaultBounds()->currentLevelOfDetail()).map(m_d->frame.rect);
        const QRect clipped = rect & frameRect;
        if (clipped.isEmpty()) return;

        KisPainter::copyAreaOptimized(clipped.topLeft(), original, projection, clipped);

        if (m_d->frame.shape == KisFrameInfo::Ellipse) {
            // Antialiased ellipse coverage for the clipped area
            QImage mask(clipped.size(), QImage::Format_Alpha8);
            mask.fill(0);
            {
                QPainter p(&mask);
                p.setRenderHint(QPainter::Antialiasing);
                p.setPen(Qt::NoPen);
                p.setBrush(Qt::black);
                p.drawEllipse(QRectF(frameRect).translated(-clipped.topLeft()));
            }
            const KoColorSpace *cs = projection->colorSpace();
            const int pixelSize = cs->pixelSize();
            QVector<quint8> row(clipped.width() * pixelSize);
            for (int y = 0; y < clipped.height(); ++y) {
                projection->readBytes(row.data(), clipped.x(), clipped.y() + y, clipped.width(), 1);
                cs->applyAlphaU8Mask(row.data(), mask.constScanLine(y), clipped.width());
                projection->writeBytes(row.data(), clipped.x(), clipped.y() + y, clipped.width(), 1);
            }
        }
        return;
    }

    if (!m_d->artboard.isValid()) {
        KisLayer::copyOriginalToProjection(original, projection, rect);
        return;
    }

    // Outside the artboard nothing shows: the artboard clips its layers.
    projection->clear(rect);

    // the artboard rect is kept at full resolution; scale it for Instant Preview
    const QRect clipped = rect & KisLodTransformBase(projection->defaultBounds()->currentLevelOfDetail()).map(m_d->artboard.rect);
    if (clipped.isEmpty()) return;

    const QColor bg = m_d->artboard.backgroundColor();
    if (bg.isValid()) {
        KoColor color(bg, projection->colorSpace());
        projection->fill(clipped, color);
        KisPainter gc(projection);
        gc.setCompositeOpId(COMPOSITE_OVER);
        gc.bitBlt(clipped.topLeft(), original, clipped);
    } else {
        KisPainter::copyAreaOptimized(clipped.topLeft(), original, projection, clipped);
    }
}

QRect KisGroupLayer::calculateChildrenTightUserVisibleBounds() const
{
    return collectRects(this, ExactBoundsPolicy());
}

QRect KisGroupLayer::calculateChildrenLooseUserVisibleBounds() const
{
    return collectRects(this, ExtentPolicy());
}
