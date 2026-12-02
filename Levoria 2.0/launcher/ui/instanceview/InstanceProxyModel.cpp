/* Copyright 2013-2021 MultiMC Contributors
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "InstanceProxyModel.h"

#include <BaseInstance.h>
#include <icons/IconList.h>
#include "Application.h"
#include "InstanceView.h"

#include <QDebug>
#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include "InstanceList.h"
#include "minecraft/MinecraftInstance.h"
#include "minecraft/PackProfile.h"

InstanceProxyModel::InstanceProxyModel(QObject* parent) : QSortFilterProxyModel(parent)
{
    m_naturalSort.setNumericMode(true);
    m_naturalSort.setCaseSensitivity(Qt::CaseSensitivity::CaseInsensitive);
    // FIXME: use loaded translation as source of locale instead, hook this up to translation changes
    m_naturalSort.setLocale(QLocale::system());
}

void InstanceProxyModel::setSourceModel(QAbstractItemModel* source)
{
    if (sourceModel()) disconnect(sourceModel(), nullptr, this, nullptr);
    m_metadata.clear();
    QSortFilterProxyModel::setSourceModel(source);
    if (!source) return;
    connect(source, &QAbstractItemModel::dataChanged, this, [this] { m_metadata.clear(); });
    connect(source, &QAbstractItemModel::modelReset, this, [this] { m_metadata.clear(); });
    connect(source, &QAbstractItemModel::rowsRemoved, this, [this] { m_metadata.clear(); });
}

QVariant InstanceProxyModel::data(const QModelIndex& index, int role) const
{
    if (role == Qt::StatusTipRole) {
        auto* instance = static_cast<MinecraftInstance*>(QSortFilterProxyModel::data(index, InstanceList::InstancePointerRole).value<void*>());
        if (!instance) return {};
        const QString key = instance->id();
        if (m_metadata.contains(key)) return m_metadata.value(key);
        QMap<QString, QString> versions;
        QFile file(instance->instanceRoot() + "/mmc-pack.json");
        if (file.open(QIODevice::ReadOnly) && file.size() <= 128 * 1024) {
            const auto components = QJsonDocument::fromJson(file.readAll()).object().value("components").toArray();
            for (const auto& value : components) {
                const auto component = value.toObject();
                versions.insert(component.value("uid").toString(), component.value("version").toString());
            }
        }
        QString loader = tr("Vanilla");
        for (const auto& entry : {qMakePair(QString("net.fabricmc.fabric-loader"), QString("Fabric")),
                                  qMakePair(QString("org.quiltmc.quilt-loader"), QString("Quilt")),
                                  qMakePair(QString("net.minecraftforge"), QString("Forge")),
                                  qMakePair(QString("net.neoforged"), QString("NeoForge"))})
            if (versions.contains(entry.first)) loader = entry.second;
        const QString version = versions.value("net.minecraft");
        const QString description = version.isEmpty() ? tr("Version not loaded") : loader + "  " + version;
        m_metadata.insert(key, description);
        return description;
    }
    QVariant data = QSortFilterProxyModel::data(index, role);
    if (role == Qt::DecorationRole) {
        return QVariant(APPLICATION->icons()->getIcon(data.toString()));
    }
    return data;
}

bool InstanceProxyModel::lessThan(const QModelIndex& left, const QModelIndex& right) const
{
    const QString leftCategory = left.data(InstanceViewRoles::GroupRole).toString();
    const QString rightCategory = right.data(InstanceViewRoles::GroupRole).toString();
    if (leftCategory == rightCategory) {
        return subSortLessThan(left, right);
    } else {
        // FIXME: real group sorting happens in InstanceView::updateGeometries(), see LocaleString
        auto result = leftCategory.localeAwareCompare(rightCategory);
        if (result == 0) {
            return subSortLessThan(left, right);
        }
        return result < 0;
    }
}

bool InstanceProxyModel::subSortLessThan(const QModelIndex& left, const QModelIndex& right) const
{
    BaseInstance* pdataLeft = static_cast<BaseInstance*>(left.internalPointer());
    BaseInstance* pdataRight = static_cast<BaseInstance*>(right.internalPointer());
    QString sortMode = APPLICATION->settings()->get("InstSortMode").toString();
    if (sortMode == "LastLaunch") {
        return pdataLeft->lastLaunch() > pdataRight->lastLaunch();
    } else if (sortMode == "Playtime") {
        if (pdataLeft->totalTimePlayed() == pdataRight->totalTimePlayed()) {
            return m_naturalSort.compare(pdataLeft->name(), pdataRight->name()) < 0;
        }
        return pdataLeft->totalTimePlayed() > pdataRight->totalTimePlayed();
    } else {
        return m_naturalSort.compare(pdataLeft->name(), pdataRight->name()) < 0;
    }
}
