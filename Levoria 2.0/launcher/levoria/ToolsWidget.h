// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "InstanceSync.h"
#include <QWidget>
class QStackedWidget;
#include <functional>

namespace Levoria {
struct ToolInstance : SyncInstance { QString name; };
class ToolsWidget : public QWidget {
public:
    ToolsWidget(std::function<QList<ToolInstance>()> instances, QString selected, QWidget* parent = nullptr, int initialTab = 0);
    bool prepareToClose();
    void selectPage(int index);
    void refreshInstances();
private:
    QWidget* filesPage();
    QWidget* screenshotsPage();
    QWidget* syncPage();
    void updateSyncDirty();
    std::function<QJsonObject()> m_syncPreferences;
    QJsonObject m_savedSyncPreferences;
    QStackedWidget* m_pages;
    QString m_snapshot;
    QWidget* gameSettingsPage();
    std::function<QList<ToolInstance>()> m_instances;
    QString m_selected;
};

}
