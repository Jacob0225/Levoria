// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QList>
#include <QStringList>
#include <QWidget>

namespace Levoria {
struct V1Profile {
    QString path, name, gameVersion, loader, loaderVersion;
    int memoryMiB = 0;
};
QList<V1Profile> readV1Profiles(const QString& databasePath, QString* error);
QString importV1Profile(const V1Profile& profile, const QString& profilesRoot, const QString& destinationRoot, QString* error);
void showV1Import(const QString& instanceDirectory, QWidget* parent);
}
