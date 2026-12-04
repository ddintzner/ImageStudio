/*
 *  SPDX-FileCopyrightText: 2004 Boudewijn Rempt <boud@valdyas.org>
 *  SPDX-FileCopyrightText: 2009 C. Boemann <cbo@boemann.dk>
 *  SPDX-FileCopyrightText: 2013 Juan Palacios <jpalaciosdev@gmail.com>
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "dlg_imagesize.h"

#include <QAction>
#include <QActionGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPainter>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>

#include <klocalizedstring.h>

#include "imagesize_ps_common.h"

using namespace ImageSizePs;

namespace {

const int maxImagePixelSize = 100000000;

struct ResampleMethod {
    QString label;
    QString filterId; // KisFilterStrategy id, empty = automatic
};

QList<ResampleMethod> resampleMethods()
{
    return QList<ResampleMethod>()
        << ResampleMethod{i18n("Automatic"), QString()}
        << ResampleMethod{i18n("Preserve Details (enlargement)"), QStringLiteral("Lanczos3")}
        << ResampleMethod{i18n("Bicubic Smoother (enlargement)"), QStringLiteral("Mitchell")}
        << ResampleMethod{i18n("Bicubic Sharper (reduction)"), QStringLiteral("Lanczos3")}
        << ResampleMethod{i18n("Bicubic (smooth gradients)"), QStringLiteral("Bicubic")}
        << ResampleMethod{i18n("Nearest Neighbor (hard edges)"), QStringLiteral("NearestNeighbor")}
        << ResampleMethod{i18n("Bilinear"), QStringLiteral("Bilinear")};
}

QString lastResampleFilterId; // remembered for the session, like Photoshop
bool lastResampleOn = true;
int lastUnit = Pixels;

/// Checkerboard + image thumbnail, scaled to fit.
class PreviewPane : public QWidget
{
public:
    PreviewPane(const QImage &image, QWidget *parent)
        : QWidget(parent), m_image(image)
    {
        setMinimumSize(250, 270);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        const QRect area = rect();
        // checkerboard like the canvas
        const int cell = 8;
        p.fillRect(area, QColor(255, 255, 255));
        for (int y = 0; y < area.height(); y += cell) {
            for (int x = ((y / cell) % 2) * cell; x < area.width(); x += 2 * cell) {
                p.fillRect(x, y, cell, cell, QColor(204, 204, 204));
            }
        }
        if (!m_image.isNull()) {
            QSize s = m_image.size().scaled(area.size() - QSize(8, 8), Qt::KeepAspectRatio);
            if (s.width() > m_image.width() && s.height() > m_image.height()) {
                s = m_image.size(); // never blow a tiny image up
            }
            QRect target(QPoint(0, 0), s);
            target.moveCenter(area.center());
            p.setRenderHint(QPainter::SmoothPixmapTransform, true);
            p.drawImage(target, m_image);
        }
        p.setPen(palette().color(QPalette::Mid));
        p.drawRect(area.adjusted(0, 0, -1, -1));
    }

private:
    QImage m_image;
};

QLabel *rightLabel(const QString &text, QWidget *parent)
{
    QLabel *l = new QLabel(text, parent);
    l->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    return l;
}

} // namespace

DlgImageSize::DlgImageSize(QWidget *parent, int width, int height, double resolution,
                           double bytesPerPixel, const QImage &preview)
    : QDialog(parent)
    , m_origWidth(qMax(1, width))
    , m_origHeight(qMax(1, height))
    , m_origPpi(resolution > 0 ? resolution * 72.0 : 72.0)
    , m_bytesPerPixel(bytesPerPixel > 0 ? bytesPerPixel : 3.0)
    , m_preview(preview)
    , m_widthPx(m_origWidth)
    , m_heightPx(m_origHeight)
    , m_ppi(m_origPpi)
    , m_unit(lastUnit)
    , m_dimensionsUnit(Pixels)
{
    // KisImage stores resolution in pixels per point; the dialog works in pixels per inch.
    setWindowTitle(i18n("Image Size"));

    m_presets
        << FitPreset{i18n("4 x 6 in 300 dpi"), 4, 6, Inches, 300}
        << FitPreset{i18n("5 x 7 in 300 dpi"), 5, 7, Inches, 300}
        << FitPreset{i18n("8 x 10 in 300 dpi"), 8, 10, Inches, 300}
        << FitPreset{i18n("A4 210 x 297 mm 300 dpi"), 210, 297, Millimeters, 300}
        << FitPreset{i18n("Letter 8.5 x 11 in 300 dpi"), 8.5, 11, Inches, 300}
        << FitPreset{i18n("Legal 8.5 x 14 in 300 dpi"), 8.5, 14, Inches, 300}
        << FitPreset{i18n("Tabloid 11 x 17 in 300 dpi"), 11, 17, Inches, 300}
        << FitPreset{i18n("B5 182 x 257 mm 300 dpi"), 182, 257, Millimeters, 300}
        << FitPreset{i18n("B4 257 x 364 mm 300 dpi"), 257, 364, Millimeters, 300}
        << FitPreset{i18n("A3 297 x 420 mm 300 dpi"), 297, 420, Millimeters, 300}
        << FitPreset{i18n("1024 x 768 px 92 ppi"), 1024, 768, Pixels, 92}
        << FitPreset{i18n("1280 x 800 px 113 ppi"), 1280, 800, Pixels, 113}
        << FitPreset{i18n("1366 x 768 px 135 ppi"), 1366, 768, Pixels, 135}
        << FitPreset{i18n("1920 x 1080 px 72 ppi"), 1920, 1080, Pixels, 72}
        << FitPreset{i18n("3840 x 2160 px 72 ppi"), 3840, 2160, Pixels, 72};

    buildUi();

    m_resample->setChecked(lastResampleOn);
    slotResampleToggled(lastResampleOn);
    refreshFields();
    m_widthEdit->setFocus();
    m_widthEdit->selectAll();
}

DlgImageSize::~DlgImageSize()
{
}

void DlgImageSize::buildUi()
{
    QHBoxLayout *main = new QHBoxLayout(this);
    main->setContentsMargins(16, 16, 16, 16);
    main->setSpacing(18);

    m_previewWidget = new PreviewPane(m_preview, this);
    main->addWidget(m_previewWidget, 1);

    QVBoxLayout *right = new QVBoxLayout();
    right->setSpacing(10);
    main->addLayout(right, 0);

    QGridLayout *g = new QGridLayout();
    g->setHorizontalSpacing(8);
    g->setVerticalSpacing(8);
    right->addLayout(g);
    // columns: 0 link bracket, 1 labels, 2 fields, 3 unit combos
    g->setColumnMinimumWidth(0, 30);

    int row = 0;

    // Image Size: 34.7M
    g->addWidget(rightLabel(i18n("Image Size:"), this), row, 0, 1, 2);
    m_sizeValue = new QLabel(this);
    g->addWidget(m_sizeValue, row, 2, 1, 2);
    ++row;

    // Dimensions: [v] 6999 px x 1732 px
    g->addWidget(rightLabel(i18n("Dimensions:"), this), row, 0, 1, 2);
    {
        QHBoxLayout *h = new QHBoxLayout();
        h->setSpacing(6);
        m_dimensionsButton = new QToolButton(this);
        m_dimensionsButton->setArrowType(Qt::DownArrow);
        m_dimensionsButton->setPopupMode(QToolButton::InstantPopup);
        m_dimensionsButton->setToolTip(i18n("Units for the dimensions"));
        m_dimensionsButton->setStyleSheet(QStringLiteral("QToolButton::menu-indicator { image: none; }"));
        QMenu *menu = new QMenu(m_dimensionsButton);
        QActionGroup *group = new QActionGroup(menu);
        const QStringList names = lengthUnitNames();
        for (int u = 0; u < names.size(); ++u) {
            QAction *a = menu->addAction(names[u]);
            a->setCheckable(true);
            a->setData(u);
            a->setChecked(u == m_dimensionsUnit);
            group->addAction(a);
            connect(a, SIGNAL(triggered()), this, SLOT(slotDimensionsUnitTriggered()));
        }
        m_dimensionsButton->setMenu(menu);
        h->addWidget(m_dimensionsButton);
        m_dimensionsValue = new QLabel(this);
        h->addWidget(m_dimensionsValue, 1);
        g->addLayout(h, row, 2, 1, 2);
    }
    ++row;

    // Fit To
    g->addWidget(rightLabel(i18n("Fit To:"), this), row, 0, 1, 2);
    m_fitTo = new QComboBox(this);
    m_fitTo->addItem(i18n("Original Size"));
    m_fitTo->insertSeparator(1);
    for (int i = 0; i < m_presets.size(); ++i) {
        m_fitTo->addItem(m_presets[i].label, i);
    }
    m_fitTo->insertSeparator(m_fitTo->count());
    m_fitTo->addItem(i18n("Custom"));
    g->addWidget(m_fitTo, row, 2, 1, 2);
    connect(m_fitTo, SIGNAL(activated(int)), this, SLOT(slotFitToActivated(int)));
    ++row;

    // Width / Height with the chain-link bracket
    const QStringList unitNames = lengthUnitNames();
    m_link = new LinkBracket(this);
    g->addWidget(m_link, row, 0, 2, 1);
    connect(m_link, SIGNAL(toggled(bool)), this, SLOT(slotLinkToggled(bool)));

    g->addWidget(rightLabel(i18n("Width:"), this), row, 1);
    m_widthEdit = makeNumberField(this);
    g->addWidget(m_widthEdit, row, 2);
    m_widthUnit = new QComboBox(this);
    m_widthUnit->addItems(unitNames);
    g->addWidget(m_widthUnit, row, 3);
    ++row;

    g->addWidget(rightLabel(i18n("Height:"), this), row, 1);
    m_heightEdit = makeNumberField(this);
    g->addWidget(m_heightEdit, row, 2);
    m_heightUnit = new QComboBox(this);
    m_heightUnit->addItems(unitNames);
    g->addWidget(m_heightUnit, row, 3);
    ++row;

    m_widthUnit->setCurrentIndex(m_unit);
    m_heightUnit->setCurrentIndex(m_unit);
    connect(m_widthEdit, SIGNAL(textEdited(QString)), this, SLOT(slotWidthEdited()));
    connect(m_heightEdit, SIGNAL(textEdited(QString)), this, SLOT(slotHeightEdited()));
    connect(m_widthUnit, SIGNAL(activated(int)), this, SLOT(slotUnitChanged(int)));
    connect(m_heightUnit, SIGNAL(activated(int)), this, SLOT(slotUnitChanged(int)));

    // Resolution
    g->addWidget(rightLabel(i18n("Resolution:"), this), row, 0, 1, 2);
    m_resolutionEdit = makeNumberField(this);
    g->addWidget(m_resolutionEdit, row, 2);
    m_resolutionUnit = new QComboBox(this);
    m_resolutionUnit->addItem(i18n("Pixels/Inch"));
    m_resolutionUnit->addItem(i18n("Pixels/Centimeter"));
    g->addWidget(m_resolutionUnit, row, 3);
    connect(m_resolutionEdit, SIGNAL(textEdited(QString)), this, SLOT(slotResolutionEdited()));
    connect(m_resolutionUnit, SIGNAL(activated(int)), this, SLOT(slotResolutionUnitChanged(int)));
    ++row;

    // [x] Resample: [Automatic]
    {
        QHBoxLayout *h = new QHBoxLayout();
        h->setContentsMargins(0, 0, 0, 0);
        h->addStretch(1);
        m_resample = new QCheckBox(i18n("Resample:"), this);
        m_resample->setToolTip(i18n("Off: only the resolution and print size change; the pixels stay the same."));
        h->addWidget(m_resample);
        g->addLayout(h, row, 0, 1, 2);
    }
    m_resampleMethod = new QComboBox(this);
    const QList<ResampleMethod> methods = resampleMethods();
    for (int i = 0; i < methods.size(); ++i) {
        m_resampleMethod->addItem(methods[i].label, methods[i].filterId);
        if (i == 0) m_resampleMethod->insertSeparator(1);
    }
    int methodIndex = m_resampleMethod->findData(lastResampleFilterId);
    m_resampleMethod->setCurrentIndex(methodIndex >= 0 ? methodIndex : 0);
    g->addWidget(m_resampleMethod, row, 2, 1, 2);
    connect(m_resample, SIGNAL(toggled(bool)), this, SLOT(slotResampleToggled(bool)));
    ++row;

    g->setColumnStretch(3, 1);
    m_widthUnit->setMinimumWidth(150);

    right->addStretch(1);

    // OK / Cancel: two wide buttons at the bottom right
    QHBoxLayout *buttons = new QHBoxLayout();
    buttons->setSpacing(10);
    QPushButton *ok = new QPushButton(i18n("OK"), this);
    QPushButton *cancel = new QPushButton(i18n("Cancel"), this);
    ok->setDefault(true);
    ok->setMinimumWidth(150);
    cancel->setMinimumWidth(150);
    buttons->addWidget(ok, 1);
    buttons->addWidget(cancel, 1);
    right->addLayout(buttons);
    connect(ok, SIGNAL(clicked()), this, SLOT(accept()));
    connect(cancel, SIGNAL(clicked()), this, SLOT(reject()));
}

void DlgImageSize::refreshFields(QLineEdit *skip)
{
    m_updating = true;

    const double ppi = m_ppi;
    const int decimals = lengthUnitDecimals(m_unit);
    if (skip != m_widthEdit) {
        m_widthEdit->setText(formatNumber(fromPixels(m_widthPx, m_unit, ppi, m_origWidth), decimals));
    }
    if (skip != m_heightEdit) {
        m_heightEdit->setText(formatNumber(fromPixels(m_heightPx, m_unit, ppi, m_origHeight), decimals));
    }
    if (skip != m_resolutionEdit) {
        const double shown = m_resolutionUnit->currentIndex() == 1 ? ppi / 2.54 : ppi;
        m_resolutionEdit->setText(formatNumber(shown, 3));
    }

    const qint32 w = desiredWidth();
    const qint32 h = desiredHeight();
    const QString newSize = formatByteSize(double(w) * h * m_bytesPerPixel);
    if (w != m_origWidth || h != m_origHeight) {
        const QString oldSize = formatByteSize(double(m_origWidth) * m_origHeight * m_bytesPerPixel);
        m_sizeValue->setText(i18nc("image size, e.g. 47.1M (was 34.7M)", "%1 (was %2)", newSize, oldSize));
    } else {
        m_sizeValue->setText(newSize);
    }

    const int du = m_dimensionsUnit;
    const QString sym = lengthUnitSymbol(du);
    const int dd = lengthUnitDecimals(du);
    m_dimensionsValue->setText(QStringLiteral("%1 %2  ×  %3 %4")
                               .arg(formatNumber(fromPixels(w, du, ppi, m_origWidth), dd), sym,
                                    formatNumber(fromPixels(h, du, ppi, m_origHeight), dd), sym));

    m_updating = false;
}

void DlgImageSize::markCustom()
{
    const bool original = desiredWidth() == m_origWidth && desiredHeight() == m_origHeight
            && qAbs(m_ppi - m_origPpi) < 0.0005;
    m_fitTo->setCurrentIndex(original ? 0 : m_fitTo->count() - 1);
}

void DlgImageSize::slotWidthEdited()
{
    if (m_updating) return;
    double v = 0;
    if (!parseNumber(m_widthEdit->text(), &v) || v <= 0) return;

    if (m_resample->isChecked()) {
        m_widthPx = qBound(1.0, toPixels(v, m_unit, m_ppi, m_origWidth), double(maxImagePixelSize));
        if (m_link->isChecked()) {
            m_heightPx = qMax(1.0, m_widthPx * m_origHeight / m_origWidth);
        }
    } else if (isPhysicalUnit(m_unit)) {
        // pixels stay; the resolution follows the print size
        m_ppi = m_origWidth / (v * inchesPerUnit(m_unit));
    }
    refreshFields(m_widthEdit);
    markCustom();
}

void DlgImageSize::slotHeightEdited()
{
    if (m_updating) return;
    double v = 0;
    if (!parseNumber(m_heightEdit->text(), &v) || v <= 0) return;

    if (m_resample->isChecked()) {
        m_heightPx = qBound(1.0, toPixels(v, m_unit, m_ppi, m_origHeight), double(maxImagePixelSize));
        if (m_link->isChecked()) {
            m_widthPx = qMax(1.0, m_heightPx * m_origWidth / m_origHeight);
        }
    } else if (isPhysicalUnit(m_unit)) {
        m_ppi = m_origHeight / (v * inchesPerUnit(m_unit));
    }
    refreshFields(m_heightEdit);
    markCustom();
}

void DlgImageSize::slotResolutionEdited()
{
    if (m_updating) return;
    double v = 0;
    if (!parseNumber(m_resolutionEdit->text(), &v) || v <= 0) return;
    const double newPpi = m_resolutionUnit->currentIndex() == 1 ? v * 2.54 : v;

    if (m_resample->isChecked() && isPhysicalUnit(m_unit)) {
        // keep the print size, so the pixel count follows the resolution
        m_widthPx = qBound(1.0, m_widthPx / m_ppi * newPpi, double(maxImagePixelSize));
        m_heightPx = qBound(1.0, m_heightPx / m_ppi * newPpi, double(maxImagePixelSize));
    }
    m_ppi = newPpi;
    refreshFields(m_resolutionEdit);
    markCustom();
}

void DlgImageSize::slotUnitChanged(int index)
{
    m_unit = qBound(0, index, int(UnitCount) - 1);
    lastUnit = m_unit;
    m_widthUnit->setCurrentIndex(m_unit);
    m_heightUnit->setCurrentIndex(m_unit);
    slotResampleToggled(m_resample->isChecked()); // field enabling depends on the unit
    refreshFields();
}

void DlgImageSize::slotResolutionUnitChanged(int)
{
    refreshFields();
}

void DlgImageSize::slotResampleToggled(bool on)
{
    lastResampleOn = on;
    m_resampleMethod->setEnabled(on);
    if (!on) {
        // Without resampling the pixels cannot change: back to the original
        // pixel size, proportions locked.
        m_widthPx = m_origWidth;
        m_heightPx = m_origHeight;
        m_link->setChecked(true);
    }
    m_link->setEnabled(on);
    const bool sizeEditable = on || isPhysicalUnit(m_unit);
    m_widthEdit->setEnabled(sizeEditable);
    m_heightEdit->setEnabled(sizeEditable);
    if (!m_updating) {
        refreshFields();
        markCustom();
    }
}

void DlgImageSize::slotLinkToggled(bool on)
{
    if (on && m_resample->isChecked()) {
        m_heightPx = qMax(1.0, m_widthPx * m_origHeight / m_origWidth);
        refreshFields();
        markCustom();
    }
}

void DlgImageSize::slotFitToActivated(int index)
{
    if (index == 0) { // Original Size
        m_widthPx = m_origWidth;
        m_heightPx = m_origHeight;
        m_ppi = m_origPpi;
        refreshFields();
        return;
    }
    const QVariant data = m_fitTo->itemData(index);
    if (!data.isValid()) { // "Custom" just labels the current values
        markCustom();
        return;
    }
    const FitPreset preset = m_presets.value(data.toInt());

    double boxW = toPixels(preset.width, preset.unit, preset.ppi, m_origWidth);
    double boxH = toPixels(preset.height, preset.unit, preset.ppi, m_origHeight);
    // match the box to the image's orientation, then fit inside it keeping proportions
    if ((m_origWidth > m_origHeight) != (boxW > boxH)) {
        qSwap(boxW, boxH);
    }
    const double scale = qMin(boxW / m_origWidth, boxH / m_origHeight);

    if (!m_resample->isChecked()) {
        m_resample->setChecked(true); // a preset changes the pixel count
    }
    m_link->setChecked(true);
    m_ppi = preset.ppi;
    m_widthPx = qMax(1.0, m_origWidth * scale);
    m_heightPx = qMax(1.0, m_origHeight * scale);
    refreshFields();
    m_fitTo->setCurrentIndex(index);
}

void DlgImageSize::slotDimensionsUnitTriggered()
{
    QAction *a = qobject_cast<QAction*>(sender());
    if (!a) return;
    m_dimensionsUnit = a->data().toInt();
    refreshFields();
}

qint32 DlgImageSize::desiredWidth() const
{
    return qMax(1, qRound(m_widthPx));
}

qint32 DlgImageSize::desiredHeight() const
{
    return qMax(1, qRound(m_heightPx));
}

double DlgImageSize::desiredResolution() const
{
    // back to KisImage's pixels per point
    return m_ppi / 72.0;
}

QString DlgImageSize::resampleFilterId() const
{
    const QString id = m_resampleMethod->currentData().toString();
    lastResampleFilterId = id;
    return id;
}
