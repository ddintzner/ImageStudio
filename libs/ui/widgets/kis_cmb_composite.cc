/*
 *  kis_cmb_composite.cc - part of KImageShop/Krayon/Krita
 *
 *  SPDX-FileCopyrightText: 2004 Boudewijn Rempt (boud@valdyas.org)
 *  SPDX-FileCopyrightText: 2011 Silvio Heinrich <plassy@web.de>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "kis_cmb_composite.h"

#include <KoCompositeOp.h>
#include <KoCompositeOpRegistry.h>

#include "kis_composite_ops_model.h"
#include "kis_categorized_item_delegate.h"
#include <kis_action.h>
#include <QWheelEvent>
#include "kis_action_manager.h"
#include <QStandardItemModel>
#include <QListView>
#include <KoColorSpace.h>
#include <klocalizedstring.h>
#include <QStyledItemDelegate>
#include <QPainter>
#include <QPainterPath>
#include <QMenu>
#include <QTimer>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QSet>
#include <KSharedConfig>
#include <KConfigGroup>

//////////////////////////////////////////////////////////////////////////////////////////
// ---- KisCompositeOpListWidget ------------------------------------------------------ //

KisCompositeOpListWidget::KisCompositeOpListWidget(QWidget* parent):
    KisCategorizedListView(parent),
    m_model(new KisSortedCompositeOpListModel(false, this))
{
    setModel(m_model);
    setItemDelegate(new KisCategorizedItemDelegate(this));
}

KisCompositeOpListWidget::~KisCompositeOpListWidget()
{
}

KoID KisCompositeOpListWidget::selectedCompositeOp() const {
    KoID op;

    if (m_model->entryAt(op, currentIndex())) {
        return op;
    }

    return KoCompositeOpRegistry::instance().getDefaultCompositeOp();
}

void KisCompositeOpListWidget::setCompositeOp(const KoID &id)
{
    const QModelIndex index = m_model->indexOf(id);
    if (index.isValid()) {
        setCurrentIndex(index);
    } else {
        qWarning() << "KisCompositeOpListWidget::setCompositeOp: ailed to find index for blendmode" << ppVar(id);
    }
}

//////////////////////////////////////////////////////////////////////////////////////////
// ---- KisCompositeOpComboBox -------------------------------------------------------- //

KisCompositeOpComboBox::KisCompositeOpComboBox(QWidget* parent)
    : KisCompositeOpComboBox(false, parent)
{
}

KisCompositeOpComboBox::KisCompositeOpComboBox(bool limitToLayerStyles, QWidget* parent)
    : KisSqueezedComboBox(parent),
      m_model(new KisSortedCompositeOpListModel(limitToLayerStyles, this)),
      m_allowToHidePopup(true)
{
    m_view = new KisCategorizedListView();
    m_view->setCompositeBoxControl(true);

    setMaxVisibleItems(100);
    setSizeAdjustPolicy(AdjustToContents);
    m_view->setResizeMode(QListView::Adjust);

    setToolTip(i18n("Blending Mode"));

    setModel(m_model);
    setView(m_view);
    setItemDelegate(new KisCategorizedItemDelegate(this));

    connect(m_view, SIGNAL(sigCategoryToggled(QModelIndex,bool)), SLOT(slotCategoryToggled(QModelIndex,bool)));
    connect(m_view, SIGNAL(sigEntryChecked(QModelIndex)), SLOT(slotEntryChecked(QModelIndex)));

    selectCompositeOp(KoCompositeOpRegistry::instance().getDefaultCompositeOp());
}

namespace {
const int PsOpRole = Qt::UserRole + 50;
const QString MoreModesId = QStringLiteral("imagestudio-more-modes");

bool isSeparatorIndex(const QModelIndex &index)
{
    return index.data(Qt::AccessibleDescriptionRole).toString() == QLatin1String("separator");
}

/**
 * ImageStudio: draws the flat mode list like the classic editor's menu:
 * thin divider lines, a check mark on the current mode, and an arrow on
 * the "More Modes" row.
 */
class PsModeDelegate : public QStyledItemDelegate
{
public:
    PsModeDelegate(QComboBox *combo)
        : QStyledItemDelegate(combo), m_combo(combo) {}

    void paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        if (isSeparatorIndex(index)) {
            p->save();
            QColor line = option.palette.color(QPalette::Text);
            line.setAlpha(60);
            p->setPen(line);
            const int y = option.rect.center().y();
            p->drawLine(option.rect.left() + 6, y, option.rect.right() - 6, y);
            p->restore();
            return;
        }

        QStyleOptionViewItem opt(option);
        initStyleOption(&opt, index);
        const bool enabled = opt.state & QStyle::State_Enabled;
        const bool hot = enabled && (opt.state & (QStyle::State_Selected | QStyle::State_MouseOver));

        p->save();
        p->setRenderHint(QPainter::Antialiasing, true);
        if (hot) {
            p->fillRect(opt.rect, opt.palette.brush(QPalette::Highlight));
        }
        const QColor fg = !enabled ? opt.palette.color(QPalette::Disabled, QPalette::Text)
                        : hot ? opt.palette.color(QPalette::HighlightedText)
                              : opt.palette.color(QPalette::Text);
        p->setPen(fg);
        p->setFont(opt.font);
        p->drawText(opt.rect.adjusted(LeftPad, 0, -RightPad, 0),
                    Qt::AlignVCenter | Qt::AlignLeft, opt.text);

        const int cy = opt.rect.center().y();
        if (m_combo && index.row() == m_combo->currentIndex()
                && index.data(PsOpRole).toString() != MoreModesId) {
            QPainterPath check;
            const int x = opt.rect.left() + 7;
            check.moveTo(x, cy);
            check.lineTo(x + 3, cy + 3);
            check.lineTo(x + 9, cy - 4);
            p->setPen(QPen(fg, 1.5));
            p->drawPath(check);
        }
        if (index.data(PsOpRole).toString() == MoreModesId) {
            QPainterPath arrow;
            const int x = opt.rect.right() - 12;
            arrow.moveTo(x, cy - 4);
            arrow.lineTo(x + 5, cy);
            arrow.lineTo(x, cy + 4);
            arrow.closeSubpath();
            p->fillPath(arrow, fg);
        }
        p->restore();
    }

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        if (isSeparatorIndex(index)) {
            return QSize(0, 9);
        }
        QSize s = QStyledItemDelegate::sizeHint(option, index);
        s.setHeight(qMax(22, option.fontMetrics.height() + 6));
        s.setWidth(s.width() + LeftPad + RightPad);
        return s;
    }

private:
    static constexpr int LeftPad = 24;
    static constexpr int RightPad = 22;
    QComboBox *m_combo;
};

}

KisCompositeOpComboBox::KisCompositeOpComboBox(PhotoshopPaintingModesTag, QWidget* parent)
    : KisSqueezedComboBox(parent),
      m_model(new KisSortedCompositeOpListModel(true, this)),
      m_allowToHidePopup(true)
{
    // the categorized view is kept only so the destructor has one to delete
    m_view = new KisCategorizedListView();

    setMaxVisibleItems(40);
    setSizeAdjustPolicy(AdjustToContents);
    setToolTip(i18n("Blending Mode"));

    m_psPainting = true;
    m_psModel = new QStandardItemModel(this);
    setModel(m_psModel);
    setView(new QListView(this));
    setItemDelegate(new PsModeDelegate(this));
    view()->viewport()->installEventFilter(this);
    view()->installEventFilter(this);
    connect(this, qOverload<int>(&QComboBox::highlighted), this, &KisCompositeOpComboBox::slotHighlighted);
    buildPhotoshopModes();

    selectCompositeOp(KoCompositeOpRegistry::instance().getDefaultCompositeOp());
}

KisCompositeOpComboBox::KisCompositeOpComboBox(PhotoshopLayerModesTag, bool moreModes, QWidget* parent)
    : KisSqueezedComboBox(parent),
      m_model(new KisSortedCompositeOpListModel(true, this)),
      m_allowToHidePopup(true)
{
    m_view = new KisCategorizedListView();

    setMaxVisibleItems(45);
    setSizeAdjustPolicy(AdjustToContents);
    setToolTip(i18n("Set the blending mode for the layer"));

    m_psPainting = false;
    m_moreModes = moreModes;
    m_psModel = new QStandardItemModel(this);
    setModel(m_psModel);
    setView(new QListView(this));
    setItemDelegate(new PsModeDelegate(this));
    // installed after the combo's own popup filters, so these run first
    view()->viewport()->installEventFilter(this);
    view()->installEventFilter(this);
    connect(this, qOverload<int>(&QComboBox::highlighted), this, &KisCompositeOpComboBox::slotHighlighted);
    buildPhotoshopModes();

    m_moreHoverTimer = new QTimer(this);
    m_moreHoverTimer->setSingleShot(true);
    m_moreHoverTimer->setInterval(250);
    connect(m_moreHoverTimer, &QTimer::timeout, this, [this]() {
        const int more = moreModesRow();
        if (more >= 0 && view()->isVisible() && view()->currentIndex().row() == more) {
            showMoreModesMenu();
        }
    });

    selectCompositeOp(KoCompositeOpRegistry::instance().getDefaultCompositeOp());
}

void KisCompositeOpComboBox::setPassThroughShown(bool shown)
{
    if (!m_psModel || shown == m_passThroughShown) return;
    m_passThroughShown = shown;

    const bool blocked = blockSignals(true);
    if (shown) {
        QStandardItem *item = new QStandardItem(i18n("Pass Through"));
        item->setData(COMPOSITE_PASS_THROUGH, PsOpRole);
        m_psModel->insertRow(0, item);
    } else if (m_psModel->rowCount() > 0 &&
               m_psModel->index(0, 0).data(PsOpRole).toString() == COMPOSITE_PASS_THROUGH) {
        m_psModel->removeRow(0);
    }
    blockSignals(blocked);
}

int KisCompositeOpComboBox::moreModesRow() const
{
    if (!m_psModel || !m_moreModes) return -1;
    const int last = m_psModel->rowCount() - 1;
    if (last >= 0 && m_psModel->index(last, 0).data(PsOpRole).toString() == MoreModesId) {
        return last;
    }
    return -1;
}

void KisCompositeOpComboBox::slotHighlighted(int row)
{
    if (m_moreHoverTimer) {
        if (row >= 0 && row == moreModesRow()) {
            m_moreHoverTimer->start();
            return;
        }
        m_moreHoverTimer->stop();
    }
    KoID op;
    if (entryAtRow(row, &op)) {
        Q_EMIT sigPreviewCompositeOp(op);
    }
}

void KisCompositeOpComboBox::showMoreModesMenu()
{
    const int more = moreModesRow();
    if (more < 0) return;

    if (!m_moreMenu) {
        m_moreMenu = new QMenu(this);

        QSet<QString> shown;
        for (int row = 0; row < m_psModel->rowCount(); row++) {
            shown.insert(m_psModel->index(row, 0).data(PsOpRole).toString());
        }
        shown.insert(COMPOSITE_PASS_THROUGH);

        const KoCompositeOpRegistry &registry = KoCompositeOpRegistry::instance();
        Q_FOREACH (const KoID &category, registry.getCategories()) {
            QMenu *sub = nullptr;
            Q_FOREACH (const KoID &op, registry.getCompositeOps(category)) {
                if (shown.contains(op.id())) continue;
                if (!sub) sub = m_moreMenu->addMenu(category.name());
                QAction *action = sub->addAction(op.name());
                action->setData(op.id());
                connect(action, &QAction::hovered, this, [this, op]() {
                    Q_EMIT sigPreviewCompositeOp(op);
                });
                connect(action, &QAction::triggered, this, [this, op]() {
                    QComboBox::hidePopup();
                    selectCompositeOp(op);
                });
            }
        }
    }

    // grey out the modes the layer's color space can't do
    Q_FOREACH (QAction *subAction, m_moreMenu->actions()) {
        if (!subAction->menu()) continue;
        Q_FOREACH (QAction *action, subAction->menu()->actions()) {
            action->setEnabled(!m_validatedSpace ||
                               m_validatedSpace->hasCompositeOp(action->data().toString()));
        }
    }

    const QRect rowRect = view()->visualRect(m_psModel->index(more, 0));
    m_moreMenu->popup(view()->viewport()->mapToGlobal(rowRect.topRight()));
}

bool KisCompositeOpComboBox::eventFilter(QObject *watched, QEvent *event)
{
    const int more = moreModesRow();
    if (more >= 0 && view()) {
        if (watched == view()->viewport() &&
                (event->type() == QEvent::MouseButtonPress ||
                 event->type() == QEvent::MouseButtonRelease ||
                 event->type() == QEvent::MouseButtonDblClick)) {
            QMouseEvent *me = static_cast<QMouseEvent *>(event);
            if (view()->indexAt(me->pos()).row() == more) {
                if (event->type() == QEvent::MouseButtonRelease) {
                    showMoreModesMenu();
                }
                return true;   // never select the "More Modes" row itself
            }
        } else if (watched == view() && event->type() == QEvent::KeyPress) {
            QKeyEvent *ke = static_cast<QKeyEvent *>(event);
            if (view()->currentIndex().row() == more &&
                    (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter ||
                     ke->key() == Qt::Key_Right || ke->key() == Qt::Key_Space)) {
                showMoreModesMenu();
                return true;
            }
        }
    }
    return KisSqueezedComboBox::eventFilter(watched, event);
}

void KisCompositeOpComboBox::showPopup()
{
    if (m_psModel) {
        Q_EMIT sigPopupShown();
    }
    QComboBox::showPopup();
}

void KisCompositeOpComboBox::buildPhotoshopModes()
{
    QList<QList<QPair<QString, QString>>> groups = {
        {{COMPOSITE_OVER, i18n("Normal")}, {COMPOSITE_DISSOLVE, i18n("Dissolve")}},
        {{COMPOSITE_DARKEN, i18n("Darken")}, {COMPOSITE_MULT, i18n("Multiply")}, {COMPOSITE_BURN, i18n("Color Burn")},
         {COMPOSITE_LINEAR_BURN, i18n("Linear Burn")}, {COMPOSITE_DARKER_COLOR, i18n("Darker Color")}},
        {{COMPOSITE_LIGHTEN, i18n("Lighten")}, {COMPOSITE_SCREEN, i18n("Screen")}, {COMPOSITE_DODGE, i18n("Color Dodge")},
         {COMPOSITE_LINEAR_DODGE, i18n("Linear Dodge (Add)")}, {COMPOSITE_LIGHTER_COLOR, i18n("Lighter Color")}},
        {{COMPOSITE_OVERLAY, i18n("Overlay")}, {COMPOSITE_SOFT_LIGHT_PHOTOSHOP, i18n("Soft Light")},
         {COMPOSITE_HARD_LIGHT, i18n("Hard Light")}, {COMPOSITE_VIVID_LIGHT, i18n("Vivid Light")},
         {COMPOSITE_LINEAR_LIGHT, i18n("Linear Light")}, {COMPOSITE_PIN_LIGHT, i18n("Pin Light")},
         {COMPOSITE_HARD_MIX_PHOTOSHOP, i18n("Hard Mix")}},
        {{COMPOSITE_DIFF, i18n("Difference")}, {COMPOSITE_EXCLUSION, i18n("Exclusion")},
         {COMPOSITE_SUBTRACT, i18n("Subtract")}, {COMPOSITE_DIVIDE, i18n("Divide")}},
        {{COMPOSITE_HUE, i18n("Hue")}, {COMPOSITE_SATURATION, i18n("Saturation")},
         {COMPOSITE_COLOR, i18n("Color")}, {COMPOSITE_LUMINIZE, i18n("Luminosity")}},
    };

    if (m_psPainting) {
        // the painting tools also have Behind and Clear
        groups[0] << qMakePair(QString(COMPOSITE_BEHIND), i18n("Behind"))
                  << qMakePair(QString(COMPOSITE_CLEAR), i18n("Clear"));
    }

    m_psModel->clear();
    for (int g = 0; g < groups.size(); g++) {
        if (g > 0) insertSeparator(count());
        for (const auto &entry : groups[g]) {
            QStandardItem *item = new QStandardItem(entry.second);
            item->setData(entry.first, PsOpRole);
            m_psModel->appendRow(item);
        }
    }
    if (m_moreModes) {
        insertSeparator(count());
        QStandardItem *item = new QStandardItem(i18n("More Modes"));
        item->setData(MoreModesId, PsOpRole);
        m_psModel->appendRow(item);
    }
}

bool KisCompositeOpComboBox::entryAtRow(int row, KoID *op) const
{
    if (m_psModel) {
        if (row < 0 || row >= m_psModel->rowCount()) return false;
        const QString id = m_psModel->index(row, 0).data(PsOpRole).toString();
        if (id.isEmpty() || id == MoreModesId) return false;   // a separator / the flyout row
        *op = KoID(id, m_psModel->index(row, 0).data(Qt::DisplayRole).toString());
        return true;
    }
    return m_model->entryAt(*op, m_model->index(row, 0));
}

int KisCompositeOpComboBox::rowOf(const KoID &op)
{
    if (!m_psModel) {
        return m_model->indexOf(op).row();
    }
    for (int row = 0; row < m_psModel->rowCount(); row++) {
        if (m_psModel->index(row, 0).data(PsOpRole).toString() == op.id()) return row;
    }
    if (op.id().isEmpty()) return -1;
    // a mode from a brush made elsewhere: show it at the end
    if (op.id() == COMPOSITE_PASS_THROUGH) return -1;   // not shown for this node
    const KoID known = KoCompositeOpRegistry::instance().getKoID(op.id());
    QStandardItem *item = new QStandardItem(known.name().isEmpty() ? op.id() : known.name());
    item->setData(op.id(), PsOpRole);
    const int more = moreModesRow();
    if (more >= 0) {
        // before the "More Modes" separator: ..., | extra mode, | More Modes
        const int at = more - 1;
        insertSeparator(at);
        m_psModel->insertRow(at + 1, item);
        return at + 1;
    }
    insertSeparator(count());
    m_psModel->appendRow(item);
    return m_psModel->rowCount() - 1;
}

KisCompositeOpComboBox::~KisCompositeOpComboBox()
{
    delete m_view;
}

void KisCompositeOpComboBox::connectBlendmodeActions(KisActionManager *manager)
{
    KisAction *action = 0;

    action = manager->createAction("Next Blending Mode");
    connect(action, SIGNAL(triggered()), SLOT(slotNextBlendingMode()));

    action = manager->createAction("Previous Blending Mode");
    connect(action, SIGNAL(triggered()), SLOT(slotPreviousBlendingMode()));

    action = manager->createAction("Select Normal Blending Mode");
    connect(action, SIGNAL(triggered()), SLOT(slotNormal()));

    action = manager->createAction("Select Dissolve Blending Mode");
    connect(action, SIGNAL(triggered()), SLOT(slotDissolve()));

    action = manager->createAction("Select Behind Blending Mode");
    connect(action, SIGNAL(triggered()), SLOT(slotBehind()));

    action = manager->createAction("Select Clear Blending Mode");
    connect(action, SIGNAL(triggered()), SLOT(slotClear()));

    action = manager->createAction("Select Darken Blending Mode");
    connect(action, SIGNAL(triggered()), SLOT(slotDarken()));

    action = manager->createAction("Select Multiply Blending Mode");
    connect(action, SIGNAL(triggered()), SLOT(slotMultiply()));

    action = manager->createAction("Select Color Burn Blending Mode");
    connect(action, SIGNAL(triggered()), SLOT(slotColorBurn()));

    action = manager->createAction("Select Linear Burn Blending Mode");
    connect(action, SIGNAL(triggered()), SLOT(slotLinearBurn()));

    action = manager->createAction("Select Lighten Blending Mode");
    connect(action, SIGNAL(triggered()), SLOT(slotLighten()));

    action = manager->createAction("Select Screen Blending Mode");
    connect(action, SIGNAL(triggered()), SLOT(slotScreen()));

    action = manager->createAction("Select Color Dodge Blending Mode");
    connect(action, SIGNAL(triggered()), SLOT(slotColorDodge()));

    action = manager->createAction("Select Linear Dodge Blending Mode");
    connect(action, SIGNAL(triggered()), SLOT(slotLinearDodge()));

    action = manager->createAction("Select Overlay Blending Mode");
    connect(action, SIGNAL(triggered()), SLOT(slotOverlay()));

    action = manager->createAction("Select Hard Overlay Blending Mode");
    connect(action, SIGNAL(triggered()), SLOT(slotHardOverlay()));

    action = manager->createAction("Select Soft Light Blending Mode");
    connect(action, SIGNAL(triggered()), SLOT(slotSoftLight()));

    action = manager->createAction("Select Hard Light Blending Mode");
    connect(action, SIGNAL(triggered()), SLOT(slotHardLight()));

    action = manager->createAction("Select Vivid Light Blending Mode");
    connect(action, SIGNAL(triggered()), SLOT(slotVividLight()));

    action = manager->createAction("Select Linear Light Blending Mode");
    connect(action, SIGNAL(triggered()), SLOT(slotLinearLight()));

    action = manager->createAction("Select Pin Light Blending Mode");
    connect(action, SIGNAL(triggered()), SLOT(slotPinLight()));

    action = manager->createAction("Select Hard Mix Blending Mode");
    connect(action, SIGNAL(triggered()), SLOT(slotHardMix()));

    action = manager->createAction("Select Difference Blending Mode");
    connect(action, SIGNAL(triggered()), SLOT(slotDifference()));

    action = manager->createAction("Select Exclusion Blending Mode");
    connect(action, SIGNAL(triggered()), SLOT(slotExclusion()));

    action = manager->createAction("Select Hue Blending Mode");
    connect(action, SIGNAL(triggered()), SLOT(slotHue()));

    action = manager->createAction("Select Saturation Blending Mode");
    connect(action, SIGNAL(triggered()), SLOT(slotSaturation()));

    action = manager->createAction("Select Color Blending Mode");
    connect(action, SIGNAL(triggered()), SLOT(slotColor()));

    action = manager->createAction("Select Luminosity Blending Mode");
    connect(action, SIGNAL(triggered()), SLOT(slotLuminosity()));
}

void KisCompositeOpComboBox::validate(const KoColorSpace *cs) {
    if (m_psModel) {
        for (int row = 0; row < m_psModel->rowCount(); row++) {
            QStandardItem *item = m_psModel->item(row);
            const QString id = item->data(PsOpRole).toString();
            if (id.isEmpty() || id == MoreModesId || id == COMPOSITE_PASS_THROUGH) continue;
            item->setEnabled(!cs || cs->hasCompositeOp(id));
        }
        m_validatedSpace = cs;
        return;
    }
    m_model->validate(cs);
}

void KisCompositeOpComboBox::selectCompositeOp(const KoID &op) {
    KoID currentOp;
    if (entryAtRow(currentIndex(), &currentOp) &&
            currentOp == op) {

        return;
    }

    const int row = rowOf(op);

    setCurrentIndex(row);
    Q_EMIT activated(row);
    Q_EMIT textActivated(op.name());
}

KoID KisCompositeOpComboBox::selectedCompositeOp() const {
    KoID op;

    if (entryAtRow(currentIndex(), &op)) {
        return op;
    }
    return KoCompositeOpRegistry::instance().getDefaultCompositeOp();
}

void KisCompositeOpComboBox::slotCategoryToggled(const QModelIndex& index, bool toggled)
{
    Q_UNUSED(index);
    Q_UNUSED(toggled);

    //NOTE: this will (should) fit the size of the
    //      popup widget to the view
    //      don't know if this is expected behaviour
    //      on all supported platforms.
    //      There is nothing written about this in the docs.
    showPopup();
}

void KisCompositeOpComboBox::slotEntryChecked(const QModelIndex& index)
{
    Q_UNUSED(index);
    m_allowToHidePopup = false;
}

void KisCompositeOpComboBox::hidePopup()
{
    if (m_psModel) {
        if (m_moreHoverTimer) m_moreHoverTimer->stop();
        const bool wasShown = view() && view()->isVisible();
        QComboBox::hidePopup();
        if (wasShown) {
            Q_EMIT sigPopupHidden();
        }
        return;
    }
    if (m_allowToHidePopup) {
        QComboBox::hidePopup();
    }
    else  {
        QComboBox::showPopup();
    }

    m_allowToHidePopup = true;
}

void KisCompositeOpComboBox::slotNextBlendingMode()
{
    if (m_actionRedirect && m_actionHandler && m_actionRedirect()) {
        m_actionHandler(KoID(QStringLiteral("is-next")));
        return;
    }
    selectNeighbouringBlendMode(true);
}

void KisCompositeOpComboBox::slotPreviousBlendingMode()
{
    if (m_actionRedirect && m_actionHandler && m_actionRedirect()) {
        m_actionHandler(KoID(QStringLiteral("is-previous")));
        return;
    }
    selectNeighbouringBlendMode(false);
}

void KisCompositeOpComboBox::setBlendmodeActionHandler(std::function<bool(const KoID &)> handler)
{
    m_actionHandler = handler;
}

void KisCompositeOpComboBox::setBlendmodeActionRedirect(std::function<bool()> redirect)
{
    m_actionRedirect = redirect;
}

void KisCompositeOpComboBox::selectFromAction(const KoID &op)
{
    if (m_actionRedirect && m_actionHandler && m_actionRedirect() && m_actionHandler(op)) {
        return;
    }
    selectCompositeOp(op);
}

KoID KisCompositeOpComboBox::neighbourOf(const KoID &op, bool down) const
{
    const int rowCount = count();
    int row = const_cast<KisCompositeOpComboBox *>(this)->rowOf(op);
    if (row < 0) return op;
    KoID found;
    do {
        row += down ? 1 : -1;
    } while (row >= 0 && row < rowCount &&
             (!(model()->flags(model()->index(row, 0)) & Qt::ItemIsEnabled) ||
              !entryAtRow(row, &found)));
    if (row < 0 || row >= rowCount) return op;
    return found;
}

void KisCompositeOpComboBox::slotNormal()
{
    selectFromAction(KoCompositeOpRegistry::instance().getKoID(COMPOSITE_OVER));
}

void KisCompositeOpComboBox::slotDissolve()
{
    selectFromAction(KoCompositeOpRegistry::instance().getKoID(COMPOSITE_DISSOLVE));
}

void KisCompositeOpComboBox::slotBehind()
{
    selectFromAction(KoCompositeOpRegistry::instance().getKoID(COMPOSITE_BEHIND));
}

void KisCompositeOpComboBox::slotClear()
{
    selectFromAction(KoCompositeOpRegistry::instance().getKoID(COMPOSITE_CLEAR));
}

void KisCompositeOpComboBox::slotDarken()
{
    selectFromAction(KoCompositeOpRegistry::instance().getKoID(COMPOSITE_DARKEN));
}

void KisCompositeOpComboBox::slotMultiply()
{
    selectFromAction(KoCompositeOpRegistry::instance().getKoID(COMPOSITE_MULT));
}

void KisCompositeOpComboBox::slotColorBurn()
{
    selectFromAction(KoCompositeOpRegistry::instance().getKoID(COMPOSITE_BURN));
}

void KisCompositeOpComboBox::slotLinearBurn()
{
    selectFromAction(KoCompositeOpRegistry::instance().getKoID(COMPOSITE_LINEAR_BURN));
}

void KisCompositeOpComboBox::slotLighten()
{
    selectFromAction(KoCompositeOpRegistry::instance().getKoID(COMPOSITE_LIGHTEN));
}

void KisCompositeOpComboBox::slotScreen()
{
    selectFromAction(KoCompositeOpRegistry::instance().getKoID(COMPOSITE_SCREEN));
}

void KisCompositeOpComboBox::slotColorDodge()
{
    selectFromAction(KoCompositeOpRegistry::instance().getKoID(COMPOSITE_DODGE));
}

void KisCompositeOpComboBox::slotLinearDodge()
{
    selectFromAction(KoCompositeOpRegistry::instance().getKoID(COMPOSITE_LINEAR_DODGE));
}

void KisCompositeOpComboBox::slotOverlay()
{
    selectFromAction(KoCompositeOpRegistry::instance().getKoID(COMPOSITE_OVERLAY));
}

void KisCompositeOpComboBox::slotHardOverlay()
{
    selectFromAction(KoCompositeOpRegistry::instance().getKoID(COMPOSITE_HARD_OVERLAY));
}

void KisCompositeOpComboBox::slotSoftLight()
{
    selectFromAction(KoCompositeOpRegistry::instance().getKoID(COMPOSITE_SOFT_LIGHT_PHOTOSHOP));
}

void KisCompositeOpComboBox::slotHardLight()
{
    selectFromAction(KoCompositeOpRegistry::instance().getKoID(COMPOSITE_HARD_LIGHT));
}

void KisCompositeOpComboBox::slotVividLight()
{
    selectFromAction(KoCompositeOpRegistry::instance().getKoID(COMPOSITE_VIVID_LIGHT));
}

void KisCompositeOpComboBox::slotLinearLight()
{
    selectFromAction(KoCompositeOpRegistry::instance().getKoID(COMPOSITE_LINEAR_LIGHT));
}

void KisCompositeOpComboBox::slotPinLight()
{
    selectFromAction(KoCompositeOpRegistry::instance().getKoID(COMPOSITE_PIN_LIGHT));
}

void KisCompositeOpComboBox::slotHardMix()
{
    selectFromAction(KoCompositeOpRegistry::instance().getKoID(COMPOSITE_HARD_MIX_PHOTOSHOP));
}

void KisCompositeOpComboBox::slotDifference()
{
    selectFromAction(KoCompositeOpRegistry::instance().getKoID(COMPOSITE_DIFF));
}

void KisCompositeOpComboBox::slotExclusion()
{
    selectFromAction(KoCompositeOpRegistry::instance().getKoID(COMPOSITE_EXCLUSION));
}

void KisCompositeOpComboBox::slotHue()
{
    selectFromAction(KoCompositeOpRegistry::instance().getKoID(COMPOSITE_HUE));
}

void KisCompositeOpComboBox::slotSaturation()
{
    selectFromAction(KoCompositeOpRegistry::instance().getKoID(COMPOSITE_SATURATION));
}

void KisCompositeOpComboBox::slotColor()
{
    selectFromAction(KoCompositeOpRegistry::instance().getKoID(COMPOSITE_COLOR));
}

void KisCompositeOpComboBox::slotLuminosity()
{
    selectFromAction(KoCompositeOpRegistry::instance().getKoID(COMPOSITE_LUMINIZE));
}

void KisCompositeOpComboBox::selectNeighbouringBlendMode(bool down)
{
    const int rowCount = count();
    int newIndex = currentIndex();

    QAbstractItemModel *model = this->model();
    KoID op;

    if (!down) {
        newIndex--;
        while ((newIndex >= 0) &&
               (!(model->flags(model->index(newIndex, modelColumn(), rootModelIndex())) & Qt::ItemIsEnabled) ||
                !entryAtRow(newIndex, &op)))

            newIndex--;
    } else {
        newIndex++;
        while (newIndex < rowCount &&
               (!(model->index(newIndex, modelColumn(), rootModelIndex()).flags() & Qt::ItemIsEnabled) ||
                !entryAtRow(newIndex, &op)))

            newIndex++;
    }

    if (newIndex >= 0 && newIndex < rowCount && newIndex != currentIndex()) {
        setCurrentIndex(newIndex);

        Q_EMIT activated(newIndex);
        if (entryAtRow(newIndex, &op)) {
            Q_EMIT textActivated(op.name());
        }
    }
}

void KisCompositeOpComboBox::wheelEvent(QWheelEvent *e)
{
    /**
     * This code is a copy of QComboBox::wheelEvent. It does the same thing,
     * except that it skips "Category" items, by checking m_model->entryAt()
     * on each step.
     */

    QStyleOptionComboBox opt;
    initStyleOption(&opt);

    if (style()->styleHint(QStyle::SH_ComboBox_AllowWheelScrolling, &opt, this)) {
        if (e->angleDelta().y() != 0) {
            selectNeighbouringBlendMode(e->angleDelta().y() < 0);
        }

        e->accept();
    } else {
        KisSqueezedComboBox::wheelEvent(e);
    }
}

void KisCompositeOpComboBox::keyPressEvent(QKeyEvent *e)
{
    /**
     * This code is a copy of QComboBox::keyPressEvent. It does the same thing,
     * except that it skips "Category" items, by checking m_model->entryAt()
     * on each step.
     */

    enum Move { NoMove=0 , MoveUp , MoveDown , MoveFirst , MoveLast};

    Move move = NoMove;
    int newIndex = currentIndex();
    switch (e->key()) {
    case Qt::Key_Up:
        if (e->modifiers() & Qt::ControlModifier)
            break; // pass to line edit for auto completion
        Q_FALLTHROUGH();
    case Qt::Key_PageUp:
        move = MoveUp;
        break;
    case Qt::Key_Down:
        if (e->modifiers() & Qt::AltModifier) {
            showPopup();
            return;
        } else if (e->modifiers() & Qt::ControlModifier)
            break; // pass to line edit for auto completion
        Q_FALLTHROUGH();
    case Qt::Key_PageDown:
        move = MoveDown;
        break;
    case Qt::Key_Home:
        move = MoveFirst;
        break;
    case Qt::Key_End:
        move = MoveLast;
        break;
    case Qt::Key_F4:
        if (!e->modifiers()) {
            showPopup();
            return;
        }
        break;
    case Qt::Key_Space:
        showPopup();
        return;
    default:
        break;
    }

    const int rowCount = count();

    if (move != NoMove) {
        KoID op;

        e->accept();
        switch (move) {
        case MoveFirst:
            newIndex = -1;
            Q_FALLTHROUGH();
        case MoveDown:
            newIndex++;
            while (newIndex < rowCount &&
                   (!(model()->index(newIndex, modelColumn(), rootModelIndex()).flags() & Qt::ItemIsEnabled) ||
                    !entryAtRow(newIndex, &op)))
                newIndex++;
            break;
        case MoveLast:
            newIndex = rowCount;
            Q_FALLTHROUGH();
        case MoveUp:
            newIndex--;
            while ((newIndex >= 0) &&
                   (!(model()->flags(model()->index(newIndex, modelColumn(), rootModelIndex())) & Qt::ItemIsEnabled) ||
                    !entryAtRow(newIndex, &op)))
                newIndex--;
            break;
        default:
            e->ignore();
            break;
        }

        if (newIndex >= 0 && newIndex < rowCount && newIndex != currentIndex()) {
            setCurrentIndex(newIndex);
            Q_EMIT activated(newIndex);

            if (entryAtRow(newIndex, &op)) {
                Q_EMIT textActivated(op.name());
            }
        }
    } else {
        KisSqueezedComboBox::keyPressEvent(e);
    }
}

KisLayerCompositeOpComboBox::KisLayerCompositeOpComboBox(QWidget* parent)
    : KisCompositeOpComboBox(PhotoshopLayerModes, showExtraBlendModes(), parent)
{
}

bool KisLayerCompositeOpComboBox::showExtraBlendModes()
{
    return KSharedConfig::openConfig()->group("ImageStudio").readEntry("ShowExtraBlendModes", false);
}

KisLayerStyleCompositeOpComboBox::KisLayerStyleCompositeOpComboBox(QWidget* parent)
    : KisCompositeOpComboBox(PhotoshopLayerModes, false, parent)
{
}
