/*
 *  SPDX-FileCopyrightText: 2014 Boudewijn Rempt <boud@valdyas.org>
 *  SPDX-FileCopyrightText: 2022 L. E. Segovia <amy@amyspark.me>
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "kis_about_application.h"

#include <KAboutData>
#include <KLocalizedString>
#include <QFile>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollArea>
#include <QScrollBar>
#include <QSvgWidget>
#include <QSysInfo>
#include <QTabWidget>
#include <QTextStream>
#include <QTimer>
#include <QVBoxLayout>

#include <kis_debug.h>

#include "ui_wdgaboutapplication.h"
#include <KisPortingUtils.h>

namespace {

const int AboutWidth = 620;
const int ArtHeight = 250;

QStringList readLines(const QString &resource)
{
    QStringList lines;
    QFile file(resource);
    if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QTextStream stream(&file);
        KisPortingUtils::setUtf8OnStream(stream);
        lines = stream.readAll().split('\n', Qt::SkipEmptyParts);
    }
    return lines;
}

QString developersList()
{
    return readLines(":/developers.txt").join(", ");
}

QString thanksList()
{
    QStringList names;
    Q_FOREACH (const QString &credit, readLines(":/credits.txt")) {
        if (credit.contains(":")) {
            const QStringList parts = credit.split(':');
            names << QString("%1 (<i>%2</i>)").arg(parts.at(0), parts.at(1));
        }
    }
    return names.join(", ");
}

/// The splash artwork, cropped to fill the top of the About box.
QPixmap aboutArtwork(qreal dpr)
{
    QPixmap src(":/splash/0.png");
    const QSize target = QSize(AboutWidth, ArtHeight) * dpr;
    if (src.isNull()) {
        QPixmap fill(target);
        fill.fill(QColor(0x24, 0x4a, 0x8a));
        fill.setDevicePixelRatio(dpr);
        return fill;
    }
    QPixmap scaled = src.scaled(target, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    QPixmap cropped = scaled.copy((scaled.width() - target.width()) / 2,
                                  (scaled.height() - target.height()) / 2,
                                  target.width(), target.height());
    cropped.setDevicePixelRatio(dpr);
    return cropped;
}

void makeClickThrough(QWidget *w)
{
    w->setAttribute(Qt::WA_TransparentForMouseEvents);
}

}

KisAboutApplication::KisAboutApplication(QWidget *parent)
    : QDialog(parent, Qt::Dialog | Qt::FramelessWindowHint)
{
    setWindowTitle(i18n("About ImageStudio"));
    setObjectName("ImageStudioAboutBox");
    setStyleSheet("#ImageStudioAboutBox { background: #202225; border: 1px solid #3a3d42; }"
                  "#ImageStudioAboutBox QLabel { background: transparent; }");
    setFixedWidth(AboutWidth);

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    // Artwork with the wordmark and version on top of it.
    QLabel *art = new QLabel(this);
    art->setFixedSize(AboutWidth, ArtHeight);
    art->setPixmap(aboutArtwork(devicePixelRatioF()));
    makeClickThrough(art);
    layout->addWidget(art);

    QSvgWidget *banner = new QSvgWidget(QStringLiteral(":/splash/banner.svg"), art);
    banner->setGeometry(28, 30, 200, 44);
    makeClickThrough(banner);

    const QString arch = QSysInfo::buildCpuArchitecture() == QLatin1String("x86_64")
            ? QStringLiteral("x64") : QSysInfo::buildCpuArchitecture();
    QLabel *version = new QLabel(i18n("Version %1  ·  %2", KAboutData::applicationData().version(), arch), art);
    version->setStyleSheet("color: #e8eef8; font-size: 10pt;");
    version->move(30, 84);
    version->adjustSize();
    makeClickThrough(version);

    // Copyright, license and the attribution the GPL requires.
    QLabel *legal = new QLabel(this);
    legal->setWordWrap(true);
    legal->setTextFormat(Qt::RichText);
    legal->setStyleSheet("color: #b7bcc3; font-size: 8.5pt;");
    legal->setContentsMargins(28, 16, 28, 0);
    legal->setText(i18n("<b style=\"color:#e4e6e9\">© 2026 ImageStudio contributors.</b> "
                        "ImageStudio is free software released under the GNU General Public License, "
                        "version 3 or later.<br/>"
                        "Based on Krita, © 1999–2026 the Krita developers, and on KDE Frameworks. "
                        "ImageStudio is not affiliated with or endorsed by the Krita Foundation or KDE."));
    makeClickThrough(legal);
    layout->addWidget(legal);

    // Slowly scrolling credits, like the Photoshop About box.
    QLabel *credits = new QLabel();
    credits->setWordWrap(true);
    credits->setTextFormat(Qt::RichText);
    credits->setStyleSheet("color: #8f959c; font-size: 8pt;");
    credits->setText(i18n("Krita developers: %1.<br/><br/>Thanks to: %2.<br/><br/>",
                          developersList(), thanksList()));
    credits->setFixedWidth(AboutWidth - 56);
    makeClickThrough(credits);

    m_creditsArea = new QScrollArea(this);
    m_creditsArea->setFrameShape(QFrame::NoFrame);
    m_creditsArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_creditsArea->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_creditsArea->setWidget(credits);
    m_creditsArea->setFixedHeight(62);
    m_creditsArea->setStyleSheet("QScrollArea, QScrollArea > QWidget > QWidget { background: transparent; }");
    m_creditsArea->viewport()->setAutoFillBackground(false);
    makeClickThrough(m_creditsArea);
    makeClickThrough(m_creditsArea->viewport());

    QHBoxLayout *creditsRow = new QHBoxLayout();
    creditsRow->setContentsMargins(28, 12, 28, 0);
    creditsRow->addWidget(m_creditsArea);
    layout->addLayout(creditsRow);

    QLabel *links = new QLabel(this);
    links->setTextFormat(Qt::RichText);
    links->setContentsMargins(28, 10, 28, 18);
    links->setStyleSheet("font-size: 9pt;");
    const QString link("<a href=\"%1\" style=\"color:#5aa8ff; text-decoration:none;\">%2</a>");
    links->setText(link.arg("credits", i18n("Credits")) + "&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;"
                   + link.arg("license", i18n("License")) + "&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;"
                   + link.arg("libraries", i18n("Third-party libraries")));
    links->setTextInteractionFlags(Qt::LinksAccessibleByMouse);
    connect(links, SIGNAL(linkActivated(QString)), this, SLOT(openDetails(QString)));
    layout->addWidget(links);

    m_scrollTimer = new QTimer(this);
    m_scrollTimer->setInterval(60);
    connect(m_scrollTimer, SIGNAL(timeout()), this, SLOT(scrollCredits()));
    QTimer::singleShot(1500, m_scrollTimer, SLOT(start()));

    adjustSize();
}

void KisAboutApplication::mousePressEvent(QMouseEvent *event)
{
    // Like Photoshop: a click anywhere in the box closes it.
    event->accept();
    accept();
}

void KisAboutApplication::scrollCredits()
{
    QScrollBar *bar = m_creditsArea->verticalScrollBar();
    if (bar->value() >= bar->maximum()) {
        bar->setValue(0);
    } else {
        bar->setValue(bar->value() + 1);
    }
}

void KisAboutApplication::openDetails(const QString &page)
{
    KisAboutDetailsDialog::Page p = KisAboutDetailsDialog::Credits;
    if (page == "license") p = KisAboutDetailsDialog::License;
    else if (page == "libraries") p = KisAboutDetailsDialog::ThirdParty;

    QWidget *owner = parentWidget();
    accept();
    KisAboutDetailsDialog dlg(p, owner);
    dlg.exec();
}

class Q_DECL_HIDDEN WdgAboutApplication : public QWidget, public Ui::WdgAboutApplication
{
public:
    WdgAboutApplication(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setupUi(this);
    }
};

KisAboutDetailsDialog::KisAboutDetailsDialog(Page page, QWidget *parent)
    : KoDialog(parent)
{
    setWindowTitle(i18n("ImageStudio Credits and License"));
    setButtons(KoDialog::Close);

    WdgAboutApplication *wdgTab = new WdgAboutApplication(this);

    // Only three tabs: Credits, License, Third-party Libraries.
    QTabWidget *tabs = wdgTab->tabWidget;
    tabs->removeTab(tabs->indexOf(wdgTab->aboutTab));
    tabs->removeTab(tabs->indexOf(wdgTab->translatorsTab));
    tabs->removeTab(tabs->indexOf(wdgTab->kickstarterTab));
    tabs->removeTab(tabs->indexOf(wdgTab->creditsTab));
    tabs->setTabText(tabs->indexOf(wdgTab->authorsTab), i18n("Credits"));
    tabs->setTabText(tabs->indexOf(wdgTab->thirdPartyLibrariesTab), i18n("Third-party Libraries"));

    KAboutData aboutData(KAboutData::applicationData());
    QStringList translators;
    Q_FOREACH (const KAboutPerson &person, aboutData.translators()) {
        translators << person.name();
    }

    QString credits = i18n("<html><head/><body>"
                           "<h1 align=\"center\">Credits</h1>"
                           "<p>ImageStudio is built on Krita. Krita is created by: %1.</p>"
                           "<h2>Thanks to</h2>"
                           "<p>%2.</p>"
                           "<p><i>For supporting Krita development with advice, icons, brush sets and more.</i></p>"
                           "<h2>Translators</h2>"
                           "<p>Translations come from Krita and are made by the KDE translation teams "
                           "all over the world (<a href=\"https://l10n.kde.org\">l10n.kde.org</a>).</p>",
                           developersList(), thanksList());
    if (!translators.isEmpty()) {
        credits.append(QString("<p>%1</p>").arg(translators.join(", ")));
    }
    credits.append("</body></html>");
    wdgTab->lblAuthors->setText(credits);

    QString license = i18n("<html>"
                           "<head/>"
                           "<body>"
                           "<h1 align=\"center\"><b>Your Rights</b></h1>"
                           "<p>ImageStudio is released under the GNU General Public License (version 3 or any later version). It is based on Krita, which is released under the same license.</p>"
                           "<p>This license grants people a number of freedoms:</p>"
                           "<ul>"
                           "<li>You are free to use ImageStudio, for any purpose</li>"
                           "<li>You are free to distribute ImageStudio</li>"
                           "<li>You can study how ImageStudio works and change it</li>"
                           "<li>You can distribute changed versions of ImageStudio</li>"
                           "</ul>"
                           "<p>ImageStudio is not affiliated with or endorsed by the Krita Foundation or KDE.</p>"
                           "<h1 align=\"center\">Your artwork</h1>"
                           "<p>What you create with ImageStudio is your sole property. All your artwork is free for you to use as you like.</p>"
                           "<p>That means that ImageStudio can be used commercially, for any purpose. There are no restrictions whatsoever.</p>"
                           "<p>ImageStudio’s GNU GPL license guarantees you this freedom. Nobody is ever permitted to take it away, in contrast "
                           "to trial or educational versions of commercial software that will forbid your work in commercial situations.</p>"
                           "<br/><hr/><pre>");
    license.append(readLines(":/LICENSE").join("\n").toHtmlEscaped());
    license.append("</pre></body></html>");
    wdgTab->lblLicense->setText(license);

    QString thirdPartyHtml = i18n("<html>"
                                  "<head/>"
                                  "<body>"
                                  "<h1 align=\"center\"><b>Third-party Libraries used by ImageStudio</b></h1>"
                                  "<p>ImageStudio and Krita are built on the following free software libraries:</p><p><ul>");
    Q_FOREACH (const QString &lib, readLines(":/libraries.txt")) {
        if (!lib.startsWith("#")) {
            QStringList parts = lib.split(',');
            if (parts.size() >= 3) {
                thirdPartyHtml.append(QString("<li><a href=\"%2\">%1</a>: %3</li>").arg(parts[0], parts[1], parts[2]));
            }
        }
    }
    thirdPartyHtml.append("</ul></p></body></html>");
    wdgTab->lblThirdParty->setText(thirdPartyHtml);

    switch (page) {
    case License:
        tabs->setCurrentWidget(wdgTab->licenseTab);
        break;
    case ThirdParty:
        tabs->setCurrentWidget(wdgTab->thirdPartyLibrariesTab);
        break;
    default:
        tabs->setCurrentWidget(wdgTab->authorsTab);
        break;
    }

    setMainWidget(wdgTab);
    resize(640, 520);
}
