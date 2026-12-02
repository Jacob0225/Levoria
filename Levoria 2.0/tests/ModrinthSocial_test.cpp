// SPDX-License-Identifier: GPL-3.0-only
#include <QTest>
#include <QFileInfo>
#include <QFile>
#include <QNetworkReply>
#include <QDateTime>
#include <QJsonDocument>
#include <QTimer>
#include <stdexcept>
#include <QTemporaryDir>
#include <QSignalSpy>
#include "levoria/ModrinthAccount.h"
#include "levoria/SharedInstanceService.h"
using namespace Levoria;
class FakeReply : public QNetworkReply {
public:
    FakeReply(const QNetworkRequest& request, QByteArray body, int status, QObject* parent)
        : QNetworkReply(parent), m_body(std::move(body)) {
        setRequest(request); setUrl(request.url()); setAttribute(QNetworkRequest::HttpStatusCodeAttribute, status);
        if (status == 302) setAttribute(QNetworkRequest::RedirectionTargetAttribute, QUrl("https://untrusted.example/test"));
        if (status >= 400) setError(QNetworkReply::AuthenticationRequiredError, "fixture failure");
        open(QIODevice::ReadOnly);
        QTimer::singleShot(0, this, [this] { setFinished(true); emit readyRead(); emit finished(); });
    }
    void abort() override {}
    qint64 bytesAvailable() const override { return m_body.size() - m_offset + QNetworkReply::bytesAvailable(); }
protected:
    qint64 readData(char* data, qint64 size) override {
        auto count = qMin(size, qint64(m_body.size()) - m_offset);
        if (count <= 0) return -1;
        memcpy(data, m_body.constData() + m_offset, count); m_offset += count; return count;
    }
private:
    QByteArray m_body;
    qint64 m_offset = 0;
};
class FakeNetwork : public QNetworkAccessManager {
public:
    QByteArray response = R"({"id":"testUser","username":"Example"})";
    int status = 200;
    QList<QNetworkRequest> requests;
protected:
    QNetworkReply* createRequest(Operation, const QNetworkRequest& request, QIODevice*) override {
        requests.append(request); return new FakeReply(request, response, status, this);
    }
};
class ModrinthSocialTest : public QObject {
    Q_OBJECT
private slots:
    void rejectsUnsafeIdsAndDownloads() {
        QVERIFY(ModrinthAccount::safeId("AbC123xy"));
        for (auto id : {"", "../user", "user?token=x", "a/b", "a\nb"}) QVERIFY(!ModrinthAccount::safeId(id));
        QVERIFY(ModrinthAccount::trustedDownload(QUrl("https://cdn.modrinth.com/data/abc/file.jar")));
        for (auto url : {"http://cdn.modrinth.com/a", "https://cdn.modrinth.com.evil.test/a", "https://user@cdn.modrinth.com/a", "https://cdn.modrinth.com:444/a", "file:///tmp/a"}) QVERIFY(!ModrinthAccount::trustedDownload(QUrl(url)));
    }
    void pathsRemainInsideInstance() {
        QVERIFY(SharedInstanceService::safePath("config/example/settings.json"));
        for (auto path : {"../accounts.json", "/etc/passwd", "C:/users", "config/../file", "a\\b", "a//b", ".", ""}) QVERIFY(!SharedInstanceService::safePath(path));
    }
    void translatesLoadersAndRejectsIncompleteVersions() {
        auto deps = SharedInstanceService::dependencies({{"game_version", "1.21.1"}, {"loader", "fabric"}, {"loader_version", "0.16.0"}});
        QCOMPARE(deps.value("minecraft").toString(), QString("1.21.1"));
        QCOMPARE(deps.value("fabric-loader").toString(), QString("0.16.0"));
        QCOMPARE(SharedInstanceService::dependencies({{"game_version", "1.21.1"}, {"loader", "vanilla"}}).size(), 1);
        QVERIFY_THROWS_EXCEPTION(std::runtime_error, SharedInstanceService::dependencies({{"loader", "fabric"}}));
        QVERIFY_THROWS_EXCEPTION(std::runtime_error, SharedInstanceService::dependencies({{"game_version", "1.21.1"}, {"loader", "unknown"}}));
    }
    void signedOutRequestsNeverReachNetwork() {
        QTemporaryDir dir; ModrinthAccount account(dir.filePath("session.json"));
        bool called = false; account.request("/v3/friends", [&](QJsonValue value, QString error) { called = true; QVERIFY(value.isUndefined() || value.isNull()); QVERIFY(!error.isEmpty()); });
        QVERIFY(called); QVERIFY(!account.loggedIn());
        QSignalSpy changed(&account, &ModrinthAccount::changed); account.cancelLogin(); account.logout();
        QCOMPARE(changed.count(), 1); QVERIFY(account.token().isEmpty());
    }
    void accountRestoresAndUsesServiceSpecificAuthorization() {
        QTemporaryDir dir; const auto path = dir.filePath("session.json");
        QFile file(path); QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(QJsonDocument(QJsonObject{{"session", "fixture-token"}, {"expires", QDateTime::currentSecsSinceEpoch() + 86400}}).toJson()); file.close();
        FakeNetwork network; ModrinthAccount account(path, nullptr, &network, false);
        account.restore(); QTRY_VERIFY(account.loggedIn()); QCOMPARE(account.username(), QString("Example"));
        QCOMPARE(network.requests.last().rawHeader("Authorization"), QByteArray("fixture-token"));
        QCOMPARE(network.requests.last().attribute(QNetworkRequest::RedirectPolicyAttribute).toInt(), int(QNetworkRequest::ManualRedirectPolicy));
        network.response = "[]";
        bool done = false;
        account.request("/instances?user=testUser", [&](QJsonValue value, QString e) { QVERIFY(e.isEmpty()); QVERIFY(value.isArray()); done = true; }, "GET", {}, true);
        QTRY_VERIFY(done); QCOMPARE(network.requests.last().rawHeader("Authorization"), QByteArray("Bearer fixture-token"));
        network.status = 302; done = false;
        const auto count = network.requests.size();
        account.request("/v3/friends", [&](QJsonValue, QString e) { QVERIFY(!e.isEmpty()); done = true; });
        QTRY_VERIFY(done); QCOMPARE(network.requests.size(), count + 1);
        network.status = 200; done = false;
        account.request("/v3/friends", [&](QJsonValue, QString e) { QVERIFY(!e.isEmpty()); done = true; });
        account.logout(); QTRY_VERIFY(done); QVERIFY(!account.loggedIn()); QVERIFY(!QFileInfo::exists(path));
    }
    void cancellationDoesNotCreatePack() {
        QTemporaryDir dir; auto cancelled = std::make_shared<std::atomic_bool>(true);
        auto result = SharedInstanceService::download("unused", "AbC123xy", "Example", dir.filePath("pack.mrpack"), cancelled);
        QVERIFY(!result.error.isEmpty()); QVERIFY(!QFileInfo::exists(dir.filePath("pack.mrpack")));
    }
};
QTEST_GUILESS_MAIN(ModrinthSocialTest)
#include "ModrinthSocial_test.moc"
