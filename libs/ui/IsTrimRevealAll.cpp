/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "IsTrimRevealAll.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QPushButton>
#include <QRadioButton>
#include <QVBoxLayout>

#include <vector>

#include <KConfigGroup>
#include <KSharedConfig>
#include <klocalizedstring.h>

#include <KoColorSpace.h>
#include <kis_image.h>
#include <kis_layer_utils.h>
#include <kis_node.h>
#include <kis_paint_device.h>

#include "KisViewManager.h"

namespace {

enum BasedOn { Transparent = 0, TopLeft = 1, BottomRight = 2 };

struct TrimOptions {
    int basedOn = Transparent;
    bool top = true, bottom = true, left = true, right = true;
};

bool askTrim(QWidget *parent, TrimOptions &o)
{
    QDialog dlg(parent);
    dlg.setWindowTitle(i18n("Trim"));
    QHBoxLayout *root = new QHBoxLayout(&dlg);
    root->setContentsMargins(12, 12, 12, 12);
    root->setSpacing(18);

    QVBoxLayout *left = new QVBoxLayout();
    QGroupBox *based = new QGroupBox(i18n("Based On"), &dlg);
    QVBoxLayout *bl = new QVBoxLayout(based);
    QRadioButton *r[3] = {new QRadioButton(i18n("Transparent Pixels"), based),
                          new QRadioButton(i18n("Top Left Pixel Color"), based),
                          new QRadioButton(i18n("Bottom Right Pixel Color"), based)};
    QButtonGroup *g = new QButtonGroup(&dlg);
    for (int i = 0; i < 3; ++i) { bl->addWidget(r[i]); g->addButton(r[i], i); }
    r[qBound(0, o.basedOn, 2)]->setChecked(true);
    left->addWidget(based);

    QGroupBox *away = new QGroupBox(i18n("Trim Away"), &dlg);
    QGridLayout *al = new QGridLayout(away);
    QCheckBox *top = new QCheckBox(i18n("Top"), away);
    QCheckBox *bottom = new QCheckBox(i18n("Bottom"), away);
    QCheckBox *lft = new QCheckBox(i18n("Left"), away);
    QCheckBox *rgt = new QCheckBox(i18n("Right"), away);
    top->setChecked(o.top); bottom->setChecked(o.bottom); lft->setChecked(o.left); rgt->setChecked(o.right);
    al->addWidget(top, 0, 0);
    al->addWidget(bottom, 1, 0);
    al->addWidget(lft, 0, 1);
    al->addWidget(rgt, 1, 1);
    left->addWidget(away);
    root->addLayout(left, 1);

    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, Qt::Vertical, &dlg);
    for (QAbstractButton *b : buttons->buttons()) b->setMinimumWidth(80);
    buttons->button(QDialogButtonBox::Ok)->setDefault(true);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    root->addWidget(buttons, 0, Qt::AlignTop);
    dlg.layout()->setSizeConstraint(QLayout::SetFixedSize);

    if (dlg.exec() != QDialog::Accepted) return false;
    o.basedOn = g->checkedId();
    o.top = top->isChecked(); o.bottom = bottom->isChecked();
    o.left = lft->isChecked(); o.right = rgt->isChecked();
    return true;
}

/// The part of \p bounds whose pixels are not "empty" (transparent, or the
/// reference colour); an empty rect when nothing is left.
QRect contentRect(KisPaintDeviceSP dev, const QRect &bounds, int basedOn)
{
    const KoColorSpace *cs = dev->colorSpace();
    const int ps = int(cs->pixelSize());
    const int w = bounds.width();
    std::vector<quint8> row(size_t(w) * ps);
    std::vector<quint8> ref(static_cast<size_t>(ps), quint8(0));
    if (basedOn == TopLeft) dev->readBytes(ref.data(), bounds.left(), bounds.top(), 1, 1);
    if (basedOn == BottomRight) dev->readBytes(ref.data(), bounds.right(), bounds.bottom(), 1, 1);

    int minX = INT_MAX, maxX = INT_MIN, minY = INT_MAX, maxY = INT_MIN;
    for (int y = bounds.top(); y <= bounds.bottom(); ++y) {
        dev->readBytes(row.data(), bounds.left(), y, w, 1);
        int first = -1, last = -1;
        for (int x = 0; x < w; ++x) {
            const quint8 *p = row.data() + size_t(x) * ps;
            const bool empty = (basedOn == Transparent) ? cs->opacityU8(p) == 0
                                                        : memcmp(p, ref.data(), size_t(ps)) == 0;
            if (!empty) {
                if (first < 0) first = x;
                last = x;
            }
        }
        if (first >= 0) {
            minX = qMin(minX, first);
            maxX = qMax(maxX, last);
            minY = qMin(minY, y);
            maxY = y;
        }
    }
    if (minY == INT_MAX) return QRect();
    return QRect(bounds.left() + minX, minY, maxX - minX + 1, maxY - minY + 1);
}

} // namespace

void IsTrimRevealAll::trim(KisViewManager *view)
{
    if (!view || !view->image()) return;
    KisImageSP image = view->image();
    if (!view->blockUntilOperationsFinished(image)) return;

    KConfigGroup cfg = KSharedConfig::openConfig()->group("ImageStudio");
    TrimOptions o;
    o.basedOn = cfg.readEntry("TrimBasedOn", int(Transparent));
    o.top = cfg.readEntry("TrimTop", true);
    o.bottom = cfg.readEntry("TrimBottom", true);
    o.left = cfg.readEntry("TrimLeft", true);
    o.right = cfg.readEntry("TrimRight", true);
    if (!askTrim(view->mainWindowAsQWidget(), o)) return;
    cfg.writeEntry("TrimBasedOn", o.basedOn);
    cfg.writeEntry("TrimTop", o.top);
    cfg.writeEntry("TrimBottom", o.bottom);
    cfg.writeEntry("TrimLeft", o.left);
    cfg.writeEntry("TrimRight", o.right);

    image->waitForDone();
    const QRect bounds = image->bounds();
    const QRect content = contentRect(image->projection(), bounds, o.basedOn);
    if (content.isEmpty()) return;   // PS leaves an all-empty image alone

    QRect r = bounds;
    if (o.top) r.setTop(content.top());
    if (o.bottom) r.setBottom(content.bottom());
    if (o.left) r.setLeft(content.left());
    if (o.right) r.setRight(content.right());
    if (r == bounds || r.isEmpty()) return;
    image->cropImage(r);
}

void IsTrimRevealAll::revealAll(KisViewManager *view)
{
    if (!view || !view->image()) return;
    KisImageSP image = view->image();
    if (!view->blockUntilOperationsFinished(image)) return;

    const QRect bounds = image->bounds();
    QRect all = bounds;
    KisLayerUtils::recursiveApplyNodes(image->root(), [&all](KisNodeSP node) {
        if (node->inherits("KisLayer") && node->paintDevice()) {
            all |= node->paintDevice()->exactBounds();
        }
    });
    if (all == bounds) return;
    image->resizeImage(all);
}
