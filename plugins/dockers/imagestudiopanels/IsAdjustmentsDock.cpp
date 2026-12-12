/*
 * ImageStudio: Photoshop-style Adjustments panel.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "IsAdjustmentsDock.h"
#include "IsPanelCommon.h"

#include <QAction>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QToolButton>
#include <QVBoxLayout>

#include <klocalizedstring.h>

#include <KisViewManager.h>
#include <kis_config.h>
#include <filter/kis_filter.h>
#include <filter/kis_filter_registry.h>

IsAdjustmentsDock::IsAdjustmentsDock()
    : QDockWidget(i18n("Adjustments"))
{
    setObjectName("ImageStudioAdjustmentsDocker");
    setWindowIcon(IsPanel::icon("a-bc", this));

    m_addMaskByDefault = KisConfig(true).readEntry<bool>("ImageStudioAdjustments/AddMaskByDefault", true);

    QWidget *page = new QWidget(this);
    QVBoxLayout *v = new QVBoxLayout(page);
    v->setContentsMargins(14, 14, 14, 10);
    v->setSpacing(6);

    m_title = new QLabel(i18n("Add an adjustment"), page);
    QFont f = m_title->font();
    f.setPointSizeF(f.pointSizeF() + 1.0);
    m_title->setFont(f);
    v->addWidget(m_title);
    v->addSpacing(2);

    m_panelMenu = new QMenu(this);

    const QList<QStringList> rows = IsPanel::adjustmentRows();
    for (int r = 0; r < rows.size(); r++) {
        QHBoxLayout *h = new QHBoxLayout();
        h->setContentsMargins(0, 0, 0, 0);
        h->setSpacing(6);
        for (const QString &id : rows[r]) {
            const QString title = IsPanel::adjustmentTitle(id);
            QToolButton *b = new QToolButton(page);
            b->setAutoRaise(true);
            b->setIcon(IsPanel::icon(IsPanel::adjustmentIconName(id), page));
            b->setIconSize(QSize(20, 20));
            b->setFixedSize(34, 30);
            b->setToolTip(i18n("Create a new %1 adjustment layer", title));
            const bool available = KisFilterRegistry::instance()->contains(id);
            b->setEnabled(available);
            connect(b, &QToolButton::clicked, this, [this, id]() { addAdjustment(id); });
            h->addWidget(b);

            QAction *a = m_panelMenu->addAction(title + QStringLiteral("..."));
            a->setEnabled(available);
            connect(a, &QAction::triggered, this, [this, id]() { addAdjustment(id); });
        }
        h->addStretch(1);
        v->addLayout(h);
        m_panelMenu->addSeparator();
    }
    v->addStretch(1);
    setWidget(page);

    QAction *mask = m_panelMenu->addAction(i18n("Add Mask by Default"));
    mask->setCheckable(true);
    mask->setChecked(m_addMaskByDefault);
    connect(mask, &QAction::toggled, this, [this](bool on) {
        m_addMaskByDefault = on;
        KisConfig(false).writeEntry<bool>("ImageStudioAdjustments/AddMaskByDefault", on);
    });
    m_panelMenu->addSeparator();
    m_panelMenu->addAction(i18n("Close"), this, SLOT(close()));
    setProperty("imagestudioPanelMenu", QVariant::fromValue<QObject *>(m_panelMenu));

    setEnabled(false);
}

void IsAdjustmentsDock::setViewManager(KisViewManager *kisview)
{
    m_view = kisview;
}

void IsAdjustmentsDock::setCanvas(KoCanvasBase *canvas)
{
    m_canvas = dynamic_cast<KisCanvas2 *>(canvas);
    setEnabled(m_canvas != nullptr);
}

void IsAdjustmentsDock::unsetCanvas()
{
    m_canvas = nullptr;
    setEnabled(false);
}

void IsAdjustmentsDock::addAdjustment(const QString &filterId)
{
    KisViewManager *view = m_canvas ? m_canvas->viewManager() : m_view;
    // Like Photoshop: an active selection becomes the adjustment's mask.
    IsPanel::addAdjustmentLayer(view, filterId, m_addMaskByDefault);
}
