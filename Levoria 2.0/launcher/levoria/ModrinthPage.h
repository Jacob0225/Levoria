// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QWidget>
#include <QJsonArray>
#include <QJsonObject>
#include <atomic>
#include <memory>
class QLabel;
class QTreeWidget;
class QPushButton;
namespace Levoria {
class ModrinthAccount;
class ModrinthPage : public QWidget {
    Q_OBJECT
public:
    explicit ModrinthPage(QWidget* parent = nullptr);
    ~ModrinthPage() override;
    void selectPage(int page);
signals:
    void installRequested(QString archive, QString name, QString originalInstance);
private:
    void refreshFriends();
    void renderFriends();
    void refreshShared();
    void joinInvite();
    void publish(bool update);
    void install(bool update = false);
    void setBusy(bool busy);
    QString selectedShared() const;
    void error(QString text);
    ModrinthAccount* m_account;
    QLabel *m_identity, *m_status;
    QTreeWidget *m_friends, *m_shared;
    QPushButton *m_login, *m_logout, *m_cancelTransfer;
    QJsonArray m_relationships;
    QJsonObject m_users, m_statuses;
    QWidget* m_tabs;
    QList<QPushButton*> m_actions;
    std::shared_ptr<std::atomic_bool> m_cancelled;
    bool m_busy = false;
};
}
