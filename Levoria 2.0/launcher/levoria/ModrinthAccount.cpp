// SPDX-License-Identifier: GPL-3.0-only
#include "ModrinthAccount.h"
#include <QDateTime>
#include <QDesktopServices>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTcpSocket>
#include <QUrlQuery>

namespace Levoria {
bool ModrinthAccount::safeId(const QString& id)
{
    static const QRegularExpression valid("^[A-Za-z0-9_-]{1,128}$");
    return valid.match(id).hasMatch();
}
bool ModrinthAccount::trustedDownload(const QUrl& url)
{
    return url.scheme() == "https" && url.userInfo().isEmpty() && (url.port() == -1 || url.port() == 443) &&
        (url.host() == "cdn.modrinth.com" || url.host() == "shared-instances.modrinth.com");
}
ModrinthAccount::ModrinthAccount(QString store, QObject* parent, QNetworkAccessManager* transport, bool presence)
    : QObject(parent), m_store(std::move(store)), m_transport(transport ? transport : &m_network), m_presenceEnabled(presence)
{
    m_loginTimeout.setSingleShot(true);
    connect(&m_loginTimeout, &QTimer::timeout, this, [this] { cancelLogin(); emit message(tr("Sign-in timed out. Please try again.")); });
    connect(&m_listener, &QTcpServer::newConnection, this, [this] {
        while (auto* socket = m_listener.nextPendingConnection()) {
            socket->setReadBufferSize(16384);
            auto buffer = std::make_shared<QByteArray>();
            QTimer::singleShot(5000, socket, &QTcpSocket::disconnectFromHost);
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            connect(socket, &QTcpSocket::readyRead, this, [this, socket, buffer] {
                buffer->append(socket->readAll());
                if (buffer->size() > 8192) { socket->disconnectFromHost(); return; }
                if (!buffer->contains("\r\n\r\n")) return;
                const auto line = buffer->split('\n').first().trimmed().split(' ');
                const QUrl url(line.size() == 3 ? QString::fromUtf8(line[1]) : QString());
                const QString token = QUrlQuery(url).queryItemValue("code", QUrl::FullyDecoded);
                bool valid = m_listener.isListening() && line.size() == 3 && line[0] == "GET" && url.path() == "/" &&
                    !token.isEmpty() && token.size() < 4096 && !token.contains('\r') && !token.contains('\n');
                QByteArray body = valid ? "Return to Levoria to confirm your account. You can close this page." : "Invalid sign-in response.";
                socket->write(QByteArray(valid ? "HTTP/1.1 200 OK\r\n" : "HTTP/1.1 400 Bad Request\r\n") +
                    "Content-Type: text/plain\r\nCache-Control: no-store\r\nConnection: close\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
                socket->disconnectFromHost();
                if (valid) { m_listener.close(); m_loginTimeout.stop(); validate(token, true); }
            });
        }
    });
    m_heartbeat.setInterval(30000);
    auto heartbeat = [this] {
        if (m_socket.state() == QAbstractSocket::ConnectedState)
            m_socket.sendTextMessage(QStringLiteral("{\"type\":\"status_update\",\"profile_name\":null}"));
    };
    connect(&m_socket, &QWebSocket::connected, this, [this, heartbeat] { heartbeat(); m_heartbeat.start(); });
    connect(&m_socket, &QWebSocket::disconnected, &m_heartbeat, &QTimer::stop);
    connect(&m_heartbeat, &QTimer::timeout, this, heartbeat);
    m_reconnect.setInterval(30000);
    connect(&m_reconnect, &QTimer::timeout, this, [this] { if (loggedIn() && m_socket.state() == QAbstractSocket::UnconnectedState) connectPresence(); });
    connect(&m_socket, &QWebSocket::textMessageReceived, this, [this](const QString& s) { receivePresence(s.toUtf8()); });
    connect(&m_socket, &QWebSocket::binaryMessageReceived, this, &ModrinthAccount::receivePresence);
    connect(&m_socket, &QWebSocket::disconnected, this, [this] { m_statuses = {}; emit statusesChanged(m_statuses); });
    m_refresh.setInterval(60 * 60 * 1000);
    connect(&m_refresh, &QTimer::timeout, this, [this] {
        if (!loggedIn() || m_expires > QDateTime::currentSecsSinceEpoch() + 86400) return;
        request("/v2/session/refresh", [this](QJsonValue value, QString error) {
            const QString token = value.toObject().value("session").toString();
            if (!error.isEmpty() || token.isEmpty()) { emit message(tr("Your Modrinth session needs to be renewed. Sign in again.")); return; }
            m_token = token; m_expires = QDateTime::currentSecsSinceEpoch() + 13 * 86400; save();
            m_socket.abort(); connectPresence();
        }, "POST");
    });
}
void ModrinthAccount::beginLogin()
{
    cancelLogin();
    if (!m_listener.listen(QHostAddress::LocalHost, 0)) { emit message(tr("Could not open the local sign-in callback.")); return; }
    QUrl url("https://modrinth.com/auth/sign-in");
    QUrlQuery query; query.addQueryItem("launcher", "true"); query.addQueryItem("ipver", "4");
    query.addQueryItem("port", QString::number(m_listener.serverPort())); url.setQuery(query);
    m_loginTimeout.start(300000);
    if (!QDesktopServices::openUrl(url)) { cancelLogin(); emit message(tr("Could not open your browser.")); }
    else emit message(tr("Finish signing in in your browser, then confirm the account here."));
}
void ModrinthAccount::cancelLogin()
{
    ++m_generation; m_listener.close(); m_loginTimeout.stop(); m_candidate = {}; m_candidateToken.clear();
}
void ModrinthAccount::validate(QString token, bool candidate)
{
    QNetworkRequest req(QUrl("https://api.modrinth.com/v2/user"));
    req.setRawHeader("Authorization", token.toUtf8()); req.setRawHeader("User-Agent", "Levoria/2.0.0");
    req.setTransferTimeout(30000); req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    auto* reply = m_transport->get(req); const int generation = m_generation;
    connect(reply, &QNetworkReply::finished, this, [this, reply, token, candidate, generation] {
        reply->deleteLater(); if (generation != m_generation) return;
        auto user = QJsonDocument::fromJson(reply->readAll()).object();
        if (reply->error() != QNetworkReply::NoError || !safeId(user.value("id").toString())) {
            emit message(tr("Could not verify the Modrinth account. Please sign in again.")); return;
        }
        if (candidate) { m_candidate = user; m_candidateToken = token; emit loginCandidate(user.value("username").toString()); }
        else { m_user = user; m_token = token; emit changed(); connectPresence(); m_refresh.start(); }
    });
}
void ModrinthAccount::acceptLogin()
{
    if (m_candidate.isEmpty()) return;
    m_socket.abort(); ++m_generation; m_user = m_candidate; m_token = m_candidateToken;
    m_candidate = {}; m_candidateToken.clear(); m_expires = QDateTime::currentSecsSinceEpoch() + 13 * 86400;
    save(); emit changed(); connectPresence(); m_refresh.start(); emit message(tr("Signed in to Modrinth."));
}
void ModrinthAccount::save()
{
    QSaveFile file(m_store);
    if (!file.open(QIODevice::WriteOnly)) { emit message(tr("Could not save your Modrinth session.")); return; }
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    file.write(QJsonDocument(QJsonObject{{"session", m_token}, {"expires", m_expires}}).toJson());
    if (!file.commit()) emit message(tr("Could not save your Modrinth session."));
}
void ModrinthAccount::restore()
{
    QFile file(m_store); if (!file.open(QIODevice::ReadOnly)) return;
    auto object = QJsonDocument::fromJson(file.read(16384)).object();
    m_expires = object.value("expires").toInteger();
    if (m_expires < QDateTime::currentSecsSinceEpoch()) { emit message(tr("Sign in again to renew your Modrinth session.")); return; }
    validate(object.value("session").toString(), false);
}
void ModrinthAccount::logout()
{
    cancelLogin(); m_reconnect.stop(); m_refresh.stop(); m_socket.abort(); m_token.clear(); m_user = {}; m_statuses = {};
    if (QFile::exists(m_store) && !QFile::remove(m_store)) emit message(tr("Could not remove the saved session file."));
    emit changed(); emit statusesChanged(m_statuses);
}
void ModrinthAccount::request(const QString& path, Callback callback, const QByteArray& method, QJsonValue body, bool shared)
{
    if (!loggedIn()) { callback({}, tr("Sign in to Modrinth first.")); return; }
    QNetworkRequest req(QUrl((shared ? "https://shared-instances.modrinth.com/v1" : "https://api.modrinth.com") + path));
    req.setRawHeader("User-Agent", "Levoria/2.0.0");
    req.setRawHeader("Authorization", (shared ? "Bearer " : "") + m_token.toUtf8());
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json"); req.setTransferTimeout(30000);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    QByteArray bytes = body.isObject() ? QJsonDocument(body.toObject()).toJson(QJsonDocument::Compact) : body.isArray() ? QJsonDocument(body.toArray()).toJson(QJsonDocument::Compact) : QByteArray();
    auto* reply = m_transport->sendCustomRequest(req, method, bytes); const int generation = m_generation;
    connect(reply, &QNetworkReply::finished, this, [this, reply, callback, generation] {
        reply->deleteLater(); if (generation != m_generation) { callback({}, tr("Account changed. Please try again.")); return; }
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->error() != QNetworkReply::NoError || status < 200 || status >= 300) {
            callback({}, status == 401 ? tr("Your Modrinth session expired. Sign in again.") : status == 403 ? tr("Modrinth has not granted this account access to this feature.") : tr("Modrinth request failed (%1). Try again later.").arg(status)); return;
        }
        auto bytes = reply->readAll(); QJsonParseError error; auto doc = QJsonDocument::fromJson(bytes, &error);
        if (!bytes.isEmpty() && error.error != QJsonParseError::NoError) { callback({}, tr("Modrinth returned an invalid response.")); return; }
        callback(doc.isArray() ? QJsonValue(doc.array()) : QJsonValue(doc.object()), {});
    });
}
void ModrinthAccount::connectPresence()
{
    if (!loggedIn() || !m_presenceEnabled) return;
    QUrl url("wss://api.modrinth.com/_internal/launcher_socket"); QUrlQuery query; query.addQueryItem("code", m_token); url.setQuery(query);
    QNetworkRequest req(url); req.setRawHeader("User-Agent", "Levoria/2.0.0"); m_socket.open(req); m_reconnect.start();
}
void ModrinthAccount::receivePresence(const QByteArray& data)
{
    auto object = QJsonDocument::fromJson(data).object(); auto type = object.value("type").toString();
    auto add = [this](const QJsonObject& status) { m_statuses.insert(status.value("user_id").toString(), status); };
    if (type == "friend_statuses") { m_statuses = {}; for (const auto& status : object.value("statuses").toArray()) add(status.toObject()); }
    else if (type == "status_update") add(object.value("status").toObject());
    else if (type == "user_offline") m_statuses.remove(object.value("id").toString());
    else if (type == "friend_request" || type == "friend_request_rejected") emit friendsChanged();
    emit statusesChanged(m_statuses);
}
}
