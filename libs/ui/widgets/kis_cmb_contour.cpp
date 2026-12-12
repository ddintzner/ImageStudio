/*
 *  SPDX-FileCopyrightText: 2015 Boudewijn Rempt <boud@valdyas.org>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "kis_cmb_contour.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QFile>
#include <QFileDialog>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScopedPointer>
#include <QScreen>
#include <QSpinBox>
#include <QTextStream>
#include <QToolButton>
#include <QVBoxLayout>

#include "KisCurveWidgetControlsManager.h"
#include <QtMath>

#include <klocalizedstring.h>

#include <kis_config.h>
#include "kis_curve_widget.h"

namespace {

const QString USER_PRESETS_KEY = QStringLiteral("LayerStyleContourPresets");

KisCubicCurve makeCurve(std::initializer_list<std::pair<QPointF, bool>> points)
{
    QList<KisCubicCurvePoint> list;
    for (const auto &p : points) {
        list << KisCubicCurvePoint(p.first, p.second);
    }
    return KisCubicCurve(list);
}

bool sameTable(const quint8 *a, const quint8 *b)
{
    for (int i = 0; i < 256; i++) {
        if (qAbs(int(a[i]) - int(b[i])) > 2) return false;
    }
    return true;
}

/**
 * The Contour Editor: a curve with draggable points, Input/Output boxes,
 * Corner, a preset list, and Load / Save / New.
 */
class ContourEditor : public QDialog
{
public:
    ContourEditor(const KisCubicCurve &curve, QWidget *parent)
        : QDialog(parent)
    {
        setWindowTitle(i18n("Contour Editor"));

        QHBoxLayout *main = new QHBoxLayout(this);
        main->setContentsMargins(14, 12, 14, 12);
        main->setSpacing(14);

        QVBoxLayout *left = new QVBoxLayout();
        left->setSpacing(8);

        QHBoxLayout *presetRow = new QHBoxLayout();
        presetRow->addWidget(new QLabel(i18nc("contour editor", "Preset:"), this));
        m_presets = new QComboBox(this);
        m_presets->setMinimumWidth(170);
        presetRow->addWidget(m_presets);
        presetRow->addStretch(1);
        left->addLayout(presetRow);

        m_curveWidget = new KisCurveWidget(this);
        m_curveWidget->setFixedSize(220, 220);
        left->addWidget(m_curveWidget);

        QHBoxLayout *io = new QHBoxLayout();
        io->setSpacing(6);
        m_in = new QSpinBox(this);
        m_out = new QSpinBox(this);
        m_in->setSuffix(i18n("%"));
        m_out->setSuffix(i18n("%"));
        io->addWidget(new QLabel(i18nc("contour editor", "Input:"), this));
        io->addWidget(m_in);
        io->addSpacing(8);
        io->addWidget(new QLabel(i18nc("contour editor", "Output:"), this));
        io->addWidget(m_out);
        io->addSpacing(8);
        m_corner = new QCheckBox(i18nc("contour editor", "Corner"), this);
        io->addWidget(m_corner);
        io->addStretch(1);
        left->addLayout(io);
        main->addLayout(left);

        QVBoxLayout *buttons = new QVBoxLayout();
        buttons->setSpacing(8);
        QPushButton *ok = new QPushButton(i18n("OK"), this);
        QPushButton *cancel = new QPushButton(i18n("Cancel"), this);
        QPushButton *load = new QPushButton(i18n("Load..."), this);
        QPushButton *save = new QPushButton(i18n("Save..."), this);
        QPushButton *add = new QPushButton(i18n("New..."), this);
        ok->setDefault(true);
        Q_FOREACH (QPushButton *b, QList<QPushButton*>({ok, cancel, load, save, add})) {
            b->setMinimumWidth(96);
            buttons->addWidget(b);
        }
        buttons->addStretch(1);
        main->addLayout(buttons);

        connect(ok, &QPushButton::clicked, this, &QDialog::accept);
        connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
        connect(load, &QPushButton::clicked, this, [this]() { loadCurve(); });
        connect(save, &QPushButton::clicked, this, [this]() { saveCurve(); });
        connect(add, &QPushButton::clicked, this, [this]() { newPreset(); });

        // the controls manager is owned by this dialog and keeps the
        // In/Out spin boxes in sync with the selected curve point
        m_ioControls.reset(new KisCurveWidgetControlsManagerInt(m_curveWidget, m_in, m_out, 0, 100, 0, 100));
        m_curveWidget->setCurve(curve);

        auto syncCorner = [this]() {
            const std::optional<bool> corner = m_curveWidget->isCurrentPointSetAsCorner();
            m_corner->setEnabled(corner.has_value());
            QSignalBlocker b(m_corner);
            m_corner->setChecked(corner.value_or(false));
        };
        connect(m_curveWidget, &KisCurveWidget::pointSelectedChanged, this, syncCorner);
        connect(m_curveWidget, &KisCurveWidget::modified, this, syncCorner);
        connect(m_corner, &QCheckBox::toggled, this, [this](bool value) {
            m_curveWidget->setCurrentPointAsCorner(value);
        });
        syncCorner();

        fillPresets();
        connect(m_presets, QOverload<int>::of(&QComboBox::activated), this, [this](int index) {
            const QList<KisCmbContour::Preset> list = KisCmbContour::presets();
            if (index >= 0 && index < list.size()) {
                m_curveWidget->setCurve(list[index].curve);
            }
        });
    }

    KisCubicCurve curve() const { return m_curveWidget->curve(); }

private:
    void fillPresets()
    {
        m_presets->clear();
        const QList<KisCmbContour::Preset> list = KisCmbContour::presets();
        quint8 current[256];
        KisCmbContour::curveToLookupTable(m_curveWidget->curve(), current);
        int match = -1;
        for (int i = 0; i < list.size(); i++) {
            m_presets->addItem(QIcon(KisCmbContour::thumbnail(list[i].curve, QSize(24, 18), devicePixelRatioF())),
                               list[i].name);
            quint8 table[256];
            KisCmbContour::curveToLookupTable(list[i].curve, table);
            if (match < 0 && sameTable(table, current)) match = i;
        }
        if (match < 0) {
            m_presets->addItem(i18nc("contour preset", "Custom"));
            match = m_presets->count() - 1;
        }
        m_presets->setCurrentIndex(match);
    }

    void loadCurve()
    {
        const QString file = QFileDialog::getOpenFileName(this, i18n("Load Contour"), QString(),
                                                          i18n("Contours (*.contour);;All files (*)"));
        if (file.isEmpty()) return;
        QFile f(file);
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return;
        const QString text = QString::fromUtf8(f.readAll()).trimmed();
        m_curveWidget->setCurve(KisCubicCurve(text));
    }

    void saveCurve()
    {
        const QString file = QFileDialog::getSaveFileName(this, i18n("Save Contour"), QString(),
                                                          i18n("Contours (*.contour)"));
        if (file.isEmpty()) return;
        QFile f(file);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) return;
        f.write(m_curveWidget->curve().toString().toUtf8());
    }

    void newPreset()
    {
        bool ok = false;
        const QString name = QInputDialog::getText(this, i18n("Contour Name"), i18n("Name:"),
                                                   QLineEdit::Normal, i18n("Contour 1"), &ok);
        if (!ok || name.trimmed().isEmpty()) return;
        KisCmbContour::addUserPreset(name.trimmed(), m_curveWidget->curve());
        fillPresets();
    }

    QComboBox *m_presets {nullptr};
    KisCurveWidget *m_curveWidget {nullptr};
    QSpinBox *m_in {nullptr};
    QSpinBox *m_out {nullptr};
    QScopedPointer<KisCurveWidgetControlsManagerInt> m_ioControls;
    QCheckBox *m_corner {nullptr};
};

} // namespace

KisCmbContour::KisCmbContour(QWidget *parent)
    : QWidget(parent)
    , m_curve(presets().first().curve)
{
    QHBoxLayout *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_thumb = new QToolButton(this);
    m_thumb->setFixedSize(46, 34);
    m_thumb->setIconSize(QSize(42, 30));
    m_thumb->setAutoRaise(false);
    m_thumb->setToolTip(i18n("Click to edit the contour"));

    m_arrow = new QToolButton(this);
    m_arrow->setFixedSize(16, 34);
    m_arrow->setArrowType(Qt::DownArrow);
    m_arrow->setToolTip(i18n("Click to open the contour picker"));

    layout->addWidget(m_thumb);
    layout->addWidget(m_arrow);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);

    connect(m_thumb, SIGNAL(clicked()), SLOT(slotEditCurve()));
    connect(m_arrow, SIGNAL(clicked()), SLOT(slotShowPresets()));

    updateThumbnail();
}

QList<KisCmbContour::Preset> KisCmbContour::presets()
{
    const bool C = true;   // corner point
    const bool S = false;  // smooth point
    QList<Preset> list = {
        {i18nc("contour preset", "Linear"), makeCurve({{QPointF(0, 0), C}, {QPointF(1, 1), C}})},
        {i18nc("contour preset", "Cone"), makeCurve({{QPointF(0, 0), C}, {QPointF(0.5, 1), C}, {QPointF(1, 0), C}})},
        {i18nc("contour preset", "Cone - Inverted"), makeCurve({{QPointF(0, 1), C}, {QPointF(0.5, 0), C}, {QPointF(1, 1), C}})},
        {i18nc("contour preset", "Gaussian"), makeCurve({{QPointF(0, 0), S}, {QPointF(0.25, 0.12), S}, {QPointF(0.5, 0.5), S}, {QPointF(0.75, 0.88), S}, {QPointF(1, 1), S}})},
        {i18nc("contour preset", "Half Round"), makeCurve({{QPointF(0, 0), S}, {QPointF(0.12, 0.48), S}, {QPointF(0.4, 0.86), S}, {QPointF(1, 1), S}})},
        {i18nc("contour preset", "Ring"), makeCurve({{QPointF(0, 0), S}, {QPointF(0.25, 0.6), S}, {QPointF(0.5, 1), S}, {QPointF(0.75, 0.6), S}, {QPointF(1, 0), S}})},
        {i18nc("contour preset", "Ring - Double"), makeCurve({{QPointF(0, 0), S}, {QPointF(0.25, 1), S}, {QPointF(0.5, 0), C}, {QPointF(0.75, 1), S}, {QPointF(1, 0), S}})},
        {i18nc("contour preset", "Rolling Slope - Descending"), makeCurve({{QPointF(0, 1), S}, {QPointF(0.3, 0.55), S}, {QPointF(0.55, 0.6), S}, {QPointF(1, 0), S}})},
        {i18nc("contour preset", "Rounded Steps"), makeCurve({{QPointF(0, 0), S}, {QPointF(0.2, 0.33), S}, {QPointF(0.3, 0.33), S}, {QPointF(0.5, 0.66), S}, {QPointF(0.6, 0.66), S}, {QPointF(0.8, 1), S}, {QPointF(1, 1), S}})},
        {i18nc("contour preset", "Sawtooth"), makeCurve({{QPointF(0, 0), C}, {QPointF(0.49, 1), C}, {QPointF(0.51, 0), C}, {QPointF(1, 1), C}})},
    };

    const QStringList user = KisConfig(true).readEntry(USER_PRESETS_KEY, QStringList());
    Q_FOREACH (const QString &entry, user) {
        const int split = entry.indexOf(QLatin1Char('|'));
        if (split <= 0) continue;
        list.append({entry.left(split), KisCubicCurve(entry.mid(split + 1))});
    }
    return list;
}

void KisCmbContour::addUserPreset(const QString &name, const KisCubicCurve &curve)
{
    KisConfig cfg(false);
    QStringList user = cfg.readEntry(USER_PRESETS_KEY, QStringList());
    QString cleanName = name;
    cleanName.remove(QLatin1Char('|'));
    user << cleanName + QLatin1Char('|') + curve.toString();
    cfg.writeEntry(USER_PRESETS_KEY, user);
}

void KisCmbContour::curveToLookupTable(const KisCubicCurve &curve, quint8 *table)
{
    const QVector<qreal> values = curve.floatTransfer(256);
    for (int i = 0; i < 256; i++) {
        table[i] = quint8(qBound(0, qRound(values.value(i) * 255.0), 255));
    }
}

QPixmap KisCmbContour::thumbnail(const KisCubicCurve &curve, const QSize &size, qreal dpr)
{
    QPixmap pixmap(size * dpr);
    pixmap.setDevicePixelRatio(dpr);
    pixmap.fill(Qt::white);

    const QVector<qreal> values = curve.floatTransfer(128);
    QPainterPath path;
    path.moveTo(0, size.height());
    for (int i = 0; i < values.size(); i++) {
        const qreal x = qreal(i) / (values.size() - 1) * size.width();
        const qreal y = (1.0 - qBound(0.0, values[i], 1.0)) * size.height();
        path.lineTo(x, y);
    }
    path.lineTo(size.width(), size.height());
    path.closeSubpath();

    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.fillPath(path, QColor(0x2e, 0x2e, 0x2e));
    return pixmap;
}

KisCubicCurve KisCmbContour::curve() const
{
    return m_curve;
}

void KisCmbContour::setCurve(const KisCubicCurve &curve)
{
    m_curve = curve;
    updateThumbnail();
}

void KisCmbContour::setLookupTable(const quint8 *table)
{
    Q_FOREACH (const Preset &preset, presets()) {
        quint8 presetTable[256];
        curveToLookupTable(preset.curve, presetTable);
        if (sameTable(presetTable, table)) {
            setCurve(preset.curve);
            return;
        }
    }

    // not a preset (e.g. a contour from a PSD): follow the table with a
    // few smooth points
    QList<KisCubicCurvePoint> points;
    const int steps = 8;
    for (int i = 0; i <= steps; i++) {
        const int index = qRound(qreal(i) / steps * 255);
        points << KisCubicCurvePoint(QPointF(index / 255.0, table[index] / 255.0), false);
    }
    setCurve(KisCubicCurve(points));
}

void KisCmbContour::lookupTable(quint8 *table) const
{
    curveToLookupTable(m_curve, table);
}

void KisCmbContour::updateThumbnail()
{
    m_thumb->setIcon(QIcon(thumbnail(m_curve, m_thumb->iconSize(), devicePixelRatioF())));
}

void KisCmbContour::slotShowPresets()
{
    QFrame *popup = new QFrame(this, Qt::Popup);
    popup->setAttribute(Qt::WA_DeleteOnClose);
    popup->setFrameShape(QFrame::StyledPanel);

    QGridLayout *grid = new QGridLayout(popup);
    grid->setContentsMargins(8, 8, 8, 8);
    grid->setSpacing(6);

    quint8 current[256];
    lookupTable(current);

    const QList<Preset> list = presets();
    for (int i = 0; i < list.size(); i++) {
        QToolButton *button = new QToolButton(popup);
        button->setFixedSize(56, 44);
        button->setIconSize(QSize(52, 40));
        button->setIcon(QIcon(thumbnail(list[i].curve, QSize(52, 40), devicePixelRatioF())));
        button->setToolTip(list[i].name);
        button->setCheckable(true);
        quint8 table[256];
        curveToLookupTable(list[i].curve, table);
        button->setChecked(sameTable(table, current));

        const KisCubicCurve curve = list[i].curve;
        connect(button, &QToolButton::clicked, popup, [this, popup, curve]() {
            setCurve(curve);
            popup->close();
            Q_EMIT contourChanged();
        });
        grid->addWidget(button, i / 4, i % 4);
    }

    popup->adjustSize();
    QPoint pos = mapToGlobal(QPoint(0, height()));
    if (QScreen *screen = this->screen()) {
        const QRect avail = screen->availableGeometry();
        if (pos.y() + popup->height() > avail.bottom()) {
            pos.setY(mapToGlobal(QPoint(0, 0)).y() - popup->height());
        }
        pos.setX(qMin(pos.x(), avail.right() - popup->width()));
    }
    popup->move(pos);
    popup->show();
}

void KisCmbContour::slotEditCurve()
{
    ContourEditor editor(m_curve, this);
    if (editor.exec() == QDialog::Accepted) {
        setCurve(editor.curve());
        Q_EMIT contourChanged();
    }
}
