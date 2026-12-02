// SPDX-License-Identifier: GPL-3.0-only
#include "SharedInstanceService.h"
#include "ModrinthAccount.h"
#include "archive/ArchiveReader.h"
#include "archive/ArchiveWriter.h"
#include <QCryptographicHash>
#include <QDirIterator>
#include <QEventLoop>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTimer>
#include <QUrlQuery>
#include <stdexcept>
#include <archive.h>
#include <archive_entry.h>

namespace Levoria {
namespace {
constexpr qint64 maxFile = 512LL * 1024 * 1024;
QString sharedBase = "https://shared-instances.modrinth.com/v1";
void require(bool condition, const QString& error) { if (!condition) throw std::runtime_error(error.toStdString()); }
struct Transport {
    QString token;
    std::shared_ptr<std::atomic_bool> cancelled;
    QNetworkAccessManager manager;
    Transport(QString t, std::shared_ptr<std::atomic_bool> c) : token(std::move(t)), cancelled(std::move(c)) {}
    QByteArray send(QUrl url, QByteArray method = "GET", QByteArray body = {}, bool auth = true, QByteArray hash = {}) {
        require(!cancelled->load(), "Operation cancelled.");
        bool shared = url.host() == "shared-instances.modrinth.com";
        require(url.scheme() == "https" && url.userInfo().isEmpty() && (url.port() == -1 || url.port() == 443) &&
            (shared || url.host() == "api.modrinth.com" || (!auth && ModrinthAccount::trustedDownload(url))), "Untrusted service address.");
        QNetworkRequest request(url); request.setRawHeader("User-Agent", "Levoria/2.0.0");
        if (auth) request.setRawHeader("Authorization", (shared ? "Bearer " : "") + token.toUtf8());
        request.setHeader(QNetworkRequest::ContentTypeHeader, method == "PUT" ? "application/octet-stream" : "application/json");
        if (!hash.isEmpty()) request.setRawHeader("x-file-sha512", hash);
        request.setTransferTimeout(60000); request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        auto* reply = manager.sendCustomRequest(request, method, body); QEventLoop loop; QTimer timer; timer.setInterval(100);
        QObject::connect(&timer, &QTimer::timeout, reply, [&] { if (cancelled->load()) reply->abort(); });
        QByteArray bytes; bool oversized = false;
        QObject::connect(reply, &QNetworkReply::readyRead, reply, [&] {
            bytes += reply->readAll(); if (bytes.size() > maxFile) { oversized = true; reply->abort(); }
        });
        QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit); timer.start(); loop.exec();
        bytes += reply->readAll(); const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const bool ok = reply->error() == QNetworkReply::NoError && status >= 200 && status < 300; reply->deleteLater();
        require(!cancelled->load(), "Operation cancelled."); require(!oversized, "A shared file exceeds the 512 MiB limit.");
        require(ok, QString("Modrinth request failed (%1). Check your account access and try again.").arg(status));
        return bytes;
    }
    QJsonValue json(QString path, QByteArray method = "GET", QJsonObject body = {}) {
        auto bytes = send(QUrl(sharedBase + path), method, body.isEmpty() ? QByteArray() : QJsonDocument(body).toJson(QJsonDocument::Compact));
        if (bytes.isEmpty()) return {};
        QJsonParseError error; auto doc = QJsonDocument::fromJson(bytes, &error); require(error.error == QJsonParseError::NoError, "Invalid service response.");
        return doc.isArray() ? QJsonValue(doc.array()) : QJsonValue(doc.object());
    }
};
QMap<QString, QByteArray> unpack(const QByteArray& bytes, qint64 limit) {
    std::unique_ptr<archive, decltype(&archive_read_free)> reader(archive_read_new(), archive_read_free);
    archive_read_support_format_zip(reader.get());
    require(archive_read_open_memory(reader.get(), bytes.constData(), bytes.size()) == ARCHIVE_OK, "Invalid shared archive.");
    archive_entry* entry = nullptr; QMap<QString, QByteArray> result; qint64 total = 0; int status;
    while ((status = archive_read_next_header(reader.get(), &entry)) == ARCHIVE_OK) {
        if (archive_entry_filetype(entry) == AE_IFDIR) continue;
        require(archive_entry_filetype(entry) == AE_IFREG && !archive_entry_symlink(entry) && !archive_entry_hardlink(entry), "Shared archives cannot contain links or special files.");
        const char* name = archive_entry_pathname_utf8(entry); require(name, "Invalid archive filename.");
        QString path = QString::fromUtf8(name); require(SharedInstanceService::safePath(path) && !result.contains(path), "Unsafe or duplicate archive path.");
        require(result.size() < 10000 && archive_entry_size(entry) >= 0 && archive_entry_size(entry) <= limit - total, "Expanded archive is too large.");
        QByteArray data; char buffer[65536]; la_ssize_t count;
        while ((count = archive_read_data(reader.get(), buffer, sizeof(buffer))) > 0) {
            total += count; require(total <= limit, "Expanded archive is too large."); data.append(buffer, static_cast<qsizetype>(count));
        }
        require(count == 0, "Damaged shared archive."); result.insert(path, data);
    }
    require(status == ARCHIVE_EOF, "Damaged shared archive."); return result;
}
QString folderFor(const QString& type) {
    if (type == "mod" || type == "mods") return "mods";
    if (type == "resourcepack" || type == "resourcepacks") return "resourcepacks";
    if (type == "shader" || type == "shaderpack" || type == "shaderpacks") return "shaderpacks";
    return {};
}
QByteArray readFile(QString path, qint64 limit = maxFile) {
    QFile file(path); require(file.open(QIODevice::ReadOnly), "Could not read a shared file.");
    require(file.size() <= limit, "A file is too large to share."); return file.readAll();
}
}
bool SharedInstanceService::safePath(const QString& path)
{
    if (path.isEmpty() || path.startsWith('/') || path.contains('\\') || path.contains(':') || path.contains(QChar(0))) return false;
    for (const auto& part : path.split('/')) if (part.isEmpty() || part == "." || part == "..") return false;
    return true;
}
QJsonObject SharedInstanceService::dependencies(const QJsonObject& version)
{
    QJsonObject result{{"minecraft", version.value("game_version")}};
    const QString loader = version.value("loader").toString();
    const QMap<QString, QString> keys{{"fabric", "fabric-loader"}, {"quilt", "quilt-loader"}, {"forge", "forge"}, {"neoforge", "neoforge"}};
    require(!version.value("game_version").toString().isEmpty(), "Missing Minecraft version.");
    require(loader == "vanilla" || keys.contains(loader), "Unsupported shared instance loader.");
    if (keys.contains(loader)) {
        require(!version.value("loader_version").toString().isEmpty(), "Missing loader version.");
        result.insert(keys.value(loader), version.value("loader_version"));
    }
    return result;
}
SharedResult SharedInstanceService::download(QString token, QString id, QString name, QString output, std::shared_ptr<std::atomic_bool> cancelled)
{
    SharedResult result; result.id = id; result.name = name;
    try {
        require(ModrinthAccount::safeId(id), "Invalid shared instance ID."); Transport net(token, cancelled);
        auto info = net.json("/instances/" + id).toObject(); require(!info.value("quarantine").toBool(), "This shared instance is quarantined by Modrinth.");
        auto version = net.json("/instances/" + id + "/versions").toObject(); require(version.value("ready").toBool(), "This shared version is still being uploaded. Try again later.");
        auto deps = dependencies(version);
        MMCZip::ArchiveWriter writer(output); require(writer.open(), "Could not create the instance download.");
        QJsonArray files; QSet<QString> paths; qint64 total = 0;
        QMap<QString, QByteArray> overrides;
        QString baseId = version.value("modpack_id").toString();
        if (!baseId.isEmpty()) {
            require(ModrinthAccount::safeId(baseId), "Invalid base modpack ID.");
            auto base = QJsonDocument::fromJson(net.send(QUrl("https://api.modrinth.com/v2/version/" + baseId))).object();
            auto available = base.value("files").toArray(); require(!available.isEmpty(), "Base modpack has no files.");
            auto file = available.first().toObject(); for (auto v : available) if (v.toObject().value("primary").toBool()) file = v.toObject();
            QUrl url(file.value("url").toString()); require(ModrinthAccount::trustedDownload(url), "Untrusted base modpack download.");
            auto bytes = net.send(url, "GET", {}, false);
            auto hash = file.value("hashes").toObject().value("sha512").toString();
            require(!hash.isEmpty() && QCryptographicHash::hash(bytes, QCryptographicHash::Sha512).toHex() == hash.toLatin1(), "Base modpack integrity check failed.");
            auto archive = unpack(bytes, maxFile);
            auto index = QJsonDocument::fromJson(archive.value("modrinth.index.json")).object();
            require(index.value("formatVersion").toInt() == 1 && index.value("game").toString() == "minecraft", "Unsupported base modpack format.");
            for (auto v : index.value("files").toArray()) {
                auto f = v.toObject(); auto path = f.value("path").toString();
                require(safePath(path) && !paths.contains(path.toCaseFolded()), "Unsafe base modpack path.");
                require(!f.value("hashes").toObject().value("sha512").toString().isEmpty(), "Missing base file integrity hash.");
                require(!f.value("downloads").toArray().isEmpty(), "Missing base file download.");
                for (auto u : f.value("downloads").toArray()) require(ModrinthAccount::trustedDownload(QUrl(u.toString())), "Untrusted base file download.");
                paths.insert(path.toCaseFolded()); files.append(f);
            }
            for (auto it = archive.begin(); it != archive.end(); ++it) if (it.key().startsWith("overrides/")) overrides.insert(it.key().mid(10), it.value());
            for (auto it = archive.begin(); it != archive.end(); ++it) if (it.key().startsWith("client-overrides/")) overrides.insert(it.key().mid(17), it.value());
        }
        auto add = [&](const QString& path, const QByteArray& bytes) {
            require(safePath(path), "Unsafe file path in shared instance.");
            total += bytes.size(); require(total <= 2LL * 1024 * 1024 * 1024, "Shared instance exceeds the 2 GiB limit.");
            for (qsizetype i = files.size(); i > 0; --i) if (files[i - 1].toObject().value("path").toString().compare(path, Qt::CaseInsensitive) == 0) files.removeAt(i - 1);
            overrides.insert(path, bytes);
        };
        for (const auto& entry : version.value("modrinth_ids").toArray()) {
            const QString vid = entry.toString(); if (vid == baseId) continue; require(ModrinthAccount::safeId(vid), "Invalid Modrinth version ID.");
            auto metadata = QJsonDocument::fromJson(net.send(QUrl("https://api.modrinth.com/v2/version/" + vid))).object();
            const auto available = metadata.value("files").toArray(); require(!available.isEmpty(), "A Modrinth version has no files.");
            auto file = available.first().toObject(); for (auto item : available) if (item.toObject().value("primary").toBool()) file = item.toObject();
            const QString project = metadata.value("project_id").toString(); require(ModrinthAccount::safeId(project), "Invalid project ID.");
            auto projectInfo = QJsonDocument::fromJson(net.send(QUrl("https://api.modrinth.com/v2/project/" + project))).object();
            QString folder = folderFor(projectInfo.value("project_type").toString()); require(!folder.isEmpty(), "Unsupported content type in shared instance.");
            QString path = folder + "/" + file.value("filename").toString(); QUrl url(file.value("url").toString());
            require(safePath(path) && ModrinthAccount::trustedDownload(url), "Unsafe shared content entry.");
            auto hashes = file.value("hashes").toObject(); require(!hashes.value("sha512").toString().isEmpty(), "Missing download integrity hash.");
            for (qsizetype i = files.size(); i > 0; --i) if (files[i - 1].toObject().value("path").toString().compare(path, Qt::CaseInsensitive) == 0) files.removeAt(i - 1);
            overrides.remove(path); paths.insert(path.toCaseFolded()); files.append(QJsonObject{{"path", path}, {"hashes", hashes}, {"downloads", QJsonArray{url.toString()}}, {"fileSize", file.value("size")}});
        }
        for (const auto& entry : version.value("external_files").toArray()) {
            auto file = entry.toObject(); QUrl url(file.value("url").toString()); require(ModrinthAccount::trustedDownload(url), "Untrusted shared file download.");
            QByteArray bytes = net.send(url, "GET", {}, url.host() == "shared-instances.modrinth.com");
            if (file.value("file_type").toString() == "configs") {
                require(bytes.size() <= 16 * 1024 * 1024, "Shared configuration archive is too large.");
                auto configs = unpack(bytes, 16 * 1024 * 1024);
                for (auto it = configs.begin(); it != configs.end(); ++it) {
                    require(it.key().startsWith("config/"), "Shared configuration contains an unsupported path."); add(it.key(), it.value());
                }
            } else {
                QString folder = folderFor(file.value("file_type").toString()); require(!folder.isEmpty(), "Unknown shared file type.");
                QString filename = file.value("file_name").toString(); require(!filename.contains('/') && safePath(filename), "Unsafe shared filename."); add(folder + "/" + filename, bytes);
            }
        }
        QSet<QString> overridePaths;
        for (auto it = overrides.begin(); it != overrides.end(); ++it) {
            require(safePath(it.key()) && !overridePaths.contains(it.key().toCaseFolded()), "Conflicting archive paths.");
            overridePaths.insert(it.key().toCaseFolded());
            require(writer.addFile("overrides/" + it.key(), it.value()), "Could not write shared content.");
        }
        require(writer.addFile("overrides/.levoria-shared.json", QJsonDocument(QJsonObject{{"id", id}, {"version", version.value("version")}}).toJson()), "Could not save shared instance link.");
        QJsonObject index{{"formatVersion", 1}, {"game", "minecraft"}, {"versionId", QString::number(version.value("version").toInt())},
            {"name", name}, {"summary", "Shared through Modrinth"}, {"files", files}, {"dependencies", deps}};
        require(writer.addFile("modrinth.index.json", QJsonDocument(index).toJson()) && writer.close(), "Could not finish the instance download.");
        result.pack = output;
    } catch (const std::exception& e) { result.error = QString::fromUtf8(e.what()); QFile::remove(output); QFile::remove(output + ".configs.zip"); }
    return result;
}
SharedResult SharedInstanceService::publish(QString token, QString root, QString name, QString id, bool configs, QString scratch, std::shared_ptr<std::atomic_bool> cancelled)
{
    SharedResult result; result.id = id;
    try {
        Transport net(token, cancelled); QDir game(root);
        auto metadata = QJsonDocument::fromJson(readFile(game.filePath("../mmc-pack.json"), 1024 * 1024)).object();
        QString minecraft, loader = "vanilla", loaderVersion;
        for (auto entry : metadata.value("components").toArray()) {
            auto c = entry.toObject(); auto uid = c.value("uid").toString();
            if (uid == "net.minecraft") minecraft = c.value("version").toString();
            const QMap<QString, QString> loaders{{"net.fabricmc.fabric-loader", "fabric"}, {"org.quiltmc.quilt-loader", "quilt"}, {"net.minecraftforge", "forge"}, {"net.neoforged", "neoforge"}};
            if (loaders.contains(uid)) { require(loader == "vanilla", "Multiple loaders cannot be shared."); loader = loaders.value(uid); loaderVersion = c.value("version").toString(); }
        }
        require(!minecraft.isEmpty(), "Cannot determine this instance's Minecraft version.");
        QJsonArray external; QMap<QString, QString> sources;
        for (auto folder : {QString("mods"), QString("resourcepacks"), QString("shaderpacks")}) {
            require(!QFileInfo(game.filePath(folder)).isSymLink(), "Symbolic content folders cannot be shared.");
            for (const auto& file : QDir(game.filePath(folder)).entryInfoList(QDir::Files | QDir::NoDotAndDotDot)) {
                if (file.fileName().endsWith(".disabled")) continue;
                require(!file.isSymLink() && file.size() <= maxFile, "A shared file is a symbolic link or too large.");
                QString type = folder == "mods" ? "mod" : folder == "resourcepacks" ? "resourcepack" : "shader";
                external.append(QJsonObject{{"file_name", file.fileName()}, {"file_type", type}}); sources.insert(type + "/" + file.fileName(), file.absoluteFilePath());
            }
        }
        if (configs && QDir(game.filePath("config")).exists()) {
            QString zip = scratch + "/configs.zip"; MMCZip::ArchiveWriter writer(zip); require(writer.open(), "Could not stage configurations.");
            QDirIterator it(game.filePath("config"), QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::Subdirectories); qint64 total = 0;
            require(!QFileInfo(game.filePath("config")).isSymLink(), "Symbolic configuration folders cannot be shared.");
            while (it.hasNext()) { it.next(); auto file = it.fileInfo(); require(!file.isSymLink(), "Symbolic configuration paths cannot be shared."); if (!file.isFile()) continue;
                total += file.size(); require(total <= 16 * 1024 * 1024, "Configurations exceed the 16 MiB limit.");
                require(writer.addFile(file.absoluteFilePath(), game.relativeFilePath(file.absoluteFilePath())), "Could not stage configurations."); }
            require(writer.close(), "Could not finish configuration archive.");
            external.append(QJsonObject{{"file_name", "configs.zip"}, {"file_type", "configs"}}); sources.insert("configs/configs.zip", zip);
        }
        require(external.size() <= 1000, "Too many files in this shared instance.");
        QJsonArray modrinthIds;
        QMap<QString, QString> hashes;
        for (auto it = sources.begin(); it != sources.end(); ++it) {
            if (it.key().startsWith("configs/")) continue;
            require(!cancelled->load(), "Operation cancelled.");
            hashes.insert(it.key(), QString::fromLatin1(QCryptographicHash::hash(readFile(it.value()), QCryptographicHash::Sha512).toHex()));
        }
        QJsonObject recognized;
        const auto hashValues = hashes.values();
        for (qsizetype start = 0; start < hashValues.size(); start += 100) {
            QJsonArray batch; for (qsizetype i = start; i < qMin(start + 100, hashValues.size()); ++i) batch.append(hashValues[i]);
            auto body = QJsonDocument(QJsonObject{{"hashes", batch}, {"algorithm", "sha512"}}).toJson(QJsonDocument::Compact);
            auto found = QJsonDocument::fromJson(net.send(QUrl("https://api.modrinth.com/v2/version_files"), "POST", body)).object();
            for (auto it = found.begin(); it != found.end(); ++it) recognized.insert(it.key(), it.value());
        }
        for (qsizetype i = external.size(); i > 0; --i) {
            auto file = external[i - 1].toObject(); auto key = file.value("file_type").toString() + "/" + file.value("file_name").toString();
            auto versionId = recognized.value(hashes.value(key)).toObject().value("id").toString();
            if (ModrinthAccount::safeId(versionId)) { if (!modrinthIds.contains(versionId)) modrinthIds.append(versionId); external.removeAt(i - 1); sources.remove(key); }
        }

        if (id.isEmpty()) { auto created = net.json("/instances", "POST", {{"name", name}}).toObject(); id = created.value("id").toString(created.value("instance_id").toString()); result.id = id; }
        require(ModrinthAccount::safeId(id), "Invalid shared instance ID.");
        auto version = net.json("/instances/" + id + "/versions", "POST", {{"modrinth_ids", modrinthIds}, {"external_files", external}, {"modpack_id", QJsonValue(QJsonValue::Null)},
            {"game_version", minecraft}, {"loader", loader}, {"loader_version", loaderVersion}}).toObject();
        for (auto entry : version.value("external_files").toArray()) {
            auto upload = entry.toObject(); const QString key = upload.value("file_type").toString() + "/" + upload.value("file_name").toString();
            require(sources.contains(key), "The service requested an unexpected file."); QUrl url(upload.value("url").toString());
            require(url.host() == "shared-instances.modrinth.com", "Untrusted upload destination.");
            auto bytes = readFile(sources.value(key)); net.send(url, "PUT", bytes, true, QCryptographicHash::hash(bytes, QCryptographicHash::Sha512).toHex());
        }
        auto latest = net.json("/instances/" + id + "/versions").toObject(); require(latest.value("ready").toBool(), "Upload accepted but the version is not ready yet. Refresh before sharing.");
    } catch (const std::exception& e) { result.error = QString::fromUtf8(e.what()); }
    return result;
}
}
