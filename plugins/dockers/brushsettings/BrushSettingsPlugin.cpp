/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "BrushSettingsPlugin.h"

#include <kpluginfactory.h>

#include <KoDockFactoryBase.h>
#include <KoDockRegistry.h>

#include "BrushSettingsDock.h"

K_PLUGIN_FACTORY_WITH_JSON(BrushSettingsPluginFactory, "krita_brushsettings.json", registerPlugin<BrushSettingsPlugin>();)

class BrushSettingsDockFactory : public KoDockFactoryBase
{
public:
    QString id() const override
    {
        return QStringLiteral("BrushSettings");
    }

    QDockWidget *createDockWidget() override
    {
        BrushSettingsDock *dock = new BrushSettingsDock();
        dock->setObjectName(id());
        return dock;
    }

    DockPosition defaultDockPosition() const override
    {
        // opened from Window > Brush Settings (F5), and then docked on the right
        return DockMinimized;
    }
};

BrushSettingsPlugin::BrushSettingsPlugin(QObject *parent, const QVariantList &)
    : QObject(parent)
{
    KoDockRegistry::instance()->add(new BrushSettingsDockFactory());
}

BrushSettingsPlugin::~BrushSettingsPlugin()
{
}

#include "BrushSettingsPlugin.moc"
