// SPDX-License-Identifier: GPL-3.0-only
#include "V1Import.h"
#include "InstanceSync.h"
#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QProgressDialog>
#include <QPushButton>
#include <QSettings>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

namespace Levoria {
QList<V1Profile> readV1Profiles(const QString& databasePath, QString* error)
{
    QList<V1Profile> result;
    if (!QFileInfo(databasePath).isFile()) { *error = QStringLiteral("Choose Levoria V1's app.db file."); return result; }
    const auto connection = "levoria-import-" + QUuid::createUuid().toString(QUuid::Id128);
    {
        auto db = QSqlDatabase::addDatabase("QSQLITE", connection);
        db.setDatabaseName(databasePath);
        db.setConnectOptions("QSQLITE_OPEN_READONLY;QSQLITE_BUSY_TIMEOUT=3000");
        if (!db.open()) *error = db.lastError().text();
        else {
            QSqlQuery query(db);
            if (!query.exec("SELECT path, name, game_version, mod_loader, mod_loader_version, override_mc_memory_max FROM profiles ORDER BY name")) *error = query.lastError().text();
            else while (query.next()) {
                result.append({query.value(0).toString(), query.value(1).toString(), query.value(2).toString(), query.value(3).toString(), query.value(4).toString(), query.value(5).toInt()});
            }
            db.close();
        }
    }
    QSqlDatabase::removeDatabase(connection);
    return result;
}

namespace {
bool copyTree(const QString& source, const QString& destination, QString* error)
{
    if (!QDir().mkpath(destination)) { *error = QStringLiteral("Cannot create %1").arg(destination); return false; }
    for (const auto& entry : QDir(source).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System)) {
        if (entry.isSymLink() || (!entry.isDir() && !entry.isFile())) {
            *error = QStringLiteral("%1 is a link or special file. Materialize shared files in V1 before importing this instance.").arg(entry.absoluteFilePath());
            return false;
        }
        auto target = QDir(destination).filePath(entry.fileName());
        if (entry.isDir()) {
            if (!copyTree(entry.absoluteFilePath(), target, error)) return false;
        } else if (!QFile::copy(entry.absoluteFilePath(), target)) {
            *error = QStringLiteral("Cannot copy %1. Check free disk space and permissions.").arg(entry.absoluteFilePath()); return false;
        }
    }
    return true;
}
}

QString importV1Profile(const V1Profile& profile, const QString& profilesRoot, const QString& destinationRoot, QString* error)
{
    if (!InstanceSync::safePath(profilesRoot, profile.path) || !QFileInfo(QDir(profilesRoot).filePath(profile.path)).isDir()) {
        *error = QStringLiteral("Invalid or missing profile folder: %1").arg(profile.path); return {};
    }
    if (profile.gameVersion.isEmpty() || profile.name.contains('\n') || profile.name.contains('\r')) { *error = QStringLiteral("Invalid profile metadata."); return {}; }
    QMap<QString, QString> loaders{{"fabric", "net.fabricmc.fabric-loader"}, {"quilt", "org.quiltmc.quilt-loader"}, {"forge", "net.minecraftforge"}, {"neoforge", "net.neoforged"}};
    auto loader = profile.loader.toLower();
    if (!loader.isEmpty() && loader != "vanilla" && (!loaders.contains(loader) || profile.loaderVersion.isEmpty())) {
        *error = QStringLiteral("Unsupported or incomplete loader: %1").arg(profile.loader); return {};
    }
    const auto source = QFileInfo(QDir(profilesRoot).filePath(profile.path)).canonicalFilePath();
    const auto destination = QDir(destinationRoot).absolutePath();
    if (destination == source || destination.startsWith(source + '/')) { *error = QStringLiteral("The import destination cannot be inside the source instance."); return {}; }
    if (!QDir().mkpath(destination)) { *error = QStringLiteral("Cannot create the instance directory."); return {}; }
    const auto canonicalDestination = QFileInfo(destination).canonicalFilePath();
    if (canonicalDestination == source || canonicalDestination.startsWith(source + '/')) {
        *error = QStringLiteral("The import destination resolves inside the source instance."); return {};
    }
    const auto uuid = QUuid::createUuid().toString(QUuid::Id128);
    const auto staging = QDir(destination).filePath(".levoria-import-" + uuid);
    const auto id = "levoria-v1-" + uuid;
    auto cleanup = [&staging] { QDir(staging).removeRecursively(); };
    if (!copyTree(source, staging + "/.minecraft", error)) { cleanup(); return {}; }
    QJsonArray components{QJsonObject{{"uid", "net.minecraft"}, {"version", profile.gameVersion}, {"important", true}}};
    if (loaders.contains(loader)) {
        auto version = profile.loaderVersion;
        if ((loader == "forge" || loader == "neoforge") && version.startsWith(profile.gameVersion + '-')) version.remove(0, profile.gameVersion.size() + 1);
        components.append(QJsonObject{{"uid", loaders.value(loader)}, {"version", version}});
    }
    if (!InstanceSync::writeFile(staging, "mmc-pack.json", QJsonDocument(QJsonObject{{"formatVersion", 1}, {"components", components}}).toJson(), error)) { cleanup(); return {}; }
    {
        QSettings settings(staging + "/instance.cfg", QSettings::IniFormat);
        settings.setValue("InstanceType", "OneSix"); settings.setValue("name", profile.name); settings.setValue("iconKey", "default");
        if (profile.memoryMiB > 0) { settings.setValue("OverrideMemory", true); settings.setValue("MaxMemAlloc", profile.memoryMiB); settings.setValue("MinMemAlloc", qMin(512, profile.memoryMiB)); }
        settings.sync();
        if (settings.status() != QSettings::NoError) { *error = QStringLiteral("Could not write instance settings."); cleanup(); return {}; }
    }
    if (!QDir(destination).rename(QFileInfo(staging).fileName(), id)) { *error = QStringLiteral("Could not commit the imported instance."); cleanup(); return {}; }
    return id;
}

void showV1Import(const QString& instanceDirectory, QWidget* parent)
{
    QDialog dialog(parent); dialog.setWindowTitle(QObject::tr("Import Levoria V1 instances")); dialog.resize(700, 570);
    auto* layout = new QVBoxLayout(&dialog);
    auto* explanation = new QLabel(QObject::tr("Close Levoria V1 and Minecraft first. Select V1's app.db and profiles folder, then choose the instances to copy. Worlds, mods, and configuration files are copied into new Prism-format instances; V1 stays intact. Accounts and launch hooks are not imported."));
    explanation->setWordWrap(true); layout->addWidget(explanation);
    auto* database = new QLineEdit; database->setPlaceholderText(QObject::tr("Levoria V1 app.db")); layout->addWidget(database);
    auto* browse = new QPushButton(QObject::tr("Choose app.db…")); layout->addWidget(browse);
    auto* profiles = new QLineEdit; profiles->setPlaceholderText(QObject::tr("Levoria V1 profiles folder")); layout->addWidget(profiles);
    auto* folder = new QPushButton(QObject::tr("Choose profiles folder…")); layout->addWidget(folder);
    auto* list = new QListWidget; layout->addWidget(list);
    auto* stopped = new QCheckBox(QObject::tr("Levoria V1 and its Minecraft instances are closed")); layout->addWidget(stopped);
    auto* status = new QLabel; status->setWordWrap(true); layout->addWidget(status);
    QList<V1Profile> entries;
    QObject::connect(browse, &QPushButton::clicked, &dialog, [&] {
        auto path = QFileDialog::getOpenFileName(&dialog, QObject::tr("Choose Levoria V1 database"), database->text(), QObject::tr("SQLite databases (*.db)"));
        if (path.isEmpty()) return;
        database->setText(path); profiles->setText(QFileInfo(path).absolutePath() + "/profiles");
        QString error; entries = readV1Profiles(path, &error); list->clear();
        for (int n = 0; n < entries.size(); ++n) {
            auto* item = new QListWidgetItem(entries[n].name + " — " + entries[n].gameVersion + " / " + entries[n].loader, list);
            item->setData(Qt::UserRole, n); item->setCheckState(Qt::Unchecked);
        }
        status->setText(error.isEmpty() ? QObject::tr("Found %1 instances.").arg(entries.size()) : error);
    });
    QObject::connect(folder, &QPushButton::clicked, &dialog, [&] {
        const auto path = QFileDialog::getExistingDirectory(&dialog, QObject::tr("Choose profiles folder"), profiles->text());
        if (!path.isEmpty()) profiles->setText(path);
    });
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    auto* import = buttons->addButton(QObject::tr("Import selected"), QDialogButtonBox::ActionRole);
    layout->addWidget(buttons);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QObject::connect(import, &QPushButton::clicked, &dialog, [&] {
        if (!stopped->isChecked()) { status->setText(QObject::tr("Close V1 and confirm above before importing.")); return; }
        QList<V1Profile> selected;
        for (int n = 0; n < list->count(); ++n) if (list->item(n)->checkState() == Qt::Checked) selected.append(entries.at(list->item(n)->data(Qt::UserRole).toInt()));
        if (selected.isEmpty()) { status->setText(QObject::tr("Select at least one instance.")); return; }
        const auto root = profiles->text();
        QProgressDialog progress(QObject::tr("Copying instances…"), QString(), 0, 0, &dialog);
        progress.setWindowModality(Qt::ApplicationModal); progress.setCancelButton(nullptr);
        QFutureWatcher<QStringList> watcher;
        QObject::connect(&watcher, &QFutureWatcherBase::finished, &progress, &QDialog::accept);
        watcher.setFuture(QtConcurrent::run([selected, root, instanceDirectory] {
            QStringList results;
            for (const auto& profile : selected) {
                QString error;
                const auto id = importV1Profile(profile, root, instanceDirectory, &error);
                results.append(id.isEmpty() ? profile.name + ": " + error : QObject::tr("Imported %1").arg(profile.name));
            }
            return results;
        }));
        progress.exec();
        watcher.waitForFinished();
        status->setText(watcher.result().join('\n'));
    });
    dialog.exec();
}
}
