/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "KisToolOptionsBar.h"

#include "KisOptionsBarWidgets.h"
#include "kis_icon_utils.h"

#include <QAction>
#include <QActionGroup>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QPushButton>
#include <QRadioButton>
#include <QStandardItemModel>
#include <QToolButton>

#include <klocalizedstring.h>

namespace {
QIcon icon(const QString &name)
{
    return KisIconUtils::loadIcon(name);
}
}

QStringList KisToolOptionsBar::barIds()
{
    return {QStringLiteral("dodge"), QStringLiteral("burn"), QStringLiteral("sponge"),
            QStringLiteral("blur"), QStringLiteral("sharpen"), QStringLiteral("smudge"),
            QStringLiteral("spothealing"), QStringLiteral("crop"), QStringLiteral("eyedropper"),
            QStringLiteral("ruler"), QStringLiteral("gradient"), QStringLiteral("fill"),
            QStringLiteral("fillextra"), QStringLiteral("pen"), QStringLiteral("freeformpen"),
            QStringLiteral("anchor"), QStringLiteral("pathselect"), QStringLiteral("rectangle"),
            QStringLiteral("ellipse"), QStringLiteral("polygon"), QStringLiteral("line"), QStringLiteral("custom"),
            QStringLiteral("hand"), QStringLiteral("zoom"), QStringLiteral("rotateview"),
            QStringLiteral("magnetic"), QStringLiteral("extra"), QStringLiteral("artboard"),
            QStringLiteral("frame")};
}

KisToolOptionsBar *KisToolOptionsBar::create(const QString &barId, QWidget *parent)
{
    if (!barIds().contains(barId)) return nullptr;
    return new KisToolOptionsBar(barId, parent);
}

KisToolOptionsBar::KisToolOptionsBar(const QString &barId, QWidget *parent)
    : QWidget(parent)
    , m_barId(barId)
{
    m_layout = new QHBoxLayout(this);
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(4);

    const QString id = barId;
    if (id == "dodge" || id == "burn" || id == "sponge" || id == "blur" || id == "sharpen" || id == "smudge") {
        buildRetouch();
    } else if (id == "spothealing") {
        buildSpotHealing();
    } else if (id == "crop") {
        buildCrop();
    } else if (id == "eyedropper") {
        buildEyedropper();
    } else if (id == "ruler") {
        buildRuler();
    } else if (id == "gradient") {
        buildGradient();
    } else if (id == "fill") {
        buildFill();
    } else if (id == "fillextra") {
        buildFillExtra();
    } else if (id == "pen" || id == "freeformpen") {
        buildPen(id == "freeformpen");
    } else if (id == "pathselect") {
        buildPathSelect();
    } else if (id == "rectangle" || id == "ellipse" || id == "polygon" || id == "line" || id == "custom") {
        buildShape();
    } else if (id == "hand") {
        buildHand();
    } else if (id == "zoom") {
        buildZoom();
    } else if (id == "rotateview") {
        buildRotateView();
    } else if (id == "magnetic") {
        buildMagnetic();
    } else if (id == "artboard") {
        buildArtboard();
    } else if (id == "frame") {
        buildFrame();
    } else if (id == "extra") {
        buildExtra();
    }
    // "anchor": the classic editor shows an empty bar for the anchor point tools
    stretch();
}

// ---------------------------------------------------------------------------
// building blocks

void KisToolOptionsBar::separator()
{
    m_layout->addSpacing(4);
    m_layout->addWidget(KisOptionsBar::makeSeparator(this));
    m_layout->addSpacing(4);
}

void KisToolOptionsBar::label(const QString &text)
{
    m_layout->addWidget(new QLabel(text, this));
}

void KisToolOptionsBar::field(const QString &key, const QString &caption, const QString &suffix, qreal min,
                              qreal max, qreal value, bool chevron, int width)
{
    KisOptionsBarField *f = new KisOptionsBarField(caption, suffix, this);
    f->setRange(min, max);
    f->setValue(value);
    f->setChevronVisible(chevron);
    if (width > 0) f->setFieldWidth(width);
    f->onValueChanged = [this, key](qreal v) { Q_EMIT optionChanged(key, v); };
    m_layout->addWidget(f);
    m_controls.insert(key, f);
}

void KisToolOptionsBar::angleField(const QString &key)
{
    QLabel *angleIcon = new QLabel(this);
    angleIcon->setPixmap(icon("optionsbar_angle").pixmap(KisOptionsBar::IconSize, KisOptionsBar::IconSize));
    angleIcon->setToolTip(i18n("Set the brush angle"));
    m_layout->addWidget(angleIcon);
    KisOptionsBarField *f = new KisOptionsBarField(QString(), QStringLiteral("°"), this);
    f->setRange(-180, 180);
    f->setChevronVisible(false);
    f->setScrubLabel(angleIcon);
    f->onValueChanged = [this, key](qreal v) { Q_EMIT optionChanged(key, v); };
    m_layout->addWidget(f);
    m_controls.insert(key, f);
    m_extras[key] << angleIcon;
}

void KisToolOptionsBar::check(const QString &key, const QString &text, bool on, const QString &toolTip)
{
    QCheckBox *c = new QCheckBox(text, this);
    c->setChecked(on);
    c->setToolTip(toolTip);
    c->setFocusPolicy(Qt::NoFocus);
    connect(c, &QCheckBox::clicked, this, [this, key](bool v) { Q_EMIT optionChanged(key, v); });
    m_layout->addWidget(c);
    m_controls.insert(key, c);
}

void KisToolOptionsBar::combo(const QString &key, const QString &caption, const QStringList &items, int current,
                              int minWidth, const QList<int> &disabledItems)
{
    if (!caption.isEmpty()) {
        QLabel *l = new QLabel(caption, this);
        m_layout->addWidget(l);
        m_extras[key] << l;
    }
    QComboBox *c = new QComboBox(this);
    c->addItems(items);
    if (QStandardItemModel *model = qobject_cast<QStandardItemModel *>(c->model())) {
        for (int i : disabledItems) {
            if (QStandardItem *item = model->item(i)) item->setEnabled(false);
        }
    }
    c->setCurrentIndex(current);
    c->setFixedHeight(KisOptionsBar::ControlHeight - 2);
    if (minWidth > 0) c->setMinimumWidth(minWidth);
    c->setFocusPolicy(Qt::NoFocus);
    connect(c, qOverload<int>(&QComboBox::activated), this, [this, key](int i) { Q_EMIT optionChanged(key, i); });
    m_layout->addWidget(c);
    m_controls.insert(key, c);
}

void KisToolOptionsBar::toggle(const QString &key, const QString &iconName, const QString &toolTip, bool on)
{
    QToolButton *b = KisOptionsBar::makeButton(this, icon(iconName), toolTip, true);
    b->setChecked(on);
    connect(b, &QToolButton::clicked, this, [this, key](bool v) { Q_EMIT optionChanged(key, v); });
    m_layout->addWidget(b);
    m_controls.insert(key, b);
}

void KisToolOptionsBar::push(const QString &key, const QString &text, const QString &toolTip)
{
    QPushButton *b = new QPushButton(text, this);
    b->setToolTip(toolTip);
    b->setFixedHeight(KisOptionsBar::ControlHeight);
    b->setFocusPolicy(Qt::NoFocus);
    connect(b, &QPushButton::clicked, this, [this, key]() { Q_EMIT actionTriggered(key); });
    m_layout->addWidget(b);
    m_controls.insert(key, b);
}

void KisToolOptionsBar::iconPush(const QString &key, const QString &iconName, const QString &toolTip)
{
    QToolButton *b = KisOptionsBar::makeButton(this, icon(iconName), toolTip);
    connect(b, &QToolButton::clicked, this, [this, key]() { Q_EMIT actionTriggered(key); });
    m_layout->addWidget(b);
    m_controls.insert(key, b);
}

void KisToolOptionsBar::iconGroup(const QString &key, const QStringList &icons, const QStringList &toolTips,
                                  int current)
{
    QButtonGroup *group = new QButtonGroup(this);
    group->setExclusive(true);
    for (int i = 0; i < icons.size(); ++i) {
        QToolButton *b = KisOptionsBar::makeButton(this, icon(icons[i]), toolTips.value(i), true);
        b->setChecked(i == current);
        group->addButton(b, i);
        m_layout->addWidget(b);
        m_extras[key] << b;
    }
    connect(group, &QButtonGroup::idClicked, this, [this, key](int i) { Q_EMIT optionChanged(key, i); });
    m_groups.insert(key, group);
}

void KisToolOptionsBar::radioGroup(const QString &key, const QString &caption, const QStringList &items,
                                   int current, const QList<int> &disabledItems)
{
    if (!caption.isEmpty()) {
        QLabel *l = new QLabel(caption, this);
        m_layout->addWidget(l);
        m_extras[key] << l;
    }
    QButtonGroup *group = new QButtonGroup(this);
    group->setExclusive(true);
    for (int i = 0; i < items.size(); ++i) {
        QRadioButton *r = new QRadioButton(items[i], this);
        r->setChecked(i == current);
        r->setEnabled(!disabledItems.contains(i));
        r->setFocusPolicy(Qt::NoFocus);
        group->addButton(r, i);
        m_layout->addWidget(r);
        m_extras[key] << r;
    }
    connect(group, &QButtonGroup::idClicked, this, [this, key](int i) { Q_EMIT optionChanged(key, i); });
    m_groups.insert(key, group);
}

QMenu *KisToolOptionsBar::menuButton(const QString &key, const QString &iconName, const QString &toolTip)
{
    QToolButton *b = KisOptionsBar::makeButton(this, icon(iconName), toolTip);
    b->setPopupMode(QToolButton::InstantPopup);
    QMenu *menu = new QMenu(b);
    b->setMenu(menu);
    m_layout->addWidget(b);
    m_controls.insert(key, b);
    return menu;
}

void KisToolOptionsBar::menuItem(QMenu *menu, const QString &key, const QString &text, bool checkable, bool on,
                                 bool enabled)
{
    QAction *a = menu->addAction(text);
    a->setCheckable(checkable);
    a->setChecked(on);
    a->setEnabled(enabled);
    if (checkable) {
        connect(a, &QAction::triggered, this, [this, key](bool v) { Q_EMIT optionChanged(key, v); });
    } else {
        connect(a, &QAction::triggered, this, [this, key]() { Q_EMIT actionTriggered(key); });
    }
    m_actions.insert(key, a);
}

void KisToolOptionsBar::menuChoice(QMenu *menu, const QString &key, const QStringList &items, int current)
{
    QActionGroup *group = new QActionGroup(menu);
    group->setExclusive(true);
    QList<QAction *> actions;
    for (int i = 0; i < items.size(); ++i) {
        QAction *a = menu->addAction(items[i]);
        a->setCheckable(true);
        a->setChecked(i == current);
        group->addAction(a);
        connect(a, &QAction::triggered, this, [this, key, i]() { Q_EMIT optionChanged(key, i); });
        actions << a;
    }
    m_choices.insert(key, actions);
}

void KisToolOptionsBar::readout(const QString &key, const QString &caption, int width)
{
    QLabel *c = new QLabel(caption, this);
    m_layout->addWidget(c);
    QLabel *v = new QLabel(this);
    v->setFixedWidth(width);
    v->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_layout->addWidget(v);
    m_controls.insert(key, v);
    m_extras[key] << c;
}

void KisToolOptionsBar::swatch(const QString &key, const QString &toolTip, int width)
{
    QToolButton *b = new QToolButton(this);
    b->setToolTip(toolTip);
    b->setAutoRaise(false);
    b->setPopupMode(QToolButton::MenuButtonPopup);
    b->setFixedSize(width, KisOptionsBar::ControlHeight);
    b->setIconSize(QSize(width - 24, KisOptionsBar::ControlHeight - 8));
    b->setFocusPolicy(Qt::NoFocus);
    // the owner fills in the drop-down; a click on the swatch itself edits
    b->setMenu(new QMenu(b));
    connect(b, &QToolButton::clicked, this, [this, key]() { Q_EMIT actionTriggered(key); });
    m_layout->addWidget(b);
    m_controls.insert(key, b);
}

void KisToolOptionsBar::addModeSlot()
{
    m_modeSlot = new QWidget(this);
    QHBoxLayout *l = new QHBoxLayout(m_modeSlot);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(4);
    m_layout->addWidget(m_modeSlot);
}

void KisToolOptionsBar::beginGroup(const QString &key)
{
    m_group = new QWidget(this);
    QHBoxLayout *l = new QHBoxLayout(m_group);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(m_layout->spacing());
    m_outerLayout = m_layout;
    m_layout = l;
    m_groupKey = key;
}

void KisToolOptionsBar::endGroup()
{
    if (!m_group) return;
    m_layout = m_outerLayout;
    m_outerLayout = nullptr;
    m_layout->addWidget(m_group);
    m_controls.insert(m_groupKey, m_group);
    m_group = nullptr;
}

void KisToolOptionsBar::shapeStyleControls()
{
    beginGroup("shapeGroup");
    label(i18n("Fill:"));
    swatch("fill", i18n("Set shape fill type"), 46);
    label(i18n("Stroke:"));
    swatch("stroke", i18n("Set shape stroke type"), 46);
    field("strokeWidth", QString(), i18n(" px"), 0, 288, 1, true, 48);
    if (QWidget *w = m_controls.value("strokeWidth")) w->setToolTip(i18n("Set shape stroke width"));
    swatch("strokeType", i18n("Set shape stroke type"), 64);
    separator();
    field("shapeW", i18n("W:"), i18n(" px"), 0, 300000, 0, false, 60);
    if (QWidget *w = m_controls.value("shapeW")) w->setToolTip(i18n("Set shape width"));
    toggle("linkWH", "optionsbar_link", i18n("Link shape width and height"));
    field("shapeH", i18n("H:"), i18n(" px"), 0, 300000, 0, false, 60);
    if (QWidget *w = m_controls.value("shapeH")) w->setToolTip(i18n("Set shape height"));
    separator();
    endGroup();
}

void KisToolOptionsBar::commitCancel()
{
    iconPush(QStringLiteral("cancel"), QStringLiteral("dialog-cancel"), i18n("Cancel current operation (Esc)"));
    iconPush(QStringLiteral("commit"), QStringLiteral("dialog-ok"), i18n("Commit current operation (Enter)"));
    setOptionVisible(QStringLiteral("cancel"), false);
    setOptionVisible(QStringLiteral("commit"), false);
}

void KisToolOptionsBar::stretch()
{
    m_layout->addStretch(1);
}

// ---------------------------------------------------------------------------
// the bars

void KisToolOptionsBar::buildRetouch()
{
    // these follow the tool preset, brush tip and Brush Settings buttons the
    // painting bar already shows
    const QString id = m_barId;
    if (id == "dodge" || id == "burn") {
        combo("range", i18n("Range:"), {i18n("Shadows"), i18n("Midtones"), i18n("Highlights")}, 1, 96);
        separator();
        field("exposure", i18n("Exposure:"), QStringLiteral("%"), 1, 100, 50);
        toggle("airbrush", "optionsbar_airbrush", i18n("Enable airbrush-style build-up effects"));
        separator();
        angleField();
        separator();
        check("protectTones", i18n("Protect Tones"), true,
              i18n("Keep shadows and highlights from clipping and colors from shifting in hue"));
    } else if (id == "sponge") {
        combo("mode", i18n("Mode:"), {i18n("Desaturate"), i18n("Saturate")}, 0, 96);
        separator();
        field("flow", i18n("Flow:"), QStringLiteral("%"), 1, 100, 50);
        if (QWidget *w = m_controls.value("flow")) w->setToolTip(i18n("Set the rate of saturation change"));
        toggle("airbrush", "optionsbar_airbrush", i18n("Enable airbrush-style build-up effects"));
        separator();
        angleField();
        separator();
        check("vibrance", i18n("Vibrance"), true,
              i18n("Change saturation less where colors are already fully saturated"));
    } else {
        QStringList modes = {i18n("Normal"), i18n("Darken"), i18n("Lighten"), i18n("Hue"),
                             i18n("Saturation"), i18n("Color"), i18n("Luminosity")};
        combo("mode", i18n("Mode:"), modes, 0, 96);
        separator();
        field("strength", i18n("Strength:"), QStringLiteral("%"), 1, 100, 50);
        separator();
        angleField();
        separator();
        check("sampleAllLayers", i18n("Sample All Layers"), false,
              i18n("Use the data of all visible layers"));
        if (id == "sharpen") {
            check("protectDetail", i18n("Protect Detail"), true,
                  i18n("Enhance detail while keeping pixelation artifacts down"));
        }
        if (id == "smudge") {
            check("fingerPainting", i18n("Finger Painting"), false,
                  i18n("Start each stroke with the foreground color (Alt while dragging)"));
        }
    }
    separator();
    toggle("pressureSize", "optionsbar_pressure_size", i18n("Always use Pressure for Size. When off, Brush Preset controls pressure"));
}

void KisToolOptionsBar::buildSpotHealing()
{
    combo("mode", i18n("Mode:"),
          {i18n("Normal"), i18n("Replace"), i18n("Multiply"), i18n("Screen"), i18n("Darken"), i18n("Lighten"),
           i18n("Color"), i18n("Luminosity")}, 0, 96, {1, 2, 3, 4, 5, 6, 7});
    separator();
    radioGroup("type", i18n("Type:"), {i18n("Content-Aware"), i18n("Create Texture"), i18n("Proximity Match")},
               0, {1, 2});
    separator();
    check("sampleAllLayers", i18n("Sample All Layers"), false, i18n("Use the data of all visible layers"));
    separator();
    angleField();
    separator();
    toggle("pressureSize", "optionsbar_pressure_size", i18n("Always use Pressure for Size. When off, Brush Preset controls pressure"));
}

void KisToolOptionsBar::buildCrop()
{
    combo("ratioPreset", QString(),
          {i18n("Ratio"), i18n("W x H x Resolution"), i18n("Original Ratio"), i18n("1 : 1 (Square)"),
           i18n("4 : 5 (8 : 10)"), i18n("5 : 7"), i18n("2 : 3 (4 : 6)"), i18n("16 : 9"),
           i18n("Front Image"), i18n("4 x 5 in 300 ppi"), i18n("8.5 x 11 in 300 ppi"),
           i18n("1024 x 768 px 92 ppi"), i18n("1280 x 800 px 113 ppi"), i18n("1366 x 768 px 135 ppi")},
          0, 130);
    field("cropWidth", QString(), QString(), 0, 100000, 0, false, 56);
    iconPush("swap", "optionsbar_swap", i18n("Swaps height and width"));
    field("cropHeight", QString(), QString(), 0, 100000, 0, false, 56);
    field("resolution", QString(), i18n(" px/in"), 1, 10000, 300, false, 80);
    setOptionVisible("resolution", false);
    push("clear", i18n("Clear"), i18n("Clear the width, height and resolution"));
    separator();
    toggle("straighten", "optionsbar_straighten", i18n("Straighten the image by drawing a line on it"));
    setOptionEnabled("straighten", false);
    {
        QMenu *menu = menuButton("overlay", "optionsbar_crop_overlay", i18n("Set the overlay options for the Crop tool"));
        menuChoice(menu, "overlay", {i18n("Rule of Thirds"), i18n("Grid"), i18n("Diagonal"), i18n("Triangle"),
                                     i18n("Golden Ratio"), i18n("Golden Spiral")}, 0);
        menu->addSeparator();
        menuChoice(menu, "overlayShow", {i18n("Always Show Overlay"), i18n("Show Overlay Only While Dragging"),
                                         i18n("Never Show Overlay")}, 1);
        menu->addSeparator();
        menuItem(menu, "cycleOverlay", i18n("Cycle Overlay"));
        menuItem(menu, "cycleOrientation", i18n("Cycle Orientation"));
    }
    {
        QMenu *menu = menuButton("cropSettings", "optionsbar_settings", i18n("Set additional Crop options"));
        menuItem(menu, "classicMode", i18n("Use Classic Mode"), true, false);
        menuItem(menu, "autoCenter", i18n("Auto Center Preview"), true, true);
        menuItem(menu, "showCroppedArea", i18n("Show Cropped Area"), true, true);
        menu->addSeparator();
        menuItem(menu, "cropShield", i18n("Enable Crop Shield"), true, true);
    }
    separator();
    check("deleteCropped", i18n("Delete Cropped Pixels"), true,
          i18n("Discard the pixels outside the crop. When off, they are kept and hidden past the canvas edge."));
    check("contentAware", i18n("Content-Aware"), false,
          i18n("Fill the new canvas area that the crop adds, using the image around it"));
    setOptionEnabled("contentAware", false);
    stretch();
    commitCancel();
}

void KisToolOptionsBar::buildEyedropper()
{
    combo("sampleSize", i18n("Sample Size:"),
          {i18n("Point Sample"), i18n("3 by 3 Average"), i18n("5 by 5 Average"), i18n("11 by 11 Average"),
           i18n("31 by 31 Average"), i18n("51 by 51 Average"), i18n("101 by 101 Average")}, 0, 130);
    separator();
    combo("sample", i18n("Sample:"),
          {i18n("Current Layer"), i18n("Current & Below"), i18n("All Layers"), i18n("All Layers No Adjustments"),
           i18n("Current & Below No Adjustments")}, 2, 150);
    separator();
    check("samplingRing", i18n("Show Sampling Ring"), true,
          i18n("Show the new color over the current one around the pointer while sampling"));
}

void KisToolOptionsBar::buildRuler()
{
    readout("x", i18n("X:"));
    readout("y", i18n("Y:"));
    readout("w", i18n("W:"));
    readout("h", i18n("H:"));
    readout("a", i18n("A:"));
    readout("l1", i18n("L1:"));
    readout("l2", i18n("L2:"));
    separator();
    check("measurementScale", i18n("Use Measurement Scale"), false);
    setOptionEnabled("measurementScale", false);
    separator();
    push("straightenLayer", i18n("Straighten Layer"), i18n("Rotate the active layer so the ruler line is level"));
    push("clear", i18n("Clear"), i18n("Remove the ruler line"));
}

void KisToolOptionsBar::buildGradient()
{
    swatch("gradient", i18n("Click to edit the gradient"), 150);
    separator();
    iconGroup("shape",
              {"optionsbar_gradient_linear", "optionsbar_gradient_radial", "optionsbar_gradient_angle",
               "optionsbar_gradient_reflected", "optionsbar_gradient_diamond"},
              {i18n("Linear Gradient"), i18n("Radial Gradient"), i18n("Angle Gradient"),
               i18n("Reflected Gradient"), i18n("Diamond Gradient")}, 0);
    separator();
    addModeSlot();
    separator();
    check("reverse", i18n("Reverse"), false, i18n("Reverse the order of colors in the gradient"));
    check("dither", i18n("Dither"), true, i18n("Create a smoother blend with less banding"));
    check("transparency", i18n("Transparency"), true, i18n("Use the gradient's transparency mask"));
}

void KisToolOptionsBar::buildFill()
{
    combo("source", QString(), {i18n("Foreground"), i18n("Pattern")}, 0, 100);
    if (QWidget *w = m_controls.value("source")) w->setToolTip(i18n("Set source for fill area"));
    swatch("pattern", i18n("Pattern picker"), 52);
    setOptionEnabled("pattern", false);
    separator();
    addModeSlot();
    separator();
    field("tolerance", i18n("Tolerance:"), QString(), 0, 255, 32, false, 36);
    if (QWidget *w = m_controls.value("tolerance")) w->setToolTip(i18n("Range of colors to fill"));
    check("antiAlias", i18n("Anti-alias"), true);
    check("contiguous", i18n("Contiguous"), true, i18n("Fill only contiguous pixels"));
    check("allLayers", i18n("All Layers"), false, i18n("Fill composite image"));
}

void KisToolOptionsBar::buildFillExtra()
{
    addModeSlot();
}

void KisToolOptionsBar::pathButtons(bool shapeMenus)
{
    {
        QMenu *menu = menuButton("pathOperations", "optionsbar_path_operations", i18n("Path operations"));
        // index = KisShapeLayerUtils::PathOperation + 1
        menuChoice(menu, "pathOperation", {i18n("New Layer"), i18n("Combine Shapes"), i18n("Subtract Front Shape"),
                                           i18n("Intersect Shape Areas"), i18n("Exclude Overlapping Shapes")}, 0);
        if (shapeMenus) setItemEnabled("pathOperation", 0, false);
        menu->addSeparator();
        menuItem(menu, "mergeComponents", i18n("Merge Shape Components"));
    }
    {
        QMenu *menu = menuButton("pathAlignment", "optionsbar_path_alignment", i18n("Path alignment"));
        menuItem(menu, "alignLeft", i18n("Align Left Edges"));
        menuItem(menu, "alignHCenter", i18n("Align Horizontal Centers"));
        menuItem(menu, "alignRight", i18n("Align Right Edges"));
        menuItem(menu, "alignTop", i18n("Align Top Edges"));
        menuItem(menu, "alignVCenter", i18n("Align Vertical Centers"));
        menuItem(menu, "alignBottom", i18n("Align Bottom Edges"));
        menu->addSeparator();
        menuItem(menu, "distributeWidth", i18n("Distribute Widths"));
        menuItem(menu, "distributeHeight", i18n("Distribute Heights"));
        menu->addSeparator();
        menuChoice(menu, "alignTo", {i18n("Align To Selection"), i18n("Align To Canvas")}, 0);
    }
    {
        QMenu *menu = menuButton("pathArrangement", "optionsbar_path_arrangement", i18n("Path arrangement"));
        menuItem(menu, "toFront", i18n("Bring Shape To Front"));
        menuItem(menu, "forward", i18n("Bring Shape Forward"));
        menuItem(menu, "backward", i18n("Send Shape Backward"));
        menuItem(menu, "toBack", i18n("Send Shape To Back"));
    }
}

void KisToolOptionsBar::buildPen(bool freeform)
{
    combo("toolMode", QString(), {i18n("Shape"), i18n("Path")}, 1, 80);
    if (QWidget *w = m_controls.value("toolMode")) w->setToolTip(i18n("Pick tool mode"));
    separator();
    beginGroup("pathGroup");
    label(i18n("Make:"));
    push("makeSelection", i18n("Selection..."), i18n("Make a selection from the path"));
    push("makeMask", i18n("Mask"), i18n("Make a vector mask from the path"));
    push("makeShape", i18n("Shape"), i18n("Make a shape layer from the path"));
    separator();
    endGroup();
    shapeStyleControls();
    pathButtons(false);
    {
        QMenu *menu = menuButton("pathSettings", "optionsbar_settings", i18n("Set additional path and shape options"));
        if (freeform) {
            menuItem(menu, "curveFit", i18n("Curve Fit: 2 px"), false, false, false);
            menuItem(menu, "magneticSettings", i18n("Magnetic Width, Contrast and Frequency..."));
        } else {
            menuItem(menu, "rubberBand", i18n("Rubber Band"), true, false);
        }
    }
    separator();
    if (freeform) {
        check("magnetic", i18n("Magnetic"), false, i18n("Snap the path to edges in the image as you draw"));
    } else {
        check("autoAddDelete", i18n("Auto Add/Delete"), true,
              i18n("Click a segment to add an anchor point, click a point to delete it"));
    }
    check("alignEdges", i18n("Align Edges"), true, i18n("Snap shape edges to the pixel grid"));
    setOptionEnabled("alignEdges", false);
}

void KisToolOptionsBar::buildPathSelect()
{
    combo("selectFrom", i18n("Select:"), {i18n("Active Layers"), i18n("All Layers")}, 0, 110);
    separator();
    pathButtons(true);
    menuButton("pathSettings", "optionsbar_settings", i18n("Set additional path and shape options"));
    separator();
    check("constrainDragging", i18n("Constrain Path Dragging"), false,
          i18n("Keep the neighbouring segments in shape while dragging a segment"));
    check("alignEdges", i18n("Align Edges"), true, i18n("Snap shape edges to the pixel grid"));
    setOptionEnabled("alignEdges", false);
}

void KisToolOptionsBar::buildShape()
{
    combo("toolMode", QString(), {i18n("Shape"), i18n("Path"), i18n("Pixels")}, 0, 80);
    if (QWidget *w = m_controls.value("toolMode")) w->setToolTip(i18n("Pick tool mode"));
    separator();
    shapeStyleControls();
    beginGroup("pathGroup");
    label(i18n("Make:"));
    push("makeSelection", i18n("Selection..."), i18n("Make a selection from the path"));
    push("makeMask", i18n("Mask"), i18n("Make a vector mask from the path"));
    push("makeShape", i18n("Shape"), i18n("Make a shape layer from the path"));
    separator();
    endGroup();
    beginGroup("pixelsGroup");
    addModeSlot();
    check("antiAlias", i18n("Anti-alias"), true);
    separator();
    endGroup();
    pathButtons(false);
    {
        QMenu *menu = menuButton("geometry", "optionsbar_settings", i18n("Set additional shape and path options"));
        if (m_barId == "line") {
            menuItem(menu, "arrowStart", i18n("Arrowheads: Start"), true, false);
            menuItem(menu, "arrowEnd", i18n("Arrowheads: End"), true, false);
        } else if (m_barId == "polygon") {
            menuItem(menu, "smoothCorners", i18n("Smooth Corners"), true, false);
            menuItem(menu, "starShape", i18n("Star"), true, false);
        } else {
            const bool rect = m_barId == "rectangle";
            const bool custom = m_barId == "custom";
            menuChoice(menu, "constraint", {i18n("Unconstrained"),
                                            custom ? i18n("Defined Proportions") : rect ? i18n("Square") : i18n("Circle"),
                                            i18n("Fixed Size"), i18n("Proportional")}, 0);
            menu->addSeparator();
            menuItem(menu, "fromCenter", i18n("From Center"), true, false);
        }
    }
    if (m_barId == "rectangle") {
        separator();
        field("radius", i18n("Radius:"), i18n(" px"), 0, 1000, 0, false, 44);
    } else if (m_barId == "polygon") {
        separator();
        field("sides", i18n("Sides:"), QString(), 3, 100, 5, false, 36);
    } else if (m_barId == "line") {
        separator();
        field("weight", i18n("Weight:"), i18n(" px"), 1, 1000, 1, false, 44);
    } else if (m_barId == "custom") {
        separator();
        label(i18n("Shape:"));
        swatch("customShape", i18n("Click to open the Custom Shape picker"), 52);
    }
    separator();
    check("alignEdges", i18n("Align Edges"), true, i18n("Snap shape edges to the pixel grid"));
    setOptionEnabled("alignEdges", false);
}

void KisToolOptionsBar::buildHand()
{
    check("scrollAll", i18n("Scroll All Windows"), false, i18n("Scroll every open document together"));
    separator();
    push("zoom100", i18n("100%"), i18n("View the image at 100%"));
    push("fitScreen", i18n("Fit Screen"), i18n("Fit the whole image in the window"));
    push("fillScreen", i18n("Fill Screen"), i18n("Fill the window with the image"));
}

void KisToolOptionsBar::buildZoom()
{
    iconGroup("zoomOut", {"optionsbar_zoom_in", "optionsbar_zoom_out"}, {i18n("Zoom in"), i18n("Zoom out")}, 0);
    separator();
    check("resizeWindows", i18n("Resize Windows to Fit"), false,
          i18n("Resize floating document windows as you zoom"));
    check("zoomAll", i18n("Zoom All Windows"), false, i18n("Zoom every open document together"));
    check("scrubby", i18n("Scrubby Zoom"), true, i18n("Drag left to zoom out, right to zoom in"));
    separator();
    push("zoom100", i18n("100%"), i18n("View the image at 100%"));
    push("fitScreen", i18n("Fit Screen"), i18n("Fit the whole image in the window"));
    push("fillScreen", i18n("Fill Screen"), i18n("Fill the window with the image"));
}

void KisToolOptionsBar::buildRotateView()
{
    field("rotation", i18n("Rotation Angle:"), QStringLiteral("°"), -180, 180, 0, false, 44);
    separator();
    push("resetView", i18n("Reset View"), i18n("Turn the view back to 0°"));
    separator();
    check("rotateAll", i18n("Rotate All Windows"), false, i18n("Rotate every open document together"));
}

void KisToolOptionsBar::buildArtboard()
{
    // the Size list mirrors IsArtboards::presets(); the owner fills it
    combo("size", i18n("Size:"), {i18nc("artboard size", "Custom")}, 0, 160);
    field("width", i18n("W:"), i18n(" px"), 1, 30000, 1080, false, 64);
    iconPush("swap", "optionsbar_swap", i18n("Swaps height and width"));
    field("height", i18n("H:"), i18n(" px"), 1, 30000, 1920, false, 64);
    separator();
    iconPush("portrait", "artboard_portrait", i18n("Make Portrait"));
    iconPush("landscape", "artboard_landscape", i18n("Make Landscape"));
    separator();
    iconPush("addArtboard", "artboard_add", i18n("Add New Artboard"));
    separator();
    QMenu *menu = menuButton("artboardSettings", "optionsbar_settings", i18n("Set additional artboard options"));
    menuItem(menu, "autoNest", i18n("Auto-nest Layers"), true, true);
    menuItem(menu, "autoSize", i18n("Auto-size Canvas"), true, true);
    menuItem(menu, "keepRelative", i18n("Keep relative positioning during reordering"), true, true);
    menu->addSeparator();
    QMenu *bg = menu->addMenu(i18n("New Artboard Background"));
    menuChoice(bg, "newBackground", {i18n("White"), i18n("Black"), i18n("Transparent")}, 0);
}

void KisToolOptionsBar::buildFrame()
{
    iconGroup("frameShape", {"tool_frame", "frame_ellipse"},
              {i18n("Create a new rectangular frame"), i18n("Create a new elliptical frame")}, 0);
}

void KisToolOptionsBar::buildMagnetic()
{
    // goes right after the selection bar's Anti-alias while Magnetic Lasso is on
    m_layout->setContentsMargins(0, 0, 0, 0);
    separator();
    field("width", i18n("Width:"), i18n(" px"), 1, 256, 10, false, 40);
    field("contrast", i18n("Contrast:"), QStringLiteral("%"), 1, 100, 10, false, 40);
    field("frequency", i18n("Frequency:"), QString(), 0, 100, 57, false, 36);
    toggle("pressureWidth", "optionsbar_pressure_size", i18n("Use tablet pressure to change the pen width"));
}

void KisToolOptionsBar::buildExtra()
{
    // tools kept from Krita that the classic editor does not have
    push("toolOptions", i18n("Tool Options..."), i18n("Show this tool's settings in the Tool Options panel"));
}

// ---------------------------------------------------------------------------
// values

bool KisToolOptionsBar::hasOption(const QString &key) const
{
    return m_controls.contains(key) || m_groups.contains(key) || m_actions.contains(key) || m_choices.contains(key);
}

QVariant KisToolOptionsBar::option(const QString &key) const
{
    if (QButtonGroup *g = m_groups.value(key)) return g->checkedId();
    if (QAction *a = m_actions.value(key)) return a->isChecked();
    if (m_choices.contains(key)) {
        const QList<QAction *> &list = m_choices[key];
        for (int i = 0; i < list.size(); ++i) {
            if (list[i]->isChecked()) return i;
        }
        return -1;
    }
    QWidget *w = m_controls.value(key);
    if (auto *f = dynamic_cast<KisOptionsBarField *>(w)) return f->value();
    if (auto *c = qobject_cast<QCheckBox *>(w)) return c->isChecked();
    if (auto *c = qobject_cast<QComboBox *>(w)) return c->currentIndex();
    if (auto *b = qobject_cast<QToolButton *>(w)) return b->isChecked();
    if (auto *l = qobject_cast<QLabel *>(w)) return l->text();
    return QVariant();
}

QToolButton *KisToolOptionsBar::button(const QString &key) const
{
    return qobject_cast<QToolButton *>(m_controls.value(key));
}

void KisToolOptionsBar::setSwatch(const QString &key, const QImage &image)
{
    QToolButton *b = button(key);
    if (!b) return;
    const QSize size = b->iconSize();
    QPixmap pix(size * b->devicePixelRatioF());
    pix.setDevicePixelRatio(b->devicePixelRatioF());
    pix.fill(Qt::transparent);
    QPainter p(&pix);
    // a checkerboard under the swatch so transparency shows
    const int cell = 4;
    for (int y = 0; y < size.height(); y += cell) {
        for (int x = 0; x < size.width(); x += cell) {
            p.fillRect(x, y, cell, cell, ((x + y) / cell) % 2 ? QColor(204, 204, 204) : Qt::white);
        }
    }
    if (!image.isNull()) {
        if (image.width() <= 64 && image.height() <= 64) {
            p.drawTiledPixmap(QRect(QPoint(), size), QPixmap::fromImage(image));
        } else {
            p.drawImage(QRect(QPoint(), size), image);
        }
    }
    p.setPen(QColor(0, 0, 0, 160));
    p.drawRect(QRect(QPoint(), size).adjusted(0, 0, -1, -1));
    p.end();
    b->setIcon(QIcon(pix));
}

void KisToolOptionsBar::setOption(const QString &key, const QVariant &value)
{
    if (QButtonGroup *g = m_groups.value(key)) {
        if (QAbstractButton *b = g->button(value.toInt())) b->setChecked(true);
        return;
    }
    if (QAction *a = m_actions.value(key)) {
        a->setChecked(value.toBool());
        return;
    }
    if (m_choices.contains(key)) {
        if (QAction *a = m_choices[key].value(value.toInt())) a->setChecked(true);
        return;
    }
    QWidget *w = m_controls.value(key);
    if (!w) return;
    const QSignalBlocker blocker(w);
    if (auto *f = dynamic_cast<KisOptionsBarField *>(w)) {
        f->setValue(value.toReal());
    } else if (auto *c = qobject_cast<QCheckBox *>(w)) {
        c->setChecked(value.toBool());
    } else if (auto *c = qobject_cast<QComboBox *>(w)) {
        c->setCurrentIndex(value.toInt());
    } else if (auto *b = qobject_cast<QToolButton *>(w)) {
        b->setChecked(value.toBool());
    } else if (auto *l = qobject_cast<QLabel *>(w)) {
        l->setText(value.toString());
    }
}

void KisToolOptionsBar::setOptionEnabled(const QString &key, bool enabled)
{
    if (QWidget *w = m_controls.value(key)) w->setEnabled(enabled);
    if (QAction *a = m_actions.value(key)) a->setEnabled(enabled);
    for (QWidget *w : m_extras.value(key)) w->setEnabled(enabled);
}

void KisToolOptionsBar::setOptionVisible(const QString &key, bool visible)
{
    if (QWidget *w = m_controls.value(key)) w->setVisible(visible);
    for (QWidget *w : m_extras.value(key)) w->setVisible(visible);
}

void KisToolOptionsBar::setItemEnabled(const QString &key, int index, bool enabled)
{
    if (m_choices.contains(key)) {
        if (QAction *a = m_choices[key].value(index)) a->setEnabled(enabled);
        return;
    }
    if (auto *c = qobject_cast<QComboBox *>(m_controls.value(key))) {
        if (QStandardItemModel *model = qobject_cast<QStandardItemModel *>(c->model())) {
            if (QStandardItem *item = model->item(index)) item->setEnabled(enabled);
        }
    }
    if (QButtonGroup *g = m_groups.value(key)) {
        if (QAbstractButton *b = g->button(index)) b->setEnabled(enabled);
    }
}
