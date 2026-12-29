// SPDX-FileCopyrightText: 2026 Carl Schwan <carl@carlschwan.eu>
// SPDX-License-Identifier: LGPL-2.0-or-later

#include "imapconfigquick.h"
#include "oauthclients.h"
#include "oauthprovider.h"

#include <KGAPI/Account>
#include <KGAPI/AccountManager>
#include <KLocalizedString>

#include <QRegularExpression>

#include <qt6keychain/keychain.h>

using Auth = MailTransport::Transport::EnumAuthenticationType;
using namespace Qt::Literals::StringLiterals;

namespace
{
// Same order as ImapConfigQuick::SieveLogin
constexpr QLatin1StringView sieveLogins[] = {"ImapUserPassword"_L1, "CustomUserPassword"_L1, "NoAuthentification"_L1};

ImapConfigQuick::AccountType accountTypeForServer(QStringView server)
{
    switch (imapOAuthProvider(server.trimmed())) {
    case ImapOAuthProvider::Gmail:
        return ImapConfigQuick::Gmail;
    case ImapOAuthProvider::Outlook:
        return ImapConfigQuick::Microsoft;
    case ImapOAuthProvider::None:
        break;
    }
    return ImapConfigQuick::Other;
}

ImapConfigQuick::AccountType accountTypeForAddress(const QString &address)
{
    static const QRegularExpression gmail(u"@(gmail|googlemail)\\.com$"_s, QRegularExpression::CaseInsensitiveOption);
    // Includes regional domains like outlook.fr, hotmail.co.uk and live.com.au
    static const QRegularExpression microsoft(u"@(outlook|hotmail|live|msn)\\.(com|[a-z]{2}|com?\\.[a-z]{2})$"_s, QRegularExpression::CaseInsensitiveOption);

    const auto trimmed = address.trimmed();
    if (gmail.match(trimmed).hasMatch()) {
        return ImapConfigQuick::Gmail;
    }
    if (microsoft.match(trimmed).hasMatch()) {
        return ImapConfigQuick::Microsoft;
    }
    return ImapConfigQuick::Other;
}
}

ImapConfigQuick::ImapConfigQuick(const KSharedConfigPtr &config, const QString &identifier, QObject *parent)
    : AgentConfigurationQuickBase(config, identifier, parent)
    , mSettings(config, Settings::Option::NoOption)
{
    connect(this, &ImapConfigQuick::settingsChanged, this, [this] {
        Q_EMIT enableOkButton(canSave());
    });
}

ImapConfigQuick::~ImapConfigQuick()
{
    if (mGooglePromise) {
        mGooglePromise->disconnect(this);
        mGooglePromise->cancel();
    }
}

void ImapConfigQuick::load()
{
    AgentConfigurationQuickBase::load();
    mSettings.load();
    loadServerSettings();
    // Keep the server settings visible when they differ from the provider defaults
    mAccountType = mEncryption == Tls && mPort == 993 && !mSieveSupport ? accountTypeForServer(mServer) : Other;
    mUsername = mSettings.userName();
    mAccountTypeChosen = mAccountType != Other;
    mOAuth2Override.reset();
    mPassword.clear();
    mPasswordStored = false;
    mSieveReuseConfig = mSettings.sieveReuseConfig();
    mSievePort = mSettings.sievePort();
    mSieveServer = mSettings.sieveAlternateUrl();
    const auto login = mSettings.sieveCustomAuthentification();
    mSieveLogin = login == sieveLogins[CustomLogin] ? CustomLogin : login == sieveLogins[AnonymousLogin] ? AnonymousLogin : ImapLogin;
    mSieveUsername = mSettings.sieveCustomUsername();
    mSievePassword.clear();
    mSievePasswordStored = false;
    mSaveError.clear();
    mSignedInServer.clear();
    mSignedInUsername.clear();
    mOutlookToken.reset();
    mOutlookTokenStored = false;
    Q_EMIT settingsChanged();
}

void ImapConfigQuick::loadServerSettings()
{
    mServer = mSettings.imapServer();
    const auto safety = mSettings.safety();
    mEncryption = safety == u"SSL" ? Tls : safety == u"STARTTLS" ? StartTls : None;
    const auto port = mSettings.imapPort();
    mPort = port > 0 && port <= 65535 ? port : (mEncryption == Tls ? 993 : 143);
    mSieveSupport = mSettings.sieveSupport();
}

void ImapConfigQuick::storeCredentials(QKeychain::WritePasswordJob *job, bool &stored)
{
    connect(job, &QKeychain::WritePasswordJob::finished, this, [this, job, &stored] {
        mSaving = false;
        stored = job->error() == QKeychain::NoError;
        if (!stored) {
            mSaveError = i18nc("@info", "Could not save the account credentials in the system keychain: %1", job->errorString());
        }
        Q_EMIT settingsChanged();
        if (stored) {
            Q_EMIT credentialsStored();
        }
    });
    mSaving = true;
    Q_EMIT settingsChanged();
    job->start();
}

bool ImapConfigQuick::save()
{
    if (!canSave()) {
        return false;
    }

    mSaveError.clear();
    if (mOutlookToken && !mOutlookTokenStored && mServer.trimmed() == mSignedInServer && normalizedUsername() == mSignedInUsername) {
        storeCredentials(OutlookOAuth::createTokenWriteJob(mSettings.config()->name(), *mOutlookToken, this), mOutlookTokenStored);
        return false;
    }
    if (usesPassword() && !mPassword.isEmpty() && !mPasswordStored) {
        storeCredentials(mSettings.createPasswordWriteJob(mPassword, this), mPasswordStored);
        return false;
    }
    if (usesSievePassword() && !mSievePassword.isEmpty() && !mSievePasswordStored) {
        storeCredentials(mSettings.createSievePasswordWriteJob(mSievePassword, this), mSievePasswordStored);
        return false;
    }

    const auto server = mServer.trimmed();
    const auto username = normalizedUsername();
    // Depends on the previously saved settings
    const auto newAuthentication = authentication();
    if (mSettings.name().isEmpty() || (mSettings.imapServer().isEmpty() && mSettings.name() == Settings::defaultName())) {
        mSettings.setName(mAccountType == Other ? server : username);
    }
    mSettings.setImapServer(server);
    mSettings.setImapPort(mPort);
    const QString safety[] = {u"SSL"_s, u"STARTTLS"_s, u"None"_s};
    mSettings.setSafety(safety[mEncryption]);
    mSettings.setUserName(username);
    mSettings.setAuthentication(newAuthentication);
    mSettings.setSieveSupport(mSieveSupport);
    mSettings.setSieveReuseConfig(mSieveReuseConfig);
    mSettings.setSievePort(mSievePort);
    mSettings.setSieveAlternateUrl(mSieveServer.trimmed());
    mSettings.setSieveCustomAuthentification(sieveLogins[mSieveLogin]);
    mSettings.setSieveCustomUsername(mSieveUsername.trimmed());

    if (!mSettings.save()) {
        mSaveError = i18nc("@info", "Could not save the IMAP account settings.");
        Q_EMIT settingsChanged();
        return false;
    }
    return AgentConfigurationQuickBase::save();
}

ImapConfigQuick::AccountType ImapConfigQuick::accountType() const
{
    return mAccountType;
}

void ImapConfigQuick::setAccountType(AccountType type)
{
    if (type < Gmail || type > Other || mAccountType == type) {
        return;
    }
    mAccountTypeChosen = true;
    mAccountType = type;
    loadServerSettings();
    if (type != Other) {
        // Changing between host names of the same provider would needlessly reset the cache
        if (accountTypeForServer(mServer) != type) {
            mServer = type == Gmail ? u"imap.gmail.com"_s : u"outlook.office365.com"_s;
        }
        mEncryption = Tls;
        mPort = 993;
        mSieveSupport = false;
    }
    Q_EMIT settingsChanged();
}

QString ImapConfigQuick::username() const
{
    return mUsername;
}

void ImapConfigQuick::setUsername(const QString &username)
{
    mUsername = username;
    Q_EMIT settingsChanged();
}

void ImapConfigQuick::detectAccountType()
{
    if (!mAccountTypeChosen && mServer.trimmed().isEmpty()) {
        setAccountType(accountTypeForAddress(mUsername));
    }
}

ImapConfigQuick::Encryption ImapConfigQuick::encryption() const
{
    return mEncryption;
}

void ImapConfigQuick::setEncryption(Encryption encryption)
{
    if (encryption < Tls || encryption > None || mEncryption == encryption) {
        return;
    }
    if (mPort == (mEncryption == Tls ? 993 : 143)) {
        mPort = encryption == Tls ? 993 : 143;
    }
    mEncryption = encryption;
    Q_EMIT settingsChanged();
}

bool ImapConfigQuick::oauth2() const
{
    const auto provider = imapOAuthProvider(QStringView(mServer).trimmed());
    if (provider != ImapOAuthProvider::Gmail) {
        return provider == ImapOAuthProvider::Outlook;
    }

    const bool defaultOAuth2 = imapOAuthProvider(mSettings.imapServer()) != ImapOAuthProvider::Gmail || mSettings.authentication() == Auth::XOAUTH2;
    return mOAuth2Override.value_or(defaultOAuth2);
}

void ImapConfigQuick::setOAuth2(bool enabled)
{
    if (!canChooseOAuth2()) {
        return;
    }
    mOAuth2Override = enabled;
    Q_EMIT settingsChanged();
}

int ImapConfigQuick::authentication() const
{
    if (oauth2()) {
        return Auth::XOAUTH2;
    }
    return mSettings.authentication() == Auth::XOAUTH2 ? Auth::PLAIN : mSettings.authentication();
}

bool ImapConfigQuick::usesPassword() const
{
    const auto mode = authentication();
    return mode != Auth::XOAUTH2 && mode != Auth::GSSAPI && mode != Auth::ANONYMOUS;
}

bool ImapConfigQuick::needsPassword() const
{
    const auto savedAuth = mSettings.authentication();
    return usesPassword()
        && (mServer.trimmed() != mSettings.imapServer() || mUsername.trimmed() != mSettings.userName() || savedAuth == Auth::XOAUTH2
            || savedAuth == Auth::GSSAPI || savedAuth == Auth::ANONYMOUS);
}

bool ImapConfigQuick::canChooseOAuth2() const
{
    return imapOAuthProvider(QStringView(mServer).trimmed()) == ImapOAuthProvider::Gmail;
}

bool ImapConfigQuick::requiresCacheReset() const
{
    return (!mSettings.imapServer().isEmpty() && mServer.trimmed() != mSettings.imapServer())
        || (!mSettings.userName().isEmpty() && normalizedUsername() != mSettings.userName());
}

bool ImapConfigQuick::needsSignIn() const
{
    const auto server = mServer.trimmed();
    const auto username = normalizedUsername();
    if (!oauth2() || (server == mSignedInServer && username == mSignedInUsername)) {
        return false;
    }
    return mSettings.authentication() != Auth::XOAUTH2 || imapOAuthProvider(server) != imapOAuthProvider(mSettings.imapServer())
        || username != mSettings.userName();
}

QString ImapConfigQuick::signedInAccount() const
{
    return oauth2() && !needsSignIn() ? normalizedUsername() : QString();
}

// The browser has to be opened from here, and not from the resource, to be able to get the focus on Wayland
void ImapConfigQuick::signIn()
{
    if (!oauth2() || mSigningIn || mSaving) {
        return;
    }
    mSaveError.clear();
    mSigningIn = true;
    Q_EMIT settingsChanged();
    if (canChooseOAuth2()) {
        signInWithGoogle();
    } else {
        signInWithMicrosoft();
    }
}

void ImapConfigQuick::signInWithGoogle()
{
    // Without an account name, stored tokens are ignored and the account is chosen in the browser
    mGooglePromise = KGAPI2::AccountManager::instance()->getAccount(GmailOAuth::apiKey, GmailOAuth::apiSecret, {}, {KGAPI2::Account::mailScopeUrl()});
    connect(mGooglePromise, &KGAPI2::AccountPromise::finished, this, [this](KGAPI2::AccountPromise *promise) {
        mGooglePromise = nullptr;
        if (promise->hasError() || !promise->account() || promise->account()->accountName().isEmpty()) {
            signInFinished(promise->hasError() ? promise->errorText() : i18nc("@info", "No account was returned."));
            return;
        }
        mOutlookToken.reset();
        // The resource looks up the account by this exact name
        mUsername = promise->account()->accountName();
        signInFinished({});
    });
}

void ImapConfigQuick::signInWithMicrosoft()
{
    mOutlookRequester = std::make_unique<MailTransport::OutlookOAuthTokenRequester>(OutlookOAuth::clientId, OutlookOAuth::tenantId, OutlookOAuth::scopes());
    connect(mOutlookRequester.get(), &MailTransport::OutlookOAuthTokenRequester::finished, this, [this](const MailTransport::TokenResult &result) {
        mOutlookRequester.release()->deleteLater();
        if (result.hasError()) {
            signInFinished(result.errorText().isEmpty() ? i18nc("@info", "Unknown error") : result.errorText());
            return;
        }
        mOutlookToken = result;
        mOutlookTokenStored = false;
        signInFinished({});
    });
    mOutlookRequester->requestToken(normalizedUsername());
}

void ImapConfigQuick::signInFinished(const QString &error)
{
    mSigningIn = false;
    if (error.isNull()) {
        mSignedInServer = mServer.trimmed();
        mSignedInUsername = normalizedUsername();
    } else {
        mSaveError = i18nc("@info", "Could not sign in: %1", error);
    }
    Q_EMIT settingsChanged();
}

void ImapConfigQuick::cancelSignIn()
{
    if (!mSigningIn) {
        return;
    }
    if (mGooglePromise) {
        mGooglePromise->disconnect(this);
        mGooglePromise->cancel();
    }
    mOutlookRequester.reset();
    mSigningIn = false;
    Q_EMIT settingsChanged();
}

bool ImapConfigQuick::signingIn() const
{
    return mSigningIn;
}

bool ImapConfigQuick::saving() const
{
    return mSaving;
}

QString ImapConfigQuick::saveError() const
{
    return mSaveError;
}

QString ImapConfigQuick::normalizedUsername() const
{
    auto username = mUsername.trimmed();
    if (oauth2() && !username.contains(u'@') && QStringView(mServer).trimmed().endsWith(u".gmail.com", Qt::CaseInsensitive)) {
        username += u"@gmail.com";
    }
    return username;
}

bool ImapConfigQuick::canSave() const
{
    return !mSaving && !mSigningIn && !needsSignIn() && !mServer.trimmed().isEmpty() && (authentication() == Auth::ANONYMOUS || !mUsername.trimmed().isEmpty())
        && mPort > 0 && mPort <= 65535 && (!needsPassword() || !mPassword.isEmpty())
        && (!mSieveSupport || mSieveReuseConfig || (!mSieveServer.trimmed().isEmpty() && (mSieveLogin != CustomLogin || !mSieveUsername.trimmed().isEmpty())));
}

bool ImapConfigQuick::usesSievePassword() const
{
    return mSieveSupport && !mSieveReuseConfig && mSieveLogin == CustomLogin;
}

QString ImapConfigQuick::sievePassword() const
{
    return mSievePassword;
}

void ImapConfigQuick::setSievePassword(const QString &password)
{
    mSievePassword = password;
    mSievePasswordStored = false;
    Q_EMIT settingsChanged();
}

QString ImapConfigQuick::password() const
{
    return mPassword;
}

void ImapConfigQuick::setPassword(const QString &password)
{
    mPassword = password;
    mPasswordStored = false;
    Q_EMIT settingsChanged();
}

AKONADI_AGENTCONFIG_QUICK_FACTORY(ImapConfigQuickFactory, "imapconfigquick.json", ImapConfigQuick, "org.kde.akonadi.imapconfig", "ConfigurationPage")

#include "imapconfigquick.moc"
#include "moc_imapconfigquick.cpp"
