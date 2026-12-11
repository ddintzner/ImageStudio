/*
 * ImageStudio: the Photoshop-style Color Picker (body of the colour dialog).
 *
 * Plain Qt so it can be rendered on its own for UI previews
 * (define IS_COLOR_PICKER_STANDALONE). KisDlgInternalColorSelector wraps it
 * and translates between KoColor and the sRGB QColor shown here.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef IS_COLOR_PICKER_WIDGET_H
#define IS_COLOR_PICKER_WIDGET_H

#include <QColor>
#include <QDialog>
#include <QVector>
#include <QWidget>
#include <functional>

#ifdef IS_COLOR_PICKER_STANDALONE
#define IS_PICKER_EXPORT
#else
#include "kritawidgets_export.h"
#define IS_PICKER_EXPORT KRITAWIDGETS_EXPORT

#endif

class QAbstractButton;
class QButtonGroup;
class QCheckBox;
class QComboBox;
class QListWidget;
class QLabel;
class QLineEdit;
class QPushButton;
class QRadioButton;

class IS_PICKER_EXPORT IsColorPickerWidget : public QWidget
{
    Q_OBJECT
public:
    // The channel whose radio button is on: it runs along the vertical
    // slider, the other two of its model span the big field.
    enum Channel { Hue, Saturation, Brightness, Red, Green, Blue, LabL, LabA, LabB };

    // CMYK conversion (0..1 ink per channel) and the printable-gamut test.
    // Defaults are naive sRGB maths with no gamut warning; the dialog plugs
    // in the real CMYK working profile.
    using ToCmyk = std::function<void(const QColor &, qreal cmyk[4])>;
    using FromCmyk = std::function<QColor(const qreal cmyk[4])>;
    using GamutTest = std::function<bool(const QColor &, QColor *nearest)>;

    explicit IsColorPickerWidget(QWidget *parent = nullptr);
    ~IsColorPickerWidget() override;

    QColor color() const;
    void setColor(const QColor &c);          // the "new" colour, no signal
    QColor originalColor() const { return m_original; }
    void setOriginalColor(const QColor &c);  // the "current" colour

    void setChannel(Channel c);
    Channel channel() const { return m_channel; }
    void setOnlyWebColors(bool on);
    bool onlyWebColors() const { return m_webOnly; }
    void setCmykFunctions(ToCmyk to, FromCmyk from, GamutTest gamut);

    QPushButton *okButton() const { return m_ok; }
    QPushButton *cancelButton() const { return m_cancel; }
    QPushButton *addToSwatchesButton() const { return m_addSwatch; }
    QPushButton *colorLibrariesButton() const { return m_libraries; }
    QLineEdit *hexField() const { return m_hex; }

    // used by the field / slider / swatch children
    QColor colorAtField(qreal x, qreal y) const;   // x,y in 0..1 (y up)
    QColor colorAtSlider(qreal t) const;           // t in 0..1 (bottom = 0)
    QPointF fieldPosition() const;
    qreal sliderPosition() const;
    void setFromField(qreal x, qreal y);
    void setFromSlider(qreal t);
    bool outOfGamut(QColor *nearest) const;
    bool notWebSafe(QColor *nearest) const;
    void userSetColor(const QColor &c);            // emits colorChanged

Q_SIGNALS:
    void colorChanged(const QColor &c);            // user edits only

private:
    enum Field { FH, FS, FB, FR, FG, FBl, FL, FA, FLb, FC, FM, FY, FK, FieldCount };

    void buildUi();
    void triple(int family, qreal t[3]) const;
    QColor fromTriple(int family, const qreal t[3]) const;
    void setFromTriple(int family, const qreal t[3]);
    void setHsbState(qreal h, qreal s, qreal v);
    void setRgbState(const QColor &c, bool keepHue);
    void setLabState(qreal L, qreal a, qreal b);
    void refresh(QObject *source);
    void fieldEdited(int which);
    void hexEdited();
    QColor snap(const QColor &c) const;

    Channel m_channel = Hue;
    bool m_webOnly = false;
    // the state: HSB keeps the hue when the colour turns grey, Lab is kept as
    // typed so values don't drift while editing
    qreal m_h = 0, m_s = 0, m_v = 1;
    qreal m_L = 100, m_a = 0, m_b = 0;
    QColor m_rgb = Qt::white;
    QColor m_original = Qt::white;
    bool m_updating = false;

    ToCmyk m_toCmyk;
    FromCmyk m_fromCmyk;
    GamutTest m_gamut;

    QWidget *m_field = nullptr;
    QWidget *m_slider = nullptr;
    QWidget *m_swatch = nullptr;
    QLineEdit *m_edits[FieldCount] = {};
    QRadioButton *m_radios[9] = {};
    QButtonGroup *m_radioGroup = nullptr;
    QLineEdit *m_hex = nullptr;
    QCheckBox *m_webCheck = nullptr;
    QPushButton *m_ok = nullptr;
    QPushButton *m_cancel = nullptr;
    QPushButton *m_addSwatch = nullptr;
    QPushButton *m_libraries = nullptr;
};

// The "Color Libraries" dialog: pick a named colour from a book (a palette).
class IS_PICKER_EXPORT IsColorLibrariesDialog : public QDialog
{
    Q_OBJECT
public:
    struct Entry { QString name; QColor color; };
    struct Book { QString name; QVector<Entry> entries; };

    IsColorLibrariesDialog(const QVector<Book> &books, int currentBook, const QColor &current, QWidget *parent = nullptr);

    QColor chosenColor() const;
    int bookIndex() const;
    bool backToPicker() const { return m_backToPicker; }

private:
    void fillList();
    void selectClosest(const QColor &c);

    QVector<Book> m_books;
    QColor m_current;
    QColor m_original;
    bool m_backToPicker = false;
    QComboBox *m_book = nullptr;
    QListWidget *m_list = nullptr;
    QLineEdit *m_search = nullptr;
    QWidget *m_swatch = nullptr;
    QLabel *m_readout = nullptr;
};


#endif
