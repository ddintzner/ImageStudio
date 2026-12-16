/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisNewDocumentDialog.h"

#include <QApplication>
#include <QButtonGroup>
#include <QClipboard>
#include <QColorDialog>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QPushButton>
#include <QRegularExpression>
#include <QTabBar>
#include <QToolButton>
#include <QVBoxLayout>

#include <kconfiggroup.h>
#include <klocalizedstring.h>
#include <ksharedconfig.h>

namespace
{
enum Category { Recent, Saved, Photo, Print, Art, Web, Mobile, Film };

const char CONFIG_GROUP[] = "NewDocumentDialog";
const char RECENT_KEY[] = "recentPresets";
const char SAVED_KEY[] = "savedPresets";
const int MAX_RECENT = 12;
const int CARD_ICON = 64;

using P = KisNewDocumentDialog::Preset;
using U = KisNewDocumentDialog::Unit;

P preset(const QString &name, double w, double h, U unit, double res)
{
    P p;
    p.name = name;
    p.width = w;
    p.height = h;
    p.unit = unit;
    p.resolution = res;
    return p;
}

QString unitSuffix(U unit)
{
    switch (unit) {
    case KisNewDocumentDialog::Pixels: return i18nc("unit abbreviation", "px");
    case KisNewDocumentDialog::Inches: return i18nc("unit abbreviation", "in");
    case KisNewDocumentDialog::Centimeters: return i18nc("unit abbreviation", "cm");
    case KisNewDocumentDialog::Millimeters: return i18nc("unit abbreviation", "mm");
    case KisNewDocumentDialog::Points: return i18nc("unit abbreviation", "pt");
    case KisNewDocumentDialog::Picas: return i18nc("unit abbreviation", "pc");
    }
    return QString();
}

QString formatNumber(double v)
{
    if (v == qRound(v)) {
        return QString::number(qRound(v));
    }
    // two decimals at most, without trailing zeros: 8.5, 6.63
    return QString::number(v, 'f', 2).remove(QRegularExpression("0+$"));
}

/// A page outline in the preset's proportions, for the preset cards.
QIcon cardIcon(double w, double h, const QColor &ink, const QColor &paper)
{
    QIcon icon;
    for (int scale = 1; scale <= 2; ++scale) {
        QPixmap pm(CARD_ICON * scale, CARD_ICON * scale);
        pm.setDevicePixelRatio(scale);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing, true);
        const qreal maxSide = CARD_ICON - 12;
        qreal pw = maxSide, ph = maxSide;
        if (w > 0 && h > 0) {
            if (w >= h) ph = qMax<qreal>(10, maxSide * h / w);
            else pw = qMax<qreal>(10, maxSide * w / h);
        }
        const QRectF r((CARD_ICON - pw) / 2.0, (CARD_ICON - ph) / 2.0, pw, ph);
        p.setPen(QPen(ink, 1.5));
        p.setBrush(paper);
        p.drawRect(r);
        p.end();
        icon.addPixmap(pm);
    }
    return icon;
}

QJsonObject toJson(const P &p)
{
    QJsonObject o;
    o["name"] = p.name;
    o["w"] = p.width;
    o["h"] = p.height;
    o["unit"] = int(p.unit);
    o["res"] = p.resolution;
    o["mode"] = int(p.mode);
    o["depth"] = int(p.depth);
    o["bg"] = int(p.background);
    return o;
}

P fromJson(const QJsonObject &o)
{
    P p;
    p.name = o["name"].toString();
    p.width = o["w"].toDouble();
    p.height = o["h"].toDouble();
    p.unit = U(qBound(0, o["unit"].toInt(), 5));
    p.resolution = o["res"].toDouble(72);
    p.mode = KisNewDocumentDialog::ColorMode(qBound(0, o["mode"].toInt(1), 3));
    p.depth = KisNewDocumentDialog::BitDepth(qBound(0, o["depth"].toInt(), 2));
    p.background = KisNewDocumentDialog::Background(qBound(0, o["bg"].toInt(), 4));
    return p;
}
}

KisNewDocumentDialog::KisNewDocumentDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(i18nc("@title:window", "New Document"));
    setModal(true);
    m_defaults = preset(i18n("Default Size"), 1920, 1080, Pixels, 72);
    buildUi();
    m_categories->setCurrentIndex(Recent);
    slotCategoryChanged(Recent);
    applyPreset(m_defaults);
    resize(980, 600);
}

KisNewDocumentDialog::~KisNewDocumentDialog()
{
}

void KisNewDocumentDialog::buildUi()
{
    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 12);
    root->setSpacing(0);

    // ---- preset categories -------------------------------------------------
    m_categories = new QTabBar(this);
    m_categories->setExpanding(false);
    m_categories->setDrawBase(true);
    for (const QString &title : {i18nc("new document presets", "Recent"),
                                 i18nc("new document presets", "Saved"),
                                 i18nc("new document presets", "Photo"),
                                 i18nc("new document presets", "Print"),
                                 i18nc("new document presets", "Art && Illustration"),
                                 i18nc("new document presets", "Web"),
                                 i18nc("new document presets", "Mobile"),
                                 i18nc("new document presets", "Film && Video")}) {
        m_categories->addTab(title);
    }
    connect(m_categories, SIGNAL(currentChanged(int)), SLOT(slotCategoryChanged(int)));
    QHBoxLayout *tabRow = new QHBoxLayout();
    tabRow->setContentsMargins(16, 10, 16, 0);
    tabRow->addWidget(m_categories);
    tabRow->addStretch(1);
    root->addLayout(tabRow);

    QHBoxLayout *body = new QHBoxLayout();
    body->setContentsMargins(16, 12, 16, 0);
    body->setSpacing(16);
    root->addLayout(body, 1);

    // ---- preset grid ---------------------------------------------------------
    QVBoxLayout *left = new QVBoxLayout();
    left->setSpacing(6);
    m_gridTitle = new QLabel(this);
    QFont titleFont = m_gridTitle->font();
    titleFont.setBold(true);
    titleFont.setCapitalization(QFont::AllUppercase);
    titleFont.setPointSizeF(titleFont.pointSizeF() * 0.9);
    m_gridTitle->setFont(titleFont);
    left->addWidget(m_gridTitle);

    m_grid = new QListWidget(this);
    m_grid->setViewMode(QListView::IconMode);
    m_grid->setResizeMode(QListView::Adjust);
    m_grid->setMovement(QListView::Static);
    m_grid->setIconSize(QSize(CARD_ICON, CARD_ICON));
    m_grid->setGridSize(QSize(170, 128));
    m_grid->setSpacing(8);
    m_grid->setWordWrap(true);
    m_grid->setFrameShape(QFrame::NoFrame);
    connect(m_grid, SIGNAL(itemClicked(QListWidgetItem*)), SLOT(slotPresetClicked(QListWidgetItem*)));
    connect(m_grid, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item) {
        slotPresetClicked(item);
        slotCreate();
    });
    left->addWidget(m_grid, 1);

    QHBoxLayout *templatesRow = new QHBoxLayout();
    QPushButton *moreTemplates = new QPushButton(i18n("Templates and Clipboard..."), this);
    moreTemplates->setToolTip(i18n("Start from a document template, or from the image on the clipboard"));
    moreTemplates->setFlat(true);
    connect(moreTemplates, &QPushButton::clicked, this, [this]() {
        reject();
        Q_EMIT moreTemplatesRequested();
    });
    templatesRow->addWidget(moreTemplates);
    templatesRow->addStretch(1);
    left->addLayout(templatesRow);
    body->addLayout(left, 1);

    // ---- preset details --------------------------------------------------------
    QFrame *details = new QFrame(this);
    details->setFrameShape(QFrame::StyledPanel);
    details->setMinimumWidth(300);
    details->setMaximumWidth(340);
    QVBoxLayout *dv = new QVBoxLayout(details);
    dv->setContentsMargins(14, 12, 14, 12);
    dv->setSpacing(8);

    QLabel *detailsTitle = new QLabel(i18n("Preset Details"), details);
    detailsTitle->setFont(titleFont);
    dv->addWidget(detailsTitle);

    QHBoxLayout *nameRow = new QHBoxLayout();
    m_name = new QLineEdit(i18n("Untitled-1"), details);
    QFont nameFont = m_name->font();
    nameFont.setPointSizeF(nameFont.pointSizeF() * 1.25);
    m_name->setFont(nameFont);
    nameRow->addWidget(m_name, 1);
    QToolButton *save = new QToolButton(details);
    save->setText(QStringLiteral("⤓")); // downwards arrow to bar
    save->setToolTip(i18n("Save document preset"));
    save->setAutoRaise(true);
    connect(save, SIGNAL(clicked()), SLOT(slotSavePreset()));
    nameRow->addWidget(save);
    dv->addLayout(nameRow);

    auto caption = [details](const QString &text) {
        QLabel *l = new QLabel(text, details);
        QFont f = l->font();
        f.setPointSizeF(f.pointSizeF() * 0.9);
        l->setFont(f);
        return l;
    };
    auto spin = [details](int decimals, double max) {
        QDoubleSpinBox *s = new QDoubleSpinBox(details);
        s->setDecimals(decimals);
        s->setRange(0.01, max);
        s->setButtonSymbols(QAbstractSpinBox::NoButtons);
        s->setKeyboardTracking(false);
        return s;
    };

    QGridLayout *g = new QGridLayout();
    g->setHorizontalSpacing(8);
    g->setVerticalSpacing(4);
    int row = 0;

    g->addWidget(caption(i18n("Width")), row++, 0, 1, 2);
    m_width = spin(2, 300000);
    m_unit = new QComboBox(details);
    m_unit->addItems({i18n("Pixels"), i18n("Inches"), i18n("Centimeters"), i18n("Millimeters"),
                      i18n("Points"), i18n("Picas")});
    g->addWidget(m_width, row, 0);
    g->addWidget(m_unit, row++, 1);

    g->addWidget(caption(i18n("Height")), row, 0);
    g->addWidget(caption(i18n("Orientation")), row++, 1);
    m_height = spin(2, 300000);
    g->addWidget(m_height, row, 0);
    QHBoxLayout *orient = new QHBoxLayout();
    orient->setSpacing(2);
    m_portrait = new QToolButton(details);
    m_landscape = new QToolButton(details);
    m_portrait->setToolTip(i18n("Portrait"));
    m_landscape->setToolTip(i18n("Landscape"));
    m_orientation = new QButtonGroup(this);
    m_orientation->addButton(m_portrait, 0);
    m_orientation->addButton(m_landscape, 1);
    for (QToolButton *b : {m_portrait, m_landscape}) {
        b->setCheckable(true);
        b->setAutoRaise(true);
        b->setIconSize(QSize(18, 18));
        orient->addWidget(b);
    }
    {
        const QColor ink = palette().color(QPalette::WindowText);
        auto pageIcon = [ink](bool portrait) {
            QIcon icon;
            for (int scale = 1; scale <= 2; ++scale) {
                QPixmap pm(18 * scale, 18 * scale);
                pm.setDevicePixelRatio(scale);
                pm.fill(Qt::transparent);
                QPainter p(&pm);
                p.setPen(QPen(ink, 1.4));
                p.drawRect(portrait ? QRectF(4.5, 1.5, 9, 15) : QRectF(1.5, 4.5, 15, 9));
                p.end();
                icon.addPixmap(pm);
            }
            return icon;
        };
        m_portrait->setIcon(pageIcon(true));
        m_landscape->setIcon(pageIcon(false));
    }
    orient->addStretch(1);
    g->addLayout(orient, row++, 1);

    g->addWidget(caption(i18n("Resolution")), row++, 0, 1, 2);
    m_resolution = spin(2, 100000);
    m_resolutionUnit = new QComboBox(details);
    m_resolutionUnit->addItems({i18n("Pixels/Inch"), i18n("Pixels/Centimeter")});
    g->addWidget(m_resolution, row, 0);
    g->addWidget(m_resolutionUnit, row++, 1);

    g->addWidget(caption(i18n("Color Mode")), row++, 0, 1, 2);
    m_colorMode = new QComboBox(details);
    m_colorMode->addItems({i18n("Grayscale"), i18n("RGB Color"), i18n("CMYK Color"), i18n("Lab Color")});
    m_bitDepth = new QComboBox(details);
    m_bitDepth->addItems({i18n("8 bit"), i18n("16 bit"), i18n("32 bit")});
    g->addWidget(m_colorMode, row, 0);
    g->addWidget(m_bitDepth, row++, 1);

    g->addWidget(caption(i18n("Background Contents")), row++, 0, 1, 2);
    m_background = new QComboBox(details);
    m_background->addItems({i18n("White"), i18n("Black"), i18n("Background Color"), i18n("Transparent"),
                            i18n("Custom...")});
    g->addWidget(m_background, row++, 0, 1, 2);
    g->setColumnStretch(0, 3);
    g->setColumnStretch(1, 2);
    dv->addLayout(g);

    m_advancedToggle = new QToolButton(details);
    m_advancedToggle->setText(i18n("Advanced Options"));
    m_advancedToggle->setCheckable(true);
    m_advancedToggle->setAutoRaise(true);
    m_advancedToggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_advancedToggle->setArrowType(Qt::RightArrow);
    connect(m_advancedToggle, SIGNAL(toggled(bool)), SLOT(slotToggleAdvanced(bool)));
    dv->addWidget(m_advancedToggle);

    m_advanced = new QWidget(details);
    QFormLayout *adv = new QFormLayout(m_advanced);
    adv->setContentsMargins(0, 0, 0, 0);
    m_profile = new QComboBox(m_advanced);
    m_profile->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_profile->setMinimumContentsLength(16);
    m_pixelAspect = new QComboBox(m_advanced);
    m_pixelAspect->addItem(i18n("Square Pixels"));
    adv->addRow(caption(i18n("Color Profile")), m_profile);
    adv->addRow(caption(i18n("Pixel Aspect Ratio")), m_pixelAspect);
    m_advanced->hide();
    dv->addWidget(m_advanced);

    m_summary = new QLabel(details);
    m_summary->setEnabled(false);
    dv->addWidget(m_summary);
    dv->addStretch(1);

    QHBoxLayout *buttons = new QHBoxLayout();
    QPushButton *close = new QPushButton(i18n("Close"), details);
    QPushButton *create = new QPushButton(i18n("Create"), details);
    create->setDefault(true);
    create->setAutoDefault(true);
    connect(close, SIGNAL(clicked()), SLOT(reject()));
    connect(create, SIGNAL(clicked()), SLOT(slotCreate()));
    buttons->addStretch(1);
    buttons->addWidget(close);
    buttons->addWidget(create);
    dv->addLayout(buttons);

    body->addWidget(details);

    connect(m_unit, SIGNAL(currentIndexChanged(int)), SLOT(slotUnitChanged(int)));
    connect(m_resolutionUnit, SIGNAL(currentIndexChanged(int)), SLOT(slotResolutionUnitChanged(int)));
    connect(m_width, SIGNAL(valueChanged(double)), SLOT(slotSizeEdited()));
    connect(m_height, SIGNAL(valueChanged(double)), SLOT(slotSizeEdited()));
    connect(m_resolution, SIGNAL(valueChanged(double)), SLOT(slotSizeEdited()));
    connect(m_orientation, SIGNAL(idClicked(int)), SLOT(slotOrientationClicked(int)));
    connect(m_colorMode, SIGNAL(currentIndexChanged(int)), SLOT(slotColorModeChanged()));
    connect(m_bitDepth, SIGNAL(currentIndexChanged(int)), SLOT(slotColorModeChanged()));
    connect(m_background, SIGNAL(activated(int)), SLOT(slotBackgroundChanged(int)));
}

QList<KisNewDocumentDialog::Preset> KisNewDocumentDialog::presetsFor(int category) const
{
    QList<Preset> list;
    switch (category) {
    case Recent: {
        list = loadPresetList(RECENT_KEY);
        bool hasDefault = false;
        for (const Preset &p : list) {
            if (p.name == m_defaults.name) hasDefault = true;
        }
        if (!hasDefault) list.append(m_defaults);
        const QImage clip = QApplication::clipboard()->image();
        if (!clip.isNull()) {
            Preset p = preset(i18n("Clipboard"), clip.width(), clip.height(), Pixels, 72);
            list.prepend(p);
        }
        break;
    }
    case Saved:
        list = loadPresetList(SAVED_KEY);
        break;
    case Photo:
        list << preset(i18n("Landscape, 6 x 4"), 6, 4, Inches, 300)
             << preset(i18n("Portrait, 4 x 6"), 4, 6, Inches, 300)
             << preset(i18n("Landscape, 7 x 5"), 7, 5, Inches, 300)
             << preset(i18n("Portrait, 5 x 7"), 5, 7, Inches, 300)
             << preset(i18n("Landscape, 10 x 8"), 10, 8, Inches, 300)
             << preset(i18n("Portrait, 8 x 10"), 8, 10, Inches, 300)
             << preset(i18n("Square, 5 x 5"), 5, 5, Inches, 300);
        break;
    case Print:
        list << preset(i18n("Letter"), 8.5, 11, Inches, 300)
             << preset(i18n("Legal"), 8.5, 14, Inches, 300)
             << preset(i18n("Tabloid"), 11, 17, Inches, 300)
             << preset(i18n("A4"), 210, 297, Millimeters, 300)
             << preset(i18n("A3"), 297, 420, Millimeters, 300)
             << preset(i18n("A5"), 148, 210, Millimeters, 300)
             << preset(i18n("B5"), 176, 250, Millimeters, 300);
        break;
    case Art:
        list << preset(i18n("Default Size"), 1920, 1080, Pixels, 72)
             << preset(i18n("Poster, 18 x 24"), 18, 24, Inches, 300)
             << preset(i18n("Postcard, 6 x 4"), 6, 4, Inches, 300)
             << preset(i18n("Square, 4000 px"), 4000, 4000, Pixels, 300)
             << preset(i18n("Comic Page"), 6.625, 10.25, Inches, 300);
        break;
    case Web:
        list << preset(i18n("Web Most Common"), 1366, 768, Pixels, 72)
             << preset(i18n("Web Large"), 1920, 1080, Pixels, 72)
             << preset(i18n("Web Medium"), 1440, 900, Pixels, 72)
             << preset(i18n("Web Small"), 1280, 800, Pixels, 72)
             << preset(i18n("Web Minimum"), 1024, 768, Pixels, 72);
        break;
    case Mobile:
        list << preset(i18n("Phone, Large"), 1290, 2796, Pixels, 72)
             << preset(i18n("Phone"), 1170, 2532, Pixels, 72)
             << preset(i18n("Phone, Small"), 750, 1334, Pixels, 72)
             << preset(i18n("Tablet, Large"), 2048, 2732, Pixels, 72)
             << preset(i18n("Tablet"), 1536, 2048, Pixels, 72)
             << preset(i18n("Watch"), 368, 448, Pixels, 72);
        break;
    case Film:
        list << preset(i18n("HDTV 1080p"), 1920, 1080, Pixels, 72)
             << preset(i18n("HDTV 720p"), 1280, 720, Pixels, 72)
             << preset(i18n("UHD 4K"), 3840, 2160, Pixels, 72)
             << preset(i18n("Cinema 4K"), 4096, 2160, Pixels, 72)
             << preset(i18n("SD NTSC"), 720, 480, Pixels, 72)
             << preset(i18n("SD PAL"), 720, 576, Pixels, 72);
        break;
    }
    return list;
}

void KisNewDocumentDialog::slotCategoryChanged(int index)
{
    static const QStringList titles = {
        i18n("Recent Items"), i18n("Saved Presets"), i18n("Blank Document Presets"),
        i18n("Blank Document Presets"), i18n("Blank Document Presets"), i18n("Blank Document Presets"),
        i18n("Blank Document Presets"), i18n("Blank Document Presets")};
    m_gridTitle->setText(titles.value(index));
    m_shownPresets = presetsFor(index);
    fillPresetGrid();
}

void KisNewDocumentDialog::fillPresetGrid()
{
    m_grid->clear();
    const QColor ink = palette().color(QPalette::WindowText);
    const QColor paper = palette().color(QPalette::Base);
    for (int i = 0; i < m_shownPresets.size(); ++i) {
        const Preset &p = m_shownPresets[i];
        const QString size = QString("%1 x %2 %3").arg(formatNumber(p.width), formatNumber(p.height), unitSuffix(p.unit));
        const double wpx = toPixels(p.width, p.unit, p.resolution);
        const double hpx = toPixels(p.height, p.unit, p.resolution);
        QListWidgetItem *item = new QListWidgetItem(cardIcon(wpx, hpx, ink, paper), p.name + QLatin1Char('\n') + size, m_grid);
        item->setData(Qt::UserRole, i);
        item->setToolTip(QString("%1\n%2 @ %3 ppi").arg(p.name, size, formatNumber(p.resolution)));
        item->setTextAlignment(Qt::AlignHCenter | Qt::AlignTop);
    }
    if (m_shownPresets.isEmpty() && m_categories->currentIndex() == Saved) {
        QListWidgetItem *item = new QListWidgetItem(i18n("Save your own presets with the button\nnext to the document name."), m_grid);
        item->setFlags(Qt::NoItemFlags);
    }
}

void KisNewDocumentDialog::slotPresetClicked(QListWidgetItem *item)
{
    if (!item) return;
    const int i = item->data(Qt::UserRole).toInt();
    if (i < 0 || i >= m_shownPresets.size() || !(item->flags() & Qt::ItemIsEnabled)) return;
    applyPreset(m_shownPresets[i]);
}

void KisNewDocumentDialog::setDefaults(const Preset &preset)
{
    m_defaults = preset;
    slotCategoryChanged(m_categories->currentIndex());
    applyPreset(preset);
}

void KisNewDocumentDialog::applyPreset(const Preset &p)
{
    QSignalBlocker b1(m_unit), b2(m_width), b3(m_height), b4(m_resolution), b5(m_resolutionUnit),
                   b6(m_colorMode), b7(m_bitDepth), b8(m_background);
    m_currentUnit = p.unit;
    m_unit->setCurrentIndex(int(p.unit));
    m_width->setDecimals(p.unit == Pixels ? 0 : 2);
    m_height->setDecimals(p.unit == Pixels ? 0 : 2);
    m_width->setValue(p.width);
    m_height->setValue(p.height);
    m_resolutionUnit->setCurrentIndex(PixelsPerInch);
    m_resolution->setValue(p.resolution);
    m_colorMode->setCurrentIndex(int(p.mode));
    m_bitDepth->setCurrentIndex(int(p.depth));
    m_background->setCurrentIndex(int(p.background));
    updateProfiles();
    updateOrientationButtons();
    updateSummary();
}

double KisNewDocumentDialog::toPixels(double value, Unit unit, double ppi)
{
    switch (unit) {
    case Pixels: return value;
    case Inches: return value * ppi;
    case Centimeters: return value * ppi / 2.54;
    case Millimeters: return value * ppi / 25.4;
    case Points: return value * ppi / 72.0;
    case Picas: return value * ppi / 6.0;
    }
    return value;
}

double KisNewDocumentDialog::fromPixels(double px, Unit unit, double ppi)
{
    const double one = toPixels(1.0, unit, ppi);
    return one > 0 ? px / one : px;
}

double KisNewDocumentDialog::ppi() const
{
    const double v = m_resolution->value();
    return m_resolutionUnit->currentIndex() == PixelsPerCentimeter ? v * 2.54 : v;
}

void KisNewDocumentDialog::slotUnitChanged(int index)
{
    const Unit newUnit = Unit(index);
    const double wpx = toPixels(m_width->value(), m_currentUnit, ppi());
    const double hpx = toPixels(m_height->value(), m_currentUnit, ppi());
    m_currentUnit = newUnit;
    QSignalBlocker b1(m_width), b2(m_height);
    m_width->setDecimals(newUnit == Pixels ? 0 : 2);
    m_height->setDecimals(newUnit == Pixels ? 0 : 2);
    m_width->setValue(fromPixels(wpx, newUnit, ppi()));
    m_height->setValue(fromPixels(hpx, newUnit, ppi()));
    updateSummary();
}

void KisNewDocumentDialog::slotResolutionUnitChanged(int index)
{
    // keep the same resolution, shown in the other unit
    QSignalBlocker b(m_resolution);
    const double v = m_resolution->value();
    m_resolution->setValue(index == PixelsPerCentimeter ? v / 2.54 : v * 2.54);
    updateSummary();
}

void KisNewDocumentDialog::slotSizeEdited()
{
    updateOrientationButtons();
    updateSummary();
}

void KisNewDocumentDialog::updateOrientationButtons()
{
    const bool portrait = m_height->value() > m_width->value();
    QSignalBlocker b(m_orientation);
    m_portrait->setChecked(portrait);
    m_landscape->setChecked(!portrait);
}

void KisNewDocumentDialog::slotOrientationClicked(int id)
{
    const bool wantPortrait = id == 0;
    const bool isPortrait = m_height->value() > m_width->value();
    if (wantPortrait != isPortrait) {
        const double w = m_width->value();
        QSignalBlocker b1(m_width), b2(m_height);
        m_width->setValue(m_height->value());
        m_height->setValue(w);
    }
    updateOrientationButtons();
    updateSummary();
}

void KisNewDocumentDialog::slotColorModeChanged()
{
    updateProfiles();
    updateSummary();
}

void KisNewDocumentDialog::setProfileProvider(ProfileProvider provider)
{
    m_profileProvider = provider;
    updateProfiles();
}

void KisNewDocumentDialog::updateProfiles()
{
    if (!m_profile) return;
    const QString previous = m_profile->currentText();
    m_profile->clear();
    if (!m_profileProvider) {
        m_profile->addItem(i18n("Working profile"));
        return;
    }
    const auto profiles = m_profileProvider(ColorMode(m_colorMode->currentIndex()), BitDepth(m_bitDepth->currentIndex()));
    m_profile->addItems(profiles.first);
    int index = m_profile->findText(previous);
    if (index < 0) index = m_profile->findText(profiles.second);
    m_profile->setCurrentIndex(qMax(0, index));
}

void KisNewDocumentDialog::setCurrentBackgroundColor(const QColor &color)
{
    m_toolboxBackground = color;
}

void KisNewDocumentDialog::slotBackgroundChanged(int index)
{
    if (index == Custom) {
        const QColor c = QColorDialog::getColor(m_customBackground, this, i18n("Background Contents"));
        if (c.isValid()) {
            m_customBackground = c;
        }
    }
    updateSummary();
}

void KisNewDocumentDialog::slotToggleAdvanced(bool open)
{
    m_advanced->setVisible(open);
    m_advancedToggle->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
}

void KisNewDocumentDialog::updateSummary()
{
    const Spec s = spec();
    const double megabytes = double(s.widthPx) * s.heightPx
        * (s.mode == Grayscale ? 2 : s.mode == CMYKColor ? 5 : 4)
        * (s.depth == Depth8 ? 1 : s.depth == Depth16 ? 2 : 4) / (1024.0 * 1024.0);
    m_summary->setText(i18n("%1 x %2 pixels, %3 MB", s.widthPx, s.heightPx, QString::number(megabytes, 'f', 1)));
}

KisNewDocumentDialog::Spec KisNewDocumentDialog::spec() const
{
    Spec s;
    s.name = m_name->text().trimmed();
    if (s.name.isEmpty()) s.name = i18n("Untitled-1");
    s.ppi = ppi();
    s.widthPx = qMax(1, qRound(toPixels(m_width->value(), m_currentUnit, s.ppi)));
    s.heightPx = qMax(1, qRound(toPixels(m_height->value(), m_currentUnit, s.ppi)));
    s.mode = ColorMode(m_colorMode->currentIndex());
    s.depth = BitDepth(m_bitDepth->currentIndex());
    s.profile = m_profileProvider ? m_profile->currentText() : QString();
    s.background = Background(m_background->currentIndex());
    switch (s.background) {
    case White: s.backgroundColor = Qt::white; break;
    case Black: s.backgroundColor = Qt::black; break;
    case BackgroundColor: s.backgroundColor = m_toolboxBackground; break;
    case Transparent: s.backgroundColor = QColor(0, 0, 0, 0); break;
    case Custom: s.backgroundColor = m_customBackground; break;
    }
    return s;
}

KisNewDocumentDialog::Preset KisNewDocumentDialog::currentAsPreset() const
{
    Preset p;
    p.name = m_name->text().trimmed();
    p.width = m_width->value();
    p.height = m_height->value();
    p.unit = m_currentUnit;
    p.resolution = ppi();
    p.mode = ColorMode(m_colorMode->currentIndex());
    p.depth = BitDepth(m_bitDepth->currentIndex());
    p.background = Background(m_background->currentIndex() == Custom ? White : m_background->currentIndex());
    return p;
}

QList<KisNewDocumentDialog::Preset> KisNewDocumentDialog::loadPresetList(const QString &key) const
{
    KConfigGroup cfg = KSharedConfig::openConfig()->group(CONFIG_GROUP);
    const QJsonArray array = QJsonDocument::fromJson(cfg.readEntry(key.toLatin1().constData(), QString()).toUtf8()).array();
    QList<Preset> list;
    for (const QJsonValue &v : array) {
        list << fromJson(v.toObject());
    }
    return list;
}

void KisNewDocumentDialog::savePresetList(const QString &key, const QList<Preset> &presets) const
{
    QJsonArray array;
    for (const Preset &p : presets) {
        array.append(toJson(p));
    }
    KConfigGroup cfg = KSharedConfig::openConfig()->group(CONFIG_GROUP);
    cfg.writeEntry(key.toLatin1().constData(), QString::fromUtf8(QJsonDocument(array).toJson(QJsonDocument::Compact)));
}

void KisNewDocumentDialog::rememberRecent(const Preset &preset)
{
    QList<Preset> list = loadPresetList(RECENT_KEY);
    for (int i = list.size() - 1; i >= 0; --i) {
        const Preset &p = list[i];
        if (p.width == preset.width && p.height == preset.height && p.unit == preset.unit
            && p.resolution == preset.resolution && p.mode == preset.mode && p.depth == preset.depth) {
            list.removeAt(i);
        }
    }
    list.prepend(preset);
    while (list.size() > MAX_RECENT) list.removeLast();
    savePresetList(RECENT_KEY, list);
}

void KisNewDocumentDialog::slotSavePreset()
{
    Preset p = currentAsPreset();
    if (p.name.isEmpty()) p.name = i18n("Preset");
    QList<Preset> list = loadPresetList(SAVED_KEY);
    for (int i = list.size() - 1; i >= 0; --i) {
        if (list[i].name == p.name) list.removeAt(i);
    }
    list.append(p);
    savePresetList(SAVED_KEY, list);
    m_categories->setCurrentIndex(Saved);
}

void KisNewDocumentDialog::slotCreate()
{
    Preset p = currentAsPreset();
    rememberRecent(p);
    accept();
}
