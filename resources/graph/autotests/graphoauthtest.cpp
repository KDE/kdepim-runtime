/*
    SPDX-FileCopyrightText: 2026 Malte Zilinski <malte@zilinski.eu>
    SPDX-License-Identifier: LGPL-2.0-or-later

    Unit tests for what a failed token request means: try again later, or ask the
    user to sign in. Neither a dead refresh token nor an unreadable keychain may open
    the browser by itself.
*/

#include "graphclient/auth/graphoauth.h"

#include <QDesktopServices>
#include <QSignalSpy>
#include <QTest>
#include <QUrl>

using Failure = GraphOAuth::Failure;
using Error = QAbstractOAuth::Error;

class GraphOAuthTest : public QObject
{
    Q_OBJECT
public Q_SLOTS:
    // Stands in for the web browser, see initTestCase().
    void openBrowser(const QUrl &url)
    {
        mOpenedUrls.append(url);
    }

private Q_SLOTS:
    void initTestCase()
    {
        QDesktopServices::setUrlHandler(QStringLiteral("https"), this, "openBrowser");
    }

    void cleanupTestCase()
    {
        QDesktopServices::unsetUrlHandler(QStringLiteral("https"));
    }

    void init()
    {
        mOpenedUrls.clear();
    }

    void shouldClassifyFailure_data()
    {
        QTest::addColumn<Error>("error");
        QTest::addColumn<int>("httpStatus");
        QTest::addColumn<QString>("serverError");
        QTest::addColumn<bool>("interactive");
        QTest::addColumn<Failure>("failure");

        // Silent refresh: a missing network or a service outage leaves the account alone.
        QTest::newRow("no network") << Error::NetworkError << 0 << QString() << false << Failure::Unreachable;
        QTest::newRow("service down") << Error::ServerError << 503 << QString() << false << Failure::Unreachable;
        QTest::newRow("throttled") << Error::ServerError << 429 << QString() << false << Failure::Unreachable;
        QTest::newRow("temporarily unavailable") << Error::ServerError << 400 << QStringLiteral("temporarily_unavailable") << false << Failure::Unreachable;
        QTest::newRow("server error") << Error::ServerError << 0 << QStringLiteral("server_error") << false << Failure::Unreachable;
        // Silent refresh: the refresh token is dead; the user decides when to sign in.
        QTest::newRow("revoked") << Error::ServerError << 400 << QStringLiteral("invalid_grant") << false << Failure::SignInRequired;
        QTest::newRow("revoked, status unknown") << Error::ServerError << 0 << QStringLiteral("invalid_grant") << false << Failure::SignInRequired;
        QTest::newRow("HTTP 400 without OAuth error") << Error::ServerError << 400 << QString() << false << Failure::SignInRequired;
        QTest::newRow("no token in answer") << Error::OAuthTokenNotFoundError << 200 << QString() << false << Failure::SignInRequired;
        // The browser sign-in itself: whatever went wrong, it failed.
        QTest::newRow("interactive, no network") << Error::NetworkError << 0 << QString() << true << Failure::Failed;
        QTest::newRow("interactive, denied") << Error::ServerError << 400 << QStringLiteral("access_denied") << true << Failure::Failed;
    }

    void shouldClassifyFailure()
    {
        QFETCH(Error, error);
        QFETCH(int, httpStatus);
        QFETCH(QString, serverError);
        QFETCH(bool, interactive);
        QFETCH(Failure, failure);

        QCOMPARE(GraphOAuth::classifyFailure(error, httpStatus, serverError, interactive), failure);
    }

    void shouldPreventDeferredBrowserLaunch()
    {
        GraphOAuth auth(QString(), QStringLiteral("client-id"), QStringLiteral("graphoauthtest"));
        QSignalSpy failedSpy(&auth, &GraphOAuth::failed);
        auth.setUpFlow();
        auth.preventBrowserLaunch();
        auth.onRefreshTokenRead(QKeychain::EntryNotFound, QString(), true);
        QCOMPARE(mOpenedUrls.size(), 0);
        QCOMPARE(failedSpy.size(), 1);
    }

    void shouldOpenBrowserOnlyWithoutStoredToken_data()
    {
        QTest::addColumn<QKeychain::Error>("error");
        QTest::addColumn<bool>("mayOpenBrowser");
        QTest::addColumn<bool>("opensBrowser");

        // First set-up. Also shows that the test notices a browser being opened.
        QTest::newRow("no entry") << QKeychain::EntryNotFound << true << true;
        // After a restart while the user still has to sign in.
        QTest::newRow("no entry, sign-in pending") << QKeychain::EntryNotFound << false << false;
        QTest::newRow("empty entry") << QKeychain::NoError << true << true;
        QTest::newRow("empty entry, sign-in pending") << QKeychain::NoError << false << false;
        // There may well be a token, it just cannot be read now.
        QTest::newRow("access denied") << QKeychain::AccessDenied << true << false;
        QTest::newRow("access denied by user") << QKeychain::AccessDeniedByUser << true << false;
        QTest::newRow("no backend") << QKeychain::NoBackendAvailable << true << false;
        QTest::newRow("other error") << QKeychain::OtherError << true << false;
    }

    void shouldOpenBrowserOnlyWithoutStoredToken()
    {
        QFETCH(QKeychain::Error, error);
        QFETCH(bool, mayOpenBrowser);
        QFETCH(bool, opensBrowser);

        GraphOAuth auth(QString(), QStringLiteral("client-id"), QStringLiteral("graphoauthtest"));
        QSignalSpy failedSpy(&auth, &GraphOAuth::failed);
        auth.setUpFlow();
        auth.onRefreshTokenRead(error, QString(), mayOpenBrowser);

        QCOMPARE(mOpenedUrls.size(), opensBrowser ? 1 : 0);
        QCOMPARE(failedSpy.size(), opensBrowser ? 0 : 1);
        if (opensBrowser) {
            QCOMPARE(mOpenedUrls.constFirst().host(), QStringLiteral("login.microsoftonline.com"));
        }
    }

private:
    QList<QUrl> mOpenedUrls;
};

QTEST_GUILESS_MAIN(GraphOAuthTest)

#include "graphoauthtest.moc"
