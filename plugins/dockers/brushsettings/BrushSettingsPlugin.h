/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef BRUSH_SETTINGS_PLUGIN_H
#define BRUSH_SETTINGS_PLUGIN_H

#include <QObject>
#include <QVariant>

/**
 * The Brush Settings panel: the brush tip and its dynamics, laid out
 * like the Brush Settings panel of other painting applications
 * (Window > Brush Settings, F5).
 */
class BrushSettingsPlugin : public QObject
{
    Q_OBJECT
public:
    BrushSettingsPlugin(QObject *parent, const QVariantList &);
    ~BrushSettingsPlugin() override;
};

#endif
