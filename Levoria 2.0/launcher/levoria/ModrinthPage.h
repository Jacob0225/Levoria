// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QWidget>

class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

namespace Levoria {
class ModrinthAccount;

class ModrinthPage final : public QWidget {
    Q_OBJECT
public:
    explicit ModrinthPage(QWidget* parent = nullptr);

private:
    void addFriend();
    void acceptFriend(QTreeWidgetItem* item);
    void removeFriend(QTreeWidgetItem* item);
    void refreshFriends();
    void renderFriends();
    void updateAccountUi();
    void error(const QString& text);

    ModrinthAccount* m_account = nullptr;
    QLabel* m_identity = nullptr;
    QLabel* m_status = nullptr;
    QLineEdit* m_search = nullptr;
    QTreeWidget* m_friends = nullptr;
    QPushButton* m_accountButton = nullptr;
    QPushButton* m_logout = nullptr;
    QJsonArray m_relationships;
    QJsonObject m_users;
    QJsonObject m_statuses;
};
}
