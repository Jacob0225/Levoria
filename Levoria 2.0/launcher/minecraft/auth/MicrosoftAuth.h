// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QString>

namespace MicrosoftAuth {
// Public application identifier used by the supplied Levoria V1 source.
inline bool usesV1Flow(const QString& clientId) { return clientId == QStringLiteral("00000000402b5328"); }
inline QString tokenEndpoint(const QString& clientId)
{
    return usesV1Flow(clientId) ? QStringLiteral("https://login.live.com/oauth20_token.srf")
                                : QStringLiteral("https://login.microsoftonline.com/consumers/oauth2/v2.0/token");
}
inline QString deviceEndpoint(const QString& clientId)
{
    return usesV1Flow(clientId) ? QStringLiteral("https://login.live.com/oauth20_connect.srf")
                                : QStringLiteral("https://login.microsoftonline.com/consumers/oauth2/v2.0/devicecode");
}
inline QString scope(const QString& clientId)
{
    return usesV1Flow(clientId) ? QStringLiteral("service::user.auth.xboxlive.com::MBI_SSL")
                                : QStringLiteral("XboxLive.SignIn XboxLive.offline_access");
}
inline QString ticketPrefix(const QString& clientId) { return usesV1Flow(clientId) ? QStringLiteral("t=") : QStringLiteral("d="); }
}
