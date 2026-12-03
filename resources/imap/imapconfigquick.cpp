// SPDX-FileCopyrightText: 2026 Carl Schwan <carl@carlschwan.eu>
// SPDX-License-Identifier: LGPL-2.0-or-later

#include "imapconfigquick.h"

#include <qt6keychain/keychain.h>

using Auth = MailTransport::Transport::EnumAuthenticationType;
using namespace Qt::Literals::StringLiterals;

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
    mPort = QString::number(port > 0 ? port : mEncryption == Tls ? 993 : 143);
    mUsername = mSettings.userName();
    mOAuth2 = mSettings.authentication() == Auth::XOAUTH2;
    mSettings.clearCachedPassword();
    mPassword.clear();
    mPasswordEdited = false;
    Q_EMIT settingsChanged();

    if (!mServer.isEmpty() && usesPassword()) {
        const auto job = mSettings.requestPassword();
        connect(job, &QKeychain::ReadPasswordJob::finished, this, [this, job] {
            if (job->error() == QKeychain::NoError && !mPasswordEdited) {
                mPassword = job->textData();
                Q_EMIT settingsChanged();
            }
        });
    }
}

bool ImapConfigQuick::save()
{
    if (!canSave()) {
        return false;
    }

    const auto server = mServer.trimmed();
    auto username = mUsername.trimmed();
    if (mOAuth2 && !username.contains(u'@') && server.endsWith(u".gmail.com", Qt::CaseInsensitive)) {
        username += u"@gmail.com";
    }

    mSettings.setImapServer(server);
    mSettings.setImapPort(mPort.toInt());
    if (mSettings.name().isEmpty()) {
        mSettings.setName(server);
    }
    const QString safety[] = {u"SSL"_s, u"STARTTLS"_s, u"None"_s};
    mSettings.setSafety(safety[mEncryption]);
    mSettings.setUserName(username);
    mSettings.setAuthentication(authentication());

    if (!mSettings.save()) {
        return false;
    }
    if (usesPassword() && mPasswordEdited && !mPassword.isEmpty()) {
        mSettings.setPassword(mPassword);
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
    if (mPort == (mEncryption == Tls ? u"993" : u"143")) {
        mPort = encryption == Tls ? u"993"_s : u"143"_s;
    }
    mEncryption = encryption;
    Q_EMIT settingsChanged();
}

int ImapConfigQuick::authentication() const
{
    if (mOAuth2) {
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

bool ImapConfigQuick::canSave() const
{
    const auto port = mPort.toInt();
    return !mServer.trimmed().isEmpty() && (authentication() == Auth::ANONYMOUS || !mUsername.trimmed().isEmpty()) && port > 0 && port <= 65535
        && (!needsPassword() || (mPasswordEdited && !mPassword.isEmpty()));
}

QString ImapConfigQuick::password() const
{
    return needsPassword() && !mPasswordEdited ? QString() : mPassword;
}

void ImapConfigQuick::setPassword(const QString &password)
{
    mPassword = password;
    mPasswordEdited = true;
    Q_EMIT settingsChanged();
}

AKONADI_AGENTCONFIG_QUICK_FACTORY(ImapConfigQuickFactory, "imapconfigquick.json", ImapConfigQuick, "org.kde.akonadi.imapconfig", "ConfigurationPage")

#include "imapconfigquick.moc"
#include "moc_imapconfigquick.cpp"
