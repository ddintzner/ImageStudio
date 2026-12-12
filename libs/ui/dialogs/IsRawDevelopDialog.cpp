/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "IsRawDevelopDialog.h"
#include "IsRawDevelopWidgets.h"

#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QScreen>
#include <QScrollArea>
#include <QShortcut>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QTextStream>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QtConcurrent>

#include <atomic>
#include <cstring>
#include <mutex>
#include <cmath>
#include <thread>

#include <KoColorConversionTransformation.h>
#include <KoColorModelStandardIds.h>
#include <KoColorSpace.h>
#include <KoColorSpaceRegistry.h>
#include <kconfiggroup.h>
#include <klocalizedstring.h>
#include <ksharedconfig.h>
#include <kis_paint_device.h>
#include <kis_properties_configuration.h>

using namespace IsDevelop;

namespace {

const char kStyle[] =
    "QDialog{background:#3c3c3c;}"
    "QWidget{color:#d6d6d6;font-size:12px;}"
    "QLabel[role='head']{font-weight:600;color:#e6e6e6;}"
    "QFrame[role='sep']{background:#2f2f2f;max-height:1px;min-height:1px;}"
    "QToolButton{background:transparent;border:none;border-radius:3px;padding:3px;}"
    "QToolButton:hover{background:#4a4a4a;}"
    "QToolButton:checked{background:#262626;}"
    "QToolButton:disabled{color:#777;}"
    "QComboBox{background:#2e2e2e;border:1px solid #262626;padding:2px 6px;min-height:18px;}"
    "QComboBox QAbstractItemView{background:#2e2e2e;selection-background-color:#3f5f8f;}"
    "QPushButton{background:#4a4a4a;border:1px solid #2a2a2a;border-radius:2px;padding:5px 14px;min-width:70px;}"
    "QPushButton:hover{background:#555;}"
    "QPushButton[role='default']{background:#3f5f8f;border-color:#6d8fbf;color:white;}"
    "QPushButton[role='link']{background:transparent;border:none;color:#7fb0ff;min-width:0;padding:2px 6px;}"
    "QPushButton[role='link']:disabled{color:#777;}"
    "QPushButton[role='seg']{min-width:0;padding:3px 8px;background:#3c3c3c;border:1px solid #262626;border-radius:0;}"
    "QPushButton[role='seg']:checked{background:#262626;color:white;}"
    "QScrollArea{border:none;background:transparent;}"
    "QListWidget{background:#2e2e2e;border:1px solid #262626;}"
    "QCheckBox,QRadioButton{spacing:6px;}"
    "QCheckBox::indicator{width:12px;height:12px;border:1px solid #8a8a8a;background:#2e2e2e;border-radius:2px;}"
    "QCheckBox::indicator:checked{background:#5b84c4;border-color:#8fb0e0;}"
    "QCheckBox::indicator:disabled{border-color:#555;}"
    "QRadioButton::indicator{width:11px;height:11px;border:1px solid #8a8a8a;background:#2e2e2e;border-radius:6px;}"
    "QRadioButton::indicator:checked{background:qradialgradient(cx:0.5,cy:0.5,radius:0.5,fx:0.5,fy:0.5,stop:0 #e6e6e6,stop:0.45 #e6e6e6,stop:0.55 #2e2e2e,stop:1 #2e2e2e);}";

QFrame *separator()
{
    QFrame *f = new QFrame();
    f->setProperty("role", "sep");
    return f;
}

QLabel *heading(const QString &t)
{
    QLabel *l = new QLabel(t);
    l->setProperty("role", "head");
    return l;
}

QLinearGradient gradient(std::initializer_list<QColor> cols)
{
    QLinearGradient g(0, 0, 1, 0);
    const int n = int(cols.size());
    int i = 0;
    for (const QColor &c : cols) g.setColorAt(n == 1 ? 0 : double(i++) / (n - 1), c);
    return g;
}

QColor hueColor(double h, double s = 0.75, double v = 0.85) { return QColor::fromHsvF(std::fmod(h + 360.0, 360.0) / 360.0, s, v); }

//! area-average of an area of BGRA16 pixels, \p scale <= 1
IsRawDevelopDialog::Pixels scaleArea(const quint16 *bgra, int W, int H, const QRect &r0, double scale)
{
    IsRawDevelopDialog::Pixels out;
    const QRect r = r0.intersected(QRect(0, 0, W, H));
    if (r.isEmpty()) return out;
    out.w = std::max(1, int(std::ceil(r.width() * scale)));
    out.h = std::max(1, int(std::ceil(r.height() * scale)));
    out.bgra.resize(size_t(out.w) * out.h * 4);
    const double inv = 1.0 / scale;
    auto rows = [&](int j0, int j1) {
        for (int j = j0; j < j1; ++j) {
            const int y0 = r.top() + int(j * inv), y1 = std::min(r.bottom() + 1, std::max(y0 + 1, r.top() + int((j + 1) * inv)));
            for (int i = 0; i < out.w; ++i) {
                const int x0 = r.left() + int(i * inv), x1 = std::min(r.right() + 1, std::max(x0 + 1, r.left() + int((i + 1) * inv)));
                quint64 acc[4] = {0, 0, 0, 0};
                int n = 0;
                const int ys = std::max(1, (y1 - y0) / 4), xs = std::max(1, (x1 - x0) / 4);
                for (int y = y0; y < y1; y += ys)
                    for (int x = x0; x < x1; x += xs) {
                        const quint16 *p = bgra + (size_t(y) * W + x) * 4;
                        acc[0] += p[0]; acc[1] += p[1]; acc[2] += p[2]; acc[3] += p[3];
                        ++n;
                    }
                quint16 *o = out.bgra.data() + (size_t(j) * out.w + i) * 4;
                for (int c = 0; c < 4; ++c) o[c] = quint16(acc[c] / std::max(1, n));
            }
        }
    };
    const int threads = std::max(1, int(std::thread::hardware_concurrency()));
    if (out.h < 64 || threads == 1) { rows(0, out.h); return out; }
    std::vector<std::thread> pool;
    const int step = (out.h + threads - 1) / threads;
    for (int t = 0; t < threads; ++t) {
        const int a = t * step, b = std::min(out.h, a + step);
        if (a < b) pool.emplace_back(rows, a, b);
    }
    for (auto &th : pool) th.join();
    return out;
}

SourceView viewOf(const IsRawDevelopDialog::Pixels &p, double ox, double oy)
{
    SourceView v;
    v.w = p.w;
    v.h = p.h;
    v.ox = ox;
    v.oy = oy;
    for (int c = 0; c < 4; ++c) v.ch[c] = p.bgra.data() + c;
    v.pixStep = 4;
    v.rowStride = (long long)p.w * 4;
    return v;
}

struct RenderOut {
    QImage img;
    QImage clip;
    std::array<std::array<int, 256>, 3> hist{};
    std::array<int, 256> lum{};
};

/// renders pixels \p px (at \p scale, top-left at full-size \p origin) into an image of \p outRect (render coordinates)
RenderOut renderJob(const IsRawDevelopDialog::Pixels &px, const QPointF &origin, double scale, const QSize &full,
                    const Analysis &a, const Settings &s, ViewMode mode, const QRect &outRect,
                    bool clipSh, bool clipHi, bool wantHist, const std::function<bool()> &cancelled)
{
    RenderOut r;
    if (outRect.isEmpty()) return r;
    const Prepared p = prepare(s, a);
    const Frame f{double(full.width()), double(full.height()), scale};
    const SourceView src = viewOf(px, origin.x() * scale, origin.y() * scale);
    r.img = QImage(outRect.size(), QImage::Format_RGBA8888);
    const bool wantClip = clipSh || clipHi;
    if (wantClip) {
        r.clip = QImage(outRect.size(), QImage::Format_ARGB32_Premultiplied);
        r.clip.fill(Qt::transparent);
    }
    std::vector<std::array<std::array<int, 256>, 3>> hists;
    std::mutex hm;
    auto sink = [&](int y, const float *row, int n) {
        uchar *o = r.img.scanLine(y - outRect.top());
        QRgb *c = wantClip ? reinterpret_cast<QRgb *>(r.clip.scanLine(y - outRect.top())) : nullptr;
        std::array<std::array<int, 256>, 3> h{};
        for (int x = 0; x < n; ++x) {
            const int R = int(row[x * 4] * 255.f + 0.5f), G = int(row[x * 4 + 1] * 255.f + 0.5f), B = int(row[x * 4 + 2] * 255.f + 0.5f);
            o[x * 4] = uchar(R); o[x * 4 + 1] = uchar(G); o[x * 4 + 2] = uchar(B);
            o[x * 4 + 3] = uchar(row[x * 4 + 3] * 255.f + 0.5f);
            if (wantHist) { ++h[0][size_t(R)]; ++h[1][size_t(G)]; ++h[2][size_t(B)]; }
            if (c) {
                if (clipHi && (R >= 255 || G >= 255 || B >= 255)) c[x] = qRgba(230, 30, 30, 255);
                else if (clipSh && (R <= 0 || G <= 0 || B <= 0)) c[x] = qRgba(40, 90, 255, 255);
            }
        }
        if (wantHist) {
            std::lock_guard<std::mutex> l(hm);
            for (int ch = 0; ch < 3; ++ch)
                for (int i = 0; i < 256; ++i) r.hist[size_t(ch)][size_t(i)] += h[size_t(ch)][size_t(i)];
        }
    };
    render(src, a, p, f, outRect.left(), outRect.top(), outRect.right() + 1, outRect.bottom() + 1, sink, true, mode, cancelled);
    if (wantHist) {
        // luminance histogram for the curve graph
        for (int y = 0; y < r.img.height(); y += 2) {
            const uchar *l = r.img.constScanLine(y);
            for (int x = 0; x < r.img.width(); x += 2) {
                const int L = (l[x * 4] * 54 + l[x * 4 + 1] * 183 + l[x * 4 + 2] * 19) >> 8;
                ++r.lum[size_t(qBound(0, L, 255))];
            }
        }
    }
    return r;
}

QString presetsDir()
{
    const QString d = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/rawdevelop/presets");
    QDir().mkpath(d);
    return d;
}

KConfigGroup configGroup() { return KSharedConfig::openConfig()->group(QStringLiteral("RawDevelop")); }

enum Panel { PBasic, PCurve, PDetail, PHsl, PSplit, PLens, PTransform, PEffects, PCalib, PPresets, PSnapshots, PanelCount };

} // namespace

// ============================================================================ Private

struct IsRawDevelopDialog::Private {
    IsRawDevelopDialog *q = nullptr;
    Mode mode = FilterMode;
    QSize full;
    std::shared_ptr<const Pixels> proxy, draft;
    RegionProvider provider;
    std::shared_ptr<const Analysis> analysis;
    Info info;

    Settings s, before, atOpen, toggleStore;
    bool toggled = false;
    Settings committed;
    std::vector<Settings> undo, redo;
    OpenResult result = Cancelled;
    bool sixteen = true;
    bool syncing = false;

    // widgets
    IsDevView *view = nullptr;
    IsDevHistogram *hist = nullptr;
    QLabel *readout = nullptr;
    QLabel *shot = nullptr;
    QLabel *fileLabel = nullptr;
    QButtonGroup *toolGroup = nullptr;
    QToolButton *toolButtons[5] = {};
    int tatMode = 0;   // 0 parametric, 1 hue, 2 sat, 3 lum, 4 gray
    QCheckBox *previewBox = nullptr;
    QStackedWidget *stack = nullptr;
    QVector<QToolButton *> tabs;
    QMap<int, IsDevSlider *> sliders;
    QRadioButton *colorRadio = nullptr, *bwRadio = nullptr;
    QComboBox *profileCombo = nullptr, *wbCombo = nullptr;
    IsDevCurveWidget *paraCurve = nullptr, *pointCurve = nullptr;
    QComboBox *pointPreset = nullptr, *pointChannel = nullptr;
    QLabel *pointReadout = nullptr;
    QPushButton *paraTab = nullptr, *pointTab = nullptr;
    QStackedWidget *curveStack = nullptr;
    QCheckBox *grayBox = nullptr;
    QStackedWidget *hslStack = nullptr;    // 0 colour (tabs), 1 grayscale mix
    QStackedWidget *hslTabsStack = nullptr;
    QPushButton *hslTab[3] = {};
    QLabel *detailNote = nullptr;
    IsDevRangeSlider *purpleRange = nullptr, *greenRange = nullptr;
    QCheckBox *caBox = nullptr;
    QComboBox *pcvStyle = nullptr;
    QListWidget *presetList = nullptr, *snapshotList = nullptr;
    QVector<QPair<QString, Settings>> snapshots;
    QComboBox *zoomCombo = nullptr;
    QToolButton *viewsButton = nullptr;
    QPushButton *cancelButton = nullptr, *okButton = nullptr, *doneButton = nullptr, *workflowLink = nullptr;
    QWidget *samplerBar = nullptr;
    QHBoxLayout *samplerLayout = nullptr;
    QMenu *panelMenu = nullptr;

    // rendering
    std::shared_ptr<std::atomic<int>> afterGen = std::make_shared<std::atomic<int>>(0);
    std::shared_ptr<std::atomic<int>> beforeGen = std::make_shared<std::atomic<int>>(0);
    std::shared_ptr<std::atomic<int>> regionGen = std::make_shared<std::atomic<int>>(0);
    bool dragging = false;
    ViewMode altMode = ViewNormal;
    QTimer *regionTimer = nullptr;
    QImage afterImage;       // whole-image render, for readouts
    double afterScale = 1;
    QVector<QPointF> samplers;
    bool clipSh = false, clipHi = false;
    Settings beforeRendered;
    bool beforeValid = false;

    // targeted adjustment
    double tatStart[8] = {};
    double tatWeights[8] = {};
    int tatRegion = -1;

    bool raw() const { return mode == OpenMode; }

    // ---------------------------------------------------------------- UI
    void build();
    QWidget *buildToolbar();
    QWidget *buildBottom();
    QWidget *panelBasic();
    QWidget *panelCurve();
    QWidget *panelDetail();
    QWidget *panelHsl();
    QWidget *panelSplit();
    QWidget *panelLens();
    QWidget *panelTransform();
    QWidget *panelEffects();
    QWidget *panelCalib();
    QWidget *panelPresets();
    QWidget *panelSnapshots();
    QWidget *panelFrame(const QString &title, QWidget *content);
    IsDevSlider *addSlider(QVBoxLayout *l, Param p, const QLinearGradient &track = QLinearGradient(), bool hasTrack = false);
    void showPanel(int i);
    void setTool(int t);
    void syncUi();
    void updateEnables();
    void updateZoomCombo();
    void updateSamplers();
    void buildPanelMenu();
    void refreshPresets();

    // ---------------------------------------------------------------- state
    void changed(bool draft);
    void commit();
    void setAll(const Settings &n);
    void doUndo();
    void doRedo();

    // ---------------------------------------------------------------- rendering
    void renderAfter(bool draft);
    void renderBefore();
    void renderRegion();
    bool needRegion() const;
    bool draft_ok() const;
};

// ============================================================================ build

void IsRawDevelopDialog::Private::build()
{
    q->setStyleSheet(QString::fromLatin1(kStyle));
    q->setWindowTitle(mode == FilterMode ? i18nc("raw develop window", "Raw Develop - Filter") : i18nc("raw develop window", "Raw Develop - Open"));
    auto *root = new QVBoxLayout(q);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    root->addWidget(buildToolbar());

    auto *mainRow = new QHBoxLayout();
    mainRow->setSpacing(0);
    // centre: samplers, preview, view bar
    auto *center = new QWidget();
    center->setStyleSheet(QStringLiteral("background:#2a2a2a;"));
    auto *cl = new QVBoxLayout(center);
    cl->setContentsMargins(0, 0, 0, 0);
    cl->setSpacing(0);
    samplerBar = new QWidget();
    samplerBar->setStyleSheet(QStringLiteral("background:#353535;"));
    samplerLayout = new QHBoxLayout(samplerBar);
    samplerLayout->setContentsMargins(10, 4, 10, 4);
    samplerBar->hide();
    cl->addWidget(samplerBar);
    view = new IsDevView();
    view->installEventFilter(q);
    cl->addWidget(view, 1);

    auto *vbar = new QWidget();
    vbar->setStyleSheet(QStringLiteral("background:#353535;"));
    auto *vl = new QHBoxLayout(vbar);
    vl->setContentsMargins(8, 2, 8, 2);
    auto *zOut = new QToolButton();
    zOut->setText(QStringLiteral("–"));
    zOut->setToolTip(i18nc("raw develop", "Zoom Out (Ctrl+-)"));
    auto *zIn = new QToolButton();
    zIn->setText(QStringLiteral("+"));
    zIn->setToolTip(i18nc("raw develop", "Zoom In (Ctrl++)"));
    zoomCombo = new QComboBox();
    zoomCombo->setEditable(false);
    zoomCombo->addItem(i18nc("raw develop zoom", "Fit in View"), 0.0);
    for (double z : {0.0625, 0.083, 0.125, 0.167, 0.25, 0.333, 0.5, 0.667, 1.0, 2.0, 3.0, 4.0})
        zoomCombo->addItem(QStringLiteral("%1%").arg(z * 100, 0, 'f', z < 0.1 ? 1 : 0), z);
    vl->addWidget(zOut);
    vl->addWidget(zoomCombo);
    vl->addWidget(zIn);
    vl->addStretch(1);
    viewsButton = new QToolButton();
    viewsButton->setIcon(isDevIcon(QStringLiteral("views")));
    viewsButton->setToolTip(i18nc("raw develop", "Cycle between Before/After views (Q)"));
    viewsButton->setPopupMode(QToolButton::MenuButtonPopup);
    auto *vm = new QMenu(viewsButton);
    const QStringList names = {i18nc("raw develop view", "Single View"), i18nc("raw develop view", "Before/After Left/Right"),
                               i18nc("raw develop view", "Before/After Top/Bottom"), i18nc("raw develop view", "Before/After Left/Right Split"),
                               i18nc("raw develop view", "Before/After Top/Bottom Split")};
    for (int i = 0; i < names.size(); ++i)
        vm->addAction(names[i], q, [this, i]() { view->setLayout(IsDevView::Layout(i)); renderBefore(); });
    viewsButton->setMenu(vm);
    QObject::connect(viewsButton, &QToolButton::clicked, q, [this]() {
        view->setLayout(IsDevView::Layout((view->layoutMode() + 1) % IsDevView::LayoutCount));
        renderBefore();
    });
    auto *swap = new QToolButton();
    swap->setIcon(isDevIcon(QStringLiteral("swap")));
    swap->setToolTip(i18nc("raw develop", "Swap Before and After settings (Alt+P)"));
    QObject::connect(swap, &QToolButton::clicked, q, [this]() { Settings b = before; before = s; setAll(b); renderBefore(); });
    auto *copy = new QToolButton();
    copy->setIcon(isDevIcon(QStringLiteral("copy")));
    copy->setToolTip(i18nc("raw develop", "Copy current settings to Before (Alt+Shift+P)"));
    QObject::connect(copy, &QToolButton::clicked, q, [this]() { before = s; renderBefore(); });
    auto *toggleDef = new QToolButton();
    toggleDef->setIcon(isDevIcon(QStringLiteral("default")));
    toggleDef->setToolTip(i18nc("raw develop", "Toggle between current settings and default settings"));
    QObject::connect(toggleDef, &QToolButton::clicked, q, [this]() {
        if (!toggled) { toggleStore = s; toggled = true; setAll(Settings(raw())); }
        else { toggled = false; setAll(toggleStore); }
    });
    vl->addWidget(viewsButton);
    vl->addWidget(swap);
    vl->addWidget(copy);
    vl->addWidget(toggleDef);
    cl->addWidget(vbar);
    mainRow->addWidget(center, 1);

    QObject::connect(zOut, &QToolButton::clicked, q, [this]() { view->zoomBy(0.5); });
    QObject::connect(zIn, &QToolButton::clicked, q, [this]() { view->zoomBy(2); });
    QObject::connect(zoomCombo, QOverload<int>::of(&QComboBox::activated), q, [this](int i) { view->setZoom(zoomCombo->itemData(i).toDouble()); });

    // right column
    auto *side = new QWidget();
    side->setFixedWidth(312);
    side->setStyleSheet(QStringLiteral("background:#3c3c3c;"));
    auto *sl = new QVBoxLayout(side);
    sl->setContentsMargins(8, 8, 8, 0);
    sl->setSpacing(4);
    hist = new IsDevHistogram();
    sl->addWidget(hist);
    auto *ro = new QHBoxLayout();
    readout = new QLabel(QStringLiteral("R: --- G: --- B: ---"));
    shot = new QLabel();
    shot->setAlignment(Qt::AlignRight);
    shot->setStyleSheet(QStringLiteral("color:#bbb;font-size:11px;"));
    readout->setStyleSheet(QStringLiteral("color:#bbb;font-size:11px;"));
    ro->addWidget(readout);
    ro->addStretch(1);
    ro->addWidget(shot);
    sl->addLayout(ro);
    sl->addWidget(separator());

    auto *tabRow = new QHBoxLayout();
    tabRow->setSpacing(0);
    const QStringList icons = {"basic", "curve", "detail", "hsl", "split", "lens", "xform", "fx", "calib", "presets", "snap"};
    const QStringList tips = {i18nc("raw develop panel", "Basic (Ctrl+Alt+1)"), i18nc("raw develop panel", "Tone Curve (Ctrl+Alt+2)"),
                              i18nc("raw develop panel", "Detail (Ctrl+Alt+3)"), i18nc("raw develop panel", "HSL / Grayscale (Ctrl+Alt+4)"),
                              i18nc("raw develop panel", "Split Toning (Ctrl+Alt+5)"), i18nc("raw develop panel", "Lens Corrections (Ctrl+Alt+6)"),
                              i18nc("raw develop panel", "Transform"), i18nc("raw develop panel", "Effects (Ctrl+Alt+8)"),
                              i18nc("raw develop panel", "Calibration (Ctrl+Alt+7)"), i18nc("raw develop panel", "Presets (Ctrl+Alt+9)"),
                              i18nc("raw develop panel", "Snapshots")};
    auto *tg = new QButtonGroup(q);
    for (int i = 0; i < icons.size(); ++i) {
        auto *b = new QToolButton();
        b->setIcon(isDevIcon(icons[i]));
        b->setIconSize(QSize(18, 18));
        b->setCheckable(true);
        b->setToolTip(tips[i]);
        tg->addButton(b, i);
        tabs << b;
        tabRow->addWidget(b);
    }
    QObject::connect(tg, &QButtonGroup::idClicked, q, [this](int i) { showPanel(i); });
    sl->addLayout(tabRow);
    sl->addWidget(separator());

    buildPanelMenu();
    stack = new QStackedWidget();
    const QList<QPair<QString, QWidget *>> panels = {
        {i18nc("raw develop panel", "Basic"), panelBasic()},
        {i18nc("raw develop panel", "Tone Curve"), panelCurve()},
        {i18nc("raw develop panel", "Detail"), panelDetail()},
        {i18nc("raw develop panel", "HSL Adjustments"), panelHsl()},
        {i18nc("raw develop panel", "Split Toning"), panelSplit()},
        {i18nc("raw develop panel", "Lens Corrections"), panelLens()},
        {i18nc("raw develop panel", "Transform"), panelTransform()},
        {i18nc("raw develop panel", "Effects"), panelEffects()},
        {i18nc("raw develop panel", "Calibration"), panelCalib()},
        {i18nc("raw develop panel", "Presets"), panelPresets()},
        {i18nc("raw develop panel", "Snapshots"), panelSnapshots()},
    };
    for (const auto &p : panels) stack->addWidget(panelFrame(p.first, p.second));
    sl->addWidget(stack, 1);
    mainRow->addWidget(side);
    root->addLayout(mainRow, 1);
    root->addWidget(buildBottom());

    // view signals
    QObject::connect(view, &IsDevView::viewChanged, q, [this]() {
        updateZoomCombo();
        if (detailNote) detailNote->setVisible(view->zoom() < 0.999);
        regionTimer->start();
    });
    QObject::connect(view, &IsDevView::hovered, q, [this](const QPointF &pt, bool inside) {
        if (!inside || afterImage.isNull()) { readout->setText(QStringLiteral("R: --- G: --- B: ---")); return; }
        const QPoint ip(qBound(0, int(pt.x() * afterScale), afterImage.width() - 1), qBound(0, int(pt.y() * afterScale), afterImage.height() - 1));
        const QColor c = afterImage.pixelColor(ip);
        readout->setText(QStringLiteral("R: %1  G: %2  B: %3").arg(c.red()).arg(c.green()).arg(c.blue()));
    });
    QObject::connect(view, &IsDevView::whiteBalanceClicked, q, [this](const QPointF &pt) {
        if (!proxy) return;
        // average 3x3 of the source (before white balance), in linear light
        const double ps = double(proxy->w) / full.width();
        const int cx = int(pt.x() * ps), cy = int(pt.y() * ps);
        double r = 0, g = 0, b = 0;
        int n = 0;
        for (int y = cy - 1; y <= cy + 1; ++y)
            for (int x = cx - 1; x <= cx + 1; ++x) {
                if (x < 0 || y < 0 || x >= proxy->w || y >= proxy->h) continue;
                const quint16 *p = proxy->bgra.data() + (size_t(y) * proxy->w + x) * 4;
                b += decode(p[0] / 65535.f); g += decode(p[1] / 65535.f); r += decode(p[2] / 65535.f);
                ++n;
            }
        if (!n) return;
        whiteBalanceFrom(r / n, g / n, b / n, s.v[Temperature], s.v[Tint]);
        s.wbMode = WbCustom;
        syncUi();
        changed(false);
        commit();
    });
    QObject::connect(view, &IsDevView::samplerClicked, q, [this](const QPointF &pt) {
        if (samplers.size() >= 9) return;
        samplers << pt;
        view->setSamplers(samplers);
        updateSamplers();
    });
    QObject::connect(view, &IsDevView::targetedStarted, q, [this](const QPointF &pt) {
        if (afterImage.isNull()) return;
        const QColor c = afterImage.pixelColor(qBound(0, int(pt.x() * afterScale), afterImage.width() - 1),
                                               qBound(0, int(pt.y() * afterScale), afterImage.height() - 1));
        if (tatMode == 0) {
            const double L = (0.2126 * c.redF() + 0.7152 * c.greenF() + 0.0722 * c.blueF()) * 100;
            double sp[3] = {s.v[PcSplit1], s.v[PcSplit2], s.v[PcSplit3]};
            std::sort(sp, sp + 3);
            tatRegion = L < sp[0] ? 0 : (L < sp[1] ? 1 : (L < sp[2] ? 2 : 3));
            const Param regs[4] = {PcShadows, PcDarks, PcLights, PcHighlights};
            tatStart[0] = s.v[regs[tatRegion]];
            showPanel(PCurve);
            curveStack->setCurrentIndex(0);
            paraCurve->setRegionHighlight(tatRegion);
        } else {
            if (tatMode == 4 && s.treatment != BlackWhite) { s.treatment = BlackWhite; syncUi(); }
            const double h = c.hsvHueF() < 0 ? 0 : c.hsvHueF() * 360.0;
            // same band weights the engine uses
            const double centers[8] = {0, 30, 60, 120, 180, 240, 270, 300};
            for (int i = 0; i < 8; ++i) tatWeights[i] = 0;
            for (int i = 0; i < 8; ++i) {
                const double a = centers[i], b = i == 7 ? 360 : centers[i + 1];
                if (h >= a && h < b) {
                    const double t = (h - a) / (b - a), st = t * t * (3 - 2 * t);
                    tatWeights[i] = 1 - st;
                    tatWeights[(i + 1) % 8] = st;
                }
            }
            const int base = tatMode == 1 ? HueRed : tatMode == 2 ? SatRed : tatMode == 3 ? LumRed : GrayRed;
            for (int i = 0; i < 8; ++i) tatStart[i] = s.v[base + i];
            showPanel(PHsl);
            if (tatMode >= 1 && tatMode <= 3) { hslTabsStack->setCurrentIndex(tatMode - 1); for (int k = 0; k < 3; ++k) hslTab[k]->setChecked(k == tatMode - 1); }
        }
        dragging = true;
    });
    QObject::connect(view, &IsDevView::targetedDragged, q, [this](double delta) {
        if (tatMode == 0) {
            if (tatRegion < 0) return;
            const Param regs[4] = {PcShadows, PcDarks, PcLights, PcHighlights};
            s.v[regs[tatRegion]] = qBound(-100.0, std::round(tatStart[0] + delta), 100.0);
        } else {
            const int base = tatMode == 1 ? HueRed : tatMode == 2 ? SatRed : tatMode == 3 ? LumRed : GrayRed;
            for (int i = 0; i < 8; ++i)
                if (tatWeights[i] > 0) s.v[base + i] = qBound(-100.0, std::round(tatStart[i] + delta * tatWeights[i]), 100.0);
        }
        syncUi();
        changed(true);
    });
    QObject::connect(view, &IsDevView::targetedFinished, q, [this]() {
        dragging = false;
        if (paraCurve) paraCurve->setRegionHighlight(-1);
        changed(false);
        commit();
    });
    QObject::connect(hist, &IsDevHistogram::warningsToggled, q, [this](bool sh, bool hi) {
        clipSh = sh;
        clipHi = hi;
        view->setClipWarnings(sh, hi);
        renderAfter(false);
    });

    regionTimer = new QTimer(q);
    regionTimer->setSingleShot(true);
    regionTimer->setInterval(60);
    QObject::connect(regionTimer, &QTimer::timeout, q, [this]() { renderRegion(); });

    // keyboard (PS Camera Raw keys)
    auto key = [this](const QKeySequence &k, std::function<void()> fn) {
        auto *sc = new QShortcut(k, q);
        sc->setContext(Qt::WindowShortcut);
        QObject::connect(sc, &QShortcut::activated, q, fn);
    };
    key(QKeySequence(Qt::Key_Z), [this]() { setTool(IsDevView::Zoom); });
    key(QKeySequence(Qt::Key_H), [this]() { setTool(IsDevView::Hand); });
    key(QKeySequence(Qt::Key_I), [this]() { setTool(IsDevView::WhiteBalance); });
    key(QKeySequence(Qt::Key_S), [this]() { setTool(IsDevView::Sampler); });
    key(QKeySequence(Qt::Key_T), [this]() { setTool(IsDevView::Targeted); });
    key(QKeySequence(Qt::CTRL | Qt::ALT | Qt::SHIFT | Qt::Key_T), [this]() { tatMode = 0; setTool(IsDevView::Targeted); });
    key(QKeySequence(Qt::CTRL | Qt::ALT | Qt::SHIFT | Qt::Key_H), [this]() { tatMode = 1; setTool(IsDevView::Targeted); });
    key(QKeySequence(Qt::CTRL | Qt::ALT | Qt::SHIFT | Qt::Key_S), [this]() { tatMode = 2; setTool(IsDevView::Targeted); });
    key(QKeySequence(Qt::CTRL | Qt::ALT | Qt::SHIFT | Qt::Key_L), [this]() { tatMode = 3; setTool(IsDevView::Targeted); });
    key(QKeySequence(Qt::CTRL | Qt::ALT | Qt::SHIFT | Qt::Key_G), [this]() { tatMode = 4; setTool(IsDevView::Targeted); });
    const int panelKeys[9] = {PBasic, PCurve, PDetail, PHsl, PSplit, PLens, PCalib, PEffects, PPresets};
    for (int i = 0; i < 9; ++i) {
        const int pnl = panelKeys[i];
        key(QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key(Qt::Key_1 + i)), [this, pnl]() { showPanel(pnl); });
    }
    key(QKeySequence(Qt::Key_P), [this]() { previewBox->toggle(); });
    key(QKeySequence(Qt::Key_Q), [this]() { viewsButton->click(); });
    key(QKeySequence(Qt::ALT | Qt::Key_P), [this]() { Settings b = before; before = s; setAll(b); renderBefore(); });
    key(QKeySequence(Qt::ALT | Qt::SHIFT | Qt::Key_P), [this]() { before = s; renderBefore(); });
    key(QKeySequence(Qt::Key_O), [this]() { clipHi = !clipHi; hist->setWarnings(clipSh, clipHi); view->setClipWarnings(clipSh, clipHi); renderAfter(false); });
    key(QKeySequence(Qt::Key_U), [this]() { clipSh = !clipSh; hist->setWarnings(clipSh, clipHi); view->setClipWarnings(clipSh, clipHi); renderAfter(false); });
    key(QKeySequence(Qt::Key_F), [this]() { if (q->isFullScreen()) q->showMaximized(); else q->showFullScreen(); });
    key(QKeySequence(Qt::CTRL | Qt::Key_Plus), [this]() { view->zoomBy(2); });
    key(QKeySequence(Qt::CTRL | Qt::Key_Equal), [this]() { view->zoomBy(2); });
    key(QKeySequence(Qt::CTRL | Qt::Key_Minus), [this]() { view->zoomBy(0.5); });
    key(QKeySequence(Qt::CTRL | Qt::Key_0), [this]() { view->setZoom(0); });
    key(QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_0), [this]() { view->setZoom(1.0); });
    key(QKeySequence(Qt::CTRL | Qt::Key_Z), [this]() { doUndo(); });
    key(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Z), [this]() { doRedo(); });
    key(QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_Z), [this]() { doUndo(); });
    key(QKeySequence(Qt::CTRL | Qt::Key_K), [this]() {
        QMessageBox::information(q, i18nc("raw develop", "Raw Develop Preferences"),
                                 i18nc("raw develop", "Default settings are set from the panel menu (≡): "
                                                      "Save New Raw Develop Defaults / Reset Raw Develop Defaults.\n\n"
                                                      "Settings for raw files are saved next to the file (.isdev)."));
    });
}

QWidget *IsRawDevelopDialog::Private::buildToolbar()
{
    auto *bar = new QWidget();
    bar->setStyleSheet(QStringLiteral("background:#3c3c3c;border-bottom:1px solid #2a2a2a;"));
    auto *l = new QHBoxLayout(bar);
    l->setContentsMargins(8, 4, 8, 4);
    l->setSpacing(2);
    toolGroup = new QButtonGroup(q);
    const QStringList icons = {"zoom", "hand", "wb", "sampler", "target"};
    const QStringList tips = {i18nc("raw develop tool", "Zoom Tool (Z)"), i18nc("raw develop tool", "Hand Tool (H)"),
                              i18nc("raw develop tool", "White Balance Tool (I)"), i18nc("raw develop tool", "Color Sampler Tool (S)"),
                              i18nc("raw develop tool", "Targeted Adjustment Tool (T)")};
    for (int i = 0; i < 5; ++i) {
        auto *b = new QToolButton();
        b->setIcon(isDevIcon(icons[i]));
        b->setIconSize(QSize(18, 18));
        b->setCheckable(true);
        b->setToolTip(tips[i]);
        toolGroup->addButton(b, i);
        toolButtons[i] = b;
        l->addWidget(b);
    }
    toolButtons[0]->setChecked(true);
    QObject::connect(toolGroup, &QButtonGroup::idClicked, q, [this](int i) { setTool(i); });
    // double-click Zoom = 100%, Hand = fit (PS)
    toolButtons[0]->installEventFilter(q);
    toolButtons[1]->installEventFilter(q);
    toolButtons[2]->installEventFilter(q);
    // Targeted Adjustment kinds
    auto *tm = new QMenu(toolButtons[4]);
    const QStringList kinds = {i18nc("raw develop tat", "Parametric Curve"), i18nc("raw develop tat", "Hue"), i18nc("raw develop tat", "Saturation"),
                               i18nc("raw develop tat", "Luminance"), i18nc("raw develop tat", "Grayscale Mix")};
    for (int i = 0; i < kinds.size(); ++i) tm->addAction(kinds[i], q, [this, i]() { tatMode = i; setTool(IsDevView::Targeted); });
    toolButtons[4]->setMenu(tm);
    toolButtons[4]->setPopupMode(QToolButton::MenuButtonPopup);

    // later tools, greyed (PS order)
    const QList<QPair<QString, QString>> later = {
        {"transform", i18nc("raw develop tool", "Transform Tool (Shift+T) - comes in a later update")},
        {"spot", i18nc("raw develop tool", "Spot Removal (B) - comes in a later update")},
        {"brush", i18nc("raw develop tool", "Adjustment Brush (K) - comes in a later update")},
        {"grad", i18nc("raw develop tool", "Graduated Filter (G) - comes in a later update")},
        {"radial", i18nc("raw develop tool", "Radial Filter (J) - comes in a later update")},
        {"redeye", i18nc("raw develop tool", "Red Eye Removal (E) - comes in a later update")},
    };
    for (const auto &t : later) {
        auto *b = new QToolButton();
        b->setIcon(isDevIcon(t.first, QColor(110, 110, 110)));
        b->setIconSize(QSize(18, 18));
        b->setToolTip(t.second);
        b->setEnabled(false);
        l->addWidget(b);
    }
    fileLabel = new QLabel();
    fileLabel->setStyleSheet(QStringLiteral("color:#aaa;border:none;margin-left:14px;"));
    l->addWidget(fileLabel);
    l->addStretch(1);
    previewBox = new QCheckBox(i18nc("raw develop", "Preview"));
    previewBox->setChecked(true);
    previewBox->setToolTip(i18nc("raw develop", "Toggle preview (P)"));
    QObject::connect(previewBox, &QCheckBox::toggled, q, [this](bool on) {
        view->setShowBeforeOnly(!on);
        renderBefore();
    });
    l->addWidget(previewBox);
    auto *prefs = new QToolButton();
    prefs->setIcon(isDevIcon(QStringLiteral("prefs")));
    prefs->setToolTip(i18nc("raw develop", "Preferences (Ctrl+K)"));
    QObject::connect(prefs, &QToolButton::clicked, q, [this]() {
        QKeyEvent k(QEvent::KeyPress, Qt::Key_K, Qt::ControlModifier);
        Q_UNUSED(k);
        QMessageBox::information(q, i18nc("raw develop", "Raw Develop Preferences"),
                                 i18nc("raw develop", "Default settings are set from the panel menu (≡): "
                                                      "Save New Raw Develop Defaults / Reset Raw Develop Defaults.\n\n"
                                                      "Settings for raw files are saved next to the file (.isdev)."));
    });
    l->addWidget(prefs);
    auto *fs = new QToolButton();
    fs->setIcon(isDevIcon(QStringLiteral("full")));
    fs->setToolTip(i18nc("raw develop", "Toggle full screen mode (F)"));
    QObject::connect(fs, &QToolButton::clicked, q, [this]() { if (q->isFullScreen()) q->showMaximized(); else q->showFullScreen(); });
    l->addWidget(fs);
    return bar;
}

QWidget *IsRawDevelopDialog::Private::buildBottom()
{
    auto *bar = new QWidget();
    bar->setStyleSheet(QStringLiteral("QWidget#bottom{border-top:1px solid #2a2a2a;}"));
    bar->setObjectName(QStringLiteral("bottom"));
    auto *l = new QHBoxLayout(bar);
    l->setContentsMargins(12, 8, 12, 8);
    if (mode == OpenMode) {
        auto *save = new QPushButton(i18nc("raw develop", "Save Image..."));
        QObject::connect(save, &QPushButton::clicked, q, [this]() {
            const QString path = QFileDialog::getSaveFileName(q, i18nc("raw develop", "Save Image"),
                                                              QFileInfo(info.fileName).completeBaseName() + QStringLiteral(".jpg"),
                                                              i18nc("raw develop", "JPEG (*.jpg);;PNG (*.png);;TIFF (*.tif)"));
            if (path.isEmpty() || !provider || !analysis) return;
            QApplication::setOverrideCursor(Qt::WaitCursor);
            Pixels px;
            if (provider(QRect(QPoint(0, 0), full), 1.0, px)) {
                const RenderOut r = renderJob(px, QPointF(0, 0), 1.0, full, *analysis, s, ViewNormal,
                                              QRect(0, 0, px.w, px.h), false, false, false, nullptr);
                r.img.convertToFormat(QImage::Format_RGB888).save(path);
            }
            QApplication::restoreOverrideCursor();
        });
        l->addWidget(save);
        workflowLink = new QPushButton();
        workflowLink->setProperty("role", "link");
        QObject::connect(workflowLink, &QPushButton::clicked, q, [this]() {
            QDialog dlg(q);
            dlg.setWindowTitle(i18nc("raw develop", "Workflow Options"));
            dlg.setStyleSheet(QString::fromLatin1(kStyle));
            auto *f = new QFormLayout(&dlg);
            auto *space = new QComboBox();
            space->addItem(QStringLiteral("sRGB IEC61966-2.1"));
            space->setEnabled(false);
            space->setToolTip(i18nc("raw develop", "Other colour spaces come in a later update"));
            auto *depth = new QComboBox();
            depth->addItem(i18nc("raw develop", "8 Bits/Channel"));
            depth->addItem(i18nc("raw develop", "16 Bits/Channel"));
            depth->setCurrentIndex(sixteen ? 1 : 0);
            f->addRow(i18nc("raw develop", "Space:"), space);
            f->addRow(i18nc("raw develop", "Depth:"), depth);
            auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
            f->addRow(bb);
            QObject::connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
            QObject::connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
            if (dlg.exec() == QDialog::Accepted) { sixteen = depth->currentIndex() == 1; q->setSixteenBit(sixteen); }
        });
        l->addWidget(workflowLink);
    }
    l->addStretch(1);
    cancelButton = new QPushButton(i18nc("raw develop", "Cancel"));
    QObject::connect(cancelButton, &QPushButton::clicked, q, [this]() {
        // Alt turns Cancel into Reset (PS)
        if (QApplication::keyboardModifiers() & Qt::AltModifier) { setAll(atOpen); return; }
        result = Cancelled;
        q->reject();
    });
    l->addWidget(cancelButton);
    if (mode == OpenMode) {
        doneButton = new QPushButton(i18nc("raw develop", "Done"));
        doneButton->setToolTip(i18nc("raw develop", "Save the settings with the raw file and close without opening it"));
        QObject::connect(doneButton, &QPushButton::clicked, q, [this]() { result = Done; q->accept(); });
        l->addWidget(doneButton);
    }
    okButton = new QPushButton(mode == OpenMode ? i18nc("raw develop", "Open Image") : i18nc("raw develop", "OK"));
    okButton->setProperty("role", "default");
    okButton->setDefault(true);
    QObject::connect(okButton, &QPushButton::clicked, q, [this]() { result = OpenImage; q->accept(); });
    l->addWidget(okButton);
    return bar;
}

QWidget *IsRawDevelopDialog::Private::panelFrame(const QString &title, QWidget *content)
{
    auto *w = new QWidget();
    auto *l = new QVBoxLayout(w);
    l->setContentsMargins(4, 0, 4, 0);
    l->setSpacing(4);
    auto *head = new QHBoxLayout();
    head->addWidget(heading(title));
    head->addStretch(1);
    auto *mb = new QToolButton();
    mb->setIcon(isDevIcon(QStringLiteral("menu")));
    mb->setPopupMode(QToolButton::InstantPopup);
    mb->setMenu(panelMenu);
    mb->setToolTip(i18nc("raw develop", "Raw Develop settings menu"));
    mb->setStyleSheet(QStringLiteral("QToolButton::menu-indicator{image:none;}"));
    head->addWidget(mb);
    l->addLayout(head);
    l->addWidget(separator());
    auto *sa = new QScrollArea();
    sa->setWidgetResizable(true);
    sa->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    sa->setWidget(content);
    l->addWidget(sa, 1);
    return w;
}

IsDevSlider *IsRawDevelopDialog::Private::addSlider(QVBoxLayout *l, Param p, const QLinearGradient &track, bool hasTrack)
{
    const ParamInfo &pi = IsDevelop::info(p);
    auto *sl = new IsDevSlider(i18n(pi.label), pi.min, pi.max, raw() ? pi.rawDef : pi.def, pi.decimals);
    if (hasTrack) sl->setTrack(track);
    sliders.insert(p, sl);
    l->addWidget(sl);
    QObject::connect(sl, &IsDevSlider::valueChanged, q, [this, p](double v) {
        if (syncing) return;
        s.v[p] = v;
        if (p == Temperature || p == Tint) { s.wbMode = WbCustom; QSignalBlocker b(wbCombo); wbCombo->setCurrentIndex(WbCustom); }
        changed(dragging);
    });
    QObject::connect(sl, &IsDevSlider::dragStarted, q, [this, p](bool alt) {
        dragging = true;
        altMode = ViewNormal;
        if (alt) {
            if (p == Exposure || p == Whites || p == Highlights) altMode = ViewClipHigh;
            else if (p == Blacks || p == Shadows) altMode = ViewClipLow;
            else if (p == SharpenMasking) altMode = ViewSharpenMask;
            else if (p == SharpenAmount || p == SharpenRadius || p == SharpenDetail) altMode = ViewSharpenGray;
            else if (p >= NrLuminance && p <= NrColorSmooth) altMode = ViewNoiseGray;
        }
    });
    QObject::connect(sl, &IsDevSlider::dragFinished, q, [this]() {
        dragging = false;
        altMode = ViewNormal;
        changed(false);
        commit();
    });
    return sl;
}

static QVBoxLayout *column(QWidget *w)
{
    auto *l = new QVBoxLayout(w);
    l->setContentsMargins(0, 2, 4, 8);
    l->setSpacing(0);
    return l;
}

QWidget *IsRawDevelopDialog::Private::panelBasic()
{
    auto *w = new QWidget();
    auto *l = column(w);
    auto *tr = new QHBoxLayout();
    tr->addWidget(new QLabel(i18nc("raw develop", "Treatment:")));
    colorRadio = new QRadioButton(i18nc("raw develop", "Color"));
    bwRadio = new QRadioButton(i18nc("raw develop", "Black && White"));
    tr->addWidget(colorRadio);
    tr->addWidget(bwRadio);
    tr->addStretch(1);
    l->addLayout(tr);
    auto *tg = new QButtonGroup(w);
    tg->addButton(colorRadio, Color);
    tg->addButton(bwRadio, BlackWhite);
    QObject::connect(tg, &QButtonGroup::idClicked, q, [this](int id) { s.treatment = id; syncUi(); changed(false); commit(); });
    auto *pr = new QHBoxLayout();
    pr->addWidget(new QLabel(i18nc("raw develop", "Profile:")));
    profileCombo = new QComboBox();
    profileCombo->addItems({i18nc("raw develop profile", "Standard Color"), i18nc("raw develop profile", "Vivid"),
                            i18nc("raw develop profile", "Flat"), i18nc("raw develop profile", "Monochrome")});
    QObject::connect(profileCombo, QOverload<int>::of(&QComboBox::activated), q, [this](int i) {
        s.profile = i;
        if (i == ProfileMonochrome) s.treatment = BlackWhite;
        else if (s.treatment == BlackWhite && i != ProfileMonochrome) s.treatment = Color;
        syncUi(); changed(false); commit();
    });
    pr->addWidget(profileCombo, 1);
    auto *grid = new QToolButton();
    grid->setText(QStringLiteral("▦"));
    grid->setEnabled(false);
    grid->setToolTip(i18nc("raw develop", "Profile Browser - comes in a later update"));
    pr->addWidget(grid);
    l->addLayout(pr);
    l->addSpacing(6);
    l->addWidget(separator());
    l->addSpacing(6);
    auto *wr = new QHBoxLayout();
    wr->addWidget(new QLabel(i18nc("raw develop", "White Balance:")));
    wbCombo = new QComboBox();
    wbCombo->addItems({i18nc("raw develop wb", "As Shot"), i18nc("raw develop wb", "Auto"), i18nc("raw develop wb", "Custom")});
    QObject::connect(wbCombo, QOverload<int>::of(&QComboBox::activated), q, [this](int i) {
        if (i == WbAsShot) { s.v[Temperature] = 0; s.v[Tint] = 0; s.wbMode = WbAsShot; }
        else if (i == WbAuto && analysis) autoWhiteBalance(s, *analysis);
        else s.wbMode = WbCustom;
        syncUi(); changed(false); commit();
    });
    wr->addWidget(wbCombo, 1);
    l->addLayout(wr);
    addSlider(l, Temperature, gradient({QColor(61, 107, 214), QColor(216, 216, 216), QColor(227, 196, 58)}), true);
    addSlider(l, Tint, gradient({QColor(63, 174, 76), QColor(216, 216, 216), QColor(194, 79, 196)}), true);
    auto *links = new QHBoxLayout();
    links->addStretch(1);
    auto *autoB = new QPushButton(i18nc("raw develop", "Auto"));
    autoB->setProperty("role", "link");
    auto *defB = new QPushButton(i18nc("raw develop", "Default"));
    defB->setProperty("role", "link");
    QObject::connect(autoB, &QPushButton::clicked, q, [this]() { if (analysis) { autoTone(s, *analysis); syncUi(); changed(false); commit(); } });
    QObject::connect(defB, &QPushButton::clicked, q, [this]() {
        const Settings d(raw());
        for (int p : {Exposure, Contrast, Highlights, Shadows, Whites, Blacks, Texture, Clarity, Dehaze, Vibrance, Saturation}) s.v[p] = d.v[p];
        syncUi(); changed(false); commit();
    });
    links->addWidget(autoB);
    links->addWidget(defB);
    links->addStretch(1);
    l->addLayout(links);
    for (Param p : {Exposure, Contrast, Highlights, Shadows, Whites, Blacks}) addSlider(l, p);
    l->addSpacing(4);
    l->addWidget(separator());
    for (Param p : {Texture, Clarity, Dehaze}) addSlider(l, p);
    l->addSpacing(4);
    l->addWidget(separator());
    const QLinearGradient satTrack = gradient({QColor(154, 154, 154), QColor(216, 216, 216), QColor(217, 68, 58), QColor(227, 196, 58), QColor(61, 107, 214)});
    addSlider(l, Vibrance, satTrack, true);
    addSlider(l, Saturation, satTrack, true);
    l->addStretch(1);
    return w;
}

QWidget *IsRawDevelopDialog::Private::panelCurve()
{
    auto *w = new QWidget();
    auto *l = column(w);
    auto *seg = new QHBoxLayout();
    seg->setSpacing(0);
    paraTab = new QPushButton(i18nc("raw develop", "Parametric"));
    pointTab = new QPushButton(i18nc("raw develop", "Point"));
    for (QPushButton *b : {paraTab, pointTab}) { b->setProperty("role", "seg"); b->setCheckable(true); seg->addWidget(b, 1); }
    paraTab->setChecked(true);
    l->addLayout(seg);
    l->addSpacing(6);
    curveStack = new QStackedWidget();
    QObject::connect(paraTab, &QPushButton::clicked, q, [this]() { curveStack->setCurrentIndex(0); paraTab->setChecked(true); pointTab->setChecked(false); });
    QObject::connect(pointTab, &QPushButton::clicked, q, [this]() { curveStack->setCurrentIndex(1); paraTab->setChecked(false); pointTab->setChecked(true); });

    auto *pw = new QWidget();
    auto *pl = column(pw);
    paraCurve = new IsDevCurveWidget(false);
    pl->addWidget(paraCurve);
    QObject::connect(paraCurve, &IsDevCurveWidget::splitsChanged, q, [this](double a, double b, double c) {
        s.v[PcSplit1] = a; s.v[PcSplit2] = b; s.v[PcSplit3] = c;
        changed(true);
    });
    QObject::connect(paraCurve, &IsDevCurveWidget::pointsEdited, q, [this]() { changed(false); commit(); });
    for (Param p : {PcHighlights, PcLights, PcDarks, PcShadows}) addSlider(pl, p);
    pl->addStretch(1);
    curveStack->addWidget(pw);

    auto *ptw = new QWidget();
    auto *ptl = column(ptw);
    auto *row = new QHBoxLayout();
    row->addWidget(new QLabel(i18nc("raw develop", "Curve:")));
    pointPreset = new QComboBox();
    pointPreset->addItems({i18nc("raw develop curve", "Linear"), i18nc("raw develop curve", "Medium Contrast"),
                           i18nc("raw develop curve", "Strong Contrast"), i18nc("raw develop curve", "Custom")});
    row->addWidget(pointPreset, 1);
    ptl->addLayout(row);
    auto *row2 = new QHBoxLayout();
    row2->addWidget(new QLabel(i18nc("raw develop", "Channel:")));
    pointChannel = new QComboBox();
    pointChannel->addItems({i18nc("raw develop channel", "RGB"), i18nc("raw develop channel", "Red"),
                            i18nc("raw develop channel", "Green"), i18nc("raw develop channel", "Blue")});
    row2->addWidget(pointChannel, 1);
    ptl->addLayout(row2);
    ptl->addSpacing(6);
    pointCurve = new IsDevCurveWidget(true);
    ptl->addWidget(pointCurve);
    pointReadout = new QLabel(i18nc("raw develop", "Input: --  Output: --"));
    ptl->addWidget(pointReadout);
    ptl->addStretch(1);
    curveStack->addWidget(ptw);
    l->addWidget(curveStack, 1);

    QObject::connect(pointPreset, QOverload<int>::of(&QComboBox::activated), q, [this](int i) {
        if (i == 3) return;
        s.curve[0] = curvePreset(CurvePreset(i));
        syncUi(); changed(false); commit();
    });
    QObject::connect(pointChannel, QOverload<int>::of(&QComboBox::activated), q, [this](int) { syncUi(); });
    QObject::connect(pointCurve, &IsDevCurveWidget::pointsChanged, q, [this]() {
        s.curve[pointChannel->currentIndex()] = pointCurve->points();
        if (pointChannel->currentIndex() == 0) { QSignalBlocker b(pointPreset); pointPreset->setCurrentIndex(3); }
        changed(true);
    });
    QObject::connect(pointCurve, &IsDevCurveWidget::pointsEdited, q, [this]() { changed(false); commit(); });
    QObject::connect(pointCurve, &IsDevCurveWidget::hoverValue, q, [this](int in, int out) {
        pointReadout->setText(i18nc("raw develop", "Input: %1  Output: %2", in, out));
    });
    return w;
}

QWidget *IsRawDevelopDialog::Private::panelDetail()
{
    auto *w = new QWidget();
    auto *l = column(w);
    l->addWidget(heading(i18nc("raw develop", "Sharpening")));
    for (Param p : {SharpenAmount, SharpenRadius, SharpenDetail, SharpenMasking}) addSlider(l, p);
    l->addSpacing(6);
    l->addWidget(separator());
    l->addWidget(heading(i18nc("raw develop", "Noise Reduction")));
    for (Param p : {NrLuminance, NrLumDetail, NrLumContrast}) addSlider(l, p);
    l->addSpacing(4);
    for (Param p : {NrColor, NrColorDetail, NrColorSmooth}) addSlider(l, p);
    l->addSpacing(8);
    detailNote = new QLabel(i18nc("raw develop", "Zoom preview to 100% or larger to see a more accurate preview of the effects in this panel."));
    detailNote->setWordWrap(true);
    detailNote->setStyleSheet(QStringLiteral("color:#aaa;"));
    l->addWidget(detailNote);
    l->addStretch(1);
    return w;
}

QWidget *IsRawDevelopDialog::Private::panelHsl()
{
    auto *w = new QWidget();
    auto *l = column(w);
    grayBox = new QCheckBox(i18nc("raw develop", "Convert to Grayscale"));
    QObject::connect(grayBox, &QCheckBox::toggled, q, [this](bool on) {
        if (syncing) return;
        s.treatment = on ? BlackWhite : Color;
        if (!on && s.profile == ProfileMonochrome) s.profile = ProfileStandard;
        syncUi(); changed(false); commit();
    });
    l->addWidget(grayBox);
    l->addSpacing(6);
    hslStack = new QStackedWidget();
    // colour: Hue / Saturation / Luminance tabs
    auto *cw = new QWidget();
    auto *cl = column(cw);
    auto *seg = new QHBoxLayout();
    seg->setSpacing(0);
    const QStringList tn = {i18nc("raw develop", "Hue"), i18nc("raw develop", "Saturation"), i18nc("raw develop", "Luminance")};
    hslTabsStack = new QStackedWidget();
    const double centers[8] = {0, 30, 60, 120, 180, 240, 270, 300};
    for (int t = 0; t < 3; ++t) {
        hslTab[t] = new QPushButton(tn[t]);
        hslTab[t]->setProperty("role", "seg");
        hslTab[t]->setCheckable(true);
        seg->addWidget(hslTab[t], 1);
        QObject::connect(hslTab[t], &QPushButton::clicked, q, [this, t]() {
            hslTabsStack->setCurrentIndex(t);
            for (int k = 0; k < 3; ++k) hslTab[k]->setChecked(k == t);
        });
        auto *pw = new QWidget();
        auto *pl = column(pw);
        auto *dl = new QHBoxLayout();
        dl->addStretch(1);
        auto *def = new QPushButton(i18nc("raw develop", "Default"));
        def->setProperty("role", "link");
        const int base = t == 0 ? HueRed : t == 1 ? SatRed : LumRed;
        QObject::connect(def, &QPushButton::clicked, q, [this, base]() { for (int i = 0; i < 8; ++i) s.v[base + i] = 0; syncUi(); changed(false); commit(); });
        dl->addWidget(def);
        dl->addStretch(1);
        pl->addLayout(dl);
        for (int i = 0; i < 8; ++i) {
            const double h = centers[i];
            QLinearGradient g;
            if (t == 0) g = gradient({hueColor(h - 30), hueColor(h), hueColor(h + 30)});
            else if (t == 1) g = gradient({QColor(154, 154, 154), hueColor(h)});
            else g = gradient({hueColor(h, 0.8, 0.25), hueColor(h, 0.5, 1.0)});
            addSlider(pl, Param(base + i), g, true);
        }
        pl->addStretch(1);
        hslTabsStack->addWidget(pw);
    }
    hslTab[0]->setChecked(true);
    cl->addLayout(seg);
    cl->addSpacing(4);
    cl->addWidget(hslTabsStack, 1);
    hslStack->addWidget(cw);
    // grayscale mix
    auto *gw = new QWidget();
    auto *gl = column(gw);
    gl->addWidget(heading(i18nc("raw develop", "Grayscale Mix")));
    auto *gr = new QHBoxLayout();
    gr->addStretch(1);
    auto *ga = new QPushButton(i18nc("raw develop", "Auto"));
    ga->setProperty("role", "link");
    auto *gd = new QPushButton(i18nc("raw develop", "Default"));
    gd->setProperty("role", "link");
    QObject::connect(ga, &QPushButton::clicked, q, [this]() { autoGrayMix(s); syncUi(); changed(false); commit(); });
    QObject::connect(gd, &QPushButton::clicked, q, [this]() { for (int i = 0; i < 8; ++i) s.v[GrayRed + i] = 0; syncUi(); changed(false); commit(); });
    gr->addWidget(ga);
    gr->addWidget(gd);
    gr->addStretch(1);
    gl->addLayout(gr);
    for (int i = 0; i < 8; ++i) addSlider(gl, Param(GrayRed + i), gradient({QColor(40, 40, 40), hueColor(centers[i], 0.35, 0.9)}), true);
    gl->addStretch(1);
    hslStack->addWidget(gw);
    l->addWidget(hslStack, 1);
    return w;
}

QWidget *IsRawDevelopDialog::Private::panelSplit()
{
    auto *w = new QWidget();
    auto *l = column(w);
    const QLinearGradient rainbow = gradient({QColor(255, 0, 0), QColor(255, 255, 0), QColor(0, 255, 0), QColor(0, 255, 255),
                                              QColor(0, 0, 255), QColor(255, 0, 255), QColor(255, 0, 0)});
    l->addWidget(heading(i18nc("raw develop", "Highlights")));
    addSlider(l, StHighHue, rainbow, true);
    addSlider(l, StHighSat);
    l->addSpacing(6);
    addSlider(l, StBalance);
    l->addSpacing(6);
    l->addWidget(heading(i18nc("raw develop", "Shadows")));
    addSlider(l, StShadowHue, rainbow, true);
    addSlider(l, StShadowSat);
    auto *dl = new QHBoxLayout();
    dl->addStretch(1);
    auto *def = new QPushButton(i18nc("raw develop", "Default"));
    def->setProperty("role", "link");
    QObject::connect(def, &QPushButton::clicked, q, [this]() {
        for (int p : {StHighHue, StHighSat, StBalance, StShadowHue, StShadowSat}) s.v[p] = 0;
        syncUi(); changed(false); commit();
    });
    dl->addWidget(def);
    dl->addStretch(1);
    l->addLayout(dl);
    l->addStretch(1);
    return w;
}

QWidget *IsRawDevelopDialog::Private::panelLens()
{
    auto *w = new QWidget();
    auto *l = column(w);
    auto *seg = new QHBoxLayout();
    seg->setSpacing(0);
    auto *prof = new QPushButton(i18nc("raw develop", "Profile"));
    auto *man = new QPushButton(i18nc("raw develop", "Manual"));
    for (QPushButton *b : {prof, man}) { b->setProperty("role", "seg"); b->setCheckable(true); seg->addWidget(b, 1); }
    prof->setChecked(true);
    l->addLayout(seg);
    l->addSpacing(6);
    auto *st = new QStackedWidget();
    QObject::connect(prof, &QPushButton::clicked, q, [=]() { st->setCurrentIndex(0); prof->setChecked(true); man->setChecked(false); });
    QObject::connect(man, &QPushButton::clicked, q, [=]() { st->setCurrentIndex(1); prof->setChecked(false); man->setChecked(true); });
    auto *pw = new QWidget();
    auto *pl = column(pw);
    caBox = new QCheckBox(i18nc("raw develop", "Remove Chromatic Aberration"));
    QObject::connect(caBox, &QCheckBox::toggled, q, [this](bool on) { if (syncing) return; s.removeCA = on; changed(false); commit(); });
    pl->addWidget(caBox);
    auto *ep = new QCheckBox(i18nc("raw develop", "Enable Profile Corrections"));
    ep->setEnabled(false);
    ep->setToolTip(i18nc("raw develop", "Lens profiles come in a later update"));
    pl->addWidget(ep);
    auto *note = new QLabel(i18nc("raw develop", "Lens profiles come in a later update. Use the Manual tab for distortion and vignetting."));
    note->setWordWrap(true);
    note->setStyleSheet(QStringLiteral("color:#999;"));
    pl->addWidget(note);
    pl->addStretch(1);
    st->addWidget(pw);
    auto *mw = new QWidget();
    auto *ml = column(mw);
    ml->addWidget(heading(i18nc("raw develop", "Distortion")));
    addSlider(ml, LensDistortion);
    ml->addSpacing(6);
    ml->addWidget(heading(i18nc("raw develop", "Defringe")));
    addSlider(ml, DefringePurple, gradient({QColor(90, 90, 90), QColor(150, 60, 200)}), true);
    purpleRange = new IsDevRangeSlider(i18nc("raw develop", "Purple Hue"), 0, 100);
    purpleRange->setTrack(gradient({hueColor(240), hueColor(285), hueColor(330)}));
    ml->addWidget(purpleRange);
    addSlider(ml, DefringeGreen, gradient({QColor(90, 90, 90), QColor(60, 180, 70)}), true);
    greenRange = new IsDevRangeSlider(i18nc("raw develop", "Green Hue"), 0, 100);
    greenRange->setTrack(gradient({hueColor(60), hueColor(120), hueColor(180)}));
    ml->addWidget(greenRange);
    QObject::connect(purpleRange, &IsDevRangeSlider::rangeChanged, q, [this](double a, double b) { s.v[DefringePurpleLo] = a; s.v[DefringePurpleHi] = b; changed(true); });
    QObject::connect(greenRange, &IsDevRangeSlider::rangeChanged, q, [this](double a, double b) { s.v[DefringeGreenLo] = a; s.v[DefringeGreenHi] = b; changed(true); });
    QObject::connect(purpleRange, &IsDevRangeSlider::dragFinished, q, [this]() { changed(false); commit(); });
    QObject::connect(greenRange, &IsDevRangeSlider::dragFinished, q, [this]() { changed(false); commit(); });
    ml->addSpacing(6);
    ml->addWidget(heading(i18nc("raw develop", "Vignetting")));
    addSlider(ml, LensVignette);
    addSlider(ml, LensVignetteMid);
    ml->addStretch(1);
    st->addWidget(mw);
    l->addWidget(st, 1);
    return w;
}

QWidget *IsRawDevelopDialog::Private::panelTransform()
{
    auto *w = new QWidget();
    auto *l = column(w);
    auto *note = new QLabel(i18nc("raw develop", "Upright, perspective correction and the Transform tool come in a later update."));
    note->setWordWrap(true);
    note->setStyleSheet(QStringLiteral("color:#aaa;"));
    l->addWidget(note);
    l->addSpacing(8);
    // greyed like PS's own layout so the panel is recognisable
    const QStringList names = {i18nc("raw develop", "Vertical"), i18nc("raw develop", "Horizontal"), i18nc("raw develop", "Rotate"),
                               i18nc("raw develop", "Aspect"), i18nc("raw develop", "Scale"), i18nc("raw develop", "X Offset"),
                               i18nc("raw develop", "Y Offset")};
    for (const QString &n : names) {
        auto *sl = new IsDevSlider(n, -100, 100, 0, 0);
        sl->setEnabled(false);
        l->addWidget(sl);
    }
    l->addStretch(1);
    return w;
}

QWidget *IsRawDevelopDialog::Private::panelEffects()
{
    auto *w = new QWidget();
    auto *l = column(w);
    l->addWidget(heading(i18nc("raw develop", "Grain")));
    for (Param p : {GrainAmount, GrainSize, GrainRoughness}) addSlider(l, p);
    l->addSpacing(6);
    l->addWidget(separator());
    l->addWidget(heading(i18nc("raw develop", "Post Crop Vignetting")));
    auto *row = new QHBoxLayout();
    row->addWidget(new QLabel(i18nc("raw develop", "Style:")));
    pcvStyle = new QComboBox();
    pcvStyle->addItems({i18nc("raw develop", "Highlight Priority"), i18nc("raw develop", "Color Priority"), i18nc("raw develop", "Paint Overlay")});
    QObject::connect(pcvStyle, QOverload<int>::of(&QComboBox::activated), q, [this](int i) { s.pcvStyle = i; updateEnables(); changed(false); commit(); });
    row->addWidget(pcvStyle, 1);
    l->addLayout(row);
    for (Param p : {PcvAmount, PcvMidpoint, PcvRoundness, PcvFeather, PcvHighlights}) addSlider(l, p);
    l->addStretch(1);
    return w;
}

QWidget *IsRawDevelopDialog::Private::panelCalib()
{
    auto *w = new QWidget();
    auto *l = column(w);
    auto *pr = new QHBoxLayout();
    pr->addWidget(new QLabel(i18nc("raw develop", "Process:")));
    auto *proc = new QComboBox();
    proc->addItem(i18nc("raw develop", "Version 1 (Current)"));
    proc->setEnabled(false);
    pr->addWidget(proc, 1);
    l->addLayout(pr);
    l->addSpacing(6);
    l->addWidget(heading(i18nc("raw develop", "Shadows")));
    addSlider(l, CalShadowTint, gradient({QColor(63, 174, 76), QColor(216, 216, 216), QColor(194, 79, 196)}), true);
    l->addWidget(heading(i18nc("raw develop", "Red Primary")));
    addSlider(l, CalRedHue, gradient({hueColor(330), hueColor(0), hueColor(30)}), true);
    addSlider(l, CalRedSat, gradient({QColor(154, 154, 154), hueColor(0)}), true);
    l->addWidget(heading(i18nc("raw develop", "Green Primary")));
    addSlider(l, CalGreenHue, gradient({hueColor(90), hueColor(120), hueColor(150)}), true);
    addSlider(l, CalGreenSat, gradient({QColor(154, 154, 154), hueColor(120)}), true);
    l->addWidget(heading(i18nc("raw develop", "Blue Primary")));
    addSlider(l, CalBlueHue, gradient({hueColor(210), hueColor(240), hueColor(270)}), true);
    addSlider(l, CalBlueSat, gradient({QColor(154, 154, 154), hueColor(240)}), true);
    l->addStretch(1);
    return w;
}

QWidget *IsRawDevelopDialog::Private::panelPresets()
{
    auto *w = new QWidget();
    auto *l = column(w);
    presetList = new QListWidget();
    l->addWidget(presetList, 1);
    auto *row = new QHBoxLayout();
    auto *add = new QPushButton(i18nc("raw develop", "New Preset..."));
    auto *del = new QPushButton(i18nc("raw develop", "Delete"));
    auto *imp = new QPushButton(i18nc("raw develop", "Import..."));
    for (QPushButton *b : {add, del, imp}) { b->setStyleSheet(QStringLiteral("min-width:0;padding:4px 8px;")); row->addWidget(b); }
    l->addLayout(row);
    QObject::connect(presetList, &QListWidget::itemClicked, q, [this](QListWidgetItem *it) {
        QFile f(it->data(Qt::UserRole).toString());
        if (!f.open(QIODevice::ReadOnly)) return;
        setAll(fromText(QString::fromUtf8(f.readAll()), raw()));
    });
    QObject::connect(add, &QPushButton::clicked, q, [this]() {
        bool ok = false;
        const QString name = QInputDialog::getText(q, i18nc("raw develop", "New Preset"), i18nc("raw develop", "Name:"),
                                                   QLineEdit::Normal, i18nc("raw develop", "Preset"), &ok).trimmed();
        if (!ok || name.isEmpty()) return;
        QString safe = name;
        safe.replace(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|]")), QStringLiteral("_"));
        QFile f(presetsDir() + QLatin1Char('/') + safe + QStringLiteral(".isdev"));
        if (f.open(QIODevice::WriteOnly)) f.write(toText(s).toUtf8());
        refreshPresets();
    });
    QObject::connect(del, &QPushButton::clicked, q, [this]() {
        if (QListWidgetItem *it = presetList->currentItem()) { QFile::remove(it->data(Qt::UserRole).toString()); refreshPresets(); }
    });
    QObject::connect(imp, &QPushButton::clicked, q, [this]() {
        const QStringList files = QFileDialog::getOpenFileNames(q, i18nc("raw develop", "Import Presets"), QString(),
                                                                i18nc("raw develop", "Settings (*.isdev *.xmp)"));
        for (const QString &fn : files) {
            QFile f(fn);
            if (!f.open(QIODevice::ReadOnly)) continue;
            const QByteArray data = f.readAll();
            Settings t(false);
            if (fn.endsWith(QLatin1String(".xmp"), Qt::CaseInsensitive)) { if (!readXmpSettings(data.toStdString(), t)) continue; }
            else t = fromText(QString::fromUtf8(data), false);
            QFile o(presetsDir() + QLatin1Char('/') + QFileInfo(fn).completeBaseName() + QStringLiteral(".isdev"));
            if (o.open(QIODevice::WriteOnly)) o.write(toText(t).toUtf8());
        }
        refreshPresets();
    });
    refreshPresets();
    return w;
}

void IsRawDevelopDialog::Private::refreshPresets()
{
    if (!presetList) return;
    presetList->clear();
    const QFileInfoList files = QDir(presetsDir()).entryInfoList({QStringLiteral("*.isdev")}, QDir::Files, QDir::Name);
    for (const QFileInfo &fi : files) {
        auto *it = new QListWidgetItem(fi.completeBaseName());
        it->setData(Qt::UserRole, fi.absoluteFilePath());
        presetList->addItem(it);
    }
}

QWidget *IsRawDevelopDialog::Private::panelSnapshots()
{
    auto *w = new QWidget();
    auto *l = column(w);
    snapshotList = new QListWidget();
    l->addWidget(snapshotList, 1);
    auto *row = new QHBoxLayout();
    auto *add = new QPushButton(i18nc("raw develop", "New Snapshot..."));
    auto *del = new QPushButton(i18nc("raw develop", "Delete"));
    for (QPushButton *b : {add, del}) { b->setStyleSheet(QStringLiteral("min-width:0;padding:4px 8px;")); row->addWidget(b); }
    l->addLayout(row);
    QObject::connect(add, &QPushButton::clicked, q, [this]() {
        bool ok = false;
        const QString name = QInputDialog::getText(q, i18nc("raw develop", "New Snapshot"), i18nc("raw develop", "Name:"),
                                                   QLineEdit::Normal, i18nc("raw develop", "Snapshot %1", snapshots.size() + 1), &ok).trimmed();
        if (!ok || name.isEmpty()) return;
        snapshots << qMakePair(name, s);
        snapshotList->addItem(name);
    });
    QObject::connect(del, &QPushButton::clicked, q, [this]() {
        const int r = snapshotList->currentRow();
        if (r < 0) return;
        snapshots.removeAt(r);
        delete snapshotList->takeItem(r);
    });
    QObject::connect(snapshotList, &QListWidget::itemClicked, q, [this](QListWidgetItem *it) {
        const int r = snapshotList->row(it);
        if (r >= 0 && r < snapshots.size()) setAll(snapshots[r].second);
    });
    return w;
}

void IsRawDevelopDialog::Private::buildPanelMenu()
{
    panelMenu = new QMenu(q);
    panelMenu->addAction(i18nc("raw develop menu", "Image Settings"), q, [this]() { setAll(atOpen); });
    panelMenu->addAction(i18nc("raw develop menu", "Raw Develop Defaults"), q, [this]() { setAll(savedDefaults(raw())); });
    panelMenu->addAction(i18nc("raw develop menu", "Previous Conversion"), q, [this]() {
        const QString t = configGroup().readEntry("Previous", QString());
        if (!t.isEmpty()) setAll(fromText(t, raw()));
    });
    panelMenu->addSeparator();
    panelMenu->addAction(i18nc("raw develop menu", "Load Settings..."), q, [this]() {
        const QString fn = QFileDialog::getOpenFileName(q, i18nc("raw develop", "Load Settings"), QString(), i18nc("raw develop", "Settings (*.isdev *.xmp)"));
        if (fn.isEmpty()) return;
        QFile f(fn);
        if (!f.open(QIODevice::ReadOnly)) return;
        const QByteArray data = f.readAll();
        if (fn.endsWith(QLatin1String(".xmp"), Qt::CaseInsensitive)) { Settings t = s; if (readXmpSettings(data.toStdString(), t)) setAll(t); }
        else setAll(fromText(QString::fromUtf8(data), raw()));
    });
    panelMenu->addAction(i18nc("raw develop menu", "Save Settings..."), q, [this]() {
        const QString fn = QFileDialog::getSaveFileName(q, i18nc("raw develop", "Save Settings"), QString(), i18nc("raw develop", "Settings (*.isdev)"));
        if (fn.isEmpty()) return;
        QFile f(fn.endsWith(QLatin1String(".isdev")) ? fn : fn + QStringLiteral(".isdev"));
        if (f.open(QIODevice::WriteOnly)) f.write(toText(s).toUtf8());
    });
    panelMenu->addSeparator();
    panelMenu->addAction(i18nc("raw develop menu", "Save New Raw Develop Defaults"), q, [this]() {
        KConfigGroup g = configGroup();
        g.writeEntry(raw() ? "DefaultsRaw" : "Defaults", toText(s));
        g.sync();
    });
    panelMenu->addAction(i18nc("raw develop menu", "Reset Raw Develop Defaults"), q, [this]() {
        KConfigGroup g = configGroup();
        g.deleteEntry(raw() ? "DefaultsRaw" : "Defaults");
        g.sync();
    });
}

// ============================================================================ state

void IsRawDevelopDialog::Private::showPanel(int i)
{
    if (i < 0 || i >= PanelCount) return;
    stack->setCurrentIndex(i);
    tabs[i]->setChecked(true);
}

void IsRawDevelopDialog::Private::setTool(int t)
{
    view->setTool(IsDevView::Tool(t));
    toolButtons[t]->setChecked(true);
    if (t == IsDevView::Targeted) {
        const QStringList kinds = {i18nc("raw develop tat", "Parametric Curve"), i18nc("raw develop tat", "Hue"), i18nc("raw develop tat", "Saturation"),
                                   i18nc("raw develop tat", "Luminance"), i18nc("raw develop tat", "Grayscale Mix")};
        toolButtons[4]->setToolTip(i18nc("raw develop tool", "Targeted Adjustment Tool (T): %1", kinds[tatMode]));
    }
}

void IsRawDevelopDialog::Private::syncUi()
{
    syncing = true;
    for (auto it = sliders.begin(); it != sliders.end(); ++it) it.value()->setValue(s.v[it.key()]);
    if (colorRadio) { colorRadio->setChecked(s.treatment == Color); bwRadio->setChecked(s.treatment == BlackWhite); }
    if (profileCombo) profileCombo->setCurrentIndex(s.profile);
    if (wbCombo) wbCombo->setCurrentIndex(s.wbMode);
    if (grayBox) grayBox->setChecked(s.treatment == BlackWhite);
    if (hslStack) hslStack->setCurrentIndex(s.treatment == BlackWhite ? 1 : 0);
    if (caBox) caBox->setChecked(s.removeCA);
    if (pcvStyle) pcvStyle->setCurrentIndex(s.pcvStyle);
    if (purpleRange) purpleRange->setValues(s.v[DefringePurpleLo], s.v[DefringePurpleHi]);
    if (greenRange) greenRange->setValues(s.v[DefringeGreenLo], s.v[DefringeGreenHi]);
    if (paraCurve) {
        paraCurve->setCurve(curveForDisplay(s, 256, false));
        paraCurve->setSplits(s.v[PcSplit1], s.v[PcSplit2], s.v[PcSplit3]);
    }
    if (pointCurve) {
        const int ch = pointChannel->currentIndex();
        const QColor cols[4] = {QColor(230, 230, 230), QColor(230, 80, 70), QColor(80, 200, 90), QColor(90, 130, 240)};
        pointCurve->setPoints(s.curve[ch], cols[ch]);
        int preset = 3;
        for (int k = 0; k < 3; ++k) if (s.curve[0] == curvePreset(CurvePreset(k))) preset = k;
        pointPreset->setCurrentIndex(preset);
    }
    updateEnables();
    syncing = false;
}

void IsRawDevelopDialog::Private::updateEnables()
{
    auto en = [this](Param p, bool on) { if (sliders.contains(p)) sliders[p]->setEnabled(on); };
    en(NrLumDetail, s.v[NrLuminance] > 0);
    en(NrLumContrast, s.v[NrLuminance] > 0);
    en(NrColorDetail, s.v[NrColor] > 0);
    en(NrColorSmooth, s.v[NrColor] > 0);
    en(GrainSize, s.v[GrainAmount] > 0);
    en(GrainRoughness, s.v[GrainAmount] > 0);
    const bool pcv = s.v[PcvAmount] != 0;
    for (Param p : {PcvMidpoint, PcvRoundness, PcvFeather}) en(p, pcv);
    en(PcvHighlights, pcv && s.v[PcvAmount] < 0 && s.pcvStyle == HighlightPriority);
    en(LensVignetteMid, s.v[LensVignette] != 0);
    en(StBalance, s.v[StHighSat] > 0 || s.v[StShadowSat] > 0);
    // Vibrance/Saturation/HSL colour do nothing in black & white
    const bool color = s.treatment == Color && s.profile != ProfileMonochrome;
    en(Vibrance, color);
    en(Saturation, color);
    if (purpleRange) purpleRange->setEnabled(s.v[DefringePurple] > 0);
    if (greenRange) greenRange->setEnabled(s.v[DefringeGreen] > 0);
}

void IsRawDevelopDialog::Private::changed(bool draft)
{
    if (syncing) return;
    if (paraCurve) {
        paraCurve->setCurve(curveForDisplay(s, 256, false));
        paraCurve->setSplits(s.v[PcSplit1], s.v[PcSplit2], s.v[PcSplit3]);
    }
    updateEnables();
    renderAfter(draft);
    if (!draft) regionTimer->start();
}

void IsRawDevelopDialog::Private::commit()
{
    if (s == committed) return;
    undo.push_back(committed);
    if (undo.size() > 100) undo.erase(undo.begin());
    redo.clear();
    committed = s;
}

void IsRawDevelopDialog::Private::setAll(const Settings &n)
{
    s = n;
    syncUi();
    changed(false);
    commit();
}

void IsRawDevelopDialog::Private::doUndo()
{
    if (undo.empty()) return;
    redo.push_back(s);
    s = undo.back();
    undo.pop_back();
    committed = s;
    syncUi();
    changed(false);
}

void IsRawDevelopDialog::Private::doRedo()
{
    if (redo.empty()) return;
    undo.push_back(s);
    s = redo.back();
    redo.pop_back();
    committed = s;
    syncUi();
    changed(false);
}

void IsRawDevelopDialog::Private::updateZoomCombo()
{
    QSignalBlocker b(zoomCombo);
    if (view->isFit()) { zoomCombo->setCurrentIndex(0); return; }
    const double z = view->zoom();
    int best = 1;
    for (int i = 1; i < zoomCombo->count(); ++i)
        if (std::abs(zoomCombo->itemData(i).toDouble() - z) < std::abs(zoomCombo->itemData(best).toDouble() - z)) best = i;
    zoomCombo->setCurrentIndex(best);
    zoomCombo->setItemText(best, QStringLiteral("%1%").arg(z * 100, 0, 'f', z < 0.1 ? 1 : 0));
}

void IsRawDevelopDialog::Private::updateSamplers()
{
    while (QLayoutItem *it = samplerLayout->takeAt(0)) { delete it->widget(); delete it; }
    if (samplers.isEmpty()) { samplerBar->hide(); return; }
    for (int i = 0; i < samplers.size(); ++i) {
        QString t = QStringLiteral("%1  ---").arg(i + 1);
        if (!afterImage.isNull()) {
            const QColor c = afterImage.pixelColor(qBound(0, int(samplers[i].x() * afterScale), afterImage.width() - 1),
                                                   qBound(0, int(samplers[i].y() * afterScale), afterImage.height() - 1));
            t = QStringLiteral("%1   R %2  G %3  B %4").arg(i + 1).arg(c.red()).arg(c.green()).arg(c.blue());
        }
        auto *lab = new QLabel(t);
        lab->setStyleSheet(QStringLiteral("color:#ddd;font-size:11px;margin-right:14px;"));
        samplerLayout->addWidget(lab);
    }
    samplerLayout->addStretch(1);
    auto *clear = new QPushButton(i18nc("raw develop", "Clear Samplers"));
    clear->setStyleSheet(QStringLiteral("min-width:0;padding:2px 8px;"));
    QObject::connect(clear, &QPushButton::clicked, q, [this]() { samplers.clear(); view->setSamplers(samplers); QTimer::singleShot(0, q, [this]() { updateSamplers(); }); });
    samplerLayout->addWidget(clear);
    samplerBar->show();
}

// ============================================================================ rendering

void IsRawDevelopDialog::Private::renderAfter(bool draft)
{
    if (!analysis || !proxy) return;
    const int gen = ++(*afterGen);
    auto counter = afterGen;
    std::shared_ptr<const Pixels> px = (draft && draft_ok()) ? this->draft : proxy;
    const Settings st = s;
    const ViewMode vm = altMode;
    const QSize fullSize = full;
    auto an = analysis;
    const bool sh = clipSh, hi = clipHi;
    const double scale = double(px->w) / full.width();
    QPointer<IsRawDevelopDialog> guard(q);
    (void)QtConcurrent::run([=]() {
        auto cancelled = [counter, gen]() { return counter->load() != gen; };
        if (cancelled()) return;
        RenderOut r = renderJob(*px, QPointF(0, 0), scale, fullSize, *an, st, vm, QRect(0, 0, px->w, px->h), sh, hi, true, cancelled);
        if (cancelled()) return;
        QMetaObject::invokeMethod(qApp, [=]() {
            if (!guard || counter->load() != gen) return;
            Private *dd = guard->d.get();
            dd->afterImage = r.img;
            dd->afterScale = scale;
            dd->view->setAfter(r.img, r.clip);
            dd->hist->setData(r.hist);
            if (dd->paraCurve) dd->paraCurve->setHistogram(r.lum);
            if (dd->pointCurve) dd->pointCurve->setHistogram(r.lum);
            if (!dd->samplers.isEmpty()) dd->updateSamplers();
        }, Qt::QueuedConnection);
    });
}

void IsRawDevelopDialog::Private::renderBefore()
{
    if (!analysis || !proxy) return;
    const bool needed = view->layoutMode() != IsDevView::Single || !previewBox->isChecked();
    if (!needed) return;
    if (beforeValid && beforeRendered == before) { regionTimer->start(); return; }
    const int gen = ++(*beforeGen);
    auto counter = beforeGen;
    auto px = proxy;
    const Settings st = before;
    const QSize fullSize = full;
    auto an = analysis;
    const double scale = double(px->w) / full.width();
    QPointer<IsRawDevelopDialog> guard(q);
    (void)QtConcurrent::run([=]() {
        auto cancelled = [counter, gen]() { return counter->load() != gen; };
        RenderOut r = renderJob(*px, QPointF(0, 0), scale, fullSize, *an, st, ViewNormal, QRect(0, 0, px->w, px->h), false, false, false, cancelled);
        if (cancelled()) return;
        QMetaObject::invokeMethod(qApp, [=]() {
            if (!guard || counter->load() != gen) return;
            guard->d->view->setBefore(r.img);
            guard->d->beforeRendered = st;
            guard->d->beforeValid = true;
        }, Qt::QueuedConnection);
    });
    regionTimer->start();
}

bool IsRawDevelopDialog::Private::needRegion() const
{
    if (!proxy || !provider) return false;
    const double ps = double(proxy->w) / full.width();
    return view->devicePixelZoom() > ps * 1.05;
}

void IsRawDevelopDialog::Private::renderRegion()
{
    if (!analysis) return;
    if (!needRegion()) { view->clearRegion(); return; }
    const int gen = ++(*regionGen);
    auto counter = regionGen;
    const double scale = qMin(1.0, view->devicePixelZoom());
    QRectF vis = view->visibleImageRect();
    vis.adjust(-vis.width() * 0.05, -vis.height() * 0.05, vis.width() * 0.05, vis.height() * 0.05);
    const QRect R = vis.toAlignedRect().intersected(QRect(QPoint(0, 0), full));
    if (R.isEmpty()) return;
    const Settings st = s, bst = before;
    const bool wantBefore = view->layoutMode() != IsDevView::Single || !previewBox->isChecked();
    const QSize fullSize = full;
    auto an = analysis;
    auto prov = provider;
    const ViewMode vm = altMode;
    const bool sh = clipSh, hi = clipHi;
    QPointer<IsRawDevelopDialog> guard(q);
    (void)QtConcurrent::run([=]() {
        auto cancelled = [counter, gen]() { return counter->load() != gen; };
        // fetch with the margin the settings need (neighbourhoods + lens geometry)
        const Prepared pp = prepare(st, *an);
        const Frame f{double(fullSize.width()), double(fullSize.height()), scale};
        double extra = margin(pp, f) / scale + 2;
        if (pp.needsGeometry)
            extra += std::hypot(fullSize.width(), fullSize.height()) / 2 * (std::abs(st.v[LensDistortion]) / 100.0 * 0.15 + 0.005);
        const QRect F = R.adjusted(-int(extra), -int(extra), int(extra), int(extra)).intersected(QRect(QPoint(0, 0), fullSize));
        Pixels px;
        if (cancelled() || !prov(F, scale, px)) return;
        const QRect out(int(std::floor(R.x() * scale)), int(std::floor(R.y() * scale)),
                        int(std::ceil(R.width() * scale)), int(std::ceil(R.height() * scale)));
        RenderOut a = renderJob(px, F.topLeft(), scale, fullSize, *an, st, vm, out, sh, hi, false, cancelled);
        if (cancelled()) return;
        RenderOut b;
        if (wantBefore) b = renderJob(px, F.topLeft(), scale, fullSize, *an, bst, ViewNormal, out, false, false, false, cancelled);
        if (cancelled()) return;
        const QRectF shown(out.x() / scale, out.y() / scale, out.width() / scale, out.height() / scale);
        QMetaObject::invokeMethod(qApp, [=]() {
            if (!guard || counter->load() != gen) return;
            guard->d->view->setRegion(shown, a.img, b.img, a.clip);
        }, Qt::QueuedConnection);
    });
}

// ============================================================================ dialog

IsRawDevelopDialog::IsRawDevelopDialog(Mode mode, QWidget *parent)
    : QDialog(parent), d(new Private)
{
    d->q = this;
    d->mode = mode;
    d->s = Settings(mode == OpenMode);
    d->before = d->atOpen = d->committed = d->s;
    setWindowFlags(windowFlags() | Qt::WindowMaximizeButtonHint | Qt::WindowMinimizeButtonHint);
    d->build();
    d->showPanel(PBasic);
    d->syncUi();
    if (QScreen *sc = screen()) {
        const QRect a = sc->availableGeometry();
        resize(int(a.width() * 0.86), int(a.height() * 0.88));
    } else {
        resize(1400, 900);
    }
}

IsRawDevelopDialog::~IsRawDevelopDialog()
{
    // stop pending renders from touching us
    ++(*d->afterGen);
    ++(*d->beforeGen);
    ++(*d->regionGen);
}

bool IsRawDevelopDialog::Private::draft_ok() const { return draft && draft->w > 0; }

void IsRawDevelopDialog::setImage(const QSize &fullSize, Pixels proxy, RegionProvider provider)
{
    d->full = fullSize;
    auto p = std::make_shared<Pixels>(std::move(proxy));
    d->proxy = p;
    d->draft = std::make_shared<Pixels>(scaled(p->bgra.data(), p->w, p->h, std::max(p->w, p->h) / 2));
    d->provider = std::move(provider);
    d->analysis = std::make_shared<Analysis>(analyse(viewOf(*p, 0, 0)));
    d->view->setImageSize(fullSize);
    if (d->workflowLink) setSixteenBit(d->sixteen);
    d->renderAfter(false);
}

void IsRawDevelopDialog::setInfo(const Info &info)
{
    d->info = info;
    QStringList parts;
    if (!info.fileName.isEmpty()) parts << QFileInfo(info.fileName).fileName();
    if (!info.camera.isEmpty()) parts << info.camera;
    if (!info.shot.isEmpty()) parts << info.shot;
    d->fileLabel->setText(parts.join(QStringLiteral("  ·  ")));
    d->shot->setText(info.shot);
}

void IsRawDevelopDialog::setSettings(const Settings &s)
{
    d->s = d->before = d->atOpen = d->committed = s;
    d->undo.clear();
    d->redo.clear();
    d->syncUi();
    d->renderAfter(false);
}

Settings IsRawDevelopDialog::settings() const { return d->s; }
IsRawDevelopDialog::OpenResult IsRawDevelopDialog::openResult() const { return d->result; }
bool IsRawDevelopDialog::sixteenBit() const { return d->sixteen; }

void IsRawDevelopDialog::setSixteenBit(bool on)
{
    d->sixteen = on;
    if (d->workflowLink && !d->full.isEmpty())
        d->workflowLink->setText(QStringLiteral("sRGB IEC61966-2.1; %1 bit; %2 by %3 (%4MP)")
                                     .arg(on ? 16 : 8).arg(d->full.width()).arg(d->full.height())
                                     .arg(d->full.width() * double(d->full.height()) / 1e6, 0, 'f', 1));
}

void IsRawDevelopDialog::showEvent(QShowEvent *e)
{
    QDialog::showEvent(e);
    d->okButton->setFocus();
}

void IsRawDevelopDialog::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Space && !e->isAutoRepeat()) { d->view->setTemporaryTool(IsDevView::Hand); return; }
    if (e->key() == Qt::Key_Alt) { d->cancelButton->setText(i18nc("raw develop", "Reset")); if (d->mode == OpenMode) d->okButton->setText(i18nc("raw develop", "Open Copy")); }
    if (e->key() == Qt::Key_Shift && !e->isAutoRepeat() && d->view->underMouse()) d->view->setTemporaryTool(IsDevView::WhiteBalance);
    if (e->key() == Qt::Key_Control && !e->isAutoRepeat() && d->view->underMouse()) d->view->setTemporaryTool(IsDevView::Zoom);
    if (e->key() == Qt::Key_Escape) { d->result = Cancelled; reject(); return; }
    if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) { d->result = OpenImage; accept(); return; }
    QDialog::keyPressEvent(e);
}

void IsRawDevelopDialog::keyReleaseEvent(QKeyEvent *e)
{
    if ((e->key() == Qt::Key_Space || e->key() == Qt::Key_Shift || e->key() == Qt::Key_Control) && !e->isAutoRepeat())
        d->view->setTemporaryTool(-1);
    if (e->key() == Qt::Key_Alt) { d->cancelButton->setText(i18nc("raw develop", "Cancel")); if (d->mode == OpenMode) d->okButton->setText(i18nc("raw develop", "Open Image")); }
    QDialog::keyReleaseEvent(e);
}

bool IsRawDevelopDialog::eventFilter(QObject *o, QEvent *e)
{
    if (e->type() == QEvent::MouseButtonDblClick) {
        if (o == d->toolButtons[0]) { d->view->setZoom(1.0); return true; }
        if (o == d->toolButtons[1]) { d->view->setZoom(0); return true; }
        if (o == d->toolButtons[2]) {   // double-click White Balance = As Shot
            d->s.v[Temperature] = 0; d->s.v[Tint] = 0; d->s.wbMode = WbAsShot;
            d->syncUi(); d->changed(false); d->commit();
            return true;
        }
    }
    return QDialog::eventFilter(o, e);
}

// ============================================================================ helpers

IsRawDevelopDialog::Pixels IsRawDevelopDialog::scaled(const quint16 *bgra, int w, int h, int maxSide)
{
    const double sc = std::min(1.0, double(maxSide) / std::max(1, std::max(w, h)));
    if (sc >= 1.0) {
        Pixels p;
        p.w = w; p.h = h;
        p.bgra.assign(bgra, bgra + size_t(w) * h * 4);
        return p;
    }
    return scaleArea(bgra, w, h, QRect(0, 0, w, h), sc);
}

Settings IsRawDevelopDialog::fromConfiguration(const KisPropertiesConfiguration *config, bool raw)
{
    std::map<std::string, std::string> m;
    if (config) {
        const QMap<QString, QVariant> props = config->getProperties();
        for (auto it = props.begin(); it != props.end(); ++it) m[it.key().toStdString()] = it.value().toString().toStdString();
    }
    return Settings::fromMap(m, raw);
}

void IsRawDevelopDialog::toConfiguration(const Settings &s, KisPropertiesConfiguration *config)
{
    if (!config) return;
    const auto m = s.toMap();
    for (const auto &kv : m) config->setProperty(QString::fromStdString(kv.first), QString::fromStdString(kv.second));
}

QString IsRawDevelopDialog::toText(const Settings &s)
{
    QString out = QStringLiteral("# ImageStudio Raw Develop settings\n");
    for (const auto &kv : s.toMap()) out += QString::fromStdString(kv.first) + QLatin1Char('=') + QString::fromStdString(kv.second) + QLatin1Char('\n');
    return out;
}

Settings IsRawDevelopDialog::fromText(const QString &text, bool raw)
{
    std::map<std::string, std::string> m;
    for (const QString &line : text.split(QLatin1Char('\n'))) {
        const QString t = line.trimmed();
        if (t.isEmpty() || t.startsWith(QLatin1Char('#'))) continue;
        const int eq = t.indexOf(QLatin1Char('='));
        if (eq <= 0) continue;
        m[t.left(eq).trimmed().toStdString()] = t.mid(eq + 1).trimmed().toStdString();
    }
    return Settings::fromMap(m, raw);
}

Settings IsRawDevelopDialog::savedDefaults(bool raw)
{
    const QString t = configGroup().readEntry(raw ? "DefaultsRaw" : "Defaults", QString());
    return t.isEmpty() ? Settings(raw) : fromText(t, raw);
}

void IsRawDevelopDialog::rememberPrevious(const Settings &s)
{
    KConfigGroup g = configGroup();
    g.writeEntry("Previous", toText(s));
    g.sync();
}

bool IsRawDevelopDialog::runFilter(QWidget *parent, KisPaintDeviceSP device, const QRect &imageBounds, Settings &io)
{
    if (!device || imageBounds.isEmpty()) return false;
    const KoColorSpace *cs = device->colorSpace();
    const KoColorSpace *work = (cs->colorModelId() == RGBAColorModelID)
        ? KoColorSpaceRegistry::instance()->colorSpace(RGBAColorModelID.id(), Integer16BitsColorDepthID.id(), cs->profile())
        : KoColorSpaceRegistry::instance()->rgb16();
    if (!work) work = KoColorSpaceRegistry::instance()->rgb16();
    const QPoint origin = imageBounds.topLeft();

    // reads an area of the layer (image coordinates relative to the bounds) at a scale, in row blocks
    RegionProvider provider = [device, cs, work, origin](const QRect &r, double scale, Pixels &out) -> bool {
        if (r.isEmpty()) return false;
        const auto intent = KoColorConversionTransformation::internalRenderingIntent();
        const auto flags = KoColorConversionTransformation::internalConversionFlags();
        const int ps = int(cs->pixelSize());
        if (scale >= 0.999) {
            out.w = r.width(); out.h = r.height();
            out.bgra.resize(size_t(out.w) * out.h * 4);
            std::vector<quint8> raw(size_t(out.w) * out.h * ps);
            device->readBytes(raw.data(), r.translated(origin));
            cs->convertPixelsTo(raw.data(), reinterpret_cast<quint8 *>(out.bgra.data()), work, quint32(out.w) * out.h, intent, flags);
            return true;
        }
        out.w = std::max(1, int(std::ceil(r.width() * scale)));
        out.h = std::max(1, int(std::ceil(r.height() * scale)));
        out.bgra.assign(size_t(out.w) * out.h * 4, 0);
        const double inv = 1.0 / scale;
        const int block = std::max(1, int(256 / std::max(1.0, inv)));   // output rows per read
        for (int j0 = 0; j0 < out.h; j0 += block) {
            const int j1 = std::min(out.h, j0 + block);
            const int y0 = r.top() + int(j0 * inv), y1 = std::min(r.bottom() + 1, r.top() + int(j1 * inv) + 1);
            const QRect band(r.left(), y0, r.width(), std::max(1, y1 - y0));
            std::vector<quint8> raw(size_t(band.width()) * band.height() * ps);
            std::vector<quint16> conv(size_t(band.width()) * band.height() * 4);
            device->readBytes(raw.data(), band.translated(origin));
            cs->convertPixelsTo(raw.data(), reinterpret_cast<quint8 *>(conv.data()), work, quint32(band.width()) * band.height(), intent, flags);
            Pixels part = scaleArea(conv.data(), band.width(), band.height(),
                                    QRect(0, 0, band.width(), band.height()), scale);
            for (int j = j0; j < j1; ++j) {
                const int pj = std::min(part.h - 1, int((r.top() + j * inv - y0) * scale));
                std::memcpy(out.bgra.data() + size_t(j) * out.w * 4, part.bgra.data() + size_t(std::max(0, pj)) * part.w * 4,
                            sizeof(quint16) * size_t(std::min(out.w, part.w)) * 4);
            }
        }
        return true;
    };

    QApplication::setOverrideCursor(Qt::WaitCursor);
    const QSize full = imageBounds.size();
    const double proxyScale = std::min(1.0, 2048.0 / std::max(full.width(), full.height()));
    Pixels proxy;
    provider(QRect(QPoint(0, 0), full), proxyScale, proxy);
    IsRawDevelopDialog dlg(FilterMode, parent);
    dlg.setImage(full, std::move(proxy), provider);
    dlg.setSettings(io);
    QApplication::restoreOverrideCursor();
    if (dlg.exec() != QDialog::Accepted) return false;
    io = dlg.settings();
    rememberPrevious(io);
    return true;
}
