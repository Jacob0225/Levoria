// SPDX-License-Identifier: GPL-3.0-only
#include "InstanceSync.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLockFile>
#include <QSaveFile>
#include <QSet>
#include <QUuid>
#include <utility>
#include <algorithm>
#include <atomic>

namespace Levoria {
QString syncStorage() { return QDir::current().absoluteFilePath("levoria-sync"); }
std::shared_ptr<void> acquireSyncLease()
{
    static std::atomic_bool busy{false};
    if (busy.exchange(true)) return {};
    return std::shared_ptr<void>(&busy, [](void*) { busy.store(false); });
}
namespace {
constexpr qint64 maxFileSize = 256 * 1024 * 1024;
QByteArray read(const QString& path, QString* error)
{
    QFile f(path);
    if (!f.exists()) return {};
    if (f.size() > maxFileSize || !f.open(QIODevice::ReadOnly)) {
        *error = QStringLiteral("Cannot read %1 (unreadable or larger than 256 MiB)").arg(path);
        return {};
    }
    auto bytes = f.readAll();
    if (f.error() != QFile::NoError) *error = f.errorString();
    return bytes;
}
QString digest(const QByteArray& bytes)
{
    return QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
}
}

InstanceSync::InstanceSync(QString storage) : m_storage(std::move(storage)) {}

bool InstanceSync::safePath(const QString& root, const QString& relative)
{
    if (relative.isEmpty() || QDir::isAbsolutePath(relative) || relative.contains('\\') || relative.contains(':')) return false;
    auto parts = relative.split('/');
    QString current = QDir(root).absolutePath();
    if (QFileInfo(current).isSymLink()) return false;
    for (const auto& part : parts) {
        if (part.isEmpty() || part == "." || part == ".." || part.contains(QChar::Null)) return false;
        current += '/' + part;
        if (QFileInfo(current).isSymLink()) return false;
    }
    return true;
}

bool InstanceSync::writeFile(const QString& root, const QString& relative, const QByteArray& bytes, QString* error)
{
    if (!safePath(root, relative)) {
        *error = QStringLiteral("Unsafe path or symbolic link: %1").arg(relative);
        return false;
    }
    const QString path = QDir(root).filePath(relative);
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
        *error = QStringLiteral("Cannot create parent folder for %1").arg(path);
        return false;
    }
    QSaveFile output(path);
    if (!output.open(QIODevice::WriteOnly) || output.write(bytes) != bytes.size() || !output.commit()) {
        *error = QStringLiteral("Cannot save %1: %2").arg(path, output.errorString());
        return false;
    }
    return true;
}

QJsonObject InstanceSync::configuration(QString* error) const
{
    if (error) error->clear();
    QString localError;
    auto bytes = read(QDir(m_storage).filePath("config.json"), &localError);
    if (bytes.isEmpty() && localError.isEmpty()) return {};
    QJsonParseError parse;
    auto doc = QJsonDocument::fromJson(bytes, &parse);
    if (localError.isEmpty() && (parse.error != QJsonParseError::NoError || !doc.isObject()))
        localError = QStringLiteral("Invalid sync configuration: %1").arg(parse.errorString());
    if (error) *error = localError;
    return doc.object();
}

bool InstanceSync::configure(const QJsonObject& config, QString* error)
{
    if (!QDir().mkpath(m_storage)) { *error = QStringLiteral("Cannot create sync storage."); return false; }
    QLockFile lock(QDir(m_storage).filePath("sync.lock"));
    if (!lock.tryLock(0)) { *error = QStringLiteral("Wait for the active sync before changing preferences."); return false; }
    for (const auto& entry : config.value("paths").toArray()) {
        const auto path = entry.toString();
        if (!safePath(m_storage, path) || path == "options.txt" || path.startsWith(".levoria")) {
            *error = QStringLiteral("Invalid shared path: %1. Use the game options selection for options.txt.").arg(path);
            return false;
        }
    }
    for (const auto& key : config.value("keys").toArray()) {
        if (key.toString().isEmpty() || key.toString().contains(':') || key.toString().contains('\n') || key.toString() == "version") {
            *error = QStringLiteral("Invalid game option key: %1").arg(key.toString());
            return false;
        }
    }
    return writeFile(m_storage, "config.json", QJsonDocument(config).toJson(), error);
}

QMap<QString, QString> InstanceSync::parseOptions(const QByteArray& bytes)
{
    QMap<QString, QString> values;
    for (const auto& line : QString::fromUtf8(bytes).split('\n')) {
        const int colon = line.indexOf(':');
        if (colon > 0) {
            auto value = line.mid(colon + 1);
            if (value.endsWith('\r')) value.chop(1);
            values.insert(line.left(colon), value);
        }
    }
    return values;
}

QByteArray InstanceSync::mergeOptions(const QByteArray& bytes, const QMap<QString, QString>& values)
{
    const auto newline = bytes.contains("\r\n") ? "\r\n" : "\n";
    auto remaining = values;
    QStringList result;
    auto lines = QString::fromUtf8(bytes).split('\n');
    if (!lines.isEmpty() && lines.last().isEmpty()) lines.removeLast();
    for (auto line : lines) {
        if (line.endsWith('\r')) line.chop(1);
        auto key = line.left(line.indexOf(':'));
        if (line.contains(':') && values.contains(key)) {
            if (remaining.contains(key)) result.append(key + ':' + remaining.take(key));
        } else {
            result.append(line);
        }
    }
    for (auto it = remaining.cbegin(); it != remaining.cend(); ++it) result.append(it.key() + ':' + it.value());
    return (result.join(newline) + newline).toUtf8();
}

SyncResult InstanceSync::synchronize(const QList<SyncInstance>& instances)
{
    SyncResult result;
    QString error;
    auto config = configuration(&error);
    if (!error.isEmpty()) { result.errors.append(error); return result; }
    if (!config.value("enabled").toBool()) return result;
    QDir().mkpath(m_storage);
    QLockFile lock(QDir(m_storage).filePath("sync.lock"));
    if (!lock.tryLock(0)) { result.errors.append(QStringLiteral("Another sync is in progress.")); return result; }

    QList<SyncInstance> active;
    const auto ids = config.value("instances").toArray();
    for (const auto& instance : instances) {
        if (!ids.contains(instance.id)) continue;
        if (instance.running) {
            result.errors.append(QStringLiteral("Stop %1 before syncing.").arg(instance.id));
            return result;
        }
        active.append(instance);
    }
    if (active.isEmpty()) return result;
    auto source = std::find_if(active.begin(), active.end(), [&config](const auto& i) { return i.id == config.value("source").toString(); });
    if (source == active.end()) { result.errors.append(QStringLiteral("Select an available source instance.")); return result; }
    std::iter_swap(active.begin(), source);

    const auto stateBytes = read(QDir(m_storage).filePath("state.json"), &error);
    QJsonParseError parse;
    const auto stateDoc = QJsonDocument::fromJson(stateBytes, &parse);
    if (!error.isEmpty() || (!stateBytes.isEmpty() && (!stateDoc.isObject() || parse.error != QJsonParseError::NoError))) {
        result.errors.append(QStringLiteral("Cannot read sync state; no files changed. %1").arg(error));
        return result;
    }
    auto state = stateDoc.object();
    QSet<QString> paths;
    for (const auto& pathValue : config.value("paths").toArray()) {
        auto path = pathValue.toString();
        for (const auto& instance : active) {
            if (!safePath(instance.root, path)) { result.errors.append(QStringLiteral("Unsafe shared path: %1").arg(path)); continue; }
            auto full = QDir(instance.root).filePath(path);
            if (QFileInfo(full).isDir()) {
                QDirIterator files(full, QDir::Files | QDir::NoSymLinks, QDirIterator::Subdirectories);
                while (files.hasNext()) {
                    auto relative = QDir(instance.root).relativeFilePath(files.next());
                    if (safePath(instance.root, relative)) paths.insert(relative);
                    if (paths.size() > 10000) { result.errors.append(QStringLiteral("Sync is limited to 10,000 files per group.")); return result; }
                }
            } else if (QFileInfo(full).exists()) paths.insert(path);
        }
    }
    if (!config.value("keys").toArray().isEmpty()) paths.insert("options.txt");
    QStringList sortedPaths(paths.begin(), paths.end());
    sortedPaths.sort();
    const QString backupId = QDateTime::currentDateTimeUtc().toString("yyyyMMdd-HHmmsszzz") + '-' + QUuid::createUuid().toString(QUuid::Id128);

    for (const auto& path : sortedPaths) {
        QList<QByteArray> contents;
        bool valid = true;
        qint64 combinedSize = 0;
        for (const auto& instance : active) combinedSize += QFileInfo(QDir(instance.root).filePath(path)).size();
        if (combinedSize > 512 * 1024 * 1024) {
            result.errors.append(QStringLiteral("%1 exceeds the 512 MiB per-file sync working set; reduce the group size.").arg(path));
            continue;
        }
        for (const auto& instance : active) {
            error.clear();
            if (!safePath(instance.root, path)) error = QStringLiteral("Unsafe path: %1/%2").arg(instance.id, path);
            auto bytes = error.isEmpty() ? read(QDir(instance.root).filePath(path), &error) : QByteArray();
            if (path == "options.txt" && (bytes.contains('\0') || QString::fromUtf8(bytes).toUtf8() != bytes))
                error = QStringLiteral("%1/options.txt is not valid UTF-8 text; it was not changed.").arg(instance.id);
            if (!error.isEmpty()) { result.errors.append(error); valid = false; break; }
            contents.append(bytes);
        }
        if (!valid) continue;
        const bool options = path == "options.txt";
        QStringList fields;
        if (options) for (const auto& key : config.value("keys").toArray()) fields.append(key.toString());
        else fields.append(QString());
        QList<QMap<QString, QString>> patches;
        patches.resize(active.size());
        auto proposed = state;
        QByteArray selectedFile;
        bool hasSelectedFile = false;
        for (const auto& field : fields) {
            QString stateKey = options ? path + ':' + field : path;
            auto old = state.value(stateKey).toObject();
            QByteArray shared;
            bool found = false;
            QSet<QByteArray> changes;
            for (int n = 0; n < active.size(); ++n) {
                const auto parsed = options ? parseOptions(contents[n]) : QMap<QString, QString>();
                if (options && !parsed.contains(field)) continue;
                if (!options && !QFileInfo(QDir(active[n].root).filePath(path)).exists()) continue;
                auto value = options ? parsed.value(field).toUtf8() : contents[n];
                if (!found) { shared = value; found = true; }
                if (old.contains(active[n].id) && old.value(active[n].id).toString() != digest(value)) changes.insert(value);
            }
            if (!found) continue;
            if (changes.size() > 1) {
                result.errors.append(QStringLiteral("Conflict in %1. Choose matching values in the changed instances and retry; neither version was overwritten.").arg(stateKey));
                valid = false;
                break;
            }
            if (changes.size() == 1) shared = *changes.cbegin();
            QJsonObject hashes;
            for (int n = 0; n < active.size(); ++n) {
                if (options) patches[n].insert(field, QString::fromUtf8(shared));
                hashes.insert(active[n].id, digest(shared));
            }
            if (!options) { selectedFile = shared; hasSelectedFile = true; }
            proposed.insert(stateKey, hashes);
        }
        if (!valid) continue;
        for (int n = 0; n < active.size(); ++n) {
            if (!options && !hasSelectedFile) continue;
            if (options && patches[n].isEmpty()) continue;
            auto updated = options ? mergeOptions(contents[n], patches[n]) : selectedFile;
            if (updated == contents[n]) continue;
            error.clear();
            const auto backup = QStringLiteral("backups/%1/%2/%3").arg(backupId, digest(active[n].id.toUtf8()), path);
            if (QFileInfo(QDir(active[n].root).filePath(path)).exists() && !writeFile(m_storage, backup, contents[n], &error)) {
                result.errors.append(error); valid = false; break;
            }
            if (!writeFile(active[n].root, path, updated, &error)) { result.errors.append(error); valid = false; break; }
            ++result.written;
        }
        if (valid) state = proposed;
    }
    if (!writeFile(m_storage, "state.json", QJsonDocument(state).toJson(), &error)) result.errors.append(error);
    return result;
}
}
