/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisDlgLoadSaveSelection.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QVBoxLayout>

#include <klocalizedstring.h>
#include <kundo2magicstring.h>

#include <KisAlphaChannels.h>
#include <KisDocument.h>
#include <KisPart.h>
#include <KisViewManager.h>
#include <commands/kis_image_layer_add_command.h>
#include <commands/kis_image_layer_remove_command.h>
#include <kis_canvas2.h>
#include <kis_default_bounds.h>
#include <kis_group_layer.h>
#include <kis_image.h>
#include <kis_layer.h>
#include <kis_paint_device.h>
#include <kis_pixel_selection.h>
#include <kis_processing_applicator.h>
#include <kis_selection.h>
#include <kis_selection_mask.h>
#include <kis_transparency_mask.h>
#include <tool/kis_selection_tool_helper.h>

namespace {

QString documentName(KisDocument *doc)
{
    const QString path = doc->path();
    return path.isEmpty() ? i18n("Untitled") : QFileInfo(path).fileName();
}

/// The open documents with the same pixel size as @p current, @p current first
QList<QPointer<KisDocument>> matchingDocuments(KisDocument *current)
{
    QList<QPointer<KisDocument>> result;
    if (!current || !current->image()) return result;
    result << QPointer<KisDocument>(current);
    const QSize size = current->image()->size();
    Q_FOREACH (QPointer<KisDocument> doc, KisPart::instance()->documents()) {
        if (!doc || doc == current || !doc->image()) continue;
        if (doc->image()->size() == size) result << doc;
    }
    return result;
}

/// A copy of @p src whose default bounds belong to @p image
KisPixelSelectionSP copyFor(KisPixelSelectionSP src, KisImageSP image)
{
    KisPixelSelectionSP copy = new KisPixelSelection(*src);
    copy->setDefaultBounds(new KisDefaultBounds(image));
    copy->invalidateOutlineCache();
    return copy;
}

QRadioButton *addRadio(QVBoxLayout *layout, QButtonGroup *group, const QString &text, SelectionAction action)
{
    QRadioButton *b = new QRadioButton(text);
    group->addButton(b, int(action));
    layout->addWidget(b);
    return b;
}

/// The dialogs' common frame: content on the left, OK/Cancel stacked on the right
void buildFrame(QDialog *dlg, QWidget *content)
{
    QHBoxLayout *main = new QHBoxLayout(dlg);
    main->addWidget(content, 1);
    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, Qt::Vertical);
    QObject::connect(buttons, &QDialogButtonBox::accepted, dlg, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, dlg, &QDialog::reject);
    QVBoxLayout *right = new QVBoxLayout;
    right->addWidget(buttons);
    right->addStretch(1);
    main->addLayout(right);
    dlg->setSizeGripEnabled(false);
}

}

namespace KisLoadSaveSelection {

void storeInChannel(KisImageSP image, KisPixelSelectionSP selection,
                    KisSelectionMaskSP target, const QString &name, SelectionAction action)
{
    if (!image || !selection) return;

    KisPixelSelectionSP pixels = copyFor(selection, image);
    QString channelName = name.trimmed();
    KUndo2MagicString undoName = kundo2_i18n("Save Selection");

    if (target) {
        KisPixelSelectionSP combined = copyFor(target->selection()->pixelSelection(), image);
        combined->applySelection(pixels, action);
        pixels = combined;
        channelName = target->name();
    } else if (channelName.isEmpty()) {
        channelName = KisAlphaChannels::nextName(image);
    }

    KisSelectionMaskSP channel = KisAlphaChannels::create(image, channelName, pixels);
    if (target) channel->setVisible(target->visible());

    KisProcessingApplicator applicator(image, image->root(), KisProcessingApplicator::NONE,
                                       KisImageSignalVector(), undoName);
    KisNodeSP above = target ? KisNodeSP(target) : image->root()->lastChild();
    applicator.applyCommand(new KisImageLayerAddCommand(image, channel, image->root(), above, false, false),
                            KisStrokeJobData::SEQUENTIAL, KisStrokeJobData::EXCLUSIVE);
    if (target) {
        applicator.applyCommand(new KisImageLayerRemoveCommand(image, target, false, false),
                                KisStrokeJobData::SEQUENTIAL, KisStrokeJobData::EXCLUSIVE);
    }
    applicator.end();
}

void saveSelectionToNewChannel(KisViewManager *view)
{
    if (!view || !view->image()) return;
    KisSelectionSP sel = view->selection();
    if (!sel) return;
    storeInChannel(view->image(), sel->projection(), KisSelectionMaskSP(), QString(), SELECTION_REPLACE);
}

void loadChannel(KisViewManager *view, KisSelectionMaskSP channel, SelectionAction action)
{
    if (!view || !view->canvasBase() || !channel || !channel->selection()) return;
    KisPixelSelectionSP pixels = copyFor(channel->selection()->pixelSelection(), view->image());
    KisSelectionToolHelper helper(view->canvasBase(), kundo2_i18n("Load Selection"));
    helper.selectPixelSelection(pixels, action);
}

void saveSelection(KisViewManager *view)
{
    if (!view || !view->image() || !view->selection()) return;
    KisSelectionSP sel = view->selection();
    KisDlgSaveSelection dlg(view, view->mainWindowAsQWidget());
    if (dlg.exec() != QDialog::Accepted) return;
    KisDocument *doc = dlg.document();
    if (!doc || !doc->image()) return;
    storeInChannel(doc->image(), sel->projection(), dlg.channel(), dlg.channelName(), dlg.operation());
}

void loadSelection(KisViewManager *view)
{
    if (!view || !view->image() || !view->canvasBase()) return;
    KisDlgLoadSelection dlg(view, view->mainWindowAsQWidget());
    if (dlg.exec() != QDialog::Accepted) return;
    KisPixelSelectionSP pixels = dlg.selection();
    if (!pixels) return;
    KisSelectionToolHelper helper(view->canvasBase(), kundo2_i18n("Load Selection"));
    helper.selectPixelSelection(pixels, dlg.operation());
}

}

/* ---------------------------------------------------------------- Save */

KisDlgSaveSelection::KisDlgSaveSelection(KisViewManager *view, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(i18n("Save Selection"));
    m_documents = matchingDocuments(view->document());

    QWidget *content = new QWidget;
    QVBoxLayout *col = new QVBoxLayout(content);
    col->setContentsMargins(0, 0, 0, 0);

    QGroupBox *dest = new QGroupBox(i18n("Destination"));
    QFormLayout *form = new QFormLayout(dest);
    m_document = new QComboBox;
    Q_FOREACH (QPointer<KisDocument> doc, m_documents) m_document->addItem(documentName(doc));
    m_channel = new QComboBox;
    m_name = new QLineEdit;
    m_document->setMinimumWidth(200);
    form->addRow(i18n("Document:"), m_document);
    form->addRow(i18n("Channel:"), m_channel);
    form->addRow(i18n("Name:"), m_name);
    col->addWidget(dest);

    QGroupBox *op = new QGroupBox(i18n("Operation"));
    QVBoxLayout *ops = new QVBoxLayout(op);
    m_operation = new QButtonGroup(this);
    m_first = addRadio(ops, m_operation, i18n("New Channel"), SELECTION_REPLACE);
    addRadio(ops, m_operation, i18n("Add to Channel"), SELECTION_ADD);
    addRadio(ops, m_operation, i18n("Subtract from Channel"), SELECTION_SUBTRACT);
    addRadio(ops, m_operation, i18n("Intersect with Channel"), SELECTION_INTERSECT);
    m_first->setChecked(true);
    col->addWidget(op);
    col->addStretch(1);

    buildFrame(this, content);

    connect(m_document, qOverload<int>(&QComboBox::currentIndexChanged), this, [this]() { fillChannels(); });
    connect(m_channel, qOverload<int>(&QComboBox::currentIndexChanged), this, [this]() { updateOperations(); });
    fillChannels();
    m_name->setFocus();
}

void KisDlgSaveSelection::fillChannels()
{
    KisDocument *doc = document();
    m_channels = doc && doc->image() ? KisAlphaChannels::channels(doc->image()) : QList<KisSelectionMaskSP>();
    m_channel->blockSignals(true);
    m_channel->clear();
    m_channel->addItem(i18nc("save selection into a new channel", "New"));
    if (!m_channels.isEmpty()) m_channel->insertSeparator(1);
    Q_FOREACH (KisSelectionMaskSP mask, m_channels) m_channel->addItem(mask->name());
    m_channel->setCurrentIndex(0);
    m_channel->blockSignals(false);
    updateOperations();
}

void KisDlgSaveSelection::updateOperations()
{
    const bool isNew = !channel();
    m_name->setEnabled(isNew);
    m_first->setText(isNew ? i18n("New Channel") : i18n("Replace Channel"));
    Q_FOREACH (QAbstractButton *b, m_operation->buttons()) {
        if (b != m_first) b->setEnabled(!isNew);
    }
    if (isNew) m_first->setChecked(true);
}

KisDocument *KisDlgSaveSelection::document() const
{
    const int i = m_document->currentIndex();
    return i >= 0 && i < m_documents.size() ? m_documents[i].data() : nullptr;
}

KisSelectionMaskSP KisDlgSaveSelection::channel() const
{
    // item 0 is New, item 1 the separator when there are channels
    const int i = m_channel->currentIndex() - 2;
    return i >= 0 && i < m_channels.size() ? m_channels[i] : KisSelectionMaskSP();
}

QString KisDlgSaveSelection::channelName() const
{
    return m_name->text();
}

SelectionAction KisDlgSaveSelection::operation() const
{
    return channel() ? SelectionAction(m_operation->checkedId()) : SELECTION_REPLACE;
}

/* ---------------------------------------------------------------- Load */

KisDlgLoadSelection::KisDlgLoadSelection(KisViewManager *view, QWidget *parent)
    : QDialog(parent)
    , m_view(view)
{
    setWindowTitle(i18n("Load Selection"));
    m_documents = matchingDocuments(view->document());

    QWidget *content = new QWidget;
    QVBoxLayout *col = new QVBoxLayout(content);
    col->setContentsMargins(0, 0, 0, 0);

    QGroupBox *src = new QGroupBox(i18n("Source"));
    QFormLayout *form = new QFormLayout(src);
    m_document = new QComboBox;
    Q_FOREACH (QPointer<KisDocument> doc, m_documents) m_document->addItem(documentName(doc));
    m_channel = new QComboBox;
    m_invert = new QCheckBox(i18n("Invert"));
    m_document->setMinimumWidth(200);
    form->addRow(i18n("Document:"), m_document);
    form->addRow(i18n("Channel:"), m_channel);
    form->addRow(QString(), m_invert);
    col->addWidget(src);

    QGroupBox *op = new QGroupBox(i18n("Operation"));
    QVBoxLayout *ops = new QVBoxLayout(op);
    m_operation = new QButtonGroup(this);
    QRadioButton *first = addRadio(ops, m_operation, i18n("New Selection"), SELECTION_REPLACE);
    QRadioButton *add = addRadio(ops, m_operation, i18n("Add to Selection"), SELECTION_ADD);
    QRadioButton *sub = addRadio(ops, m_operation, i18n("Subtract from Selection"), SELECTION_SUBTRACT);
    QRadioButton *isect = addRadio(ops, m_operation, i18n("Intersect with Selection"), SELECTION_INTERSECT);
    first->setChecked(true);
    const bool hasSelection = bool(view->selection());
    add->setEnabled(hasSelection);
    sub->setEnabled(hasSelection);
    isect->setEnabled(hasSelection);
    col->addWidget(op);
    col->addStretch(1);

    buildFrame(this, content);

    connect(m_document, qOverload<int>(&QComboBox::currentIndexChanged), this, [this]() { fillChannels(); });
    fillChannels();
}

void KisDlgLoadSelection::fillChannels()
{
    m_sources.clear();
    m_channel->clear();
    const int di = m_document->currentIndex();
    KisDocument *doc = di >= 0 && di < m_documents.size() ? m_documents[di].data() : nullptr;
    if (!doc || !doc->image()) return;

    // the active layer's transparency and mask (known for the current document)
    if (doc == m_view->document()) {
        KisLayerSP layer = m_view->activeLayer();
        if (layer && layer->parent()) {
            Source s;
            s.name = i18nc("Load Selection channel: a layer's transparency", "%1 Transparency", layer->name());
            s.device = layer->projection();
            m_sources << s;
            for (KisNodeSP child = layer->firstChild(); child; child = child->nextSibling()) {
                if (KisTransparencyMask *mask = dynamic_cast<KisTransparencyMask *>(child.data())) {
                    Source m;
                    m.name = i18nc("Load Selection channel: a layer's mask", "%1 Mask", layer->name());
                    m.mask = KisMaskSP(mask);
                    m_sources << m;
                    break;
                }
            }
        }
    }
    const int layerSources = m_sources.size();
    Q_FOREACH (KisSelectionMaskSP channel, KisAlphaChannels::channels(doc->image())) {
        Source s;
        s.name = channel->name();
        s.channel = channel;
        m_sources << s;
    }

    for (int i = 0; i < m_sources.size(); ++i) {
        m_channel->addItem(m_sources[i].name, i);
    }
    if (layerSources > 0 && m_sources.size() > layerSources) {
        m_channel->insertSeparator(layerSources);
        m_channel->setCurrentIndex(layerSources + 1);   // the first alpha channel
    }
    QPushButton *ok = findChild<QDialogButtonBox *>() ? findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok) : nullptr;
    if (ok) ok->setEnabled(!m_sources.isEmpty());
}

KisPixelSelectionSP KisDlgLoadSelection::selection() const
{
    const QVariant data = m_channel->currentData();
    if (!data.isValid()) return KisPixelSelectionSP();
    const int i = data.toInt();
    if (i < 0 || i >= m_sources.size()) return KisPixelSelectionSP();
    const Source &s = m_sources[i];
    KisImageSP image = m_view->image();

    KisPixelSelectionSP pixels;
    if (s.channel && s.channel->selection()) {
        pixels = copyFor(s.channel->selection()->pixelSelection(), image);
    } else if (s.mask && s.mask->selection()) {
        pixels = copyFor(s.mask->selection()->pixelSelection(), image);
    } else if (s.device) {
        image->waitForDone();
        pixels = new KisPixelSelection(new KisDefaultBounds(image));
        const QRect rc = s.device->exactBounds() & image->bounds();
        if (!rc.isEmpty()) pixels->copyAlphaFrom(s.device, rc);
    }
    if (!pixels) return pixels;

    if (m_invert->isChecked()) pixels->invert();
    pixels->invalidateOutlineCache();
    return pixels;
}

SelectionAction KisDlgLoadSelection::operation() const
{
    return SelectionAction(m_operation->checkedId());
}
