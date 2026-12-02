// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QDir>
#include <QColor>
#include "V1ThemeDefaults.h"
#include "ui/themes/LevoriaPalettes.h"

namespace Levoria {
inline const QMap<QString, QString> themeColorKeys {
    {"surface1", "#0b0d10"}, {"surface2", "#101317"}, {"surface3", "#151a1f"},
    {"surface4", "#1b2128"}, {"surface5", "#242c35"}, {"textPrimary", "#f3f7fa"},
    {"textSecondary", "#96a1ad"}, {"brand", "#42e686"}
};
inline bool validTheme(const QJsonObject& theme, QString* error = nullptr)
{
    const auto palette = theme.value("palette").toObject();
    const int version = theme.value("schemaVersion").toInt();
    bool valid = theme.value("type").toString() == "revoria-theme" && version >= 1 && version <= 4 &&
                 !theme.value("name").toString().trimmed().isEmpty() && theme.value("name").toString().size() <= 100;
    for (auto it = themeColorKeys.cbegin(); it != themeColorKeys.cend(); ++it)
        valid = valid && QRegularExpression("^#[0-9a-fA-F]{6}$").match(palette.value(it.key()).toString()).hasMatch();
    if (!valid && error) *error = QObject::tr("Choose a valid Levoria V1 theme (schema 1–4) with six-digit palette colors and a name of up to 100 characters.");
    return valid;
}
inline QJsonObject readTheme(const QString& path, QString* error = nullptr)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() > 1024 * 1024) {
        if (error) *error = QObject::tr("The theme is unreadable or exceeds 1 MiB.");
        return {};
    }
    auto theme = QJsonDocument::fromJson(file.readAll()).object();
    if (theme.value("type").toString() == "revoria-theme" && theme.value("schemaVersion").toInt(1) <= 4) {
        auto palette = defaultV1Palette();
        const auto base = levoriaPalettes.value(theme.value("baseTheme").toString());
        for (auto it = themeColorKeys.cbegin(); it != themeColorKeys.cend(); ++it)
            if (base.contains(it.value())) palette.insert(it.key(), base.value(it.value()));
        const auto imported = theme.value("palette").toObject();
        for (auto it = imported.begin(); it != imported.end(); ++it) palette.insert(it.key(), it.value());
        theme.insert("palette", palette); theme.insert("schemaVersion", 4);
        if (theme.value("name").toString().trimmed().isEmpty()) theme.insert("name", QObject::tr("Imported theme"));
    }
    return validTheme(theme, error) ? theme : QJsonObject{};
}
inline bool writeTheme(const QString& path, const QJsonObject& theme, QString* error = nullptr)
{
    if (!validTheme(theme, error)) return false;
    QSaveFile file(path);
    const auto bytes = QJsonDocument(theme).toJson();
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        if (error) *error = file.errorString();
        return false;
    }
    return true;
}
inline QMap<QString, QString> nativeThemeColors(const QJsonObject& theme)
{
    QMap<QString, QString> result;
    const auto palette = theme.value("palette").toObject();
    for (auto it = themeColorKeys.cbegin(); it != themeColorKeys.cend(); ++it)
        result.insert(it.value(), palette.value(it.key()).toString());
    const QColor selected(palette.value("buttonSelected").toString());
    if (selected.isValid()) {
        const QColor base(result.value("#101317"));
        const double opacity = qBound(0.0, palette.value("buttonSelectedOpacity").toDouble(18) / 100.0, 1.0);
        result.insert("#214a35", QColor::fromRgbF(base.redF() * (1 - opacity) + selected.redF() * opacity,
            base.greenF() * (1 - opacity) + selected.greenF() * opacity,
            base.blueF() * (1 - opacity) + selected.blueF() * opacity).name());
    }
    return result;
}
inline QString themeDirectory() { return QDir::current().filePath("levoria-themes"); }
}
