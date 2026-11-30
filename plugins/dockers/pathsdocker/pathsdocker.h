/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef PATHSDOCKER_H
#define PATHSDOCKER_H

#include <QObject>
#include <QVariant>

/// The Paths panel: the document's Work Path and saved paths
class PathsDockerPlugin : public QObject
{
    Q_OBJECT
public:
    PathsDockerPlugin(QObject *parent, const QVariantList &);
    ~PathsDockerPlugin() override;
};

#endif
