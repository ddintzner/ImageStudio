/* This file is part of the KDE project
 * SPDX-FileCopyrightText: 2007 Boudewijn Rempt <boud@valdyas.org>
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

#include "KoProgressBar.h"

#include <QTimer>

KoProgressBar::KoProgressBar(QWidget *parent)
 : QProgressBar(parent)
{
}

KoProgressBar::~KoProgressBar()
{
}

int KoProgressBar::maximum() const
{
    return QProgressBar::maximum();
}

void KoProgressBar::setValue(int value)
{
    QProgressBar::setValue(value);

    // we also show the bar if it is in undetermined state
    if (minimum() == maximum() ||
        (value >= minimum() && value < maximum())) {

        if (m_showDelay > 0 && !isVisible()) {
            // ImageStudio: wait; slotShowDelayPassed() shows the bar if the
            // operation is still running by then
            if (!m_showTimer->isActive()) {
                m_showTimer->start(m_showDelay);
            }
        } else {
            setBarVisible(true);
        }

    } else {

        if (m_showTimer) m_showTimer->stop();
        Q_EMIT done();
        setBarVisible(false);
    }
}

void KoProgressBar::setShowDelay(int ms)
{
    m_showDelay = qMax(0, ms);
    if (!m_showTimer) {
        m_showTimer = new QTimer(this);
        m_showTimer->setSingleShot(true);
        connect(m_showTimer, SIGNAL(timeout()), SLOT(slotShowDelayPassed()));
    }
}

void KoProgressBar::slotShowDelayPassed()
{
    const int v = value();
    if (minimum() == maximum() || (v >= minimum() && v < maximum())) {
        setBarVisible(true);
    }
}

void KoProgressBar::setBarVisible(bool visible)
{
    const bool changed = isHidden() == visible;
    setVisible(visible);
    if (changed) {
        Q_EMIT sigVisibilityChanged(visible);
    }
}

void KoProgressBar::setRange(int minimum, int maximum)
{
    QProgressBar::setRange(minimum, maximum);
}

void KoProgressBar::setFormat(const QString &format)
{
    QProgressBar::setFormat(format);
}
