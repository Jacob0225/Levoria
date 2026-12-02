// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QObject>
#include <QLocalSocket>
#include <QTimer>
#include <QJsonObject>
#include <functional>

namespace Levoria {
class DiscordPresence : public QObject {
public:
    explicit DiscordPresence(std::function<QString()> activity, QObject* parent = nullptr);
private:
    void update();
    void frame(quint32 opcode, const QJsonObject& payload);
    QLocalSocket m_socket;
    QTimer m_timer;
    QByteArray m_buffer;
    std::function<QString()> m_activity;
    QString m_lastActivity;
    QString m_endpoint;
    qint64 m_started = 0;
    int m_candidate = 0;
    bool m_ready = false;
};
}
