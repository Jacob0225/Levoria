// SPDX-License-Identifier: GPL-3.0-only
#include "DiscordPresence.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QJsonDocument>
#include <QSettings>
#include <QStandardPaths>
#include <QtEndian>
#include <QUuid>

namespace Levoria {
DiscordPresence::DiscordPresence(std::function<QString()> activity, QObject* parent)
    : QObject(parent), m_activity(std::move(activity))
{
    connect(&m_socket, &QLocalSocket::connected, this, [this] {
        QSettings settings(QDir::current().filePath("levoria-tools.ini"), QSettings::IniFormat);
        frame(0, {{"v", 1}, {"client_id", settings.value("DiscordClientID", "1526985013994979469").toString()}});
    });
    connect(&m_socket, &QLocalSocket::disconnected, this, [this] { m_ready = false; m_buffer.clear(); m_lastActivity.clear(); });
    connect(&m_socket, &QLocalSocket::readyRead, this, [this] {
        m_buffer.append(m_socket.readAll());
        if (m_buffer.size() > 1024 * 1024) { m_socket.abort(); return; }
        while (m_buffer.size() >= 8) {
            auto opcode = qFromLittleEndian<quint32>(m_buffer.constData());
            auto length = qFromLittleEndian<quint32>(m_buffer.constData() + 4);
            if (length > 1024 * 1024) { m_socket.abort(); return; }
            if (m_buffer.size() < 8 + qint64(length)) break;
            auto payload = QJsonDocument::fromJson(m_buffer.mid(8, length)).object();
            m_buffer.remove(0, 8 + length);
            if (opcode == 3) frame(4, payload);
            if (opcode == 2) { m_socket.abort(); return; }
            if (payload.value("evt").toString() == "READY") { m_ready = true; update(); }
        }
    });
    connect(&m_timer, &QTimer::timeout, this, &DiscordPresence::update);
    m_timer.start(15000);
    QTimer::singleShot(1000, this, &DiscordPresence::update);
}

void DiscordPresence::frame(quint32 opcode, const QJsonObject& payload)
{
    auto json = QJsonDocument(payload).toJson(QJsonDocument::Compact);
    QByteArray bytes(8, '\0');
    qToLittleEndian(opcode, bytes.data());
    qToLittleEndian(quint32(json.size()), bytes.data() + 4);
    bytes += json;
    m_socket.write(bytes);
}

void DiscordPresence::update()
{
    QSettings settings(QDir::current().filePath("levoria-tools.ini"), QSettings::IniFormat);
    if (!settings.value("DiscordEnabled", false).toBool()) { m_socket.abort(); return; }
    if (m_socket.state() == QLocalSocket::UnconnectedState) {
        QStringList roots;
#ifdef Q_OS_WIN
        roots = {QStringLiteral("\\\\.\\pipe")};
#else
        const auto runtime = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
        roots = {runtime, runtime + "/app/com.discordapp.Discord", QDir::tempPath()};
#endif
        const auto root = roots[(m_candidate / 10) % roots.size()];
        m_endpoint = QDir(root).filePath(QStringLiteral("discord-ipc-%1").arg(m_candidate % 10));
        ++m_candidate;
        m_socket.connectToServer(m_endpoint);
        return;
    }
    if (!m_ready) return;
    auto current = m_activity();
    if (current == m_lastActivity) return;
    m_lastActivity = current;
    m_started = QDateTime::currentSecsSinceEpoch();
    QJsonObject presence{{"details", current.left(128)}, {"state", "Levoria 2.0"}, {"timestamps", QJsonObject{{"start", m_started}}}};
    frame(1, {{"cmd", "SET_ACTIVITY"}, {"args", QJsonObject{{"pid", double(QCoreApplication::applicationPid())}, {"activity", presence}}}, {"nonce", QUuid::createUuid().toString(QUuid::WithoutBraces)}});
}
}
