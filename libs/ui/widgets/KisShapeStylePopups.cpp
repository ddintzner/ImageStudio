/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisShapeStylePopups.h"

#include <QButtonGroup>
#include <QColorDialog>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QStandardItemModel>
#include <QToolButton>
#include <QVBoxLayout>

#include <KConfigGroup>
#include <KSharedConfig>
#include <klocalizedstring.h>

#include "KisShapeLayerUtils.h"

namespace {
const int Cell = 16;
const int RecentCount = 14;

KConfigGroup config()
{
    return KSharedConfig::openConfig()->group(QStringLiteral("ImageStudioShapeLayers"));
}

QList<QColor> recentColors()
{
    QList<QColor> list;
    const QStringList names = config().readEntry("recentColors", QStringList());
    for (const QString &n : names) {
        const QColor c(n);
        if (c.isValid()) list << c;
    }
    return list;
}

QIcon typeIcon(int type)
{
    QPixmap pm(20, 16);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    const QRect r(1, 1, 18, 14);
    switch (type) {
    case 0:   // no colour
        p.fillRect(r, Qt::white);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(QColor(0xe0, 0x30, 0x30), 1.6));
        p.drawLine(r.bottomLeft(), r.topRight());
        break;
    case 1:
        p.fillRect(r, QColor(0x2f, 0x7f, 0xd1));
        break;
    case 2: {
        QLinearGradient g(r.topLeft(), r.topRight());
        g.setColorAt(0, Qt::black);
        g.setColorAt(1, Qt::white);
        p.fillRect(r, g);
        break;
    }
    default:
        for (int y = r.top(); y <= r.bottom(); y += 3) {
            for (int x = r.left(); x <= r.right(); x += 3) {
                p.fillRect(x, y, 3, 3, ((x + y) / 3) % 2 ? QColor(0x88, 0x88, 0x88) : QColor(0xdd, 0xdd, 0xdd));
            }
        }
    }
    p.setPen(QColor(0x22, 0x22, 0x22));
    p.setRenderHint(QPainter::Antialiasing, false);
    p.drawRect(r.adjusted(0, 0, -1, -1));
    p.end();
    return QIcon(pm);
}

QIcon spectrumIcon()
{
    QPixmap pm(22, 22);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    QConicalGradient g(QPointF(11, 11), 90);
    const QList<QColor> stops = {Qt::red, Qt::magenta, Qt::blue, Qt::cyan, Qt::green, Qt::yellow, Qt::red};
    for (int i = 0; i < stops.size(); ++i) g.setColorAt(qreal(i) / (stops.size() - 1), stops[i]);
    p.setBrush(g);
    p.setPen(QPen(QColor(0x22, 0x22, 0x22), 1));
    p.drawEllipse(QRectF(1.5, 1.5, 19, 19));
    p.end();
    return QIcon(pm);
}
}

// ---------------------------------------------------------------------------
// Fill / Stroke swatch

KisShapeFillPopup::KisShapeFillPopup(const QString &pickerTitle, QWidget *parent)
    : QWidget(parent)
    , m_pickerTitle(pickerTitle)
{
    QVBoxLayout *l = new QVBoxLayout(this);
    l->setContentsMargins(10, 10, 10, 10);
    l->setSpacing(6);

    QHBoxLayout *top = new QHBoxLayout();
    top->setSpacing(4);
    m_types = new QButtonGroup(this);
    const QStringList tips = {i18n("No Color"), i18n("Solid Color"), i18n("Gradient"), i18n("Pattern")};
    for (int i = 0; i < 4; ++i) {
        QToolButton *b = new QToolButton(this);
        b->setCheckable(true);
        b->setAutoRaise(true);
        b->setIcon(typeIcon(i));
        b->setIconSize(QSize(20, 16));
        b->setToolTip(tips[i]);
        // gradient and pattern fills come later
        b->setEnabled(i < 2);
        m_types->addButton(b, i);
        top->addWidget(b);
    }
    top->addStretch(1);
    QToolButton *picker = new QToolButton(this);
    picker->setAutoRaise(true);
    picker->setIcon(spectrumIcon());
    picker->setIconSize(QSize(22, 22));
    picker->setToolTip(i18n("Color Picker"));
    top->addWidget(picker);
    l->addLayout(top);

    connect(m_types, &QButtonGroup::idClicked, this, [this](int id) {
        if (id == 0) {
            Q_EMIT picked(true, m_color);
        } else if (id == 1) {
            Q_EMIT picked(false, m_color.isValid() ? m_color : QColor(Qt::black));
        }
    });
    connect(picker, &QToolButton::clicked, this, [this]() {
        const QColor c = QColorDialog::getColor(m_color.isValid() ? m_color : QColor(Qt::black), this, m_pickerTitle);
        if (c.isValid()) {
            addRecentColor(c);
            rebuildRecent();
            Q_EMIT picked(false, c);
        }
    });

    QLabel *recentLabel = new QLabel(i18n("Recently used colors"), this);
    l->addWidget(recentLabel);
    QWidget *recent = new QWidget(this);
    m_recent = new QGridLayout(recent);
    m_recent->setContentsMargins(0, 0, 0, 0);
    m_recent->setSpacing(2);
    l->addWidget(recent);

    l->addWidget(new QLabel(i18n("Swatches"), this));
    QWidget *swatches = new QWidget(this);
    QGridLayout *g = new QGridLayout(swatches);
    g->setContentsMargins(0, 0, 0, 0);
    g->setSpacing(2);
    static const char *palette[] = {
        "#000000", "#ffffff", "#e53935", "#fb8c00", "#fdd835", "#43a047", "#00acc1", "#1e88e5",
        "#3949ab", "#8e24aa", "#d81b60", "#6d4c41", "#757575", "#bdbdbd", "#ff8a80", "#ffd180",
        "#ffff8d", "#b9f6ca", "#84ffff", "#82b1ff", "#b388ff", "#ff80ab", "#a1887f", "#424242",
        "#7f0000", "#7f3f00", "#7f7f00", "#007f00", "#007f7f", "#00007f", "#4b007f", "#7f0040",
    };
    const int cols = 16;
    for (int i = 0; i < int(sizeof(palette) / sizeof(palette[0])); ++i) {
        g->addWidget(colorCell(QColor(palette[i])), i / cols, i % cols);
    }
    l->addWidget(swatches);
    rebuildRecent();
}

QToolButton *KisShapeFillPopup::colorCell(const QColor &color)
{
    QToolButton *b = new QToolButton(this);
    b->setFixedSize(Cell, Cell);
    b->setAutoRaise(false);
    b->setToolTip(color.name());
    b->setStyleSheet(QStringLiteral("QToolButton{background:%1;border:1px solid #2a2a2a;}"
                                    "QToolButton:hover{border:1px solid #ffffff;}").arg(color.name()));
    connect(b, &QToolButton::clicked, this, [this, color]() {
        addRecentColor(color);
        rebuildRecent();
        Q_EMIT picked(false, color);
    });
    return b;
}

void KisShapeFillPopup::rebuildRecent()
{
    while (QLayoutItem *item = m_recent->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    const QList<QColor> colors = recentColors();
    for (int i = 0; i < colors.size(); ++i) {
        m_recent->addWidget(colorCell(colors[i]), 0, i);
    }
    m_recent->setColumnStretch(RecentCount, 1);
}

void KisShapeFillPopup::setCurrent(bool none, const QColor &color)
{
    m_none = none;
    if (color.isValid()) m_color = color;
    if (QAbstractButton *b = m_types->button(none ? 0 : 1)) b->setChecked(true);
}

QImage KisShapeFillPopup::swatchImage(bool none, const QColor &color, const QSize &size)
{
    QImage img(size, QImage::Format_ARGB32_Premultiplied);
    img.fill(none ? QColor(Qt::white) : color);
    if (none) {
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(QColor(0xe0, 0x30, 0x30), 1.6));
        p.drawLine(QPointF(0, size.height()), QPointF(size.width(), 0));
    }
    return img;
}

void KisShapeFillPopup::addRecentColor(const QColor &color)
{
    QStringList names = config().readEntry("recentColors", QStringList());
    names.removeAll(color.name());
    names.prepend(color.name());
    while (names.size() > RecentCount) names.removeLast();
    config().writeEntry("recentColors", names);
}

// ---------------------------------------------------------------------------
// Stroke Options

QImage KisShapeStrokePopup::strokeTypeImage(int type, const QSize &size, const QColor &color)
{
    QImage img(size, QImage::Format_ARGB32_Premultiplied);
    img.fill(QColor(0x3a, 0x3a, 0x3a));   // covers the swatch's checkerboard
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    QPen pen(color, 2);
    if (type == KisShapeLayerUtils::StrokeDashed) {
        pen.setDashPattern({3, 1.5});
        pen.setCapStyle(Qt::FlatCap);
    } else if (type == KisShapeLayerUtils::StrokeDotted) {
        pen.setDashPattern({0.01, 2});
        pen.setCapStyle(Qt::RoundCap);
    }
    p.setPen(pen);
    const qreal y = size.height() / 2.0;
    p.drawLine(QPointF(3, y), QPointF(size.width() - 3, y));
    p.end();
    return img;
}

KisShapeStrokePopup::KisShapeStrokePopup(QWidget *parent)
    : QWidget(parent)
{
    QVBoxLayout *l = new QVBoxLayout(this);
    l->setContentsMargins(10, 10, 10, 10);
    l->setSpacing(6);
    QLabel *title = new QLabel(i18n("Stroke Options"), this);
    QFont f = title->font();
    f.setBold(true);
    title->setFont(f);
    l->addWidget(title);

    m_presets = new QListWidget(this);
    m_presets->setIconSize(QSize(150, 10));
    m_presets->setFixedHeight(3 * 26 + 6);
    const QColor line = palette().color(QPalette::Text);
    for (int t = 0; t < 3; ++t) {
        QListWidgetItem *item = new QListWidgetItem(QIcon(QPixmap::fromImage(strokeTypeImage(t, QSize(150, 10), line))), QString());
        item->setSizeHint(QSize(160, 26));
        m_presets->addItem(item);
    }
    l->addWidget(m_presets);

    QFormLayout *form = new QFormLayout();
    form->setSpacing(5);
    m_align = new QComboBox(this);
    m_align->addItems({i18n("Inside"), i18n("Center"), i18n("Outside")});
    // only centered strokes can be drawn yet
    if (QStandardItemModel *m = qobject_cast<QStandardItemModel *>(m_align->model())) {
        m->item(0)->setEnabled(false);
        m->item(2)->setEnabled(false);
    }
    m_caps = new QComboBox(this);
    m_caps->addItems({i18n("Butt"), i18n("Round"), i18n("Square")});
    m_corners = new QComboBox(this);
    m_corners->addItems({i18n("Miter"), i18n("Round"), i18n("Bevel")});
    form->addRow(i18n("Align:"), m_align);
    form->addRow(i18n("Caps:"), m_caps);
    form->addRow(i18n("Corners:"), m_corners);
    l->addLayout(form);

    QHBoxLayout *bottom = new QHBoxLayout();
    bottom->addStretch(1);
    QPushButton *more = new QPushButton(i18n("More Options..."), this);
    bottom->addWidget(more);
    l->addLayout(bottom);

    connect(m_presets, &QListWidget::currentRowChanged, this, [this]() { emitChanged(); });
    connect(m_align, QOverload<int>::of(&QComboBox::activated), this, [this]() { emitChanged(); });
    connect(m_caps, QOverload<int>::of(&QComboBox::activated), this, [this]() { emitChanged(); });
    connect(m_corners, QOverload<int>::of(&QComboBox::activated), this, [this]() { emitChanged(); });
    connect(more, &QPushButton::clicked, this, [this]() {
        QDialog dlg(this);
        dlg.setWindowTitle(i18n("Stroke"));
        QFormLayout *fl = new QFormLayout(&dlg);
        QDoubleSpinBox *dash = new QDoubleSpinBox(&dlg);
        QDoubleSpinBox *gap = new QDoubleSpinBox(&dlg);
        for (QDoubleSpinBox *s : {dash, gap}) {
            s->setRange(0.1, 100);
            s->setDecimals(1);
            s->setSuffix(i18n(" × width"));
        }
        dash->setValue(m_dash);
        gap->setValue(m_gap);
        fl->addRow(i18n("Dash:"), dash);
        fl->addRow(i18n("Gap:"), gap);
        QDialogButtonBox *box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
        connect(box, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
        connect(box, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
        fl->addRow(box);
        if (dlg.exec() == QDialog::Accepted) {
            m_dash = dash->value();
            m_gap = gap->value();
            const QSignalBlocker b(m_presets);
            m_presets->setCurrentRow(KisShapeLayerUtils::StrokeDashed);
            emitChanged();
        }
    });
}

void KisShapeStrokePopup::setCurrent(int type, int align, int cap, int join, qreal dash, qreal gap)
{
    const QSignalBlocker b(m_presets);
    m_presets->setCurrentRow(qBound(0, type, 2));
    m_align->setCurrentIndex(qBound(0, align, 2));
    m_caps->setCurrentIndex(qBound(0, cap, 2));
    m_corners->setCurrentIndex(qBound(0, join, 2));
    m_dash = dash;
    m_gap = gap;
}

void KisShapeStrokePopup::emitChanged()
{
    Q_EMIT changed(qMax(0, m_presets->currentRow()), m_align->currentIndex(), m_caps->currentIndex(),
                   m_corners->currentIndex(), m_dash, m_gap);
}

// ---------------------------------------------------------------------------
// Custom Shape picker

KisCustomShapePopup::KisCustomShapePopup(QWidget *parent)
    : QWidget(parent)
{
    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(8, 8, 8, 8);
    m_layout->setSpacing(4);
    QLabel *title = new QLabel(i18n("Shapes"), this);
    QFont f = title->font();
    f.setBold(true);
    title->setFont(f);
    m_layout->addWidget(title);
    QScrollArea *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFixedSize(6 * 40 + 30, 260);
    m_content = new QWidget(scroll);
    scroll->setWidget(m_content);
    m_layout->addWidget(scroll);
    m_buttons = new QButtonGroup(this);
    m_buttons->setExclusive(true);
    rebuild();
}

void KisCustomShapePopup::rebuild()
{
    delete m_content->layout();
    for (QObject *o : m_content->children()) {
        if (QWidget *w = qobject_cast<QWidget *>(o)) delete w;
    }
    for (QAbstractButton *b : m_buttons->buttons()) m_buttons->removeButton(b);

    QVBoxLayout *v = new QVBoxLayout(m_content);
    v->setContentsMargins(2, 2, 2, 2);
    v->setSpacing(4);
    QString group;
    QGridLayout *grid = nullptr;
    int n = 0;
    for (const KisShapeLayerUtils::CustomShape &s : KisShapeLayerUtils::customShapes()) {
        if (s.group != group || !grid) {
            group = s.group;
            v->addWidget(new QLabel(group, m_content));
            QWidget *holder = new QWidget(m_content);
            grid = new QGridLayout(holder);
            grid->setContentsMargins(0, 0, 0, 0);
            grid->setSpacing(4);
            v->addWidget(holder);
            n = 0;
        }
        QToolButton *b = new QToolButton(m_content);
        b->setCheckable(true);
        b->setAutoRaise(true);
        b->setFixedSize(36, 36);
        b->setIconSize(QSize(28, 28));
        b->setIcon(KisShapeLayerUtils::customShapeIcon(s.id, this));
        b->setToolTip(s.name);
        b->setChecked(s.id == m_current);
        const QString id = s.id;
        connect(b, &QToolButton::clicked, this, [this, id]() {
            m_current = id;
            Q_EMIT picked(id);
        });
        m_buttons->addButton(b);
        grid->addWidget(b, n / 6, n % 6);
        ++n;
    }
    v->addStretch(1);
}

void KisCustomShapePopup::setCurrent(const QString &id)
{
    if (id == m_current) return;
    m_current = id;
    rebuild();
}
