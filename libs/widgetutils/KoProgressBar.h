/* This file is part of the KDE project
 * SPDX-FileCopyrightText: 2009 Boudewijn Rempt <boud@valdyas.org>
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

#ifndef KOPROGRESSBAR_H
#define KOPROGRESSBAR_H

#include <QProgressBar>

class QTimer;
#include <KoProgressProxy.h>
#include "kritawidgetutils_export.h"

/**
 * KoProgressBar is a thin wrapper around QProgressBar that also implements
 * the abstract base class KoProgressProxy. Use this class, not QProgressBar
 * to pass to KoProgressUpdater.
 */
class KRITAWIDGETUTILS_EXPORT KoProgressBar : public QProgressBar, public KoProgressProxy
{
    Q_OBJECT
public:

    explicit KoProgressBar(QWidget *parent = 0);

    ~KoProgressBar() override;

    int maximum() const override;
    void setValue(int value) override;
    void setRange(int minimum, int maximum) override;
    void setFormat(const QString &format) override;

    /**
     * ImageStudio: show the bar only once an operation has been running for
     * \p ms milliseconds (0 = at once, the default). Quick edits like a
     * layer style change or a filter preview then never flash a progress
     * bar, as in the classic editor. sigVisibilityChanged() reports when
     * the bar really appears or disappears.
     */
    void setShowDelay(int ms);

Q_SIGNALS:

    void done();
    void sigVisibilityChanged(bool visible);

private Q_SLOTS:
    void slotShowDelayPassed();

private:
    void setBarVisible(bool visible);

private:
    int m_showDelay = 0;
    QTimer *m_showTimer = nullptr;
};

#endif
