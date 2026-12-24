/*
    SPDX-FileCopyrightText: 2026 Malte Zilinski <malte@zilinski.eu>
    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "graphoauth.h"

#include "graphclient_debug.h"

#include <KLocalizedString>

#include <QDateTime>
#include <QDesktopServices>
#include <QHostAddress>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QOAuth2AuthorizationCodeFlow>
#include <QOAuthHttpServerReplyHandler>
#include <QTimer>
#include <QUrl>

#include <chrono>
#include <limits>
#include <utility>

// v2.0 endpoints (EWS uses the legacy v1 endpoint with a `resource=` param; Graph uses v2 scopes).
static QString authorizationUrl(const QString &tenant)
{
    return QStringLiteral("https://login.microsoftonline.com/%1/oauth2/v2.0/authorize").arg(tenant);
}
static QString accessTokenUrl(const QString &tenant)
{
    return QStringLiteral("https://login.microsoftonline.com/%1/oauth2/v2.0/token").arg(tenant);
}

// Loopback redirect — http://localhost:53682/callback must be registered as a
// "Mobile and desktop applications" redirect URI in the Azure app registration.
static constexpr quint16 kCallbackPort = 53682;
static const auto kCallbackPath = QLatin1String("/callback");

static const auto kKeychainService = QLatin1String("akonadi_graph_resource");

GraphOAuth::GraphOAuth(const QString &tenantId, const QString &clientId, const QString &walletKey, QObject *parent)
    : QObject(parent)
    , mTenantId(tenantId.isEmpty() ? QStringLiteral("common") : tenantId)
    , mClientId(clientId)
    , mWalletKey(walletKey.isEmpty() ? QStringLiteral("refresh_token") : walletKey)
{
}

GraphOAuth::~GraphOAuth() = default;

QSet<QByteArray> GraphOAuth::graphScopes()
{
    // offline_access -> we get a refresh token for silent renewals.
    return {
        QByteArrayLiteral("offline_access"),
        QByteArrayLiteral("https://graph.microsoft.com/User.Read"),
        QByteArrayLiteral("https://graph.microsoft.com/Mail.ReadWrite"),
        QByteArrayLiteral("https://graph.microsoft.com/Mail.Send"),
        QByteArrayLiteral("https://graph.microsoft.com/Calendars.ReadWrite"),
        QByteArrayLiteral("https://graph.microsoft.com/Contacts.ReadWrite"),
        QByteArrayLiteral("https://graph.microsoft.com/Tasks.ReadWrite"),
    };
}

void GraphOAuth::setUpFlow()
{
    if (mFlow) {
        return;
    }
    mFlow = std::make_unique<QOAuth2AuthorizationCodeFlow>(this);
    mFlow->setAuthorizationUrl(QUrl(authorizationUrl(mTenantId)));
    mFlow->setTokenUrl(QUrl(accessTokenUrl(mTenantId)));
    mFlow->setClientIdentifier(mClientId);
    mFlow->setRequestedScopeTokens(graphScopes());

    // Qt 6.5+ adds PKCE (S256) automatically; only push the prompt parameter ourselves.
    mFlow->setModifyParametersFunction([](QAbstractOAuth::Stage stage, QMultiMap<QString, QVariant> *params) {
        if (stage == QAbstractOAuth::Stage::RequestingAuthorization) {
            params->insert(QStringLiteral("prompt"), QStringLiteral("select_account"));
        }
    });

    connect(mFlow.get(), &QOAuth2AuthorizationCodeFlow::authorizeWithBrowser, this, [](const QUrl &url) {
        qCInfo(GRAPHCLIENT_LOG) << "opening browser for login";
        QDesktopServices::openUrl(url);
    });
    connect(mFlow.get(), &QAbstractOAuth::granted, this, &GraphOAuth::onGranted);
    connect(mFlow.get(), &QAbstractOAuth::requestFailed, this, &GraphOAuth::onRequestFailed);
    connect(mFlow.get(), &QAbstractOAuth2::serverReportedErrorOccurred, this, [this](const QString &error) {
        mServerError = error;
    });
    // Qt before 6.12 does not report the OAuth error of a token request, only that it
    // failed; the HTTP status tells a service outage apart from a dead refresh token.
    // The flow creates its network access manager only when needed, so give it one;
    // the manager reports a reply before the flow handles it.
    auto nam = new QNetworkAccessManager(mFlow.get());
    mFlow->setNetworkAccessManager(nam);
    connect(nam, &QNetworkAccessManager::finished, this, [this](QNetworkReply *reply) {
        if (reply->url().matches(mFlow->tokenUrl(), QUrl::RemoveQuery)) {
            mTokenHttpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        }
    });
    // A token request on a connection that silently died would otherwise keep the
    // sign-in, and with it the account, waiting for minutes.
    nam->setTransferTimeout(std::chrono::minutes(1));
}

void GraphOAuth::authenticate(bool mayOpenBrowser)
{
    // Test hook: bypass the whole flow with a caller-supplied bearer token
    // (handy for tests and headless debugging).
    if (qEnvironmentVariableIsSet("GRAPH_ACCESS_TOKEN")) {
        mEnvToken = qEnvironmentVariable("GRAPH_ACCESS_TOKEN");
        QMetaObject::invokeMethod(this, &GraphOAuth::ready, Qt::QueuedConnection);
        return;
    }

    setUpFlow();

    auto job = new QKeychain::ReadPasswordJob(kKeychainService, this);
    job->setKey(mWalletKey);
    connect(job, &QKeychain::Job::finished, this, [this, job, mayOpenBrowser] {
        job->deleteLater();
        onRefreshTokenRead(job->error(), job->textData(), mayOpenBrowser);
    });
    job->start();
}

void GraphOAuth::onRefreshTokenRead(QKeychain::Error error, const QString &refreshToken, bool mayOpenBrowser)
{
    // An unavailable or locked wallet is not a new account. Let the user
    // decide when to open a browser, just as for a rejected refresh token.
    if (error != QKeychain::NoError && error != QKeychain::EntryNotFound) {
        Q_EMIT failed(i18n("Could not read the saved credentials"));
        return;
    }
    if (!refreshToken.isEmpty()) {
        startSilentRefresh(refreshToken);
    } else if (mayOpenBrowser) {
        startInteractive();
    } else {
        Q_EMIT failed(i18n("The sign-in in the web browser was not completed"));
    }
}

void GraphOAuth::startSilentRefresh(const QString &refreshToken)
{
    mInteractive = false;
    mFlow->setRefreshToken(refreshToken);
    mFlow->refreshTokens();
}

void GraphOAuth::preventBrowserLaunch()
{
    mBrowserLaunchBlocked = true;
}

void GraphOAuth::startInteractive()
{
    if (mBrowserLaunchBlocked) {
        Q_EMIT failed(i18n("The sign-in in the web browser was not completed"));
        return;
    }
    mInteractive = true;
    // Closing the browser tab tells nobody; without a limit the account would wait
    // for the sign-in until the resource restarts.
    if (!mInteractiveTimeout) {
        mInteractiveTimeout = new QTimer(this);
        mInteractiveTimeout->setSingleShot(true);
        connect(mInteractiveTimeout, &QTimer::timeout, this, [this] {
            if (mReplyHandler) {
                mReplyHandler->close();
            }
            Q_EMIT failed(i18n("The sign-in in the web browser was not completed"));
        });
    }

    if (!mReplyHandler) {
        mReplyHandler = new QOAuthHttpServerReplyHandler(this);
        mReplyHandler->setCallbackHost(QStringLiteral("localhost"));
        mReplyHandler->setCallbackPath(kCallbackPath);
        // The default tab title is the agent instance ID. Use the heading
        // as plain text. The same page answers a denied sign-in as well.
        const QString title = i18nc("@title:tab", "Microsoft 365 Sign-In").toHtmlEscaped();
        const QString text = i18n("You can close this page now and return to your mail program.").toHtmlEscaped();
        mReplyHandler->setCallbackText(QStringLiteral("<meta charset='utf-8'>"
                                                      "<div style='font-family: sans-serif; margin: 3em auto; max-width: 30em; text-align: center'>"
                                                      "<h2 id='sign-in-title'>%1</h2><p>%2</p></div>"
                                                      "<script>document.title = document.getElementById('sign-in-title').textContent;</script>")
                                           .arg(title, text));
    }
    if (!mReplyHandler->isListening() && !mReplyHandler->listen(QHostAddress::LocalHost, kCallbackPort)) {
        // Preferred port taken (e.g. another app of the same registration). Azure ignores
        // the port on http://localhost redirect URIs for desktop apps — any free one works.
        if (!mReplyHandler->listen(QHostAddress::LocalHost, 0)) {
            Q_EMIT failed(i18n("OAuth2: cannot listen on localhost (no free port?)"));
            return;
        }
    }
    mFlow->setReplyHandler(mReplyHandler);
    mInteractiveTimeout->start(std::chrono::minutes(10));
    mFlow->grant();
}

void GraphOAuth::onGranted()
{
    // Later renewals are silent refreshes again, whatever got this token.
    mInteractive = false;
    mServerError.clear();
    mTokenHttpStatus = 0;
    if (mInteractiveTimeout) {
        mInteractiveTimeout->stop();
    }
    if (mReplyHandler) {
        mReplyHandler->close();
    }
    persistRefreshToken();
    scheduleProactiveRefresh();
    if (!mWasReady) {
        mWasReady = true;
        Q_EMIT ready();
    }
}

GraphOAuth::Failure GraphOAuth::classifyFailure(QAbstractOAuth::Error error, int httpStatus, const QString &serverError, bool interactive)
{
    if (interactive) {
        return Failure::Failed;
    }
    // Without a network, or while the token service is down, the silent refresh fails
    // too; the refresh token is fine, and a browser sign-in would not get through either.
    const bool serviceDown = error == QAbstractOAuth::Error::ServerError
        && (httpStatus >= 500 || httpStatus == 429 || serverError == QLatin1String("temporarily_unavailable") || serverError == QLatin1String("server_error"));
    if (error == QAbstractOAuth::Error::NetworkError || serviceDown) {
        return Failure::Unreachable;
    }
    // A dead refresh token: revoked by signing out everywhere or a password change
    // (invalid_grant, AADSTS50173), or unused for more than 90 days.
    return Failure::SignInRequired;
}

void GraphOAuth::signIn()
{
    if (qEnvironmentVariableIsSet("GRAPH_ACCESS_TOKEN")) {
        authenticate();
        return;
    }
    setUpFlow();
    startInteractive();
}

void GraphOAuth::onRequestFailed(QAbstractOAuth::Error error)
{
    const int httpStatus = std::exchange(mTokenHttpStatus, 0);
    const QString serverError = std::exchange(mServerError, QString());
    switch (classifyFailure(error, httpStatus, serverError, mInteractive)) {
    case Failure::Unreachable:
        qCInfo(GRAPHCLIENT_LOG) << "token endpoint not reachable" << httpStatus << serverError;
        if (mWasReady && mRefreshTimer) {
            // A background renewal: the current token still works for a while; try
            // again soon rather than only when it has run out.
            mRefreshTimer->start(std::chrono::minutes(1));
        }
        Q_EMIT unreachable();
        return;
    case Failure::SignInRequired:
        qCWarning(GRAPHCLIENT_LOG) << "refresh token no longer accepted, sign-in required" << httpStatus << serverError;
        if (mRefreshTimer) {
            mRefreshTimer->stop();
        }
        Q_EMIT signInRequired();
        return;
    case Failure::Failed:
        break;
    }
    if (mInteractiveTimeout) {
        mInteractiveTimeout->stop();
    }
    if (mReplyHandler) {
        mReplyHandler->close();
    }
    Q_EMIT failed(i18n("OAuth2 request failed"));
}

void GraphOAuth::persistRefreshToken()
{
    const QString refreshToken = mFlow->refreshToken();
    if (refreshToken.isEmpty()) {
        return;
    }
    auto job = new QKeychain::WritePasswordJob(kKeychainService, this);
    job->setKey(mWalletKey);
    job->setTextData(refreshToken);
    connect(job, &QKeychain::Job::finished, job, &QObject::deleteLater);
    job->start();
}

void GraphOAuth::forgetTokens()
{
    auto job = new QKeychain::DeletePasswordJob(kKeychainService, this);
    job->setKey(mWalletKey);
    connect(job, &QKeychain::Job::finished, this, [this, job] {
        job->deleteLater();
        if (job->error() != QKeychain::NoError && job->error() != QKeychain::EntryNotFound) {
            Q_EMIT failed(i18n("Could not remove the previous account credentials"));
            return;
        }
        Q_EMIT tokensForgotten();
    });
    job->start();
}

void GraphOAuth::scheduleProactiveRefresh()
{
    if (!mRefreshTimer) {
        mRefreshTimer = new QTimer(this);
        mRefreshTimer->setSingleShot(true);
        connect(mRefreshTimer, &QTimer::timeout, this, [this] {
            if (!mFlow->refreshToken().isEmpty()) {
                mFlow->refreshTokens(); // granted -> reschedule
            }
        });
    }
    // Renew 5 minutes before expiry (Graph tokens last 60-90 min).
    constexpr qint64 defaultDelayMsecs = 30 * 60 * 1000;
    constexpr qint64 minimumDelayMsecs = 60 * 1000;
    constexpr qint64 expiryMarginMsecs = 5 * 60 * 1000;
    qint64 msecs = defaultDelayMsecs;
    if (mFlow->expirationAt().isValid()) {
        msecs = qMax(minimumDelayMsecs, QDateTime::currentDateTime().msecsTo(mFlow->expirationAt()) - expiryMarginMsecs);
    }
    mRefreshTimer->start(int(qMin<qint64>(msecs, std::numeric_limits<int>::max())));
}

bool GraphOAuth::hasValidToken() const
{
    if (!mEnvToken.isEmpty()) {
        return true;
    }
    if (!mFlow || mFlow->token().isEmpty()) {
        return false;
    }
    // Some margin, so that a request started now does not arrive with an expired token.
    const QDateTime expiry = mFlow->expirationAt();
    return !expiry.isValid() || QDateTime::currentDateTime().secsTo(expiry) > 2 * 60;
}

QString GraphOAuth::accessToken() const
{
    if (!mEnvToken.isEmpty()) {
        return mEnvToken;
    }
    return mFlow ? mFlow->token() : QString();
}

#include "moc_graphoauth.cpp"
