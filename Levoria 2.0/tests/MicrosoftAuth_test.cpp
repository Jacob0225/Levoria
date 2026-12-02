// SPDX-License-Identifier: GPL-3.0-only
#include <QtTest>
#include "minecraft/auth/MicrosoftAuth.h"

class MicrosoftAuthTest : public QObject {
    Q_OBJECT
private slots:
    void v1AndEntraUseMatchingProtocols()
    {
        const QString legacy = "00000000402b5328";
        const QString entra = "12345678-1234-1234-abcd-1234567890ab";
        QVERIFY(MicrosoftAuth::usesV1Flow(legacy));
        QVERIFY(!MicrosoftAuth::usesV1Flow(entra));
        QCOMPARE(MicrosoftAuth::deviceEndpoint(legacy), QString("https://login.live.com/oauth20_connect.srf"));
        QCOMPARE(MicrosoftAuth::tokenEndpoint(legacy), QString("https://login.live.com/oauth20_token.srf"));
        QCOMPARE(MicrosoftAuth::scope(legacy), QString("service::user.auth.xboxlive.com::MBI_SSL"));
        QCOMPARE(MicrosoftAuth::ticketPrefix(legacy), QString("t="));
        QCOMPARE(MicrosoftAuth::deviceEndpoint(entra), QString("https://login.microsoftonline.com/consumers/oauth2/v2.0/devicecode"));
        QCOMPARE(MicrosoftAuth::tokenEndpoint(entra), QString("https://login.microsoftonline.com/consumers/oauth2/v2.0/token"));
        QCOMPARE(MicrosoftAuth::scope(entra), QString("XboxLive.SignIn XboxLive.offline_access"));
        QCOMPARE(MicrosoftAuth::ticketPrefix(entra), QString("d="));
    }
};
QTEST_GUILESS_MAIN(MicrosoftAuthTest)
#include "MicrosoftAuth_test.moc"
