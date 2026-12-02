// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QJsonObject>
#include <QMap>
#include <QStringList>
#include <memory>

namespace Levoria {
QString syncStorage();
// Held while preparing a synced launch or manually syncing, including authentication.
std::shared_ptr<void> acquireSyncLease();
struct SyncInstance {
    QString id;
    QString root;
    bool running = false;
};
struct SyncResult {
    int written = 0;
    QStringList errors;
};

class InstanceSync {
public:
    explicit InstanceSync(QString storage);
    QJsonObject configuration(QString* error = nullptr) const;
    bool configure(const QJsonObject& config, QString* error);
    SyncResult synchronize(const QList<SyncInstance>& instances);
    static QMap<QString, QString> parseOptions(const QByteArray& bytes);
    static QByteArray mergeOptions(const QByteArray& bytes, const QMap<QString, QString>& values);
    static bool safePath(const QString& root, const QString& relative);
    static bool writeFile(const QString& root, const QString& relative, const QByteArray& bytes, QString* error);
private:
    QString m_storage;
};
}
