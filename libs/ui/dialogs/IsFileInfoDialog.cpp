/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "IsFileInfoDialog.h"

#include <QAbstractButton>
#include <QComboBox>
#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QDomDocument>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QStackedWidget>
#include <QStyle>
#include <QSysInfo>
#include <QTextStream>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

#include <functional>

#include <klocalizedstring.h>

#include <KoColorProfile.h>
#include <KoColorSpace.h>
#include <KoResourcePaths.h>

#include "KisDocument.h"
#include "KoDocumentInfo.h"

#include <kis_group_layer.h>
#include <kis_image.h>
#include <kis_node.h>
#include <kis_paint_layer.h>
#include <kis_meta_data_entry.h>
#include <kis_meta_data_schema.h>
#include <kis_meta_data_schema_registry.h>
#include <kis_meta_data_store.h>
#include <kis_meta_data_value.h>

namespace {

using KisMetaData::Schema;
using KisMetaData::Value;

const char *kTagProperty = "isFileInfoTag";
const char *kStarsProperty = "isFileInfoStars";

// How a File Info tag is mirrored into the layer metadata store.
enum class StoreKind { Text, LangAlt, Seq, Bag, Int, Marked };

struct StoreMapping {
    const char *tag;
    QString uri;
    const char *name;
    StoreKind kind;
    const char *altName; // also read from this entry (older Krita mapping)
};

const QList<StoreMapping> &storeMappings()
{
    static const QList<StoreMapping> m = {
        {"title", Schema::DublinCoreSchemaUri, "title", StoreKind::LangAlt, nullptr},
        {"author", Schema::DublinCoreSchemaUri, "creator", StoreKind::Seq, nullptr},
        {"abstract", Schema::DublinCoreSchemaUri, "description", StoreKind::LangAlt, nullptr},
        {"keyword", Schema::DublinCoreSchemaUri, "subject", StoreKind::Bag, nullptr},
        {"license", Schema::DublinCoreSchemaUri, "rights", StoreKind::LangAlt, nullptr},
        {"rating", Schema::XMPSchemaUri, "Rating", StoreKind::Int, nullptr},
        {"author-position", Schema::PhotoshopSchemaUri, "AuthorsPosition", StoreKind::Text, nullptr},
        {"description-writer", Schema::PhotoshopSchemaUri, "CaptionWriter", StoreKind::Text, nullptr},
        {"headline", Schema::PhotoshopSchemaUri, "Headline", StoreKind::Text, nullptr},
        {"origin-date", Schema::PhotoshopSchemaUri, "DateCreated", StoreKind::Text, nullptr},
        {"city", Schema::PhotoshopSchemaUri, "City", StoreKind::Text, nullptr},
        {"state", Schema::PhotoshopSchemaUri, "State", StoreKind::Text, nullptr},
        {"country", Schema::PhotoshopSchemaUri, "Country", StoreKind::Text, nullptr},
        {"credit", Schema::PhotoshopSchemaUri, "Credit", StoreKind::Text, nullptr},
        {"source", Schema::PhotoshopSchemaUri, "Source", StoreKind::Text, nullptr},
        {"instructions", Schema::PhotoshopSchemaUri, "Instructions", StoreKind::Text, nullptr},
        {"transmission-reference", Schema::PhotoshopSchemaUri, "TransmissionReference", StoreKind::Text, "JobID"},
        {"urgency", Schema::PhotoshopSchemaUri, "Urgency", StoreKind::Text, nullptr},
        {"country-code", Schema::IPTCSchemaUri, "CountryCode", StoreKind::Text, nullptr},
        {"sublocation", Schema::IPTCSchemaUri, "Location", StoreKind::Text, nullptr},
        {"subject-code", Schema::IPTCSchemaUri, "SubjectCode", StoreKind::Bag, nullptr},
        {"genre", Schema::IPTCSchemaUri, "IntellectualGenre", StoreKind::Text, nullptr},
        {"scene-code", Schema::IPTCSchemaUri, "Scene", StoreKind::Bag, nullptr},
        {"copyright-url", Schema::XMPRightsSchemaUri, "WebStatement", StoreKind::Text, nullptr},
        {"rights-usage", Schema::XMPRightsSchemaUri, "UsageTerms", StoreKind::LangAlt, nullptr},
        {"copyright-status", Schema::XMPRightsSchemaUri, "Marked", StoreKind::Marked, nullptr},
    };
    return m;
}

QString formatNumber(double v, int decimals)
{
    return QLocale().toString(v, 'f', decimals);
}

// Readable text for any metadata value.
QString valueText(const Value &v)
{
    switch (v.type()) {
    case Value::Variant:
        return v.asVariant().toString();
    case Value::Rational: {
        const KisMetaData::Rational r = v.asRational();
        if (r.denominator == 0) return QString();
        if (r.numerator % r.denominator == 0) return QString::number(r.numerator / r.denominator);
        return formatNumber(v.asDouble(), 2);
    }
    case Value::LangArray: {
        const QMap<QString, Value> langs = v.asLangArray();
        if (langs.contains("x-default")) return valueText(langs.value("x-default"));
        if (!langs.isEmpty()) return valueText(langs.first());
        return QString();
    }
    case Value::OrderedArray:
    case Value::UnorderedArray:
    case Value::AlternativeArray: {
        QStringList parts;
        Q_FOREACH (const Value &item, v.asArray()) {
            parts << valueText(item);
        }
        return parts.join(QStringLiteral("; "));
    }
    case Value::Structure: {
        QStringList parts;
        const QMap<QString, Value> s = v.asStructure();
        for (auto it = s.constBegin(); it != s.constEnd(); ++it) {
            parts << it.key() + QStringLiteral(": ") + valueText(it.value());
        }
        return parts.join(QStringLiteral(", "));
    }
    default:
        return QString();
    }
}

QString formatDateText(const QString &raw)
{
    if (raw.isEmpty()) return QString();
    QDateTime t = QDateTime::fromString(raw, Qt::ISODate);
    if (!t.isValid()) t = QDateTime::fromString(raw, QStringLiteral("yyyy:MM:dd HH:mm:ss"));
    if (!t.isValid()) return raw;
    return QLocale().toString(t, QLocale::ShortFormat);
}

// Walks the layer tree for paint layers (export reads metadata from those).
void collectPaintLayers(KisNodeSP node, QList<KisPaintLayer*> &out)
{
    if (!node) return;
    if (KisPaintLayer *pl = dynamic_cast<KisPaintLayer*>(node.data())) {
        out << pl;
    }
    for (KisNodeSP child = node->firstChild(); child; child = child->nextSibling()) {
        collectPaintLayers(child, out);
    }
}

void setStars(QWidget *stars, int rating)
{
    rating = qBound(0, rating, 5);
    stars->setProperty(kStarsProperty, rating);
    const QList<QToolButton*> buttons = stars->findChildren<QToolButton*>();
    for (int i = 0; i < buttons.size(); ++i) {
        buttons[i]->setText(i < rating ? QStringLiteral("★") : QStringLiteral("☆"));
    }
}

} // namespace

struct IsFileInfoDialog::Private
{
    KisDocument *doc {nullptr};
    KoDocumentInfo *info {nullptr};
    KisMetaData::Store *source {nullptr};   ///< store the file was opened with (may be null)
    QList<KisPaintLayer*> paintLayers;

    QMap<QString, QString> values;     ///< current edited values by tag
    QMap<QString, QString> original;   ///< values when the dialog opened
    QMultiMap<QString, QWidget*> editors;
    bool resetRequested {false};
    bool changed {false};

    QListWidget *nav {nullptr};
    QStackedWidget *pages {nullptr};

    // ---- metadata store reading ----
    const Value *storeValue(const QString &uri, const QString &name) const
    {
        if (!source || name.isEmpty()) return nullptr;
        if (!source->containsEntry(uri, name)) return nullptr;
        return &source->getValue(uri, name);
    }
    QString storeText(const QString &uri, const QString &name) const
    {
        const Value *v = storeValue(uri, name);
        return v ? valueText(*v) : QString();
    }
    QString exif(const QString &name) const { return storeText(Schema::EXIFSchemaUri, name); }
    QString tiff(const QString &name) const { return storeText(Schema::TIFFSchemaUri, name); }

    // ---- editors ----
    QString editorValue(QWidget *w) const
    {
        if (QLineEdit *le = qobject_cast<QLineEdit*>(w)) return le->text();
        if (QPlainTextEdit *te = qobject_cast<QPlainTextEdit*>(w)) return te->toPlainText();
        if (QComboBox *cb = qobject_cast<QComboBox*>(w)) return cb->currentData().toString();
        if (w->property(kStarsProperty).isValid()) {
            const int r = w->property(kStarsProperty).toInt();
            return r > 0 ? QString::number(r) : QString();
        }
        return QString();
    }
    void setEditorValue(QWidget *w, const QString &v)
    {
        const bool blocked = w->blockSignals(true);
        if (QLineEdit *le = qobject_cast<QLineEdit*>(w)) {
            le->setText(v);
        } else if (QPlainTextEdit *te = qobject_cast<QPlainTextEdit*>(w)) {
            te->setPlainText(v);
        } else if (QComboBox *cb = qobject_cast<QComboBox*>(w)) {
            const int i = cb->findData(v);
            cb->setCurrentIndex(i >= 0 ? i : 0);
        } else if (w->property(kStarsProperty).isValid()) {
            setStars(w, v.toInt());
        }
        w->blockSignals(blocked);
    }
    void edited(const QString &tag, QWidget *from)
    {
        values[tag] = editorValue(from);
        // Several pages share a tag (City on Origin and IPTC, ...): keep them in step.
        for (auto it = editors.constFind(tag); it != editors.constEnd() && it.key() == tag; ++it) {
            if (it.value() != from) setEditorValue(it.value(), values[tag]);
        }
    }
    void applyValues(const QMap<QString, QString> &incoming, bool onlyNonEmpty)
    {
        for (auto it = incoming.constBegin(); it != incoming.constEnd(); ++it) {
            if (onlyNonEmpty && it.value().isEmpty()) continue;
            if (!editors.contains(it.key())) continue;
            values[it.key()] = it.value();
            for (auto e = editors.constFind(it.key()); e != editors.constEnd() && e.key() == it.key(); ++e) {
                setEditorValue(e.value(), it.value());
            }
        }
    }

    void loadValues()
    {
        const QStringList tags = {
            "title", "author", "author-position", "abstract", "rating", "description-writer",
            "keyword", "copyright-status", "license", "copyright-url", "headline", "origin-date",
            "city", "state", "country", "country-code", "sublocation", "credit", "source",
            "instructions", "transmission-reference", "urgency", "creator-address",
            "creator-city", "creator-state", "creator-postal", "creator-country", "creator-phone",
            "creator-email", "creator-url", "subject-code", "genre", "scene-code", "rights-usage",
            "person-shown", "event", "org-name", "org-code", "model-release", "property-release",
            "additional-model-info", "location-created", "location-shown", "image-supplier",
            "digital-source-type"};
        Q_FOREACH (const QString &tag, tags) {
            values[tag] = info->aboutInfo(tag);
        }
        // Fill blanks from the metadata the file was opened with.
        Q_FOREACH (const StoreMapping &m, storeMappings()) {
            const QString tag = QString::fromLatin1(m.tag);
            if (!values.value(tag).isEmpty()) continue;
            QString v = storeText(m.uri, QString::fromLatin1(m.name));
            if (v.isEmpty() && m.altName) v = storeText(m.uri, QString::fromLatin1(m.altName));
            if (v.isEmpty()) continue;
            if (m.kind == StoreKind::Marked) {
                const QString l = v.toLower();
                v = (l == "true" || l == "1") ? QStringLiteral("copyrighted")
                  : (l == "false" || l == "0") ? QStringLiteral("public-domain") : QString();
            }
            values[tag] = v;
        }
        if (values.value("author").isEmpty()) {
            values["author"] = info->authorInfo("creator");
        }
        if (values.value("abstract").isEmpty()) {
            values["abstract"] = info->aboutInfo("subject");
        }
        original = values;
    }

    // ---- writing back ----
    void writeStore()
    {
        // Use the layer that already carries the file's metadata; otherwise the
        // bottom paint layer, so export picks the fields up.
        KisMetaData::Store *target = source;
        if (!target && !paintLayers.isEmpty()) target = paintLayers.first()->metaData();
        if (!target) return;

        KisMetaData::SchemaRegistry *reg = KisMetaData::SchemaRegistry::instance();
        Q_FOREACH (const StoreMapping &m, storeMappings()) {
            const QString tag = QString::fromLatin1(m.tag);
            if (values.value(tag) == original.value(tag)) continue;
            const KisMetaData::Schema *schema = reg->schemaFromUri(m.uri);
            if (!schema) continue;
            const QString name = QString::fromLatin1(m.name);
            if (target->containsEntry(m.uri, name)) target->removeEntry(m.uri, name);
            if (m.altName && target->containsEntry(m.uri, QString::fromLatin1(m.altName))) {
                target->removeEntry(m.uri, QString::fromLatin1(m.altName));
            }
            const QString text = values.value(tag).trimmed();
            if (text.isEmpty()) continue;

            Value v;
            switch (m.kind) {
            case StoreKind::Text:
                v = Value(QVariant(text));
                break;
            case StoreKind::Int:
                v = Value(QVariant(text.toInt()));
                break;
            case StoreKind::LangAlt: {
                Value item{QVariant(text)};
                item.addPropertyQualifier("xml:lang", Value(QVariant(QStringLiteral("x-default"))));
                v = Value(QList<Value>() << item, Value::LangArray);
                break;
            }
            case StoreKind::Seq:
            case StoreKind::Bag: {
                QList<Value> items;
                Q_FOREACH (const QString &part, text.split(QRegularExpression("[;,]"), Qt::SkipEmptyParts)) {
                    if (!part.trimmed().isEmpty()) items << Value(QVariant(part.trimmed()));
                }
                v = Value(items, m.kind == StoreKind::Seq ? Value::OrderedArray : Value::UnorderedArray);
                break;
            }
            case StoreKind::Marked:
                if (text == "copyrighted") v = Value(QVariant(QStringLiteral("True")));
                else if (text == "public-domain") v = Value(QVariant(QStringLiteral("False")));
                else continue;
                break;
            }
            target->addEntry(KisMetaData::Entry(schema, name, v));
        }
    }

    // ---- templates ----
    static QString templateFolder()
    {
        const QString dir = KoResourcePaths::getAppDataLocation() + QStringLiteral("/fileinfo-templates");
        QDir().mkpath(dir);
        return dir;
    }
    bool saveTemplate(const QString &path) const
    {
        QDomDocument dom;
        QDomElement root = dom.createElement(QStringLiteral("fileinfo-template"));
        root.setAttribute(QStringLiteral("version"), 1);
        dom.appendChild(root);
        for (auto it = values.constBegin(); it != values.constEnd(); ++it) {
            if (it.value().isEmpty()) continue;
            QDomElement e = dom.createElement(QStringLiteral("field"));
            e.setAttribute(QStringLiteral("tag"), it.key());
            e.appendChild(dom.createTextNode(it.value()));
            root.appendChild(e);
        }
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
        f.write(dom.toByteArray(2));
        return true;
    }
    bool loadTemplate(const QString &path)
    {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) return false;
        QDomDocument dom;
        if (!dom.setContent(&f)) return false;
        QDomElement root = dom.documentElement();
        if (root.tagName() != QLatin1String("fileinfo-template")) return false;
        QMap<QString, QString> incoming;
        for (QDomElement e = root.firstChildElement(QStringLiteral("field")); !e.isNull();
             e = e.nextSiblingElement(QStringLiteral("field"))) {
            incoming[e.attribute(QStringLiteral("tag"))] = e.text();
        }
        applyValues(incoming, true);
        return true;
    }
};

// ---------------------------------------------------------------------------
// Page building helpers

namespace {

class FormBuilder
{
public:
    FormBuilder(IsFileInfoDialog::Private *d, QWidget *host)
        : m_d(d)
    {
        QScrollArea *scroll = new QScrollArea(host);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setWidgetResizable(true);
        QWidget *body = new QWidget(scroll);
        m_grid = new QGridLayout(body);
        m_grid->setContentsMargins(24, 8, 16, 8);
        m_grid->setHorizontalSpacing(12);
        m_grid->setVerticalSpacing(8);
        m_grid->setColumnStretch(1, 1);
        scroll->setWidget(body);
        m_page = scroll;
    }

    QWidget *page()
    {
        m_grid->setRowStretch(m_row, 1);
        return m_page;
    }

    QLabel *label(const QString &text)
    {
        QLabel *l = new QLabel(text + QLatin1Char(':'));
        l->setAlignment(Qt::AlignRight | Qt::AlignTop);
        l->setContentsMargins(0, 4, 0, 0);
        return l;
    }

    void bind(const QString &tag, QWidget *w)
    {
        w->setProperty(kTagProperty, tag);
        m_d->editors.insert(tag, w);
        m_d->setEditorValue(w, m_d->values.value(tag));
    }

    QLineEdit *line(const QString &text, const QString &tag, QWidget *trailing = nullptr)
    {
        QLineEdit *le = new QLineEdit;
        bind(tag, le);
        IsFileInfoDialog::Private *d = m_d;
        QObject::connect(le, &QLineEdit::textEdited, le, [d, tag, le]() { d->edited(tag, le); });
        m_grid->addWidget(label(text), m_row, 0);
        if (trailing) {
            QHBoxLayout *h = new QHBoxLayout;
            h->setContentsMargins(0, 0, 0, 0);
            h->addWidget(le, 1);
            h->addWidget(trailing);
            m_grid->addLayout(h, m_row++, 1);
        } else {
            m_grid->addWidget(le, m_row++, 1);
        }
        return le;
    }

    QPlainTextEdit *multi(const QString &text, const QString &tag, int height = 80)
    {
        QPlainTextEdit *te = new QPlainTextEdit;
        te->setTabChangesFocus(true);
        te->setFixedHeight(height);
        bind(tag, te);
        IsFileInfoDialog::Private *d = m_d;
        QObject::connect(te, &QPlainTextEdit::textChanged, te, [d, tag, te]() { d->edited(tag, te); });
        m_grid->addWidget(label(text), m_row, 0);
        m_grid->addWidget(te, m_row++, 1);
        return te;
    }

    QComboBox *combo(const QString &text, const QString &tag, const QList<QPair<QString, QString>> &items)
    {
        QComboBox *cb = new QComboBox;
        for (const auto &it : items) cb->addItem(it.first, it.second);
        cb->setMinimumWidth(220);
        bind(tag, cb);
        IsFileInfoDialog::Private *d = m_d;
        QObject::connect(cb, QOverload<int>::of(&QComboBox::currentIndexChanged), cb,
                         [d, tag, cb]() { d->edited(tag, cb); });
        m_grid->addWidget(label(text), m_row, 0);
        QHBoxLayout *h = new QHBoxLayout;
        h->setContentsMargins(0, 0, 0, 0);
        h->addWidget(cb);
        h->addStretch(1);
        m_grid->addLayout(h, m_row++, 1);
        return cb;
    }

    void stars(const QString &text, const QString &tag)
    {
        QWidget *w = new QWidget;
        w->setProperty(kStarsProperty, 0);
        QHBoxLayout *h = new QHBoxLayout(w);
        h->setContentsMargins(0, 0, 0, 0);
        h->setSpacing(2);
        IsFileInfoDialog::Private *d = m_d;
        for (int i = 1; i <= 5; ++i) {
            QToolButton *b = new QToolButton(w);
            b->setAutoRaise(true);
            b->setCursor(Qt::PointingHandCursor);
            QFont f = b->font();
            f.setPointSizeF(f.pointSizeF() * 1.6);
            b->setFont(f);
            b->setToolTip(i18np("%1 star", "%1 stars", i));
            h->addWidget(b);
            QObject::connect(b, &QToolButton::clicked, w, [d, tag, w, i]() {
                // Clicking the current rating again clears it, like PS.
                const int now = w->property(kStarsProperty).toInt();
                setStars(w, now == i ? 0 : i);
                d->edited(tag, w);
            });
        }
        h->addStretch(1);
        bind(tag, w);
        m_grid->addWidget(label(text), m_row, 0, Qt::AlignVCenter | Qt::AlignRight);
        m_grid->addWidget(w, m_row++, 1);
    }

    void note(const QString &text)
    {
        QLabel *l = new QLabel(QStringLiteral("ⓘ  ") + text);
        l->setWordWrap(true);
        QPalette p = l->palette();
        p.setColor(QPalette::WindowText, p.color(QPalette::Disabled, QPalette::WindowText));
        l->setPalette(p);
        m_grid->addWidget(l, m_row++, 1);
    }

    void separator()
    {
        QFrame *line = new QFrame;
        line->setFrameShape(QFrame::HLine);
        line->setFrameShadow(QFrame::Sunken);
        m_grid->addWidget(line, m_row++, 0, 1, 2);
    }

    void header(const QString &text)
    {
        QLabel *l = new QLabel(text);
        QFont f = l->font();
        f.setBold(true);
        l->setFont(f);
        l->setContentsMargins(0, m_row ? 10 : 0, 0, 2);
        m_grid->addWidget(l, m_row++, 0, 1, 2);
    }

    void widgetRow(QWidget *w)
    {
        m_grid->addWidget(w, m_row++, 1, Qt::AlignLeft);
    }

    void readOnly(const QString &text, const QString &value)
    {
        QLabel *l = label(text);
        l->setContentsMargins(0, 0, 0, 0);
        QLabel *v = new QLabel(value);
        v->setTextInteractionFlags(Qt::TextSelectableByMouse);
        v->setWordWrap(true);
        m_grid->addWidget(l, m_row, 0);
        m_grid->addWidget(v, m_row++, 1);
    }

private:
    IsFileInfoDialog::Private *m_d;
    QGridLayout *m_grid {nullptr};
    QWidget *m_page {nullptr};
    int m_row {0};
};

const QList<QPair<QString, QString>> copyrightItems()
{
    return {{i18n("Unknown"), QString()},
            {i18n("Copyrighted"), QStringLiteral("copyrighted")},
            {i18n("Public Domain"), QStringLiteral("public-domain")}};
}

QString mapInt(const QString &raw, const QMap<int, QString> &names)
{
    if (raw.isEmpty()) return raw;
    bool ok = false;
    const int v = raw.toInt(&ok);
    return ok && names.contains(v) ? names.value(v) : raw;
}

} // namespace

// ---------------------------------------------------------------------------

IsFileInfoDialog::IsFileInfoDialog(KisDocument *document, QWidget *parent)
    : QDialog(parent)
    , d(new Private)
{
    d->doc = document;
    d->info = document->documentInfo();
    setObjectName(QStringLiteral("IsFileInfoDialog"));

    KisImageSP image = document->image();
    if (image) {
        collectPaintLayers(image->rootLayer(), d->paintLayers);
        Q_FOREACH (KisPaintLayer *pl, d->paintLayers) {
            if (!pl->metaData()->empty()) {
                d->source = pl->metaData();
                break;
            }
        }
    }
    d->loadValues();

    // Title = file name, like PS.
    const QString path = document->path();
    QString title = path.isEmpty() ? QString() : QFileInfo(path).fileName();
    if (title.isEmpty()) title = image ? image->objectName() : QString();
    if (title.isEmpty()) title = i18n("Untitled");
    setWindowTitle(title);

    setStyleSheet(QStringLiteral(
        "QListWidget#isFileInfoNav { border: 1px solid palette(dark); padding: 2px; }"
        "QListWidget#isFileInfoNav::item { padding: 6px 10px; }"
        "QPushButton[isPill=\"true\"], QToolButton[isPill=\"true\"] {"
        "  border: 1px solid palette(mid); border-radius: 13px; padding: 4px 22px;"
        "  background: palette(button); min-height: 18px; }"
        "QPushButton[isPill=\"true\"]:hover { border-color: palette(highlight); }"
        "QPushButton[isPill=\"true\"]:disabled { color: palette(mid); }"));

    QVBoxLayout *outer = new QVBoxLayout(this);
    outer->setContentsMargins(18, 18, 18, 14);
    outer->setSpacing(14);

    QHBoxLayout *body = new QHBoxLayout;
    body->setSpacing(18);
    outer->addLayout(body, 1);

    d->nav = new QListWidget(this);
    d->nav->setObjectName(QStringLiteral("isFileInfoNav"));
    d->nav->setFixedWidth(200);
    d->nav->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    body->addWidget(d->nav);

    d->pages = new QStackedWidget(this);
    body->addWidget(d->pages, 1);

    auto addPage = [this](const QString &name, QWidget *page, bool enabled) {
        QListWidgetItem *item = new QListWidgetItem(name, d->nav);
        if (!enabled) {
            item->setFlags(Qt::NoItemFlags);
            item->setToolTip(i18n("Not available for this document"));
        }
        d->pages->addWidget(page ? page : new QWidget);
    };

    const QString sepNote = i18n("Semicolons or commas can be used to separate multiple values");

    // ---------------- Basic ----------------
    {
        FormBuilder f(d, this);
        f.line(i18n("Document Title"), "title");
        f.line(i18n("Author"), "author");
        f.note(sepNote);
        f.line(i18n("Author Title"), "author-position");
        f.multi(i18n("Description"), "abstract", 90);
        f.stars(i18n("Rating"), "rating");
        f.line(i18n("Description Writer"), "description-writer");
        f.multi(i18n("Keywords"), "keyword", 90);
        f.note(sepNote);
        f.separator();
        f.combo(i18n("Copyright Status"), "copyright-status", copyrightItems());
        f.multi(i18n("Copyright Notice"), "license", 90);

        QToolButton *go = new QToolButton;
        go->setAutoRaise(true);
        go->setText(QStringLiteral("↗"));
        go->setToolTip(i18n("Open the copyright info URL"));
        QLineEdit *url = f.line(i18n("Copyright Info URL"), "copyright-url", go);
        connect(go, &QToolButton::clicked, this, [url]() {
            const QUrl u = QUrl::fromUserInput(url->text().trimmed());
            if (u.isValid() && !url->text().trimmed().isEmpty()) QDesktopServices::openUrl(u);
        });
        f.separator();

        QString modified = d->info->aboutInfo("date");
        if (modified.isEmpty() && !path.isEmpty() && QFileInfo::exists(path)) {
            modified = QFileInfo(path).lastModified().toString(Qt::ISODate);
        }
        QString created = d->info->aboutInfo("creation-date");
        const QString exifCreated = d->exif(QStringLiteral("DateTimeOriginal"));
        if (!exifCreated.isEmpty()) created = exifCreated;

        QString app = d->info->originalGenerator();
        const QString creatorTool = d->storeText(Schema::XMPSchemaUri, QStringLiteral("CreatorTool"));
        if (!creatorTool.isEmpty()) app = creatorTool;
        if (app.isEmpty() || app.contains(QLatin1String("krita"), Qt::CaseInsensitive)) {
            const QString version = QCoreApplication::applicationVersion();
            app = QStringLiteral("ImageStudio%1 (%2)")
                      .arg(version.isEmpty() ? QString() : QLatin1Char(' ') + version,
                           QSysInfo::productType() == QLatin1String("windows") ? QStringLiteral("Windows")
                                                                              : QSysInfo::prettyProductName());
        }
        f.readOnly(i18n("Creation Date"), formatDateText(created));
        f.readOnly(i18n("Modification Date"), formatDateText(modified));
        f.readOnly(i18n("Application"), app);
        f.readOnly(i18n("Format"), QString::fromLatin1(document->mimeType()));
        addPage(i18n("Basic"), f.page(), true);
    }

    // ---------------- Camera Data ----------------
    {
        FormBuilder f(d, this);
        QString exposure;
        if (const Value *v = d->storeValue(Schema::EXIFSchemaUri, QStringLiteral("ExposureTime"))) {
            const double s = v->asDouble();
            if (s > 0.0 && s < 1.0) exposure = QStringLiteral("1/%1 s").arg(qRound(1.0 / s));
            else if (s > 0.0) exposure = formatNumber(s, 1) + QStringLiteral(" s");
        }
        QString fstop;
        if (const Value *v = d->storeValue(Schema::EXIFSchemaUri, QStringLiteral("FNumber"))) {
            if (v->asDouble() > 0.0) fstop = QStringLiteral("f/") + formatNumber(v->asDouble(), 1);
        }
        QString focal;
        if (const Value *v = d->storeValue(Schema::EXIFSchemaUri, QStringLiteral("FocalLength"))) {
            if (v->asDouble() > 0.0) focal = formatNumber(v->asDouble(), 1) + QStringLiteral(" mm");
        }
        QString flash;
        if (const Value *v = d->storeValue(Schema::EXIFSchemaUri, QStringLiteral("Flash"))) {
            const QMap<QString, Value> s = v->asStructure();
            if (s.contains(QStringLiteral("Fired"))) {
                flash = s.value(QStringLiteral("Fired")).asVariant().toBool() ? i18n("Fired") : i18n("Did not fire");
            } else {
                flash = valueText(*v);
            }
        }
        QString dims;
        QString px = d->exif(QStringLiteral("PixelXDimension"));
        QString py = d->exif(QStringLiteral("PixelYDimension"));
        if ((px.isEmpty() || py.isEmpty()) && image) {
            px = QString::number(image->width());
            py = QString::number(image->height());
        }
        if (!px.isEmpty()) dims = px + QStringLiteral(" × ") + py;

        QString lens = d->exif(QStringLiteral("LensModel"));
        if (lens.isEmpty()) lens = d->exif(QStringLiteral("LensSpecification"));

        f.readOnly(i18n("Make"), d->tiff(QStringLiteral("Make")));
        f.readOnly(i18n("Model"), d->tiff(QStringLiteral("Model")));
        f.readOnly(i18n("Date Time Original"), formatDateText(d->exif(QStringLiteral("DateTimeOriginal"))));
        f.readOnly(i18n("Exposure Time"), exposure);
        f.readOnly(i18n("F-Stop"), fstop);
        f.readOnly(i18n("ISO Speed Ratings"), d->exif(QStringLiteral("ISOSpeedRatings")));
        f.readOnly(i18n("Focal Length"), focal);
        f.readOnly(i18n("Lens"), lens);
        f.readOnly(i18n("Flash"), flash);
        f.readOnly(i18n("Exposure Program"),
                   mapInt(d->exif(QStringLiteral("ExposureProgram")),
                          {{0, i18n("Not defined")}, {1, i18n("Manual")}, {2, i18n("Normal program")},
                           {3, i18n("Aperture priority")}, {4, i18n("Shutter priority")},
                           {5, i18n("Creative program")}, {6, i18n("Action program")},
                           {7, i18n("Portrait mode")}, {8, i18n("Landscape mode")}}));
        f.readOnly(i18n("Metering Mode"),
                   mapInt(d->exif(QStringLiteral("MeteringMode")),
                          {{0, i18n("Unknown")}, {1, i18n("Average")}, {2, i18n("Center weighted average")},
                           {3, i18n("Spot")}, {4, i18n("Multi-spot")}, {5, i18n("Pattern")},
                           {6, i18n("Partial")}, {255, i18n("Other")}}));
        f.readOnly(i18n("White Balance"),
                   mapInt(d->exif(QStringLiteral("WhiteBalance")), {{0, i18n("Auto")}, {1, i18n("Manual")}}));
        f.readOnly(i18n("Pixel Dimensions"), dims);
        f.readOnly(i18n("Orientation"),
                   mapInt(d->tiff(QStringLiteral("Orientation")),
                          {{1, i18n("Normal")}, {2, i18n("Flipped horizontal")}, {3, i18n("Rotated 180°")},
                           {4, i18n("Flipped vertical")}, {5, i18n("Transposed")},
                           {6, i18n("Rotated 90° CW")}, {7, i18n("Transverse")},
                           {8, i18n("Rotated 90° CCW")}}));
        if (image) {
            f.readOnly(i18n("Resolution"),
                       i18n("%1 pixels/inch", formatNumber(image->xRes() * 72.0, 0)));
        }
        f.note(i18n("Camera data comes from the file and is read-only."));
        addPage(i18n("Camera Data"), f.page(), true);
    }

    // ---------------- Origin ----------------
    {
        FormBuilder f(d, this);
        f.line(i18n("Date Created"), "origin-date");
        f.line(i18n("City"), "city");
        f.line(i18n("State/Province"), "state");
        f.line(i18n("Country"), "country");
        f.line(i18n("Credit Line"), "credit");
        f.line(i18n("Source"), "source");
        f.line(i18n("Headline"), "headline");
        f.multi(i18n("Instructions"), "instructions", 80);
        f.line(i18n("Transmission Reference"), "transmission-reference");
        f.combo(i18n("Urgency"), "urgency",
                {{i18n("None"), QString()}, {i18n("High"), "1"}, {"2", "2"}, {"3", "3"}, {"4", "4"},
                 {i18n("Normal"), "5"}, {"6", "6"}, {"7", "7"}, {i18n("Low"), "8"}});
        addPage(i18n("Origin"), f.page(), true);
    }

    // ---------------- IPTC (Core) ----------------
    {
        FormBuilder f(d, this);
        f.header(i18n("Content"));
        f.line(i18n("Headline"), "headline");
        f.multi(i18n("Description"), "abstract", 70);
        f.multi(i18n("Keywords"), "keyword", 60);
        f.note(sepNote);
        f.line(i18n("IPTC Subject Code"), "subject-code");
        f.line(i18n("Description Writer"), "description-writer");
        f.header(i18n("Image"));
        f.line(i18n("Date Created"), "origin-date");
        f.line(i18n("Intellectual Genre"), "genre");
        f.line(i18n("IPTC Scene Code"), "scene-code");
        f.line(i18n("Sublocation"), "sublocation");
        f.line(i18n("City"), "city");
        f.line(i18n("State/Province"), "state");
        f.line(i18n("Country"), "country");
        f.line(i18n("ISO Country Code"), "country-code");
        f.header(i18n("Status"));
        f.line(i18n("Title"), "title");
        f.line(i18n("Job Identifier"), "transmission-reference");
        f.multi(i18n("Instructions"), "instructions", 60);
        f.line(i18n("Credit Line"), "credit");
        f.line(i18n("Source"), "source");
        f.multi(i18n("Copyright Notice"), "license", 60);
        f.multi(i18n("Rights Usage Terms"), "rights-usage", 60);
        f.header(i18n("Contact"));
        f.line(i18n("Creator"), "author");
        f.line(i18n("Creator's Job Title"), "author-position");
        f.line(i18n("Address"), "creator-address");
        f.line(i18n("City"), "creator-city");
        f.line(i18n("State/Province"), "creator-state");
        f.line(i18n("Postal Code"), "creator-postal");
        f.line(i18n("Country"), "creator-country");
        f.line(i18n("Phone(s)"), "creator-phone");
        f.line(i18n("Email(s)"), "creator-email");
        f.line(i18n("Website(s)"), "creator-url");
        addPage(i18n("IPTC"), f.page(), true);
    }

    // ---------------- IPTC Extension ----------------
    {
        FormBuilder f(d, this);
        f.header(i18n("Description of the Image"));
        f.line(i18n("Person Shown"), "person-shown");
        f.line(i18n("Location Created"), "location-created");
        f.line(i18n("Location Shown"), "location-shown");
        f.line(i18n("Name of Organization"), "org-name");
        f.line(i18n("Code of Organization"), "org-code");
        f.line(i18n("Event"), "event");
        f.header(i18n("Models"));
        f.multi(i18n("Additional Model Information"), "additional-model-info", 60);
        f.combo(i18n("Model Release Status"), "model-release",
                {{i18n("None"), QString()}, {i18n("Not Applicable"), "not-applicable"},
                 {i18n("Unlimited Model Releases"), "unlimited"}, {i18n("Limited or Incomplete"), "limited"}});
        f.combo(i18n("Property Release Status"), "property-release",
                {{i18n("None"), QString()}, {i18n("Not Applicable"), "not-applicable"},
                 {i18n("Unlimited Property Releases"), "unlimited"}, {i18n("Limited or Incomplete"), "limited"}});
        f.header(i18n("Administrative"));
        f.line(i18n("Image Supplier"), "image-supplier");
        f.combo(i18n("Digital Source Type"), "digital-source-type",
                {{i18n("None"), QString()},
                 {i18n("Original digital capture"), "digitalCapture"},
                 {i18n("Digitized from negative"), "negativeFilm"},
                 {i18n("Digitized from positive"), "positiveFilm"},
                 {i18n("Digitized from print"), "print"},
                 {i18n("Created by software"), "softwareImage"},
                 {i18n("Composite"), "composite"}});
        addPage(i18n("IPTC Extension"), f.page(), true);
    }

    // ---------------- GPS Data ----------------
    bool hasGps = false;
    {
        FormBuilder f(d, this);
        auto coord = [this](const QString &name, const QString &refName) -> QString {
            const Value *v = d->storeValue(Schema::EXIFSchemaUri, name);
            if (!v) return QString();
            QString text;
            const QList<Value> parts = v->asArray();
            if (parts.size() == 3) {
                text = QStringLiteral("%1° %2' %3\"")
                           .arg(qRound(parts[0].asDouble()))
                           .arg(qRound(parts[1].asDouble()))
                           .arg(formatNumber(parts[2].asDouble(), 2));
            } else {
                text = valueText(*v);
            }
            const QString ref = d->exif(refName);
            return ref.isEmpty() ? text : text + QLatin1Char(' ') + ref;
        };
        const QString lat = coord(QStringLiteral("GPSLatitude"), QStringLiteral("GPSLatitudeRef"));
        const QString lon = coord(QStringLiteral("GPSLongitude"), QStringLiteral("GPSLongitudeRef"));
        QString alt;
        if (const Value *v = d->storeValue(Schema::EXIFSchemaUri, QStringLiteral("GPSAltitude"))) {
            alt = formatNumber(v->asDouble(), 1) + QStringLiteral(" m");
        }
        hasGps = !lat.isEmpty() || !lon.isEmpty();
        f.readOnly(i18n("Latitude"), lat);
        f.readOnly(i18n("Longitude"), lon);
        f.readOnly(i18n("Altitude"), alt);
        f.readOnly(i18n("Date Stamp"), d->exif(QStringLiteral("GPSDateStamp")));
        f.readOnly(i18n("Time Stamp"), d->exif(QStringLiteral("GPSTimeStamp")));
        f.readOnly(i18n("Image Direction"), d->exif(QStringLiteral("GPSImgDirection")));
        f.readOnly(i18n("Map Datum"), d->exif(QStringLiteral("GPSMapDatum")));
        addPage(i18n("GPS Data"), f.page(), hasGps);
    }

    addPage(i18n("Audio Data"), nullptr, false);
    addPage(i18n("Video Data"), nullptr, false);

    // ---------------- ImageStudio (PS "Photoshop" page) ----------------
    {
        FormBuilder f(d, this);
        f.header(i18n("Document"));
        if (image) {
            const KoColorSpace *cs = image->colorSpace();
            f.readOnly(i18n("Color Mode"), cs ? cs->name() : QString());
            f.readOnly(i18n("ICC Profile"), cs && cs->profile() ? cs->profile()->name() : i18n("Untagged"));
            f.readOnly(i18n("Dimensions"),
                       i18n("%1 × %2 pixels", image->width(), image->height()));
            f.readOnly(i18n("Resolution"), i18n("%1 pixels/inch", formatNumber(image->xRes() * 72.0, 0)));
            f.readOnly(i18n("Layers"), QString::number(d->paintLayers.size()));
        }
        f.header(i18n("Editing"));
        f.readOnly(i18n("Initial Creator"), d->info->aboutInfo("initial-creator"));
        f.readOnly(i18n("Revision"), d->info->aboutInfo("editing-cycles"));
        const int secs = d->info->aboutInfo("editing-time").toInt();
        f.readOnly(i18n("Total Editing Time"),
                   QStringLiteral("%1:%2:%3")
                       .arg(secs / 3600, 2, 10, QLatin1Char('0'))
                       .arg((secs % 3600) / 60, 2, 10, QLatin1Char('0'))
                       .arg(secs % 60, 2, 10, QLatin1Char('0')));
        QPushButton *reset = new QPushButton(i18n("Reset Editing Data"));
        reset->setToolTip(i18n("Reset revision, editing time and creation date when you press OK"));
        reset->setCheckable(true);
        connect(reset, &QPushButton::toggled, this, [this](bool on) { d->resetRequested = on; });
        f.widgetRow(reset);
        addPage(i18n("ImageStudio"), f.page(), true);
    }

    addPage(i18n("DICOM"), nullptr, false);
    addPage(i18n("AEM Properties"), nullptr, false);

    // ---------------- Raw Data ----------------
    {
        QPlainTextEdit *raw = new QPlainTextEdit;
        raw->setReadOnly(true);
        raw->setLineWrapMode(QPlainTextEdit::NoWrap);
        QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
        raw->setFont(mono);
        QString text;
        QTextStream ts(&text);
        ts << "# " << i18n("Document fields") << "\n";
        for (auto it = d->values.constBegin(); it != d->values.constEnd(); ++it) {
            if (!it.value().isEmpty()) ts << it.key() << " = " << QString(it.value()).replace('\n', "\\n") << "\n";
        }
        if (d->source) {
            ts << "\n# " << i18n("File metadata") << "\n";
            QStringList lines;
            for (auto it = d->source->begin(); it != d->source->end(); ++it) {
                const KisMetaData::Entry &e = it.value();
                if (e.name() == QLatin1String("RawData")) continue; // maker notes: binary
                lines << e.qualifiedName() + QStringLiteral(" = ") + valueText(e.value());
            }
            lines.sort();
            Q_FOREACH (const QString &l, lines) ts << l << "\n";
        }
        raw->setPlainText(text);
        QWidget *page = new QWidget;
        QVBoxLayout *v = new QVBoxLayout(page);
        v->setContentsMargins(24, 8, 16, 8);
        v->addWidget(raw);
        addPage(i18n("Raw Data"), page, true);
    }

    connect(d->nav, &QListWidget::currentRowChanged, d->pages, &QStackedWidget::setCurrentIndex);
    d->nav->setCurrentRow(0);

    // ---------------- Bottom row ----------------
    QHBoxLayout *bottom = new QHBoxLayout;
    bottom->setSpacing(12);
    bottom->addSpacing(d->nav->width() + 18);

    QPushButton *prefs = new QPushButton(i18n("Preferences"), this);
    prefs->setProperty("isPill", true);
    prefs->setEnabled(false);
    prefs->setToolTip(i18n("File Info preferences are not available yet"));
    bottom->addWidget(prefs);

    QToolButton *templates = new QToolButton(this);
    templates->setText(i18n("Template Folder"));
    templates->setPopupMode(QToolButton::InstantPopup);
    templates->setToolButtonStyle(Qt::ToolButtonTextOnly);
    templates->setMinimumWidth(220);
    QMenu *menu = new QMenu(templates);
    templates->setMenu(menu);
    connect(menu, &QMenu::aboutToShow, this, [this, menu]() {
        menu->clear();
        const QString dir = Private::templateFolder();
        const QStringList files = QDir(dir).entryList({QStringLiteral("*.isfit")}, QDir::Files, QDir::Name);
        Q_FOREACH (const QString &file, files) {
            const QString full = QDir(dir).absoluteFilePath(file);
            menu->addAction(QFileInfo(file).completeBaseName(), this, [this, full]() {
                if (!d->loadTemplate(full)) {
                    QMessageBox::warning(this, windowTitle(), i18n("Could not read the template."));
                }
            });
        }
        if (files.isEmpty()) {
            menu->addAction(i18n("No templates"))->setEnabled(false);
        }
        menu->addSeparator();
        menu->addAction(i18n("Export..."), this, [this]() {
            const QString file = QFileDialog::getSaveFileName(
                this, i18n("Export Template"), Private::templateFolder(),
                i18n("File Info templates (*.isfit)"));
            if (file.isEmpty()) return;
            const QString target = file.endsWith(QLatin1String(".isfit")) ? file : file + QStringLiteral(".isfit");
            if (!d->saveTemplate(target)) {
                QMessageBox::warning(this, windowTitle(), i18n("Could not save the template."));
            }
        });
        menu->addAction(i18n("Import..."), this, [this]() {
            const QString file = QFileDialog::getOpenFileName(
                this, i18n("Import Template"), Private::templateFolder(),
                i18n("File Info templates (*.isfit)"));
            if (!file.isEmpty() && !d->loadTemplate(file)) {
                QMessageBox::warning(this, windowTitle(), i18n("Could not read the template."));
            }
        });
        menu->addAction(i18n("Show Template Folder"), this, []() {
            QDesktopServices::openUrl(QUrl::fromLocalFile(Private::templateFolder()));
        });
    });
    bottom->addWidget(templates);
    bottom->addStretch(1);

    QPushButton *ok = new QPushButton(i18n("OK"), this);
    ok->setProperty("isPill", true);
    ok->setDefault(true);
    ok->setMinimumWidth(110);
    QPushButton *cancel = new QPushButton(i18n("Cancel"), this);
    cancel->setProperty("isPill", true);
    cancel->setMinimumWidth(110);
    connect(ok, &QPushButton::clicked, this, &QDialog::accept);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    bottom->addWidget(ok);
    bottom->addWidget(cancel);
    outer->addLayout(bottom);

    resize(900, 940);
}

IsFileInfoDialog::~IsFileInfoDialog()
{
    delete d;
}

bool IsFileInfoDialog::hasChanges() const
{
    return d->changed;
}

void IsFileInfoDialog::accept()
{
    for (auto it = d->values.constBegin(); it != d->values.constEnd(); ++it) {
        if (it.value() == d->original.value(it.key())) continue;
        d->changed = true;
        d->info->setAboutInfo(it.key(), it.value());
    }
    if (d->values.value("author") != d->original.value("author")) {
        // The typed author wins over the author profile when saving.
        d->info->setAuthorInfo("creator", d->values.value("author"));
    }
    if (d->resetRequested) {
        d->info->resetMetaData();
        d->changed = true;
    }
    if (d->changed) {
        d->writeStore();
    }
    QDialog::accept();
}

bool IsFileInfoDialog::showFor(KisDocument *document, QWidget *parent)
{
    if (!document || !document->documentInfo()) return false;
    IsFileInfoDialog dlg(document, parent);
    if (dlg.exec() != QDialog::Accepted) return false;
    if (dlg.hasChanges()) document->setModified(true);
    return true;
}
