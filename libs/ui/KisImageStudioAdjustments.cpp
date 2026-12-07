/*
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisImageStudioAdjustments.h"

#include <QVariant>
#include <klocalizedstring.h>
#include <filter/kis_filter.h>
#include <filter/kis_filter_registry.h>
#include <kis_image.h>
#include <kis_layer_utils.h>
#include <QRegularExpression>
#include <QApplication>
#include <QPainter>
#include <QPixmap>
#include <QSvgRenderer>
#include <QHash>
#include <QDockWidget>
#include <QMainWindow>
#include <QPointer>
#include <QTabBar>
#include <QTimer>

namespace KisImageStudioAdjustments {

QList<Entry> entries()
{
    return {
        {"is_brightness_contrast", "a-bc", i18n("Brightness/Contrast"), 0},
        {"levels", "a-lev", i18n("Levels"), 0},
        {"perchannel", "a-cur", i18n("Curves"), 0},
        {"is_exposure", "a-exp", i18n("Exposure"), 0},
        {"is_vibrance", "a-vib", i18n("Vibrance"), 1},
        {"is_hue_saturation", "a-hs", i18n("Hue/Saturation"), 1},
        {"colorbalance", "a-cb", i18n("Color Balance"), 1},
        {"is_black_white", "a-bw", i18n("Black & White"), 1},
        {"is_photo_filter", "a-pf", i18n("Photo Filter"), 1},
        {"is_channel_mixer", "a-cm", i18n("Channel Mixer"), 1},
        {"is_color_lookup", "a-lut", i18n("Color Lookup"), 1},
        {"invert", "a-inv", i18n("Invert"), 2},
        {"posterize", "a-pos", i18n("Posterize"), 2},
        {"threshold", "a-thr", i18n("Threshold"), 2},
        {"gradientmap", "a-gm", i18n("Gradient Map"), 2},
        {"is_selective_color", "a-sc", i18n("Selective Color"), 2},
    };
}

QString title(const QString &filterId)
{
    Q_FOREACH (const Entry &e, entries()) {
        if (e.filterId == filterId) return e.title;
    }
    KisFilterSP f = KisFilterRegistry::instance()->value(filterId);
    return f ? f->name() : filterId;
}

QString nextLayerName(KisImageSP image, const QString &baseName)
{
    int maxIndex = 0;
    if (image) {
        const QRegularExpression re(QStringLiteral("^%1 (\\d+)$").arg(QRegularExpression::escape(baseName)));
        KisLayerUtils::recursiveApplyNodes(image->root(), [&](KisNodeSP node) {
            const QRegularExpressionMatch m = re.match(node->name());
            if (m.hasMatch()) maxIndex = qMax(maxIndex, m.captured(1).toInt());
        });
    }
    return QStringLiteral("%1 %2").arg(baseName).arg(maxIndex + 1);
}

QString iconName(const QString &filterId)
{
    Q_FOREACH (const Entry &e, entries()) {
        if (e.filterId == filterId) return e.iconName;
    }
    return QString();
}

struct IconSource { const char *name; const char *svg; };

static const IconSource kIcons[] = {
#include "KisImageStudioAdjustmentIcons.inc"
};

QByteArray iconSvg(const QString &name)
{
    for (const IconSource &s : kIcons) {
        if (name == QLatin1String(s.name)) return QByteArray(s.svg);
    }
    return QByteArray();
}

static QIcon renderIcon(const QString &filterId, const QColor &fg, const QColor &bg);

QIcon icon(const QString &filterId, const QColor &fg, const QColor &bg)
{
    // ImageStudio: the Layers panel asks for this on every repaint of every
    // adjustment row; parsing and rendering the SVG four times each time
    // made the panel slow to repaint, so the result is kept
    const qreal cacheDpr = qApp ? qApp->devicePixelRatio() : 1.0;
    const QString key = filterId + QLatin1Char('|') + fg.name(QColor::HexArgb) +
        QLatin1Char('|') + bg.name(QColor::HexArgb) + QLatin1Char('|') + QString::number(cacheDpr);
    static QHash<QString, QIcon> s_cache;
    auto cached = s_cache.constFind(key);
    if (cached != s_cache.constEnd()) return cached.value();
    if (s_cache.size() > 512) s_cache.clear();

    const QIcon result = renderIcon(filterId, fg, bg);
    s_cache.insert(key, result);
    return result;
}

static QIcon renderIcon(const QString &filterId, const QColor &fg, const QColor &bg)
{
    QByteArray svg = iconSvg(iconName(filterId));
    if (svg.isEmpty()) return QIcon();
    svg.replace("CURRENT", fg.name().toLatin1());
    svg.replace("BACKGROUND", bg.name().toLatin1());
    QSvgRenderer renderer(svg);
    const qreal dpr = qApp ? qApp->devicePixelRatio() : 1.0;
    QIcon result;
    for (int size : {16, 20, 24, 32}) {
        QPixmap pm(QSize(size, size) * dpr);
        pm.fill(Qt::transparent);
        {
            QPainter p(&pm);
            p.setRenderHint(QPainter::Antialiasing);
            renderer.render(&p, QRectF(QPointF(0, 0), QSizeF(pm.size())));
        }
        pm.setDevicePixelRatio(dpr);
        result.addPixmap(pm);
    }
    return result;
}

namespace {

void bringToFront(QMainWindow *mainWindow, QDockWidget *dock)
{
    if (!mainWindow || !dock) return;
    if (!dock->isVisible()) dock->show();
    dock->raise();
    // the main window's tab bars (also those of floating tab groups) keep
    // the dock widget's address as each tab's data
    Q_FOREACH (QTabBar *bar, mainWindow->findChildren<QTabBar *>()) {
        for (int i = 0; i < bar->count(); ++i) {
            if (bar->tabData(i).value<quintptr>() == quintptr(dock)) {
                if (bar->currentIndex() != i) bar->setCurrentIndex(i);
                return;
            }
        }
    }
}

} // namespace

void showPanel(QMainWindow *mainWindow, const QString &objectName)
{
    if (!mainWindow) return;
    QDockWidget *dock = mainWindow->findChild<QDockWidget *>(objectName);
    if (!dock) return;
    bringToFront(mainWindow, dock);
    // again once the new layer is active, in case anything else raised a
    // sibling tab meanwhile
    QPointer<QMainWindow> mw(mainWindow);
    QPointer<QDockWidget> d(dock);
    QTimer::singleShot(0, dock, [mw, d]() { bringToFront(mw, d); });
}

}
