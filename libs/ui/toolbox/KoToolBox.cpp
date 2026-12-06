/*
 * SPDX-FileCopyrightText: 2005-2009 Thomas Zander <zander@kde.org>
 * SPDX-FileCopyrightText: 2009 Peter Simonsson <peter.simonsson@gmail.com>
 * SPDX-FileCopyrightText: 2010 Cyrille Berger <cberger@cberger.net>
 * SPDX-FileCopyrightText: 2022 Alvin Wong <alvin@alvinhc.com>
 * SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

#include "KoToolBox_p.h"
#include "KoToolBoxButton_p.h"
#include "KoToolBoxEditDialog_p.h"
#include "KoToolBoxWidgets_p.h"
#include "kis_assert.h"

#include <algorithm>

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QHash>
#include <QMenu>
#include <QPainter>
#include <QPointer>
#include <QScreen>
#include <QSet>
#include <QStyle>
#include <QTimer>

#include <klocalizedstring.h>
#include <WidgetsDebug.h>
#include <kconfiggroup.h>
#include <ksharedconfig.h>
#include <KisPortingUtils.h>
#include <KoIcon.h>

#include <kactioncollection.h>
#include <kis_action_registry.h>
#include <KisViewManager.h>
#include <KoCanvasController.h>
#include <KoCanvasBase.h>
#include <KoShapeLayer.h>
#include <kis_canvas_resource_provider.h>
#include <kis_canvas2.h>
#include <kis_display_color_converter.h>
#include <kis_image.h>
#include <kis_group_layer.h>
#include <kis_selection_mask.h>
#include <kis_node_manager.h>

using namespace KoToolBoxGroups;


namespace
{
const int SEPARATOR_GAP = 7;

const char FAMILY_PREFIX[] = "toolfamily_";
const char CYCLE_SUFFIX[] = "_cycle";
const char QUICK_MASK_ACTION[] = "toggle_quick_mask";
const char SCREEN_MODE_ACTION[] = "cycle_screen_mode";
const char EDIT_TOOLBAR_ACTION[] = "edit_toolbar";

enum ScreenMode {
    StandardScreen = 0,
    FullScreenWithMenu,
    FullScreen
};

// ImageStudio: the classic editor's tool glyphs fill about 18px boxes in
// 26px tall cells at any display scale; Krita's 22px icons for wide screens
// are dropped.
int buttonSize(int screen)
{
    KIS_SAFE_ASSERT_RECOVER_RETURN_VALUE(screen < QGuiApplication::screens().size() && screen >= 0, 16);

    QRect rc = QGuiApplication::screens().at(screen)->availableGeometry();
    if (rc.width() <= 1024) {
        return 12;
    }
    else if (rc.width() <= 1377) {
        return 14;
    }
    return 18;
}

// Padding around each tool icon, down the toolbox and across it; cells are
// a little wider than tall, as in the classic editor
int cellMargin(int iconSize)
{
    return iconSize == 18 ? 8 : 10;
}
const int CELL_EXTRA_ACROSS = 7;
// Extra room on the trailing side, measured from the classic editor's
// toolbox (its right margin is wider than its left)
const int TRAILING_PAD = 3;

// Saved icon sizes from before the classic-editor sizing are ignored
const int ICON_SIZE_VERSION = 2;

QString stripAccelerator(QString text)
{
    // "&&" is a literal ampersand, a single "&" marks the accelerator
    text.replace(QLatin1String("&&"), QString(QChar(0x1)));
    text.remove(QLatin1Char('&'));
    text.replace(QChar(0x1), QLatin1Char('&'));
    return text;
}
}

class KoToolBox::Private
{
public:
    QHash<QString, KoToolAction *> toolsById;
    QStringList installedTools;             ///< in KoToolManager order
    Layout layout;                          ///< normalized

    QList<QList<KoToolBoxButton *>> blocks; ///< group buttons, per block
    KoToolBoxButton *moreButton {nullptr};
    QAction *editToolbarMenuAction {nullptr};

    KoToolBoxColorSwatch *swatch {nullptr};
    KoToolBoxGlyphButton *quickMaskButton {nullptr};
    KoToolBoxGlyphButton *screenModeButton {nullptr};
    QMenu *screenModeMenu {nullptr};
    QList<QAction *> screenModeMenuActions;

    QList<int> separators;                  ///< along-axis positions
    int breadth {0};                        ///< lanes * cell
    int lengthHint {0};

    QSet<QString> hiddenTools;
    QSet<QString> disabledTools;
    QHash<QString, QString> lastToolOfFamily;

    QPointer<KisViewManager> viewManager;
    QHash<QString, QAction *> familyActions;      ///< family id -> letter action
    QHash<QString, QAction *> familyCycleActions; ///< family id -> Shift+letter action
    QAction *quickMaskAction {nullptr};
    QPointer<QAction> globalSelectionMaskAction;
    QAction *screenModeAction {nullptr};

    bool floating {false};
    bool useShiftForToolSwitch {true};
    int iconSize {0};
    int lanes {1};
    QMap<QAction*,int> contextIconSizes;
    QAction *defaultIconSizeAction {0};
    Qt::Orientation orientation {Qt::Vertical};

    int cell() const { return iconSize + cellMargin(iconSize); }
    int cellAcross() const { return cell() + CELL_EXTRA_ACROSS; }

    QAction *collectionAction(const QString &name) const
    {
        if (!viewManager) return nullptr;
        return viewManager->actionCollection()->action(name);
    }

    /// family tools in toolbox order (as arranged by the user), installed only
    QList<KoToolAction *> familyTools(const Family &family) const
    {
        QList<KoToolAction *> result;
        const QStringList order = layout.allTools();
        QStringList ids = family.tools;
        std::stable_sort(ids.begin(), ids.end(), [&](const QString &a, const QString &b) {
            return order.indexOf(a) < order.indexOf(b);
        });
        Q_FOREACH (const QString &id, ids) {
            if (KoToolAction *tool = toolsById.value(id)) {
                if (!hiddenTools.contains(id)) {
                    result << tool;
                }
            }
        }
        return result;
    }

    const Family *familyById(const QString &id) const
    {
        for (const Family &f : families()) {
            if (f.id == id) return &f;
        }
        return nullptr;
    }

    QString toolName(const KoToolAction *tool) const
    {
        const QString name = displayName(tool->id());
        if (!name.isEmpty()) return name;
        // some tool actions have no <text>, only a tooltip
        if (QAction *a = collectionAction(tool->id())) {
            const QString text = stripAccelerator(a->text());
            if (!text.isEmpty()) return text;
        }
        return tool->toolTip();
    }

    /// the family letter if the tool has one (what the flyout shows), else the tool's own shortcut
    QString familyShortcutText(const KoToolAction *tool) const
    {
        if (const Family *f = familyOfTool(tool->id())) {
            if (QAction *familyAction = familyActions.value(f->id)) {
                return familyAction->shortcut().toString(QKeySequence::NativeText);
            }
            return f->letter.isNull() ? QString() : QString(f->letter);
        }
        return QString();
    }

    QString ownShortcutText(const KoToolAction *tool) const
    {
        QAction *own = collectionAction(tool->id());
        return own ? own->shortcut().toString(QKeySequence::NativeText) : QString();
    }

    QString toolShortcutText(const KoToolAction *tool) const
    {
        const QString letter = familyShortcutText(tool);
        return letter.isEmpty() ? ownShortcutText(tool) : letter;
    }

    KoToolBoxButton *buttonForTool(const QString &id) const
    {
        Q_FOREACH (const QList<KoToolBoxButton *> &block, blocks) {
            Q_FOREACH (KoToolBoxButton *button, block) {
                if (button->containsTool(id)) return button;
            }
        }
        return nullptr;
    }

    QList<KoToolBoxButton *> allButtons() const
    {
        QList<KoToolBoxButton *> result;
        Q_FOREACH (const QList<KoToolBoxButton *> &block, blocks) {
            result << block;
        }
        return result;
    }
};

KoToolBox::KoToolBox()
    : d(new Private)
{
    // Get screen the widget exists in, but fall back to primary screen if invalid.
    const int widgetsScreen = KisPortingUtils::getScreenNumberForWidget(QApplication::activeWindow());
    const int primaryScreen = 0; //In QT, primary screen should always be the first index of QGuiApplication::screens()
    const int screen = (widgetsScreen >= 0 && widgetsScreen < QGuiApplication::screens().size()) ? widgetsScreen : primaryScreen;
    const int toolbuttonSize = buttonSize(screen);
    KConfigGroup cfg =  KSharedConfig::openConfig()->group("KoToolBox");
    d->iconSize = cfg.readEntry("iconSizeVersion", 0) >= ICON_SIZE_VERSION
        ? cfg.readEntry("iconSize", toolbuttonSize) : toolbuttonSize;
    d->lanes = qBound(1, cfg.readEntry("lanes", 1), 2);
    d->useShiftForToolSwitch = cfg.readEntry("useShiftForToolSwitch", true);

    Q_FOREACH (KoToolAction *toolAction, KoToolManager::instance()->toolActionList()) {
        d->toolsById.insert(toolAction->id(), toolAction);
        d->installedTools << toolAction->id();
    }
    d->layout = normalized(loadLayout(), d->installedTools);

    // the "..." button: extra tools and Edit Toolbar
    d->moreButton = new KoToolBoxButton(this);
    d->moreButton->setMoreButton(true);
    d->editToolbarMenuAction = new QAction(i18n("Edit Toolbar..."), this);
    connect(d->editToolbarMenuAction, SIGNAL(triggered()), SLOT(editToolbar()));
    d->moreButton->setExtraMenuActions({d->editToolbarMenuAction});
    connect(d->moreButton, &KoToolBoxButton::toolPicked, this, [this](KoToolAction *tool) {
        activateTool(tool->id());
    });

    d->quickMaskButton = new KoToolBoxGlyphButton(KoToolBoxGlyphButton::QuickMask, this);
    d->quickMaskButton->setCheckable(true);
    d->quickMaskButton->setToolTip(i18n("Edit in Quick Mask Mode"));

    d->screenModeButton = new KoToolBoxGlyphButton(KoToolBoxGlyphButton::ScreenStandard, this);
    d->screenModeMenu = new QMenu(this);
    KoToolBoxButton::applyFlyoutStyle(d->screenModeMenu);
    QActionGroup *screenGroup = new QActionGroup(d->screenModeMenu);
    const QList<QPair<QString, KoToolBoxGlyphButton::Glyph>> modes = {
        {i18n("Standard Screen Mode"), KoToolBoxGlyphButton::ScreenStandard},
        {i18n("Full Screen Mode with Menu Bar"), KoToolBoxGlyphButton::ScreenFullWithMenu},
        {i18n("Full Screen Mode"), KoToolBoxGlyphButton::ScreenFull},
    };
    for (int i = 0; i < modes.size(); ++i) {
        QAction *a = d->screenModeMenu->addAction(
            KoToolBoxGlyphButton::glyphIcon(modes[i].second, palette().color(QPalette::WindowText), 16),
            modes[i].first);
        a->setCheckable(true);
        a->setIconVisibleInMenu(true);
        a->setActionGroup(screenGroup);
        a->setData(i);
        connect(a, &QAction::triggered, this, [this, i]() {
            QAction *fullscreen = d->collectionAction("fullscreen");
            QAction *canvasOnly = d->collectionAction("view_show_canvas_only");
            if (!fullscreen || !canvasOnly) return;
            // canvas-only mode makes the window full screen by itself
            switch (i) {
            case StandardScreen:
                if (canvasOnly->isChecked()) canvasOnly->trigger();
                if (fullscreen->isChecked()) fullscreen->trigger();
                break;
            case FullScreenWithMenu:
                if (canvasOnly->isChecked()) canvasOnly->trigger();
                if (!fullscreen->isChecked()) fullscreen->trigger();
                break;
            case FullScreen:
                if (!canvasOnly->isChecked()) canvasOnly->trigger();
                break;
            }
            slotUpdateScreenModeButton();
            // The title bar and its window buttons go away in the full screen
            // modes; say how to get back, as the classic editor does.
            if (i != StandardScreen && d->viewManager) {
                d->viewManager->showFloatingMessage(
                    i18n("%1. Press F to switch screen modes and return to Standard Screen Mode.",
                         i == FullScreen ? i18n("Full Screen Mode") : i18n("Full Screen Mode with Menu Bar")),
                    QIcon(), 4500, KisFloatingMessage::High);
            }
        });
        d->screenModeMenuActions << a;
    }
    d->screenModeButton->setFlyout(d->screenModeMenu);
    d->screenModeButton->setToolTip(i18n("Change Screen Mode"));
    connect(d->screenModeButton, SIGNAL(clicked()), SLOT(slotCycleScreenMode()));

    rebuildButtons();
    applyIconSize();

    // Update visibility of buttons
    setButtonsVisible(QList<QString>());

    connect(KoToolManager::instance(), SIGNAL(changedTool(KoCanvasController*)),
            this, SLOT(setActiveTool(KoCanvasController*)));
    connect(KoToolManager::instance(), SIGNAL(currentLayerChanged(const KoCanvasController*,const KoShapeLayer*)),
            this, SLOT(setCurrentLayer(const KoCanvasController*,const KoShapeLayer*)));
    connect(KoToolManager::instance(), SIGNAL(toolCodesSelected(QList<QString>)), this, SLOT(setButtonsVisible(QList<QString>)));
    connect(KoToolManager::instance(),
            SIGNAL(addedTool(KoToolAction*,KoCanvasController*)),
            this, SLOT(toolAdded(KoToolAction*,KoCanvasController*)));
    connect(KisActionRegistry::instance(), SIGNAL(shortcutsUpdated()), this, SLOT(slotUpdateShortcutTexts()));
}

KoToolBox::~KoToolBox()
{
    delete d;
}

void KoToolBox::rebuildButtons()
{
    KConfigGroup cfg = KSharedConfig::openConfig()->group("KoToolBox");
    const QStringList remembered = cfg.readEntry("groupCurrentTools", QStringList());

    QString activeId = KoToolManager::instance()->activeToolId();

    qDeleteAll(d->allButtons());
    d->blocks.clear();

    auto nameFunc = [this](const KoToolAction *tool) {
        return d->toolName(tool);
    };
    auto shortcutFunc = [this](const KoToolAction *tool) {
        return d->toolShortcutText(tool);
    };

    Q_FOREACH (const Block &block, d->layout.blocks) {
        QList<KoToolBoxButton *> buttons;
        Q_FOREACH (const Group &group, block) {
            QList<KoToolAction *> tools;
            Q_FOREACH (const QString &id, group) {
                if (KoToolAction *tool = d->toolsById.value(id)) {
                    tools << tool;
                }
            }
            if (tools.isEmpty()) continue;

            KoToolBoxButton *button = new KoToolBoxButton(this);
            button->setTextProvider(nameFunc, shortcutFunc);
            button->setTools(tools);
            button->setIconSize(QSize(d->iconSize, d->iconSize));
            Q_FOREACH (const QString &id, group) {
                if (id == activeId || remembered.contains(id)) {
                    button->setCurrentTool(id);
                    if (id == activeId) break;
                }
            }
            Q_FOREACH (const QString &id, group) {
                button->setToolHidden(id, d->hiddenTools.contains(id));
            }
            connect(button, &KoToolBoxButton::toolClicked, this, [this](KoToolAction *tool) {
                activateTool(tool->id());
            });
            connect(button, &KoToolBoxButton::toolPicked, this, [this](KoToolAction *tool) {
                activateTool(tool->id());
            });
            button->show();
            buttons << button;
        }
        if (!buttons.isEmpty()) {
            d->blocks << buttons;
        }
    }

    // the "..." flyout lists the extra tools
    QList<KoToolAction *> extras;
    Q_FOREACH (const QString &id, d->layout.extraTools) {
        if (KoToolAction *tool = d->toolsById.value(id)) {
            extras << tool;
        }
    }
    d->moreButton->setTextProvider(nameFunc, shortcutFunc);
    d->moreButton->setTools(extras);
    d->moreButton->setVisible(d->layout.showEditButton);

    if (d->swatch) d->swatch->setVisible(d->layout.showColorSwatches);
    d->quickMaskButton->setVisible(d->layout.showQuickMask);
    d->screenModeButton->setVisible(d->layout.showScreenMode);

    setActiveTool(nullptr);
    doLayout();
}

void KoToolBox::applyIconSize()
{
    const QSize size(d->iconSize, d->iconSize);
    Q_FOREACH (KoToolBoxButton *button, d->allButtons()) {
        button->setIconSize(size);
    }
    d->moreButton->setIconSize(size);
    d->quickMaskButton->setIconSize(size);
    d->screenModeButton->setIconSize(size);

    doLayout();
    updateGeometry();
    Q_EMIT preferredSizeChanged();
}

void KoToolBox::doLayout()
{
    // Positions are worked out for a vertical toolbox ("along" runs down,
    // "across" runs right) and transposed for a horizontal one.
    const int cell = d->cell();
    const int across = d->cellAcross();
    const int lanes = d->lanes;
    d->breadth = lanes * across;
    const bool vertical = d->orientation == Qt::Vertical;
    const int actualBreadth = vertical ? width() : height();
    const int offset = qMax(0, (actualBreadth - d->breadth - TRAILING_PAD) / 2);

    d->separators.clear();
    int along = 0;
    bool first = true;

    auto place = [&](QWidget *w, int a, int c, int len, int br) {
        QRect r = vertical ? QRect(offset + c, a, br, len) : QRect(a, offset + c, len, br);
        if (vertical && !isLeftToRight()) {
            r.moveLeft(width() - r.right() - 1);
        }
        w->setGeometry(r);
    };
    auto separate = [&]() {
        if (!first) {
            d->separators << along + SEPARATOR_GAP / 2;
            along += SEPARATOR_GAP;
        }
        first = false;
    };
    auto placeCells = [&](const QList<QWidget *> &widgets) {
        int lane = 0;
        Q_FOREACH (QWidget *w, widgets) {
            place(w, along, lane * across, cell, across);
            if (++lane == lanes) {
                lane = 0;
                along += cell;
            }
        }
        if (lane > 0) along += cell;
    };

    QList<QList<QWidget *>> rows;
    Q_FOREACH (const QList<KoToolBoxButton *> &block, d->blocks) {
        QList<QWidget *> visible;
        Q_FOREACH (KoToolBoxButton *button, block) {
            const bool show = !button->visibleTools().isEmpty();
            button->setVisible(show);
            if (show) visible << button;
        }
        if (!visible.isEmpty()) rows << visible;
    }
    if (d->layout.showEditButton) {
        if (rows.isEmpty()) rows << QList<QWidget *>();
        rows.last() << d->moreButton;
    }
    Q_FOREACH (const QList<QWidget *> &row, rows) {
        separate();
        placeCells(row);
    }

    if (d->swatch && d->layout.showColorSwatches) {
        separate();
        int side = lanes == 1 ? across : qRound(cell * 1.45);
        int length = side;
        if (d->orientation == Qt::Vertical && lanes == 1) {
            // one column: the default/swap icons get their own row above
            // the squares, so the slot is taller than it is wide
            length = d->swatch->heightForWidth(side);
        } else if (d->orientation == Qt::Vertical) {
            // two columns: squares a little smaller than a tool cell, the
            // icons in the free corners, as in the classic desktop editor
            side = qMin(d->breadth, KoToolBoxColorSwatch::cornerWidthForSquare(qRound(cell * 0.96)));
            length = KoToolBoxColorSwatch::cornerHeightForWidth(side);
        }
        // a little air around the swatches, as in the classic editor
        along += 4;
        place(d->swatch, along, (d->breadth - side) / 2, length, side);
        along += length + 4;
    }

    QList<QWidget *> modeButtons;
    if (d->layout.showQuickMask) modeButtons << d->quickMaskButton;
    if (d->layout.showScreenMode) modeButtons << d->screenModeButton;
    if (!modeButtons.isEmpty()) {
        separate();
        if (lanes == 1 || modeButtons.size() == 2) {
            placeCells(modeButtons);
        } else {
            place(modeButtons.first(), along, (d->breadth - across) / 2, cell, across);
            along += cell;
        }
    }

    d->lengthHint = along;
    update();
}

int KoToolBox::lengthHint() const
{
    return d->lengthHint;
}

int KoToolBox::breadthHint() const
{
    return d->lanes * d->cellAcross() + TRAILING_PAD;
}

QSize KoToolBox::sizeHint() const
{
    return d->orientation == Qt::Vertical ? QSize(breadthHint(), lengthHint())
                                          : QSize(lengthHint(), breadthHint());
}

QSize KoToolBox::minimumSizeHint() const
{
    return d->orientation == Qt::Vertical ? QSize(breadthHint(), d->cell())
                                          : QSize(d->cell(), breadthHint());
}

Qt::Orientation KoToolBox::orientation() const
{
    return d->orientation;
}

int KoToolBox::lanes() const
{
    return d->lanes;
}

void KoToolBox::setLanes(int lanes)
{
    lanes = qBound(1, lanes, 2);
    if (lanes == d->lanes) return;
    d->lanes = lanes;
    KConfigGroup cfg = KSharedConfig::openConfig()->group("KoToolBox");
    cfg.writeEntry("lanes", lanes);
    doLayout();
    updateGeometry();
    Q_EMIT preferredSizeChanged();
}

void KoToolBox::toggleLanes()
{
    setLanes(d->lanes == 1 ? 2 : 1);
}

bool KoToolBox::useShiftForToolSwitch() const
{
    return d->useShiftForToolSwitch;
}

void KoToolBox::setUseShiftForToolSwitch(bool value)
{
    d->useShiftForToolSwitch = value;
    KConfigGroup cfg = KSharedConfig::openConfig()->group("KoToolBox");
    cfg.writeEntry("useShiftForToolSwitch", value);
}

void KoToolBox::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    doLayout();
}

void KoToolBox::setViewManager(KisViewManager *viewManager)
{
    d->viewManager = viewManager;
    KisKActionCollection *actionCollection = viewManager->actionCollection();
    KisActionRegistry *registry = KisActionRegistry::instance();

    // letter and Shift+letter actions for each tool family
    for (const Family &family : families()) {
        const QString name = QLatin1String(FAMILY_PREFIX) + family.id;
        const QString cycleName = name + QLatin1String(CYCLE_SUFFIX);
        if (!d->familyActions.contains(family.id)) {
            QAction *a = registry->makeQAction(name, this);
            a->setObjectName(name);
            actionCollection->addAction(name, a);
            connect(a, SIGNAL(triggered()), SLOT(slotFamilyTriggered()));
            d->familyActions.insert(family.id, a);

            QAction *c = registry->makeQAction(cycleName, this);
            c->setObjectName(cycleName);
            actionCollection->addAction(cycleName, c);
            connect(c, SIGNAL(triggered()), SLOT(slotFamilyCycleTriggered()));
            d->familyCycleActions.insert(family.id, c);
        }
    }

    if (!d->quickMaskAction) {
        d->quickMaskAction = registry->makeQAction(QUICK_MASK_ACTION, this);
        d->quickMaskAction->setObjectName(QUICK_MASK_ACTION);
        d->quickMaskAction->setCheckable(true);
        actionCollection->addAction(QUICK_MASK_ACTION, d->quickMaskAction);
        connect(d->quickMaskAction, SIGNAL(triggered()), SLOT(slotQuickMaskTriggered()));
        d->quickMaskButton->setDefaultAction(d->quickMaskAction);
        connect(d->quickMaskAction, &QAction::toggled, this, [this]() { slotUpdateShortcutTexts(); });

        d->screenModeAction = registry->makeQAction(SCREEN_MODE_ACTION, this);
        d->screenModeAction->setObjectName(SCREEN_MODE_ACTION);
        actionCollection->addAction(SCREEN_MODE_ACTION, d->screenModeAction);
        connect(d->screenModeAction, SIGNAL(triggered()), SLOT(slotCycleScreenMode()));

        QAction *edit = registry->makeQAction(EDIT_TOOLBAR_ACTION, this);
        edit->setObjectName(EDIT_TOOLBAR_ACTION);
        actionCollection->addAction(EDIT_TOOLBAR_ACTION, edit);
        connect(edit, SIGNAL(triggered()), SLOT(editToolbar()));
    }

    // keep the screen mode button in step with the window
    static const char *const screenActions[] = {"fullscreen", "view_show_canvas_only"};
    for (const char *name : screenActions) {
        if (QAction *a = actionCollection->action(name)) {
            connect(a, SIGNAL(toggled(bool)), this, SLOT(slotUpdateScreenModeButton()), Qt::UniqueConnection);
        }
    }

    // foreground/background swatches
    if (!d->swatch) {
        KisCanvasResourceProvider *resources = viewManager->canvasResourceProvider();
        const KoColorDisplayRendererInterface *displayRenderer =
            KisDisplayColorConverter::dumbConverterInstance()->displayRendererInterface();
        d->swatch = new KoToolBoxColorSwatch(resources->fgColor(), resources->bgColor(), displayRenderer,
                                             this, viewManager->mainWindowAsQWidget());
        connect(d->swatch, SIGNAL(foregroundColorChanged(KoColor)), resources, SLOT(slotSetFGColor(KoColor)));
        connect(d->swatch, SIGNAL(backgroundColorChanged(KoColor)), resources, SLOT(slotSetBGColor(KoColor)));
        connect(resources, SIGNAL(sigFGColorChanged(KoColor)), d->swatch, SLOT(setForegroundColor(KoColor)));
        connect(resources, SIGNAL(sigBGColorChanged(KoColor)), d->swatch, SLOT(setBackgroundColor(KoColor)));
        connect(viewManager, &KisViewManager::viewChanged, d->swatch, [this]() {
            if (!d->viewManager || !d->swatch) return;
            KisCanvas2 *canvas = d->viewManager->canvasBase();
            if (canvas) {
                d->swatch->setDisplayRenderer(canvas->displayColorConverter()->displayRendererInterface());
                d->swatch->setColorSpace(canvas->image()->colorSpace());
            } else if (d->viewManager->viewCount() == 0) {
                d->swatch->setDisplayRenderer();
            }
        });
        d->swatch->setVisible(d->layout.showColorSwatches);
    }

    Q_FOREACH (KoToolAction *toolAction, KoToolManager::instance()->toolActionList()) {
        if (QAction *a = actionCollection->action(toolAction->id())) {
            connect(a, SIGNAL(changed()), this, SLOT(slotUpdateShortcutTexts()), Qt::UniqueConnection);
        } else {
            qWarning() << "Toolbox is missing an action for tool" << toolAction->id();
        }
    }

    slotUpdateShortcutTexts();
    slotUpdateScreenModeButton();
    doLayout();
}

void KoToolBox::slotUpdateShortcutTexts()
{
    Q_FOREACH (KoToolBoxButton *button, d->allButtons()) {
        button->updateToolTip();
    }
    if (d->swatch && d->viewManager) {
        QAction *swap = d->collectionAction("toggle_fg_bg");
        QAction *reset = d->collectionAction("reset_fg_bg");
        d->swatch->setShortcutTexts(swap ? swap->shortcut().toString(QKeySequence::NativeText) : QString(),
                                    reset ? reset->shortcut().toString(QKeySequence::NativeText) : QString());
    }
    if (d->screenModeAction) {
        const QString key = d->screenModeAction->shortcut().toString(QKeySequence::NativeText);
        d->screenModeButton->setToolTip(key.isEmpty() ? i18n("Change Screen Mode")
                                                      : i18n("Change Screen Mode (%1)", key));
    }
    if (d->quickMaskAction) {
        // the button shows its action's tooltip; it names the mode a click
        // switches to, like the classic editor
        const QString key = d->quickMaskAction->shortcut().toString(QKeySequence::NativeText);
        const QString name = d->quickMaskAction->isChecked() ? i18n("Edit in Standard Mode")
                                                             : i18n("Edit in Quick Mask Mode");
        const QString tip = key.isEmpty() ? name : QString("%1 (%2)").arg(name, key);
        if (d->quickMaskAction->toolTip() != tip) {
            d->quickMaskAction->setToolTip(tip);
        }
    }
}

void KoToolBox::activateTool(const QString &id)
{
    if (!d->toolsById.contains(id)) return;
    KoToolManager::instance()->switchToolRequested(id);
}

void KoToolBox::setActiveTool(KoCanvasController *canvas)
{
    Q_UNUSED(canvas);

    const QString id = KoToolManager::instance()->activeToolId();
    if (KoToolManager::instance()->isTemporarySwitch()) {
        // A tool held on a key (Move while Ctrl is down, ...) does not
        // change the toolbox, as in the classic editor.
        return;
    }
    if (id == QLatin1String("KisToolTransform")) {
        // Free Transform is a mode, as in the classic editor: the tool it was
        // started from stays highlighted, and Enter or Esc returns to it.
        return;
    }
    if (const Family *f = familyOfTool(id)) {
        d->lastToolOfFamily.insert(f->id, id);
    }

    KoToolBoxButton *active = d->buttonForTool(id);
    if (active) {
        active->setCurrentTool(id);
    }
    Q_FOREACH (KoToolBoxButton *button, d->allButtons()) {
        button->setChecked(button == active);
        button->setHighlightColor();
    }
    d->moreButton->setChecked(!active && d->moreButton->containsTool(id));
    d->moreButton->setHighlightColor();

    if (active) {
        // remember which tool each group shows, across sessions
        QStringList current;
        Q_FOREACH (KoToolBoxButton *button, d->allButtons()) {
            if (KoToolAction *tool = button->currentTool()) {
                current << tool->id();
            }
        }
        KConfigGroup cfg = KSharedConfig::openConfig()->group("KoToolBox");
        cfg.writeEntry("groupCurrentTools", current);
    }
}

void KoToolBox::slotFamilyTriggered()
{
    QAction *action = qobject_cast<QAction *>(sender());
    if (!action) return;
    const Family *family = d->familyById(d->familyActions.key(action));
    if (!family) return;

    const QList<KoToolAction *> tools = d->familyTools(*family);
    if (tools.isEmpty()) return;

    const QString activeId = KoToolManager::instance()->activeToolId();
    int activeIndex = -1;
    for (int i = 0; i < tools.size(); ++i) {
        if (tools[i]->id() == activeId) activeIndex = i;
    }

    if (activeIndex >= 0 && !d->useShiftForToolSwitch) {
        // pressing the letter again steps through the family
        activateTool(tools[(activeIndex + 1) % tools.size()]->id());
        return;
    }
    if (activeIndex >= 0) return;

    const QString last = d->lastToolOfFamily.value(family->id);
    Q_FOREACH (KoToolAction *tool, tools) {
        if (tool->id() == last) {
            activateTool(last);
            return;
        }
    }
    // nothing used yet: take what the toolbox shows for this family
    Q_FOREACH (KoToolAction *tool, tools) {
        KoToolBoxButton *button = d->buttonForTool(tool->id());
        if (button && button->currentTool() == tool) {
            activateTool(tool->id());
            return;
        }
    }
    activateTool(tools.first()->id());
}

void KoToolBox::slotFamilyCycleTriggered()
{
    QAction *action = qobject_cast<QAction *>(sender());
    if (!action) return;
    const Family *family = d->familyById(d->familyCycleActions.key(action));
    if (!family) return;

    QList<KoToolAction *> tools = d->familyTools(*family);
    // ImageStudio: as in the classic editor, Shift+M toggles only the
    // Rectangular and Elliptical marquees; Single Row/Column are picked
    // from the flyout.
    for (auto it = tools.begin(); it != tools.end();) {
        const QString id = (*it)->id();
        if (id == QLatin1String("KisToolSelectSingleRow") ||
            id == QLatin1String("KisToolSelectSingleColumn")) {
            it = tools.erase(it);
        } else {
            ++it;
        }
    }
    if (tools.isEmpty()) return;

    QString from = KoToolManager::instance()->activeToolId();
    if (familyOfTool(from) != family) {
        from = d->lastToolOfFamily.value(family->id);
    }
    int index = -1;
    for (int i = 0; i < tools.size(); ++i) {
        if (tools[i]->id() == from) index = i;
    }
    activateTool(tools[(index + 1) % tools.size()]->id());
}

void KoToolBox::slotQuickMaskTriggered()
{
    // Quick mask edits the selection as a paintable mask. Until there is a
    // dedicated overlay mode this uses the global selection mask, which
    // can be painted on like any other mask.
    if (!d->globalSelectionMaskAction) {
        d->globalSelectionMaskAction = d->collectionAction("show-global-selection-mask");
        if (d->globalSelectionMaskAction) {
            connect(d->globalSelectionMaskAction, &QAction::toggled, d->quickMaskAction, &QAction::setChecked);
        }
    }
    QAction *mask = d->globalSelectionMaskAction;
    if (!mask) {
        d->quickMaskAction->setChecked(false);
        return;
    }

    const bool on = d->quickMaskAction->isChecked();
    if (mask->isChecked() != on) {
        mask->trigger();
    }

    if (on && d->viewManager) {
        KisImageWSP image = d->viewManager->image();
        if (image) {
            KisSelectionMaskSP selectionMask = image->rootLayer()->selectionMask();
            if (selectionMask) {
                d->viewManager->nodeManager()->slotNonUiActivatedNode(selectionMask);
            }
        }
    }
}

void KoToolBox::slotCycleScreenMode()
{
    int mode = StandardScreen;
    Q_FOREACH (QAction *a, d->screenModeMenuActions) {
        if (a->isChecked()) mode = a->data().toInt();
    }
    const int next = (mode + 1) % d->screenModeMenuActions.size();
    d->screenModeMenuActions[next]->trigger();
}

void KoToolBox::slotUpdateScreenModeButton()
{
    QAction *fullscreen = d->collectionAction("fullscreen");
    QAction *canvasOnly = d->collectionAction("view_show_canvas_only");
    int mode = StandardScreen;
    if (canvasOnly && canvasOnly->isChecked()) {
        mode = FullScreen;
    } else if (fullscreen && fullscreen->isChecked()) {
        mode = FullScreenWithMenu;
    }
    d->screenModeMenuActions[mode]->setChecked(true);
    static const KoToolBoxGlyphButton::Glyph glyphs[] = {
        KoToolBoxGlyphButton::ScreenStandard,
        KoToolBoxGlyphButton::ScreenFullWithMenu,
        KoToolBoxGlyphButton::ScreenFull,
    };
    d->screenModeButton->setGlyph(glyphs[mode]);
}

void KoToolBox::setButtonsVisible(const QList<QString> &codes)
{
    Q_FOREACH (KoToolAction *tool, d->toolsById) {
        const QString code = tool->visibilityCode();
        const QString id = tool->id();

        if (code.startsWith(QLatin1String("flake/"))) {
            continue;
        }

        bool visible = true;
        bool enabled = true;
        if (code.endsWith(QLatin1String("/always"))) {
            visible = true;
            enabled = true;
        } else if (code.isEmpty()) {
            visible = true;
            enabled = codes.count() != 0;
        } else {
            visible = codes.contains(code);
        }

        if (visible) d->hiddenTools.remove(id); else d->hiddenTools.insert(id);
        if (enabled) d->disabledTools.remove(id); else d->disabledTools.insert(id);
    }

    Q_FOREACH (KoToolBoxButton *button, d->allButtons()) {
        Q_FOREACH (KoToolAction *tool, button->tools()) {
            button->setToolHidden(tool->id(), d->hiddenTools.contains(tool->id()));
        }
        KoToolAction *current = button->currentTool();
        button->setEnabled(current && !d->disabledTools.contains(current->id()));
    }
    doLayout();
    updateGeometry();
}

void KoToolBox::setCurrentLayer(const KoCanvasController *canvas, const KoShapeLayer *layer)
{
    Q_UNUSED(canvas);
    const bool enabled = layer == 0 || (layer->isShapeEditable() && layer->isVisible());
    Q_FOREACH (KoToolAction *tool, d->toolsById) {
        if (tool->visibilityCode().endsWith(QLatin1String("/always"))) {
            continue;
        }
        if (enabled) d->disabledTools.remove(tool->id()); else d->disabledTools.insert(tool->id());
    }
    Q_FOREACH (KoToolBoxButton *button, d->allButtons()) {
        KoToolAction *current = button->currentTool();
        button->setEnabled(current && !d->disabledTools.contains(current->id()));
    }
}

void KoToolBox::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    QColor line = palette().color(QPalette::Mid);
    painter.setPen(QPen(line, 1));
    const bool vertical = d->orientation == Qt::Vertical;
    const int breadth = vertical ? width() : height();
    const int inset = 3;
    const int start = qMax(0, (breadth - d->breadth) / 2) + inset;
    const int end = start + d->breadth - 2 * inset;
    Q_FOREACH (int pos, d->separators) {
        if (vertical) {
            painter.drawLine(start, pos, end, pos);
        } else {
            painter.drawLine(pos, start, pos, end);
        }
    }
}

void KoToolBox::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange) {
        Q_FOREACH (KoToolBoxButton *button, d->allButtons()) {
            button->setHighlightColor();
        }
        d->moreButton->setHighlightColor();
        d->moreButton->setMoreButton(true); // reload the icon for the new theme
        for (int i = 0; i < d->screenModeMenuActions.size(); ++i) {
            static const KoToolBoxGlyphButton::Glyph glyphs[] = {
                KoToolBoxGlyphButton::ScreenStandard,
                KoToolBoxGlyphButton::ScreenFullWithMenu,
                KoToolBoxGlyphButton::ScreenFull,
            };
            d->screenModeMenuActions[i]->setIcon(
                KoToolBoxGlyphButton::glyphIcon(glyphs[i], palette().color(QPalette::WindowText), 16));
        }
    } else if (event->type() == QEvent::LayoutDirectionChange) {
        doLayout();
    }
}

void KoToolBox::setOrientation(Qt::Orientation orientation)
{
    d->orientation = orientation;
    doLayout();
    updateGeometry();
    QTimer::singleShot(0, this, SLOT(update()));
}

void KoToolBox::setFloating(bool v)
{
    d->floating = v;
}

void KoToolBox::toolAdded(KoToolAction *toolAction, KoCanvasController *canvas)
{
    Q_UNUSED(canvas);
    if (!d->toolsById.contains(toolAction->id())) {
        d->toolsById.insert(toolAction->id(), toolAction);
        d->installedTools << toolAction->id();
        d->layout = normalized(d->layout, d->installedTools);
        rebuildButtons();
    }
    setButtonsVisible(QList<QString>());
}

void KoToolBox::applyToolLayout(const Layout &layout)
{
    d->layout = normalized(layout, d->installedTools);
    saveLayout(d->layout);
    rebuildButtons();
    applyIconSize();
}

void KoToolBox::editToolbar()
{
    KoToolBoxEditDialog::ToolInfo info;
    Q_FOREACH (KoToolAction *tool, d->toolsById) {
        KoToolBoxEditDialog::Tool t;
        t.id = tool->id();
        t.name = d->toolName(tool);
        t.icon = kisIcon(tool->iconName());
        QStringList keys;
        const QString letter = d->familyShortcutText(tool);
        const QString own = d->ownShortcutText(tool);
        if (!letter.isEmpty()) keys << letter;
        if (!own.isEmpty() && own != letter) keys << own;
        t.shortcut = keys.join(QLatin1String(", "));
        info.insert(t.id, t);
    }

    QWidget *parent = d->viewManager ? d->viewManager->mainWindowAsQWidget() : this;
    KoToolBoxEditDialog dialog(d->layout, defaultLayout(), info, d->installedTools, parent);
    if (dialog.exec() == QDialog::Accepted) {
        applyToolLayout(dialog.result());
    }
}

void KoToolBox::slotContextIconSize()
{
    QAction* action = qobject_cast<QAction*>(sender());
    if (action) {
        int iconSize = -1;
        if (action == d->defaultIconSizeAction) {
            iconSize = buttonSize(KisPortingUtils::getScreenNumberForWidget(QApplication::activeWindow()));
            QAction *action = d->contextIconSizes.key(iconSize);
            if (action) {
                action->setChecked(true);
            }
        } else if (d->contextIconSizes.contains(action)) {
            iconSize = d->contextIconSizes.value(action);
        }
        KIS_SAFE_ASSERT_RECOVER(iconSize >= 0) { iconSize = 16; }

        KConfigGroup cfg =  KSharedConfig::openConfig()->group("KoToolBox");
        cfg.writeEntry("iconSize", iconSize);
        cfg.writeEntry("iconSizeVersion", ICON_SIZE_VERSION);
        d->iconSize = iconSize;

        applyIconSize();
    }
}

void KoToolBox::setupIconSizeMenu(QMenu *menu)
{
    if (d->contextIconSizes.isEmpty()) {
        d->defaultIconSizeAction = menu->addAction(i18nc("@item:inmenu Icon size", "Default"),
                                                   this, SLOT(slotContextIconSize()));

        QActionGroup *sizeGroup = new QActionGroup(menu);
        QList<int> sizes;
        sizes << 12 << 14 << 16 << 18 << 22 << 32 << 48 << 64; //<< 96 << 128 << 192 << 256;
        Q_FOREACH (int i, sizes) {
            QAction *action = menu->addAction(i18n("%1x%2", i, i), this, SLOT(slotContextIconSize()));
            d->contextIconSizes.insert(action, i);
            action->setActionGroup(sizeGroup);
            action->setCheckable(true);
            if (d->iconSize == i) {
                action->setChecked(true);
            }
        }
    }
}

void KoToolBox::setupContextMenu(QMenu *menu)
{
    menu->addSection(i18nc("Toolbox layout", "Toolbar"));

    QActionGroup *laneGroup = new QActionGroup(menu);
    QAction *single = menu->addAction(i18n("Single Column"));
    QAction *dual = menu->addAction(i18n("Double Column"));
    single->setCheckable(true);
    dual->setCheckable(true);
    single->setActionGroup(laneGroup);
    dual->setActionGroup(laneGroup);
    connect(single, &QAction::triggered, this, [this]() { setLanes(1); });
    connect(dual, &QAction::triggered, this, [this]() { setLanes(2); });
    connect(menu, &QMenu::aboutToShow, single, [this, single, dual]() {
        single->setChecked(d->lanes == 1);
        dual->setChecked(d->lanes == 2);
    });

    QAction *shift = menu->addAction(i18n("Use Shift Key for Tool Switch"));
    shift->setCheckable(true);
    shift->setChecked(d->useShiftForToolSwitch);
    connect(shift, &QAction::toggled, this, &KoToolBox::setUseShiftForToolSwitch);

    menu->addAction(i18n("Edit Toolbar..."), this, SLOT(editToolbar()));
    menu->addAction(i18n("Restore Default Toolbar"), this, [this]() {
        applyToolLayout(defaultLayout());
    });

    menu->addSection(i18n("Icon Size"));
    setupIconSizeMenu(menu);
}

#include "moc_KoToolBoxScrollArea_p.cpp"
