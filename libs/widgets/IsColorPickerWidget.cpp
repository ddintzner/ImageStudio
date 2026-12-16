/*
 * ImageStudio: the Photoshop-style Color Picker (body of the colour dialog).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "IsColorPickerWidget.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QListWidget>
#include <QEvent>
#include <QImage>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpressionValidator>
#include <QtMath>
#include <cmath>

#ifdef IS_COLOR_PICKER_STANDALONE
#define i18n(text) QString::fromUtf8(text)
#define i18nc(ctx, text) QString::fromUtf8(text)
#else
#include <klocalizedstring.h>
#endif

namespace {

// Layout in logical pixels, measured from the reference dialog at 100% UI
// scale (see the UI Spec, "Color Picker").
const int kWidth = 533;
const int kHeight = 370;
const int kFieldX = 10, kFieldY = 31, kFieldSize = 256;
const int kSliderBar = 20, kSliderArrow = 6;
const int kRowH = 22;
const int kRowCenter[7] = {179, 206, 234, 265, 292, 319, 346};
const int kButtonX = 407, kButtonW = 115, kButtonH = 24;

qreal clamp01(qreal v) { return qBound<qreal>(0.0, v, 1.0); }

QColor webSafe(const QColor &c)
{
    auto q = [](int v) { return qBound(0, int(qRound(v / 51.0) * 51), 255); };
    return QColor(q(c.red()), q(c.green()), q(c.blue()));
}

QColor hsb(qreal h, qreal s, qreal v)
{
    h = std::fmod(h, 360.0);
    if (h < 0) h += 360.0;
    return QColor::fromHsvF(float(h / 360.0), float(clamp01(s)), float(clamp01(v)));
}

// sRGB <-> CIE Lab (D65)
qreal lin(qreal v) { return v <= 0.04045 ? v / 12.92 : qPow((v + 0.055) / 1.055, 2.4); }
qreal gam(qreal v) { v = clamp01(v); return v <= 0.0031308 ? v * 12.92 : 1.055 * qPow(v, 1 / 2.4) - 0.055; }
const qreal Xn = 0.95047, Yn = 1.0, Zn = 1.08883;
qreal fLab(qreal t) { return t > 216.0 / 24389 ? qPow(t, 1.0 / 3) : (24389.0 / 27 * t + 16) / 116; }
qreal fLabInv(qreal t) { return t * t * t > 216.0 / 24389 ? t * t * t : (116 * t - 16) / (24389.0 / 27); }

void toLab(const QColor &c, qreal &L, qreal &a, qreal &b)
{
    const qreal r = lin(c.redF()), g = lin(c.greenF()), bl = lin(c.blueF());
    const qreal X = 0.4124 * r + 0.3576 * g + 0.1805 * bl;
    const qreal Yv = 0.2126 * r + 0.7152 * g + 0.0722 * bl;
    const qreal Z = 0.0193 * r + 0.1192 * g + 0.9505 * bl;
    const qreal fx = fLab(X / Xn), fy = fLab(Yv / Yn), fz = fLab(Z / Zn);
    L = 116 * fy - 16;
    a = 500 * (fx - fy);
    b = 200 * (fy - fz);
}

QColor fromLab(qreal L, qreal a, qreal b)
{
    const qreal fy = (L + 16) / 116, fx = fy + a / 500, fz = fy - b / 200;
    const qreal X = Xn * fLabInv(fx), Yv = Yn * fLabInv(fy), Z = Zn * fLabInv(fz);
    const qreal r = 3.2406 * X - 1.5372 * Yv - 0.4986 * Z;
    const qreal g = -0.9689 * X + 1.8758 * Yv + 0.0415 * Z;
    const qreal bl = 0.0557 * X - 0.2040 * Yv + 1.0570 * Z;
    return QColor::fromRgbF(float(gam(r)), float(gam(g)), float(gam(bl)));
}

void naiveToCmyk(const QColor &c, qreal cmyk[4])
{
    const qreal r = c.redF(), g = c.greenF(), b = c.blueF();
    const qreal K = 1.0 - qMax(r, qMax(g, b));
    if (K >= 1.0 - 1e-9) { cmyk[0] = cmyk[1] = cmyk[2] = 0; cmyk[3] = 1; return; }
    cmyk[0] = (1.0 - r - K) / (1.0 - K);
    cmyk[1] = (1.0 - g - K) / (1.0 - K);
    cmyk[2] = (1.0 - b - K) / (1.0 - K);
    cmyk[3] = K;
}

QColor naiveFromCmyk(const qreal k[4])
{
    return QColor::fromRgbF(float((1 - k[0]) * (1 - k[3])), float((1 - k[1]) * (1 - k[3])), float((1 - k[2]) * (1 - k[3])));
}

qreal luminance(const QColor &c) { return 0.299 * c.redF() + 0.587 * c.greenF() + 0.114 * c.blueF(); }

// per channel: which entry of the model triple runs along the slider, x and y
struct Axes { int s, x, y; };
const Axes kAxes[9] = {
    {0, 1, 2}, // H: saturation across, brightness up
    {1, 0, 2}, // S: hue across, brightness up
    {2, 0, 1}, // B: hue across, saturation up
    {0, 2, 1}, // R: blue across, green up
    {1, 2, 0}, // G: blue across, red up
    {2, 0, 1}, // B: red across, green up
    {0, 1, 2}, // L: a across, b up
    {1, 2, 0}, // a: b across, L up
    {2, 1, 0}, // b: a across, L up
};

void drawRing(QPainter &p, const QPointF &c, qreal r, const QColor &under)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(luminance(under) > 0.55 ? QColor(0, 0, 0) : QColor(255, 255, 255), 1.2));
    p.drawEllipse(c, r, r);
    p.restore();
}

// ------------------------------------------------------------------ field

class PickerField : public QWidget
{
public:
    explicit PickerField(IsColorPickerWidget *w) : QWidget(w), m_w(w)
    {
        setCursor(Qt::CrossCursor);
        setAttribute(Qt::WA_OpaquePaintEvent);
    }

protected:
    QRect area() const { return rect().adjusted(1, 1, -1, -1); }

    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        const QRect a = area();
        const QString key = QString("%1/%2/%3/%4x%5").arg(int(m_w->channel()))
                                .arg(m_w->sliderPosition(), 0, 'f', 5)
                                .arg(m_w->onlyWebColors()).arg(a.width()).arg(a.height());
        if (key != m_key) {
            m_key = key;
            m_image = QImage(a.size(), QImage::Format_RGB32);
            const int w = a.width(), h = a.height();
            for (int y = 0; y < h; y++) {
                QRgb *line = reinterpret_cast<QRgb *>(m_image.scanLine(y));
                const qreal fy = 1.0 - y / qreal(qMax(1, h - 1));
                for (int x = 0; x < w; x++) {
                    line[x] = m_w->colorAtField(x / qreal(qMax(1, w - 1)), fy).rgb();
                }
            }
        }
        p.fillRect(rect(), QColor(30, 30, 30));
        p.drawImage(a.topLeft(), m_image);
        const QPointF pos = m_w->fieldPosition();
        // the ring is clipped at the field edge, as in the reference
        p.setClipRect(a);
        drawRing(p, QPointF(a.left() + pos.x() * (a.width() - 1) + 0.5,
                            a.top() + (1.0 - pos.y()) * (a.height() - 1) + 0.5), 5.5, m_w->color());
    }

    void mousePressEvent(QMouseEvent *e) override { pick(e->pos()); }
    void mouseMoveEvent(QMouseEvent *e) override { if (e->buttons() & Qt::LeftButton) pick(e->pos()); }

    void pick(const QPoint &pt)
    {
        const QRect a = area();
        m_w->setFromField(clamp01((pt.x() - a.left()) / qreal(qMax(1, a.width() - 1))),
                          clamp01(1.0 - (pt.y() - a.top()) / qreal(qMax(1, a.height() - 1))));
    }

private:
    IsColorPickerWidget *m_w;
    QImage m_image;
    QString m_key;
};

// ----------------------------------------------------------------- slider

class PickerSlider : public QWidget
{
public:
    explicit PickerSlider(IsColorPickerWidget *w) : QWidget(w), m_w(w) {}

protected:
    QRect bar() const { return QRect(kSliderArrow, kSliderArrow, kSliderBar, height() - 2 * kSliderArrow); }

    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        const QRect b = bar();
        const QRect inner = b.adjusted(1, 1, -1, -1);
        p.fillRect(b, QColor(30, 30, 30));
        const int h = inner.height();
        for (int y = 0; y < h; y++) {
            p.fillRect(QRect(inner.left(), inner.top() + y, inner.width(), 1),
                       m_w->colorAtSlider(1.0 - y / qreal(qMax(1, h - 1))));
        }
        const qreal cy = inner.top() + (1.0 - m_w->sliderPosition()) * (h - 1) + 0.5;
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(QColor(40, 40, 40), 1));
        p.setBrush(QColor(235, 235, 235));
        QPainterPath left, right;
        left.moveTo(b.left() - 0.5, cy);
        left.lineTo(0.5, cy - kSliderArrow + 0.5);
        left.lineTo(0.5, cy + kSliderArrow - 0.5);
        left.closeSubpath();
        right.moveTo(b.right() + 1.5, cy);
        right.lineTo(width() - 0.5, cy - kSliderArrow + 0.5);
        right.lineTo(width() - 0.5, cy + kSliderArrow - 0.5);
        right.closeSubpath();
        p.drawPath(left);
        p.drawPath(right);
    }

    void mousePressEvent(QMouseEvent *e) override { pick(e->pos()); }
    void mouseMoveEvent(QMouseEvent *e) override { if (e->buttons() & Qt::LeftButton) pick(e->pos()); }

    void pick(const QPoint &pt)
    {
        const QRect inner = bar().adjusted(1, 1, -1, -1);
        m_w->setFromSlider(clamp01(1.0 - (pt.y() - inner.top()) / qreal(qMax(1, inner.height() - 1))));
    }

private:
    IsColorPickerWidget *m_w;
};

// --------------------------------------------- new / current box + alerts

class PickerSwatch : public QWidget
{
public:
    explicit PickerSwatch(IsColorPickerWidget *w) : QWidget(w), m_w(w) { setMouseTracking(true); }

    const QRect newLabel = QRect(6, 0, 60, 16);
    const QRect box = QRect(6, 17, 60, 68);
    const QRect curLabel = QRect(6, 86, 60, 16);
    const QRect gamutIcon = QRect(71, 17, 18, 16);
    const QRect gamutChip = QRect(73, 35, 14, 10);
    const QRect webIcon = QRect(72, 51, 16, 16);
    const QRect webChip = QRect(73, 69, 14, 10);

protected:
    QRect newHalf() const { return QRect(box.left(), box.top(), box.width(), box.height() / 2); }
    QRect curHalf() const { return QRect(box.left(), box.top() + box.height() / 2, box.width(), box.height() - box.height() / 2); }

    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setPen(palette().color(QPalette::WindowText));
        p.drawText(newLabel, Qt::AlignCenter, i18nc("Color Picker swatch label", "new"));
        p.drawText(curLabel, Qt::AlignCenter, i18nc("Color Picker swatch label", "current"));
        p.fillRect(newHalf(), m_w->color());
        p.fillRect(curHalf(), m_w->originalColor());
        p.setPen(QColor(20, 20, 20));
        p.setBrush(Qt::NoBrush);
        p.drawRect(box.adjusted(0, 0, -1, -1));

        QColor nearest;
        p.setRenderHint(QPainter::Antialiasing);
        if (m_w->outOfGamut(&nearest)) {
            // own art: a warning triangle with an exclamation mark
            QPainterPath tri;
            const QRectF r = QRectF(gamutIcon).adjusted(0.5, 0.5, -0.5, -0.5);
            tri.moveTo(r.center().x(), r.top());
            tri.lineTo(r.right(), r.bottom());
            tri.lineTo(r.left(), r.bottom());
            tri.closeSubpath();
            p.setPen(QPen(QColor(30, 30, 30), 1));
            p.setBrush(QColor(242, 200, 40));
            p.drawPath(tri);
            p.setPen(QPen(QColor(30, 30, 30), 1.6, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(QPointF(r.center().x(), r.top() + 5), QPointF(r.center().x(), r.bottom() - 5));
            p.drawPoint(QPointF(r.center().x(), r.bottom() - 2.5));
            p.setRenderHint(QPainter::Antialiasing, false);
            p.fillRect(gamutChip, nearest);
            p.setPen(QColor(20, 20, 20));
            p.setBrush(Qt::NoBrush);
            p.drawRect(gamutChip.adjusted(0, 0, -1, -1));
            p.setRenderHint(QPainter::Antialiasing);
        }
        if (m_w->notWebSafe(&nearest)) {
            // own art: a small isometric cube
            const QRectF r = QRectF(webIcon).adjusted(1.5, 0.5, -1.5, -0.5);
            const QPointF top(r.center().x(), r.top());
            const QPointF c(r.center().x(), r.top() + r.height() * 0.42);
            const QPointF lt(r.left(), r.top() + r.height() * 0.22), rt(r.right(), r.top() + r.height() * 0.22);
            const QPointF lb(r.left(), r.bottom() - r.height() * 0.22), rb(r.right(), r.bottom() - r.height() * 0.22);
            const QPointF bot(r.center().x(), r.bottom());
            QPolygonF faceTop({top, rt, c, lt}), faceL({lt, c, bot, lb}), faceR({c, rt, rb, bot});
            p.setPen(QPen(QColor(30, 30, 30), 1));
            p.setBrush(QColor(250, 250, 250)); p.drawPolygon(faceTop);
            p.setBrush(QColor(190, 190, 190)); p.drawPolygon(faceL);
            p.setBrush(QColor(140, 140, 140)); p.drawPolygon(faceR);
            p.setRenderHint(QPainter::Antialiasing, false);
            p.fillRect(webChip, nearest);
            p.setPen(QColor(20, 20, 20));
            p.setBrush(Qt::NoBrush);
            p.drawRect(webChip.adjusted(0, 0, -1, -1));
        }
    }

    void mouseMoveEvent(QMouseEvent *e) override
    {
        QColor dummy;
        QString tip;
        if (curHalf().contains(e->pos())) {
            tip = i18n("Click to restore the original color");
        } else if ((gamutIcon.contains(e->pos()) || gamutChip.contains(e->pos())) && m_w->outOfGamut(&dummy)) {
            tip = i18n("Warning: out of gamut for printing\nClick to select the closest printable color");
        } else if ((webIcon.contains(e->pos()) || webChip.contains(e->pos())) && m_w->notWebSafe(&dummy)) {
            tip = i18n("Warning: not a web safe color\nClick to select the closest web safe color");
        }
        setToolTip(tip);
        const bool hand = !tip.isEmpty();
        setCursor(hand ? Qt::PointingHandCursor : Qt::ArrowCursor);
    }

    void mousePressEvent(QMouseEvent *e) override
    {
        QColor nearest;
        if (curHalf().contains(e->pos())) {
            m_w->userSetColor(m_w->originalColor());
        } else if ((gamutIcon.contains(e->pos()) || gamutChip.contains(e->pos())) && m_w->outOfGamut(&nearest)) {
            m_w->userSetColor(nearest);
        } else if ((webIcon.contains(e->pos()) || webChip.contains(e->pos())) && m_w->notWebSafe(&nearest)) {
            m_w->userSetColor(nearest);
        }
    }

private:
    IsColorPickerWidget *m_w;
};

// Up/Down arrows step a number field, Shift steps by 10 (as in the reference).
class StepFilter : public QObject
{
public:
    StepFilter(QObject *parent, std::function<void(QLineEdit *, int)> step) : QObject(parent), m_step(step) {}
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (e->type() == QEvent::KeyPress) {
            QKeyEvent *k = static_cast<QKeyEvent *>(e);
            if (k->key() == Qt::Key_Up || k->key() == Qt::Key_Down) {
                const int d = (k->key() == Qt::Key_Up ? 1 : -1) * ((k->modifiers() & Qt::ShiftModifier) ? 10 : 1);
                m_step(static_cast<QLineEdit *>(o), d);
                return true;
            }
        }
        return QObject::eventFilter(o, e);
    }
private:
    std::function<void(QLineEdit *, int)> m_step;
};

struct FieldInfo { int min, max; };
const FieldInfo kFieldInfo[13] = {
    {0, 360}, {0, 100}, {0, 100},       // H S B
    {0, 255}, {0, 255}, {0, 255},       // R G B
    {0, 100}, {-128, 127}, {-128, 127}, // L a b
    {0, 100}, {0, 100}, {0, 100}, {0, 100} // C M Y K
};

} // namespace

// =================================================================== widget

IsColorPickerWidget::IsColorPickerWidget(QWidget *parent)
    : QWidget(parent)
{
    m_toCmyk = naiveToCmyk;
    m_fromCmyk = naiveFromCmyk;
    buildUi();
    setRgbState(m_rgb, false);
    refresh(nullptr);
}

IsColorPickerWidget::~IsColorPickerWidget() {}

void IsColorPickerWidget::buildUi()
{
    setFixedSize(kWidth, kHeight);

    m_field = new PickerField(this);
    m_field->setGeometry(kFieldX - 1, kFieldY - 1, kFieldSize + 2, kFieldSize + 2);

    m_slider = new PickerSlider(this);
    m_slider->setGeometry(kFieldX + kFieldSize + 5, kFieldY - kSliderArrow - 1,
                          kSliderBar + 2 * kSliderArrow, kFieldSize + 2 * kSliderArrow + 2);

    m_swatch = new PickerSwatch(this);
    m_swatch->setGeometry(303, 30, 96, 104);

    auto button = [this](const QString &text, int y) {
        QPushButton *b = new QPushButton(text, this);
        b->setGeometry(kButtonX, y, kButtonW, kButtonH);
        b->setAutoDefault(false);
        return b;
    };
    m_ok = button(i18n("OK"), 11);
    m_ok->setDefault(true);
    m_cancel = button(i18n("Cancel"), 45);
    m_addSwatch = button(i18n("Add to Swatches"), 87);
    m_libraries = button(i18n("Color Libraries"), 129);

    m_radioGroup = new QButtonGroup(this);
    StepFilter *stepper = new StepFilter(this, [this](QLineEdit *e, int d) {
        for (int i = 0; i < FieldCount; i++) {
            if (m_edits[i] != e) continue;
            const int v = qBound(kFieldInfo[i].min, e->text().toInt() + d, kFieldInfo[i].max);
            e->setText(QString::number(v));
            fieldEdited(i);
            e->selectAll();
        }
    });

    auto rowTop = [](int row) { return kRowCenter[row] - kRowH / 2; };
    auto addEdit = [&](int which, int x, int y, int w) {
        QLineEdit *e = new QLineEdit(this);
        e->setGeometry(x, y, w, kRowH);
        e->setValidator(new QIntValidator(kFieldInfo[which].min, kFieldInfo[which].max, e));
        e->installEventFilter(stepper);
        connect(e, &QLineEdit::textEdited, this, [this, which]() { fieldEdited(which); });
        connect(e, &QLineEdit::editingFinished, this, [this]() { refresh(nullptr); });
        m_edits[which] = e;
    };
    auto addUnit = [this](const QString &t, int x, int y) {
        QLabel *l = new QLabel(t, this);
        l->setGeometry(x, y, 16, kRowH);
    };

    // left column: H S B, then R G B
    const char *leftNames[6] = {"H:", "S:", "B:", "R:", "G:", "B:"};
    const int leftRows[6] = {0, 1, 2, 3, 4, 5};
    for (int i = 0; i < 6; i++) {
        const int y = rowTop(leftRows[i]);
        QRadioButton *r = new QRadioButton(i18n(leftNames[i]), this);
        r->setGeometry(309, y, 44, kRowH);
        m_radioGroup->addButton(r, i);
        m_radios[i] = r;
        addEdit(i, 355, y, 34);
    }
    addUnit(QStringLiteral("°"), 393, rowTop(0));
    addUnit(QStringLiteral("%"), 393, rowTop(1));
    addUnit(QStringLiteral("%"), 393, rowTop(2));

    // right column: L a b, then C M Y K
    const char *labNames[3] = {"L:", "a:", "b:"};
    for (int i = 0; i < 3; i++) {
        const int y = rowTop(i);
        QRadioButton *r = new QRadioButton(i18n(labNames[i]), this);
        r->setGeometry(420, y, 44, kRowH);
        m_radioGroup->addButton(r, 6 + i);
        m_radios[6 + i] = r;
        addEdit(6 + i, 465, y, 44);
    }
    const char *cmykNames[4] = {"C:", "M:", "Y:", "K:"};
    for (int i = 0; i < 4; i++) {
        const int y = rowTop(3 + i);
        QLabel *l = new QLabel(i18n(cmykNames[i]), this);
        l->setGeometry(430, y, 30, kRowH);
        l->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        addEdit(FC + i, 465, y, 35);
        addUnit(QStringLiteral("%"), 504, y);
    }

    QLabel *hash = new QLabel(QStringLiteral("#"), this);
    hash->setGeometry(314, rowTop(6), 12, kRowH);
    m_hex = new QLineEdit(this);
    m_hex->setGeometry(329, rowTop(6), 77, kRowH);
    m_hex->setValidator(new QRegularExpressionValidator(QRegularExpression(QStringLiteral("[0-9a-fA-F]{0,6}")), m_hex));
    connect(m_hex, &QLineEdit::textEdited, this, [this]() { hexEdited(); });
    connect(m_hex, &QLineEdit::editingFinished, this, [this]() { refresh(nullptr); });

    m_webCheck = new QCheckBox(i18n("Only Web Colors"), this);
    m_webCheck->setGeometry(kFieldX, 297, 180, 20);
    connect(m_webCheck, &QCheckBox::toggled, this, [this](bool on) {
        setOnlyWebColors(on);
        if (on && webSafe(m_rgb) != QColor(m_rgb.red(), m_rgb.green(), m_rgb.blue())) {
            userSetColor(webSafe(m_rgb));
        }
    });

    m_radios[Hue]->setChecked(true);
    connect(m_radioGroup, &QButtonGroup::idClicked, this, [this](int id) { setChannel(Channel(id)); });

    // Tab order follows the reading order of the reference dialog.
    QWidget *order[] = {m_edits[FH], m_edits[FS], m_edits[FB], m_edits[FR], m_edits[FG], m_edits[FBl],
                        m_hex, m_edits[FL], m_edits[FA], m_edits[FLb],
                        m_edits[FC], m_edits[FM], m_edits[FY], m_edits[FK]};
    for (size_t i = 0; i + 1 < sizeof(order) / sizeof(order[0]); i++) {
        setTabOrder(order[i], order[i + 1]);
    }
}

QColor IsColorPickerWidget::color() const { return m_rgb; }

void IsColorPickerWidget::setColor(const QColor &c)
{
    setRgbState(c.toRgb(), true);
    refresh(nullptr);
}

void IsColorPickerWidget::setOriginalColor(const QColor &c)
{
    m_original = c.toRgb();
    m_swatch->update();
}

void IsColorPickerWidget::setChannel(Channel c)
{
    m_channel = c;
    if (!m_radios[c]->isChecked()) m_radios[c]->setChecked(true);
    refresh(nullptr);
}

void IsColorPickerWidget::setOnlyWebColors(bool on)
{
    m_webOnly = on;
    if (m_webCheck->isChecked() != on) {
        QSignalBlocker b(m_webCheck);
        m_webCheck->setChecked(on);
    }
    refresh(nullptr);
}

void IsColorPickerWidget::setCmykFunctions(ToCmyk to, FromCmyk from, GamutTest gamut)
{
    m_toCmyk = to ? to : ToCmyk(naiveToCmyk);
    m_fromCmyk = from ? from : FromCmyk(naiveFromCmyk);
    m_gamut = gamut;
    refresh(nullptr);
}

QColor IsColorPickerWidget::snap(const QColor &c) const { return m_webOnly ? webSafe(c) : c; }

void IsColorPickerWidget::triple(int family, qreal t[3]) const
{
    if (family == 0) {
        t[0] = m_h / 360.0; t[1] = m_s; t[2] = m_v;
    } else if (family == 1) {
        t[0] = m_rgb.redF(); t[1] = m_rgb.greenF(); t[2] = m_rgb.blueF();
    } else {
        t[0] = m_L / 100.0; t[1] = (m_a + 128.0) / 255.0; t[2] = (m_b + 128.0) / 255.0;
    }
}

QColor IsColorPickerWidget::fromTriple(int family, const qreal t[3]) const
{
    if (family == 0) return hsb(t[0] * 360.0, t[1], t[2]);
    if (family == 1) return QColor::fromRgbF(float(clamp01(t[0])), float(clamp01(t[1])), float(clamp01(t[2])));
    return fromLab(t[0] * 100.0, t[1] * 255.0 - 128.0, t[2] * 255.0 - 128.0);
}

void IsColorPickerWidget::setFromTriple(int family, const qreal t[3])
{
    if (family == 0) setHsbState(t[0] * 360.0, t[1], t[2]);
    else if (family == 1) setRgbState(fromTriple(1, t), true);
    else setLabState(t[0] * 100.0, t[1] * 255.0 - 128.0, t[2] * 255.0 - 128.0);
}

void IsColorPickerWidget::setHsbState(qreal h, qreal s, qreal v)
{
    m_h = qBound<qreal>(0.0, h, 360.0);
    m_s = clamp01(s);
    m_v = clamp01(v);
    m_rgb = hsb(m_h, m_s, m_v);
    toLab(m_rgb, m_L, m_a, m_b);
}

void IsColorPickerWidget::setRgbState(const QColor &c, bool keepHue)
{
    m_rgb = QColor::fromRgbF(c.redF(), c.greenF(), c.blueF());
    const float hue = m_rgb.hsvHueF();
    if (hue >= 0 || !keepHue) m_h = hue >= 0 ? hue * 360.0 : 0.0;
    m_s = m_rgb.hsvSaturationF();
    m_v = m_rgb.valueF();
    toLab(m_rgb, m_L, m_a, m_b);
}

void IsColorPickerWidget::setLabState(qreal L, qreal a, qreal b)
{
    setRgbState(fromLab(L, a, b), true);
    m_L = qBound<qreal>(0.0, L, 100.0);
    m_a = qBound<qreal>(-128.0, a, 127.0);
    m_b = qBound<qreal>(-128.0, b, 127.0);
}

QColor IsColorPickerWidget::colorAtField(qreal x, qreal y) const
{
    const int fam = int(m_channel) / 3;
    const Axes &ax = kAxes[m_channel];
    qreal t[3];
    triple(fam, t);
    t[ax.x] = x;
    t[ax.y] = y;
    return snap(fromTriple(fam, t));
}

QColor IsColorPickerWidget::colorAtSlider(qreal v) const
{
    if (m_channel == Hue) return snap(hsb(v * 360.0, 1, 1));
    const int fam = int(m_channel) / 3;
    qreal t[3];
    triple(fam, t);
    t[kAxes[m_channel].s] = v;
    return snap(fromTriple(fam, t));
}

QPointF IsColorPickerWidget::fieldPosition() const
{
    qreal t[3];
    triple(int(m_channel) / 3, t);
    return QPointF(t[kAxes[m_channel].x], t[kAxes[m_channel].y]);
}

qreal IsColorPickerWidget::sliderPosition() const
{
    qreal t[3];
    triple(int(m_channel) / 3, t);
    return t[kAxes[m_channel].s];
}

void IsColorPickerWidget::setFromField(qreal x, qreal y)
{
    const int fam = int(m_channel) / 3;
    qreal t[3];
    triple(fam, t);
    t[kAxes[m_channel].x] = x;
    t[kAxes[m_channel].y] = y;
    setFromTriple(fam, t);
    if (m_webOnly) setRgbState(webSafe(m_rgb), true);
    refresh(m_field);
    Q_EMIT colorChanged(m_rgb);
}

void IsColorPickerWidget::setFromSlider(qreal v)
{
    const int fam = int(m_channel) / 3;
    qreal t[3];
    triple(fam, t);
    t[kAxes[m_channel].s] = v;
    setFromTriple(fam, t);
    if (m_webOnly) setRgbState(webSafe(m_rgb), true);
    refresh(m_slider);
    Q_EMIT colorChanged(m_rgb);
}

void IsColorPickerWidget::userSetColor(const QColor &c)
{
    setRgbState(snap(c.toRgb()), true);
    refresh(nullptr);
    Q_EMIT colorChanged(m_rgb);
}

bool IsColorPickerWidget::outOfGamut(QColor *nearest) const
{
    if (!m_gamut) return false;
    return m_gamut(m_rgb, nearest);
}

bool IsColorPickerWidget::notWebSafe(QColor *nearest) const
{
    const QColor w = webSafe(m_rgb);
    if (nearest) *nearest = w;
    return w != QColor(m_rgb.red(), m_rgb.green(), m_rgb.blue());
}

void IsColorPickerWidget::fieldEdited(int which)
{
    if (m_updating) return;
    auto val = [this](int i, qreal fallback) {
        bool ok = false;
        const int v = m_edits[i]->text().toInt(&ok);
        return ok ? qreal(qBound(kFieldInfo[i].min, v, kFieldInfo[i].max)) : fallback;
    };
    if (which <= FB) {
        setHsbState(val(FH, m_h), val(FS, m_s * 100) / 100.0, val(FB, m_v * 100) / 100.0);
    } else if (which <= FBl) {
        setRgbState(QColor(int(val(FR, m_rgb.red())), int(val(FG, m_rgb.green())), int(val(FBl, m_rgb.blue()))), true);
    } else if (which <= FLb) {
        setLabState(val(FL, m_L), val(FA, m_a), val(FLb, m_b));
    } else {
        qreal k[4];
        m_toCmyk(m_rgb, k);
        for (int i = 0; i < 4; i++) k[i] = val(FC + i, k[i] * 100) / 100.0;
        setRgbState(m_fromCmyk(k), true);
    }
    if (m_webOnly) setRgbState(webSafe(m_rgb), true);
    refresh(m_edits[which]);
    Q_EMIT colorChanged(m_rgb);
}

void IsColorPickerWidget::hexEdited()
{
    if (m_updating) return;
    QString t = m_hex->text();
    if (t.size() == 3) t = QString("%1%1%2%2%3%3").arg(t[0]).arg(t[1]).arg(t[2]);
    if (t.size() != 6) return;
    const QColor c(QStringLiteral("#") + t);
    if (!c.isValid()) return;
    setRgbState(snap(c), true);
    refresh(m_hex);
    Q_EMIT colorChanged(m_rgb);
}

void IsColorPickerWidget::refresh(QObject *source)
{
    m_updating = true;
    auto put = [&](int i, qreal v) {
        if (m_edits[i] == source) return;
        const QString s = QString::number(qRound(v));
        if (m_edits[i]->text() != s) m_edits[i]->setText(s);
    };
    put(FH, m_h >= 359.5 ? 360 : m_h);
    put(FS, m_s * 100);
    put(FB, m_v * 100);
    put(FR, m_rgb.red());
    put(FG, m_rgb.green());
    put(FBl, m_rgb.blue());
    put(FL, m_L);
    put(FA, m_a);
    put(FLb, m_b);
    qreal k[4];
    m_toCmyk(m_rgb, k);
    for (int i = 0; i < 4; i++) put(FC + i, k[i] * 100);
    if (source != m_hex) {
        const QString h = QString::asprintf("%02x%02x%02x", m_rgb.red(), m_rgb.green(), m_rgb.blue());
        if (m_hex->text() != h) m_hex->setText(h);
    }
    m_updating = false;
    m_field->update();
    m_slider->update();
    m_swatch->update();
}

// ========================================================= Color Libraries

namespace {

class LibrarySwatch : public QWidget
{
public:
    LibrarySwatch(QWidget *parent, const QColor *now, const QColor *orig) : QWidget(parent), m_now(now), m_orig(orig) {}
protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        const QRect box(0, 17, width(), 68);
        p.setPen(palette().color(QPalette::WindowText));
        p.drawText(QRect(0, 0, width(), 16), Qt::AlignCenter, i18nc("Color Picker swatch label", "new"));
        p.drawText(QRect(0, 86, width(), 16), Qt::AlignCenter, i18nc("Color Picker swatch label", "current"));
        p.fillRect(QRect(box.left(), box.top(), box.width(), box.height() / 2), *m_now);
        p.fillRect(QRect(box.left(), box.top() + box.height() / 2, box.width(), box.height() - box.height() / 2), *m_orig);
        p.setPen(QColor(20, 20, 20));
        p.drawRect(box.adjusted(0, 0, -1, -1));
    }
private:
    const QColor *m_now;
    const QColor *m_orig;
};

QIcon chipIcon(const QColor &c)
{
    QPixmap pm(40, 18);
    pm.fill(c);
    QPainter p(&pm);
    p.setPen(QColor(20, 20, 20));
    p.drawRect(0, 0, 39, 17);
    return QIcon(pm);
}

} // namespace

IsColorLibrariesDialog::IsColorLibrariesDialog(const QVector<Book> &books, int currentBook, const QColor &current, QWidget *parent)
    : QDialog(parent)
    , m_books(books)
    , m_current(current)
    , m_original(current)
{
    setWindowTitle(i18n("Color Libraries"));
    setFixedSize(kWidth, kHeight);

    QLabel *bookLabel = new QLabel(i18n("Book:"), this);
    bookLabel->setGeometry(kFieldX, 11, 40, kButtonH);
    m_book = new QComboBox(this);
    m_book->setGeometry(kFieldX + 44, 11, 232 + 10, kButtonH);
    for (const Book &b : m_books) m_book->addItem(b.name);

    m_list = new QListWidget(this);
    m_list->setGeometry(kFieldX, 45, 286, 262);
    m_list->setIconSize(QSize(40, 18));
    m_list->setUniformItemSizes(true);
    m_list->setSpacing(1);

    m_search = new QLineEdit(this);
    m_search->setGeometry(kFieldX, 318, 286, kRowH);
    m_search->setPlaceholderText(i18n("Type a color's name to select it"));

    auto button = [this](const QString &text, int y) {
        QPushButton *b = new QPushButton(text, this);
        b->setGeometry(kButtonX, y, kButtonW, kButtonH);
        b->setAutoDefault(false);
        return b;
    };
    QPushButton *ok = button(i18n("OK"), 11);
    ok->setDefault(true);
    QPushButton *cancel = button(i18n("Cancel"), 45);
    QPushButton *picker = button(i18n("Picker"), 87);

    m_swatch = new LibrarySwatch(this, &m_current, &m_original);
    m_swatch->setGeometry(kButtonX + 27, 130, 60, 104);
    m_readout = new QLabel(this);
    m_readout->setGeometry(kButtonX, 245, kButtonW, 100);
    m_readout->setAlignment(Qt::AlignHCenter | Qt::AlignTop);

    connect(ok, &QPushButton::clicked, this, &QDialog::accept);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(picker, &QPushButton::clicked, this, [this]() { m_backToPicker = true; accept(); });
    connect(m_book, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() {
        fillList();
        selectClosest(m_current);
    });
    connect(m_list, &QListWidget::currentRowChanged, this, [this](int row) {
        const int b = m_book->currentIndex();
        if (b < 0 || b >= m_books.size() || row < 0 || row >= m_books[b].entries.size()) return;
        m_current = m_books[b].entries[row].color;
        qreal L, A, B;
        toLab(m_current, L, A, B);
        m_readout->setText(QString("%1\nL: %2   a: %3   b: %4")
                               .arg(m_books[b].entries[row].name)
                               .arg(qRound(L)).arg(qRound(A)).arg(qRound(B)));
        m_swatch->update();
    });
    connect(m_list, &QListWidget::itemDoubleClicked, this, &QDialog::accept);
    connect(m_search, &QLineEdit::textEdited, this, [this](const QString &t) {
        if (t.isEmpty()) return;
        for (int i = 0; i < m_list->count(); i++) {
            if (m_list->item(i)->text().startsWith(t, Qt::CaseInsensitive)
                || m_list->item(i)->text().contains(t, Qt::CaseInsensitive)) {
                m_list->setCurrentRow(i);
                m_list->scrollToItem(m_list->item(i), QAbstractItemView::PositionAtCenter);
                return;
            }
        }
    });

    {
        QSignalBlocker blocker(m_book);
        m_book->setCurrentIndex(qBound(0, currentBook, qMax(0, int(m_books.size()) - 1)));
    }
    fillList();
    selectClosest(current);
}

void IsColorLibrariesDialog::fillList()
{
    QSignalBlocker blocker(m_list);
    m_list->clear();
    const int b = m_book->currentIndex();
    if (b < 0 || b >= m_books.size()) return;
    for (const Entry &e : m_books[b].entries) {
        new QListWidgetItem(chipIcon(e.color), e.name.isEmpty() ? e.color.name() : e.name, m_list);
    }
}

void IsColorLibrariesDialog::selectClosest(const QColor &c)
{
    const int b = m_book->currentIndex();
    if (b < 0 || b >= m_books.size() || m_books[b].entries.isEmpty()) return;
    qreal L0, a0, b0;
    toLab(c, L0, a0, b0);
    int best = 0;
    qreal bestD = 1e18;
    for (int i = 0; i < m_books[b].entries.size(); i++) {
        qreal L, A, B;
        toLab(m_books[b].entries[i].color, L, A, B);
        const qreal d = (L - L0) * (L - L0) + (A - a0) * (A - a0) + (B - b0) * (B - b0);
        if (d < bestD) { bestD = d; best = i; }
    }
    m_list->setCurrentRow(best);
    m_list->scrollToItem(m_list->item(best), QAbstractItemView::PositionAtCenter);
}

QColor IsColorLibrariesDialog::chosenColor() const { return m_current; }

int IsColorLibrariesDialog::bookIndex() const { return m_book->currentIndex(); }
