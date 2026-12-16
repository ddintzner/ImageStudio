/* This file is part of the KDE project
 * SPDX-FileCopyrightText: 2006 Jan Hambrecht <jaham@gmx.net>
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

#ifndef KOPATHTOOLFACTORY_H
#define KOPATHTOOLFACTORY_H

#include <KoToolFactoryBase.h>

/// Factory for the KoPathTool
class KoPathToolFactory : public KoToolFactoryBase
{
public:
    KoPathToolFactory();
    ~KoPathToolFactory() override;

protected:
    /// for tools built on the path tool, which share its actions
    explicit KoPathToolFactory(const QString &id);

public:

    KoToolBase *createTool(KoCanvasBase *canvas) override;
    QList<QAction *> createActionsImpl() override;
};

#endif
