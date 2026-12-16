/*
 * SPDX-FileCopyrightText: 2016 Wolthera van Hovell tot Westerflier <griffinvalley@gmail.com>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *
 * ImageStudio: rebuilt as the Photoshop-style Color Picker (IsColorPickerWidget).
 */

#include <QApplication>
#include <QCursor>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGuiApplication>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPushButton>
#include <QScreen>
#include <QTimer>
#include <QVBoxLayout>

#include <functional>

#include <KConfigGroup>
#include <KSharedConfig>
#include <klocalizedstring.h>

#include "KoColorSpaceRegistry.h"
#include "KoColorModelStandardIds.h"
#include "KoColorConversionTransformation.h"
#include <KoColorSet.h>
#include <KisSwatch.h>
#include <KisSwatchGroup.h>
#include <KisResourceModel.h>
#include <KoResourceServerProvider.h>

#include "kis_signal_compressor.h"
#include "KoColorDisplayRendererInterface.h"

#include "KisDlgInternalColorSelector.h"
#include "IsColorPickerWidget.h"
#include "kis_cursor.h"

std::function<KisScreenColorSamplerBase *(QWidget *)> KisDlgInternalColorSelector::s_screenColorSamplerFactory = 0;

namespace {

const KoColorSpace *srgb8() { return KoColorSpaceRegistry::instance()->rgb8(); }

const KoColorSpace *cmykSpace()
{
    return KoColorSpaceRegistry::instance()->colorSpace(CMYKAColorModelID.id(), Integer8BitsColorDepthID.id());
}

KoColor cmykOf(const QColor &c)
{
    KoColor k(c, srgb8());
    k.convertTo(cmykSpace(), KoColorConversionTransformation::IntentRelativeColorimetric,
                KoColorConversionTransformation::internalConversionFlags());
    return k;
}

QColor rgbOf(const KoColor &cmyk)
{
    KoColor c = cmyk;
    c.convertTo(srgb8(), KoColorConversionTransformation::IntentRelativeColorimetric,
                KoColorConversionTransformation::internalConversionFlags());
    return c.toQColor();
}

} // namespace

struct KisDlgInternalColorSelector::Private
{
    KoColor currentColor;
    KoColor previousColor;
    const KoColorSpace *currentColorSpace = nullptr;
    bool lockUsedCS = false;
    bool chooseAlpha = false;
    bool emitting = false;
    KisSignalCompressor *compressColorChanges = nullptr;
    const KoColorDisplayRendererInterface *displayRenderer = nullptr;
    IsColorPickerWidget *picker = nullptr;
    KisScreenColorSamplerBase *screenColorSampler = nullptr;
    bool samplingEnabled = true;
    QTimer *sampleTimer = nullptr;
    bool grabbing = false;
    bool sampleDragging = false;
};

KisDlgInternalColorSelector::KisDlgInternalColorSelector(QWidget *parent, KoColor color, Config config, const QString &caption, const KoColorDisplayRendererInterface *displayRenderer)
    : QDialog(parent)
    , m_d(new Private)
{
    setModal(config.modal);
    setFocusPolicy(Qt::ClickFocus);
    setWindowTitle(caption.isEmpty() ? i18n("Color Picker") : caption);
    setMouseTracking(true);

    m_d->currentColor = color;
    m_d->previousColor = color;
    m_d->currentColorSpace = color.colorSpace();
    m_d->displayRenderer = displayRenderer ? displayRenderer : KoDumbColorDisplayRenderer::instance();
    m_d->chooseAlpha = config.useAlpha;
    m_d->samplingEnabled = config.screenColorSampler;

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSizeConstraint(QLayout::SetFixedSize);
    m_d->picker = new IsColorPickerWidget(this);
    layout->addWidget(m_d->picker);

    // C/M/Y/K and the printable warning use the default CMYK working profile.
    if (cmykSpace()) {
        m_d->picker->setCmykFunctions(
            [](const QColor &c, qreal out[4]) {
                const KoColor k = cmykOf(c);
                QVector<float> v(k.colorSpace()->channelCount());
                k.colorSpace()->normalisedChannelsValue(k.data(), v);
                for (int i = 0; i < 4; i++) out[i] = i < v.size() ? qreal(v[i]) : 0.0;
            },
            [](const qreal in[4]) {
                const KoColorSpace *cs = cmykSpace();
                KoColor k(cs);
                QVector<float> v(cs->channelCount(), 1.0f);
                for (int i = 0; i < 4 && i < v.size(); i++) v[i] = float(qBound<qreal>(0.0, in[i], 1.0));
                cs->fromNormalisedChannelsValue(k.data(), v);
                return rgbOf(k);
            },
            [](const QColor &c, QColor *nearest) {
                const QColor back = rgbOf(cmykOf(c));
                if (nearest) *nearest = back;
                const int d = qMax(qAbs(back.red() - c.red()), qMax(qAbs(back.green() - c.green()), qAbs(back.blue() - c.blue())));
                return d > 6;
            });
    }

    m_d->picker->setOriginalColor(toDisplay(color));
    m_d->picker->setColor(toDisplay(color));
    connect(m_d->picker, &IsColorPickerWidget::colorChanged, this, &KisDlgInternalColorSelector::slotPickerColorChanged);
    connect(m_d->picker->okButton(), &QPushButton::clicked, this, &KisDlgInternalColorSelector::accept);
    connect(m_d->picker->cancelButton(), &QPushButton::clicked, this, &KisDlgInternalColorSelector::reject);
    connect(m_d->picker->addToSwatchesButton(), &QPushButton::clicked, this, &KisDlgInternalColorSelector::slotAddToSwatches);
    connect(m_d->picker->colorLibrariesButton(), &QPushButton::clicked, this, &KisDlgInternalColorSelector::slotColorLibraries);
    if (!config.paletteBox) {
        m_d->picker->addToSwatchesButton()->setEnabled(false);
        m_d->picker->colorLibrariesButton()->setEnabled(false);
    }

    // The canvas sampler lives in kritaui; it is reached through the factory
    // and kept hidden (only its sampleColorAt() is used).
    if (s_screenColorSamplerFactory) {
        m_d->screenColorSampler = s_screenColorSamplerFactory(this);
        if (m_d->screenColorSampler) m_d->screenColorSampler->hide();
    }

    m_d->sampleTimer = new QTimer(this);
    m_d->sampleTimer->setInterval(40);
    connect(m_d->sampleTimer, &QTimer::timeout, this, &KisDlgInternalColorSelector::slotSampleTick);

    m_d->compressColorChanges = new KisSignalCompressor(100 /* ms */, KisSignalCompressor::POSTPONE, this);
    connect(m_d->compressColorChanges, SIGNAL(timeout()), this, SLOT(endUpdateWithNewColor()));

    connect(this, SIGNAL(finished(int)), SLOT(slotFinishUp()));
}

KisDlgInternalColorSelector::~KisDlgInternalColorSelector()
{
    stopSampling();
}

QColor KisDlgInternalColorSelector::toDisplay(const KoColor &c) const
{
    return m_d->displayRenderer->toQColor(c);
}

KoColor KisDlgInternalColorSelector::fromDisplay(const QColor &q) const
{
    KoColor c = m_d->displayRenderer->approximateFromRenderedQColor(q);
    if (m_d->currentColorSpace && c.colorSpace() != m_d->currentColorSpace) {
        c.convertTo(m_d->currentColorSpace);
    }
    // the picker has no opacity control: keep the opacity the colour came with
    c.setOpacity(m_d->currentColor.opacityU8());
    return c;
}

void KisDlgInternalColorSelector::slotColorUpdated(KoColor newColor)
{
    // ignore the echo of our own signal coming back from the caller
    if (m_d->emitting || sender() == m_d->compressColorChanges) {
        return;
    }
    if (m_d->lockUsedCS) {
        newColor.convertTo(m_d->currentColorSpace);
    } else {
        colorSpaceChanged(newColor.colorSpace());
    }
    m_d->currentColor = newColor;
    m_d->picker->setColor(toDisplay(newColor));
}

void KisDlgInternalColorSelector::slotPickerColorChanged(const QColor &c)
{
    m_d->currentColor = fromDisplay(c);
    m_d->compressColorChanges->start();
}

void KisDlgInternalColorSelector::slotSetColorFromPatch(KoColorPatch *patch)
{
    Q_UNUSED(patch);
}

void KisDlgInternalColorSelector::colorSpaceChanged(const KoColorSpace *cs)
{
    if (!cs || cs == m_d->currentColorSpace) {
        return;
    }
    m_d->currentColorSpace = KoColorSpaceRegistry::instance()->colorSpace(cs->colorModelId().id(), cs->colorDepthId().id(), cs->profile());
}

void KisDlgInternalColorSelector::lockUsedColorSpace(const KoColorSpace *cs)
{
    colorSpaceChanged(cs);
    if (m_d->currentColor.colorSpace() != m_d->currentColorSpace) {
        m_d->currentColor.convertTo(m_d->currentColorSpace);
        m_d->picker->setColor(toDisplay(m_d->currentColor));
    }
    m_d->lockUsedCS = true;
}

void KisDlgInternalColorSelector::setDisplayRenderer(const KoColorDisplayRendererInterface *displayRenderer)
{
    m_d->displayRenderer = displayRenderer ? displayRenderer : KoDumbColorDisplayRenderer::instance();
    m_d->picker->setColor(toDisplay(m_d->currentColor));
    m_d->picker->setOriginalColor(toDisplay(m_d->previousColor));
}

KoColor KisDlgInternalColorSelector::getCurrentColor()
{
    return m_d->currentColor;
}

void KisDlgInternalColorSelector::chooseAlpha(bool chooseAlpha)
{
    m_d->chooseAlpha = chooseAlpha;
}

void KisDlgInternalColorSelector::setPreviousColor(KoColor c)
{
    m_d->previousColor = c;
    m_d->picker->setOriginalColor(toDisplay(c));
}

void KisDlgInternalColorSelector::accept()
{
    stopSampling();
    if (m_d->compressColorChanges->isActive()) {
        m_d->compressColorChanges->stop();
        endUpdateWithNewColor();
    }
    QDialog::accept();
}

void KisDlgInternalColorSelector::reject()
{
    stopSampling();
    m_d->compressColorChanges->stop();
    m_d->currentColor = m_d->previousColor;
    m_d->picker->setColor(toDisplay(m_d->previousColor));
    endUpdateWithNewColor();
    QDialog::reject();
}

void KisDlgInternalColorSelector::updateAllElements(QObject *source)
{
    Q_UNUSED(source);
    m_d->picker->setColor(toDisplay(m_d->currentColor));
    m_d->picker->setOriginalColor(toDisplay(m_d->previousColor));
}

void KisDlgInternalColorSelector::slotSelectorModelChanged()
{
}

void KisDlgInternalColorSelector::endUpdateWithNewColor()
{
    m_d->emitting = true;
    Q_EMIT signalForegroundColorChosen(m_d->currentColor);
    m_d->emitting = false;
}

void KisDlgInternalColorSelector::focusInEvent(QFocusEvent *)
{
}

void KisDlgInternalColorSelector::slotFinishUp()
{
    setPreviousColor(m_d->currentColor);
}

void KisDlgInternalColorSelector::slotSetColorFromHex()
{
}

void KisDlgInternalColorSelector::slotChangePalette(KoColorSetSP set)
{
    Q_UNUSED(set);
}

// ------------------------------------------------------- Add to Swatches

void KisDlgInternalColorSelector::slotAddToSwatches()
{
    KoResourceServer<KoColorSet> *server = KoResourceServerProvider::instance()->paletteServer();
    if (!server) return;
    // the palette the Swatches panel shows (KisConfig::defaultPalette)
    const QString paletteName = KSharedConfig::openConfig()->group("").readEntry("defaultPalette", "Default");
    KoColorSetSP palette = server->resource("", "", paletteName);
    if (!palette) palette = server->firstResource();
    if (!palette) return;

    stopSampling();
    QDialog dlg(this);
    dlg.setWindowTitle(i18n("Color Swatch Name"));
    QFormLayout *form = new QFormLayout;
    QLineEdit *name = new QLineEdit(i18n("Swatch %1", palette->colorCount() + 1), &dlg);
    name->setMinimumWidth(220);
    name->selectAll();
    form->addRow(i18n("Name:"), name);
    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, Qt::Vertical, &dlg);
    QHBoxLayout *row = new QHBoxLayout(&dlg);
    row->addLayout(form, 1);
    row->addWidget(buttons, 0, Qt::AlignTop);
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;

    if (palette->isLocked()) return;
    KoColor c = m_d->currentColor;
    c.setOpacity(OPACITY_OPAQUE_U8);
    palette->addSwatch(KisSwatch(c, name->text()));
    server->resourceModel()->updateResource(palette);
}

// ------------------------------------------------------- Color Libraries

void KisDlgInternalColorSelector::slotColorLibraries()
{
    KoResourceServer<KoColorSet> *server = KoResourceServerProvider::instance()->paletteServer();
    if (!server) return;
    stopSampling();

    QVector<IsColorLibrariesDialog::Book> books;
    KisResourceModel *model = server->resourceModel();
    const QString lastBook = KSharedConfig::openConfig()->group("ImageStudioColorPicker").readEntry("colorLibrary", QString());
    int current = 0;
    for (int i = 0; i < model->rowCount(); i++) {
        KoColorSetSP set = model->resourceForIndex(model->index(i, 0)).dynamicCast<KoColorSet>();
        if (!set) continue;
        IsColorLibrariesDialog::Book book;
        book.name = set->name();
        Q_FOREACH (const QString &group, set->swatchGroupNames()) {
            KisSwatchGroupSP g = set->getGroup(group);
            if (!g) continue;
            Q_FOREACH (const KisSwatchGroup::SwatchInfo &info, g->infoList()) {
                book.entries.push_back({info.swatch.name(), toDisplay(info.swatch.color())});
            }
        }
        if (book.entries.isEmpty()) continue;
        if (book.name == lastBook) current = books.size();
        books.push_back(book);
    }
    if (books.isEmpty()) return;

    IsColorLibrariesDialog dlg(books, current, toDisplay(m_d->currentColor), this);
    if (dlg.exec() != QDialog::Accepted) return;
    const int b = dlg.bookIndex();
    if (b >= 0 && b < books.size()) {
        KSharedConfig::openConfig()->group("ImageStudioColorPicker").writeEntry("colorLibrary", books[b].name);
    }
    if (!dlg.backToPicker() || dlg.chosenColor() != toDisplay(m_d->currentColor)) {
        m_d->picker->userSetColor(dlg.chosenColor());
    }
}

// ------------------------------------------- sampling outside the dialog

void KisDlgInternalColorSelector::slotSampleTick()
{
    if (!isVisible()) { stopSampling(); return; }
    const QPoint gp = QCursor::pos();
    const bool outside = !frameGeometry().contains(gp);
    const bool buttons = QGuiApplication::mouseButtons() != Qt::NoButton;
    const bool free = isActiveWindow() && !QApplication::activePopupWidget()
        && (!QApplication::activeModalWidget() || QApplication::activeModalWidget() == this);

    if (!m_d->grabbing) {
        if (outside && free && !buttons) {
            grabMouse(KisCursor::samplerImageForegroundCursor());
            m_d->grabbing = true;
        }
    } else if ((!outside && !m_d->sampleDragging) || !free) {
        releaseMouse();
        m_d->grabbing = false;
        m_d->sampleDragging = false;
    }
}

void KisDlgInternalColorSelector::stopSampling()
{
    if (m_d->grabbing) {
        releaseMouse();
        m_d->grabbing = false;
    }
    m_d->sampleDragging = false;
    if (m_d->sampleTimer) m_d->sampleTimer->stop();
}

void KisDlgInternalColorSelector::sampleAt(const QPoint &globalPos)
{
    KoColor sampled;
    bool ok = false;
    if (m_d->screenColorSampler) {
        ok = m_d->screenColorSampler->sampleColorAt(globalPos, &sampled);
    }
    QColor q;
    if (ok) {
        q = toDisplay(sampled);
    } else {
        QScreen *screen = QGuiApplication::screenAt(globalPos);
        if (!screen) return;
        const QPoint p = globalPos - screen->geometry().topLeft();
        const QImage img = screen->grabWindow(0, p.x(), p.y(), 1, 1).toImage();
        if (img.isNull()) return;
        q = QColor::fromRgb(img.pixel(0, 0));
    }
    m_d->picker->userSetColor(q);
}

void KisDlgInternalColorSelector::mousePressEvent(QMouseEvent *event)
{
    if (m_d->grabbing && event->button() == Qt::LeftButton && !frameGeometry().contains(event->globalPos())) {
        m_d->sampleDragging = true;
        sampleAt(event->globalPos());
        event->accept();
        return;
    }
    QDialog::mousePressEvent(event);
}

void KisDlgInternalColorSelector::mouseMoveEvent(QMouseEvent *event)
{
    // like the reference: after clicking outside, keep the button down and
    // drag anywhere on the desktop; the colour follows the pointer
    if (m_d->grabbing && m_d->sampleDragging) {
        sampleAt(event->globalPos());
        event->accept();
        return;
    }
    QDialog::mouseMoveEvent(event);
}

void KisDlgInternalColorSelector::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_d->grabbing && m_d->sampleDragging) {
        sampleAt(event->globalPos());
        m_d->sampleDragging = false;
        event->accept();
        return;
    }
    QDialog::mouseReleaseEvent(event);
}

void KisDlgInternalColorSelector::showEvent(QShowEvent *event)
{
    m_d->picker->setColor(toDisplay(m_d->currentColor));
    m_d->picker->setOriginalColor(toDisplay(m_d->previousColor));
    QDialog::showEvent(event);
    if (m_d->samplingEnabled) m_d->sampleTimer->start();
}

void KisDlgInternalColorSelector::hideEvent(QHideEvent *event)
{
    stopSampling();
    QDialog::hideEvent(event);
}
