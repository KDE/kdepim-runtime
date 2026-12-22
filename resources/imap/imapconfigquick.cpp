// SPDX-FileCopyrightText: 2026 Carl Schwan <carl@carlschwan.eu>
// SPDX-License-Identifier: LGPL-2.0-or-later

#include "imapconfigquick.h"
#include "oauthprovider.h"

#include <KLocalizedString>

#include <qt6keychain/keychain.h>

using Auth = MailTransport::Transport::EnumAuthenticationType;
using namespace Qt::Literals::StringLiterals;

namespace
{
// Same order as ImapConfigQuick::SieveLogin
constexpr QLatin1StringView sieveLogins[] = {"ImapUserPassword"_L1, "CustomUserPassword"_L1, "NoAuthentification"_L1};
}

ImapConfigQuick::ImapConfigQuick(const KSharedConfigPtr &config, const QString &identifier, QObject *parent)
    : AgentConfigurationQuickBase(config, identifier, parent)
    , mSettings(config, Settings::Option::NoOption)
{
    connect(this, &ImapConfigQuick::settingsChanged, this, [this] {
        Q_EMIT enableOkButton(canSave());
    });
}

void ImapConfigQuick::load()
{
    AgentConfigurationQuickBase::load();
    mSettings.load();
    mServer = mSettings.imapServer();
    const auto safety = mSettings.safety();
    mEncryption = safety == u"SSL" ? Tls : safety == u"STARTTLS" ? StartTls : None;
    const auto port = mSettings.imapPort();
    mPort = port > 0 && port <= 65535 ? port : (mEncryption == Tls ? 993 : 143);
    mUsername = mSettings.userName();
    mOAuth2Override.reset();
    mPassword.clear();
    mPasswordStored = false;
    mSieveSupport = mSettings.sieveSupport();
    mSieveReuseConfig = mSettings.sieveReuseConfig();
    mSievePort = mSettings.sievePort();
    mSieveServer = mSettings.sieveAlternateUrl();
    const auto login = mSettings.sieveCustomAuthentification();
    mSieveLogin = login == sieveLogins[CustomLogin] ? CustomLogin : login == sieveLogins[AnonymousLogin] ? AnonymousLogin : ImapLogin;
    mSieveUsername = mSettings.sieveCustomUsername();
    mSievePassword.clear();
    mSievePasswordStored = false;
    mSaveError.clear();
    Q_EMIT settingsChanged();
}

void ImapConfigQuick::storePassword(QKeychain::WritePasswordJob *job, bool &stored)
{
    connect(job, &QKeychain::WritePasswordJob::finished, this, [this, job, &stored] {
        mSaving = false;
        stored = job->error() == QKeychain::NoError;
        if (!stored) {
            mSaveError = i18nc("@info", "Could not save the password in the system keychain: %1", job->errorString());
        }
        Q_EMIT settingsChanged();
        if (stored) {
            Q_EMIT passwordStored();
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
    if (usesPassword() && !mPassword.isEmpty() && !mPasswordStored) {
        storePassword(mSettings.createPasswordWriteJob(mPassword, this), mPasswordStored);
        return false;
    }
    if (usesSievePassword() && !mSievePassword.isEmpty() && !mSievePasswordStored) {
        storePassword(mSettings.createSievePasswordWriteJob(mSievePassword, this), mSievePasswordStored);
        return false;
    }

    const auto server = mServer.trimmed();
    const auto username = normalizedUsername();
    mSettings.setImapServer(server);
    mSettings.setImapPort(mPort);
    if (mSettings.name().isEmpty()) {
        mSettings.setName(server);
    }
    const QString safety[] = {u"SSL"_s, u"STARTTLS"_s, u"None"_s};
    mSettings.setSafety(safety[mEncryption]);
    mSettings.setUserName(username);
    mSettings.setAuthentication(authentication());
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
    return !mSaving && !mServer.trimmed().isEmpty() && (authentication() == Auth::ANONYMOUS || !mUsername.trimmed().isEmpty()) && mPort > 0 && mPort <= 65535
        && (!needsPassword() || !mPassword.isEmpty())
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
