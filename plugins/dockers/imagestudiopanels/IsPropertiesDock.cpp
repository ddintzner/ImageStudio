/*
 * ImageStudio: Photoshop-style Properties panel.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "IsTypeProperties.h"
#include "IsShapeProperties.h"
#include <KisShapeLayerUtils.h>
#include <KisTypeLayerUtils.h>
#include <kis_canvas_resource_provider.h>
#include "IsPropertiesDock.h"
#include <kis_file_layer.h>
#include <KisEmbeddedObjectLayer.h>
#include "IsPanelCommon.h"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QScrollArea>
#include <QSlider>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>
#include <QEvent>
#include <QDynamicPropertyChangeEvent>
#include <QHelpEvent>
#include <QToolTip>
#include <functional>
#include <QtMath>
#include <QPointer>
#include <QThreadPool>
#include <QVariantAnimation>
#include <QApplication>
#include <QKeyEvent>
#include <QPainter>
#include <QPolygonF>
#include <kis_processing_applicator.h>

#include <klocalizedstring.h>

#include <KoColorSpace.h>
#include <KoColorModelStandardIds.h>
#include <KoUnit.h>

#include <KisViewManager.h>
#include <KisDocument.h>
#include <KisGlobalResourcesInterface.h>
#include <kis_action.h>
#include <kis_action_manager.h>
#include <kis_adjustment_layer.h>
#include <kis_canvas2.h>
#include <kis_config.h>
#include <kis_config_widget.h>
#include <kis_filter_mask.h>
#include <kis_group_layer.h>
#include <artboards/IsArtboards.h>
#include <QColorDialog>
#include <kis_image.h>
#include <kis_layer.h>
#include <kis_mask.h>
#include <kis_node.h>
#include <kis_node_filter_interface.h>
#include <kis_node_manager.h>
#include <kis_paint_device.h>
#include <kis_selection.h>
#include <kis_undo_adapter.h>
#include <kis_post_execution_undo_adapter.h>
#include <commands/kis_change_filter_command.h>
#include <filter/kis_filter.h>
#include <filter/kis_filter_configuration.h>
#include <filter/kis_filter_registry.h>
#include <KisLayerMaskEditing.h>

namespace {

/// Works out a button's tooltip when it is about to show, for labels that
/// follow a state (the clip button reads differently when clipped)
class LiveToolTip : public QObject
{
public:
    LiveToolTip(QWidget *target, std::function<QString()> text)
        : QObject(target), m_text(std::move(text))
    {
        target->installEventFilter(this);
    }

    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::ToolTip) {
            QWidget *w = static_cast<QWidget *>(watched);
            w->setToolTip(m_text());
        }
        return false;
    }

private:
    std::function<QString()> m_text;
};

QWidget *hline(QWidget *parent)
{
    // a palette fill, not a style sheet: every style sheet makes Qt
    // re-polish the widget, and Properties makes a dozen of these per rebuild
    QWidget *w = new QWidget(parent);
    w->setFixedHeight(1);
    w->setAutoFillBackground(true);
    QPalette pal = w->palette();
    pal.setColor(QPalette::Window, QColor(0, 0, 0, 55));
    w->setPalette(pal);
    return w;
}

QSpinBox *pxField(QWidget *parent)
{
    QSpinBox *s = new QSpinBox(parent);
    s->setRange(-1000000, 1000000);
    s->setSuffix(QStringLiteral(" px"));
    s->setButtonSymbols(QAbstractSpinBox::NoButtons);
    s->setKeyboardTracking(false);
    s->setFixedSize(80, 26);
    return s;
}

QLabel *fieldLabel(const QString &text, QWidget *parent)
{
    QLabel *l = new QLabel(text, parent);
    l->setFixedSize(20, 26);
    l->setAlignment(Qt::AlignCenter);
    return l;
}

QToolButton *iconButton(QWidget *parent, const QString &icon, const QString &tip, int iconSize = 22)
{
    QToolButton *b = new QToolButton(parent);
    b->setAutoRaise(true);
    b->setIcon(IsPanel::icon(icon, parent));
    b->setIconSize(QSize(iconSize, iconSize));
    b->setToolTip(tip);
    return b;
}

/// A section title like "Transform" with Photoshop's collapse chevron.
class SectionHeader : public QToolButton
{
public:
    SectionHeader(const QString &title, QWidget *parent) : QToolButton(parent)
    {
        setText(title);
        setCheckable(true);
        setAutoRaise(true);
        setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        setArrowType(Qt::DownArrow);
        QFont f = font();
        f.setBold(true);
        f.setPointSizeF(f.pointSizeF() + 1.0);
        setFont(f);
        setStyleSheet("QToolButton { border: none; padding: 2px 0; }");
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }
};

} // namespace

/**
 * ImageStudio: the classic editor's angle field: an editable "0.00°" box
 * with its own arrow box beside it. The arrow opens the preset list
 * (-180..-30 | 0 | 30..180, the current value checked) at once, with a
 * very short fade instead of the system's slow menu animation.
 */
class IsAngleField : public QWidget
{
public:
    IsAngleField(QWidget *parent, std::function<void(qreal)> apply)
        : QWidget(parent), m_apply(std::move(apply))
    {
        m_edit = new QLineEdit(this);
        m_edit->setGeometry(0, 0, 60, 26);
        m_edit->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        m_edit->installEventFilter(this);
        m_arrow = new QToolButton(this);
        m_arrow->setGeometry(59, 0, 22, 26);
        m_arrow->setIcon(IsPanel::icon("chev", this));
        m_arrow->setIconSize(QSize(14, 14));
        m_arrow->setFocusPolicy(Qt::NoFocus);
        m_arrow->setToolTip(i18n("Angle of rotation"));
        m_arrow->setStyleSheet(QStringLiteral(
            "QToolButton { border: 1px solid rgba(0,0,0,110); background: rgba(0,0,0,45); border-radius: 0px; padding: 0px; }"
            "QToolButton:hover { background: rgba(255,255,255,18); }"
            "QToolButton:pressed { background: rgba(0,0,0,70); }"));
        setFixedSize(81, 26);

        m_menu = new QMenu(this);
        // like the classic editor on Windows, list pop-ups are the light
        // system menu, not the dark panel theme (see the bible, Patterns)
        m_menu->setStyleSheet(QStringLiteral(
            "QMenu { background: #f0f0f0; color: #000000; border: 1px solid #a0a0a0; padding: 2px 0px; }"
            "QMenu::item { background: transparent; color: #000000; padding: 3px 24px 3px 6px; }"
            "QMenu::item:selected { background: #91c9f7; color: #000000; }"
            "QMenu::icon { padding-left: 6px; }"
            "QMenu::separator { height: 1px; background: #c0c0c0; margin: 3px 2px 3px 30px; }"));
        const int presets[] = {-180, -150, -120, -90, -60, -45, -30, 0, 30, 45, 60, 90, 120, 150, 180};
        for (int deg : presets) {
            if (deg == 0 || deg == 30) m_menu->addSeparator();
            QAction *a = m_menu->addAction(QString::number(deg) + QString::fromUtf8("°"));
            a->setData(deg);
            QObject::connect(a, &QAction::triggered, this, [this, deg]() {
                setValue(deg);
                m_apply(deg);
            });
        }
        QObject::connect(m_arrow, &QToolButton::pressed, this, [this]() { showPresets(); });
        QObject::connect(m_edit, &QLineEdit::editingFinished, this, [this]() {
            if (m_updating) return;
            QString t = m_edit->text();
            t.remove(QString::fromUtf8("°"));
            bool ok = false;
            const qreal deg = t.trimmed().toDouble(&ok);
            if (ok && !qFuzzyCompare(deg + 1000.0, m_value + 1000.0)) {
                m_value = deg;
                m_apply(deg);
            }
            setValue(m_value);
        });
        setValue(0.0);
    }

    void setValue(qreal deg)
    {
        m_value = deg;
        m_updating = true;
        if (!m_edit->hasFocus()) m_edit->setText(QString::number(deg, 'f', 2) + QString::fromUtf8("°"));
        m_updating = false;
    }

    qreal value() const { return m_value; }

    void showPresets()
    {
        // a black tick beside the current value, as the system menu draws it
        static const QIcon tick = []() {
            const qreal dpr = qApp->devicePixelRatio();
            QPixmap pm(QSize(16, 16) * dpr);
            pm.fill(Qt::transparent);
            pm.setDevicePixelRatio(dpr);
            QPainter p(&pm);
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(QPen(Qt::black, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawPolyline(QPolygonF({QPointF(3.5, 8.5), QPointF(6.5, 11.5), QPointF(12.5, 4.5)}));
            return QIcon(pm);
        }();
        for (QAction *a : m_menu->actions()) {
            if (a->isSeparator()) continue;
            const bool current = qFuzzyCompare(a->data().toReal() + 1000.0, m_value + 1000.0);
            a->setIcon(current ? tick : QIcon());
            a->setIconVisibleInMenu(true);
        }
        // the system menu animation (a slow slide/fade on Windows) is read
        // when the menu pops up; switch it off for this one and fade in fast
        const bool animate = QApplication::isEffectEnabled(Qt::UI_AnimateMenu);
        QApplication::setEffectEnabled(Qt::UI_AnimateMenu, false);
        m_menu->setWindowOpacity(0.0);
        m_menu->popup(m_edit->mapToGlobal(QPoint(0, m_edit->height())));
        QApplication::setEffectEnabled(Qt::UI_AnimateMenu, animate);
        QVariantAnimation *fade = new QVariantAnimation(m_menu);
        fade->setStartValue(0.0);
        fade->setEndValue(1.0);
        fade->setDuration(70);
        QPointer<QMenu> menu(m_menu);
        QObject::connect(fade, &QVariantAnimation::valueChanged, m_menu, [menu](const QVariant &v) {
            if (menu) menu->setWindowOpacity(v.toReal());
        });
        fade->start(QAbstractAnimation::DeleteWhenStopped);
        // the arrow button stays "pressed" until the menu closes otherwise
        m_arrow->setDown(false);
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched == m_edit) {
            if (event->type() == QEvent::FocusIn) {
                // like the classic editor: clicking in selects the whole value
                QTimer::singleShot(0, m_edit, [e = m_edit]() { e->selectAll(); });
            } else if (event->type() == QEvent::KeyPress) {
                QKeyEvent *k = static_cast<QKeyEvent *>(event);
                if (k->key() == Qt::Key_Down && (k->modifiers() & Qt::AltModifier)) {
                    showPresets();
                    return true;
                }
            }
        }
        return QWidget::eventFilter(watched, event);
    }

private:
    std::function<void(qreal)> m_apply;
    QLineEdit *m_edit;
    QToolButton *m_arrow;
    QMenu *m_menu;
    qreal m_value = 0.0;
    bool m_updating = false;
};

IsPropertiesDock::IsPropertiesDock()
    : QDockWidget(i18n("Properties"))
{
    setObjectName("ImageStudioPropertiesDocker");
    setWindowIcon(IsPanel::icon("a-hs", this));

    QWidget *page = new QWidget(this);
    m_pageLayout = new QVBoxLayout(page);
    m_pageLayout->setContentsMargins(0, 0, 0, 0);
    m_pageLayout->setSpacing(0);

    m_header = new QWidget(page);
    QHBoxLayout *hh = new QHBoxLayout(m_header);
    hh->setContentsMargins(13, 8, 13, 8);
    hh->setSpacing(10);
    // Photoshop's header: the adjustment (or layer type) icon, then for an
    // adjustment layer its mask icon; the one being shown is framed, and
    // clicking switches between the adjustment's settings and its mask
    const QString headerButtonStyle = QStringLiteral(
        "QToolButton { border: 1px solid transparent; border-radius: 2px; background: transparent; padding: 0px; }"
        "QToolButton:checked { border: 1px solid rgba(255,255,255,40); background: rgba(0,0,0,40); }"
        "QToolButton:hover:!checked { border: 1px solid rgba(255,255,255,25); }");
    m_headerIcon = new QToolButton(m_header);
    m_headerIcon->setFixedSize(30, 30);
    m_headerIcon->setIconSize(QSize(22, 22));
    m_headerIcon->setCheckable(true);
    m_headerIcon->setStyleSheet(headerButtonStyle);
    m_headerMask = new QToolButton(m_header);
    m_headerMask->setFixedSize(30, 30);
    m_headerMask->setIconSize(QSize(22, 22));
    m_headerMask->setCheckable(true);
    m_headerMask->setStyleSheet(headerButtonStyle);
    m_headerMask->setIcon(IsPanel::icon("mask", this));
    m_headerMask->setToolTip(i18n("Mask"));
    m_headerMask->setVisible(false);
    connect(m_headerIcon, &QToolButton::clicked, this, [this]() { setAdjustmentMaskActive(false); });
    connect(m_headerMask, &QToolButton::clicked, this, [this]() { setAdjustmentMaskActive(true); });
    m_headerTitle = new QLabel(m_header);
    QFont tf = m_headerTitle->font();
    tf.setPointSizeF(tf.pointSizeF() + 1.0);
    m_headerTitle->setFont(tf);
    hh->setSpacing(4);
    hh->addWidget(m_headerIcon);
    hh->addWidget(m_headerMask);
    hh->addSpacing(6);
    hh->addWidget(m_headerTitle, 1);
    m_pageLayout->addWidget(m_header);
    m_pageLayout->addWidget(hline(page));

    m_scroll = new QScrollArea(page);
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_pageLayout->addWidget(m_scroll, 1);
    setWidget(page);

    m_panelMenu = new QMenu(this);
    m_panelMenu->addAction(i18n("Close"), this, SLOT(close()));
    setProperty("imagestudioPanelMenu", QVariant::fromValue<QObject *>(m_panelMenu));

    m_commitTimer.setSingleShot(true);
    m_commitTimer.setInterval(700);
    connect(&m_commitTimer, SIGNAL(timeout()), SLOT(slotCommitFilterChange()));

    m_refreshTimer.setSingleShot(true);
    // short: coalesces bursts of image signals without a visible lag
    m_refreshTimer.setInterval(50);
    connect(&m_refreshTimer, SIGNAL(timeout()), SLOT(slotRefreshValues()));

    rebuild();
}

IsPropertiesDock::~IsPropertiesDock()
{
}

KisViewManager *IsPropertiesDock::view() const
{
    return m_canvas ? m_canvas->viewManager() : m_viewManager;
}

void IsPropertiesDock::setViewManager(KisViewManager *kisview)
{
    m_viewManager = kisview;
    if (kisview && kisview->nodeManager()) {
        connect(kisview->nodeManager(), SIGNAL(sigNodeActivated(KisNodeSP)), this, SLOT(slotNodeActivated(KisNodeSP)));
    }
    if (kisview && kisview->canvasResourceProvider()) {
        // the type sections follow the text being typed
        connect(kisview->canvasResourceProvider(), SIGNAL(sigTextPropertiesChanged()), this, SLOT(slotRequestRefresh()));
        connect(kisview->canvasResourceProvider(), SIGNAL(sigCharacterPropertiesChanged()), this, SLOT(slotRequestRefresh()));
    }
}

void IsPropertiesDock::setCanvas(KoCanvasBase *canvas)
{
    if (m_canvas == canvas) return;
    unsetCanvas();
    m_canvas = dynamic_cast<KisCanvas2 *>(canvas);
    if (m_canvas) {
        KisImageSP image = m_canvas->image().toStrongRef();
        if (image) {
            m_imageConnections << connect(image.data(), SIGNAL(sigImageModified()), this, SLOT(slotRequestRefresh()));
            m_imageConnections << connect(image.data(), SIGNAL(sigSizeChanged(QPointF,QPointF)), this, SLOT(slotRequestRefresh()));
            m_imageConnections << connect(image.data(), SIGNAL(sigColorSpaceChanged(const KoColorSpace*)), this, SLOT(slotRequestRefresh()));
            m_imageConnections << connect(image.data(), SIGNAL(sigResolutionChanged(double,double)), this, SLOT(slotRequestRefresh()));
            if (image->undoAdapter()) {
                m_imageConnections << connect(image->undoAdapter(), SIGNAL(selectionChanged()), this, SLOT(slotRequestRefresh()));
            }
        }
        KisViewManager *v = view();
        if (m_node) m_node->removeEventFilter(this);
        m_node = v && v->nodeManager() ? v->nodeManager()->activeNode() : KisNodeSP();
        if (m_node) m_node->installEventFilter(this);
    }
    rebuild();
}

void IsPropertiesDock::unsetCanvas()
{
    slotCommitFilterChange();
    for (const QMetaObject::Connection &c : qAsConst(m_imageConnections)) disconnect(c);
    m_imageConnections.clear();
    m_canvas = nullptr;
    if (m_node) m_node->removeEventFilter(this);
    m_node = nullptr;
    rebuild();
}

void IsPropertiesDock::slotNodeActivated(KisNodeSP node)
{
    if (node == m_node && m_content) {
        slotRequestRefresh();
        return;
    }
    slotCommitFilterChange();
    const QString oldKey = m_content ? layoutKey(m_node) : QString();
    if (m_node) m_node->removeEventFilter(this);
    m_node = node;
    if (m_node) m_node->installEventFilter(this);
    if (!oldKey.isEmpty() && oldKey == layoutKey(m_node)) {
        // same kind of layer: keep the widgets (no flicker, no scroll
        // jump) and just read the new layer's values
        slotRefreshValues();
        return;
    }
    rebuild();
}

void IsPropertiesDock::slotRequestRefresh()
{
    // a hidden panel catches up in showEvent; the layer readouts need exact
    // bounds, which scan pixels, so skip them while nobody can see them
    if (isVisible()) m_refreshTimer.start();
}

void IsPropertiesDock::showEvent(QShowEvent *event)
{
    QDockWidget::showEvent(event);
    m_refreshTimer.start();
}

void IsPropertiesDock::triggerAction(const QString &name)
{
    KisViewManager *v = view();
    if (!v || !v->actionManager()) return;
    if (KisAction *a = v->actionManager()->actionByName(name)) a->trigger();
}

void IsPropertiesDock::setHeader(const QString &icon, const QString &title)
{
    m_headerIcon->setIcon(IsPanel::icon(icon, this));
    m_headerIcon->setChecked(true);
    m_headerIcon->setEnabled(true);
    m_headerIcon->setToolTip(QString());
    m_headerMask->setVisible(false);
    m_headerTitle->setText(title);
}

void IsPropertiesDock::setAdjustmentHeader(const QString &icon, const QString &title, bool maskActive)
{
    m_headerIcon->setIcon(IsPanel::icon(icon, this));
    m_headerIcon->setChecked(!maskActive);
    m_headerIcon->setToolTip(i18n("Adjustment settings"));
    m_headerMask->setVisible(true);
    m_headerMask->setChecked(maskActive);
    m_headerTitle->setText(maskActive ? i18n("Masks") : title);
}

bool IsPropertiesDock::adjustmentMaskActive() const
{
    // a new adjustment layer targets its mask in the Layers panel but, as
    // in PS, Properties shows its settings until a thumbnail is clicked
    return m_node && dynamic_cast<const KisAdjustmentLayer *>(m_node.data()) &&
        m_node->property("imagestudioMaskActive").toBool() &&
        !m_node->property("imagestudioShowSettings").toBool();
}

void IsPropertiesDock::setAdjustmentMaskActive(bool on)
{
    if (!m_node || !dynamic_cast<KisAdjustmentLayer *>(m_node.data())) {
        // not an adjustment layer: the icon only shows what this is
        m_headerIcon->setChecked(true);
        return;
    }
    if (adjustmentMaskActive() == on) {
        rebuild();
        return;
    }
    slotCommitFilterChange();
    m_node->setProperty("imagestudioShowSettings", false);
    // same flag the Layers panel sets when its mask thumbnail is clicked;
    // nodeChanged() repaints the row's frame. The event filter rebuilds.
    m_node->setProperty("imagestudioMaskActive", on);
    Q_EMIT KisLayerMaskEditing::Notifier::instance()->sigEditTargetChanged();
    if (KisImageSP image = m_node->image().toStrongRef()) {
        image->nodeChanged(m_node.data());
    }
    QTimer::singleShot(0, this, [this]() { rebuild(); });
}

bool IsPropertiesDock::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::DynamicPropertyChange && m_node && watched == m_node.data()) {
        QDynamicPropertyChangeEvent *e = static_cast<QDynamicPropertyChangeEvent *>(event);
        if (e->propertyName() == "imagestudioMaskActive" || e->propertyName() == "imagestudioShowSettings") {
            slotCommitFilterChange();
            QTimer::singleShot(0, this, [this]() { rebuild(); });
        }
    }
    return QDockWidget::eventFilter(watched, event);
}

// --------------------------------------------------------------- build

void IsPropertiesDock::rebuild()
{
    m_updating = true;
    m_filterWidget = nullptr;
    m_w = m_h = m_x = m_y = nullptr;
    m_canvasW = m_canvasH = nullptr;
    m_link = nullptr;
    m_angle = nullptr;
    m_resetTransform = nullptr;
    m_boundsGeneration++;
    m_mode = m_depth = nullptr;
    m_resolution = nullptr;
    m_alignButtons.clear();
    m_type = nullptr;
    m_typeLayer = false;
    m_shape = nullptr;
    m_shapeLayer = false;

    if (m_bottom) {
        m_bottom->deleteLater();
        m_bottom = nullptr;
    }

    KisImageSP image = m_canvas ? m_canvas->image().toStrongRef() : KisImageSP();
    if (!image) m_context = NoImage;
    else if (!m_node || m_node == image->root()) m_context = Document;
    else if (dynamic_cast<KisAdjustmentLayer *>(m_node.data()) || dynamic_cast<KisFilterMask *>(m_node.data())) m_context = Adjustment;
    else if (dynamic_cast<KisMask *>(m_node.data())) m_context = Mask;
    else m_context = Layer;

    bool fillsHeight = false;
    QWidget *content = new QWidget();
    QVBoxLayout *v = new QVBoxLayout(content);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);

    switch (m_context) {
    case NoImage:
        setHeader("doc", i18n("No Properties"));
        break;
    case Document:
        setHeader("doc", i18n("Document"));
        v->addWidget(buildDocument(content));
        break;
    case Layer: {
        QString title = i18n("Pixel Layer");
        m_typeLayer = KisTypeLayerUtils::isTypeLayer(m_node);
        if (m_typeLayer) {
            setHeader("type", i18n("Type Layer"));
            v->addWidget(buildLayer(content));
            break;
        }
        m_shapeLayer = KisShapeLayerUtils::isShapeLayer(m_node);
        if (m_shapeLayer) {
            // ImageStudio: like the classic editor's Live Shape Properties
            setHeader("shape", KisShapeLayerUtils::isLiveShape(m_node) ? i18n("Live Shape Properties")
                                                                       : i18n("Shape Properties"));
            v->addWidget(buildLayer(content));
            break;
        }
        if (IsArtboards::asArtboard(m_node)) {
            setHeader("pix", i18n("Artboard"));
            v->addWidget(buildArtboard(content));
            break;
        }
        if (IsArtboards::asFrame(m_node)) title = i18n("Frame");
        else if (dynamic_cast<KisGroupLayer *>(m_node.data())) title = i18n("Group");
        else if (m_node->inherits("KisShapeLayer")) title = i18n("Shape Layer");
        else if (m_node->inherits("KisGeneratorLayer")) title = i18n("Fill Layer");
        else if (m_node->inherits("KisEmbeddedObjectLayer")) title = i18n("Embedded Object");
        else if (m_node->inherits("KisFileLayer")) title = i18n("Linked Embedded Object");
        setHeader("pix", title);
        v->addWidget(buildLayer(content));
        break;
    }
    case Adjustment:
        if (adjustmentMaskActive()) {
            // the adjustment layer's mask (its own selection), as in PS
            KisNodeFilterInterface *fi = dynamic_cast<KisNodeFilterInterface *>(m_node.data());
            const QString id = fi && fi->filter() ? fi->filter()->name() : QString();
            setAdjustmentHeader(IsPanel::adjustmentIconName(id), IsPanel::adjustmentTitle(id), true);
            v->addWidget(buildMask(content, true));
        } else {
            QWidget *adj = buildAdjustment(content);
            // settings that grow with the panel (the Curves graph) take the
            // whole height, so they fit the panel like PS instead of
            // running past it into the scroll area
            const bool fills = m_filterWidget && (m_filterWidget->sizePolicy().verticalPolicy() & QSizePolicy::ExpandFlag);
            v->addWidget(adj, fills ? 1 : 0);
            if (fills) fillsHeight = true;
        }
        break;
    case Mask:
        setHeader("mask", i18n("Masks"));
        v->addWidget(buildMask(content));
        break;
    }
    if (!fillsHeight) v->addStretch(1);

    m_scroll->setWidget(content); // deletes the previous content
    m_content = content;
    m_header->setVisible(m_context != NoImage);
    m_updating = false;
    slotRefreshValues();
}

QWidget *IsPropertiesDock::section(QWidget *parent, const QString &key, const QString &title, QWidget *body,
                                   QWidget *headerExtra)
{
    QWidget *w = new QWidget(parent);
    QVBoxLayout *v = new QVBoxLayout(w);
    v->setContentsMargins(10, 12, 10, 14);
    v->setSpacing(12);
    SectionHeader *h = new SectionHeader(title, w);
    const QString cfgKey = QStringLiteral("ImageStudioProperties/Collapsed_") + key;
    const bool collapsed = KisConfig(true).readEntry<bool>(cfgKey, false);
    h->setChecked(collapsed);
    h->setArrowType(collapsed ? Qt::RightArrow : Qt::DownArrow);
    body->setParent(w);
    body->setVisible(!collapsed);
    if (headerExtra) {
        // a button on the title row, at its right (Transform's Reset Transform)
        QHBoxLayout *hr = new QHBoxLayout();
        hr->setContentsMargins(0, 0, 0, 0);
        hr->setSpacing(0);
        hr->addWidget(h, 1);
        headerExtra->setParent(w);
        hr->addWidget(headerExtra, 0, Qt::AlignVCenter);
        v->addLayout(hr);
    } else {
        v->addWidget(h);
    }
    v->addWidget(body);
    connect(h, &QToolButton::toggled, w, [h, body, cfgKey](bool c) {
        body->setVisible(!c);
        h->setArrowType(c ? Qt::RightArrow : Qt::DownArrow);
        KisConfig(false).writeEntry<bool>(cfgKey, c);
    });

    QWidget *wrap = new QWidget(parent);
    QVBoxLayout *wv = new QVBoxLayout(wrap);
    wv->setContentsMargins(0, 0, 0, 0);
    wv->setSpacing(0);
    wv->addWidget(w);
    wv->addWidget(hline(wrap));
    return wrap;
}

QToolButton *IsPropertiesDock::barButton(QWidget *parent, const QString &icon, const QString &tip)
{
    return iconButton(parent, icon, tip, 20);
}

QWidget *IsPropertiesDock::bottomBar(QWidget *parent, const QList<QToolButton *> &buttons)
{
    QWidget *bar = new QWidget(parent);
    QVBoxLayout *v = new QVBoxLayout(bar);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);
    v->addWidget(hline(bar));
    QHBoxLayout *h = new QHBoxLayout();
    h->setContentsMargins(14, 6, 14, 6);
    h->setSpacing(12);
    h->addStretch(1);
    for (QToolButton *b : buttons) {
        b->setParent(bar);
        h->addWidget(b);
    }
    v->addLayout(h);
    return bar;
}

// ------------------------------------------------------------ document

QWidget *IsPropertiesDock::buildArtboard(QWidget *parent)
{
    KisGroupLayerSP artboard = IsArtboards::asArtboard(m_node);
    QWidget *body = new QWidget();
    QGridLayout *g = new QGridLayout(body);
    g->setContentsMargins(0, 0, 0, 0);
    g->setHorizontalSpacing(6);
    g->setVerticalSpacing(10);
    if (!artboard) return section(parent, "artboard", i18n("Artboard"), body);

    const KisArtboardInfo info = artboard->artboardInfo();
    QSpinBox *w = pxField(body), *h = pxField(body), *x = pxField(body), *y = pxField(body);
    w->setMinimum(1);
    h->setMinimum(1);
    w->setValue(info.rect.width());
    h->setValue(info.rect.height());
    x->setValue(info.rect.x());
    y->setValue(info.rect.y());
    g->addWidget(fieldLabel("W", body), 0, 0);
    g->addWidget(w, 0, 1);
    g->addWidget(fieldLabel("X", body), 0, 2);
    g->addWidget(x, 0, 3);
    g->addWidget(fieldLabel("H", body), 1, 0);
    g->addWidget(h, 1, 1);
    g->addWidget(fieldLabel("Y", body), 1, 2);
    g->addWidget(y, 1, 3);
    g->setColumnStretch(4, 1);

    g->addWidget(new QLabel(i18n("Set Artboard to Preset:"), body), 2, 0, 1, 5);
    QComboBox *preset = new QComboBox(body);
    Q_FOREACH (const IsArtboards::Preset &p, IsArtboards::presets()) preset->addItem(p.name);
    preset->setCurrentIndex(IsArtboards::presetIndex(info.rect.size()));
    g->addWidget(preset, 3, 0, 1, 5);

    g->addWidget(new QLabel(i18n("Artboard Background Color:"), body), 4, 0, 1, 5);
    QComboBox *bg = new QComboBox(body);
    bg->addItems({i18n("White"), i18n("Black"), i18n("Transparent"), i18n("Other...")});
    bg->setCurrentIndex(int(info.backgroundType) - 1);
    QToolButton *swatch = new QToolButton(body);
    swatch->setFixedSize(26, 22);
    auto paintSwatch = [swatch](const KisArtboardInfo &i) {
        const QColor c = i.backgroundColor();
        swatch->setStyleSheet(c.isValid() ? QStringLiteral("background:%1;border:1px solid #222;").arg(c.name())
                                          : QStringLiteral("background:transparent;border:1px dashed #888;"));
    };
    paintSwatch(info);
    g->addWidget(bg, 5, 0, 1, 3);
    g->addWidget(swatch, 5, 3, Qt::AlignLeft);

    KisWeakSharedPtr<KisGroupLayer> weak(artboard);
    auto apply = [this, weak](std::function<void(KisArtboardInfo &)> edit) {
        KisGroupLayerSP ab(weak);
        if (!ab || m_updating || !view()) return;
        KisArtboardInfo i = ab->artboardInfo();
        edit(i);
        IsArtboards::changeArtboard(view(), ab, i);
    };
    auto presetNameFor = [](const QSize &size) {
        const int i = IsArtboards::presetIndex(size);
        return i > 0 ? IsArtboards::presets().value(i).name : QString();
    };
    connect(w, QOverload<int>::of(&QSpinBox::valueChanged), this, [apply, presetNameFor](int v) {
        apply([&](KisArtboardInfo &i) { i.rect.setWidth(v); i.presetName = presetNameFor(i.rect.size()); });
    });
    connect(h, QOverload<int>::of(&QSpinBox::valueChanged), this, [apply, presetNameFor](int v) {
        apply([&](KisArtboardInfo &i) { i.rect.setHeight(v); i.presetName = presetNameFor(i.rect.size()); });
    });
    connect(x, QOverload<int>::of(&QSpinBox::valueChanged), this, [this, weak](int v) {
        KisGroupLayerSP ab(weak);
        if (ab && !m_updating && view()) IsArtboards::moveArtboard(view(), ab, QPoint(v - ab->artboardInfo().rect.x(), 0));
    });
    connect(y, QOverload<int>::of(&QSpinBox::valueChanged), this, [this, weak](int v) {
        KisGroupLayerSP ab(weak);
        if (ab && !m_updating && view()) IsArtboards::moveArtboard(view(), ab, QPoint(0, v - ab->artboardInfo().rect.y()));
    });
    connect(preset, QOverload<int>::of(&QComboBox::activated), this, [apply](int index) {
        const IsArtboards::Preset p = IsArtboards::presets().value(index);
        if (p.width <= 0) return;
        apply([&](KisArtboardInfo &i) { i.rect.setSize(QSize(p.width, p.height)); i.presetName = p.name; });
    });
    auto pickOther = [this, apply, paintSwatch, weak]() {
        KisGroupLayerSP ab(weak);
        if (!ab) return;
        const QColor c = QColorDialog::getColor(ab->artboardInfo().color, this, i18n("Artboard Background Color"));
        if (!c.isValid()) return;
        apply([&](KisArtboardInfo &i) { i.backgroundType = KisArtboardInfo::Other; i.color = c; });
        KisArtboardInfo shown = ab->artboardInfo();
        shown.backgroundType = KisArtboardInfo::Other;
        shown.color = c;
        paintSwatch(shown);
    };
    connect(bg, QOverload<int>::of(&QComboBox::activated), this, [apply, pickOther, paintSwatch, weak](int index) {
        if (index == 3) {
            pickOther();
            return;
        }
        const KisArtboardInfo::BackgroundType type = KisArtboardInfo::BackgroundType(index + 1);
        apply([&](KisArtboardInfo &i) { i.backgroundType = type; });
        KisGroupLayerSP ab(weak);
        if (ab) {
            KisArtboardInfo shown = ab->artboardInfo();
            shown.backgroundType = type;
            paintSwatch(shown);
        }
    });
    connect(swatch, &QToolButton::clicked, this, pickOther);

    return section(parent, "artboard", i18n("Artboard"), body);
}

QWidget *IsPropertiesDock::buildDocument(QWidget *parent)
{
    QWidget *box = new QWidget(parent);
    QVBoxLayout *v = new QVBoxLayout(box);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);

    // Canvas
    {
        QWidget *body = new QWidget();
        QGridLayout *g = new QGridLayout(body);
        g->setContentsMargins(0, 0, 0, 0);
        g->setHorizontalSpacing(6);
        g->setVerticalSpacing(12);
        QToolButton *link = iconButton(body, "link", i18n("Canvas size is not linked"), 24);
        link->setEnabled(false);
        m_canvasW = pxField(body);
        m_canvasH = pxField(body);
        m_canvasW->setMinimum(1);
        m_canvasH->setMinimum(1);
        QSpinBox *x = pxField(body), *y = pxField(body);
        x->setEnabled(false);
        y->setEnabled(false);
        g->addWidget(link, 0, 0, 2, 1, Qt::AlignVCenter);
        g->addWidget(fieldLabel("W", body), 0, 1);
        g->addWidget(m_canvasW, 0, 2);
        g->addWidget(fieldLabel("X", body), 0, 3);
        g->addWidget(x, 0, 4);
        g->addWidget(fieldLabel("H", body), 1, 1);
        g->addWidget(m_canvasH, 1, 2);
        g->addWidget(fieldLabel("Y", body), 1, 3);
        g->addWidget(y, 1, 4);
        g->setColumnStretch(5, 1);

        m_resolution = new QLabel(body);
        g->addWidget(m_resolution, 2, 1, 1, 5);

        m_mode = new QComboBox(body);
        m_mode->addItems({i18n("Bitmap"), i18n("Grayscale"), i18n("RGB Color"), i18n("CMYK Color"), i18n("Lab Color")});
        m_depth = new QComboBox(body);
        m_depth->addItems({i18n("8 Bits/Channel"), i18n("16 Bits/Channel"), i18n("32 Bits/Channel")});
        g->addWidget(new QLabel(i18n("Mode:"), body), 3, 1, 1, 1);
        g->addWidget(m_mode, 3, 2, 1, 3);
        g->addWidget(m_depth, 4, 2, 1, 3);

        connect(m_canvasW, SIGNAL(valueChanged(int)), SLOT(slotCanvasSizeEdited()));
        connect(m_canvasH, SIGNAL(valueChanged(int)), SLOT(slotCanvasSizeEdited()));
        // Changing the mode or depth opens the colour space conversion
        // dialog, which does the conversion with undo.
        connect(m_mode, QOverload<int>::of(&QComboBox::activated), this, [this]() {
            if (!m_updating) triggerAction("imagecolorspaceconversion");
            slotRequestRefresh();
        });
        connect(m_depth, QOverload<int>::of(&QComboBox::activated), this, [this]() {
            if (!m_updating) triggerAction("imagecolorspaceconversion");
            slotRequestRefresh();
        });
        v->addWidget(section(box, "canvas", i18n("Canvas"), body));
    }

    // Rulers & Grids
    {
        QWidget *body = new QWidget();
        QGridLayout *g = new QGridLayout(body);
        g->setContentsMargins(0, 0, 0, 0);
        g->setVerticalSpacing(8);
        QComboBox *units = new QComboBox(body);
        const QStringList names = {i18n("Pixels"), i18n("Inches"), i18n("Centimeters"), i18n("Millimeters"),
                                   i18n("Points"), i18n("Picas")};
        const KoUnit::Type types[] = {KoUnit::Pixel, KoUnit::Inch, KoUnit::Centimeter, KoUnit::Millimeter,
                                      KoUnit::Point, KoUnit::Pica};
        units->addItems(names);
        KisViewManager *vm = view();
        if (vm && vm->document()) {
            const KoUnit::Type cur = vm->document()->unit().type();
            for (int i = 0; i < 6; i++) if (types[i] == cur) units->setCurrentIndex(i);
        }
        connect(units, QOverload<int>::of(&QComboBox::activated), this, [this](int i) {
            const KoUnit::Type t[] = {KoUnit::Pixel, KoUnit::Inch, KoUnit::Centimeter, KoUnit::Millimeter,
                                      KoUnit::Point, KoUnit::Pica};
            KisViewManager *vm = view();
            if (vm && vm->document() && i >= 0 && i < 6) vm->document()->setUnit(KoUnit(t[i]));
        });
        QCheckBox *rulers = new QCheckBox(i18n("Rulers"), body);
        QCheckBox *grid = new QCheckBox(i18n("Grid"), body);
        KisViewManager *v2 = view();
        if (v2 && v2->actionManager()) {
            if (KisAction *a = v2->actionManager()->actionByName("view_ruler")) rulers->setChecked(a->isChecked());
            if (KisAction *a = v2->actionManager()->actionByName("view_grid")) grid->setChecked(a->isChecked());
        }
        connect(rulers, &QCheckBox::clicked, this, [this]() { triggerAction("view_ruler"); });
        connect(grid, &QCheckBox::clicked, this, [this]() { triggerAction("view_grid"); });
        g->addWidget(units, 0, 0);
        g->addWidget(rulers, 0, 1);
        g->addWidget(grid, 1, 1);
        g->setColumnStretch(2, 1);
        v->addWidget(section(box, "rulers", i18n("Rulers & Grids"), body));
    }

    // Guides
    {
        QWidget *body = new QWidget();
        QHBoxLayout *h = new QHBoxLayout(body);
        h->setContentsMargins(0, 0, 0, 0);
        QCheckBox *show = new QCheckBox(i18n("Show Guides"), body);
        KisViewManager *v2 = view();
        if (v2 && v2->actionManager()) {
            if (KisAction *a = v2->actionManager()->actionByName("view_show_guides")) show->setChecked(a->isChecked());
        }
        connect(show, &QCheckBox::clicked, this, [this]() { triggerAction("view_show_guides"); });
        h->addWidget(show);
        h->addStretch(1);
        v->addWidget(section(box, "guides", i18n("Guides"), body));
    }

    // Quick Actions
    {
        QWidget *body = new QWidget();
        QVBoxLayout *q = new QVBoxLayout(body);
        q->setContentsMargins(0, 0, 0, 0);
        q->setSpacing(10);
        QPushButton *trim = new QPushButton(i18n("Trim..."), body);
        trim->setEnabled(false);
        QPushButton *rot = new QPushButton(i18n("Image Rotation..."), body);
        connect(rot, &QPushButton::clicked, this, [this]() { triggerAction("rotateimage"); });
        for (QPushButton *b : {trim, rot}) {
            b->setFixedSize(280, 33);
            q->addWidget(b, 0, Qt::AlignLeft);
        }
        v->addWidget(section(box, "docquick", i18n("Quick Actions"), body));
    }
    return box;
}

void IsPropertiesDock::slotCanvasSizeEdited()
{
    if (m_updating || !m_canvasW || !m_canvasH) return;
    KisImageSP image = m_canvas ? m_canvas->image().toStrongRef() : KisImageSP();
    if (!image) return;
    const QRect r(0, 0, m_canvasW->value(), m_canvasH->value());
    if (r.size() == image->bounds().size()) return;
    // Photoshop's Properties canvas fields change the canvas size,
    // anchored at the top left.
    image->resizeImage(r);
}

// --------------------------------------------------------------- layer

KisNodeList IsPropertiesDock::targetNodes() const
{
    KisViewManager *v = view();
    KisNodeList nodes;
    if (v && v->nodeManager()) nodes = v->nodeManager()->selectedNodes();
    if (nodes.isEmpty() && m_node) nodes << m_node;
    return nodes;
}

QWidget *IsPropertiesDock::buildLayer(QWidget *parent)
{
    QWidget *box = new QWidget(parent);
    QVBoxLayout *v = new QVBoxLayout(box);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);

    // Transform: positions measured from Photoshop's panel (pixels from
    // the panel's left edge; the section body starts 10px in).
    {
        QWidget *body = new QWidget();
        body->setMinimumWidth(290);
        const int ox = -10;
        const bool object = dynamic_cast<KisEmbeddedObjectLayer *>(m_node.data()) != nullptr;
        if (object) {
            // the classic editor's Embedded Object layout: W/H read-only text
            // (size changes go through Free Transform), X/Y fields beneath,
            // the angle row, no link and no flip buttons
            body->setFixedHeight(104);
            QLabel *lw = fieldLabel("W:", body); lw->move(0, 0);
            QLabel *lh = fieldLabel("H:", body); lh->move(126, 0);
            QLabel *lx = fieldLabel("X:", body); lx->move(0, 34);
            QLabel *ly = fieldLabel("Y:", body); ly->move(126, 34);
            m_w = pxField(body); m_w->move(24, 0);
            m_h = pxField(body); m_h->move(150, 0);
            m_x = pxField(body); m_x->move(24, 34);
            m_y = pxField(body); m_y->move(150, 34);
            for (QSpinBox *t : {m_w, m_h}) {
                t->setReadOnly(true);
                t->setFrame(false);
                t->setFocusPolicy(Qt::NoFocus);
                t->setAttribute(Qt::WA_TransparentForMouseEvents);
                QPalette pal = t->palette();
                pal.setColor(QPalette::Base, Qt::transparent);
                t->setPalette(pal);
            }
            QLabel *angIcon = new QLabel(body);
            angIcon->setPixmap(IsPanel::icon("ang", this).pixmap(20, 20));
            angIcon->setGeometry(0, 79, 20, 20);
            angIcon->setToolTip(i18n("Angle of rotation"));
            m_angle = new IsAngleField(body, [this](qreal deg) { applyAngle(deg); });
            m_angle->move(24, 76);
        } else {
            body->setFixedHeight(110);
            m_link = iconButton(body, "link", i18n("Link width and height"), 24);
            m_link->setCheckable(true);
            m_link->setChecked(KisConfig(true).readEntry<bool>("ImageStudioProperties/LinkWH", false));
            m_link->setGeometry(ox + 14, 19, 30, 30);
            connect(m_link, &QToolButton::toggled, this, [](bool on) {
                KisConfig(false).writeEntry<bool>("ImageStudioProperties/LinkWH", on);
            });

            QLabel *lw = fieldLabel("W", body); lw->move(ox + 58, 0);
            QLabel *lh = fieldLabel("H", body); lh->move(ox + 58, 38);
            QLabel *lx = fieldLabel("X", body); lx->move(ox + 184, 0);
            QLabel *ly = fieldLabel("Y", body); ly->move(ox + 184, 38);
            m_w = pxField(body); m_w->move(ox + 85, 0);
            m_h = pxField(body); m_h->move(ox + 85, 38);
            m_x = pxField(body); m_x->move(ox + 210, 0);
            m_y = pxField(body); m_y->move(ox + 210, 38);

            QLabel *angIcon = new QLabel(body);
            angIcon->setPixmap(IsPanel::icon("ang", this).pixmap(20, 20));
            angIcon->setGeometry(ox + 55, 86, 20, 20);
            angIcon->setToolTip(i18n("Angle of rotation"));

            m_angle = new IsAngleField(body, [this](qreal deg) { applyAngle(deg); });
            m_angle->move(ox + 85, 83);

            QToolButton *fh = iconButton(body, "fliph", i18n("Flip Horizontal"), 24);
            QToolButton *fv = iconButton(body, "flipv", i18n("Flip Vertical"), 24);
            fh->setGeometry(ox + 213, 82, 30, 30);
            fv->setGeometry(ox + 256, 82, 30, 30);
            connect(fh, &QToolButton::clicked, this, [this]() { triggerAction("mirrorNodeX"); });
            connect(fv, &QToolButton::clicked, this, [this]() { triggerAction("mirrorNodeY"); });
        }
        m_w->setMinimum(1);
        m_h->setMinimum(1);

        connect(m_w, SIGNAL(valueChanged(int)), SLOT(slotTransformEdited()));
        connect(m_h, SIGNAL(valueChanged(int)), SLOT(slotTransformEdited()));
        connect(m_x, SIGNAL(valueChanged(int)), SLOT(slotTransformEdited()));
        connect(m_y, SIGNAL(valueChanged(int)), SLOT(slotTransformEdited()));

        // the classic editor shows Reset Transform on the Transform title row
        // of an Embedded Object (pixel layers keep no transform to reset)
        QToolButton *reset = nullptr;
        if (dynamic_cast<KisEmbeddedObjectLayer *>(m_node.data())) {
            reset = iconButton(nullptr, "resettf", i18n("Reset Transform"), 20);
            reset->setFixedSize(28, 24);
            connect(reset, &QToolButton::clicked, this, [this]() { resetObjectTransform(); });
            m_resetTransform = reset;
        }
        v->addWidget(section(box, "transform", i18n("Transform"), body, reset));
    }

    if (KisFileLayer *fileLayer = dynamic_cast<KisFileLayer *>(m_node.data())) {
        // ImageStudio: the classic editor's smart object rows: where the
        // contents are, and Edit Contents / Convert / Embed buttons
        KisEmbeddedObjectLayer *object = dynamic_cast<KisEmbeddedObjectLayer *>(fileLayer);
        QWidget *body = new QWidget(box);
        QVBoxLayout *bv = new QVBoxLayout(body);
        bv->setContentsMargins(10, 10, 10, 12);
        bv->setSpacing(8);
        // the classic editor: the contents' file name as plain text, the
        // layer comp list (greyed: no layer comps yet), then the buttons
        // stacked and centred
        QLabel *where = new QLabel(body);
        where->setTextInteractionFlags(Qt::TextSelectableByMouse);
        if (object) {
            where->setText(object->contentsFileName());
        } else {
            where->setText(fileLayer->path());
        }
        where->setToolTip(where->text());
        bv->addWidget(where);
        QComboBox *comps = new QComboBox(body);
        comps->addItem(i18n("Don't Apply Layer Comp"));
        comps->setEnabled(false);
        bv->addWidget(comps);
        bv->addSpacing(6);

        auto addButton = [this, body, bv](const QString &text, const QString &actionName) {
            QPushButton *b = new QPushButton(text, body);
            b->setFixedWidth(150);
            if (actionName.isEmpty()) {
                b->setEnabled(false);
                b->setToolTip(i18n("Not available yet"));
            } else {
                connect(b, &QPushButton::clicked, this, [this, actionName]() { triggerAction(actionName); });
            }
            bv->addWidget(b, 0, Qt::AlignHCenter);
        };
        if (object) {
            addButton(i18n("Edit Contents"), QStringLiteral("is_edit_embedded_contents"));
            addButton(i18n("Convert to Linked..."), QString());
            addButton(i18n("Convert to Layers"), QStringLiteral("is_embedded_convert_to_layers"));
        } else {
            addButton(i18n("Edit Contents"), QString());
            addButton(i18n("Embed"), QString());
            addButton(i18n("Convert to Layers"), QString());
        }
        v->addWidget(body);
        v->addWidget(hline(box));
    }

    if (m_typeLayer) {
        // ImageStudio: a type layer's sections, in the classic editor's order
        m_type = new IsTypeProperties(view(), box);
        v->addWidget(section(box, "character", i18n("Character"), m_type->characterBody()));
        v->addWidget(section(box, "typeoptions", i18n("Type Options"), m_type->typeOptionsBody()));
        v->addWidget(section(box, "paragraph", i18n("Paragraph"), m_type->paragraphBody()));
        v->addWidget(section(box, "texttoshape", i18n("Text to Shape"), m_type->textToShapeBody()));
        return box;
    }

    if (m_shapeLayer) {
        // ImageStudio: a shape layer's appearance, corners and path operations
        m_shape = new IsShapeProperties(view(), box);
        v->addWidget(section(box, "shapeappearance", i18n("Appearance"), m_shape->appearanceBody()));
        if (QWidget *corners = m_shape->cornersBody()) {
            v->addWidget(section(box, "shapecorners", i18n("Corners"), corners));
        }
        v->addWidget(section(box, "shapepathops", i18n("Path Operations"), m_shape->pathOperationsBody()));
    }

    // Align and Distribute
    {
        QWidget *body = new QWidget();
        body->setFixedHeight(96);
        const int ox = -10;
        QLabel *al = new QLabel(i18n("Align:"), body);
        al->move(0, 0);
        const char *icons[6] = {"al1", "al2", "al3", "al4", "al5", "al6"};
        const QString tips[6] = {i18n("Align left edges"), i18n("Align horizontal centers"), i18n("Align right edges"),
                                 i18n("Align top edges"), i18n("Align vertical centers"), i18n("Align bottom edges")};
        const int xs[6] = {17, 61, 104, 175, 217, 260};
        for (int i = 0; i < 6; i++) {
            QToolButton *b = iconButton(body, icons[i], tips[i], 22);
            b->setGeometry(ox + xs[i] - 4, 28, 30, 30);
            connect(b, &QToolButton::clicked, this, [this, i]() { align(i); });
            m_alignButtons << b;
        }
        QToolButton *more = iconButton(body, "dots", i18n("Distribute"), 20);
        more->setGeometry(ox + 255, 66, 30, 26);
        more->setPopupMode(QToolButton::InstantPopup);
        more->setStyleSheet("QToolButton::menu-indicator { image: none; width: 0; }");
        QMenu *dm = new QMenu(more);
        const QString dtips[6] = {i18n("Distribute left edges"), i18n("Distribute horizontal centers"), i18n("Distribute right edges"),
                                  i18n("Distribute top edges"), i18n("Distribute vertical centers"), i18n("Distribute bottom edges")};
        for (int i = 0; i < 6; i++) {
            QAction *a = dm->addAction(IsPanel::icon(icons[i], this), dtips[i]);
            connect(a, &QAction::triggered, this, [this, i]() { distribute(i); });
        }
        more->setMenu(dm);
        m_alignButtons << more;
        v->addWidget(section(box, "align", i18n("Align and Distribute"), body));
    }

    // Quick Actions: these need subject detection, which the engine
    // does not have yet, so they are shown but disabled.
    {
        QWidget *body = new QWidget();
        QVBoxLayout *q = new QVBoxLayout(body);
        q->setContentsMargins(0, 0, 0, 0);
        q->setSpacing(10);
        QPushButton *rb = new QPushButton(i18n("Remove Background"), body);
        QPushButton *ss = new QPushButton(i18n("Select Subject"), body);
        for (QPushButton *b : {rb, ss}) {
            b->setFixedSize(280, 33);
            b->setEnabled(false);
            q->addWidget(b, 0, Qt::AlignLeft);
        }
        QLabel *more = new QLabel(QStringLiteral("<u>%1</u>").arg(i18n("View More")), body);
        more->setEnabled(false);
        more->setFixedWidth(280);
        more->setAlignment(Qt::AlignCenter);
        q->addWidget(more, 0, Qt::AlignLeft);
        v->addWidget(section(box, "quick", i18n("Quick Actions"), body));
    }
    return box;
}

void IsPropertiesDock::slotTransformEdited()
{
    if (m_updating || !m_w) return;
    QSpinBox *src = qobject_cast<QSpinBox *>(sender());
    const KisNodeList nodes = targetNodes();
    const QRect old = IsPanel::nodesBounds(nodes);
    if (old.isEmpty()) {
        slotRequestRefresh();
        return;
    }
    int w = m_w->value(), h = m_h->value();
    if (m_link && m_link->isChecked()) {
        m_updating = true;
        if (src == m_w) {
            h = qMax(1, qRound(qreal(w) * old.height() / old.width()));
            m_h->setValue(h);
        } else if (src == m_h) {
            w = qMax(1, qRound(qreal(h) * old.width() / old.height()));
            m_w->setValue(w);
        }
        m_updating = false;
    }
    const QRect target(m_x->value(), m_y->value(), w, h);
    IsPanel::setNodesBounds(view(), nodes, old, target);
    slotRequestRefresh();
}

void IsPropertiesDock::applyAngle(qreal deg)
{
    if (m_updating) return;
    KisImageSP image = m_canvas ? m_canvas->image().toStrongRef() : KisImageSP();
    if (!image) return;
    if (KisEmbeddedObjectLayer *object = dynamic_cast<KisEmbeddedObjectLayer *>(m_node.data())) {
        // an Embedded Object keeps its angle: the field sets it
        if (KUndo2Command *cmd = object->createSetAngleCommand(deg)) {
            KisProcessingApplicator::runSingleCommandStroke(image, cmd);
        }
        slotRequestRefresh();
        return;
    }
    // Like Photoshop, a pixel layer does not remember its angle: the
    // value rotates the layer and the field returns to 0.
    if (m_angle) m_angle->setValue(0.0);
    if (!qFuzzyIsNull(deg)) IsPanel::rotateNodes(view(), targetNodes(), deg);
    slotRequestRefresh();
}

void IsPropertiesDock::resetObjectTransform()
{
    KisImageSP image = m_canvas ? m_canvas->image().toStrongRef() : KisImageSP();
    KisEmbeddedObjectLayer *object = dynamic_cast<KisEmbeddedObjectLayer *>(m_node.data());
    if (!image || !object) return;
    if (KUndo2Command *cmd = object->createResetTransformCommand()) {
        KisProcessingApplicator::runSingleCommandStroke(image, cmd);
    }
    slotRequestRefresh();
}

static QRect alignReference(KisViewManager *v, const KisNodeList &nodes, bool *enabled)
{
    KisImageSP image = v ? v->image().toStrongRef() : KisImageSP();
    *enabled = false;
    if (!image) return QRect();
    if (image->globalSelection()) {
        const QRect r = image->globalSelection()->selectedExactRect();
        if (!r.isEmpty()) {
            *enabled = true;
            return r;
        }
    }
    if (nodes.size() > 1) {
        *enabled = true;
        return IsPanel::nodesBounds(nodes);
    }
    return QRect();
}

void IsPropertiesDock::align(int mode)
{
    const KisNodeList nodes = targetNodes();
    bool enabled = false;
    const QRect ref = alignReference(view(), nodes, &enabled);
    if (!enabled) return;
    for (const KisNodeSP &n : nodes) {
        const QRect b = n->exactBounds();
        if (b.isEmpty()) continue;
        int dx = 0, dy = 0;
        switch (mode) {
        case 0: dx = ref.left() - b.left(); break;
        case 1: dx = ref.center().x() - b.center().x(); break;
        case 2: dx = ref.right() - b.right(); break;
        case 3: dy = ref.top() - b.top(); break;
        case 4: dy = ref.center().y() - b.center().y(); break;
        case 5: dy = ref.bottom() - b.bottom(); break;
        }
        IsPanel::translateNodes(view(), KisNodeList() << n, dx, dy, i18n("Align"));
    }
    slotRequestRefresh();
}

void IsPropertiesDock::distribute(int mode)
{
    KisNodeList nodes = targetNodes();
    if (nodes.size() < 3) return;
    auto key = [mode](const KisNodeSP &n) -> qreal {
        const QRect b = n->exactBounds();
        switch (mode) {
        case 0: return b.left();
        case 1: return b.center().x();
        case 2: return b.right();
        case 3: return b.top();
        case 4: return b.center().y();
        default: return b.bottom();
        }
    };
    std::sort(nodes.begin(), nodes.end(), [&key](const KisNodeSP &a, const KisNodeSP &b) { return key(a) < key(b); });
    const qreal first = key(nodes.first());
    const qreal last = key(nodes.last());
    const qreal step = (last - first) / (nodes.size() - 1);
    for (int i = 1; i < nodes.size() - 1; i++) {
        const int d = qRound(first + step * i - key(nodes[i]));
        if (mode < 3) IsPanel::translateNodes(view(), KisNodeList() << nodes[i], d, 0, i18n("Distribute"));
        else IsPanel::translateNodes(view(), KisNodeList() << nodes[i], 0, d, i18n("Distribute"));
    }
    slotRequestRefresh();
}

// ---------------------------------------------------------- adjustment

QWidget *IsPropertiesDock::buildAdjustment(QWidget *parent)
{
    QWidget *box = new QWidget(parent);
    QVBoxLayout *v = new QVBoxLayout(box);
    v->setContentsMargins(12, 10, 12, 10);
    v->setSpacing(9);

    KisNodeFilterInterface *fi = dynamic_cast<KisNodeFilterInterface *>(m_node.data());
    KisFilterConfigurationSP config = fi ? fi->filter() : KisFilterConfigurationSP();
    KisFilterSP filter = config ? KisFilterRegistry::instance()->get(config->name()) : KisFilterSP();

    const QString id = filter ? filter->id() : QString();
    if (dynamic_cast<KisAdjustmentLayer *>(m_node.data())) {
        setAdjustmentHeader(IsPanel::adjustmentIconName(id), filter ? IsPanel::adjustmentTitle(id) : i18n("Adjustment"), false);
    } else {
        setHeader(IsPanel::adjustmentIconName(id), filter ? IsPanel::adjustmentTitle(id) : i18n("Adjustment"));
    }

    if (filter && config) {
        KisPaintDeviceSP dev = m_node->original();
        if (!dev && m_node->parent()) dev = m_node->parent()->original();
        KisImageSP image = m_canvas ? m_canvas->image().toStrongRef() : KisImageSP();
        // a just-added adjustment layer has nothing in it yet, so the
        // histogram and eyedroppers read the image instead
        if (image && (!dev || dev->exactBounds().isEmpty())) dev = image->projection();
        if (dev) {
            m_filterWidget = filter->createConfigurationWidget(box, dev, dynamic_cast<KisMask *>(m_node.data()) != nullptr);
        }
        if (m_filterWidget) {
            m_filterWidget->setView(view());
            m_filterWidget->blockSignals(true);
            m_filterWidget->setConfiguration(config);
            m_filterWidget->blockSignals(false);
            connect(m_filterWidget, SIGNAL(sigConfigurationUpdated()), SLOT(slotFilterConfigChanged()));
            v->addWidget(m_filterWidget, 1);
        }
        // no settings (Invert): like PS, the panel shows only the header
        m_configAtEditStart = config->cloneWithResourcesSnapshot();
        m_previousConfig = config->cloneWithResourcesSnapshot();
    }

    // Bottom bar: clip to layer, view previous, reset, visibility, delete
    QToolButton *clip = barButton(nullptr, "clip", i18n("This adjustment affects all layers below (click to clip to layer)"));
    connect(clip, &QToolButton::clicked, this, [this]() { triggerAction("toggle_layer_inherit_alpha"); });
    new LiveToolTip(clip, [this]() {
        KisLayer *layer = qobject_cast<KisLayer *>(m_node.data());
        return layer && layer->alphaChannelDisabled()
            ? i18n("This adjustment clips to the layer (click to affect all layers below)")
            : i18n("This adjustment affects all layers below (click to clip to layer)");
    });

    QToolButton *prev = barButton(nullptr, "prev", i18n("Press to view previous state (can also press \\ key)"));
    connect(prev, &QToolButton::pressed, this, [this]() {
        KisNodeFilterInterface *fi = dynamic_cast<KisNodeFilterInterface *>(m_node.data());
        if (!fi || !m_previousConfig) return;
        fi->setFilter(m_previousConfig->cloneWithResourcesSnapshot());
        m_node->setDirty();
    });
    connect(prev, &QToolButton::released, this, [this]() {
        KisNodeFilterInterface *fi = dynamic_cast<KisNodeFilterInterface *>(m_node.data());
        if (!fi || !m_filterWidget) return;
        KisFilterConfigurationSP cur = dynamic_cast<KisFilterConfiguration *>(m_filterWidget->configuration().data());
        if (cur) {
            fi->setFilter(cur->cloneWithResourcesSnapshot());
            m_node->setDirty();
        }
    });

    QToolButton *reset = barButton(nullptr, "reset", i18n("Reset to adjustment defaults"));
    connect(reset, &QToolButton::clicked, this, [this, filter]() {
        if (!filter || !m_filterWidget) return;
        KisFilterConfigurationSP def = filter->defaultConfiguration(KisGlobalResourcesInterface::instance());
        m_filterWidget->setConfiguration(def);
        slotFilterConfigChanged();
        slotCommitFilterChange();
    });

    QToolButton *eye = barButton(nullptr, "eye", i18n("Toggle layer visibility"));
    connect(eye, &QToolButton::clicked, this, [this]() { triggerAction("toggle_layer_visibility"); });

    QToolButton *del = barButton(nullptr, "trash", i18n("Delete this adjustment layer"));
    connect(del, &QToolButton::clicked, this, [this]() { triggerAction("remove_layer"); });

    m_bottom = bottomBar(widget(), {clip, prev, reset, eye, del});
    m_pageLayout->addWidget(m_bottom);
    return box;
}

void IsPropertiesDock::slotFilterConfigChanged()
{
    if (!m_filterWidget || !m_node) return;
    KisNodeFilterInterface *fi = dynamic_cast<KisNodeFilterInterface *>(m_node.data());
    if (!fi) return;
    KisFilterConfigurationSP cur = dynamic_cast<KisFilterConfiguration *>(m_filterWidget->configuration().data());
    if (!cur) return;
    // live preview; the undo step is recorded once editing pauses
    fi->setFilter(cur->cloneWithResourcesSnapshot());
    m_node->setDirty();
    m_commitTimer.start();
}

void IsPropertiesDock::slotCommitFilterChange()
{
    if (!m_commitTimer.isActive() && sender() != &m_commitTimer) {
        // called directly: only commit if an edit is pending
        if (!m_filterWidget) return;
    }
    m_commitTimer.stop();
    if (!m_filterWidget || !m_node || !m_configAtEditStart) return;
    KisNodeFilterInterface *fi = dynamic_cast<KisNodeFilterInterface *>(m_node.data());
    if (!fi) return;
    KisFilterConfigurationSP cur = fi->filter();
    if (!cur || cur->toXML() == m_configAtEditStart->toXML()) return;

    KisViewManager *v = view();
    KisImageSP image = v ? v->image().toStrongRef() : KisImageSP();
    if (!image) return;
    // already applied live, so the command is only recorded. The
    // post-execution adapter skips the first redo and doesn't barrier-lock
    // the image (the legacy adapter froze the GUI behind a busy dialog
    // while the recomposite ran).
    KUndo2CommandSP cmd(new KisChangeFilterCmd(m_node, m_configAtEditStart->cloneWithResourcesSnapshot(), cur->cloneWithResourcesSnapshot()));
    image->postExecutionUndoAdapter()->addCommand(cmd);
    if (v->document()) v->document()->setModified(true);
    m_configAtEditStart = cur->cloneWithResourcesSnapshot();
}

// ---------------------------------------------------------------- mask

QWidget *IsPropertiesDock::buildMask(QWidget *parent, bool adjustmentMask)
{
    QWidget *box = new QWidget(parent);
    QVBoxLayout *v = new QVBoxLayout(box);
    v->setContentsMargins(12, 12, 12, 12);
    v->setSpacing(12);

    QHBoxLayout *top = new QHBoxLayout();
    top->addWidget(new QLabel(m_node->inherits("KisSelectionMask") ? i18n("Selection Mask") : i18n("Layer Mask"), box));
    top->addStretch(1);
    QLabel *mi = new QLabel(box);
    mi->setPixmap(IsPanel::icon("mask", this).pixmap(22, 22));
    QLabel *vi = new QLabel(box);
    vi->setPixmap(IsPanel::icon("vmask", this).pixmap(22, 22));
    vi->setEnabled(false);
    top->addWidget(mi);
    top->addWidget(vi);
    v->addLayout(top);

    // Density and Feather need non-destructive mask settings the engine
    // does not have yet: shown, disabled.
    QGridLayout *g = new QGridLayout();
    g->setHorizontalSpacing(8);
    QSlider *density = new QSlider(Qt::Horizontal, box);
    density->setRange(0, 100);
    density->setValue(100);
    density->setEnabled(false);
    QLineEdit *dv = new QLineEdit(QStringLiteral("100%"), box);
    dv->setFixedWidth(70);
    dv->setEnabled(false);
    QSlider *feather = new QSlider(Qt::Horizontal, box);
    feather->setEnabled(false);
    QLineEdit *fv = new QLineEdit(QStringLiteral("0.0 px"), box);
    fv->setFixedWidth(70);
    fv->setEnabled(false);
    g->addWidget(new QLabel(i18n("Density:"), box), 0, 0);
    g->addWidget(density, 0, 1);
    g->addWidget(dv, 0, 2);
    g->addWidget(new QLabel(i18n("Feather:"), box), 1, 0);
    g->addWidget(feather, 1, 1);
    g->addWidget(fv, 1, 2);
    v->addLayout(g);

    v->addWidget(new QLabel(i18n("Refine:"), box));
    QPushButton *sam = new QPushButton(i18n("Select and Mask..."), box);
    sam->setEnabled(false);
    QPushButton *cr = new QPushButton(i18n("Color Range..."), box);
    QPushButton *inv = new QPushButton(i18n("Invert"), box);
    connect(cr, &QPushButton::clicked, this, [this]() { triggerAction("colorrange"); });
    connect(inv, &QPushButton::clicked, this, [this]() { triggerAction("krita_filter_invert"); });
    for (QPushButton *b : {sam, cr, inv}) {
        b->setFixedSize(220, 33);
        v->addWidget(b, 0, Qt::AlignHCenter);
    }

    QToolButton *load = barButton(nullptr, "a-sc", i18n("Load Selection from Mask"));
    connect(load, &QToolButton::clicked, this, [this]() { triggerAction("selectopaque"); });
    QToolButton *apply = barButton(nullptr, "a-bw", i18n("Apply Mask"));
    apply->setEnabled(false);
    QToolButton *eye = barButton(nullptr, "eye", i18n("Disable/Enable Mask"));
    connect(eye, &QToolButton::clicked, this, [this]() { triggerAction("toggle_layer_visibility"); });
    QToolButton *del = barButton(nullptr, "trash", i18n("Delete Mask"));
    connect(del, &QToolButton::clicked, this, [this]() { triggerAction("remove_layer"); });
    if (adjustmentMask) {
        // the mask is the adjustment layer's own: deleting or hiding it
        // would take the whole adjustment with it
        eye->setEnabled(false);
        del->setEnabled(false);
    }
    m_bottom = bottomBar(widget(), {load, apply, eye, del});
    m_pageLayout->addWidget(m_bottom);
    return box;
}

// -------------------------------------------------------------- values

void IsPropertiesDock::requestBounds(const KisNodeList &nodes)
{
    const int generation = ++m_boundsGeneration;
    QPointer<IsPropertiesDock> self(this);
    QThreadPool::globalInstance()->start([self, nodes, generation]() {
        const QRect r = IsPanel::nodesBounds(nodes);
        QMetaObject::invokeMethod(qApp, [self, r, generation]() {
            if (self) self->applyBounds(r, generation);
        }, Qt::QueuedConnection);
    });
}

void IsPropertiesDock::applyBounds(const QRect &bounds, int generation)
{
    if (generation != m_boundsGeneration || !m_w) return;
    const bool wasUpdating = m_updating;
    m_updating = true;
    m_bounds = bounds;
    const bool has = !bounds.isEmpty();
    for (QSpinBox *s : {m_w, m_h, m_x, m_y}) s->setEnabled(has);
    if (has) {
        m_w->setValue(bounds.width());
        m_h->setValue(bounds.height());
        m_x->setValue(bounds.x());
        m_y->setValue(bounds.y());
    }
    m_updating = wasUpdating;
}

QString IsPropertiesDock::layoutKey(KisNodeSP node) const
{
    // which panel layout a node needs; the same non-empty key means the
    // widgets can stay and only the values change. Layouts that hold
    // per-node widgets (type, shape, adjustment settings, masks, objects,
    // artboards) always rebuild.
    KisImageSP image = m_canvas ? m_canvas->image().toStrongRef() : KisImageSP();
    if (!image) return QStringLiteral("none");
    if (!node || node == image->root()) return QStringLiteral("doc");
    if (dynamic_cast<KisMask *>(node.data()) || dynamic_cast<KisAdjustmentLayer *>(node.data())) return QString();
    if (node->inherits("KisFileLayer")) return QString();
    if (KisTypeLayerUtils::isTypeLayer(node) || KisShapeLayerUtils::isShapeLayer(node)) return QString();
    if (IsArtboards::asArtboard(node)) return QString();
    if (IsArtboards::asFrame(node)) return QStringLiteral("layer:frame");
    if (dynamic_cast<KisGroupLayer *>(node.data())) return QStringLiteral("layer:group");
    return QStringLiteral("layer:") + QString::fromLatin1(node->metaObject()->className());
}

void IsPropertiesDock::slotRefreshValues()
{
    KisImageSP image = m_canvas ? m_canvas->image().toStrongRef() : KisImageSP();
    if (!image) return;

    // the Layers panel switched an adjustment layer between its settings
    // and its mask (backup for when the node's events can't be filtered)
    if (m_context == Adjustment && m_headerMask->isVisible() &&
        m_headerMask->isChecked() != adjustmentMaskActive()) {
        QTimer::singleShot(0, this, [this]() { rebuild(); });
        return;
    }
    m_updating = true;

    if (m_context == Document && m_canvasW) {
        m_canvasW->setValue(image->width());
        m_canvasH->setValue(image->height());
        m_resolution->setText(i18n("Resolution: %1 pixels/inch", qRound(image->xRes() * 72.0)));
        const KoColorSpace *cs = image->colorSpace();
        const QString model = cs->colorModelId().id();
        int mi = 2;
        if (model == GrayAColorModelID.id() || model == GrayColorModelID.id()) mi = 1;
        else if (model == CMYKAColorModelID.id()) mi = 3;
        else if (model == LABAColorModelID.id()) mi = 4;
        m_mode->setCurrentIndex(mi);
        const QString depth = cs->colorDepthId().id();
        int di = 0;
        if (depth == Integer16BitsColorDepthID.id() || depth == Float16BitsColorDepthID.id()) di = 1;
        else if (depth == Float32BitsColorDepthID.id()) di = 2;
        m_depth->setCurrentIndex(di);
    }

    // a vector layer became (or stopped being) a type layer
    if (m_context == Layer && KisTypeLayerUtils::isTypeLayer(m_node) != m_typeLayer) {
        m_updating = false;
        QTimer::singleShot(0, this, [this]() { rebuild(); });
        return;
    }
    if (m_context == Layer && m_type) {
        m_type->refresh();
    }
    // a vector layer became (or stopped being) a shape layer
    if (m_context == Layer && KisShapeLayerUtils::isShapeLayer(m_node) != m_shapeLayer) {
        m_updating = false;
        QTimer::singleShot(0, this, [this]() { rebuild(); });
        return;
    }
    if (m_context == Layer && m_shape) {
        m_shape->refresh();
    }

    if (m_context == Layer && m_w) {
        const KisNodeList nodes = targetNodes();
        // exact bounds scan every pixel of the layers (a group scans its
        // whole projection); do it off the UI thread so the panel never
        // stalls after a stroke or a layer click, and fill in when ready
        requestBounds(nodes);
        if (KisEmbeddedObjectLayer *object = dynamic_cast<KisEmbeddedObjectLayer *>(m_node.data())) {
            if (m_angle) m_angle->setValue(object->objectAngle());
            if (m_resetTransform) m_resetTransform->setEnabled(object->hasObjectTransform());
        }
        // enabled state only: a selection or 2+ layers. No pixel scans here
        // (align() measures exactly when clicked)
        KisImageSP img = view() ? view()->image().toStrongRef() : KisImageSP();
        const bool alignEnabled = nodes.size() > 1 ||
            (img && img->globalSelection() && !img->globalSelection()->selectedRect().isEmpty());
        for (int i = 0; i < m_alignButtons.size(); i++) {
            // the "..." distribute menu needs three or more layers
            const bool last = i == m_alignButtons.size() - 1;
            m_alignButtons[i]->setEnabled(last ? nodes.size() >= 3 : alignEnabled);
        }
    }
    m_updating = false;
}
