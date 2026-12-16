/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "IsFilterGallery.h"
#include "IsGalleryEffects.h"

#include <QBrush>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QImage>
#include <QLabel>
#include <QListWidget>
#include <QMap>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollArea>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

#include <KisGlobalResourcesInterface.h>
#include <filter/kis_filter_category_ids.h>
#include <filter/kis_filter_configuration.h>
#include <kis_config_widget.h>
#include <kis_default_bounds_base.h>
#include <kis_icon_utils.h>
#include <kis_paint_device.h>
#include <widgets/IsPsValueField.h>

namespace {

struct Layer {
    int effect = 0;
    IsArt::Values values;
    bool visible = true;
};

QString packStack(const QVector<Layer> &stack)
{
    QStringList out;
    const auto &E = IsArt::effects();
    for (const Layer &l : stack) {
        if (l.effect < 0 || l.effect >= E.size()) continue;
        QStringList v;
        for (double d : l.values) v << QString::number(d, 'g', 10);
        out << E[l.effect].id + QLatin1Char(':') + v.join(QLatin1Char(',')) + QLatin1Char(':') + (l.visible ? QLatin1Char('1') : QLatin1Char('0'));
    }
    return out.join(QLatin1Char('|'));
}

QVector<Layer> unpackStack(const QString &s)
{
    QVector<Layer> stack;
    const auto &E = IsArt::effects();
    for (const QString &item : s.split(QLatin1Char('|'), Qt::SkipEmptyParts)) {
        const QStringList parts = item.split(QLatin1Char(':'));
        if (parts.size() != 3) continue;
        Layer l;
        l.effect = IsArt::indexOf(parts[0]);
        if (l.effect < 0) continue;
        l.values = IsArt::defaults(E[l.effect]);
        const QStringList v = parts[1].split(QLatin1Char(','), Qt::SkipEmptyParts);
        for (int i = 0; i < v.size() && i < int(l.values.size()); ++i) l.values[size_t(i)] = v[i].toDouble();
        l.visible = parts[2] != QLatin1String("0");
        stack << l;
    }
    return stack;
}

IsArt::Rgb rgbOf(const KisFilterConfigurationSP c, const char *key, const QColor &def)
{
    QColor col(c ? c->getString(key, def.name()) : def.name());
    if (!col.isValid()) col = def;
    return {float(col.redF()), float(col.greenF()), float(col.blueF())};
}

IsArt::Img imgFromQImage(const QImage &src)
{
    const QImage q = src.convertToFormat(QImage::Format_ARGB32);
    IsArt::Img im;
    im.resize(q.width(), q.height());
    for (int y = 0; y < q.height(); ++y) {
        const QRgb *row = reinterpret_cast<const QRgb *>(q.constScanLine(y));
        for (int x = 0; x < q.width(); ++x) {
            const size_t i = size_t(y) * q.width() + x;
            im.c[0][i] = qRed(row[x]) / 255.f;
            im.c[1][i] = qGreen(row[x]) / 255.f;
            im.c[2][i] = qBlue(row[x]) / 255.f;
            im.c[3][i] = qAlpha(row[x]) / 255.f;
        }
    }
    return im;
}

QImage qimageFrom(const IsArt::Img &im)
{
    QImage q(im.w, im.h, QImage::Format_ARGB32);
    for (int y = 0; y < im.h; ++y) {
        QRgb *row = reinterpret_cast<QRgb *>(q.scanLine(y));
        for (int x = 0; x < im.w; ++x) {
            const size_t i = size_t(y) * im.w + x;
            row[x] = qRgba(qRound(im.c[0][i] * 255), qRound(im.c[1][i] * 255), qRound(im.c[2][i] * 255), qRound(im.c[3][i] * 255));
        }
    }
    return q;
}

/// stand-in sample for the effect thumbnails when the layer is empty
QImage sampleImage(int w, int h)
{
    QImage q(w, h, QImage::Format_ARGB32);
    QPainter p(&q);
    QLinearGradient sky(0, 0, 0, h);
    sky.setColorAt(0, QColor(110, 150, 220));
    sky.setColorAt(1, QColor(200, 210, 230));
    p.fillRect(q.rect(), sky);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(240, 200, 80));
    p.drawEllipse(QPointF(w * 0.3, h * 0.35), h * 0.18, h * 0.18);
    p.setBrush(QColor(60, 120, 50));
    QPainterPath hill;
    hill.moveTo(0, h);
    hill.lineTo(0, h * 0.65);
    hill.cubicTo(w * 0.3, h * 0.5, w * 0.6, h * 0.8, w, h * 0.6);
    hill.lineTo(w, h);
    p.drawPath(hill);
    p.setBrush(QColor(120, 70, 50));
    p.drawRect(QRectF(w * 0.72, h * 0.35, w * 0.07, h * 0.65));
    return q;
}

// ================================================================== dialog body

class IsFilterGalleryWidget : public KisConfigWidget
{
public:
    IsFilterGalleryWidget(QWidget *parent, const KisPaintDeviceSP dev)
        : KisConfigWidget(parent)
    {
        const auto &E = IsArt::effects();
        // thumbnail sample: the layer, else a small landscape
        QImage sample;
        if (dev && dev->defaultBounds()) {
            const QRect canvas = dev->defaultBounds()->bounds();
            if (!canvas.isEmpty() && canvas.width() < (1 << 20) && canvas.height() < (1 << 20)) {
                const QSize s = canvas.size().scaled(84, 63, Qt::KeepAspectRatioByExpanding);
                sample = const_cast<KisPaintDevice *>(dev.data())->createThumbnailUncached(s.width(), s.height(), canvas);
                if (!sample.isNull()) sample = sample.copy(QRect((s.width() - 84) / 2, (s.height() - 63) / 2, 84, 63));
            }
        }
        bool empty = sample.isNull();
        if (!empty) {
            int opaque = 0;
            for (int y = 0; y < sample.height(); y += 4)
                for (int x = 0; x < sample.width(); x += 4) opaque += qAlpha(sample.pixel(x, y)) > 32;
            empty = opaque < 20;
        }
        if (empty) sample = sampleImage(84, 63);
        const IsArt::Img sampleImg = imgFromQImage(sample);

        QHBoxLayout *main = new QHBoxLayout(this);
        main->setContentsMargins(0, 0, 0, 0);
        main->setSpacing(10);

        // middle column: folders of effect thumbnails
        QScrollArea *scroll = new QScrollArea(this);
        scroll->setWidgetResizable(true);
        scroll->setMinimumWidth(330);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        QWidget *folders = new QWidget(scroll);
        QVBoxLayout *fl = new QVBoxLayout(folders);
        fl->setContentsMargins(2, 2, 2, 2);
        fl->setSpacing(2);
        const QStringList groups = IsArt::groupNames();
        IsArt::Ctx thumbCtx;
        for (int g = 0; g < groups.size(); ++g) {
            QToolButton *head = new QToolButton(folders);
            head->setText(groups[g]);
            head->setCheckable(true);
            head->setChecked(g == 0);
            head->setArrowType(g == 0 ? Qt::DownArrow : Qt::RightArrow);
            head->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
            head->setAutoRaise(true);
            head->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
            fl->addWidget(head);
            QWidget *grid = new QWidget(folders);
            QGridLayout *gl = new QGridLayout(grid);
            gl->setContentsMargins(14, 0, 0, 4);
            gl->setSpacing(4);
            int n = 0;
            for (int e = 0; e < E.size(); ++e) {
                if (E[e].group != g) continue;
                IsArt::Img out;
                IsArt::apply(e, IsArt::defaults(E[e]), thumbCtx, sampleImg, out);
                QToolButton *b = new QToolButton(grid);
                b->setIcon(QIcon(QPixmap::fromImage(qimageFrom(out))));
                b->setIconSize(QSize(84, 63));
                b->setText(E[e].name);
                b->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
                b->setCheckable(true);
                b->setAutoRaise(true);
                b->setFixedWidth(96);
                connect(b, &QToolButton::clicked, this, [this, e]() { setEffect(e); });
                gl->addWidget(b, n / 3, n % 3);
                m_thumbs.insert(e, b);
                ++n;
            }
            grid->setVisible(g == 0);
            connect(head, &QToolButton::toggled, grid, [head, grid](bool on) {
                grid->setVisible(on);
                head->setArrowType(on ? Qt::DownArrow : Qt::RightArrow);
            });
            m_heads << head;
        }
        fl->addStretch(1);
        scroll->setWidget(folders);
        main->addWidget(scroll, 1);

        // right column: effect menu, its settings, effect layers
        QVBoxLayout *right = new QVBoxLayout();
        right->setSpacing(8);
        m_combo = new QComboBox(this);
        QVector<int> order;
        for (int e = 0; e < E.size(); ++e) order << e;
        std::sort(order.begin(), order.end(), [&](int a, int b) { return E[a].name.localeAwareCompare(E[b].name) < 0; });
        for (int e : order) m_combo->addItem(E[e].name, e);
        connect(m_combo, qOverload<int>(&QComboBox::activated), this, [this](int i) { setEffect(m_combo->itemData(i).toInt()); });
        right->addWidget(m_combo);
        m_form = new QWidget(this);
        m_formLayout = new QFormLayout(m_form);
        m_formLayout->setContentsMargins(0, 0, 0, 0);
        m_formLayout->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
        right->addWidget(m_form);
        right->addStretch(1);

        m_list = new QListWidget(this);
        m_list->setMinimumHeight(120);
        m_list->setToolTip(i18n("Effect layers are applied from the bottom up. Click the eye box to hide one."));
        right->addWidget(m_list);
        QHBoxLayout *bar = new QHBoxLayout();
        bar->addStretch(1);
        QToolButton *add = new QToolButton(this);
        add->setIcon(KisIconUtils::loadIcon("addlayer"));
        add->setToolTip(i18n("New effect layer"));
        add->setAutoRaise(true);
        QToolButton *del = new QToolButton(this);
        del->setIcon(KisIconUtils::loadIcon("deletelayer"));
        del->setToolTip(i18n("Delete effect layer"));
        del->setAutoRaise(true);
        bar->addWidget(add);
        bar->addWidget(del);
        right->addLayout(bar);
        QWidget *rightBox = new QWidget(this);
        rightBox->setLayout(right);
        rightBox->setFixedWidth(270);
        main->addWidget(rightBox, 0);

        connect(add, &QToolButton::clicked, this, [this]() {
            // PS: a new layer starts as a copy of the selected one
            Layer l = m_current >= 0 && m_current < m_stack.size() ? m_stack[m_current] : Layer{0, IsArt::defaults(IsArt::effects()[0]), true};
            m_stack.insert(m_current + 1, l);
            m_current = m_current + 1;
            refresh();
            Q_EMIT sigConfigurationItemChanged();
        });
        connect(del, &QToolButton::clicked, this, [this]() {
            if (m_stack.size() <= 1 || m_current < 0) return;   // PS keeps at least one
            m_stack.remove(m_current);
            m_current = qBound(0, m_current - 1, m_stack.size() - 1);
            refresh();
            Q_EMIT sigConfigurationItemChanged();
        });
        connect(m_list, &QListWidget::currentRowChanged, this, [this](int row) {
            if (m_syncing || row < 0) return;
            m_current = m_stack.size() - 1 - row;
            refresh();
        });
        connect(m_list, &QListWidget::itemChanged, this, [this](QListWidgetItem *it) {
            if (m_syncing) return;
            const int idx = m_stack.size() - 1 - m_list->row(it);
            if (idx < 0 || idx >= m_stack.size()) return;
            m_stack[idx].visible = it->checkState() == Qt::Checked;
            Q_EMIT sigConfigurationItemChanged();
        });

        m_stack = {Layer{0, IsArt::defaults(E[0]), true}};
        m_current = 0;
        refresh();
    }

    void setConfiguration(const KisPropertiesConfigurationSP config) override
    {
        QVector<Layer> s = unpackStack(config->getString("stack"));
        if (s.isEmpty()) s = {Layer{0, IsArt::defaults(IsArt::effects()[0]), true}};
        m_stack = s;
        m_current = qBound(0, config->getInt("current", s.size() - 1), s.size() - 1);
        refresh();
    }

    KisPropertiesConfigurationSP configuration() const override
    {
        KisFilterConfigurationSP config = new KisFilterConfiguration(IsFilterGalleryFilter::id().id(), 1, KisGlobalResourcesInterface::instance());
        config->setProperty("stack", packStack(m_stack));
        config->setProperty("current", m_current);
        return config;
    }

private:
    void setEffect(int e)
    {
        if (m_current < 0 || m_current >= m_stack.size()) return;
        if (m_stack[m_current].effect != e) {
            m_stack[m_current].effect = e;
            m_stack[m_current].values = IsArt::defaults(IsArt::effects()[e]);
        }
        refresh();
        Q_EMIT sigConfigurationItemChanged();
    }

    void refresh()
    {
        const auto &E = IsArt::effects();
        m_syncing = true;
        // layer list, top = last applied
        m_list->clear();
        for (int i = m_stack.size() - 1; i >= 0; --i) {
            QListWidgetItem *it = new QListWidgetItem(E[m_stack[i].effect].name, m_list);
            it->setFlags(it->flags() | Qt::ItemIsUserCheckable);
            it->setCheckState(m_stack[i].visible ? Qt::Checked : Qt::Unchecked);
        }
        m_list->setCurrentRow(m_stack.size() - 1 - m_current);
        const int e = m_stack.value(m_current).effect;
        m_combo->setCurrentIndex(m_combo->findData(e));
        for (auto it = m_thumbs.begin(); it != m_thumbs.end(); ++it) it.value()->setChecked(it.key() == e);
        // open the effect's folder
        const int g = E[e].group;
        if (g >= 0 && g < m_heads.size() && !m_heads[g]->isChecked()) m_heads[g]->setChecked(true);
        rebuildForm();
        m_syncing = false;
    }

    void rebuildForm()
    {
        while (QLayoutItem *item = m_formLayout->takeAt(0)) {
            if (item->widget()) item->widget()->deleteLater();
            delete item;
        }
        if (m_current < 0 || m_current >= m_stack.size()) return;
        const IsArt::Effect &fx = IsArt::effects()[m_stack[m_current].effect];
        const int layer = m_current;
        for (int k = 0; k < fx.params.size(); ++k) {
            const IsArt::Param &p = fx.params[k];
            const double val = m_stack[layer].values[size_t(k)];
            auto store = [this, layer, k](double v) {
                if (m_syncing || layer >= m_stack.size()) return;
                m_stack[layer].values[size_t(k)] = v;
                Q_EMIT sigConfigurationItemChanged();
            };
            switch (p.type) {
            case IsArt::Param::Slider: {
                IsPsValueField *f = new IsPsValueField(p.label, QString(), p.min, p.max, 0, 1.0, m_form);
                f->setLabelWidth(110);
                f->setValue(val);
                connect(f, &IsPsValueField::valueChanged, this, store);
                m_formLayout->addRow(f);
                break;
            }
            case IsArt::Param::Menu: {
                QComboBox *c = new QComboBox(m_form);
                c->addItems(p.items);
                c->setCurrentIndex(int(val));
                connect(c, qOverload<int>(&QComboBox::currentIndexChanged), this, [store](int i) { store(i); });
                m_formLayout->addRow(p.label, c);
                break;
            }
            case IsArt::Param::Check: {
                QCheckBox *c = new QCheckBox(p.label, m_form);
                c->setChecked(val > 0.5);
                connect(c, &QCheckBox::toggled, this, [store](bool on) { store(on ? 1 : 0); });
                m_formLayout->addRow(c);
                break;
            }
            case IsArt::Param::Color: {
                QPushButton *b = new QPushButton(m_form);
                b->setFixedSize(48, 20);
                auto paint = [b](unsigned rgb) { b->setStyleSheet(QStringLiteral("background-color: #%1; border: 1px solid #222;").arg(rgb, 6, 16, QLatin1Char('0'))); };
                paint(unsigned(val));
                connect(b, &QPushButton::clicked, this, [this, b, paint, store, layer, k]() {
                    const unsigned cur = unsigned(m_stack.value(layer).values[size_t(k)]);
                    const QColor c = QColorDialog::getColor(QColor(QRgb(cur)), this, i18n("Pick a glow color"));
                    if (!c.isValid()) return;
                    const unsigned rgb = (unsigned(c.red()) << 16) | (unsigned(c.green()) << 8) | unsigned(c.blue());
                    paint(rgb);
                    store(rgb);
                });
                m_formLayout->addRow(p.label, b);
                break;
            }
            }
        }
    }

    QVector<Layer> m_stack;
    int m_current = 0;
    QComboBox *m_combo = nullptr;
    QWidget *m_form = nullptr;
    QFormLayout *m_formLayout = nullptr;
    QListWidget *m_list = nullptr;
    QMap<int, QToolButton *> m_thumbs;
    QVector<QToolButton *> m_heads;
    bool m_syncing = false;
};

} // namespace

// ================================================================== filter

IsFilterGalleryFilter::IsFilterGalleryFilter()
    : IsPlaneFilter(id(), FiltersCategoryArtisticId, i18n("Filter &Gallery..."))
{
}

KisFilterConfigurationSP IsFilterGalleryFilter::defaultConfiguration(KisResourcesInterfaceSP resourcesInterface) const
{
    KisFilterConfigurationSP c = factoryConfiguration(resourcesInterface);
    c->setProperty("stack", packStack({Layer{0, IsArt::defaults(IsArt::effects()[0]), true}}));
    c->setProperty("current", 0);
    return c;
}

KisConfigWidget *IsFilterGalleryFilter::createConfigurationWidget(QWidget *parent, const KisPaintDeviceSP dev, bool) const
{
    return new IsFilterGalleryWidget(parent, dev);
}

int IsFilterGalleryFilter::border(const KisFilterConfigurationSP config) const
{
    int b = 0;
    for (const Layer &l : unpackStack(config ? config->getString("stack") : QString()))
        if (l.visible) b += IsArt::border(l.effect, l.values);
    return std::min(b, 512);
}

void IsFilterGalleryFilter::run(const Planes &in, Planes &out, int, const KisFilterConfigurationSP config) const
{
    const QVector<Layer> stack = unpackStack(config ? config->getString("stack") : QString());
    IsArt::Ctx ctx;
    ctx.fg = rgbOf(config, "is_fg", Qt::black);
    ctx.bg = rgbOf(config, "is_bg", Qt::white);
    ctx.seed = unsigned(config ? config->getInt("is_seed", 1) : 1);

    IsArt::Img img;
    img.resize(in.w, in.h);
    img.ox = in.ox;
    img.oy = in.oy;
    const float k = 1.f / 65535.f;
    for (size_t i = 0; i < size_t(in.w) * in.h; ++i) {
        img.c[0][i] = in.c[2][i] * k;   // planes are B, G, R, A
        img.c[1][i] = in.c[1][i] * k;
        img.c[2][i] = in.c[0][i] * k;
        img.c[3][i] = in.c[3][i] * k;
    }
    for (const Layer &l : stack) {
        if (!l.visible) continue;
        IsArt::Img next;
        IsArt::apply(l.effect, l.values, ctx, img, next);
        img = std::move(next);
    }
    const int dx = out.ox - in.ox, dy = out.oy - in.oy;
    for (int y = 0; y < out.h; ++y) {
        for (int x = 0; x < out.w; ++x) {
            const size_t s = size_t(y + dy) * in.w + (x + dx);
            const size_t d = size_t(y) * out.w + x;
            out.c[2][d] = quint16(qBound(0.f, img.c[0][s], 1.f) * 65535.f + 0.5f);
            out.c[1][d] = quint16(qBound(0.f, img.c[1][s], 1.f) * 65535.f + 0.5f);
            out.c[0][d] = quint16(qBound(0.f, img.c[2][s], 1.f) * 65535.f + 0.5f);
            out.c[3][d] = in.c[3][s];
        }
    }
}
