/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "IsExportAsDialog.h"

#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QSlider>
#include <QSpinBox>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <klocalizedstring.h>

using namespace IsExport;

namespace {

const int kThumb = 52;
const int kRowHeight = 70;

void drawChecker(QPainter &p, const QRect &r, int cell = 6)
{
    p.save();
    p.setClipRect(r);
    p.fillRect(r, QColor(255, 255, 255));
    for (int y = r.top(); y < r.bottom(); y += cell) {
        for (int x = r.left() + (((y - r.top()) / cell) % 2) * cell; x < r.right(); x += 2 * cell) {
            p.fillRect(QRect(x, y, cell, cell), QColor(204, 204, 204));
        }
    }
    p.restore();
}

QRect fitted(const QSize &image, const QRect &box)
{
    if (image.isEmpty()) return QRect();
    QSize s = image.scaled(box.size(), Qt::KeepAspectRatio);
    if (image.width() <= box.width() && image.height() <= box.height()) s = image;
    return QRect(box.center().x() - s.width() / 2 + 1, box.center().y() - s.height() / 2 + 1, s.width(), s.height());
}

/// Thumbnail + name + "PNG · 1200 x 800" rows of the asset list
class AssetDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override
    {
        return QSize(200, kRowHeight);
    }
    void paint(QPainter *p, const QStyleOptionViewItem &opt, const QModelIndex &index) const override
    {
        p->save();
        const bool selected = opt.state & QStyle::State_Selected;
        p->fillRect(opt.rect, selected ? QColor(83, 83, 83) : opt.palette.color(QPalette::Base));
        const QRect thumbBox(opt.rect.left() + 10, opt.rect.top() + (kRowHeight - kThumb) / 2, kThumb, kThumb);
        const QImage thumb = index.data(Qt::DecorationRole).value<QImage>();
        const QRect t = fitted(thumb.size(), thumbBox);
        if (!t.isEmpty()) {
            drawChecker(*p, t, 4);
            p->setRenderHint(QPainter::SmoothPixmapTransform);
            p->drawImage(t, thumb);
            p->setPen(QColor(30, 30, 30));
            p->drawRect(t.adjusted(0, 0, -1, -1));
        }
        const QRect text(thumbBox.right() + 10, opt.rect.top() + 14, opt.rect.width() - kThumb - 28, 40);
        QFont f = opt.font;
        p->setFont(f);
        p->setPen(opt.palette.color(QPalette::Text));
        const QString name = p->fontMetrics().elidedText(index.data(Qt::DisplayRole).toString(), Qt::ElideRight, text.width());
        p->drawText(text, Qt::AlignLeft | Qt::AlignTop, name);
        f.setPixelSize(qMax(9, f.pixelSize() > 0 ? f.pixelSize() - 1 : 11));
        p->setFont(f);
        p->setPen(QColor(160, 160, 160));
        p->drawText(text.adjusted(0, 20, 0, 0), Qt::AlignLeft | Qt::AlignTop, index.data(Qt::UserRole).toString());
        p->setPen(QColor(48, 48, 48));
        p->drawLine(opt.rect.bottomLeft(), opt.rect.bottomRight());
        p->restore();
    }
};

QIcon handIcon(const QColor &c)
{
    QPixmap pm(32, 32);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(c, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    QPainterPath h;
    // a simple open hand: palm and four fingers
    h.moveTo(9, 18); h.lineTo(9, 10); h.quadTo(9, 8, 11, 8); h.quadTo(13, 8, 13, 10); h.lineTo(13, 16);
    h.moveTo(13, 9); h.lineTo(13, 7); h.quadTo(13, 5, 15, 5); h.quadTo(17, 5, 17, 7); h.lineTo(17, 16);
    h.moveTo(17, 8); h.quadTo(17, 6, 19, 6); h.quadTo(21, 6, 21, 8); h.lineTo(21, 17);
    h.moveTo(21, 11); h.quadTo(21, 9, 23, 9); h.quadTo(25, 9, 25, 11); h.lineTo(25, 19);
    h.quadTo(25, 27, 17, 27); h.quadTo(12, 27, 9, 22); h.lineTo(6, 16); h.quadTo(5, 14, 7, 13.5); h.quadTo(8.5, 13.5, 9, 15);
    p.drawPath(h);
    return QIcon(pm);
}

QIcon zoomIcon(const QColor &c)
{
    QPixmap pm(32, 32);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(c, 2.0));
    p.drawEllipse(QPointF(13.5, 13.5), 7.5, 7.5);
    p.setPen(QPen(c, 3.2, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(19.5, 19.5), QPointF(26, 26));
    p.setPen(QPen(c, 1.8));
    p.drawLine(QPointF(10, 13.5), QPointF(17, 13.5));
    p.drawLine(QPointF(13.5, 10), QPointF(13.5, 17));
    return QIcon(pm);
}

QSpinBox *pixelField()
{
    QSpinBox *s = new QSpinBox();
    s->setRange(1, 30000);
    s->setButtonSymbols(QAbstractSpinBox::NoButtons);
    s->setAlignment(Qt::AlignRight);
    s->setFixedWidth(78);
    s->setKeyboardTracking(false);
    return s;
}

QLabel *rowLabel(const QString &text)
{
    QLabel *l = new QLabel(text);
    l->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    l->setMinimumWidth(62);
    return l;
}

QLabel *unitLabel()
{
    QLabel *l = new QLabel(QStringLiteral("px"));
    l->setStyleSheet(QStringLiteral("color: #a8a8a8;"));
    return l;
}

QString cacheKey(int asset, const Settings &s)
{
    return QStringLiteral("%1/%2x%3/%4/%5").arg(asset).arg(s.imageSize.width()).arg(s.imageSize.height())
        .arg(s.resample).arg(s.convertToSrgb ? 1 : 0);
}

const QVector<int> kScalePercents = {10, 25, 33, 50, 66, 75, 100, 150, 200, 300, 400};
const QVector<int> kZoomPercents = {0, 25, 50, 66, 100, 200, 400};   // 0 = Fit

} // namespace

/**
 * The preview in the middle: the encoded result on a checkerboard, with
 * the Hand (drag) and Zoom (click; Alt-click out) tools and wheel zoom.
 */
class IsExportPreview : public QWidget
{
public:
    explicit IsExportPreview(QWidget *parent = nullptr) : QWidget(parent)
    {
        setMinimumSize(360, 300);
        setAutoFillBackground(false);
    }
    void setImage(const QImage &img)
    {
        if (img.size() != m_image.size()) m_offset = QPointF();
        m_image = img;
        update();
    }
    /// 0 = fit on screen, else percent
    void setZoom(int percent) { m_zoom = percent; m_offset = QPointF(); update(); }
    int zoom() const { return m_zoom; }
    double effectiveScale() const
    {
        if (m_zoom > 0 || m_image.isNull()) return m_zoom / 100.0;
        const QSize area = size() - QSize(40, 40);
        return qMin(1.0, qMin(double(area.width()) / m_image.width(), double(area.height()) / m_image.height()));
    }
    void setHandMode(bool hand) { m_hand = hand; setCursor(hand ? Qt::OpenHandCursor : Qt::CrossCursor); }
    std::function<void(int)> onZoomStep;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(rect(), QColor(38, 38, 38));
        if (m_image.isNull()) return;
        const double sc = effectiveScale();
        const QSizeF s(m_image.width() * sc, m_image.height() * sc);
        const QRectF r(QPointF((width() - s.width()) / 2 + m_offset.x(), (height() - s.height()) / 2 + m_offset.y()), s);
        drawChecker(p, r.toAlignedRect(), 8);
        p.setRenderHint(QPainter::SmoothPixmapTransform, sc < 1.0);
        p.drawImage(r, m_image);
    }
    void mousePressEvent(QMouseEvent *e) override
    {
        if (m_hand || e->button() == Qt::MiddleButton) {
            m_drag = e->position();
            m_dragging = true;
            setCursor(Qt::ClosedHandCursor);
        } else if (onZoomStep) {
            onZoomStep((e->modifiers() & Qt::AltModifier) ? -1 : 1);
        }
    }
    void mouseMoveEvent(QMouseEvent *e) override
    {
        if (!m_dragging) return;
        m_offset += e->position() - m_drag;
        m_drag = e->position();
        update();
    }
    void mouseReleaseEvent(QMouseEvent *) override
    {
        m_dragging = false;
        setCursor(m_hand ? Qt::OpenHandCursor : Qt::CrossCursor);
    }
    void wheelEvent(QWheelEvent *e) override
    {
        if (onZoomStep) onZoomStep(e->angleDelta().y() > 0 ? 1 : -1);
    }

private:
    QImage m_image;
    int m_zoom {0};
    QPointF m_offset;
    QPointF m_drag;
    bool m_dragging {false};
    bool m_hand {true};
};

// ======================================================================

IsExportAsDialog::IsExportAsDialog(const QVector<IsExportAsset> &assets, Renderer renderer,
                                   SvgRenderer svgRenderer, QWidget *parent)
    : QDialog(parent)
    , m_assets(assets)
    , m_renderer(std::move(renderer))
    , m_svgRenderer(std::move(svgRenderer))
{
    setWindowTitle(i18n("Export As"));
    setObjectName(QStringLiteral("IsExportAsDialog"));
    setProperty("imagestudioPsDialog", true);

    for (const IsExportAsset &a : m_assets) {
        Settings s;
        s.imageSize = a.size;
        s.canvasSize = a.size;
        m_settings.append(s);
    }
    m_scales.append(Scale());

    m_previewTimer = new QTimer(this);
    m_previewTimer->setSingleShot(true);
    m_previewTimer->setInterval(120);
    connect(m_previewTimer, &QTimer::timeout, this, &IsExportAsDialog::slotUpdatePreview);

    QHBoxLayout *main = new QHBoxLayout(this);
    main->setContentsMargins(0, 0, 0, 0);
    main->setSpacing(0);
    main->addWidget(buildLeft());

    QWidget *center = new QWidget();
    QVBoxLayout *cl = new QVBoxLayout(center);
    cl->setContentsMargins(0, 0, 0, 0);
    cl->setSpacing(0);
    m_preview = new IsExportPreview();
    m_preview->onZoomStep = [this](int step) {
        int i = m_zoom->currentIndex();
        if (i == 0) {
            // from Fit, step to the nearest listed zoom
            const double sc = m_preview->effectiveScale() * 100.0;
            i = 1;
            while (i < kZoomPercents.size() - 1 && kZoomPercents[i] < sc) ++i;
            if (step < 0 && i > 1) --i;
        } else {
            i = qBound(1, i + step, int(kZoomPercents.size()) - 1);
        }
        m_zoom->setCurrentIndex(i);
    };
    cl->addWidget(m_preview, 1);

    QWidget *bar = new QWidget();
    bar->setObjectName(QStringLiteral("isExportPreviewBar"));
    bar->setStyleSheet(QStringLiteral("#isExportPreviewBar { background: #353535; border-top: 1px solid #262626; }"));
    QHBoxLayout *bl = new QHBoxLayout(bar);
    bl->setContentsMargins(10, 6, 10, 6);
    m_zoom = new QComboBox();
    for (int z : kZoomPercents) {
        m_zoom->addItem(z == 0 ? i18n("Fit on Screen") : QStringLiteral("%1%").arg(z));
    }
    connect(m_zoom, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int i) {
        m_preview->setZoom(kZoomPercents.value(i, 0));
    });
    bl->addWidget(m_zoom);
    bl->addStretch(1);
    m_sizeInfo = new QLabel();
    bl->addWidget(m_sizeInfo);
    cl->addWidget(bar);
    main->addWidget(center, 1);

    main->addWidget(buildRight());

    resize(1120, 720);

    connect(m_list, &QListWidget::itemSelectionChanged, this, &IsExportAsDialog::slotSelectionChanged);
    if (m_list->count() > 0) m_list->setCurrentRow(0);
    slotSelectionChanged();
}

IsExportAsDialog::~IsExportAsDialog() = default;

QWidget *IsExportAsDialog::buildLeft()
{
    QWidget *left = new QWidget();
    left->setObjectName(QStringLiteral("isExportLeft"));
    left->setFixedWidth(250);
    left->setStyleSheet(QStringLiteral("#isExportLeft { background: #323232; border-right: 1px solid #262626; }"));
    QVBoxLayout *l = new QVBoxLayout(left);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(0);

    // Hand and Zoom tools, top left like the classic window
    QWidget *tools = new QWidget();
    QHBoxLayout *tl = new QHBoxLayout(tools);
    tl->setContentsMargins(8, 6, 8, 6);
    tl->setSpacing(4);
    const QColor ic = palette().color(QPalette::WindowText);
    m_handTool = new QToolButton();
    m_handTool->setIcon(handIcon(ic));
    m_handTool->setToolTip(i18n("Hand Tool"));
    m_zoomTool = new QToolButton();
    m_zoomTool->setIcon(zoomIcon(ic));
    m_zoomTool->setToolTip(i18n("Zoom Tool"));
    for (QToolButton *b : {m_handTool, m_zoomTool}) {
        b->setCheckable(true);
        b->setAutoRaise(true);
        b->setIconSize(QSize(18, 18));
        b->setFixedSize(28, 26);
        tl->addWidget(b);
    }
    tl->addStretch(1);
    QButtonGroup *tg = new QButtonGroup(this);
    tg->addButton(m_handTool);
    tg->addButton(m_zoomTool);
    m_handTool->setChecked(true);
    connect(m_handTool, &QToolButton::toggled, this, [this](bool on) { m_preview->setHandMode(on); });
    l->addWidget(tools);

    m_list = new QListWidget();
    m_list->setItemDelegate(new AssetDelegate(m_list));
    m_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_list->setFrameShape(QFrame::NoFrame);
    m_list->setStyleSheet(QStringLiteral("QListWidget { background: #3a3a3a; border-top: 1px solid #262626; border-bottom: 1px solid #262626; }"));
    for (int i = 0; i < m_assets.size(); ++i) {
        QListWidgetItem *it = new QListWidgetItem(m_assets[i].name);
        it->setData(Qt::DecorationRole, m_assets[i].thumbnail);
        m_list->addItem(it);
        refreshAssetRow(i);
    }
    l->addWidget(m_list, 1);

    // Scale All
    QWidget *scale = new QWidget();
    QVBoxLayout *sl = new QVBoxLayout(scale);
    sl->setContentsMargins(10, 8, 10, 10);
    sl->setSpacing(4);
    QLabel *title = new QLabel(i18n("Scale All"));
    QFont bf = title->font();
    bf.setBold(true);
    title->setFont(bf);
    sl->addWidget(title);
    QHBoxLayout *heads = new QHBoxLayout();
    QLabel *hs = new QLabel(i18n("Size"));
    QLabel *hx = new QLabel(i18n("Suffix"));
    hs->setFixedWidth(78);
    for (QLabel *h : {hs, hx}) h->setStyleSheet(QStringLiteral("color: #a8a8a8;"));
    heads->addWidget(hs);
    heads->addWidget(hx, 1);
    heads->addSpacing(26);
    sl->addLayout(heads);
    QWidget *rows = new QWidget();
    m_scaleRows = new QVBoxLayout(rows);
    m_scaleRows->setContentsMargins(0, 0, 0, 0);
    m_scaleRows->setSpacing(4);
    sl->addWidget(rows);
    rebuildScaleRows();
    l->addWidget(scale);
    return left;
}

void IsExportAsDialog::rebuildScaleRows()
{
    while (QLayoutItem *item = m_scaleRows->takeAt(0)) {
        if (item->widget()) item->widget()->deleteLater();
        delete item;
    }
    for (int i = 0; i < m_scales.size(); ++i) {
        addScaleRow(m_scales[i]);
    }
}

void IsExportAsDialog::addScaleRow(const Scale &scale)
{
    const int index = m_scaleRows->count();
    QWidget *row = new QWidget();
    QHBoxLayout *h = new QHBoxLayout(row);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(6);
    QComboBox *size = new QComboBox();
    size->setFixedWidth(72);
    const QVector<double> factors = scaleFactors();
    for (double f : factors) size->addItem(scaleLabel(f), f);
    int fi = 0;
    for (int i = 0; i < factors.size(); ++i) {
        if (qAbs(factors[i] - scale.factor) < 0.001) fi = i;
    }
    size->setCurrentIndex(fi);
    QLineEdit *suffix = new QLineEdit(scale.suffix);
    suffix->setPlaceholderText(index == 0 ? QString() : QStringLiteral("@%1x").arg(index + 1));
    QToolButton *button = new QToolButton();
    button->setAutoRaise(true);
    button->setFixedSize(22, 22);
    button->setText(index == 0 ? QStringLiteral("+") : QStringLiteral("−"));
    button->setToolTip(index == 0 ? i18n("Add a Scale") : i18n("Remove This Scale"));
    h->addWidget(size);
    h->addWidget(suffix, 1);
    h->addWidget(button);
    m_scaleRows->addWidget(row);

    connect(size, qOverload<int>(&QComboBox::currentIndexChanged), this, [this, index, size]() {
        if (index < m_scales.size()) m_scales[index].factor = size->currentData().toDouble();
    });
    connect(suffix, &QLineEdit::textChanged, this, [this, index](const QString &t) {
        if (index < m_scales.size()) m_scales[index].suffix = t;
    });
    connect(button, &QToolButton::clicked, this, [this, index]() {
        if (index == 0) {
            if (m_scales.size() >= 8) return;
            Scale s;
            s.factor = m_scales.size() == 1 ? 2.0 : double(m_scales.size() + 1);
            s.suffix = QStringLiteral("@%1x").arg(scaleLabel(s.factor).chopped(1));
            m_scales.append(s);
        } else {
            m_scales.remove(index);
        }
        QTimer::singleShot(0, this, [this]() { rebuildScaleRows(); });
    });
}

QWidget *IsExportAsDialog::section(const QString &title, QWidget *body)
{
    QWidget *w = new QWidget();
    QVBoxLayout *l = new QVBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(6);
    QToolButton *head = new QToolButton();
    head->setText(title);
    head->setCheckable(true);
    head->setChecked(true);
    head->setAutoRaise(true);
    head->setArrowType(Qt::DownArrow);
    head->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    head->setIconSize(QSize(8, 8));
    QFont f = head->font();
    f.setBold(true);
    head->setFont(f);
    head->setStyleSheet(QStringLiteral("QToolButton { border: none; padding: 0; }"));
    connect(head, &QToolButton::toggled, this, [head, body](bool open) {
        body->setVisible(open);
        head->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
    });
    l->addWidget(head);
    l->addWidget(body);
    QFrame *line = new QFrame();
    line->setFrameShape(QFrame::HLine);
    line->setStyleSheet(QStringLiteral("color: #2a2a2a;"));
    l->addSpacing(4);
    l->addWidget(line);
    return w;
}

QWidget *IsExportAsDialog::buildRight()
{
    QWidget *right = new QWidget();
    right->setObjectName(QStringLiteral("isExportRight"));
    right->setFixedWidth(290);
    right->setStyleSheet(QStringLiteral("#isExportRight { border-left: 1px solid #262626; }"));
    QVBoxLayout *outer = new QVBoxLayout(right);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    QScrollArea *scroll = new QScrollArea();
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    QWidget *content = new QWidget();
    QVBoxLayout *l = new QVBoxLayout(content);
    l->setContentsMargins(16, 14, 16, 12);
    l->setSpacing(12);

    // ---- File Settings
    {
        QWidget *b = new QWidget();
        QGridLayout *g = new QGridLayout(b);
        g->setContentsMargins(0, 0, 0, 0);
        g->setHorizontalSpacing(8);
        g->setVerticalSpacing(6);
        m_format = new QComboBox();
        for (int f = 0; f < FormatCount; ++f) m_format->addItem(formatName(f));
        g->addWidget(rowLabel(i18n("Format:")), 0, 0);
        g->addWidget(m_format, 0, 1, 1, 2);
        m_transparency = new QCheckBox(i18n("Transparency"));
        m_smallerFile = new QCheckBox(i18n("Smaller File (8-bit)"));
        g->addWidget(m_transparency, 1, 1, 1, 2);
        g->addWidget(m_smallerFile, 2, 1, 1, 2);
        m_qualityRow = new QWidget();
        QHBoxLayout *q = new QHBoxLayout(m_qualityRow);
        q->setContentsMargins(0, 0, 0, 0);
        m_quality = new QSlider(Qt::Horizontal);
        m_quality->setRange(1, 100);
        m_qualityValue = new QLabel();
        m_qualityValue->setMinimumWidth(36);
        m_qualityValue->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        q->addWidget(m_quality, 1);
        q->addWidget(m_qualityValue);
        g->addWidget(rowLabel(i18n("Quality:")), 3, 0);
        g->addWidget(m_qualityRow, 3, 1, 1, 2);
        g->setColumnStretch(2, 1);
        l->addWidget(section(i18n("File Settings"), b));

        connect(m_format, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int f) {
            applyToSelected([f](Settings &s, const IsExportAsset &) { s.format = f; });
        });
        connect(m_transparency, &QCheckBox::toggled, this, [this](bool on) {
            applyToSelected([on](Settings &s, const IsExportAsset &) { s.transparency = on; });
        });
        connect(m_smallerFile, &QCheckBox::toggled, this, [this](bool on) {
            applyToSelected([on](Settings &s, const IsExportAsset &) { s.smallerFile = on; });
        });
        connect(m_quality, &QSlider::valueChanged, this, [this](int v) {
            m_qualityValue->setText(QStringLiteral("%1%").arg(v));
            applyToSelected([v](Settings &s, const IsExportAsset &) { s.quality = v; });
        });
    }

    // ---- Image Size
    {
        QWidget *b = new QWidget();
        QGridLayout *g = new QGridLayout(b);
        g->setContentsMargins(0, 0, 0, 0);
        g->setHorizontalSpacing(8);
        g->setVerticalSpacing(6);
        m_width = pixelField();
        m_height = pixelField();
        m_scale = new QComboBox();
        for (int p : kScalePercents) m_scale->addItem(QStringLiteral("%1%").arg(p), p);
        m_scale->setEditable(false);
        m_resample = new QComboBox();
        m_resample->addItems(resampleNames());
        g->addWidget(rowLabel(i18n("Width:")), 0, 0);
        g->addWidget(m_width, 0, 1);
        g->addWidget(unitLabel(), 0, 2);
        g->addWidget(rowLabel(i18n("Height:")), 1, 0);
        g->addWidget(m_height, 1, 1);
        g->addWidget(unitLabel(), 1, 2);
        g->addWidget(rowLabel(i18n("Scale:")), 2, 0);
        g->addWidget(m_scale, 2, 1, 1, 3);
        g->addWidget(rowLabel(i18n("Resample:")), 3, 0);
        g->addWidget(m_resample, 3, 1, 1, 3);
        g->setColumnStretch(3, 1);
        l->addWidget(section(i18n("Image Size"), b));

        // the proportions always stay, as in the classic window
        auto setSize = [this](std::function<QSize(const QSize &native, const QSize &current)> f) {
            applyToSelected([f](Settings &s, const IsExportAsset &a) {
                const QSize n = f(a.size, s.imageSize);
                if (n.isEmpty()) return;
                // a new image size resets the canvas to it, as in the classic window
                s.imageSize = n;
                s.canvasSize = n;
            });
        };
        connect(m_width, qOverload<int>(&QSpinBox::valueChanged), this, [setSize](int w) {
            setSize([w](const QSize &n, const QSize &) {
                return QSize(w, qMax(1, int(std::lround(double(w) * n.height() / qMax(1, n.width())))));
            });
        });
        connect(m_height, qOverload<int>(&QSpinBox::valueChanged), this, [setSize](int h) {
            setSize([h](const QSize &n, const QSize &) {
                return QSize(qMax(1, int(std::lround(double(h) * n.width() / qMax(1, n.height())))), h);
            });
        });
        connect(m_scale, qOverload<int>(&QComboBox::activated), this, [this, setSize](int i) {
            const int p = m_scale->itemData(i).toInt();
            setSize([p](const QSize &n, const QSize &) {
                return QSize(qMax(1, int(std::lround(n.width() * p / 100.0))), qMax(1, int(std::lround(n.height() * p / 100.0))));
            });
        });
        connect(m_resample, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int r) {
            applyToSelected([r](Settings &s, const IsExportAsset &) { s.resample = r; });
        });
    }

    // ---- Canvas Size
    {
        QWidget *b = new QWidget();
        QGridLayout *g = new QGridLayout(b);
        g->setContentsMargins(0, 0, 0, 0);
        g->setHorizontalSpacing(8);
        g->setVerticalSpacing(6);
        m_canvasWidth = pixelField();
        m_canvasHeight = pixelField();
        QPushButton *reset = new QPushButton(i18n("Reset"));
        reset->setAutoDefault(false);
        g->addWidget(rowLabel(i18n("Width:")), 0, 0);
        g->addWidget(m_canvasWidth, 0, 1);
        g->addWidget(unitLabel(), 0, 2);
        g->addWidget(rowLabel(i18n("Height:")), 1, 0);
        g->addWidget(m_canvasHeight, 1, 1);
        g->addWidget(unitLabel(), 1, 2);
        g->addWidget(reset, 2, 1, 1, 2, Qt::AlignLeft);
        g->setColumnStretch(3, 1);
        l->addWidget(section(i18n("Canvas Size"), b));

        connect(m_canvasWidth, qOverload<int>(&QSpinBox::valueChanged), this, [this](int w) {
            applyToSelected([w](Settings &s, const IsExportAsset &) { s.canvasSize.setWidth(w); });
        });
        connect(m_canvasHeight, qOverload<int>(&QSpinBox::valueChanged), this, [this](int h) {
            applyToSelected([h](Settings &s, const IsExportAsset &) { s.canvasSize.setHeight(h); });
        });
        connect(reset, &QPushButton::clicked, this, [this]() {
            applyToSelected([](Settings &s, const IsExportAsset &) { s.canvasSize = s.imageSize; });
        });
    }

    // ---- Metadata
    {
        QWidget *b = new QWidget();
        QVBoxLayout *v = new QVBoxLayout(b);
        v->setContentsMargins(8, 0, 0, 0);
        v->setSpacing(6);
        m_metaNone = new QRadioButton(i18n("None"));
        m_metaCopyright = new QRadioButton(i18n("Copyright and Contact Info"));
        v->addWidget(m_metaNone);
        v->addWidget(m_metaCopyright);
        l->addWidget(section(i18n("Metadata"), b));
        connect(m_metaCopyright, &QRadioButton::toggled, this, [this](bool on) {
            applyToSelected([on](Settings &s, const IsExportAsset &) { s.copyrightMetadata = on; });
        });
    }

    // ---- Color Space
    {
        QWidget *b = new QWidget();
        QVBoxLayout *v = new QVBoxLayout(b);
        v->setContentsMargins(8, 0, 0, 0);
        v->setSpacing(6);
        m_srgb = new QCheckBox(i18n("Convert to sRGB"));
        m_embed = new QCheckBox(i18n("Embed Color Profile"));
        v->addWidget(m_srgb);
        v->addWidget(m_embed);
        l->addWidget(section(i18n("Color Space"), b));
        connect(m_srgb, &QCheckBox::toggled, this, [this](bool on) {
            applyToSelected([on](Settings &s, const IsExportAsset &) { s.convertToSrgb = on; });
        });
        connect(m_embed, &QCheckBox::toggled, this, [this](bool on) {
            applyToSelected([on](Settings &s, const IsExportAsset &) { s.embedProfile = on; });
        });
    }
    l->addStretch(1);
    scroll->setWidget(content);
    outer->addWidget(scroll, 1);

    QWidget *buttons = new QWidget();
    QHBoxLayout *bl = new QHBoxLayout(buttons);
    bl->setContentsMargins(16, 10, 16, 14);
    bl->setSpacing(8);
    bl->addStretch(1);
    QPushButton *cancel = new QPushButton(i18n("Cancel"));
    m_exportButton = new QPushButton(i18n("Export All"));
    m_exportButton->setDefault(true);
    m_exportButton->setProperty("imagestudioDialogButton", QStringLiteral("primary"));
    cancel->setAutoDefault(false);
    for (QPushButton *b : {cancel, m_exportButton}) b->setMinimumWidth(92);
    bl->addWidget(cancel);
    bl->addWidget(m_exportButton);
    outer->addWidget(buttons);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_exportButton, &QPushButton::clicked, this, &IsExportAsDialog::exportAll);
    return right;
}

QList<int> IsExportAsDialog::selectedRows() const
{
    QList<int> rows;
    for (QListWidgetItem *it : m_list->selectedItems()) rows.append(m_list->row(it));
    std::sort(rows.begin(), rows.end());
    if (rows.isEmpty() && m_current >= 0 && m_current < m_assets.size()) rows.append(m_current);
    return rows;
}

void IsExportAsDialog::selectAssets(const QList<int> &rows)
{
    m_list->clearSelection();
    for (int r : rows) {
        if (QListWidgetItem *it = m_list->item(r)) it->setSelected(true);
    }
    if (!rows.isEmpty()) m_list->setCurrentRow(rows.first(), QItemSelectionModel::NoUpdate);
    slotSelectionChanged();
}

void IsExportAsDialog::setZoomIndex(int index)
{
    m_zoom->setCurrentIndex(index);
}

void IsExportAsDialog::slotSelectionChanged()
{
    const QList<int> rows = selectedRows();
    if (rows.isEmpty()) return;
    m_current = m_list->currentRow() >= 0 && rows.contains(m_list->currentRow()) ? m_list->currentRow() : rows.first();
    showSettings(m_settings[m_current]);
    schedulePreview();
}

void IsExportAsDialog::showSettings(const Settings &s)
{
    m_updating = true;
    const QSignalBlocker b1(m_format), b2(m_transparency), b3(m_smallerFile), b4(m_quality), b5(m_width),
        b6(m_height), b7(m_resample), b8(m_canvasWidth), b9(m_canvasHeight), b10(m_metaCopyright),
        b11(m_metaNone), b12(m_srgb), b13(m_embed), b14(m_scale);
    m_format->setCurrentIndex(s.format);
    m_transparency->setChecked(s.transparency);
    m_transparency->setVisible(s.format == PNG || s.format == GIF);
    m_smallerFile->setChecked(s.smallerFile);
    m_smallerFile->setVisible(s.format == PNG);
    m_quality->setValue(s.quality);
    m_qualityValue->setText(QStringLiteral("%1%").arg(s.quality));
    m_qualityRow->setVisible(s.format == JPG);
    if (QWidget *lbl = m_qualityRow->parentWidget()) {
        if (QGridLayout *g = qobject_cast<QGridLayout *>(lbl->layout())) {
            if (QLayoutItem *it = g->itemAtPosition(3, 0)) {
                if (it->widget()) it->widget()->setVisible(s.format == JPG);
            }
        }
    }
    m_width->setValue(s.imageSize.width());
    m_height->setValue(s.imageSize.height());
    const IsExportAsset &a = m_assets[m_current];
    const int pct = a.size.width() > 0 ? int(std::lround(100.0 * s.imageSize.width() / a.size.width())) : 100;
    int si = m_scale->findData(pct);
    if (si < 0) {
        // a size typed by hand: show the percent without adding it to the list
        m_scale->setItemText(m_scale->findData(100), QStringLiteral("100%"));
        si = m_scale->findData(100);
        m_scale->setCurrentIndex(si);
        m_scale->setItemText(si, QStringLiteral("%1%").arg(pct));
    } else {
        m_scale->setItemText(m_scale->findData(100), QStringLiteral("100%"));
        m_scale->setCurrentIndex(si);
    }
    m_resample->setCurrentIndex(s.resample);
    m_canvasWidth->setValue(s.canvasSize.width());
    m_canvasHeight->setValue(s.canvasSize.height());
    m_metaNone->setChecked(!s.copyrightMetadata);
    m_metaCopyright->setChecked(s.copyrightMetadata);
    m_srgb->setChecked(s.convertToSrgb);
    m_embed->setChecked(s.embedProfile);
    m_embed->setEnabled(s.format == PNG || s.format == JPG);
    m_updating = false;
}

void IsExportAsDialog::applyToSelected(const std::function<void(Settings &, const IsExportAsset &)> &change)
{
    if (m_updating) return;
    for (int r : selectedRows()) {
        change(m_settings[r], m_assets[r]);
        refreshAssetRow(r);
    }
    showSettings(m_settings[m_current]);
    schedulePreview();
}

void IsExportAsDialog::refreshAssetRow(int row)
{
    QListWidgetItem *it = m_list->item(row);
    if (!it || row >= m_settings.size()) return;
    const Settings &s = m_settings[row];
    it->setData(Qt::UserRole, QStringLiteral("%1  ·  %2 × %3")
                .arg(formatName(s.format)).arg(s.canvasSize.width()).arg(s.canvasSize.height()));
}

void IsExportAsDialog::schedulePreview()
{
    m_previewTimer->start();
}

QImage IsExportAsDialog::rendered(int asset, const Settings &s)
{
    const QString key = cacheKey(asset, s);
    auto it = m_renderCache.constFind(key);
    if (it != m_renderCache.constEnd()) return it.value();
    QImage img = m_renderer ? m_renderer(asset, s.imageSize, s.resample, s.convertToSrgb) : QImage();
    if (m_renderCache.size() > 12) m_renderCache.clear();
    m_renderCache.insert(key, img);
    return img;
}

QByteArray IsExportAsDialog::fileBytes(int asset, const Settings &s, QImage *canvasImage)
{
    const QImage img = rendered(asset, s);
    if (img.isNull()) return QByteArray();
    const QImage canvas = placeOnCanvas(img, s);
    if (canvasImage) *canvasImage = canvas;
    if (s.format == SVG) {
        QByteArray svg = m_svgRenderer ? m_svgRenderer(asset, s) : QByteArray();
        return svg.isEmpty() ? rasterSvg(canvas) : svg;
    }
    return encode(canvas, s, m_metadata);
}

void IsExportAsDialog::slotUpdatePreview()
{
    if (m_current < 0 || m_current >= m_assets.size()) return;
    const Settings &s = m_settings[m_current];
    QImage canvas;
    const QByteArray bytes = fileBytes(m_current, s, &canvas);
    QImage shown;
    if (s.format != SVG) shown = QImage::fromData(bytes);
    if (shown.isNull()) shown = canvas;
    m_preview->setImage(shown);
    m_sizeInfo->setText(i18n("%1  ·  %2 × %3 px  ·  %4", formatName(s.format),
                             s.canvasSize.width(), s.canvasSize.height(), formatFileSize(bytes.size())));
}

void IsExportAsDialog::setStartSettings(const Settings &start)
{
    for (Settings &s : m_settings) {
        const QSize image = s.imageSize;
        const QSize canvas = s.canvasSize;
        s = start;
        s.imageSize = image;
        s.canvasSize = canvas;
    }
    for (int i = 0; i < m_settings.size(); ++i) refreshAssetRow(i);
    showSettings(m_settings.value(m_current));
    schedulePreview();
}

Settings IsExportAsDialog::lastSettings() const
{
    return m_settings.value(m_current);
}

void IsExportAsDialog::setScales(const QVector<Scale> &scales)
{
    m_scales = scales.isEmpty() ? QVector<Scale>{Scale()} : scales;
    rebuildScaleRows();
}

QVector<Scale> IsExportAsDialog::scales() const
{
    return m_scales;
}

void IsExportAsDialog::setMetadata(const QMap<QString, QString> &text)
{
    m_metadata = text;
}

void IsExportAsDialog::setDirectory(const QString &dir)
{
    m_directory = dir;
}

QString IsExportAsDialog::directory() const
{
    return m_directory;
}

QStringList IsExportAsDialog::writtenFiles() const
{
    return m_written;
}

void IsExportAsDialog::exportAll()
{
    m_written.clear();
    const int files = m_assets.size() * m_scales.size();
    if (files == 0) return;

    QString folder;
    QString singleFile;
    if (files == 1) {
        const Settings &s = m_settings[0];
        const QString proposed = QDir(m_directory).filePath(
            safeFileName(m_assets[0].name) + m_scales[0].suffix + QLatin1Char('.') + extension(s.format));
        singleFile = QFileDialog::getSaveFileName(this, i18n("Export"), proposed,
                                                  QStringLiteral("%1 (*.%2)").arg(formatName(s.format), extension(s.format)));
        if (singleFile.isEmpty()) return;
        if (QFileInfo(singleFile).suffix().isEmpty()) singleFile += QLatin1Char('.') + extension(s.format);
        m_directory = QFileInfo(singleFile).absolutePath();
    } else {
        folder = QFileDialog::getExistingDirectory(this, i18n("Choose a Folder for the Exported Files"), m_directory);
        if (folder.isEmpty()) return;
        m_directory = folder;
    }

    QApplication::setOverrideCursor(Qt::WaitCursor);
    QStringList failed;
    QSet<QString> used;
    for (int a = 0; a < m_assets.size(); ++a) {
        for (const Scale &scale : m_scales) {
            Settings s = m_settings[a];
            s.imageSize = QSize(qMax(1, int(std::lround(s.imageSize.width() * scale.factor))),
                                qMax(1, int(std::lround(s.imageSize.height() * scale.factor))));
            s.canvasSize = QSize(qMax(1, int(std::lround(s.canvasSize.width() * scale.factor))),
                                 qMax(1, int(std::lround(s.canvasSize.height() * scale.factor))));
            QString path = singleFile;
            if (path.isEmpty()) {
                const QString base = safeFileName(m_assets[a].name) + scale.suffix;
                QString name = base + QLatin1Char('.') + extension(s.format);
                for (int n = 2; used.contains(name.toLower()); ++n) {
                    name = QStringLiteral("%1 %2.%3").arg(base).arg(n).arg(extension(s.format));
                }
                used.insert(name.toLower());
                path = QDir(folder).filePath(name);
            }
            const QByteArray bytes = fileBytes(a, s, nullptr);
            QFile f(path);
            if (bytes.isEmpty() || !f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size()) {
                failed << QFileInfo(path).fileName();
                continue;
            }
            m_written << path;
        }
    }
    QApplication::restoreOverrideCursor();

    if (!failed.isEmpty()) {
        QMessageBox::warning(this, windowTitle(), i18n("Could not write: %1", failed.join(QStringLiteral(", "))));
        return;
    }
    accept();
}
