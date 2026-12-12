/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "IsDlgStroke.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QVBoxLayout>
#include <QtMath>

#include <algorithm>
#include <vector>

#include <kconfiggroup.h>
#include <klocalizedstring.h>
#include <ksharedconfig.h>
#include <kundo2magicstring.h>

#include <KoColorSpace.h>
#include <KoCompositeOpRegistry.h>
#include <KisViewManager.h>
#include <kis_canvas_resource_provider.h>
#include <kis_cmb_composite.h>
#include <kis_color_button.h>
#include <kis_image.h>
#include <kis_node.h>
#include <kis_paint_device.h>
#include <kis_pixel_selection.h>
#include <kis_selection.h>
#include <kis_stroke_strategy_undo_command_based.h>
#include <commands_new/kis_processing_command.h>
#include <commands_new/kis_update_command.h>
#include <processing/fill_processing_visitor.h>
#include <tool/kis_resources_snapshot.h>

namespace {

enum Location { Inside = 0, Center = 1, Outside = 2 };

struct Options {
    int width = 1;
    KoColor color;
    int location = Center;
    QString compositeOp = COMPOSITE_OVER;
    int opacity = 100;
    bool preserve = false;
};

bool ask(QWidget *parent, const KoColorSpace *cs, Options &o)
{
    QDialog dlg(parent);
    dlg.setWindowTitle(i18n("Stroke"));
    QHBoxLayout *root = new QHBoxLayout(&dlg);
    root->setContentsMargins(12, 12, 12, 12);
    root->setSpacing(18);
    QVBoxLayout *col = new QVBoxLayout();

    QGroupBox *strokeBox = new QGroupBox(i18n("Stroke"), &dlg);
    QFormLayout *sf = new QFormLayout(strokeBox);
    QWidget *widthRow = new QWidget(strokeBox);
    QHBoxLayout *wl = new QHBoxLayout(widthRow);
    wl->setContentsMargins(0, 0, 0, 0);
    QSpinBox *width = new QSpinBox(widthRow);
    width->setRange(1, 250);
    width->setValue(o.width);
    width->setButtonSymbols(QAbstractSpinBox::NoButtons);
    width->setAlignment(Qt::AlignRight);
    width->setFixedWidth(52);
    wl->addWidget(width);
    wl->addWidget(new QLabel(i18n("px"), widthRow));
    wl->addStretch(1);
    sf->addRow(i18n("Width:"), widthRow);
    KisColorButton *color = new KisColorButton(strokeBox);
    color->setColor(o.color);
    color->setFixedSize(52, 22);
    sf->addRow(i18n("Color:"), color);
    col->addWidget(strokeBox);

    QGroupBox *locBox = new QGroupBox(i18n("Location"), &dlg);
    QHBoxLayout *ll = new QHBoxLayout(locBox);
    QButtonGroup *loc = new QButtonGroup(&dlg);
    const QString names[3] = {i18n("Inside"), i18n("Center"), i18n("Outside")};
    for (int i = 0; i < 3; ++i) {
        QRadioButton *r = new QRadioButton(names[i], locBox);
        loc->addButton(r, i);
        ll->addWidget(r);
        if (i == o.location) r->setChecked(true);
    }
    ll->addStretch(1);
    col->addWidget(locBox);

    QGroupBox *blendBox = new QGroupBox(i18n("Blending"), &dlg);
    QFormLayout *bf = new QFormLayout(blendBox);
    KisCompositeOpComboBox *mode = new KisCompositeOpComboBox(KisCompositeOpComboBox::PhotoshopPaintingModes, blendBox);
    if (cs) mode->validate(cs);
    mode->selectCompositeOp(KoCompositeOpRegistry::instance().getKoID(o.compositeOp));
    bf->addRow(i18n("Mode:"), mode);
    QWidget *opRow = new QWidget(blendBox);
    QHBoxLayout *ol = new QHBoxLayout(opRow);
    ol->setContentsMargins(0, 0, 0, 0);
    QSpinBox *opacity = new QSpinBox(opRow);
    opacity->setRange(1, 100);
    opacity->setValue(o.opacity);
    ol->addWidget(opacity);
    ol->addWidget(new QLabel(i18n("%"), opRow));
    ol->addStretch(1);
    bf->addRow(i18n("Opacity:"), opRow);
    QCheckBox *preserve = new QCheckBox(i18n("Preserve Transparency"), blendBox);
    preserve->setChecked(o.preserve);
    bf->addRow(QString(), preserve);
    col->addWidget(blendBox);
    root->addLayout(col, 1);

    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, Qt::Vertical, &dlg);
    for (QAbstractButton *b : buttons->buttons()) b->setMinimumWidth(80);
    buttons->button(QDialogButtonBox::Ok)->setDefault(true);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    root->addWidget(buttons, 0, Qt::AlignTop);
    dlg.layout()->setSizeConstraint(QLayout::SetFixedSize);
    width->selectAll();
    width->setFocus();

    if (dlg.exec() != QDialog::Accepted) return false;
    o.width = width->value();
    o.color = color->color();
    o.location = loc->checkedId();
    o.compositeOp = mode->selectedCompositeOp().id();
    o.opacity = opacity->value();
    o.preserve = preserve->isChecked();
    return true;
}

/// Grey-level dilation (grow) or erosion (shrink) by a disc of radius r.
/// \p in and \p out are w x h, values outside count as 0.
void morph(const std::vector<quint8> &in, std::vector<quint8> &out, int w, int h, int r, bool grow)
{
    out.assign(in.size(), grow ? 0 : 255);
    if (r <= 0) { out = in; return; }
    std::vector<int> half(size_t(2 * r + 1));
    for (int dy = -r; dy <= r; ++dy) half[size_t(dy + r)] = int(qFloor(qSqrt(double(r) * r - double(dy) * dy) + 0.5));

    // padded row so every window has data (0 outside)
    std::vector<quint8> pad(size_t(w + 2 * r), 0);
    std::vector<quint8> g, hh;
    for (int y = 0; y < h; ++y) {
        quint8 *dst = out.data() + size_t(y) * w;
        for (int dy = -r; dy <= r; ++dy) {
            const int sy = y + dy;
            const int hw = half[size_t(dy + r)];
            std::fill(pad.begin(), pad.end(), 0);
            if (sy >= 0 && sy < h) std::copy(in.begin() + size_t(sy) * w, in.begin() + size_t(sy + 1) * w, pad.begin() + r);
            // sliding max / min of width 2*hw+1 (van Herk / Gil-Werman)
            const int k = 2 * hw + 1;
            const quint8 *src = pad.data() + (r - hw);
            const int len = w + 2 * hw;
            g.resize(size_t(len));
            hh.resize(size_t(len));
            for (int i = 0; i < len; ++i) {
                g[i] = (i % k == 0) ? src[i] : (grow ? std::max(g[i - 1], src[i]) : std::min(g[i - 1], src[i]));
            }
            for (int i = len - 1; i >= 0; --i) {
                hh[i] = (i == len - 1 || (i + 1) % k == 0) ? src[i] : (grow ? std::max(hh[i + 1], src[i]) : std::min(hh[i + 1], src[i]));
            }
            for (int x = 0; x < w; ++x) {
                const quint8 v = grow ? std::max(hh[x], g[x + k - 1]) : std::min(hh[x], g[x + k - 1]);
                dst[x] = grow ? std::max(dst[x], v) : std::min(dst[x], v);
            }
        }
    }
}

} // namespace

bool IsDlgStroke::run(KisViewManager *view)
{
    if (!view || !view->image()) return false;
    KisSelectionSP sel = view->selection();
    KisNodeSP node = view->activeNode();
    if (!sel || !node || !node->inherits("KisPaintLayer") || !node->paintDevice()) return false;
    if (!view->blockUntilOperationsFinished(view->image())) return true;

    KisCanvasResourceProvider *provider = view->canvasResourceProvider();
    const KoColorSpace *cs = node->paintDevice()->colorSpace();

    KConfigGroup cfg = KSharedConfig::openConfig()->group("ImageStudioStroke");
    Options o;
    o.width = cfg.readEntry("Width", 1);
    o.color = provider->fgColor();
    o.location = cfg.readEntry("Location", int(Center));
    o.compositeOp = cfg.readEntry("Mode", QString(COMPOSITE_OVER));
    o.opacity = cfg.readEntry("Opacity", 100);
    o.preserve = cfg.readEntry("PreserveTransparency", false);
    if (!ask(view->mainWindowAsQWidget(), cs, o)) return true;
    cfg.writeEntry("Width", o.width);
    cfg.writeEntry("Location", o.location);
    cfg.writeEntry("Mode", o.compositeOp);
    cfg.writeEntry("Opacity", o.opacity);
    cfg.writeEntry("PreserveTransparency", o.preserve);

    // the stroke as a selection: grown minus shrunk
    KisPixelSelectionSP px = sel->pixelSelection();
    const QRect selRect = sel->selectedExactRect();
    if (selRect.isEmpty()) return true;
    const int W = o.width;
    const int outR = o.location == Outside ? W : o.location == Center ? (W + 1) / 2 : 0;
    const int inR = o.location == Inside ? W : o.location == Center ? W / 2 : 0;
    const QRect area = selRect.adjusted(-outR - 1, -outR - 1, outR + 1, outR + 1);
    const int w = area.width(), h = area.height();

    std::vector<quint8> mask(size_t(w) * h);
    sel->projection()->readBytes(mask.data(), area);
    std::vector<quint8> outer, inner;
    morph(mask, outer, w, h, outR, true);
    morph(mask, inner, w, h, inR, false);
    for (size_t i = 0; i < mask.size(); ++i) {
        mask[i] = quint8(qMax(0, int(outer[i]) - int(inner[i])));
    }

    KisSelectionSP strokeSel = new KisSelection(px->defaultBounds(), sel->resolutionProxy());
    strokeSel->pixelSelection()->writeBytes(mask.data(), area);
    strokeSel->updateProjection(area);

    // paint it with the Fill code (Mode, Opacity, Preserve Transparency)
    KisImageSP image = view->image();
    KisResourcesSnapshotSP resources = new KisResourcesSnapshot(image, node, provider->resourceManager());
    resources->setFGColorOverride(o.color);

    KisStrokeStrategyUndoCommandBased *strategy =
        new KisStrokeStrategyUndoCommandBased(kundo2_i18n("Stroke"), false, image.data());
    KisStrokeId strokeId = image->startStroke(strategy);
    if (!strokeId) return true;

    QSharedPointer<QRect> dirtyRect(new QRect);
    FillProcessingVisitor *visitor = new FillProcessingVisitor(nullptr, strokeSel, resources);
    visitor->setSeedPoint(QPoint(0, 0));
    visitor->setSelectionOnly(true);
    visitor->setOutDirtyRect(dirtyRect);
    visitor->setUseCustomBlendingOptions(true);
    visitor->setCustomOpacity(o.opacity / 100.0);
    visitor->setCustomCompositeOp(o.compositeOp);
    visitor->setPreserveTransparency(o.preserve);

    image->addJob(strokeId, new KisStrokeStrategyUndoCommandBased::Data(
        KUndo2CommandSP(new KisProcessingCommand(visitor, node)),
        false, KisStrokeJobData::SEQUENTIAL, KisStrokeJobData::EXCLUSIVE));
    image->addJob(strokeId, new KisStrokeStrategyUndoCommandBased::Data(
        KUndo2CommandSP(new KisUpdateCommand(node, dirtyRect, image.data())),
        false, KisStrokeJobData::SEQUENTIAL, KisStrokeJobData::EXCLUSIVE));
    image->endStroke(strokeId);
    return true;
}
