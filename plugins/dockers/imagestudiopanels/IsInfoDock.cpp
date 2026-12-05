/*
 * ImageStudio: Photoshop-style Info panel.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "IsInfoDock.h"
#include "IsPanelCommon.h"

#include <QAction>
#include <QActionGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QToolButton>
#include <QVBoxLayout>
#include <QtMath>

#include <klocalizedstring.h>

#include <KoCanvasController.h>
#include <KoColor.h>
#include <KoColorSpace.h>
#include <KoColorProfile.h>
#include <KoColorModelStandardIds.h>
#include <KoToolManager.h>
#include <KoToolBase.h>

#include <KisViewManager.h>
#include <KisDocument.h>
#include <kis_canvas2.h>
#include <kis_config.h>
#include <kis_image.h>
#include <kis_layer_utils.h>
#include <kis_node.h>
#include <kis_node_manager.h>
#include <kis_paint_device.h>
#include <kis_selection.h>
#include <kis_undo_adapter.h>

namespace {

QWidget *divider(QWidget *parent, Qt::Orientation o)
{
    QWidget *w = new QWidget(parent);
    w->setObjectName("isInfoDivider");
    if (o == Qt::Horizontal) w->setFixedHeight(1);
    else w->setFixedWidth(1);
    w->setStyleSheet("background-color: rgba(0, 0, 0, 55);");
    return w;
}

QToolButton *menuButton(QWidget *parent, const QString &icon)
{
    QToolButton *b = new QToolButton(parent);
    b->setAutoRaise(true);
    b->setIcon(IsPanel::icon(icon, parent));
    b->setIconSize(QSize(25, 25));
    b->setPopupMode(QToolButton::InstantPopup);
    // the small triangle under the icon, like Photoshop's
    b->setStyleSheet("QToolButton { border: none; padding: 0 6px 0 0; }"
                     "QToolButton::menu-indicator { subcontrol-origin: padding; subcontrol-position: bottom right; width: 6px; height: 4px; }");
    return b;
}

QLabel *valuesLabel(QWidget *parent)
{
    QLabel *l = new QLabel(parent);
    l->setTextFormat(Qt::RichText);
    QFont f = l->font();
    f.setPointSizeF(f.pointSizeF() + 1.0);
    l->setFont(f);
    l->setMinimumWidth(80);
    return l;
}

QString table(const QStringList &letters, const QStringList &values)
{
    QString html = "<table cellspacing=0 cellpadding=1>";
    for (int i = 0; i < letters.size(); i++) {
        html += QString("<tr><td align=right>%1</td><td>&nbsp;:&nbsp;</td><td>%2</td></tr>")
                    .arg(letters[i].toHtmlEscaped(), values.value(i).toHtmlEscaped());
    }
    html += "</table>";
    return html;
}

const char *const kToolHints[][2] = {
    {"KisToolSelectRectangular", "Click and drag to make a rectangular selection. Use Shift, Alt and Shift+Alt for more options."},
    {"KisToolSelectElliptical", "Click and drag to make an elliptical selection. Use Shift, Alt and Shift+Alt for more options."},
    {"KisToolSelectOutline", "Draw a freehand selection. Use Shift, Alt and Shift+Alt for more options."},
    {"KisToolSelectPolygonal", "Click to set the points of a polygonal selection. Double-click to close it."},
    {"KisToolSelectContiguous", "Click to select similar connected colors."},
    {"KisToolSelectSimilar", "Click to select similar colors across the image."},
    {"KritaTransform/KisToolMove", "Click and drag to move the layer or selection. Use Shift to constrain."},
    {"KritaShape/KisToolBrush", "Click and drag to paint. Use Shift to draw a straight line."},
    {"KritaSelected/KisToolColorSampler", "Click to sample a color. Alt-click sets the background color."},
    {"KisToolCrop", "Drag to set the crop area. Press Enter to commit."},
    {"KritaFill/KisToolFill", "Click to fill similar connected colors with the foreground color."},
    {"KritaFill/KisToolGradient", "Drag to set the gradient direction. Use Shift to constrain the angle."},
    {"KisToolTransform", "Drag the handles to transform. Press Enter to commit."},
    {"PanTool", "Drag to scroll the image."},
    {"ZoomTool", "Click to zoom in. Alt-click to zoom out."},
};

} // namespace

IsInfoDock::IsInfoDock()
    : QDockWidget(i18n("Info"))
{
    setObjectName("ImageStudioInfoDocker");
    setWindowIcon(IsPanel::icon("dropper", this));

    QWidget *page = new QWidget(this);
    QVBoxLayout *v = new QVBoxLayout(page);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);

    // --- colour readouts
    QWidget *top = new QWidget(page);
    QHBoxLayout *topRow = new QHBoxLayout(top);
    topRow->setContentsMargins(0, 0, 0, 0);
    topRow->setSpacing(0);
    for (int i = 0; i < 2; i++) {
        QWidget *cell = new QWidget(top);
        QGridLayout *g = new QGridLayout(cell);
        g->setContentsMargins(14, 14, 8, 8);
        g->setHorizontalSpacing(14);
        m_readoutButton[i] = menuButton(cell, "dropper");
        m_readoutButton[i]->setToolTip(i18n("Color readout options"));
        m_readoutButton[i]->setMenu(createReadoutMenu(i));
        m_readoutLetters[i] = nullptr;
        m_readoutValues[i] = valuesLabel(cell);
        g->addWidget(m_readoutButton[i], 0, 0, Qt::AlignVCenter);
        g->addWidget(m_readoutValues[i], 0, 1, Qt::AlignVCenter | Qt::AlignLeft);
        if (i == 0) {
            m_bitsLabel = new QLabel(cell);
            g->addWidget(m_bitsLabel, 1, 1);
        }
        g->setColumnStretch(1, 1);
        topRow->addWidget(cell, 1);
        if (i == 0) topRow->addWidget(divider(top, Qt::Vertical));
    }
    v->addWidget(top);
    v->addWidget(divider(page, Qt::Horizontal));

    // --- position and selection size
    QWidget *mid = new QWidget(page);
    QHBoxLayout *midRow = new QHBoxLayout(mid);
    midRow->setContentsMargins(0, 0, 0, 0);
    midRow->setSpacing(0);
    {
        QWidget *cell = new QWidget(mid);
        QHBoxLayout *h = new QHBoxLayout(cell);
        h->setContentsMargins(14, 8, 8, 8);
        h->setSpacing(14);
        m_unitsButton = menuButton(cell, "cross");
        m_unitsButton->setToolTip(i18n("Units"));
        m_unitsButton->setMenu(createUnitsMenu());
        m_xyValues = valuesLabel(cell);
        h->addWidget(m_unitsButton);
        h->addWidget(m_xyValues, 1);
        midRow->addWidget(cell, 1);
    }
    midRow->addWidget(divider(mid, Qt::Vertical));
    {
        QWidget *cell = new QWidget(mid);
        QHBoxLayout *h = new QHBoxLayout(cell);
        h->setContentsMargins(14, 8, 8, 8);
        h->setSpacing(14);
        QLabel *icon = new QLabel(cell);
        icon->setPixmap(IsPanel::icon("selwh", this).pixmap(25, 25));
        m_whValues = valuesLabel(cell);
        h->addWidget(icon);
        h->addWidget(m_whValues, 1);
        midRow->addWidget(cell, 1);
    }
    v->addWidget(mid);
    v->addWidget(divider(page, Qt::Horizontal));

    m_statusLabel = new QLabel(page);
    m_statusLabel->setContentsMargins(22, 10, 10, 10);
    m_statusLabel->setWordWrap(true);
    v->addWidget(m_statusLabel);
    v->addWidget(divider(page, Qt::Horizontal));

    m_hintLabel = new QLabel(page);
    m_hintLabel->setContentsMargins(22, 10, 10, 10);
    m_hintLabel->setWordWrap(true);
    v->addWidget(m_hintLabel);
    v->addStretch(1);
    setWidget(page);

    // --- panel menu (shown by the tab strip's menu button)
    m_panelMenu = new QMenu(this);
    m_panelMenu->addAction(i18n("Panel Options..."), this, SLOT(slotPanelOptions()));
    m_panelMenu->addSeparator();
    m_panelMenu->addAction(i18n("Close"), this, SLOT(close()));
    setProperty("imagestudioPanelMenu", QVariant::fromValue<QObject *>(m_panelMenu));

    m_statusTimer.setSingleShot(true);
    m_statusTimer.setInterval(400);
    connect(&m_statusTimer, SIGNAL(timeout()), SLOT(slotUpdateStatus()));

    // pointer readouts refresh at most ~30 times a second: relaying out the
    // labels on every tablet event steals time from the canvas while painting
    m_pointerTimer.setSingleShot(true);
    m_pointerTimer.setInterval(33);
    connect(&m_pointerTimer, &QTimer::timeout, this, [this]() {
        if (isVisible()) updateLabels();
    });

    connect(KoToolManager::instance(), SIGNAL(changedTool(KoCanvasController*)), SLOT(slotToolChanged()));

    loadSettings();
    updateLabels();
    setEnabled(false);
}

IsInfoDock::~IsInfoDock()
{
}

void IsInfoDock::setViewManager(KisViewManager *kisview)
{
    m_view = kisview;
}

void IsInfoDock::setCanvas(KoCanvasBase *canvas)
{
    if (m_canvas == canvas) return;
    unsetCanvas();

    m_canvas = dynamic_cast<KisCanvas2 *>(canvas);
    setEnabled(m_canvas != nullptr);
    if (!m_canvas) return;

    KisImageSP image = m_canvas->image().toStrongRef();
    if (m_canvas->canvasController() && m_canvas->canvasController()->proxyObject) {
        m_canvasConnections << connect(m_canvas->canvasController()->proxyObject, SIGNAL(documentMousePositionChanged(QPointF)),
                                       this, SLOT(slotPointerMoved(QPointF)));
    }
    if (image) {
        m_canvasConnections << connect(image.data(), SIGNAL(sigImageModified()), this, SLOT(slotImageChanged()));
        m_canvasConnections << connect(image.data(), SIGNAL(sigLayersChangedAsync()), this, SLOT(slotImageChanged()));
        m_canvasConnections << connect(image.data(), SIGNAL(sigSizeChanged(QPointF,QPointF)), this, SLOT(slotImageChanged()));
        m_canvasConnections << connect(image.data(), SIGNAL(sigColorSpaceChanged(const KoColorSpace*)), this, SLOT(slotImageChanged()));
        if (image->undoAdapter()) {
            m_canvasConnections << connect(image->undoAdapter(), SIGNAL(selectionChanged()), this, SLOT(slotSelectionChanged()));
        }
    }
    m_hasPos = false;
    updateLabels();
    slotSelectionChanged();
    slotUpdateStatus();
    slotToolChanged();
}

void IsInfoDock::unsetCanvas()
{
    for (const QMetaObject::Connection &c : qAsConst(m_canvasConnections)) disconnect(c);
    m_canvasConnections.clear();
    m_canvas = nullptr;
    m_hasPos = false;
    setEnabled(false);
    updateLabels();
}

// --------------------------------------------------------------- menus

QMenu *IsInfoDock::createReadoutMenu(int which)
{
    QMenu *menu = new QMenu(this);
    QActionGroup *modes = new QActionGroup(menu);
    struct { int mode; QString text; } items[] = {
        {Actual, i18n("Actual Color")}, {Proof, i18n("Proof Color")}, {-1, QString()},
        {Grayscale, i18n("Grayscale")}, {RGB, i18n("RGB Color")}, {Web, i18n("Web Color")}, {HSB, i18n("HSB Color")},
        {CMYK, i18n("CMYK Color")}, {Lab, i18n("Lab Color")}, {-1, QString()},
        {TotalInk, i18n("Total Ink")}, {Opacity, i18n("Opacity")},
    };
    for (const auto &it : items) {
        if (it.mode < 0) { menu->addSeparator(); continue; }
        QAction *a = menu->addAction(it.text);
        a->setCheckable(true);
        a->setChecked(m_readout[which] == it.mode);
        a->setEnabled(it.mode != Proof); // soft-proof readout not wired yet
        modes->addAction(a);
        const int mode = it.mode;
        connect(a, &QAction::triggered, this, [this, which, mode]() {
            m_readout[which] = mode;
            saveSettings();
            updateLabels();
        });
    }
    menu->addSeparator();
    QActionGroup *bits = new QActionGroup(menu);
    for (int b : {8, 16, 32}) {
        QAction *a = menu->addAction(i18n("%1-bit", b));
        a->setCheckable(true);
        a->setChecked(m_bits == b);
        bits->addAction(a);
        connect(a, &QAction::triggered, this, [this, b]() {
            m_bits = b;
            saveSettings();
            updateLabels();
        });
    }
    connect(menu, &QMenu::aboutToShow, this, [this, menu, which]() {
        // keep check marks in sync with the other readout's choices
        const QList<QAction *> acts = menu->actions();
        int modeIdx = 0;
        const int order[] = {Actual, Proof, Grayscale, RGB, Web, HSB, CMYK, Lab, TotalInk, Opacity};
        for (QAction *a : acts) {
            if (a->isSeparator()) continue;
            if (modeIdx < 10) {
                a->setChecked(m_readout[which] == order[modeIdx]);
                modeIdx++;
            } else {
                const int b = modeIdx == 10 ? 8 : (modeIdx == 11 ? 16 : 32);
                a->setChecked(m_bits == b);
                modeIdx++;
            }
        }
    });
    return menu;
}

QMenu *IsInfoDock::createUnitsMenu()
{
    QMenu *menu = new QMenu(this);
    QActionGroup *g = new QActionGroup(menu);
    const QStringList names = {i18n("Pixels"), i18n("Inches"), i18n("Centimeters"), i18n("Millimeters"),
                               i18n("Points"), i18n("Picas"), i18n("Percent")};
    for (int i = 0; i < names.size(); i++) {
        QAction *a = menu->addAction(names[i]);
        a->setCheckable(true);
        a->setChecked(m_units == i);
        g->addAction(a);
        connect(a, &QAction::triggered, this, [this, i]() {
            m_units = i;
            saveSettings();
            updateLabels();
            slotSelectionChanged();
        });
    }
    return menu;
}

void IsInfoDock::slotPanelOptions()
{
    QDialog dlg(this);
    dlg.setWindowTitle(i18n("Info Panel Options"));
    QVBoxLayout *v = new QVBoxLayout(&dlg);

    const QStringList modes = {i18n("Actual Color"), i18n("Proof Color"), i18n("Grayscale"), i18n("RGB Color"),
                               i18n("Web Color"), i18n("HSB Color"), i18n("CMYK Color"), i18n("Lab Color"),
                               i18n("Total Ink"), i18n("Opacity")};
    QComboBox *first = new QComboBox(&dlg);
    QComboBox *second = new QComboBox(&dlg);
    first->addItems(modes);
    second->addItems(modes);
    first->setCurrentIndex(m_readout[0]);
    second->setCurrentIndex(m_readout[1]);

    auto group = [&dlg](const QString &title, const QString &label, QWidget *w) {
        QGroupBox *g = new QGroupBox(title, &dlg);
        QHBoxLayout *h = new QHBoxLayout(g);
        h->addWidget(new QLabel(label, g));
        h->addWidget(w, 1);
        return g;
    };
    v->addWidget(group(i18n("First Color Readout"), i18n("Mode:"), first));
    v->addWidget(group(i18n("Second Color Readout"), i18n("Mode:"), second));

    QComboBox *units = new QComboBox(&dlg);
    units->addItems({i18n("Pixels"), i18n("Inches"), i18n("Centimeters"), i18n("Millimeters"),
                     i18n("Points"), i18n("Picas"), i18n("Percent")});
    units->setCurrentIndex(m_units);
    v->addWidget(group(i18n("Mouse Coordinates"), i18n("Ruler Units:"), units));

    QGroupBox *status = new QGroupBox(i18n("Status Information"), &dlg);
    QGridLayout *sg = new QGridLayout(status);
    struct { int flag; QString text; bool enabled; } items[] = {
        {DocSizes, i18n("Document Sizes"), true}, {Efficiency, i18n("Efficiency"), false},
        {DocProfile, i18n("Document Profile"), true}, {Timing, i18n("Timing"), false},
        {DocDimensions, i18n("Document Dimensions"), true}, {CurrentTool, i18n("Current Tool"), true},
        {MeasurementScale, i18n("Measurement Scale"), false}, {ScratchSizes, i18n("Scratch Sizes"), false},
    };
    QList<QPair<int, QCheckBox *>> boxes;
    int idx = 0;
    for (const auto &it : items) {
        QCheckBox *c = new QCheckBox(it.text, status);
        c->setChecked(m_status & it.flag);
        c->setEnabled(it.enabled);
        sg->addWidget(c, idx / 2, idx % 2);
        boxes << qMakePair(it.flag, c);
        idx++;
    }
    v->addWidget(status);

    QCheckBox *hints = new QCheckBox(i18n("Show Tool Hints"), &dlg);
    hints->setChecked(m_showHints);
    v->addWidget(hints);

    QDialogButtonBox *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    connect(bb, SIGNAL(accepted()), &dlg, SLOT(accept()));
    connect(bb, SIGNAL(rejected()), &dlg, SLOT(reject()));
    v->addWidget(bb);

    if (dlg.exec() != QDialog::Accepted) return;
    m_readout[0] = first->currentIndex() == Proof ? Actual : first->currentIndex();
    m_readout[1] = second->currentIndex() == Proof ? Actual : second->currentIndex();
    m_units = units->currentIndex();
    m_status = 0;
    for (const auto &b : boxes) {
        if (b.second->isChecked()) m_status |= b.first;
    }
    m_showHints = hints->isChecked();
    saveSettings();
    updateLabels();
    slotSelectionChanged();
    slotUpdateStatus();
    slotToolChanged();
}

void IsInfoDock::loadSettings()
{
    KisConfig cfg(true);
    m_readout[0] = cfg.readEntry<int>("ImageStudioInfo/FirstReadout", Actual);
    m_readout[1] = cfg.readEntry<int>("ImageStudioInfo/SecondReadout", HSB);
    m_bits = cfg.readEntry<int>("ImageStudioInfo/Bits", 8);
    m_units = cfg.readEntry<int>("ImageStudioInfo/Units", Pixels);
    m_status = cfg.readEntry<int>("ImageStudioInfo/Status", DocSizes);
    m_showHints = cfg.readEntry<bool>("ImageStudioInfo/ShowToolHints", false);
}

void IsInfoDock::saveSettings()
{
    KisConfig cfg(false);
    cfg.writeEntry<int>("ImageStudioInfo/FirstReadout", m_readout[0]);
    cfg.writeEntry<int>("ImageStudioInfo/SecondReadout", m_readout[1]);
    cfg.writeEntry<int>("ImageStudioInfo/Bits", m_bits);
    cfg.writeEntry<int>("ImageStudioInfo/Units", m_units);
    cfg.writeEntry<int>("ImageStudioInfo/Status", m_status);
    cfg.writeEntry<bool>("ImageStudioInfo/ShowToolHints", m_showHints);
}

// ------------------------------------------------------------ readouts

static int actualMode(const KoColorSpace *cs)
{
    if (!cs) return IsInfoDock::RGB;
    const QString model = cs->colorModelId().id();
    if (model == CMYKAColorModelID.id()) return IsInfoDock::CMYK;
    if (model == LABAColorModelID.id()) return IsInfoDock::Lab;
    if (model == GrayAColorModelID.id() || model == GrayColorModelID.id()) return IsInfoDock::Grayscale;
    return IsInfoDock::RGB;
}

void IsInfoDock::updateReadout(int which, const KoColor *color)
{
    int mode = m_readout[which];
    KisImageSP image = m_canvas ? m_canvas->image().toStrongRef() : KisImageSP();
    if (mode == Actual) mode = actualMode(image ? image->colorSpace() : nullptr);

    QStringList letters;
    QStringList values;
    QColor q;
    if (color) color->toQColor(&q);

    auto chan = [this](qreal v01) -> QString {
        if (m_bits == 8) return QString::number(qRound(v01 * 255.0));
        if (m_bits == 16) return QString::number(qRound(v01 * 32768.0));
        return QString::number(v01, 'f', 4);
    };

    switch (mode) {
    case RGB:
        letters << "R" << "G" << "B";
        if (color) values << chan(q.redF()) << chan(q.greenF()) << chan(q.blueF());
        break;
    case Web:
        letters << "#";
        if (color) values << q.name().mid(1).toUpper();
        break;
    case HSB: {
        letters << "H" << "S" << "B";
        if (color) {
            const int h = q.hsvHue();
            values << QString::fromUtf8("%1°").arg(h < 0 ? 0 : h)
                   << QString("%1%").arg(qRound(q.hsvSaturationF() * 100))
                   << QString("%1%").arg(qRound(q.valueF() * 100));
        }
        break;
    }
    case Grayscale:
        letters << "K";
        if (color) {
            const qreal l = 0.299 * q.redF() + 0.587 * q.greenF() + 0.114 * q.blueF();
            values << QString("%1%").arg(qRound((1.0 - l) * 100));
        }
        break;
    case CMYK:
    case TotalInk: {
        float c = 0, m = 0, y = 0, k = 0;
        if (color) {
            const QColor cm = q.toCmyk();
            c = cm.cyanF(); m = cm.magentaF(); y = cm.yellowF(); k = cm.blackF();
        }
        if (mode == CMYK) {
            letters << "C" << "M" << "Y" << "K";
            if (color) values << QString("%1%").arg(qRound(c * 100)) << QString("%1%").arg(qRound(m * 100))
                              << QString("%1%").arg(qRound(y * 100)) << QString("%1%").arg(qRound(k * 100));
        } else {
            letters << i18nc("Total Ink readout", "TI");
            if (color) values << QString("%1%").arg(qRound((c + m + y + k) * 100));
        }
        break;
    }
    case Lab: {
        letters << "L" << "a" << "b";
        if (color) {
            quint16 lab[4];
            color->colorSpace()->toLabA16(color->data(), reinterpret_cast<quint8 *>(lab), 1);
            values << QString::number(qRound(lab[0] / 65535.0 * 100.0))
                   << QString::number(qRound((lab[1] - 32896.0) / 256.0))
                   << QString::number(qRound((lab[2] - 32896.0) / 256.0));
        }
        break;
    }
    case Opacity: {
        letters << i18nc("Opacity readout", "Op");
        if (color && m_view && m_view->nodeManager()) {
            KisNodeSP node = m_view->nodeManager()->activeNode();
            KisPaintDeviceSP dev = node ? node->paintDevice() : KisPaintDeviceSP();
            if (dev) {
                KoColor px(dev->colorSpace());
                dev->pixel(qFloor(m_lastPos.x()), qFloor(m_lastPos.y()), &px);
                values << QString("%1%").arg(qRound(px.opacityF() * 100 * node->opacity() / 255.0));
            }
        }
        break;
    }
    default:
        letters << "R" << "G" << "B";
        break;
    }
    while (values.size() < letters.size()) values << QString();
    m_readoutValues[which]->setText(table(letters, values));
}

QString IsInfoDock::unitSuffix() const
{
    switch (m_units) {
    case Inches: return QStringLiteral(" in");
    case Centimeters: return QStringLiteral(" cm");
    case Millimeters: return QStringLiteral(" mm");
    case Points: return QStringLiteral(" pt");
    case Picas: return QStringLiteral(" pc");
    case Percent: return QStringLiteral("%");
    default: return QString();
    }
}

QString IsInfoDock::formatLength(double px, bool horizontal) const
{
    KisImageSP image = m_canvas ? m_canvas->image().toStrongRef() : KisImageSP();
    if (!image) return QString::number(qRound(px));
    // Krita stores resolution as pixels per point
    const double ppi = (horizontal ? image->xRes() : image->yRes()) * 72.0;
    switch (m_units) {
    case Inches: return QString::number(px / ppi, 'f', 3);
    case Centimeters: return QString::number(px / ppi * 2.54, 'f', 2);
    case Millimeters: return QString::number(px / ppi * 25.4, 'f', 1);
    case Points: return QString::number(px / ppi * 72.0, 'f', 1);
    case Picas: return QString::number(px / ppi * 6.0, 'f', 2);
    case Percent: {
        const double size = horizontal ? image->width() : image->height();
        return QString::number(size > 0 ? px / size * 100.0 : 0.0, 'f', 1);
    }
    default: return QString::number(qRound(px));
    }
}

void IsInfoDock::updateLabels()
{
    m_bitsLabel->setText(i18n("%1-bit", m_bits));
    KisImageSP image = m_canvas ? m_canvas->image().toStrongRef() : KisImageSP();

    KoColor color;
    bool haveColor = false;
    if (image && m_hasPos) {
        KisPaintDeviceSP proj = image->projection();
        const int x = qFloor(m_lastPos.x());
        const int y = qFloor(m_lastPos.y());
        if (proj && image->bounds().contains(x, y)) {
            color = KoColor(proj->colorSpace());
            proj->pixel(x, y, &color);
            haveColor = true;
        }
    }
    for (int i = 0; i < 2; i++) updateReadout(i, haveColor ? &color : nullptr);

    QStringList xy;
    if (image && m_hasPos) xy << formatLength(m_lastPos.x(), true) + unitSuffix() << formatLength(m_lastPos.y(), false) + unitSuffix();
    m_xyValues->setText(table({"X", "Y"}, xy));
}

void IsInfoDock::slotPointerMoved(const QPointF &documentPos)
{
    KisImageSP image = m_canvas ? m_canvas->image().toStrongRef() : KisImageSP();
    if (!image) return;
    m_lastPos = image->documentToPixel(documentPos);
    m_hasPos = true;
    if (isVisible() && !m_pointerTimer.isActive()) m_pointerTimer.start();
}

void IsInfoDock::showEvent(QShowEvent *event)
{
    QDockWidget::showEvent(event);
    updateLabels();
    slotUpdateStatus();
}

void IsInfoDock::slotSelectionChanged()
{
    QStringList wh;
    KisImageSP image = m_canvas ? m_canvas->image().toStrongRef() : KisImageSP();
    if (image && image->globalSelection()) {
        const QRect r = image->globalSelection()->selectedExactRect();
        if (!r.isEmpty()) wh << formatLength(r.width(), true) + unitSuffix() << formatLength(r.height(), false) + unitSuffix();
    }
    m_whValues->setText(table({"W", "H"}, wh));
}

void IsInfoDock::slotImageChanged()
{
    // a hidden panel catches up in showEvent
    if (isVisible()) m_statusTimer.start();
}

static QString megabytes(qint64 bytes)
{
    const double mb = bytes / (1024.0 * 1024.0);
    if (mb >= 1024.0) return QString::number(mb / 1024.0, 'f', 2) + "G";
    if (mb >= 1.0) return QString::number(mb, 'f', 2) + "M";
    return QString::number(bytes / 1024.0, 'f', 1) + "K";
}

void IsInfoDock::slotUpdateStatus()
{
    KisImageSP image = m_canvas ? m_canvas->image().toStrongRef() : KisImageSP();
    if (!image) {
        m_statusLabel->clear();
        return;
    }
    QStringList lines;
    if (m_status & DocSizes) {
        const KoColorSpace *cs = image->colorSpace();
        const qint64 pixels = qint64(image->width()) * image->height();
        const int alphaBytes = cs->alphaPos() >= 0 ? cs->pixelSize() / cs->channelCount() : 0;
        const qint64 flat = pixels * (cs->pixelSize() - alphaBytes);
        qint64 layered = flat;
        KisLayerUtils::recursiveApplyNodes(image->root(), [&layered](KisNodeSP node) {
            KisPaintDeviceSP dev = node->paintDevice();
            if (!dev || !node->parent()) return;
            // extent() is tile-aligned but free; exactBounds() scans pixels
            // and ran on the GUI thread after every stroke
            const QRect r = dev->extent();
            layered += qint64(r.width()) * r.height() * dev->pixelSize();
        });
        lines << i18n("Doc: %1/%2", megabytes(flat), megabytes(layered));
    }
    if (m_status & DocProfile) {
        const KoColorProfile *p = image->colorSpace()->profile();
        lines << (p ? p->name() : i18n("Untagged"));
    }
    if (m_status & DocDimensions) {
        lines << i18n("%1 px x %2 px (%3 ppi)", image->width(), image->height(), qRound(image->xRes() * 72.0));
    }
    if (m_status & CurrentTool) {
        lines << KoToolManager::instance()->activeToolId();
    }
    m_statusLabel->setText(lines.join("\n"));
}

void IsInfoDock::slotMarqueeChanged(const QRectF &imageRect)
{
    // Live W/H while a marquee is being drawn, as in the classic editor
    QStringList wh;
    wh << formatLength(imageRect.width(), true) + unitSuffix()
       << formatLength(imageRect.height(), false) + unitSuffix();
    m_whValues->setText(table({"W", "H"}, wh));
}

void IsInfoDock::slotToolChanged()
{
    // Follow the marquee tools' live rectangle (they emit rectangleChanged)
    disconnect(m_marqueeConnection);
    if (m_canvas) {
        KoToolBase *tool = KoToolManager::instance()->toolById(m_canvas, KoToolManager::instance()->activeToolId());
        if (tool && tool->metaObject()->indexOfSignal("rectangleChanged(QRectF)") >= 0) {
            m_marqueeConnection = connect(tool, SIGNAL(rectangleChanged(QRectF)),
                                          this, SLOT(slotMarqueeChanged(QRectF)));
        }
    }

    if (m_status & CurrentTool) slotUpdateStatus();
    if (!m_showHints) {
        m_hintLabel->hide();
        return;
    }
    const QString id = KoToolManager::instance()->activeToolId();
    QString hint;
    for (const auto &h : kToolHints) {
        if (id == QLatin1String(h[0])) {
            hint = i18n(h[1]);
            break;
        }
    }
    m_hintLabel->setText(hint);
    m_hintLabel->setVisible(!hint.isEmpty());
}
