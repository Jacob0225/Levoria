// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QJsonObject>
#include <QString>
#include <atomic>
#include <memory>
namespace Levoria {
struct SharedResult { QString error, id, pack, name; };
class SharedInstanceService {
public:
    static SharedResult download(QString token, QString id, QString name, QString output, std::shared_ptr<std::atomic_bool> cancelled);
    static SharedResult publish(QString token, QString root, QString name, QString id, bool configs, QString scratch, std::shared_ptr<std::atomic_bool> cancelled);
    static bool safePath(const QString& path);
    static QJsonObject dependencies(const QJsonObject& version);
};
}
