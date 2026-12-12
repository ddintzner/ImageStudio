/*
 *  SPDX-FileCopyrightText: 2014 Boudewijn Rempt <boud@valdyas.org>
 *  SPDX-FileCopyrightText: 2021 L. E. Segovia <amy@amyspark.me>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "kis_dlg_layer_style.h"

#include <QBuffer>
#include <QCheckBox>
#include <QDial>
#include <QInputDialog>
#include <QItemSelectionModel>
#include <QListWidget>
#include <QListWidgetItem>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QTreeWidget>
#include <QUuid>
#include <QWidget>
#include <QGroupBox>
#include <QLabel>

#include <KoColorPopupButton.h>
#include <KoColorSpaceRegistry.h>
#include <KoResourceServerProvider.h>
#include <KoMD5Generator.h>
#include <KisResourceLoaderRegistry.h>

#include "KisResourceTypes.h"
#include "kis_asl_layer_style_serializer.h"
#include "kis_config.h"
#include "kis_cmb_contour.h"
#include "kis_cmb_gradient.h"
#include "KisResourceServerProvider.h"
#include "kis_psd_layer_style.h"
#include <KisAslStorage.h>
#include <KisResourceLocator.h>
#include <KisSpinBoxI18nHelper.h>
#include <KisStorageModel.h>
#include <KisResourceUserOperations.h>

#include "kis_signals_blocker.h"
#include "kis_signal_compressor.h"
#include "kis_canvas_resource_provider.h"
#include <KisGlobalResourcesInterface.h>
#include <KisLocalStrokeResources.h>
#include <KisRequiredResourcesOperators.h>
#include <KisResourceModelProvider.h>

#include <KoFileDialog.h>
#include <QMessageBox>
#include <QMenu>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPolygonF>
#include <QSlider>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QToolButton>
#include <kis_icon_utils.h>
#include <kis_slider_spin_box.h>
#include <kis_color_button.h>
#include <QComboBox>
#include <KisAngleSelector.h>
#include <KisAngleGauge.h>
#include <QButtonGroup>
#include <QFormLayout>
#include <QGridLayout>
#include <QRadioButton>
#include "KisLayerStyleAngleSelector.h"
#include <kis_image.h>
#include <kis_undo_stores.h>
#include <kis_paint_layer.h>
#include <kis_paint_device.h>
#include <KoColor.h>


template <typename Type, typename TypeSP = QSharedPointer<Type>>
TypeSP fetchResourceLazy(KoResourceSignature signature,
                         KisResourcesInterfaceSP resourcesInterface)
{
    if (signature.type.isEmpty()) return nullptr;

    auto source = resourcesInterface->source<Type>(signature.type);

    auto resource = source.bestMatch(signature.md5sum, signature.filename, signature.name);
    if (!resource) {
        qWarning() << "WARNING: failed to find a resource for layer sytle" << signature;
        resource = source.fallbackResource();
    }

    return resource ? resource->clone().template dynamicCast<Type>() : nullptr;
}

KoAbstractGradientSP fetchGradientLazy(KoResourceSignature signature, KisResourcesInterfaceSP resourcesInterface)
{
    return fetchResourceLazy<KoAbstractGradient>(signature, resourcesInterface);
}

KoPatternSP fetchPatternLazy(KoResourceSignature signature, KisResourcesInterfaceSP resourcesInterface)
{
    return fetchResourceLazy<KoPattern>(signature, resourcesInterface);
}

KoAbstractGradientSP cloneAndPrepareGradientFromGUI(KoAbstractGradientSP gradient)
{
    KIS_SAFE_ASSERT_RECOVER_RETURN_VALUE(gradient, nullptr);

    auto clonedGradient = gradient->clone().dynamicCast<KoAbstractGradient>();

    {
        QBuffer buf;
        buf.open(QFile::WriteOnly);
        clonedGradient->saveToDevice(&buf);
        buf.close();
        clonedGradient->setMD5Sum(KoMD5Generator::generateHash(buf.data()));
    }

    clonedGradient->updatePreview();

    return clonedGradient;
}


/********************************************************************/
/***** ImageStudio: classic editor look ******************************/
/********************************************************************/

namespace {

const int EffectKindRole = Qt::UserRole + 1;
const int EffectInstanceRole = Qt::UserRole + 2;
const int EffectPlusRole = Qt::UserRole + 3;
const int EffectIndentRole = Qt::UserRole + 4;

/**
 * Draws the effect list rows: an indent for Contour and Texture, and a "+"
 * button at the right end of effects that can be added more than once.
 */
class EffectListDelegate : public QStyledItemDelegate
{
public:
    EffectListDelegate(std::function<void(int, int)> plusClicked, QObject *parent)
        : QStyledItemDelegate(parent)
        , m_plusClicked(plusClicked)
    {
    }

    static QRect plusRect(const QRect &row)
    {
        const int side = 16;
        return QRect(row.right() - side - 8, row.center().y() - side / 2 + 1, side, side);
    }

    /// the check box of a row, at the left after the indent
    static QRect checkRect(const QRect &row, bool indent)
    {
        const int side = 14;
        return QRect(row.left() + (indent ? 26 : 10), row.center().y() - side / 2 + 1, side, side);
    }

    static bool isCheckable(const QModelIndex &index)
    {
        return index.flags() & Qt::ItemIsUserCheckable;
    }

    /**
     * ImageStudio: rows drawn like the classic editor: dark list, the selected
     * row a lighter gray band with white text, an outlined check box, and the
     * name after it. Styles and Blending Options start where the boxes do.
     */
    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        const QRect row = option.rect;
        const bool indent = index.data(EffectIndentRole).toBool();
        const bool enabled = (option.state & QStyle::State_Enabled) && (index.flags() & Qt::ItemIsEnabled);
        const bool selected = option.state & QStyle::State_Selected;
        const QColor base = option.palette.color(QPalette::Base);
        QColor text = option.palette.color(QPalette::Text);

        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, false);

        if (selected) {
            // a lighter band, never the light theme highlight
            painter->fillRect(row, base.lightness() < 128 ? base.lighter(145) : base.darker(115));
            text = base.lightness() < 128 ? QColor(Qt::white) : QColor(Qt::black);
        }
        if (!enabled) text.setAlphaF(0.4);

        // separator line under each row
        painter->setPen(QPen(option.palette.color(QPalette::Window).darker(125), 1));
        painter->drawLine(row.bottomLeft(), row.bottomRight());

        int textLeft = row.left() + (indent ? 26 : 10);
        if (isCheckable(index)) {
            const QRect box = checkRect(row, indent);
            QColor frame = text;
            frame.setAlphaF(enabled ? 0.75 : 0.3);
            painter->setPen(QPen(frame, 1));
            painter->setBrush(Qt::NoBrush);
            painter->drawRect(QRectF(box).adjusted(0.5, 0.5, -0.5, -0.5));

            if (index.data(Qt::CheckStateRole).toInt() == Qt::Checked) {
                painter->setRenderHint(QPainter::Antialiasing, true);
                painter->setPen(QPen(text, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                const QPointF o = box.topLeft();
                QPolygonF tick;
                tick << o + QPointF(3.0, 7.2) << o + QPointF(5.8, 10.2) << o + QPointF(11.0, 3.8);
                painter->drawPolyline(tick);
                painter->setRenderHint(QPainter::Antialiasing, false);
            }
            textLeft = box.right() + 9;
        }

        QFont font = option.font;
        painter->setFont(font);
        painter->setPen(text);
        QRect textRect(textLeft, row.top(), row.right() - textLeft - 30, row.height());
        painter->drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter,
                          option.fontMetrics.elidedText(index.data(Qt::DisplayRole).toString(), Qt::ElideRight, textRect.width()));

        if (index.data(EffectPlusRole).toBool()) {
            const QRectF r = QRectF(plusRect(row)).adjusted(0.5, 0.5, -0.5, -0.5);
            painter->setRenderHint(QPainter::Antialiasing, true);
            painter->setPen(QPen(text, 1.3));
            painter->setBrush(Qt::NoBrush);
            painter->drawRoundedRect(r, 2, 2);
            const QPointF center = r.center();
            painter->drawLine(QPointF(center.x() - 4, center.y()), QPointF(center.x() + 4, center.y()));
            painter->drawLine(QPointF(center.x(), center.y() - 4), QPointF(center.x(), center.y() + 4));
        }
        painter->restore();
    }

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        QSize size = QStyledItemDelegate::sizeHint(option, index);
        size.setHeight(qMax(size.height(), option.fontMetrics.height() + 14));
        return size;
    }

    bool editorEvent(QEvent *event, QAbstractItemModel *model, const QStyleOptionViewItem &option, const QModelIndex &index) override
    {
        const bool isMouse = event->type() == QEvent::MouseButtonRelease || event->type() == QEvent::MouseButtonPress ||
                             event->type() == QEvent::MouseButtonDblClick;
        if (!isMouse) {
            // Space toggles the selected row's check box
            if (event->type() == QEvent::KeyPress && isCheckable(index) &&
                static_cast<QKeyEvent*>(event)->key() == Qt::Key_Space) {
                toggle(model, index);
                return true;
            }
            return false;
        }

        QMouseEvent *mouseEvent = static_cast<QMouseEvent*>(event);
        if (mouseEvent->button() != Qt::LeftButton) return false;

        if (index.data(EffectPlusRole).toBool() && plusRect(option.rect).contains(mouseEvent->pos())) {
            if (event->type() == QEvent::MouseButtonRelease) {
                const int kind = index.data(EffectKindRole).toInt();
                const int instance = index.data(EffectInstanceRole).toInt();
                // the list is rebuilt by the callback, call it once the
                // event has been handled
                auto callback = m_plusClicked;
                QTimer::singleShot(0, [callback, kind, instance] () { callback(kind, instance); });
            }
            return true;
        }

        if (!isCheckable(index) || !(index.flags() & Qt::ItemIsEnabled)) return false;

        const bool onBox = checkRect(option.rect, index.data(EffectIndentRole).toBool())
                               .adjusted(-4, -4, 4, 4).contains(mouseEvent->pos());

        if (event->type() == QEvent::MouseButtonRelease) {
            if (onBox) {
                // the box switches the effect on or off
                toggle(model, index);
            } else if (index.data(Qt::CheckStateRole).toInt() != Qt::Checked) {
                // clicking the name of an effect that is off switches it on
                // and shows its page, as in the classic editor
                model->setData(index, Qt::Checked, Qt::CheckStateRole);
            }
        }
        // presses select the row (the view does that); a double click on
        // the box must not toggle twice
        return onBox && event->type() == QEvent::MouseButtonDblClick;
    }

    static void toggle(QAbstractItemModel *model, const QModelIndex &index)
    {
        const bool checked = index.data(Qt::CheckStateRole).toInt() == Qt::Checked;
        model->setData(index, checked ? Qt::Unchecked : Qt::Checked, Qt::CheckStateRole);
    }

private:
    std::function<void(int, int)> m_plusClicked;
};

/**
 * Replaces a Krita slider spin box by the classic editor's row: a thin slider,
 * a value box and the unit after it. The original box stays (hidden) as the
 * value holder, so the page code that reads and writes it keeps working.
 */
void makeClassicSliderRow(KisSliderSpinBox *box)
{
    QWidget *parent = box->parentWidget();
    if (!parent || !parent->layout()) return;

    QLayout *ownerLayout = nullptr;
    QList<QLayout*> layouts = parent->findChildren<QLayout*>();
    layouts.prepend(parent->layout());
    Q_FOREACH (QLayout *layout, layouts) {
        if (layout->indexOf(box) >= 0) {
            ownerLayout = layout;
            break;
        }
    }
    if (!ownerLayout) return;

    QWidget *row = new QWidget(parent);
    QHBoxLayout *rowLayout = new QHBoxLayout(row);
    rowLayout->setContentsMargins(0, 0, 0, 0);
    rowLayout->setSpacing(8);

    QSlider *slider = new QSlider(Qt::Horizontal, row);
    slider->setFixedWidth(116);
    slider->setRange(box->minimum(), box->maximum());
    slider->setValue(box->value());

    QSpinBox *spin = new QSpinBox(row);
    spin->setButtonSymbols(QAbstractSpinBox::NoButtons);
    spin->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    spin->setFixedWidth(52);
    spin->setRange(box->minimum(), box->maximum());
    spin->setValue(box->value());

    QString unit = box->suffix().trimmed();
    QLabel *unitLabel = new QLabel(unit, row);
    unitLabel->setMinimumWidth(22);

    rowLayout->addWidget(slider);
    rowLayout->addWidget(spin);
    rowLayout->addWidget(unitLabel);
    rowLayout->addStretch(1);

    row->setToolTip(box->toolTip());
    row->setEnabled(box->isEnabled());

    ownerLayout->replaceWidget(box, row);
    box->hide();

    QObject::connect(slider, &QSlider::valueChanged, box, [box] (int value) { box->setValue(value); });
    QObject::connect(spin, QOverload<int>::of(&QSpinBox::valueChanged), box, [box] (int value) { box->setValue(value); });
    QObject::connect(box, QOverload<int>::of(&KisSliderSpinBox::valueChanged), row, [box, slider, spin] (int value) {
        // the page may change the range (units, modes) at any time
        if (slider->maximum() != box->maximum() || slider->minimum() != box->minimum()) {
            slider->setRange(box->minimum(), box->maximum());
            spin->setRange(box->minimum(), box->maximum());
        }
        KisSignalsBlocker b(slider, spin);
        slider->setValue(value);
        spin->setValue(value);
    });

    // the label buddies pointed at the hidden box
    Q_FOREACH (QLabel *label, parent->findChildren<QLabel*>()) {
        if (label->buddy() == box) label->setBuddy(spin);
    }

    // follow enabled state changes of the original box
    class EnableWatcher : public QObject {
    public:
        EnableWatcher(QWidget *source, QWidget *target) : QObject(source), m_target(target) {
            source->installEventFilter(this);
        }
        bool eventFilter(QObject *, QEvent *event) override {
            if (event->type() == QEvent::EnabledChange) {
                m_target->setEnabled(static_cast<QWidget*>(parent())->isEnabled());
            }
            return false;
        }
    private:
        QWidget *m_target;
    };
    new EnableWatcher(box, row);
}

} // namespace

// ImageStudio: helpers that bring the effect pages to the classic editor's
// layout without rewriting their .ui files
namespace {

bool layoutContains(QLayout *layout, QWidget *widget)
{
    if (!layout) return false;
    for (int i = 0; i < layout->count(); i++) {
        QLayoutItem *item = layout->itemAt(i);
        if (item->widget() == widget) return true;
        if (item->layout() && layoutContains(item->layout(), widget)) return true;
    }
    return false;
}

QFormLayout *formOf(QWidget *widget)
{
    QWidget *parent = widget ? widget->parentWidget() : nullptr;
    while (parent) {
        Q_FOREACH (QFormLayout *form, parent->findChildren<QFormLayout*>()) {
            if (layoutContains(form, widget)) return form;
        }
        parent = parent->parentWidget();
    }
    return nullptr;
}

/// puts \p replacement where \p old sits in its layout and hides \p old
void replaceInLayout(QWidget *old, QWidget *replacement)
{
    QWidget *parent = old->parentWidget();
    while (parent) {
        if (QLayout *layout = parent->layout()) {
            if (QLayoutItem *item = layout->replaceWidget(old, replacement)) {
                delete item;
                old->hide();
                return;
            }
        }
        parent = parent->parentWidget();
    }
}

/// a list with two or three choices becomes a row of radio buttons
QWidget *comboToRadios(QComboBox *combo)
{
    QWidget *box = new QWidget(combo->parentWidget());
    QHBoxLayout *layout = new QHBoxLayout(box);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(18);

    QButtonGroup *group = new QButtonGroup(box);
    for (int i = 0; i < combo->count(); i++) {
        QRadioButton *radio = new QRadioButton(combo->itemText(i), box);
        group->addButton(radio, i);
        layout->addWidget(radio);
    }
    layout->addStretch(1);
    if (QAbstractButton *button = group->button(qMax(0, combo->currentIndex()))) {
        button->setChecked(true);
    }

    QObject::connect(group, &QButtonGroup::idClicked, combo, &QComboBox::setCurrentIndex);
    QObject::connect(combo, QOverload<int>::of(&QComboBox::currentIndexChanged), box, [group](int index) {
        if (QAbstractButton *button = group->button(index)) {
            QSignalBlocker blocker(group);
            button->setChecked(true);
        }
    });

    replaceInLayout(combo, box);
    return box;
}

/// the gradient Method list (values = psd_gradient_method)
QComboBox *createMethodCombo(QWidget *parent)
{
    QComboBox *combo = new QComboBox(parent);
    combo->addItem(i18nc("gradient method", "Perceptual"));
    combo->addItem(i18nc("gradient method", "Linear"));
    combo->addItem(i18nc("gradient method", "Classic"));
    combo->addItem(i18nc("gradient method", "Smooth"));
    combo->setToolTip(i18n("How the colors of the gradient blend into each other"));
    combo->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    combo->setMinimumWidth(120);
    return combo;
}

/// the angle dial with a "Reset Alignment" button after it
QPushButton *addResetAlignmentButton(QWidget *angleSelector)
{
    QWidget *row = new QWidget(angleSelector->parentWidget());
    QHBoxLayout *layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);
    replaceInLayout(angleSelector, row);
    layout->addWidget(angleSelector);
    angleSelector->show();
    QPushButton *button = new QPushButton(i18n("Reset Alignment"), row);
    button->setToolTip(i18n("Move the gradient back to the center of the layer"));
    layout->addWidget(button);
    layout->addStretch(1);
    return button;
}

/// margins and padding of the classic editor: right-aligned labels in one
/// column, 10 px between label and control, 6 px between rows, roomy group
/// boxes, and a gap after each contour thumbnail
void applyClassicSpacing(QWidget *page)
{
    Q_FOREACH (QFormLayout *form, page->findChildren<QFormLayout*>()) {
        form->setHorizontalSpacing(10);
        form->setVerticalSpacing(6);
        form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
        for (int row = 0; row < form->rowCount(); row++) {
            QLayoutItem *label = form->itemAt(row, QFormLayout::LabelRole);
            if (label && label->widget()) {
                label->widget()->setMinimumWidth(112);
                if (QLabel *text = qobject_cast<QLabel*>(label->widget())) {
                    text->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
                }
            }
        }
    }

    Q_FOREACH (QGroupBox *group, page->findChildren<QGroupBox*>()) {
        if (group->layout()) {
            group->layout()->setContentsMargins(12, 8, 12, 10);
        }
    }

    Q_FOREACH (KisCmbContour *contour, page->findChildren<KisCmbContour*>()) {
        Q_FOREACH (QHBoxLayout *row, page->findChildren<QHBoxLayout*>()) {
            const int index = row->indexOf(contour);
            if (index >= 0) {
                row->insertSpacing(index + 1, 12);
                break;
            }
        }
    }
}

/// Bevel and Emboss shading: one dial for Angle and Altitude, as in the
/// classic editor. The dial spans both rows; the angle value and Use Global
/// Light sit on the first row, the altitude value on the second.
void arrangeBevelShading(QWidget *page)
{
    if (!page) return;
    KisLayerStyleAngleSelector *selector = page->findChild<KisLayerStyleAngleSelector*>("angleSelector");
    QWidget *altitude = page->findChild<QWidget*>("intAltitude");
    QLabel *angleLabel = page->findChild<QLabel*>("label_7");
    if (!selector || !altitude || !angleLabel) return;

    KisAngleGauge *gauge = selector->angleSelector()->findChild<KisAngleGauge*>();
    QFormLayout *form = formOf(altitude);
    if (!gauge || !form) return;

    // take the Altitude row out of the form, keep its label
    int altitudeRow = -1;
    QFormLayout::ItemRole role;
    form->getWidgetPosition(altitude, &altitudeRow, &role);
    if (altitudeRow < 0) return;
    QFormLayout::TakeRowResult taken = form->takeRow(altitudeRow);
    QWidget *altitudeLabel = taken.labelItem ? taken.labelItem->widget() : nullptr;
    delete taken.labelItem;
    delete taken.fieldItem;

    // labels: Angle at the top, Altitude at the bottom
    QWidget *labels = new QWidget(angleLabel->parentWidget());
    QVBoxLayout *labelsLayout = new QVBoxLayout(labels);
    labelsLayout->setContentsMargins(0, 0, 0, 0);
    labelsLayout->setSpacing(6);
    replaceInLayout(angleLabel, labels);
    labelsLayout->addWidget(angleLabel);
    angleLabel->show();
    labelsLayout->addStretch(1);
    if (altitudeLabel) {
        if (QLabel *text = qobject_cast<QLabel*>(altitudeLabel)) {
            text->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        }
        labelsLayout->addWidget(altitudeLabel);
        altitudeLabel->show();
    }
    labels->setMinimumWidth(112);

    // controls: dial over two rows, values beside it
    QWidget *controls = new QWidget(selector->parentWidget());
    QGridLayout *grid = new QGridLayout(controls);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(8);
    grid->setVerticalSpacing(6);
    replaceInLayout(selector, controls);

    if (gauge->parentWidget() && gauge->parentWidget()->layout()) {
        gauge->parentWidget()->layout()->removeWidget(gauge);
    }
    gauge->setFixedSize(52, 52);
    grid->addWidget(gauge, 0, 0, 2, 1, Qt::AlignVCenter);
    grid->addWidget(selector, 0, 1, Qt::AlignLeft | Qt::AlignVCenter);
    selector->show();
    gauge->show();

    if (QSpinBox *spin = qobject_cast<QSpinBox*>(altitude)) {
        spin->setSuffix(QString::fromUtf8("\u00B0"));
    }
    altitude->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    grid->addWidget(altitude, 1, 1, Qt::AlignLeft | Qt::AlignVCenter);
    altitude->show();
    grid->setColumnStretch(2, 1);
}

} // namespace

KisDlgLayerStyle::KisDlgLayerStyle(KisPSDLayerStyleSP layerStyle, KisCanvasResourceProvider *resourceProvider, QWidget *parent)
    : KoDialog(parent)
    , m_layerStyle(layerStyle)
    , m_initialLayerStyle(layerStyle->clone().dynamicCast<KisPSDLayerStyle>())
    , m_isSwitchingPredefinedStyle(false)
    , m_sanityLayerStyleDirty(false)
    , m_temporaryStorageLock("temporary layer style dependencies storage", std::defer_lock)
{
    // ImageStudio: title and buttons as in the classic editor. OK, Cancel
    // and New Style... sit in the right column of the page.
    setCaption(i18n("Layer Style"));
    setButtons(None);

    // ImageStudio: read the effect picked in the Layers panel's fx menu (or
    // the last page) before anything below selects a row. Building the list
    // selects a row too, and changePage() saves that row as "current", which
    // used to overwrite the pick, so the dialog opened on Blending Options
    // with nothing switched on.
    int openKind = int(KindBlending);
    bool enableOnOpen = false;
    {
        KisConfig rcfg(true);
        openKind = qBound(int(KindStyles), rcfg.readEntry("KisDlgLayerStyle::current", int(KindBlending)), int(KindStroke));
        if (openKind == KindStyles) openKind = KindBlending;
        enableOnOpen = rcfg.readEntry("KisDlgLayerStyle::enableOnOpen", false);
        if (enableOnOpen) {
            KisConfig(false).writeEntry("KisDlgLayerStyle::enableOnOpen", false);
        }
    }

    // ImageStudio: show the first change on the canvas at once, then at most
    // one preview per 80 ms while a slider is dragged (previews that the
    // canvas can't keep up with are dropped, see LayerStylePreviewQueue,
    // so only the newest one is ever rendered). Krita waited
    // for one second without changes (POSTPONE), so the preview seemed stuck
    // until the user stopped and clicked somewhere else.
    m_configChangedCompressor =
        new KisSignalCompressor(80, KisSignalCompressor::FIRST_ACTIVE, this);
    connect(m_configChangedCompressor, SIGNAL(timeout()), SIGNAL(configChanged()));

    QWidget *page = new QWidget(this);
    wdgLayerStyles.setupUi(page);
    setMainWidget(page);
    // ImageStudio: Preview switches the live canvas preview, the swatch below
    // it shows the effects on a gray square
    connect(wdgLayerStyles.chkPreview, SIGNAL(toggled(bool)), SLOT(slotPreviewToggled(bool)));
    connect(wdgLayerStyles.btnOk, SIGNAL(clicked()), SLOT(accept()));
    connect(wdgLayerStyles.btnCancel, SIGNAL(clicked()), SLOT(reject()));
    wdgLayerStyles.btnOk->setDefault(true);
    wdgLayerStyles.btnLoadStyle->setVisible(false);
    wdgLayerStyles.btnSaveStyle->setVisible(false);
    wdgLayerStyles.chkMasterFxSwitch->setVisible(false);
    wdgLayerStyles.lblName->setVisible(false);
    wdgLayerStyles.txtName->setVisible(false);

    m_previewSwatchCompressor = new KisSignalCompressor(150, KisSignalCompressor::POSTPONE, this);
    connect(m_previewSwatchCompressor, SIGNAL(timeout()), SLOT(slotUpdatePreviewSwatch()));

    wdgLayerStyles.lstStyleSelector->setItemDelegate(
        new EffectListDelegate([this] (int kind, int instance) { slotAddEffectCopy(kind, instance); },
                               wdgLayerStyles.lstStyleSelector));
    wdgLayerStyles.lstStyleSelector->setSelectionMode(QAbstractItemView::SingleSelection);

    wdgLayerStyles.btnFxMenu->setIcon(KisIconUtils::loadIcon("layer_fx"));
    wdgLayerStyles.btnMoveUp->setIcon(KisIconUtils::loadIcon("arrowup"));
    wdgLayerStyles.btnMoveDown->setIcon(KisIconUtils::loadIcon("arrowdown"));
    wdgLayerStyles.btnDelete->setIcon(KisIconUtils::loadIcon("layer_delete"));
    Q_FOREACH (QToolButton *button, QList<QToolButton*>({wdgLayerStyles.btnFxMenu, wdgLayerStyles.btnMoveUp,
                                                          wdgLayerStyles.btnMoveDown, wdgLayerStyles.btnDelete})) {
        button->setIconSize(QSize(16, 16));
    }
    {
        QMenu *fxMenu = new QMenu(wdgLayerStyles.btnFxMenu);
        fxMenu->addAction(i18n("Show All Effects"), this, SLOT(slotShowAllEffects()));
        fxMenu->addAction(i18n("Show Used Effects"), this, SLOT(slotShowUsedEffects()));
        fxMenu->addSeparator();
        fxMenu->addAction(i18n("Reset to Default List"), this, SLOT(slotResetEffectList()));
        wdgLayerStyles.btnFxMenu->setMenu(fxMenu);
    }
    connect(wdgLayerStyles.btnMoveUp, SIGNAL(clicked()), SLOT(slotMoveEffectUp()));
    connect(wdgLayerStyles.btnMoveDown, SIGNAL(clicked()), SLOT(slotMoveEffectDown()));
    connect(wdgLayerStyles.btnDelete, SIGNAL(clicked()), SLOT(slotDeleteEffect()));

    connect(wdgLayerStyles.lstStyleSelector, SIGNAL(itemChanged(QListWidgetItem*)), SLOT(slotEffectItemChanged(QListWidgetItem*)));

    m_stylesSelector = new StylesSelector(this);
    connect(m_stylesSelector, SIGNAL(styleSelected(KisPSDLayerStyleSP)), SLOT(notifyPredefinedStyleSelected(KisPSDLayerStyleSP)));
    wdgLayerStyles.stylesStack->addWidget(m_stylesSelector);

    m_blendingOptions = new BlendingOptions(this);
    wdgLayerStyles.stylesStack->addWidget(m_blendingOptions);

    m_dropShadow = new DropShadow(DropShadow::DropShadowMode, this);
    wdgLayerStyles.stylesStack->addWidget(m_dropShadow);
    connect(m_dropShadow, SIGNAL(configChanged()), SLOT(notifyGuiConfigChanged()));

    m_innerShadow = new DropShadow(DropShadow::InnerShadowMode, this);
    wdgLayerStyles.stylesStack->addWidget(m_innerShadow);
    connect(m_innerShadow, SIGNAL(configChanged()), SLOT(notifyGuiConfigChanged()));

    m_outerGlow = new InnerGlow(InnerGlow::OuterGlowMode, resourceProvider, this);
    wdgLayerStyles.stylesStack->addWidget(m_outerGlow);
    connect(m_outerGlow, SIGNAL(configChanged()), SLOT(notifyGuiConfigChanged()));

    m_innerGlow = new InnerGlow(InnerGlow::InnerGlowMode, resourceProvider, this);
    wdgLayerStyles.stylesStack->addWidget(m_innerGlow);
    connect(m_innerGlow, SIGNAL(configChanged()), SLOT(notifyGuiConfigChanged()));

    // Contour and Texture are sub-styles of Bevel and Emboss
    // They are only applied to canvas when Bevel and Emboss is active.
    m_contour = new Contour(this);
    m_texture = new Texture(this);
    m_bevelAndEmboss = new BevelAndEmboss(m_contour, m_texture, this);

    wdgLayerStyles.stylesStack->addWidget(m_bevelAndEmboss);
    wdgLayerStyles.stylesStack->addWidget(m_contour);
    wdgLayerStyles.stylesStack->addWidget(m_texture);

    connect(m_bevelAndEmboss, SIGNAL(configChanged()), SLOT(notifyGuiConfigChanged()));

    m_satin = new Satin(this);
    wdgLayerStyles.stylesStack->addWidget(m_satin);
    connect(m_satin, SIGNAL(configChanged()), SLOT(notifyGuiConfigChanged()));

    m_colorOverlay = new ColorOverlay(this);
    wdgLayerStyles.stylesStack->addWidget(m_colorOverlay);
    connect(m_colorOverlay, SIGNAL(configChanged()), SLOT(notifyGuiConfigChanged()));

    m_gradientOverlay = new GradientOverlay(resourceProvider, this);
    wdgLayerStyles.stylesStack->addWidget(m_gradientOverlay);
    connect(m_gradientOverlay, SIGNAL(configChanged()), SLOT(notifyGuiConfigChanged()));

    m_patternOverlay = new PatternOverlay(this);
    wdgLayerStyles.stylesStack->addWidget(m_patternOverlay);
    connect(m_patternOverlay, SIGNAL(configChanged()), SLOT(notifyGuiConfigChanged()));

    m_stroke = new Stroke(resourceProvider, this);
    wdgLayerStyles.stylesStack->addWidget(m_stroke);
    connect(m_stroke, SIGNAL(configChanged()), SLOT(notifyGuiConfigChanged()));

    decoratePages();

    connect(wdgLayerStyles.lstStyleSelector,
            SIGNAL(currentItemChanged(QListWidgetItem*,QListWidgetItem*)),
             this, SLOT(changePage(QListWidgetItem*,QListWidgetItem*)));

    // ImageStudio: the delegate draws its own check boxes and selected row,
    // so the list keeps the theme's palette (Krita lightened the Window
    // color here, which turned the selected row white)


    notifyPredefinedStyleSelected(layerStyle);

    // ImageStudio: open on the effect picked in the Layers panel's fx menu
    // (stored as a page number) and switch it on, like the classic editor
    {
        selectEffect(openKind, 0);

        if (enableOnOpen) {
            QListWidgetItem *item = currentEffectItem();
            if (item && item->data(EffectKindRole).toInt() == openKind &&
                (item->flags() & Qt::ItemIsUserCheckable) && item->checkState() != Qt::Checked) {
                // switches the effect on in the style (slotEffectItemChanged)
                item->setCheckState(Qt::Checked);
                // the caller applies this to the canvas as soon as the dialog
                // is created, without waiting for the change signal (it
                // starts before the caller can connect to it)
                m_changedOnOpen = true;
            }
        }
    }
    m_previewSwatchCompressor->start();

    connect(m_dropShadow, SIGNAL(globalAngleChanged(int)), SLOT(syncGlobalAngle(int)));
    connect(m_innerShadow, SIGNAL(globalAngleChanged(int)), SLOT(syncGlobalAngle(int)));
    connect(m_bevelAndEmboss, SIGNAL(globalAngleChanged(int)), SLOT(syncGlobalAngle(int)));


    connect(wdgLayerStyles.btnNewStyle, SIGNAL(clicked()), SLOT(slotNewStyle()));
    connect(wdgLayerStyles.btnLoadStyle, SIGNAL(clicked()), SLOT(slotLoadStyle()));
    connect(wdgLayerStyles.btnSaveStyle, SIGNAL(clicked()), SLOT(slotSaveStyle()));

    connect(wdgLayerStyles.chkMasterFxSwitch, SIGNAL(toggled(bool)), SLOT(slotMasterFxSwitchChanged(bool)));

    connect(this, SIGNAL(accepted()), SLOT(slotNotifyOnAccept()));
    connect(this, SIGNAL(rejected()), SLOT(slotNotifyOnReject()));
}

KisDlgLayerStyle::~KisDlgLayerStyle()
{
}

void KisDlgLayerStyle::slotMasterFxSwitchChanged(bool value)
{
    // ImageStudio: the switch is hidden (the Effects eye in the Layers panel
    // does this job), so the dialog stays editable when effects are off
    Q_UNUSED(value);
    updateListButtons();
    notifyGuiConfigChanged();
}

void KisDlgLayerStyle::notifyGuiConfigChanged()
{
    if (m_isSwitchingPredefinedStyle) return;

    m_configChangedCompressor->start();
    if (m_previewSwatchCompressor) m_previewSwatchCompressor->start();
    m_sanityLayerStyleDirty = true;

    m_stylesSelector->notifyExternalStyleChanged(m_layerStyle->name(), m_layerStyle->uuid());
}

void KisDlgLayerStyle::notifyPredefinedStyleSelected(KisPSDLayerStyleSP style)
{
    m_isSwitchingPredefinedStyle = true;
    setStyle(style);
    m_isSwitchingPredefinedStyle = false;
    m_configChangedCompressor->start();
}

void KisDlgLayerStyle::slotBevelAndEmbossChanged(QListWidgetItem*)
{
    // Contour and Texture only apply while Bevel & Emboss is on
    const bool bevelOn = m_layerStyle->bevelAndEmboss()->effectEnabled();
    QListWidget *list = wdgLayerStyles.lstStyleSelector;
    for (int row = 0; row < list->count(); row++) {
        QListWidgetItem *item = list->item(row);
        const int kind = item->data(EffectKindRole).toInt();
        if (kind == KindContour || kind == KindTexture) {
            item->setFlags(bevelOn ? (item->flags() | Qt::ItemIsEnabled) : (item->flags() & ~Qt::ItemIsEnabled));
        }
    }
}

void KisDlgLayerStyle::slotNotifyOnAccept()
{
    if (m_configChangedCompressor->isActive()) {
        m_configChangedCompressor->stop();
        Q_EMIT configChanged();
    }
}

void KisDlgLayerStyle::slotNotifyOnReject()
{
    notifyPredefinedStyleSelected(m_initialLayerStyle);

    m_configChangedCompressor->stop();
    Q_EMIT configChanged();
}

bool checkCustomNameAvailable(const QString &name)
{
    Q_UNUSED(name);
    const QString customName = "CustomStyles.asl";
    KoResourceServer<KisPSDLayerStyle> *server = KisResourceServerProvider::instance()->layerStyleServer();
    KoResourceSP resource = server->resource("", "", customName);
    return !resource;
}

QString selectAvailableStyleName(const QString &name)
{
    QString finalName = name;
    if (checkCustomNameAvailable(finalName)) {
        return finalName;
    }

    int i = 0;

    do {
        finalName = QString("%1%2").arg(name).arg(i++);
    } while (!checkCustomNameAvailable(finalName));

    return finalName;
}

void KisDlgLayerStyle::slotNewStyle()
{
    bool success;
    QString styleName =
        QInputDialog::getText(this,
                              i18nc("@title:window", "Enter new style name"),
                              i18nc("@label:textbox", "Name:"),
                              QLineEdit::Normal,
                              i18nc("Default name for a new style", "New Style"),
                              &success);

    if (!success)
        return;

    KisPSDLayerStyleSP clone = this->style()->clone().dynamicCast<KisPSDLayerStyle>();
    clone->setName(styleName);
    clone->setUuid(QUuid::createUuid());
    clone->setFilename(clone->uuid().toString());
    clone->setValid(true);

    const QString customStylesStorageLocation = "asl/CustomStyles.asl";
    QString resourceDir = KoResourcePaths::getAppDataLocation();
    QString storagePath = resourceDir + "/" + customStylesStorageLocation;

    bool resourceAdded = false;

    if (KisResourceLocator::instance()->hasStorage(storagePath)) {
        // we should side-load dependent resources to make sure they are loaded to the server as well
        KIS_SAFE_ASSERT_RECOVER_NOOP(KisRequiredResourcesOperators::hasLocalResourcesSnapshot(clone.data()));
        KisAslLayerStyleSerializer::sideLoadLinkedResources(clone.data(), clone->resourcesInterface());
        clone->setResourcesInterface(KisGlobalResourcesInterface::instance());

        // storage is named by the folder + filename, NOT the full filepath
        resourceAdded = KisResourceUserOperations::addResourceWithUserInput(this, clone, customStylesStorageLocation);
    } else {
        KisAslLayerStyleSerializer serializer;
        serializer.setStyles(QVector<KisPSDLayerStyleSP>() << clone);
        serializer.saveToFile(storagePath);
        QSharedPointer<KisResourceStorage> storage = QSharedPointer<KisResourceStorage>(new KisResourceStorage(storagePath));
        resourceAdded = KisResourceLocator::instance()->addStorage(storagePath, storage);

        KisResourcesInterfaceSP interface = KisGlobalResourcesInterface::instance();
        auto adapter = interface->source<KisPSDLayerStyle>(ResourceType::LayerStyles);
        clone = adapter.bestMatch(clone->md5Sum(false), clone->filename(), clone->name());
        resourceAdded = bool(clone);
    }

    if (resourceAdded) {
        m_stylesSelector->addNewStyle(customStylesStorageLocation, clone);

        setStyle(clone);

        // focus on the recently added item
        wdgLayerStyles.stylesStack->setCurrentWidget(m_stylesSelector);
    }
}

QString createNewAslPath(QString resourceFolderPath, QString filename)
{
    return resourceFolderPath + '/' + "asl" + '/' + filename;
}

void KisDlgLayerStyle::slotLoadStyle()
{
    KoFileDialog dialog(this, KoFileDialog::OpenFile, "layerstyle");
    dialog.setDefaultDir(QStandardPaths::writableLocation(QStandardPaths::DownloadLocation));
    dialog.setMimeTypeFilters({"application/x-photoshop-style-library"});
    dialog.setCaption(i18n("Select ASL file"));

    const QString filename = dialog.filename();

    // XXX: implement a resource loader targeting layer style libraries
    // const auto resource = KisResourceUserOperations::importResourceFileWithUserInput(this, "", ResourceType::LayerStylesLibrary, filename);
    // if (resource) {
    //     m_stylesSelector->refillCollections();
    // }

    if (!filename.isEmpty()) {
        const QFileInfo oldFileInfo(filename);

        // 0. Validate layer style
        {
            KisResourceStorageSP storage = QSharedPointer<KisResourceStorage>::create(filename);
            KIS_ASSERT(!storage.isNull());

            if (!storage->valid()) {
                qWarning() << "Attempted to import an invalid layer style library!" << filename;
                QMessageBox::warning(this,
                                     i18nc("@title:window", "ImageStudio"),
                                     i18n("Could not load layer style library %1.", filename));
                return;
            }
        }

        // 1. Copy the layer style to the resource folder
        const QString newDir = KoResourcePaths::getAppDataLocation();
        const QString newName = oldFileInfo.fileName();
        const QString newLocation = QStringLiteral("%1/%2").arg(newDir, newName);

        const QFileInfo newFileInfo(newLocation);

        if (newFileInfo.exists()) {
            if (QMessageBox::warning(this,
                                     i18nc("@title:window", "Warning"),
                                     i18n("There is already a layer style library with this name installed. Do you "
                                          "want to overwrite it?"),
                                     QMessageBox::Ok | QMessageBox::Cancel)
                == QMessageBox::Cancel) {
                return;
            } else {
                QFile::remove(newLocation);
            }
        }

        QFile::copy(filename, newLocation);

        // 2. Add the layer style as a storage/update database
        KisResourceStorageSP storage = QSharedPointer<KisResourceStorage>::create(newLocation);
        KIS_ASSERT(!storage.isNull());
        if (!KisResourceLocator::instance()->addStorage(newLocation, storage)) {
            qWarning() << "Could not add layer style library to the storages" << newLocation;
        }
        m_stylesSelector->refillCollections();
    }
}

void KisDlgLayerStyle::slotSaveStyle()
{
    QString filename; // default value?

    KoFileDialog dialog(this, KoFileDialog::SaveFile, "layerstyle");
    dialog.setCaption(i18n("Select ASL file"));
    dialog.setMimeTypeFilters(QStringList() << "application/x-photoshop-style-library", "application/x-photoshop-style-library");
    filename = dialog.filename();

    QSharedPointer<KisAslLayerStyleSerializer> serializer = QSharedPointer<KisAslLayerStyleSerializer>(new KisAslLayerStyleSerializer());

    KisPSDLayerStyleSP newStyle = style()->clone().dynamicCast<KisPSDLayerStyle>();
    newStyle->setName(QFileInfo(filename).completeBaseName());
    QVector<KisPSDLayerStyleSP> styles;
    styles << newStyle;
    serializer->setStyles(styles);
    serializer->saveToFile(filename);
}

void KisDlgLayerStyle::changePage(QListWidgetItem *current, QListWidgetItem *previous)
{
    if (m_rebuildingList) return;

    if (!current) {
        current = previous;
    }
    if (!current) return;

    const int kind = current->data(EffectKindRole).toInt();
    const int instance = current->data(EffectInstanceRole).toInt();

    if (isRepeatable(kind) && instance != currentInstanceOf(kind)) {
        storeCurrentInstances();
        loadInstanceToPage(kind, instance);
    }

    wdgLayerStyles.stylesStack->setCurrentIndex(kind);
    KisConfig(false).writeEntry("KisDlgLayerStyle::current", kind);
    updateListButtons();
}

void KisDlgLayerStyle::setStyle(KisPSDLayerStyleSP style)
{
    // we may self-assign style is some cases
    if (style != m_layerStyle) {
        m_layerStyle = style->clone().dynamicCast<KisPSDLayerStyle>();
    }
    m_sanityLayerStyleDirty = false;

    {
        m_temporaryStorageLock = KisTemporaryResourceStorageLock(m_layerStyle->name());

        auto localResourcesInterface = m_layerStyle->resourcesInterface().dynamicCast<KisLocalStrokeResources>();
        if (localResourcesInterface) {
            /// Upload all the unknown resources into the temporary storage
            /// so that immutable resource selectors could see them
            Q_FOREACH (KoResourceSP resource, localResourcesInterface->resources()) {
                auto &globalSource = KisGlobalResourcesInterface::instance()->source(resource->resourceType().first);
                const KoResourceSignature sig = resource->signature();

                if (!globalSource.exactMatch(sig.md5sum, sig.filename, sig.name)) {
                    KisAllResourcesModel *model = KisResourceModelProvider::resourceModel(resource->resourceType().first);
                    model->addResourceDeduplicateFileName(resource, m_temporaryStorageLock.storageLocation());
                }
            }
        } else {
            /// Copy all the public resources into the internal storage
            ///
            /// We only copy the KoResource-resources into the local storage, while
            /// keeping KoCanvasResource-resources still detached, hence we cannot
            /// use cloneWithResourcesSnapshot() here, which bakes canvas resources
            /// as well
            KisRequiredResourcesOperators::createLocalResourcesSnapshot(m_layerStyle.data(), KisGlobalResourcesInterface::instance());
        }

        KIS_SAFE_ASSERT_RECOVER_NOOP(KisRequiredResourcesOperators::hasLocalResourcesSnapshot(m_layerStyle.data()));
    }

    {
        KisSignalsBlocker b(m_stylesSelector);
        m_stylesSelector->notifyExternalStyleChanged(m_layerStyle->name(), m_layerStyle->uuid());
    }

    // ImageStudio: every copy starts on its first instance
    m_currentInstance.clear();
    rebuildEffectList();

    m_dropShadow->setShadow(m_layerStyle->dropShadow());
    m_innerShadow->setShadow(m_layerStyle->innerShadow());
    m_outerGlow->setConfig(m_layerStyle->outerGlow(), m_layerStyle->resourcesInterface());
    m_innerGlow->setConfig(m_layerStyle->innerGlow(), m_layerStyle->resourcesInterface());
    m_bevelAndEmboss->setBevelAndEmboss(m_layerStyle->bevelAndEmboss(), m_layerStyle->resourcesInterface());
    m_satin->setSatin(m_layerStyle->satin());
    m_colorOverlay->setColorOverlay(m_layerStyle->colorOverlay());
    m_gradientOverlay->setGradientOverlay(m_layerStyle->gradientOverlay(), m_layerStyle->resourcesInterface());
    m_patternOverlay->setPatternOverlay(m_layerStyle->patternOverlay(), m_layerStyle->resourcesInterface());
    m_stroke->setStroke(m_layerStyle->stroke(), m_layerStyle->resourcesInterface());

    wdgLayerStyles.chkMasterFxSwitch->setChecked(m_layerStyle->isEnabled());
    slotMasterFxSwitchChanged(m_layerStyle->isEnabled());
}

KisPSDLayerStyleSP KisDlgLayerStyle::style() const
{
    // create a new local resource storage for the newly created resources,
    // they are not uploaded to the database until the style itself is
    // saved in the database
    QSharedPointer<KisLocalStrokeResources> newLocalStyleResources(new KisLocalStrokeResources());

    m_layerStyle->setEnabled(wdgLayerStyles.chkMasterFxSwitch->isChecked());

    // ImageStudio: the check boxes already wrote the enabled flags into the
    // style (slotEffectItemChanged). Copies that are not on their page keep
    // their resources from the old snapshot.
    const KisResourcesInterfaceSP oldResources = m_layerStyle->resourcesInterface();
    auto keepResource = [newLocalStyleResources] (KoResourceSP resource) {
        if (resource) newLocalStyleResources->addResource(resource);
    };
    for (int i = 0; i < m_layerStyle->gradientOverlayCount(); i++) {
        if (i == currentInstanceOf(KindGradientOverlay)) continue;
        keepResource(m_layerStyle->gradientOverlay(i)->gradient(oldResources));
    }
    for (int i = 0; i < m_layerStyle->strokeCount(); i++) {
        if (i == currentInstanceOf(KindStroke)) continue;
        const psd_layer_effects_stroke *stroke = m_layerStyle->stroke(i);
        if (stroke->fillType() == psd_fill_gradient) keepResource(stroke->gradient(oldResources));
        if (stroke->fillType() == psd_fill_pattern) keepResource(stroke->pattern(oldResources));
    }

    m_dropShadow->fetchShadow(m_layerStyle->dropShadow(currentInstanceOf(KindDropShadow)));
    m_innerShadow->fetchShadow(m_layerStyle->innerShadow(currentInstanceOf(KindInnerShadow)));
    m_outerGlow->fetchConfig(m_layerStyle->outerGlow(), newLocalStyleResources);
    m_innerGlow->fetchConfig(m_layerStyle->innerGlow(), newLocalStyleResources);
    m_bevelAndEmboss->fetchBevelAndEmboss(m_layerStyle->bevelAndEmboss(), newLocalStyleResources);
    m_satin->fetchSatin(m_layerStyle->satin());
    m_colorOverlay->fetchColorOverlay(m_layerStyle->colorOverlay(currentInstanceOf(KindColorOverlay)));
    m_gradientOverlay->fetchGradientOverlay(m_layerStyle->gradientOverlay(currentInstanceOf(KindGradientOverlay)), newLocalStyleResources);
    m_patternOverlay->fetchPatternOverlay(m_layerStyle->patternOverlay(), newLocalStyleResources);
    m_stroke->fetchStroke(m_layerStyle->stroke(currentInstanceOf(KindStroke)), newLocalStyleResources);

    // reset the resources interface to the one with new resources
    m_layerStyle->setResourcesInterface(newLocalStyleResources);

    m_sanityLayerStyleDirty = false;
    m_stylesSelector->notifyExternalStyleChanged(m_layerStyle->name(), m_layerStyle->uuid());

    return m_layerStyle;
}

void KisDlgLayerStyle::syncGlobalAngle(int angle)
{
    // ImageStudio: keep the edits on the pages, then move every copy that
    // uses the global light, including the ones not shown on a page
    storeCurrentInstances();

    for (int i = 0; i < m_layerStyle->dropShadowCount(); i++) {
        if (m_layerStyle->dropShadow(i)->useGlobalLight()) m_layerStyle->dropShadow(i)->setAngle(angle);
    }
    for (int i = 0; i < m_layerStyle->innerShadowCount(); i++) {
        if (m_layerStyle->innerShadow(i)->useGlobalLight()) m_layerStyle->innerShadow(i)->setAngle(angle);
    }

    {
        KisSignalsBlocker b(m_dropShadow, m_innerShadow);
        m_dropShadow->setShadow(m_layerStyle->dropShadow(currentInstanceOf(KindDropShadow)));
        m_innerShadow->setShadow(m_layerStyle->innerShadow(currentInstanceOf(KindInnerShadow)));
    }

    if (m_layerStyle->bevelAndEmboss()->useGlobalLight()) {
        QSharedPointer<KisLocalStrokeResources> resources = m_layerStyle->resourcesInterface().dynamicCast<KisLocalStrokeResources>();
        if (resources) {
            m_bevelAndEmboss->fetchBevelAndEmboss(m_layerStyle->bevelAndEmboss(), resources);
        }
        m_layerStyle->bevelAndEmboss()->setAngle(angle);
        KisSignalsBlocker b(m_bevelAndEmboss);
        m_bevelAndEmboss->setBevelAndEmboss(m_layerStyle->bevelAndEmboss(), m_layerStyle->resourcesInterface());
    }
}

/********************************************************************/
/***** ImageStudio: effect list, copies, preview **********************/
/********************************************************************/

bool KisDlgLayerStyle::isRepeatable(int kind)
{
    return kind == KindStroke || kind == KindInnerShadow || kind == KindColorOverlay ||
           kind == KindGradientOverlay || kind == KindDropShadow;
}

int KisDlgLayerStyle::instanceCount(int kind) const
{
    switch (kind) {
    case KindDropShadow: return m_layerStyle->dropShadowCount();
    case KindInnerShadow: return m_layerStyle->innerShadowCount();
    case KindColorOverlay: return m_layerStyle->colorOverlayCount();
    case KindGradientOverlay: return m_layerStyle->gradientOverlayCount();
    case KindStroke: return m_layerStyle->strokeCount();
    default: return 1;
    }
}

int KisDlgLayerStyle::currentInstanceOf(int kind) const
{
    return qBound(0, m_currentInstance.value(kind, 0), instanceCount(kind) - 1);
}

bool KisDlgLayerStyle::effectChecked(int kind, int instance) const
{
    switch (kind) {
    case KindDropShadow: return m_layerStyle->dropShadow(instance)->effectEnabled();
    case KindInnerShadow: return m_layerStyle->innerShadow(instance)->effectEnabled();
    case KindOuterGlow: return m_layerStyle->outerGlow()->effectEnabled();
    case KindInnerGlow: return m_layerStyle->innerGlow()->effectEnabled();
    case KindBevelEmboss: return m_layerStyle->bevelAndEmboss()->effectEnabled();
    case KindContour: return m_layerStyle->bevelAndEmboss()->contourEnabled();
    case KindTexture: return m_layerStyle->bevelAndEmboss()->textureEnabled();
    case KindSatin: return m_layerStyle->satin()->effectEnabled();
    case KindColorOverlay: return m_layerStyle->colorOverlay(instance)->effectEnabled();
    case KindGradientOverlay: return m_layerStyle->gradientOverlay(instance)->effectEnabled();
    case KindPatternOverlay: return m_layerStyle->patternOverlay()->effectEnabled();
    case KindStroke: return m_layerStyle->stroke(instance)->effectEnabled();
    default: return false;
    }
}

void KisDlgLayerStyle::setEffectChecked(int kind, int instance, bool value)
{
    psd_layer_effects_shadow_base *effect = nullptr;

    switch (kind) {
    case KindDropShadow: effect = m_layerStyle->dropShadow(instance); break;
    case KindInnerShadow: effect = m_layerStyle->innerShadow(instance); break;
    case KindOuterGlow: effect = m_layerStyle->outerGlow(); break;
    case KindInnerGlow: effect = m_layerStyle->innerGlow(); break;
    case KindBevelEmboss: effect = m_layerStyle->bevelAndEmboss(); break;
    case KindContour: m_layerStyle->bevelAndEmboss()->setContourEnabled(value); return;
    case KindTexture: m_layerStyle->bevelAndEmboss()->setTextureEnabled(value); return;
    case KindSatin: effect = m_layerStyle->satin(); break;
    case KindColorOverlay: effect = m_layerStyle->colorOverlay(instance); break;
    case KindGradientOverlay: effect = m_layerStyle->gradientOverlay(instance); break;
    case KindPatternOverlay: effect = m_layerStyle->patternOverlay(); break;
    case KindStroke: effect = m_layerStyle->stroke(instance); break;
    default: return;
    }

    effect->setEffectEnabled(value);
    // unticking an effect in this dialog takes it out of the style, as in
    // the classic editor (hiding it with the eye in the Layers panel keeps it)
    if (!value) effect->setEffectPresent(false);
}

void KisDlgLayerStyle::rebuildEffectList()
{
    struct Row { int kind; QString text; bool indent; };
    const QList<Row> rows = {
        {KindStyles, i18n("Styles"), false},
        {KindBlending, i18n("Blending Options"), false},
        {KindBevelEmboss, i18n("Bevel & Emboss"), false},
        {KindContour, i18n("Contour"), true},
        {KindTexture, i18n("Texture"), true},
        {KindStroke, i18n("Stroke"), false},
        {KindInnerShadow, i18n("Inner Shadow"), false},
        {KindInnerGlow, i18n("Inner Glow"), false},
        {KindSatin, i18n("Satin"), false},
        {KindColorOverlay, i18n("Color Overlay"), false},
        {KindGradientOverlay, i18n("Gradient Overlay"), false},
        {KindPatternOverlay, i18n("Pattern Overlay"), false},
        {KindOuterGlow, i18n("Outer Glow"), false},
        {KindDropShadow, i18n("Drop Shadow"), false},
    };

    QListWidget *list = wdgLayerStyles.lstStyleSelector;
    const int selectedKind = currentKind();
    const int selectedInstance = currentInstanceOf(selectedKind);

    m_rebuildingList = true;
    {
        KisSignalsBlocker b(list);
        list->clear();

        Q_FOREACH (const Row &row, rows) {
            const int count = instanceCount(row.kind);
            for (int i = 0; i < count; i++) {
                QListWidgetItem *item = new QListWidgetItem(row.text, list);
                item->setData(EffectKindRole, row.kind);
                item->setData(EffectInstanceRole, i);
                item->setData(EffectIndentRole, row.indent);
                item->setData(EffectPlusRole, isRepeatable(row.kind) &&
                              count < KisAslLayerStyleSerializer::maxEffectInstances);

                if (row.kind != KindStyles && row.kind != KindBlending) {
                    item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
                    item->setCheckState(effectChecked(row.kind, i) ? Qt::Checked : Qt::Unchecked);
                } else {
                    item->setFlags(item->flags() & ~Qt::ItemIsUserCheckable);
                }

                const bool used = row.kind == KindStyles || row.kind == KindBlending || effectChecked(row.kind, i);
                item->setHidden(m_showUsedEffectsOnly && !used);
            }
        }
    }
    m_rebuildingList = false;

    slotBevelAndEmbossChanged(nullptr);
    selectEffect(selectedKind, selectedInstance);
}

QListWidgetItem *KisDlgLayerStyle::currentEffectItem() const
{
    return wdgLayerStyles.lstStyleSelector->currentItem();
}

int KisDlgLayerStyle::currentKind() const
{
    QListWidgetItem *item = currentEffectItem();
    return item ? item->data(EffectKindRole).toInt() : wdgLayerStyles.stylesStack->currentIndex();
}

void KisDlgLayerStyle::selectEffect(int kind, int instance)
{
    QListWidget *list = wdgLayerStyles.lstStyleSelector;
    QListWidgetItem *found = nullptr;
    for (int row = 0; row < list->count(); row++) {
        QListWidgetItem *item = list->item(row);
        if (item->data(EffectKindRole).toInt() == kind) {
            if (!found) found = item;
            if (item->data(EffectInstanceRole).toInt() == instance) {
                found = item;
                break;
            }
        }
    }

    if (found) {
        // changePage() stores the old copy and loads the new one
        list->setCurrentItem(found);
        changePage(found, nullptr);
    }
}

void KisDlgLayerStyle::storeCurrentInstances() const
{
    QSharedPointer<KisLocalStrokeResources> resources =
        m_layerStyle->resourcesInterface().dynamicCast<KisLocalStrokeResources>();

    m_dropShadow->fetchShadow(m_layerStyle->dropShadow(currentInstanceOf(KindDropShadow)));
    m_innerShadow->fetchShadow(m_layerStyle->innerShadow(currentInstanceOf(KindInnerShadow)));
    m_colorOverlay->fetchColorOverlay(m_layerStyle->colorOverlay(currentInstanceOf(KindColorOverlay)));

    if (resources) {
        m_gradientOverlay->fetchGradientOverlay(m_layerStyle->gradientOverlay(currentInstanceOf(KindGradientOverlay)), resources);
        m_stroke->fetchStroke(m_layerStyle->stroke(currentInstanceOf(KindStroke)), resources);
    }
}

void KisDlgLayerStyle::loadInstanceToPage(int kind, int instance)
{
    m_currentInstance[kind] = instance;

    // loading a page is not a change of the style
    const bool wasSwitching = m_isSwitchingPredefinedStyle;
    m_isSwitchingPredefinedStyle = true;

    switch (kind) {
    case KindDropShadow:
        m_dropShadow->setShadow(m_layerStyle->dropShadow(instance));
        break;
    case KindInnerShadow:
        m_innerShadow->setShadow(m_layerStyle->innerShadow(instance));
        break;
    case KindColorOverlay:
        m_colorOverlay->setColorOverlay(m_layerStyle->colorOverlay(instance));
        break;
    case KindGradientOverlay:
        m_gradientOverlay->setGradientOverlay(m_layerStyle->gradientOverlay(instance), m_layerStyle->resourcesInterface());
        break;
    case KindStroke:
        m_stroke->setStroke(m_layerStyle->stroke(instance), m_layerStyle->resourcesInterface());
        break;
    default:
        break;
    }

    m_isSwitchingPredefinedStyle = wasSwitching;
}

void KisDlgLayerStyle::slotEffectItemChanged(QListWidgetItem *item)
{
    if (m_rebuildingList || !item) return;
    if (!(item->flags() & Qt::ItemIsUserCheckable)) return;

    const int kind = item->data(EffectKindRole).toInt();
    const int instance = item->data(EffectInstanceRole).toInt();
    const bool checked = item->checkState() == Qt::Checked;

    if (effectChecked(kind, instance) == checked) return;

    setEffectChecked(kind, instance, checked);

    // ticking Contour or Texture switches Bevel & Emboss on, as in the
    // classic editor
    if (checked && (kind == KindContour || kind == KindTexture) &&
        !m_layerStyle->bevelAndEmboss()->effectEnabled()) {
        setEffectChecked(KindBevelEmboss, 0, true);
        rebuildEffectList();
    }

    if (kind == KindBevelEmboss) {
        slotBevelAndEmbossChanged(item);
    }

    // a ticked row shows its page, like clicking its name
    if (checked && currentEffectItem() != item) {
        wdgLayerStyles.lstStyleSelector->setCurrentItem(item);
    }

    updateListButtons();
    notifyGuiConfigChanged();
}

void KisDlgLayerStyle::slotAddEffectCopy(int kind, int instance)
{
    if (!isRepeatable(kind)) return;
    if (instanceCount(kind) >= KisAslLayerStyleSerializer::maxEffectInstances) return;

    storeCurrentInstances();

    // the new copy starts with the settings of the row whose "+" was
    // clicked, switched on, and goes above it
    switch (kind) {
    case KindDropShadow: {
        psd_layer_effects_drop_shadow copy = *m_layerStyle->dropShadow(instance);
        copy.setEffectEnabled(true);
        m_layerStyle->insertDropShadow(instance, copy);
        break;
    }
    case KindInnerShadow: {
        psd_layer_effects_inner_shadow copy = *m_layerStyle->innerShadow(instance);
        copy.setEffectEnabled(true);
        m_layerStyle->insertInnerShadow(instance, copy);
        break;
    }
    case KindColorOverlay: {
        psd_layer_effects_color_overlay copy = *m_layerStyle->colorOverlay(instance);
        copy.setEffectEnabled(true);
        m_layerStyle->insertColorOverlay(instance, copy);
        break;
    }
    case KindGradientOverlay: {
        psd_layer_effects_gradient_overlay copy = *m_layerStyle->gradientOverlay(instance);
        copy.setEffectEnabled(true);
        m_layerStyle->insertGradientOverlay(instance, copy);
        break;
    }
    case KindStroke: {
        psd_layer_effects_stroke copy = *m_layerStyle->stroke(instance);
        copy.setEffectEnabled(true);
        m_layerStyle->insertStroke(instance, copy);
        break;
    }
    }

    // the other copies of this kind moved down by one
    m_currentInstance[kind] = instance;
    loadInstanceToPage(kind, instance);
    rebuildEffectList();
    selectEffect(kind, instance);
    notifyGuiConfigChanged();
}

void KisDlgLayerStyle::moveCurrentEffect(int offset)
{
    const int kind = currentKind();
    if (!isRepeatable(kind)) return;

    const int from = currentInstanceOf(kind);
    const int to = from + offset;
    if (to < 0 || to >= instanceCount(kind)) return;

    storeCurrentInstances();

    switch (kind) {
    case KindDropShadow: m_layerStyle->moveDropShadow(from, to); break;
    case KindInnerShadow: m_layerStyle->moveInnerShadow(from, to); break;
    case KindColorOverlay: m_layerStyle->moveColorOverlay(from, to); break;
    case KindGradientOverlay: m_layerStyle->moveGradientOverlay(from, to); break;
    case KindStroke: m_layerStyle->moveStroke(from, to); break;
    }

    // the page still shows the same copy, now at its new place
    m_currentInstance[kind] = to;
    rebuildEffectList();
    selectEffect(kind, to);
    notifyGuiConfigChanged();
}

void KisDlgLayerStyle::slotMoveEffectUp()
{
    moveCurrentEffect(-1);
}

void KisDlgLayerStyle::slotMoveEffectDown()
{
    moveCurrentEffect(1);
}

void KisDlgLayerStyle::slotDeleteEffect()
{
    const int kind = currentKind();
    if (kind == KindStyles || kind == KindBlending) return;

    const int instance = currentInstanceOf(kind);

    if (isRepeatable(kind) && instanceCount(kind) > 1) {
        switch (kind) {
        case KindDropShadow: m_layerStyle->removeDropShadow(instance); break;
        case KindInnerShadow: m_layerStyle->removeInnerShadow(instance); break;
        case KindColorOverlay: m_layerStyle->removeColorOverlay(instance); break;
        case KindGradientOverlay: m_layerStyle->removeGradientOverlay(instance); break;
        case KindStroke: m_layerStyle->removeStroke(instance); break;
        }
        const int next = qMin(instance, instanceCount(kind) - 1);
        loadInstanceToPage(kind, next);
        rebuildEffectList();
        selectEffect(kind, next);
    } else {
        // the last copy of an effect is switched off
        setEffectChecked(kind, instance, false);
        rebuildEffectList();
    }

    notifyGuiConfigChanged();
}

void KisDlgLayerStyle::updateListButtons()
{
    const int kind = currentKind();
    const int instance = currentInstanceOf(kind);
    const int count = instanceCount(kind);
    const bool enabled = wdgLayerStyles.lstStyleSelector->isEnabled();

    wdgLayerStyles.btnMoveUp->setEnabled(enabled && isRepeatable(kind) && instance > 0);
    wdgLayerStyles.btnMoveDown->setEnabled(enabled && isRepeatable(kind) && instance < count - 1);
    wdgLayerStyles.btnDelete->setEnabled(enabled && kind != KindStyles && kind != KindBlending &&
                                         (count > 1 || effectChecked(kind, instance)));
}

void KisDlgLayerStyle::slotShowAllEffects()
{
    m_showUsedEffectsOnly = false;
    rebuildEffectList();
}

void KisDlgLayerStyle::slotShowUsedEffects()
{
    m_showUsedEffectsOnly = true;
    rebuildEffectList();
}

void KisDlgLayerStyle::slotResetEffectList()
{
    // one copy of every effect, the extra copies are removed
    storeCurrentInstances();
    while (m_layerStyle->dropShadowCount() > 1) m_layerStyle->removeDropShadow(m_layerStyle->dropShadowCount() - 1);
    while (m_layerStyle->innerShadowCount() > 1) m_layerStyle->removeInnerShadow(m_layerStyle->innerShadowCount() - 1);
    while (m_layerStyle->colorOverlayCount() > 1) m_layerStyle->removeColorOverlay(m_layerStyle->colorOverlayCount() - 1);
    while (m_layerStyle->gradientOverlayCount() > 1) m_layerStyle->removeGradientOverlay(m_layerStyle->gradientOverlayCount() - 1);
    while (m_layerStyle->strokeCount() > 1) m_layerStyle->removeStroke(m_layerStyle->strokeCount() - 1);

    Q_FOREACH (int kind, QList<int>({KindDropShadow, KindInnerShadow, KindColorOverlay, KindGradientOverlay, KindStroke})) {
        loadInstanceToPage(kind, 0);
    }

    m_showUsedEffectsOnly = false;
    rebuildEffectList();
    notifyGuiConfigChanged();
}

KisPSDLayerStyleSP KisDlgLayerStyle::loadDefaultsStyle() const
{
    KisConfig cfg(true);
    const QByteArray data = QByteArray::fromBase64(cfg.readEntry("LayerStyleDefaults", QString()).toLatin1());

    if (!data.isEmpty()) {
        QBuffer buffer;
        buffer.setData(data);
        buffer.open(QIODevice::ReadOnly);

        KisAslLayerStyleSerializer serializer;
        serializer.readFromDevice(buffer);
        if (serializer.isValid() && !serializer.styles().isEmpty()) {
            return serializer.styles().first();
        }
    }

    return KisPSDLayerStyleSP();
}

void KisDlgLayerStyle::slotMakeDefault()
{
    // the current page becomes the starting point of that effect from now on
    const int kind = currentKind();
    KisPSDLayerStyleSP defaults = loadDefaultsStyle();
    if (!defaults) {
        defaults = toQShared(new KisPSDLayerStyle("", KisGlobalResourcesInterface::instance()));
        defaults->setName("ImageStudio defaults");
    }

    QSharedPointer<KisLocalStrokeResources> resources(new KisLocalStrokeResources());

    switch (kind) {
    case KindDropShadow: m_dropShadow->fetchShadow(defaults->dropShadow()); break;
    case KindInnerShadow: m_innerShadow->fetchShadow(defaults->innerShadow()); break;
    case KindOuterGlow: m_outerGlow->fetchConfig(defaults->outerGlow(), resources); break;
    case KindInnerGlow: m_innerGlow->fetchConfig(defaults->innerGlow(), resources); break;
    case KindBevelEmboss:
    case KindContour:
    case KindTexture: m_bevelAndEmboss->fetchBevelAndEmboss(defaults->bevelAndEmboss(), resources); break;
    case KindSatin: m_satin->fetchSatin(defaults->satin()); break;
    case KindColorOverlay: m_colorOverlay->fetchColorOverlay(defaults->colorOverlay()); break;
    case KindGradientOverlay: m_gradientOverlay->fetchGradientOverlay(defaults->gradientOverlay(), resources); break;
    case KindPatternOverlay: m_patternOverlay->fetchPatternOverlay(defaults->patternOverlay(), resources); break;
    case KindStroke: m_stroke->fetchStroke(defaults->stroke(), resources); break;
    default: return;
    }

    // the serializer saves present effects only
    Q_FOREACH (psd_layer_effects_shadow_base *effect,
               QList<psd_layer_effects_shadow_base*>({defaults->dropShadow(), defaults->innerShadow(),
                                                      defaults->outerGlow(), defaults->innerGlow(),
                                                      defaults->bevelAndEmboss(), defaults->satin(),
                                                      defaults->colorOverlay(), defaults->gradientOverlay(),
                                                      defaults->patternOverlay(), defaults->stroke()})) {
        effect->setEffectEnabled(false);
    }
    switch (kind) {
    case KindDropShadow: defaults->dropShadow()->setEffectPresent(true); break;
    case KindInnerShadow: defaults->innerShadow()->setEffectPresent(true); break;
    case KindOuterGlow: defaults->outerGlow()->setEffectPresent(true); break;
    case KindInnerGlow: defaults->innerGlow()->setEffectPresent(true); break;
    case KindBevelEmboss:
    case KindContour:
    case KindTexture: defaults->bevelAndEmboss()->setEffectPresent(true); break;
    case KindSatin: defaults->satin()->setEffectPresent(true); break;
    case KindColorOverlay: defaults->colorOverlay()->setEffectPresent(true); break;
    case KindGradientOverlay: defaults->gradientOverlay()->setEffectPresent(true); break;
    case KindPatternOverlay: defaults->patternOverlay()->setEffectPresent(true); break;
    case KindStroke: defaults->stroke()->setEffectPresent(true); break;
    }

    // keep the effects saved as default before, and add the resources of
    // the new one
    QSharedPointer<KisLocalStrokeResources> oldResources = defaults->resourcesInterface().dynamicCast<KisLocalStrokeResources>();
    if (oldResources) {
        Q_FOREACH (KoResourceSP resource, oldResources->resources()) {
            resources->addResource(resource);
        }
    }
    defaults->setResourcesInterface(resources);

    KisAslLayerStyleSerializer serializer;
    serializer.setStyles(QVector<KisPSDLayerStyleSP>() << defaults);
    QBuffer buffer;
    buffer.open(QIODevice::WriteOnly);
    serializer.saveToDevice(buffer);
    buffer.close();

    KisConfig(false).writeEntry("LayerStyleDefaults", QString::fromLatin1(buffer.data().toBase64()));
}

void KisDlgLayerStyle::slotResetToDefault()
{
    const int kind = currentKind();
    KisPSDLayerStyleSP defaults = loadDefaultsStyle();
    if (!defaults) {
        // nothing saved yet: the built-in values
        defaults = toQShared(new KisPSDLayerStyle("", KisGlobalResourcesInterface::instance()));
        KisRequiredResourcesOperators::createLocalResourcesSnapshot(defaults.data(), KisGlobalResourcesInterface::instance());
    }

    const KisResourcesInterfaceSP resources = defaults->resourcesInterface();

    switch (kind) {
    case KindDropShadow: m_dropShadow->setShadow(defaults->dropShadow()); break;
    case KindInnerShadow: m_innerShadow->setShadow(defaults->innerShadow()); break;
    case KindOuterGlow: m_outerGlow->setConfig(defaults->outerGlow(), resources); break;
    case KindInnerGlow: m_innerGlow->setConfig(defaults->innerGlow(), resources); break;
    case KindBevelEmboss:
    case KindContour:
    case KindTexture: m_bevelAndEmboss->setBevelAndEmboss(defaults->bevelAndEmboss(), resources); break;
    case KindSatin: m_satin->setSatin(defaults->satin()); break;
    case KindColorOverlay: m_colorOverlay->setColorOverlay(defaults->colorOverlay()); break;
    case KindGradientOverlay: m_gradientOverlay->setGradientOverlay(defaults->gradientOverlay(), resources); break;
    case KindPatternOverlay: m_patternOverlay->setPatternOverlay(defaults->patternOverlay(), resources); break;
    case KindStroke: m_stroke->setStroke(defaults->stroke(), resources); break;
    default: return;
    }

    notifyGuiConfigChanged();
}

void KisDlgLayerStyle::decoratePages()
{
    QList<QWidget*> pages = {m_dropShadow, m_innerShadow, m_outerGlow, m_innerGlow, m_bevelAndEmboss,
                             m_contour, m_texture, m_satin, m_colorOverlay, m_gradientOverlay,
                             m_patternOverlay, m_stroke};

    Q_FOREACH (QWidget *page, pages) {
        // slider + value box + unit rows
        Q_FOREACH (KisSliderSpinBox *box, page->findChildren<KisSliderSpinBox*>()) {
            makeClassicSliderRow(box);
        }

        // a round dial with the value box next to it, flip options in its
        // context menu
        Q_FOREACH (KisLayerStyleAngleSelector *angle, page->findChildren<KisLayerStyleAngleSelector*>()) {
            angle->angleSelector()->setFlipOptionsMode(KisAngleSelector::FlipOptionsMode_ContextMenu);
            angle->angleSelector()->setWidgetsHeight(38);
        }

        // ImageStudio: color chips sit right after the blend mode list, a
        // flat swatch as in the classic editor, instead of a wide button
        // pushed to the far edge of the page
        Q_FOREACH (KisColorButton *color, page->findChildren<KisColorButton*>()) {
            color->setProperty("imagestudioSwatch", true);
            color->setAttribute(Qt::WA_Hover, true);
            color->setFixedSize(40, 24);
            color->setToolTip(i18n("Set the color"));

            QList<QHBoxLayout*> rows = page->findChildren<QHBoxLayout*>();
            Q_FOREACH (QHBoxLayout *rowLayout, rows) {
                if (rowLayout->indexOf(color) < 0) continue;
                for (int i = 0; i < rowLayout->count(); i++) {
                    QComboBox *combo = qobject_cast<QComboBox*>(rowLayout->itemAt(i)->widget());
                    if (combo) {
                        combo->setSizePolicy(QSizePolicy::Fixed, combo->sizePolicy().verticalPolicy());
                        combo->setFixedWidth(170);
                    }
                }
                if (!rowLayout->itemAt(rowLayout->count() - 1)->spacerItem()) {
                    rowLayout->addStretch(1);
                }
                break;
            }
        }

        // Make Default / Reset to Default under the page
        QVBoxLayout *layout = qobject_cast<QVBoxLayout*>(page->layout());
        if (layout) {
            QHBoxLayout *buttons = new QHBoxLayout();
            buttons->addStretch(1);
            QPushButton *makeDefault = new QPushButton(i18n("Make Default"), page);
            QPushButton *resetToDefault = new QPushButton(i18n("Reset to Default"), page);
            buttons->addWidget(makeDefault);
            buttons->addSpacing(12);
            buttons->addWidget(resetToDefault);
            buttons->addStretch(1);

            // above the trailing spacer, if the page has one
            int index = layout->count();
            if (index > 0 && layout->itemAt(index - 1)->spacerItem()) index--;
            layout->insertLayout(index, buttons);

            connect(makeDefault, SIGNAL(clicked()), SLOT(slotMakeDefault()));
            connect(resetToDefault, SIGNAL(clicked()), SLOT(slotResetToDefault()));
        }

        applyClassicSpacing(page);
    }

    arrangeBevelShading(m_bevelAndEmboss);
}

void KisDlgLayerStyle::setLayerName(const QString &name)
{
    wdgLayerStyles.txtName->setText(name);
    wdgLayerStyles.lblName->setVisible(true);
    wdgLayerStyles.txtName->setVisible(true);
}

QString KisDlgLayerStyle::layerName() const
{
    return wdgLayerStyles.txtName->text();
}

bool KisDlgLayerStyle::changedOnOpen() const
{
    return m_changedOnOpen;
}

bool KisDlgLayerStyle::isPreviewEnabled() const
{
    return wdgLayerStyles.chkPreview->isChecked();
}

KisPSDLayerStyleSP KisDlgLayerStyle::previewStyle() const
{
    return isPreviewEnabled() ? style() : m_initialLayerStyle;
}

void KisDlgLayerStyle::slotPreviewToggled(bool value)
{
    Q_UNUSED(value);
    // show or take back the edits on the canvas at once
    m_configChangedCompressor->stop();
    Q_EMIT configChanged();
}

void KisDlgLayerStyle::slotUpdatePreviewSwatch()
{
    // a gray square with the effects, drawn at the swatch's size
    const QSize swatchSize = wdgLayerStyles.lblPreview->size() - QSize(4, 4);
    if (swatchSize.isEmpty()) return;

    const qreal dpr = wdgLayerStyles.lblPreview->devicePixelRatioF();
    const QSize pixelSize = swatchSize * dpr;

    const KoColorSpace *cs = KoColorSpaceRegistry::instance()->rgb8();
    KisImageSP image = new KisImage(new KisSurrogateUndoStore(), pixelSize.width(), pixelSize.height(), cs, "layer style swatch");

    KisPaintLayerSP background = new KisPaintLayer(image, "background", OPACITY_OPAQUE_U8);
    background->paintDevice()->fill(image->bounds(), KoColor(palette().color(QPalette::Base), cs));
    image->addNode(background);

    KisPaintLayerSP layer = new KisPaintLayer(image, "swatch", OPACITY_OPAQUE_U8);
    const int side = qRound(qMin(pixelSize.width(), pixelSize.height()) * 0.5);
    const QRect square(QPoint((pixelSize.width() - side) / 2, (pixelSize.height() - side) / 2), QSize(side, side));
    layer->paintDevice()->fill(square, KoColor(QColor(136, 136, 136), cs));
    image->addNode(layer);

    if (wdgLayerStyles.chkMasterFxSwitch->isChecked()) {
        KisPSDLayerStyleSP swatchStyle =
            style()->cloneWithResourcesSnapshot(KisGlobalResourcesInterface::instance(), nullptr);
        layer->setLayerStyle(swatchStyle);
    }

    image->initialRefreshGraph();
    image->waitForDone();

    QImage swatch = image->projection()->convertToQImage(nullptr, 0, 0, pixelSize.width(), pixelSize.height());
    swatch.setDevicePixelRatio(dpr);
    wdgLayerStyles.lblPreview->setPixmap(QPixmap::fromImage(swatch));
}

/********************************************************************/
/***** Styles Selector **********************************************/
/********************************************************************/

StylesSelector::LocationProxyModel::LocationProxyModel(QObject *parent)
    : QSortFilterProxyModel(parent)
{

}

void StylesSelector::LocationProxyModel::setEnableFiltering(bool enableFiltering)
{
    m_enableFiltering = enableFiltering;
    invalidateFilter();
}

void StylesSelector::LocationProxyModel::setLocationToFilterBy(QString location)
{
    m_locationToFilter = location;
    invalidateFilter();
}

bool StylesSelector::LocationProxyModel::filterAcceptsRow(int source_row, const QModelIndex &source_parent) const
{
    Q_UNUSED(source_parent);
    if (!m_enableFiltering) {
        return true;
    }

    QModelIndex idx = sourceModel()->index(source_row, 0);
    QString location = sourceModel()->data(idx, Qt::UserRole + KisAbstractResourceModel::Location).toString();
    qDebug() << sourceModel()->data(idx, Qt::UserRole + KisAbstractResourceModel::Location).toString()
             << sourceModel()->data(idx, Qt::UserRole + KisAbstractResourceModel::Name).toString();
    return location == m_locationToFilter;
}




class StyleItem : public QListWidgetItem {
public:
    StyleItem(KisPSDLayerStyleSP style)
        : QListWidgetItem(style->name())
        , m_style(style)
    {
    }

public:
    KisPSDLayerStyleSP m_style;
};


StylesSelector::StylesSelector(QWidget *parent)
    : QWidget(parent)
{
    ui.setupUi(this);

    m_resourceModel = new KisResourceModel(ResourceType::LayerStyles, this);
    m_locationsProxyModel = new LocationProxyModel(this);
    m_locationsProxyModel->setSourceModel(m_resourceModel);
    m_locationsProxyModel->setEnableFiltering(false);

    ui.listStyles->setModel(m_locationsProxyModel);
    ui.listStyles->setModelColumn(KisAbstractResourceModel::Name);
    // XXX: support editing
    // KisResourceModel doesn't support data with the EditRole
    ui.listStyles->setEditTriggers(QAbstractItemView::EditTrigger::NoEditTriggers);

    connect(ui.cmbStyleCollections, SIGNAL(textActivated(QString)), this, SLOT(loadStyles(QString)));
    connect(ui.listStyles, SIGNAL(clicked(QModelIndex)), this, SLOT(selectStyle(QModelIndex)));

    refillCollections();

    if (ui.cmbStyleCollections->count()) {
        ui.cmbStyleCollections->setCurrentIndex(0);
        m_locationsProxyModel->setEnableFiltering(true);
        loadStyles(ui.cmbStyleCollections->currentText());
    }
}

void StylesSelector::refillCollections()
{
    QStringList locationsList;
    for (int i = 0; i < m_resourceModel->rowCount(); i++) {
        QModelIndex idx = m_resourceModel->index(i, 0);
        QString location = m_resourceModel->data(idx, Qt::UserRole + KisAbstractResourceModel::Location).toString();
        if (!locationsList.contains(location)) {
            locationsList << location;
        }
    }
    ui.cmbStyleCollections->clear();
    ui.cmbStyleCollections->addItems(locationsList);
}

void StylesSelector::notifyExternalStyleChanged(const QString &name, const QUuid &uuid)
{
    Q_UNUSED(name);
    Q_UNUSED(uuid);
    /*
    int currentIndex = -1;

    for (int i = 0; i < ui.listStyles->count(); i++ ) {
        StyleItem *item = dynamic_cast<StyleItem*>(ui.listStyles->item(i));

        QString itemName = item->m_style->name();

        if (itemName == name) {
            bool isDirty = item->m_style->uuid() != uuid;

            if (isDirty) {
                itemName += "*";
            }

            currentIndex = i;
        }

        item->setText(itemName);
    }

    ui.listStyles->setCurrentRow(currentIndex);
    */
}

void StylesSelector::loadStyles(const QString &name)
{
    m_locationsProxyModel->setLocationToFilterBy(name);
}

void StylesSelector::selectStyle(QModelIndex current)
{

    // the index is from the proxy model
    QModelIndex sourceModelIndex = m_locationsProxyModel->mapToSource(current);
    KoResourceSP resource = m_resourceModel->resourceForIndex(sourceModelIndex);
    KisPSDLayerStyleSP layerStyle = resource.dynamicCast<KisPSDLayerStyle>();
    qDebug() << "StylesSelector::selectStyle" << (resource.isNull() ? "(null)" : resource->name()) << (layerStyle.isNull() ? "(null)" : layerStyle->name());
    if (layerStyle) {
        Q_EMIT styleSelected(layerStyle);
    }

    /*
    StyleItem *item = dynamic_cast<StyleItem*>(current);
    if (item) {
        Q_EMIT styleSelected(item->m_style);
    }
    */
}

void StylesSelector::loadCollection(const QString &fileName)
{
    Q_UNUSED(fileName);
    // TODO: RESOURCES: implement or remove
    warnKrita << "Collection cannot be loaded, because we do not use collections now; please use KisAslStorage instead.";

    /*
    if (!QFileInfo(fileName).exists()) {
        warnKrita << "Loaded style collection doesn't exist!";
        return;
    }

    KisPSDLayerStyleCollectionResourceSP collection = KisPSDLayerStyleCollectionResourceSP(new KisPSDLayerStyleCollectionResource(fileName));

    collection->load();

    KoResourceServer<KisPSDLayerStyleCollectionResource> *server = KisResourceServerProvider::instance()->layerStyleCollectionServer();
    collection->setFilename(server->saveLocation() + '/' + collection->name());
    server->addResource(collection);

    refillCollections();

    int index = ui.cmbStyleCollections->findText(collection->name());
    ui.cmbStyleCollections->setCurrentIndex(index);
    loadStyles(collection->name());
    */
}

void StylesSelector::slotResourceModelReset()
{
    ENTER_FUNCTION() << "MODEL RESET!!!";
    refillCollections();
}

void StylesSelector::addNewStyle(const QString &location, KisPSDLayerStyleSP style)
{
    // m_resourceModel = new KisResourceModel(ResourceType::LayerStyles, this);
    // m_locationsProxyModel->setSourceModel(m_resourceModel);
    // ui.listStyles->setModel(m_locationsProxyModel);

    refillCollections();
    ui.listStyles->reset();
    ui.cmbStyleCollections->setCurrentText(location);
    loadStyles(ui.cmbStyleCollections->currentText());
    KIS_ASSERT(m_resourceModel->resourceForId(style->resourceId()));
    ui.listStyles->setCurrentIndex(m_locationsProxyModel->mapFromSource(
        m_resourceModel->indexForResource(style).siblingAtColumn(ui.listStyles->modelColumn())));

    notifyExternalStyleChanged(style->name(), style->uuid());
}

/********************************************************************/
/***** Bevel and Emboss *********************************************/
/********************************************************************/

BevelAndEmboss::BevelAndEmboss(Contour *contour, Texture *texture, QWidget *parent)
    : QWidget(parent)
    , m_contour(contour)
    , m_texture(texture)
{
    ui.setupUi(this);

    // Structure
    ui.intDepth->setRange(0, 100);
    KisSpinBoxI18nHelper::setText(ui.intDepth, i18nc("{n} is the number value, % is the percent sign", "{n}%"));

    ui.intSize->setRange(0, 250);
    ui.intSize->setSuffix(i18n(" px"));
    ui.intSize->setExponentRatio(2.0);

    ui.intSoften->setRange(0, 18);
    ui.intSoften->setSuffix(i18n(" px"));

    connect(ui.cmbStyle, SIGNAL(currentIndexChanged(int)), SIGNAL(configChanged()));
    connect(ui.cmbTechnique, SIGNAL(currentIndexChanged(int)), SIGNAL(configChanged()));
    connect(ui.intDepth, SIGNAL(valueChanged(int)), SIGNAL(configChanged()));
    connect(ui.cmbDirection, SIGNAL(currentIndexChanged(int)), SIGNAL(configChanged()));
    connect(ui.intSize, SIGNAL(valueChanged(int)), SIGNAL(configChanged()));
    connect(ui.intSoften, SIGNAL(valueChanged(int)), SIGNAL(configChanged()));

    // ImageStudio: Direction is a pair of Up / Down buttons, as in the
    // classic editor
    comboToRadios(ui.cmbDirection);

    // Shading
    ui.intOpacity->setRange(0, 100);
    KisSpinBoxI18nHelper::setText(ui.intOpacity, i18nc("{n} is the number value, % is the percent sign", "{n}%"));

    ui.intOpacity2->setRange(0, 100);
    KisSpinBoxI18nHelper::setText(ui.intOpacity2, i18nc("{n} is the number value, % is the percent sign", "{n}%"));

    ui.angleSelector->enableGlobalLight(true);
    connect(ui.angleSelector, SIGNAL(globalAngleChanged(int)), SIGNAL(globalAngleChanged(int)));
    connect(ui.angleSelector, SIGNAL(configChanged()), SIGNAL(configChanged()));

    connect(ui.intAltitude, SIGNAL(valueChanged(int)), SIGNAL(configChanged()));
    connect(ui.cmbContour, SIGNAL(contourChanged()), SIGNAL(configChanged()));
    connect(ui.chkAntiAliased, SIGNAL(toggled(bool)), SIGNAL(configChanged()));
    connect(ui.cmbHighlightMode, SIGNAL(currentIndexChanged(int)), SIGNAL(configChanged()));
    connect(ui.bnHighlightColor, SIGNAL(changed(KoColor)), SIGNAL(configChanged()));
    connect(ui.intOpacity, SIGNAL(valueChanged(int)), SIGNAL(configChanged()));
    connect(ui.cmbShadowMode, SIGNAL(currentIndexChanged(int)), SIGNAL(configChanged()));
    connect(ui.bnShadowColor, SIGNAL(changed(KoColor)), SIGNAL(configChanged()));
    connect(ui.intOpacity2, SIGNAL(valueChanged(int)), SIGNAL(configChanged()));

    // Contour
    m_contour->ui.intRange->setRange(1, 100);
    KisSpinBoxI18nHelper::setText(m_contour->ui.intRange,
                                  i18nc("{n} is the number value, % is the percent sign", "{n}%"));

    connect(m_contour->ui.cmbContour, SIGNAL(contourChanged()), SIGNAL(configChanged()));
    connect(m_contour->ui.chkAntiAliased, SIGNAL(toggled(bool)), SIGNAL(configChanged()));
    connect(m_contour->ui.intRange, SIGNAL(valueChanged(int)), SIGNAL(configChanged()));

    // Texture
    m_texture->ui.intScale->setRange(0, 100);
    KisSpinBoxI18nHelper::setText(m_texture->ui.intScale,
                                  i18nc("{n} is the number value, % is the percent sign", "{n}%"));

    m_texture->ui.intDepth->setRange(-1000, 1000);
    KisSpinBoxI18nHelper::setText(m_texture->ui.intDepth,
                                  i18nc("{n} is the number value, % is the percent sign", "{n}%"));

    connect(m_texture->ui.patternChooser, SIGNAL(resourceSelected(KoResourceSP )), SIGNAL(configChanged()));
    connect(m_texture->ui.intScale, SIGNAL(valueChanged(int)), SIGNAL(configChanged()));
    connect(m_texture->ui.intDepth, SIGNAL(valueChanged(int)), SIGNAL(configChanged()));
    connect(m_texture->ui.chkInvert, SIGNAL(toggled(bool)), SIGNAL(configChanged()));
    connect(m_texture->ui.chkLinkWithLayer, SIGNAL(toggled(bool)), SIGNAL(configChanged()));
}

void BevelAndEmboss::setBevelAndEmboss(const psd_layer_effects_bevel_emboss *bevelAndEmboss, KisResourcesInterfaceSP resourcesInterface)
{
    ui.cmbStyle->setCurrentIndex((int)bevelAndEmboss->style());
    ui.cmbTechnique->setCurrentIndex((int)bevelAndEmboss->technique());
    ui.intDepth->setValue(bevelAndEmboss->depth());
    ui.cmbDirection->setCurrentIndex((int)bevelAndEmboss->direction());
    ui.intSize->setValue(bevelAndEmboss->size());
    ui.intSoften->setValue(bevelAndEmboss->soften());

    ui.angleSelector->setValue(bevelAndEmboss->angle());
    ui.angleSelector->setUseGlobalLight(bevelAndEmboss->useGlobalLight());

    ui.intAltitude->setValue(bevelAndEmboss->altitude());
    ui.cmbContour->setLookupTable(bevelAndEmboss->glossContourLookupTable());
    ui.chkAntiAliased->setChecked(bevelAndEmboss->glossAntiAliased());
    ui.cmbHighlightMode->selectCompositeOp(KoID(bevelAndEmboss->highlightBlendMode()));
    ui.bnHighlightColor->setColor(bevelAndEmboss->highlightColor());
    ui.intOpacity->setValue(bevelAndEmboss->highlightOpacity());
    ui.cmbShadowMode->selectCompositeOp(KoID(bevelAndEmboss->shadowBlendMode()));
    ui.bnShadowColor->setColor(bevelAndEmboss->shadowColor());
    ui.intOpacity2->setValue(bevelAndEmboss->shadowOpacity());

    m_contour->ui.cmbContour->setLookupTable(bevelAndEmboss->contourLookupTable());
    m_contour->ui.chkAntiAliased->setChecked(bevelAndEmboss->antiAliased());
    m_contour->ui.intRange->setValue(bevelAndEmboss->contourRange());

    KoPatternSP patternResource = fetchPatternLazy(bevelAndEmboss->texturePatternLink(), resourcesInterface);
    if (patternResource) {
        m_texture->ui.patternChooser->setCurrentPattern(patternResource);
    }
    m_texture->ui.intScale->setValue(bevelAndEmboss->textureScale());
    m_texture->ui.intDepth->setValue(bevelAndEmboss->textureDepth());
    m_texture->ui.chkInvert->setChecked(bevelAndEmboss->textureInvert());
    m_texture->ui.chkLinkWithLayer->setChecked(bevelAndEmboss->textureAlignWithLayer());
}

void BevelAndEmboss::fetchBevelAndEmboss(psd_layer_effects_bevel_emboss *bevelAndEmboss, QSharedPointer<KisLocalStrokeResources> uploadResourcesInterface) const
{
    bevelAndEmboss->setStyle((psd_bevel_style)ui.cmbStyle->currentIndex());
    bevelAndEmboss->setTechnique((psd_technique_type)ui.cmbTechnique->currentIndex());
    bevelAndEmboss->setDepth(ui.intDepth->value());
    bevelAndEmboss->setDirection((psd_direction)ui.cmbDirection->currentIndex());
    bevelAndEmboss->setSize(ui.intSize->value());
    bevelAndEmboss->setSoften(ui.intSoften->value());

    bevelAndEmboss->setAngle(ui.angleSelector->value());
    bevelAndEmboss->setUseGlobalLight(ui.angleSelector->useGlobalLight());
    bevelAndEmboss->setAltitude(ui.intAltitude->value());
    {
        quint8 table[PSD_LOOKUP_TABLE_SIZE];
        ui.cmbContour->lookupTable(table);
        bevelAndEmboss->setGlossContourLookupTable(table);
    }
    bevelAndEmboss->setGlossAntiAliased(ui.chkAntiAliased->isChecked());
    bevelAndEmboss->setHighlightBlendMode(ui.cmbHighlightMode->selectedCompositeOp().id());
    bevelAndEmboss->setHighlightColor(ui.bnHighlightColor->color());
    bevelAndEmboss->setHighlightOpacity(ui.intOpacity->value());
    bevelAndEmboss->setShadowBlendMode(ui.cmbShadowMode->selectedCompositeOp().id());
    bevelAndEmboss->setShadowColor(ui.bnShadowColor->color());
    bevelAndEmboss->setShadowOpacity(ui.intOpacity2->value());

    {
        quint8 table[PSD_LOOKUP_TABLE_SIZE];
        m_contour->ui.cmbContour->lookupTable(table);
        bevelAndEmboss->setContourLookupTable(table);
    }
    bevelAndEmboss->setAntiAliased(m_contour->ui.chkAntiAliased->isChecked());
    bevelAndEmboss->setContourRange(m_contour->ui.intRange->value());

    auto patternResource = m_texture->ui.patternChooser->currentResource(true).staticCast<KoPattern>();
    if (patternResource) {
        auto clonedPatternResource = patternResource->clone().dynamicCast<KoPattern>();
        bevelAndEmboss->setTexturePattern(clonedPatternResource);
        uploadResourcesInterface->addResource(clonedPatternResource);
    }

    bevelAndEmboss->setTextureScale(m_texture->ui.intScale->value());
    bevelAndEmboss->setTextureDepth(m_texture->ui.intDepth->value());
    bevelAndEmboss->setTextureInvert(m_texture->ui.chkInvert->isChecked());
    bevelAndEmboss->setTextureAlignWithLayer(m_texture->ui.chkLinkWithLayer->isChecked());
}


/********************************************************************/
/***** Texture          *********************************************/
/********************************************************************/

Texture::Texture(QWidget *parent)
    : QWidget(parent)
{
    ui.setupUi(this);
}

/********************************************************************/
/***** Contour          *********************************************/
/********************************************************************/

Contour::Contour(QWidget *parent)
    : QWidget(parent)
{
    ui.setupUi(this);
}


/********************************************************************/
/***** Blending Options *********************************************/
/********************************************************************/

BlendingOptions::BlendingOptions(QWidget *parent)
    : QWidget(parent)
{
    ui.setupUi(this);

    // FIXME: Blend options are not implemented yet
    // ImageStudio: the engine has no advanced blending yet; the page stays
    // greyed out, with the reason in its tooltip instead of its title
    ui.grpBlendingOptions->setToolTip(i18n("Blending options are not available yet."));
    ui.grpBlendingOptions->setEnabled(false);

}


/********************************************************************/
/***** Color Overlay    *********************************************/
/********************************************************************/


ColorOverlay::ColorOverlay(QWidget *parent)
    : QWidget(parent)
{
    ui.setupUi(this);

    ui.intOpacity->setRange(0, 100);
    KisSpinBoxI18nHelper::setText(ui.intOpacity, i18nc("{n} is the number value, % is the percent sign", "{n}%"));

    connect(ui.cmbCompositeOp, SIGNAL(currentIndexChanged(int)), SIGNAL(configChanged()));
    connect(ui.intOpacity, SIGNAL(valueChanged(int)), SIGNAL(configChanged()));
    connect(ui.bnColor, SIGNAL(changed(KoColor)), SIGNAL(configChanged()));
}

void ColorOverlay::setColorOverlay(const psd_layer_effects_color_overlay *colorOverlay)
{
    ui.cmbCompositeOp->selectCompositeOp(KoID(colorOverlay->blendMode()));
    ui.intOpacity->setValue(colorOverlay->opacity());
    ui.bnColor->setColor(colorOverlay->color());
}

void ColorOverlay::fetchColorOverlay(psd_layer_effects_color_overlay *colorOverlay) const
{
    colorOverlay->setBlendMode(ui.cmbCompositeOp->selectedCompositeOp().id());
    colorOverlay->setOpacity(ui.intOpacity->value());
    colorOverlay->setColor(ui.bnColor->color());
}


/********************************************************************/
/***** Drop Shadow **************************************************/
/********************************************************************/

DropShadow::DropShadow(Mode mode, QWidget *parent)
    : QWidget(parent),
      m_mode(mode)
{
    ui.setupUi(this);

    ui.intOpacity->setRange(0, 100);
    KisSpinBoxI18nHelper::setText(ui.intOpacity, i18nc("{n} is the number value, % is the percent sign", "{n}%"));

    ui.intDistance->setRange(0, 500);
    ui.intDistance->setSuffix(i18n(" px"));
    ui.intDistance->setExponentRatio(3.0);

    ui.intSpread->setRange(0, 100);
    KisSpinBoxI18nHelper::setText(ui.intSpread, i18nc("{n} is the number value, % is the percent sign", "{n}%"));

    ui.intSize->setRange(0, 250);
    ui.intSize->setSuffix(i18n(" px"));
    ui.intSize->setExponentRatio(2.0);

    ui.intNoise->setRange(0, 100);
    KisSpinBoxI18nHelper::setText(ui.intNoise, i18nc("{n} is the number value, % is the percent sign", "{n}%"));

    ui.angleSelector->enableGlobalLight(true);
    connect(ui.angleSelector, SIGNAL(globalAngleChanged(int)), SIGNAL(globalAngleChanged(int)));
    connect(ui.angleSelector, SIGNAL(configChanged()), SIGNAL(configChanged()));

    // connect everything to configChanged() signal
    connect(ui.cmbCompositeOp, SIGNAL(currentIndexChanged(int)), SIGNAL(configChanged()));
    connect(ui.intOpacity, SIGNAL(valueChanged(int)), SIGNAL(configChanged()));
    connect(ui.bnColor, SIGNAL(changed(KoColor)), SIGNAL(configChanged()));

    connect(ui.intDistance, SIGNAL(valueChanged(int)), SIGNAL(configChanged()));
    connect(ui.intSpread, SIGNAL(valueChanged(int)), SIGNAL(configChanged()));
    connect(ui.intSize, SIGNAL(valueChanged(int)), SIGNAL(configChanged()));

    connect(ui.cmbContour, SIGNAL(contourChanged()), SIGNAL(configChanged()));
    connect(ui.chkAntiAliased, SIGNAL(toggled(bool)), SIGNAL(configChanged()));
    connect(ui.intNoise, SIGNAL(valueChanged(int)), SIGNAL(configChanged()));

    connect(ui.chkLayerKnocksOutDropShadow, SIGNAL(toggled(bool)), SIGNAL(configChanged()));

    if (m_mode == InnerShadowMode) {
        ui.chkLayerKnocksOutDropShadow->setVisible(false);
        ui.grpMain->setTitle(i18n("Inner Shadow"));
        ui.lblSpread->setText(i18n("Choke:"));
    }
}

void DropShadow::setShadow(const psd_layer_effects_shadow_common *shadow)
{
    ui.cmbCompositeOp->selectCompositeOp(KoID(shadow->blendMode()));
    ui.intOpacity->setValue(shadow->opacity());
    ui.bnColor->setColor(shadow->color());

    ui.angleSelector->setValue(shadow->angle());
    ui.angleSelector->setUseGlobalLight(shadow->useGlobalLight());

    ui.intDistance->setValue(shadow->distance());
    ui.intSpread->setValue(shadow->spread());
    ui.intSize->setValue(shadow->size());

    ui.cmbContour->setLookupTable(shadow->contourLookupTable());
    ui.chkAntiAliased->setChecked(shadow->antiAliased());

    ui.intNoise->setValue(shadow->noise());

    if (m_mode == DropShadowMode) {
        const psd_layer_effects_drop_shadow *realDropShadow = dynamic_cast<const psd_layer_effects_drop_shadow*>(shadow);
        KIS_ASSERT_RECOVER_NOOP(realDropShadow);

        ui.chkLayerKnocksOutDropShadow->setChecked(shadow->knocksOut());
    }
}

void DropShadow::fetchShadow(psd_layer_effects_shadow_common *shadow) const
{
    shadow->setBlendMode(ui.cmbCompositeOp->selectedCompositeOp().id());
    shadow->setOpacity(ui.intOpacity->value());
    shadow->setColor(ui.bnColor->color());

    shadow->setAngle(ui.angleSelector->value());
    shadow->setUseGlobalLight(ui.angleSelector->useGlobalLight());

    shadow->setDistance(ui.intDistance->value());
    shadow->setSpread(ui.intSpread->value());
    shadow->setSize(ui.intSize->value());

    {
        quint8 table[PSD_LOOKUP_TABLE_SIZE];
        ui.cmbContour->lookupTable(table);
        shadow->setContourLookupTable(table);
    }
    shadow->setAntiAliased(ui.chkAntiAliased->isChecked());
    shadow->setNoise(ui.intNoise->value());

    if (m_mode == DropShadowMode) {
        psd_layer_effects_drop_shadow *realDropShadow = dynamic_cast<psd_layer_effects_drop_shadow*>(shadow);
        KIS_ASSERT_RECOVER_NOOP(realDropShadow);

        realDropShadow->setKnocksOut(ui.chkLayerKnocksOutDropShadow->isChecked());
    }
}

/********************************************************************/
/***** Gradient Overlay *********************************************/
/********************************************************************/

GradientOverlay::GradientOverlay(KisCanvasResourceProvider *resourceProvider, QWidget *parent)
    : QWidget(parent)
{
    ui.setupUi(this);

    ui.intOpacity->setRange(0, 100);
    KisSpinBoxI18nHelper::setText(ui.intOpacity, i18nc("{n} is the number value, % is the percent sign", "{n}%"));

    ui.intScale->setRange(0, 100);
    KisSpinBoxI18nHelper::setText(ui.intScale, i18nc("{n} is the number value, % is the percent sign", "{n}%"));

    ui.angleSelector->angleSelector()->setResetAngle(90.0);

    ui.cmbGradient->setCanvasResourcesInterface(resourceProvider->resourceManager()->canvasResourcesInterface());

    connect(ui.angleSelector, SIGNAL(configChanged()), SIGNAL(configChanged()));
    connect(ui.cmbCompositeOp, SIGNAL(currentIndexChanged(int)), SIGNAL(configChanged()));
    connect(ui.intOpacity, SIGNAL(valueChanged(int)), SIGNAL(configChanged()));
    connect(ui.cmbGradient, SIGNAL(gradientChanged(KoAbstractGradientSP)), SIGNAL(configChanged()));
    connect(ui.chkReverse, SIGNAL(toggled(bool)), SIGNAL(configChanged()));
    connect(ui.cmbStyle, SIGNAL(currentIndexChanged(int)), SIGNAL(configChanged()));
    connect(ui.chkAlignWithLayer, SIGNAL(toggled(bool)), SIGNAL(configChanged()));
    connect(ui.intScale, SIGNAL(valueChanged(int)), SIGNAL(configChanged()));
    connect(ui.chkDither, SIGNAL(toggled(bool)), SIGNAL(configChanged()));

    // ImageStudio: Reset Alignment after the angle, the gradient Method last
    QPushButton *resetAlignment = addResetAlignmentButton(ui.angleSelector);
    connect(resetAlignment, &QPushButton::clicked, this, [this]() {
        m_resetAlignment = true;
        Q_EMIT configChanged();
    });
    m_cmbMethod = createMethodCombo(ui.groupBox_2);
    if (QFormLayout *form = formOf(ui.intScale)) {
        form->addRow(new QLabel(i18n("Method:"), ui.groupBox_2), m_cmbMethod);
    }
    connect(m_cmbMethod, SIGNAL(currentIndexChanged(int)), SIGNAL(configChanged()));
}

void GradientOverlay::setGradientOverlay(const psd_layer_effects_gradient_overlay *config, KisResourcesInterfaceSP resourcesInterface)
{
    ui.cmbCompositeOp->selectCompositeOp(KoID(config->blendMode()));
    ui.intOpacity->setValue(config->opacity());

    KoAbstractGradientSP gradient = fetchGradientLazy(config->gradientLink(), resourcesInterface);
    if (gradient) {
        ui.cmbGradient->setGradient(gradient);
    }

    ui.chkReverse->setChecked(config->reverse());
    ui.cmbStyle->setCurrentIndex((int)config->style());
    ui.chkAlignWithLayer->setChecked(config->alignWithLayer());
    ui.chkAlignWithLayer->setCheckable(true);
    ui.angleSelector->setValue(config->angle());
    ui.intScale->setValue(config->scale());
    ui.chkDither->setChecked(config->dither());
    m_cmbMethod->setCurrentIndex((int)config->gradientMethod());
    m_resetAlignment = false;
}

void GradientOverlay::fetchGradientOverlay(psd_layer_effects_gradient_overlay *config, QSharedPointer<KisLocalStrokeResources> uploadResourcesInterface) const
{
    config->setBlendMode(ui.cmbCompositeOp->selectedCompositeOp().id());
    config->setOpacity(ui.intOpacity->value());

    auto gradient = ui.cmbGradient->gradient();
    if (gradient) {
        auto clonedGradient = cloneAndPrepareGradientFromGUI(gradient);
        uploadResourcesInterface->addResource(clonedGradient);
        config->setGradient(clonedGradient);
    }

    config->setReverse(ui.chkReverse->isChecked());
    config->setStyle((psd_gradient_style)ui.cmbStyle->currentIndex());
    config->setAlignWithLayer(ui.chkAlignWithLayer->isChecked());
    config->setAngle(ui.angleSelector->value());
    config->setScale(ui.intScale->value());
    config->setDither(ui.chkDither->isChecked());
    config->setGradientMethod((psd_gradient_method)m_cmbMethod->currentIndex());
    if (m_resetAlignment) {
        config->setGradientOffset(QPointF());
        m_resetAlignment = false;
    }
}

/********************************************************************/
/***** Inner Glow      **********************************************/
/********************************************************************/

InnerGlow::InnerGlow(Mode mode, KisCanvasResourceProvider *resourceProvider, QWidget *parent)
    : QWidget(parent),
      m_mode(mode)
{
    ui.setupUi(this);

    if (mode == OuterGlowMode) {
        ui.groupBox->setTitle(i18n("Outer Glow"));
    }

    ui.intOpacity->setRange(0, 100);
    KisSpinBoxI18nHelper::setText(ui.intOpacity, i18nc("{n} is the number value, % is the percent sign", "{n}%"));

    ui.intNoise->setRange(0, 100);
    KisSpinBoxI18nHelper::setText(ui.intNoise, i18nc("{n} is the number value, % is the percent sign", "{n}%"));

    ui.intChoke->setRange(0, 100);
    KisSpinBoxI18nHelper::setText(ui.intChoke, i18nc("{n} is the number value, % is the percent sign", "{n}%"));

    ui.intSize->setRange(0, 250);
    ui.intSize->setSuffix(i18n(" px"));
    ui.intSize->setExponentRatio(2.0);

    ui.intRange->setRange(1, 100);
    KisSpinBoxI18nHelper::setText(ui.intRange, i18nc("{n} is the number value, % is the percent sign", "{n}%"));

    ui.intJitter->setRange(0, 100);
    KisSpinBoxI18nHelper::setText(ui.intJitter, i18nc("{n} is the number value, % is the percent sign", "{n}%"));

    ui.cmbGradient->setCanvasResourcesInterface(resourceProvider->resourceManager()->canvasResourcesInterface());

    connect(ui.cmbCompositeOp, SIGNAL(currentIndexChanged(int)), SIGNAL(configChanged()));
    connect(ui.intOpacity, SIGNAL(valueChanged(int)), SIGNAL(configChanged()));
    connect(ui.intNoise, SIGNAL(valueChanged(int)), SIGNAL(configChanged()));

    connect(ui.radioColor, SIGNAL(toggled(bool)), SIGNAL(configChanged()));
    connect(ui.bnColor, SIGNAL(changed(KoColor)), SIGNAL(configChanged()));
    connect(ui.radioGradient, SIGNAL(toggled(bool)), SIGNAL(configChanged()));
    connect(ui.cmbGradient, SIGNAL(gradientChanged(KoAbstractGradientSP)), SIGNAL(configChanged()));

    connect(ui.cmbTechnique, SIGNAL(currentIndexChanged(int)), SIGNAL(configChanged()));
    connect(ui.cmbSource, SIGNAL(currentIndexChanged(int)), SIGNAL(configChanged()));
    connect(ui.intChoke, SIGNAL(valueChanged(int)), SIGNAL(configChanged()));
    connect(ui.intSize, SIGNAL(valueChanged(int)), SIGNAL(configChanged()));

    connect(ui.cmbContour, SIGNAL(contourChanged()), SIGNAL(configChanged()));
    connect(ui.chkAntiAliased, SIGNAL(toggled(bool)), SIGNAL(configChanged()));
    connect(ui.intRange, SIGNAL(valueChanged(int)), SIGNAL(configChanged()));
    connect(ui.intJitter, SIGNAL(valueChanged(int)), SIGNAL(configChanged()));

    if (m_mode == OuterGlowMode) {
        ui.cmbSource->hide();
        ui.lblSource->hide();
        ui.lblChoke->setText(i18nc("layer styles parameter", "Spread:"));
    } else {
        // ImageStudio: Source is a pair of buttons, as in the classic editor
        comboToRadios(ui.cmbSource);
    }

    // ImageStudio: the gradient Method, under the color and gradient row
    m_cmbMethod = createMethodCombo(ui.groupBox_2);
    QLabel *methodLabel = new QLabel(i18n("Method:"), ui.groupBox_2);
    ui.formLayout->addRow(methodLabel, m_cmbMethod);
    auto updateMethodEnabled = [this, methodLabel]() {
        const bool on = ui.radioGradient->isChecked();
        m_cmbMethod->setEnabled(on);
        methodLabel->setEnabled(on);
    };
    connect(ui.radioGradient, &QRadioButton::toggled, this, updateMethodEnabled);
    updateMethodEnabled();
    connect(m_cmbMethod, SIGNAL(currentIndexChanged(int)), SIGNAL(configChanged()));

}

void InnerGlow::setConfig(const psd_layer_effects_glow_common *config, KisResourcesInterfaceSP resourcesInterface)
{
    ui.cmbCompositeOp->selectCompositeOp(KoID(config->blendMode()));
    ui.intOpacity->setValue(config->opacity());
    ui.intNoise->setValue(config->noise());

    ui.radioColor->setChecked(config->fillType() == psd_fill_solid_color);
    ui.bnColor->setColor(config->color());
    ui.radioGradient->setChecked(config->fillType() == psd_fill_gradient);

    KoAbstractGradientSP gradient = fetchGradientLazy(config->gradientLink(), resourcesInterface);
    if (gradient) {
        ui.cmbGradient->setGradient(gradient);
    }

    ui.cmbTechnique->setCurrentIndex((int)config->technique());
    m_cmbMethod->setCurrentIndex((int)config->gradientMethod());
    ui.intChoke->setValue(config->spread());
    ui.intSize->setValue(config->size());

    if (m_mode == InnerGlowMode) {
        const psd_layer_effects_inner_glow *iglow =
            dynamic_cast<const psd_layer_effects_inner_glow *>(config);
        KIS_ASSERT_RECOVER_RETURN(iglow);

        ui.cmbSource->setCurrentIndex(iglow->source() == psd_glow_edge);
    }

    ui.cmbContour->setLookupTable(config->contourLookupTable());

    ui.chkAntiAliased->setChecked(config->antiAliased());
    ui.intRange->setValue(config->range());
    ui.intJitter->setValue(config->jitter());
}

void InnerGlow::fetchConfig(psd_layer_effects_glow_common *config, QSharedPointer<KisLocalStrokeResources> uploadResourcesInterface) const
{
    config->setBlendMode(ui.cmbCompositeOp->selectedCompositeOp().id());
    config->setOpacity(ui.intOpacity->value());
    config->setNoise(ui.intNoise->value());

    if (ui.radioColor->isChecked()) {
        config->setFillType(psd_fill_solid_color);
    }
    else {
        config->setFillType(psd_fill_gradient);
    }

    config->setColor(ui.bnColor->color());
    KoAbstractGradientSP gradient = ui.cmbGradient->gradient();
    if (gradient) {
        auto clonedGradient = cloneAndPrepareGradientFromGUI(gradient);
        uploadResourcesInterface->addResource(clonedGradient);
        config->setGradient(clonedGradient);
    }
    config->setTechnique((psd_technique_type)ui.cmbTechnique->currentIndex());
    config->setGradientMethod((psd_gradient_method)m_cmbMethod->currentIndex());
    config->setSpread(ui.intChoke->value());
    config->setSize(ui.intSize->value());

    if (m_mode == InnerGlowMode) {
        psd_layer_effects_inner_glow *iglow =
            dynamic_cast<psd_layer_effects_inner_glow *>(config);
        KIS_ASSERT_RECOVER_RETURN(iglow);

        iglow->setSource((psd_glow_source)ui.cmbSource->currentIndex());
    }

    {
        quint8 table[PSD_LOOKUP_TABLE_SIZE];
        ui.cmbContour->lookupTable(table);
        config->setContourLookupTable(table);
    }

    config->setAntiAliased(ui.chkAntiAliased->isChecked());
    config->setRange(ui.intRange->value());
    config->setJitter(ui.intJitter->value());
}


/********************************************************************/
/***** Pattern Overlay  *********************************************/
/********************************************************************/


PatternOverlay::PatternOverlay(QWidget *parent)
    : QWidget(parent)
{
    ui.setupUi(this);

    ui.intOpacity->setRange(0, 100);
    KisSpinBoxI18nHelper::setText(ui.intOpacity, i18nc("{n} is the number value, % is the percent sign", "{n}%"));

    ui.intScale->setRange(0, 100);
    KisSpinBoxI18nHelper::setText(ui.intScale, i18nc("{n} is the number value, % is the percent sign", "{n}%"));

    connect(ui.cmbCompositeOp, SIGNAL(currentIndexChanged(int)), SIGNAL(configChanged()));
    connect(ui.intOpacity, SIGNAL(valueChanged(int)), SIGNAL(configChanged()));
    connect(ui.patternChooser, SIGNAL(resourceSelected(KoResourceSP )), SIGNAL(configChanged()));
    connect(ui.chkLinkWithLayer, SIGNAL(toggled(bool)), SIGNAL(configChanged()));
    connect(ui.intScale, SIGNAL(valueChanged(int)), SIGNAL(configChanged()));
}

void PatternOverlay::setPatternOverlay(const psd_layer_effects_pattern_overlay *pattern, KisResourcesInterfaceSP resourcesInterface)
{
    ui.cmbCompositeOp->selectCompositeOp(KoID(pattern->blendMode()));
    ui.intOpacity->setValue(pattern->opacity());
    KoPatternSP patternResource = fetchPatternLazy(pattern->patternLink(), resourcesInterface);
    if (patternResource) {
        ui.patternChooser->setCurrentPattern(patternResource);
    }
    ui.chkLinkWithLayer->setChecked(pattern->alignWithLayer());
    ui.intScale->setValue(pattern->scale());
}

void PatternOverlay::fetchPatternOverlay(psd_layer_effects_pattern_overlay *pattern, QSharedPointer<KisLocalStrokeResources> uploadResourcesInterface) const
{
    pattern->setBlendMode(ui.cmbCompositeOp->selectedCompositeOp().id());
    pattern->setOpacity(ui.intOpacity->value());

    auto patternResource = ui.patternChooser->currentResource(true).staticCast<KoPattern>();
    if (patternResource) {
        auto clonedPatternResource = patternResource->clone().dynamicCast<KoPattern>();
        pattern->setPattern(clonedPatternResource);
        uploadResourcesInterface->addResource(clonedPatternResource);
    }

    pattern->setAlignWithLayer(ui.chkLinkWithLayer->isChecked());
    pattern->setScale(ui.intScale->value());
}

/********************************************************************/
/***** Satin            *********************************************/
/********************************************************************/


Satin::Satin(QWidget *parent)
    : QWidget(parent)
{
    ui.setupUi(this);

    ui.intOpacity->setRange(0, 100);
    KisSpinBoxI18nHelper::setText(ui.intOpacity, i18nc("{n} is the number value, % is the percent sign", "{n}%"));

    ui.intDistance->setRange(0, 250);
    ui.intDistance->setSuffix(i18n(" px"));

    ui.intSize->setRange(0, 250);
    ui.intSize->setSuffix(i18n(" px"));
    ui.intSize->setExponentRatio(2.0);

    connect(ui.cmbCompositeOp, SIGNAL(currentIndexChanged(int)), SIGNAL(configChanged()));
    connect(ui.bnColor, SIGNAL(changed(KoColor)), SIGNAL(configChanged()));
    connect(ui.intOpacity, SIGNAL(valueChanged(int)), SIGNAL(configChanged()));

    connect(ui.angleSelector, SIGNAL(configChanged()), SIGNAL(configChanged()));
    connect(ui.intDistance, SIGNAL(valueChanged(int)), SIGNAL(configChanged()));
    connect(ui.intSize, SIGNAL(valueChanged(int)), SIGNAL(configChanged()));

    connect(ui.cmbContour, SIGNAL(contourChanged()), SIGNAL(configChanged()));
    connect(ui.chkAntiAliased, SIGNAL(toggled(bool)), SIGNAL(configChanged()));
    connect(ui.chkInvert, SIGNAL(toggled(bool)), SIGNAL(configChanged()));

}

void Satin::setSatin(const psd_layer_effects_satin *satin)
{
    ui.cmbCompositeOp->selectCompositeOp(KoID(satin->blendMode()));
    ui.bnColor->setColor(satin->color());
    ui.intOpacity->setValue(satin->opacity());

    ui.angleSelector->setValue(satin->angle());

    ui.intDistance->setValue(satin->distance());
    ui.intSize->setValue(satin->size());

    ui.cmbContour->setLookupTable(satin->contourLookupTable());

    ui.chkAntiAliased->setChecked(satin->antiAliased());
    ui.chkInvert->setChecked(satin->invert());

}

void Satin::fetchSatin(psd_layer_effects_satin *satin) const
{
    satin->setBlendMode(ui.cmbCompositeOp->selectedCompositeOp().id());
    satin->setOpacity(ui.intOpacity->value());
    satin->setColor(ui.bnColor->color());

    satin->setAngle(ui.angleSelector->value());

    satin->setDistance(ui.intDistance->value());
    satin->setSize(ui.intSize->value());

    {
        quint8 table[PSD_LOOKUP_TABLE_SIZE];
        ui.cmbContour->lookupTable(table);
        satin->setContourLookupTable(table);
    }
    satin->setAntiAliased(ui.chkAntiAliased->isChecked());
    satin->setInvert(ui.chkInvert->isChecked());
}

/********************************************************************/
/***** Stroke           *********************************************/
/********************************************************************/

Stroke::Stroke(KisCanvasResourceProvider *resourceProvider, QWidget *parent)
    : QWidget(parent)
{
    ui.setupUi(this);

    ui.intSize->setRange(0, 250);
    ui.intSize->setSuffix(i18n(" px"));
    ui.intSize->setExponentRatio(2.0);

    ui.intOpacity->setRange(0, 100);
    KisSpinBoxI18nHelper::setText(ui.intOpacity, i18nc("{n} is the number value, % is the percent sign", "{n}%"));

    ui.intScale->setRange(0, 100);
    KisSpinBoxI18nHelper::setText(ui.intScale, i18nc("{n} is the number value, % is the percent sign", "{n}%"));

    ui.intScale_2->setRange(0, 100);
    KisSpinBoxI18nHelper::setText(ui.intScale_2, i18nc("{n} is the number value, % is the percent sign", "{n}%"));

    ui.cmbGradient->setCanvasResourcesInterface(resourceProvider->resourceManager()->canvasResourcesInterface());

    connect(ui.cmbFillType, SIGNAL(currentIndexChanged(int)), ui.fillStack, SLOT(setCurrentIndex(int)));

    connect(ui.intSize, SIGNAL(valueChanged(int)), SIGNAL(configChanged()));
    connect(ui.cmbPosition, SIGNAL(currentIndexChanged(int)), SIGNAL(configChanged()));
    connect(ui.cmbCompositeOp, SIGNAL(currentIndexChanged(int)), SIGNAL(configChanged()));
    connect(ui.intOpacity, SIGNAL(valueChanged(int)), SIGNAL(configChanged()));

    connect(ui.cmbFillType, SIGNAL(currentIndexChanged(int)), SIGNAL(configChanged()));

    connect(ui.bnColor, SIGNAL(changed(KoColor)), SIGNAL(configChanged()));

    connect(ui.cmbGradient, SIGNAL(gradientChanged(KoAbstractGradientSP)), SIGNAL(configChanged()));
    connect(ui.chkReverse, SIGNAL(toggled(bool)), SIGNAL(configChanged()));
    connect(ui.cmbStyle, SIGNAL(currentIndexChanged(int)), SIGNAL(configChanged()));
    connect(ui.chkAlignWithLayer, SIGNAL(toggled(bool)), SIGNAL(configChanged()));
    connect(ui.intScale, SIGNAL(valueChanged(int)), SIGNAL(configChanged()));

    connect(ui.patternChooser, SIGNAL(resourceSelected(KoResourceSP )), SIGNAL(configChanged()));
    connect(ui.angleSelector, SIGNAL(configChanged()), SIGNAL(configChanged()));

    connect(ui.chkLinkWithLayer, SIGNAL(toggled(bool)), SIGNAL(configChanged()));
    connect(ui.intScale_2, SIGNAL(valueChanged(int)), SIGNAL(configChanged()));

    // cold initialization
    ui.fillStack->setCurrentIndex(ui.cmbFillType->currentIndex());

    // ImageStudio: Reset Alignment and the gradient Method on the Gradient fill
    QPushButton *resetAlignment = addResetAlignmentButton(ui.angleSelector);
    connect(resetAlignment, &QPushButton::clicked, this, [this]() {
        m_resetAlignment = true;
        Q_EMIT configChanged();
    });
    m_cmbMethod = createMethodCombo(ui.intScale->parentWidget());
    if (QFormLayout *form = formOf(ui.intScale)) {
        form->addRow(new QLabel(i18n("Method:"), ui.intScale->parentWidget()), m_cmbMethod);
    }
    connect(m_cmbMethod, SIGNAL(currentIndexChanged(int)), SIGNAL(configChanged()));
}

void Stroke::setStroke(const psd_layer_effects_stroke *stroke, KisResourcesInterfaceSP resourcesInterface)
{
    ui.intSize->setValue(stroke->size());
    ui.cmbPosition->setCurrentIndex((int)stroke->position());
    ui.cmbCompositeOp->selectCompositeOp(KoID(stroke->blendMode()));
    ui.intOpacity->setValue(stroke->opacity());

    ui.cmbFillType->setCurrentIndex((int)stroke->fillType());
    ui.bnColor->setColor(stroke->color());

    KoAbstractGradientSP gradient = fetchGradientLazy(stroke->gradientLink(), resourcesInterface);
    if (gradient) {
        ui.cmbGradient->setGradient(gradient);
    }

    ui.chkReverse->setChecked(stroke->reverse());
    ui.cmbStyle->setCurrentIndex((int)stroke->style());
    ui.chkAlignWithLayer->setChecked(stroke->alignWithLayer());
    ui.chkAlignWithLayer->setCheckable(true);
    ui.angleSelector->setValue(stroke->angle());
    ui.intScale->setValue(stroke->scale());

    KoPatternSP pattern = fetchPatternLazy(stroke->patternLink(), resourcesInterface);
    if (pattern) {
        ui.patternChooser->setCurrentPattern(pattern);
    }

    ui.chkLinkWithLayer->setChecked(stroke->alignWithLayer());
    ui.intScale_2->setValue(stroke->scale());
    m_cmbMethod->setCurrentIndex((int)stroke->gradientMethod());
    m_resetAlignment = false;
}

void Stroke::fetchStroke(psd_layer_effects_stroke *stroke, QSharedPointer<KisLocalStrokeResources> uploadResourcesInterface) const
{
    stroke->setSize(ui.intSize->value());
    stroke->setPosition((psd_stroke_position)ui.cmbPosition->currentIndex());
    stroke->setBlendMode(ui.cmbCompositeOp->selectedCompositeOp().id());
    stroke->setOpacity(ui.intOpacity->value());

    psd_fill_type fillType = (psd_fill_type)ui.cmbFillType->currentIndex();
    stroke->setFillType(fillType);

    stroke->setColor(ui.bnColor->color());

    auto gradient = ui.cmbGradient->gradient();
    if (gradient) {
        auto clonedGradient = cloneAndPrepareGradientFromGUI(gradient);
        uploadResourcesInterface->addResource(clonedGradient);
        stroke->setGradient(clonedGradient);
    }

    stroke->setReverse(ui.chkReverse->isChecked());
    stroke->setStyle((psd_gradient_style)ui.cmbStyle->currentIndex());
    if (fillType == psd_fill_gradient) {
        // there is only one boolean value, and it's shared with pattern's "link with layer"
        stroke->setAlignWithLayer(ui.chkAlignWithLayer->isChecked());
    }
    stroke->setAngle(ui.angleSelector->value());
    stroke->setScale(ui.intScale->value());

    auto pattern = ui.patternChooser->currentResource(true).staticCast<KoPattern>();
    if (pattern) {
        auto clonedPattern = pattern->clone().dynamicCast<KoPattern>();
        uploadResourcesInterface->addResource(clonedPattern);
        stroke->setPattern(clonedPattern);
    }

    if (fillType == psd_fill_pattern) {
        // there is only one boolean value, and it's shared with gradient's "align with layer"
        stroke->setAlignWithLayer(ui.chkLinkWithLayer->isChecked());
    }
    stroke->setScale(ui.intScale->value());
    stroke->setGradientMethod((psd_gradient_method)m_cmbMethod->currentIndex());
    if (m_resetAlignment) {
        stroke->setGradientOffset(QPointF());
        m_resetAlignment = false;
    }
}
