/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "pathsdocker.h"

#include <kpluginfactory.h>
#include <klocalizedstring.h>

#include <KoDockFactoryBase.h>
#include <KoDockRegistry.h>

#include "PathsDockerDock.h"

K_PLUGIN_FACTORY_WITH_JSON(PathsDockerPluginFactory, "krita_pathsdocker.json", registerPlugin<PathsDockerPlugin>();)

class PathsDockerDockFactory : public KoDockFactoryBase
{
public:
    QString id() const override { return QStringLiteral("PathsDocker"); }

    QDockWidget *createDockWidget() override
    {
        PathsDockerDock *dock = new PathsDockerDock();
        dock->setObjectName(id());
        return dock;
    }

    DockPosition defaultDockPosition() const override { return DockMinimized; }
};

PathsDockerPlugin::PathsDockerPlugin(QObject *parent, const QVariantList &)
    : QObject(parent)
{
    KoDockRegistry::instance()->add(new PathsDockerDockFactory());
}

PathsDockerPlugin::~PathsDockerPlugin()
{
}

#include "pathsdocker.moc"
