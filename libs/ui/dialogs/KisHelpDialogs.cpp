/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisHelpDialogs.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QCollator>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QTextBrowser>
#include <QVBoxLayout>

#include <KAboutData>
#include <KConfigGroup>
#include <KSharedConfig>
#include <KoResourcePaths.h>
#include <kdesktopfile.h>
#include <klocalizedstring.h>

#include <kis_config.h>
#include "opengl/kis_opengl.h"

namespace {

QDialog *makeDialog(QWidget *parent, const QString &title)
{
    QDialog *dlg = new QDialog(parent);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setWindowTitle(title);
    return dlg;
}

QString rendererBackendName()
{
    switch (KisOpenGL::getCurrentOpenGLRenderer()) {
    case KisOpenGL::RendererDesktopGL:
        return i18n("OpenGL (native)");
    case KisOpenGL::RendererOpenGLES:
#ifdef Q_OS_WIN
        return i18n("Direct3D 11 via ANGLE");
#else
        return i18n("OpenGL ES");
#endif
    case KisOpenGL::RendererSoftware:
        return i18n("Software rendering");
    case KisOpenGL::RendererAuto:
        return i18n("Automatic");
    default:
        return i18n("None");
    }
}

struct PluginInfo {
    QString name;
    QString comment;
    QString module;
    bool enabled {false};
};

QList<PluginInfo> scanPythonPlugins()
{
    QList<PluginInfo> plugins;
    KConfigGroup settings(KSharedConfig::openConfig(), "python");
    Q_FOREACH (const QString &path, KoResourcePaths::findAllAssets("data", "pykrita/*desktop")) {
        KDesktopFile df(path);
        const KConfigGroup dg = df.desktopGroup();
        if (dg.readEntry("ServiceTypes") != QLatin1String("Krita/PythonPlugin")) continue;
        PluginInfo info;
        info.name = df.readName();
        info.comment = df.readComment();
        info.module = dg.readEntry("X-KDE-Library");
        info.enabled = settings.readEntry(QString("enable_") + info.module, false);
        if (info.name.isEmpty() || info.module.isEmpty()) continue;
        plugins << info;
    }
    QCollator collator;
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(plugins.begin(), plugins.end(), [&collator](const PluginInfo &a, const PluginInfo &b) {
        return collator.compare(a.name, b.name) < 0;
    });
    return plugins;
}

void showPluginAbout(const PluginInfo &info, QWidget *parent)
{
    QDialog *dlg = makeDialog(parent, i18n("About %1", info.name));
    QVBoxLayout *layout = new QVBoxLayout(dlg);

    QLabel *text = new QLabel(dlg);
    text->setWordWrap(true);
    text->setTextFormat(Qt::RichText);
    text->setText(i18n("<h3>%1</h3><p>%2</p>"
                       "<p>Version %3, included with ImageStudio.<br/>"
                       "Module: %4<br/>"
                       "Status: %5</p>"
                       "<p>Turn plugins on or off in Preferences &gt; Python Plugin Manager.</p>",
                       info.name.toHtmlEscaped(),
                       info.comment.isEmpty() ? i18n("No description.") : info.comment.toHtmlEscaped(),
                       KAboutData::applicationData().version(),
                       info.module.toHtmlEscaped(),
                       info.enabled ? i18n("On") : i18n("Off")));
    text->setMinimumWidth(380);
    layout->addWidget(text);

    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Close, dlg);
    QObject::connect(buttons, SIGNAL(rejected()), dlg, SLOT(reject()));
    layout->addWidget(buttons);
    dlg->show();
}

}

void KisHelpDialogs::showWhatsNew(QWidget *parent)
{
    QDialog *dlg = makeDialog(parent, i18n("What's New in ImageStudio"));
    QVBoxLayout *layout = new QVBoxLayout(dlg);

    QTextBrowser *browser = new QTextBrowser(dlg);
    browser->setOpenExternalLinks(true);
    QFile notes(":/imagestudio/whatsnew.html");
    if (notes.open(QIODevice::ReadOnly | QIODevice::Text)) {
        browser->setHtml(QString::fromUtf8(notes.readAll()));
    } else {
        browser->setPlainText(i18n("The release notes for this version are missing."));
    }
    layout->addWidget(browser);

    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Close, dlg);
    QObject::connect(buttons, SIGNAL(rejected()), dlg, SLOT(reject()));
    layout->addWidget(buttons);

    dlg->resize(620, 520);
    dlg->show();
}

void KisHelpDialogs::showGpuCompatibility(QWidget *parent)
{
    QDialog *dlg = makeDialog(parent, i18n("GPU Compatibility"));
    QVBoxLayout *layout = new QVBoxLayout(dlg);

    const bool hasGL = KisOpenGL::hasOpenGL();
    const bool accelerationOn = hasGL && KisConfig(true).useOpenGL();

    QString status;
    if (!hasGL) {
        status = i18n("No compatible graphics processor was found. The canvas is drawn by the CPU.");
    } else if (!accelerationOn) {
        status = i18n("Your graphics processor is compatible, but GPU acceleration is off. "
                      "Turn it on in Preferences > Display > Canvas Graphics Acceleration.");
    } else {
        status = i18n("Your graphics processor is compatible. GPU acceleration is on.");
    }

    QHBoxLayout *statusRow = new QHBoxLayout();
    QLabel *dot = new QLabel(dlg);
    dot->setFixedSize(16, 16);
    dot->setAlignment(Qt::AlignCenter);
    dot->setText(accelerationOn ? QStringLiteral("✓") : QStringLiteral("!"));
    dot->setStyleSheet(QString("background:%1; color:white; border-radius:8px; font-weight:bold;")
                       .arg(accelerationOn ? "#2fb36b" : "#d99a2b"));
    QLabel *statusLabel = new QLabel(status, dlg);
    statusLabel->setWordWrap(true);
    statusRow->addWidget(dot, 0, Qt::AlignTop);
    statusRow->addWidget(statusLabel, 1);
    layout->addLayout(statusRow);

    QList<QPair<QString, QString>> rows;
    const QString unknown = i18nc("value not available", "Unknown");
    auto orUnknown = [&unknown](const QString &s) { return s.isEmpty() ? unknown : s; };
    rows << qMakePair(i18n("Graphics processor"), orUnknown(KisOpenGL::currentRenderer()));
    rows << qMakePair(i18n("Vendor"), orUnknown(KisOpenGL::currentVendor()));
    rows << qMakePair(i18n("Driver version"), orUnknown(KisOpenGL::currentDriver()));
    rows << qMakePair(i18n("OpenGL version"), orUnknown(KisOpenGL::currentGLVersion()));
    rows << qMakePair(i18n("Renderer backend"), rendererBackendName());
    rows << qMakePair(i18n("Canvas acceleration"), accelerationOn ? i18n("On") : i18n("Off"));

    QGridLayout *grid = new QGridLayout();
    grid->setHorizontalSpacing(14);
    int r = 0;
    QStringList plain;
    for (const auto &row : rows) {
        QLabel *key = new QLabel(row.first, dlg);
        // PS draws these labels in normal, readable text color. palette(mid)
        // is a border shade and was nearly invisible on the dark theme.
        key->setForegroundRole(QPalette::WindowText);
        QLabel *value = new QLabel(row.second, dlg);
        value->setTextInteractionFlags(Qt::TextSelectableByMouse);
        grid->addWidget(key, r, 0);
        grid->addWidget(value, r, 1);
        plain << row.first + ": " + row.second;
        r++;
    }
    layout->addSpacing(8);
    layout->addLayout(grid);

    QStringList warnings = KisOpenGL::getOpenGLWarnings();
    const QString autoNote = KisOpenGL::autoRendererNote();
    if (!autoNote.isEmpty()) {
        warnings.prepend(autoNote);
    }
    if (!warnings.isEmpty()) {
        QLabel *warn = new QLabel(dlg);
        warn->setWordWrap(true);
        warn->setText(warnings.join("\n"));
        layout->addSpacing(8);
        layout->addWidget(warn);
        plain << warnings;
    }
    layout->addStretch(1);

    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Close, dlg);
    QPushButton *copy = buttons->addButton(i18n("Copy Details"), QDialogButtonBox::ActionRole);
    const QString details = status + "\n\n" + plain.join("\n") + "\n\n" + KisOpenGL::getDebugText();
    QObject::connect(copy, &QPushButton::clicked, dlg, [details]() {
        QApplication::clipboard()->setText(details);
    });
    QObject::connect(buttons, SIGNAL(rejected()), dlg, SLOT(reject()));
    layout->addWidget(buttons);

    dlg->setMinimumWidth(480);
    dlg->show();
}

void KisHelpDialogs::populateAboutPluginsMenu(QMenu *menu, QWidget *dialogParent)
{
    menu->clear();
    const QList<PluginInfo> plugins = scanPythonPlugins();
    if (plugins.isEmpty()) {
        QAction *none = menu->addAction(i18n("No plugins installed"));
        none->setEnabled(false);
        return;
    }
    Q_FOREACH (const PluginInfo &info, plugins) {
        QAction *item = menu->addAction(i18nc("Help > About Plugins entry", "%1...", info.name));
        QObject::connect(item, &QAction::triggered, menu, [info, dialogParent]() {
            showPluginAbout(info, dialogParent);
        });
    }
}
