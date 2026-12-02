// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QObject>
#include <QJsonObject>
#include <QJsonValue>
#include <QNetworkAccessManager>
#include <QTcpServer>
#include <QTimer>
#include <QWebSocket>
#include <functional>

namespace Levoria {
class ModrinthAccount : public QObject {
    Q_OBJECT
public:
    using Callback = std::function<void(QJsonValue, QString)>;
    explicit ModrinthAccount(QString store, QObject* parent = nullptr, QNetworkAccessManager* transport = nullptr, bool presence = true);
    void restore();
    void beginLogin();
    void cancelLogin();
    void acceptLogin();
    void logout();
    void request(const QString& path, Callback callback, const QByteArray& method = "GET", QJsonValue body = {}, bool shared = false);
    QString userId() const { return m_user.value("id").toString(); }
    QString username() const { return m_user.value("username").toString(); }
    QString token() const { return m_token; }
    bool loggedIn() const { return !m_user.isEmpty(); }
    static bool safeId(const QString& id);
    static bool trustedDownload(const QUrl& url);
signals:
    void changed();
    void loginCandidate(QString username);
    void message(QString text);
    void statusesChanged(QJsonObject statuses);
    void friendsChanged();
private:
    void validate(QString token, bool candidate);
    void save();
    void connectPresence();
    void receivePresence(const QByteArray& data);
    QString m_store, m_token, m_candidateToken;
    QJsonObject m_user, m_candidate, m_statuses;
    QNetworkAccessManager m_network;
    QNetworkAccessManager* m_transport;
    bool m_presenceEnabled;
    QTcpServer m_listener;
    QTimer m_loginTimeout, m_reconnect, m_refresh, m_heartbeat;
    QWebSocket m_socket;
    qint64 m_expires = 0;
    int m_generation = 0;
};
}
