/*
    SPDX-FileCopyrightText: 2026 Malte Zilinski <malte@zilinski.eu>
    SPDX-License-Identifier: LGPL-2.0-or-later

    OAuth2 (Authorization Code + PKCE) against Azure AD v2.0 endpoint, Graph scopes.
    Adapted from resources/ews/ewsclient/auth/ewsoauth.{h,cpp} — the flow is identical,
    only the authority endpoint (v2.0) and the requested scopes change.

    Token lifecycle:
      authenticate() -> read refresh token from the keychain
        -> found:   silent refresh (no UI); if the server no longer takes the refresh
                    token, signInRequired() — the browser opens only on signIn()
        -> missing: interactive browser login on first set-up, failed() otherwise
      granted -> persist new refresh token, schedule a proactive renewal shortly
                 before the access token expires, emit ready() (first time only).
      no network -> unreachable(); the refresh token is kept, and no browser opens for
                 what is only a missing connection.
*/

#pragma once

#include <QAbstractOAuth>
#include <QObject>
#include <QSet>
#include <QString>
#include <memory>
#include <qt6keychain/keychain.h>

class QOAuth2AuthorizationCodeFlow;
class QOAuthHttpServerReplyHandler;
class QTimer;

class GraphOAuth : public QObject
{
    Q_OBJECT
public:
    // tenantId: "common" (multi-tenant) or a concrete tenant GUID.
    // clientId: your Azure app registration's Application (client) ID.
    // walletKey: keychain entry name for the refresh token (use the resource instance id).
    GraphOAuth(const QString &tenantId, const QString &clientId, const QString &walletKey, QObject *parent = nullptr);
    ~GraphOAuth() override;

    /// Silent refresh with the stored refresh token (QtKeychain). Opens the browser
    /// only when there is none yet, i.e. on first set-up. With @p mayOpenBrowser set
    /// to false a missing token is reported with failed() instead.
    void authenticate(bool mayOpenBrowser = true);

    /// Interactive browser sign-in, skipping the stored refresh token. For when the
    /// user asks for it after signInRequired().
    void signIn();

    /// Block a deferred browser launch for this attempt. Leave an already
    /// open sign-in page and silent token refreshes alone.
    void preventBrowserLaunch();

    /// Remove the previous registration’s token before authenticating.
    void forgetTokens();

    /// Current bearer token, or empty if not yet authenticated.
    [[nodiscard]] QString accessToken() const;

    /// Whether accessToken() can still be used for a while. The proactive renewal does
    /// not run during suspend, so after a resume the token may have expired.
    [[nodiscard]] bool hasValidToken() const;

    /// What a failed token request means for the account.
    enum class Failure : uint8_t {
        Unreachable, ///< no network, or the token service is down: try again later
        SignInRequired, ///< the refresh token no longer works: the user has to sign in
        Failed, ///< the interactive sign-in did not work out
    };
    Q_ENUM(Failure)

    [[nodiscard]] static Failure classifyFailure(QAbstractOAuth::Error error, int httpStatus, const QString &serverError, bool interactive);

Q_SIGNALS:
    /// First successful token acquisition. Later silent renewals do not re-emit.
    void ready();
    void failed(const QString &error);
    /// The token endpoint could not be reached. Nothing is wrong with the account:
    /// authenticate() again once the network is back.
    void unreachable();
    /// The server no longer takes the refresh token (signed out, password changed,
    /// revoked, unused for too long). Nothing opens by itself: a browser window
    /// appearing out of the background goes unnoticed. signIn() when the user asks.
    void signInRequired();
    void tokensForgotten();

private:
    friend class GraphOAuthTest;

    [[nodiscard]] static QSet<QByteArray> graphScopes();

    void setUpFlow();
    void onRefreshTokenRead(QKeychain::Error error, const QString &refreshToken, bool mayOpenBrowser);
    void startSilentRefresh(const QString &refreshToken);
    void startInteractive();
    void onGranted();
    void onRequestFailed(QAbstractOAuth::Error error);
    void persistRefreshToken();
    void scheduleProactiveRefresh();

    QString mTenantId;
    QString mClientId;
    QString mWalletKey;
    QString mEnvToken; // GRAPH_ACCESS_TOKEN test hook
    bool mWasReady = false; // ready() already emitted
    bool mBrowserLaunchBlocked = false;
    bool mInteractive = false; // current attempt is the interactive flow
    std::unique_ptr<QOAuth2AuthorizationCodeFlow> mFlow;
    QOAuthHttpServerReplyHandler *mReplyHandler = nullptr;
    QTimer *mRefreshTimer = nullptr;
    QTimer *mInteractiveTimeout = nullptr; // a browser sign-in nobody finishes
    QString mServerError; // OAuth error code of the last failed token request (Qt >= 6.12)
    int mTokenHttpStatus = 0; // HTTP status of the last token request
};
