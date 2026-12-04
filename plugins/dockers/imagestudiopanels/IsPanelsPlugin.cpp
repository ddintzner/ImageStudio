/*
 * ImageStudio: registers the Info, Properties, Adjustments and Color panels.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <QObject>
#include <QVariant>

#include <kpluginfactory.h>

#include <KoDockFactoryBase.h>
#include <KoDockRegistry.h>

#include "IsAdjustmentsDock.h"
#include "IsColorDock.h"
#include "IsInfoDock.h"
#include "IsPropertiesDock.h"

class IsPanelsPlugin : public QObject
{
    Q_OBJECT
public:
    IsPanelsPlugin(QObject *parent, const QVariantList &);
};

K_PLUGIN_FACTORY_WITH_JSON(IsPanelsPluginFactory, "krita_imagestudiopanels.json", registerPlugin<IsPanelsPlugin>();)

template <class Dock>
class IsDockFactory : public KoDockFactoryBase
{
public:
    explicit IsDockFactory(const QString &id) : m_id(id) {}
    QString id() const override { return m_id; }
    QDockWidget *createDockWidget() override
    {
        Dock *dock = new Dock();
        dock->setObjectName(id());
        return dock;
    }
    DockPosition defaultDockPosition() const override { return DockRight; }

private:
    QString m_id;
};

IsPanelsPlugin::IsPanelsPlugin(QObject *parent, const QVariantList &)
    : QObject(parent)
{
    KoDockRegistry::instance()->add(new IsDockFactory<IsInfoDock>(QStringLiteral("ImageStudioInfoDocker")));
    KoDockRegistry::instance()->add(new IsDockFactory<IsPropertiesDock>(QStringLiteral("ImageStudioPropertiesDocker")));
    KoDockRegistry::instance()->add(new IsDockFactory<IsAdjustmentsDock>(QStringLiteral("ImageStudioAdjustmentsDocker")));
    KoDockRegistry::instance()->add(new IsDockFactory<IsColorDock>(QStringLiteral("ImageStudioColorDocker")));
}

#include "IsPanelsPlugin.moc"
