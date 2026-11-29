/*
 * ImageStudio: shared helpers for the Info, Properties and Adjustments panels.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "IsPanelCommon.h"

#include <QApplication>
#include <QByteArray>
#include <QDockWidget>
#include <QHash>
#include <QPainter>
#include <QPalette>
#include <QPixmap>
#include <QSvgRenderer>
#include <QWidget>

#include <klocalizedstring.h>
#include <kundo2magicstring.h>

#include <KisViewManager.h>
#include <KisMainWindow.h>
#include <KisGlobalResourcesInterface.h>
#include <kis_node_manager.h>
#include <kis_node_commands_adapter.h>
#include <kis_image.h>
#include <kis_node.h>
#include <kis_layer.h>
#include <kis_group_layer.h>
#include <kis_adjustment_layer.h>
#include <kis_selection.h>
#include <kis_filter_strategy.h>
#include <kis_processing_applicator.h>
#include <processing/kis_transform_processing_visitor.h>
#include <filter/kis_filter.h>
#include <filter/kis_filter_configuration.h>
#include <filter/kis_filter_registry.h>

namespace IsPanel {

struct IconSource { const char *name; const char *svg; };

static const IconSource kIcons[] = {
#include "icons.inc"
};

static QByteArray iconSvg(const QString &name)
{
    for (const IconSource &s : kIcons) {
        if (name == QLatin1String(s.name)) return QByteArray(s.svg);
    }
    return QByteArray();
}

static QPixmap renderIcon(const QByteArray &svgTemplate, const QColor &fg, const QColor &bg, int size, qreal dpr)
{
    QByteArray svg = svgTemplate;
    svg.replace("CURRENT", fg.name().toLatin1());
    svg.replace("BACKGROUND", bg.name().toLatin1());
    QSvgRenderer renderer(svg);
    QPixmap pm(QSize(size, size) * dpr);
    pm.fill(Qt::transparent);
    {
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        renderer.render(&p, QRectF(QPointF(0, 0), QSizeF(pm.size())));
    }
    pm.setDevicePixelRatio(dpr);
    return pm;
}

QIcon icon(const QString &name, const QWidget *forWidget)
{
    const QByteArray svg = iconSvg(name);
    if (svg.isEmpty()) return QIcon();

    const QPalette pal = forWidget ? forWidget->palette() : QApplication::palette();
    const qreal dpr = qApp ? qApp->devicePixelRatio() : 1.0;
    const QColor fg = pal.color(QPalette::Active, QPalette::WindowText);
    const QColor dis = pal.color(QPalette::Disabled, QPalette::WindowText);
    const QColor bg = pal.color(QPalette::Active, QPalette::Window);

    QIcon result;
    for (int size : {16, 20, 22, 24, 26, 32}) {
        result.addPixmap(renderIcon(svg, fg, bg, size, dpr), QIcon::Normal);
        result.addPixmap(renderIcon(svg, dis, bg, size, dpr), QIcon::Disabled);
    }
    return result;
}

struct AdjustmentInfo { const char *filterId; const char *icon; const char *title; };

static const AdjustmentInfo kAdjustments[] = {
    {"is_brightness_contrast", "a-bc", "Brightness/Contrast"},
    {"levels", "a-lev", "Levels"},
    {"perchannel", "a-cur", "Curves"},
    {"is_exposure", "a-exp", "Exposure"},
    {"is_vibrance", "a-vib", "Vibrance"},
    {"hsvadjustment", "a-hs", "Hue/Saturation"},
    {"colorbalance", "a-cb", "Color Balance"},
    {"is_black_white", "a-bw", "Black & White"},
    {"is_photo_filter", "a-pf", "Photo Filter"},
    {"is_channel_mixer", "a-cm", "Channel Mixer"},
    {"is_color_lookup", "a-lut", "Color Lookup"},
    {"invert", "a-inv", "Invert"},
    {"posterize", "a-pos", "Posterize"},
    {"threshold", "a-thr", "Threshold"},
    {"gradientmap", "a-gm", "Gradient Map"},
    {"is_selective_color", "a-sc", "Selective Color"},
};

QString adjustmentIconName(const QString &filterId)
{
    for (const AdjustmentInfo &a : kAdjustments) {
        if (filterId == QLatin1String(a.filterId)) return QLatin1String(a.icon);
    }
    return QStringLiteral("a-hs");
}

QString adjustmentTitle(const QString &filterId)
{
    for (const AdjustmentInfo &a : kAdjustments) {
        if (filterId == QLatin1String(a.filterId)) return i18n(a.title);
    }
    KisFilterSP f = KisFilterRegistry::instance()->get(filterId);
    return f ? f->name() : filterId;
}

QList<QStringList> adjustmentRows()
{
    // Photoshop's rows: 4, 7, 5
    QList<QStringList> rows;
    QStringList all;
    for (const AdjustmentInfo &a : kAdjustments) all << QLatin1String(a.filterId);
    rows << all.mid(0, 4) << all.mid(4, 7) << all.mid(11, 5);
    return rows;
}

KisNodeSP addAdjustmentLayer(KisViewManager *view, const QString &filterId, bool useSelectionAsMask)
{
    if (!view || !view->image()) return KisNodeSP();
    KisImageSP image = view->image().toStrongRef();
    if (!image) return KisNodeSP();
    if (!view->blockUntilOperationsFinished(image)) return KisNodeSP();

    KisFilterSP filter = KisFilterRegistry::instance()->get(filterId);
    if (!filter) return KisNodeSP();

    KisFilterConfigurationSP config = filter->defaultConfiguration(KisGlobalResourcesInterface::instance());

    // Place it above the active layer (or above a mask's layer), like Photoshop.
    KisNodeSP active = view->nodeManager()->activeNode();
    KisNodeSP parent = image->root();
    KisNodeSP above;
    if (active) {
        if (!dynamic_cast<KisLayer *>(active.data()) && active->parent()) {
            active = active->parent();
        }
        if (active != image->root() && active->parent()) {
            parent = active->parent();
            above = active;
        }
    }

    const QString name = image->nextLayerName(adjustmentTitle(filterId));
    KisSelectionSP selection = useSelectionAsMask ? view->selection() : KisSelectionSP();
    KisAdjustmentLayerSP layer = new KisAdjustmentLayer(image, name, config->cloneWithResourcesSnapshot(), selection);

    KisNodeCommandsAdapter adapter(view);
    adapter.addNode(layer, parent, above);
    view->nodeManager()->slotNonUiActivatedNode(layer);

    raisePanel(view, QStringLiteral("ImageStudioPropertiesDocker"));
    return layer;
}

void raisePanel(KisViewManager *view, const QString &objectName)
{
    if (!view || !view->mainWindow()) return;
    QDockWidget *dock = view->mainWindow()->findChild<QDockWidget *>(objectName);
    if (!dock) return;
    if (!dock->isVisible()) dock->show();
    dock->raise();
}

QRect nodesBounds(const KisNodeList &nodes)
{
    QRect r;
    for (const KisNodeSP &n : nodes) {
        if (n) r |= n->exactBounds();
    }
    return r;
}

static void applyTransform(KisViewManager *view, const KisNodeList &nodes,
                           qreal sx, qreal sy, qreal tx, qreal ty, const KUndo2MagicString &name)
{
    if (!view || nodes.isEmpty()) return;
    KisImageSP image = view->image().toStrongRef();
    if (!image) return;
    if (!view->blockUntilOperationsFinished(image)) return;

    KisProcessingApplicator applicator(image, nodes, KisProcessingApplicator::RECURSIVE,
                                       KisImageSignalVector(), name);
    KisFilterStrategy *filter = KisFilterStrategyRegistry::instance()->value("Bicubic");
    KisTransformProcessingVisitor *visitor =
        new KisTransformProcessingVisitor(sx, sy, 0, 0, 0, tx, ty, filter);
    applicator.applyVisitorAllFrames(visitor, KisStrokeJobData::CONCURRENT);
    applicator.end();
}

void setNodesBounds(KisViewManager *view, const KisNodeList &nodes, const QRect &oldRect, const QRect &newRect)
{
    if (oldRect.isEmpty() || newRect.isEmpty() || oldRect == newRect) return;
    const qreal sx = qreal(newRect.width()) / oldRect.width();
    const qreal sy = qreal(newRect.height()) / oldRect.height();
    const qreal tx = newRect.x() - oldRect.x() * sx;
    const qreal ty = newRect.y() - oldRect.y() * sy;
    const bool moveOnly = qFuzzyCompare(sx, 1.0) && qFuzzyCompare(sy, 1.0);
    applyTransform(view, nodes, sx, sy, tx, ty, moveOnly ? kundo2_i18n("Move Layer") : kundo2_i18n("Transform Layer"));
}

void translateNodes(KisViewManager *view, const KisNodeList &nodes, int dx, int dy, const QString &actionName)
{
    if (dx == 0 && dy == 0) return;
    applyTransform(view, nodes, 1.0, 1.0, dx, dy, kundo2_noi18n(actionName));
}

void rotateNodes(KisViewManager *view, const KisNodeList &nodes, qreal degrees)
{
    if (!view || nodes.isEmpty() || qFuzzyIsNull(degrees)) return;
    KisImageSP image = view->image().toStrongRef();
    if (!image) return;
    image->rotateNodes(nodes, degrees * M_PI / 180.0, view->selection());
}

} // namespace IsPanel
