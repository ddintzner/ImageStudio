/*
 *  SPDX-FileCopyrightText: 2014 Boudewijn Rempt <boud@valdyas.org>
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_ABOUT_APPLICATION_H
#define KIS_ABOUT_APPLICATION_H

#include <QDialog>
#include <KoDialog.h>

class QScrollArea;
class QTimer;

/**
 * ImageStudio: the About box works like Photoshop's. It is a frameless
 * window that shows the splash artwork, the version, the copyright and
 * license line with the attribution to Krita and KDE (required by the GPL),
 * and a slowly scrolling list of credits. A click anywhere closes it. The
 * links open KisAboutDetailsDialog with the full credits, license text and
 * third-party libraries.
 */
class KisAboutApplication : public QDialog
{
    Q_OBJECT
public:
    KisAboutApplication(QWidget *parent = nullptr);

protected:
    void mousePressEvent(QMouseEvent *event) override;

private Q_SLOTS:
    void scrollCredits();
    void openDetails(const QString &page);

private:
    QScrollArea *m_creditsArea {nullptr};
    QTimer *m_scrollTimer {nullptr};
};

/// Credits, License and Third-party Libraries tabs.
class KisAboutDetailsDialog : public KoDialog
{
    Q_OBJECT
public:
    enum Page { Credits = 0, License, ThirdParty };
    KisAboutDetailsDialog(Page page, QWidget *parent = nullptr);
};

#endif // KIS_ABOUT_APPLICATION_H
