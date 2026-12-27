// SPDX-FileCopyrightText: 2016 Daniel Vrátil <dvratil@kde.org>
// SPDX-FileCopyrightText: 2026 Carl Schwan <carl@carlschwan.eu>
// SPDX-License-Identifier: LGPL-2.0-or-later

#pragma once

#include <MailTransport/OutlookOAuthTokenRequester>

#include <qt6keychain/keychain.h>

#include <QDataStream>
#include <QMap>
#include <QStringList>

// Shared between the resource and its configuration
namespace GmailOAuth
{
inline constexpr QLatin1StringView apiKey{"554041944266.apps.googleusercontent.com"};
inline constexpr QLatin1StringView apiSecret{"mdT1DjzohxN3npUUzkENT0gO"};
}

namespace OutlookOAuth
{
inline constexpr QLatin1StringView clientId{"18da2bc3-146a-4581-8c92-27dc7b9954a0"};
inline constexpr QLatin1StringView tenantId{"common"};
inline constexpr QLatin1StringView walletFolder{"imap"};

[[nodiscard]] inline QStringList scopes()
{
    return {
        QStringLiteral("https://outlook.office.com/IMAP.AccessAsUser.All"),
        QStringLiteral("offline_access"),
    };
}

/// The returned job still needs to be started
[[nodiscard]] inline QKeychain::WritePasswordJob *createTokenWriteJob(const QString &key, const MailTransport::TokenResult &result, QObject *parent = nullptr)
{
    QByteArray mapData;
    QDataStream ds(&mapData, QIODeviceBase::WriteOnly);
    ds << QMap<QString, QString>{{QStringLiteral("accessToken"), result.accessToken()}, {QStringLiteral("refreshToken"), result.refreshToken()}};

    auto job = new QKeychain::WritePasswordJob(walletFolder, parent);
    job->setKey(key);
    job->setBinaryData(mapData);
    return job;
}
}
