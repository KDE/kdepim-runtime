// SPDX-FileCopyrightText: 2026 Carl Schwan <carl@carlschwan.eu>
// SPDX-License-Identifier: LGPL-2.0-or-later

#pragma once

#include "settings.h"

#include <Akonadi/AgentConfigurationQuickBase>
#include <MailTransport/OutlookOAuthTokenRequester>
#include <qqmlregistration.h>

#include <QPointer>

#include <memory>
#include <optional>

namespace KGAPI2
{
class AccountPromise;
}

class ImapConfigQuick : public Akonadi::AgentConfigurationQuickBase
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created by the agent configuration factory")
    Q_PROPERTY(AccountType accountType READ accountType WRITE setAccountType NOTIFY settingsChanged)
    Q_PROPERTY(QString server MEMBER mServer NOTIFY settingsChanged)
    Q_PROPERTY(int port MEMBER mPort NOTIFY settingsChanged)
    Q_PROPERTY(Encryption encryption READ encryption WRITE setEncryption NOTIFY settingsChanged)
    Q_PROPERTY(QString username READ username WRITE setUsername NOTIFY settingsChanged)
    Q_PROPERTY(bool oauth2 READ oauth2 WRITE setOAuth2 NOTIFY settingsChanged)
    Q_PROPERTY(QString signedInAccount READ signedInAccount NOTIFY settingsChanged)
    Q_PROPERTY(bool usesPassword READ usesPassword NOTIFY settingsChanged)
    Q_PROPERTY(bool needsPassword READ needsPassword NOTIFY settingsChanged)
    Q_PROPERTY(QString password READ password WRITE setPassword NOTIFY settingsChanged)
    Q_PROPERTY(bool canChooseOAuth2 READ canChooseOAuth2 NOTIFY settingsChanged)
    Q_PROPERTY(bool sieveSupport MEMBER mSieveSupport NOTIFY settingsChanged)
    Q_PROPERTY(bool sieveReuseConfig MEMBER mSieveReuseConfig NOTIFY settingsChanged)
    Q_PROPERTY(int sievePort MEMBER mSievePort NOTIFY settingsChanged)
    Q_PROPERTY(QString sieveServer MEMBER mSieveServer NOTIFY settingsChanged)
    Q_PROPERTY(SieveLogin sieveLogin MEMBER mSieveLogin NOTIFY settingsChanged)
    Q_PROPERTY(QString sieveUsername MEMBER mSieveUsername NOTIFY settingsChanged)
    Q_PROPERTY(QString sievePassword READ sievePassword WRITE setSievePassword NOTIFY settingsChanged)
    Q_PROPERTY(bool requiresCacheReset READ requiresCacheReset NOTIFY settingsChanged)
    Q_PROPERTY(bool signingIn READ signingIn NOTIFY settingsChanged)
    Q_PROPERTY(bool saving READ saving NOTIFY settingsChanged)
    Q_PROPERTY(QString saveError READ saveError NOTIFY settingsChanged)

public:
    enum AccountType {
        Gmail,
        Microsoft,
        Other,
    };
    Q_ENUM(AccountType)

    enum Encryption {
        Tls,
        StartTls,
        None,
    };
    Q_ENUM(Encryption)

    enum SieveLogin {
        ImapLogin,
        CustomLogin,
        AnonymousLogin,
    };
    Q_ENUM(SieveLogin)

    ImapConfigQuick(const KSharedConfigPtr &config, const QString &identifier, QObject *parent);
    ~ImapConfigQuick() override;

    void load() override;
    [[nodiscard]] bool save() override;

    [[nodiscard]] AccountType accountType() const;
    void setAccountType(AccountType type);
    [[nodiscard]] QString username() const;
    void setUsername(const QString &username);
    /// Selects the provider of the entered address, unless the user already chose an account type
    Q_INVOKABLE void detectAccountType();
    [[nodiscard]] Encryption encryption() const;
    void setEncryption(Encryption encryption);
    [[nodiscard]] bool oauth2() const;
    void setOAuth2(bool enabled);
    [[nodiscard]] bool usesPassword() const;
    [[nodiscard]] bool needsPassword() const;
    [[nodiscard]] bool canChooseOAuth2() const;
    [[nodiscard]] bool requiresCacheReset() const;
    [[nodiscard]] bool signingIn() const;
    /// The account used with OAuth2, empty when the user needs to sign in
    [[nodiscard]] QString signedInAccount() const;
    Q_INVOKABLE void signIn();
    Q_INVOKABLE void cancelSignIn();
    [[nodiscard]] bool saving() const;
    [[nodiscard]] QString saveError() const;
    [[nodiscard]] QString password() const;
    void setPassword(const QString &password);
    [[nodiscard]] QString sievePassword() const;
    void setSievePassword(const QString &password);

Q_SIGNALS:
    void settingsChanged();
    void credentialsStored();

private:
    void loadServerSettings();
    [[nodiscard]] bool canSave() const;
    [[nodiscard]] bool usesSievePassword() const;
    [[nodiscard]] bool needsSignIn() const;
    void signInWithGoogle();
    void signInWithMicrosoft();
    void signInFinished(const QString &error);
    void storeCredentials(QKeychain::WritePasswordJob *job, bool &stored);
    [[nodiscard]] int authentication() const;
    [[nodiscard]] QString normalizedUsername() const;

    Settings mSettings;
    AccountType mAccountType = Other;
    bool mAccountTypeChosen = false;
    QString mServer;
    int mPort = 993;
    Encryption mEncryption = Tls;
    QString mUsername;
    std::optional<bool> mOAuth2Override;
    QString mPassword;
    bool mPasswordStored = false;
    bool mSieveSupport = false;
    bool mSieveReuseConfig = true;
    int mSievePort = 4190;
    QString mSieveServer;
    SieveLogin mSieveLogin = ImapLogin;
    QString mSieveUsername;
    QString mSievePassword;
    bool mSievePasswordStored = false;
    QPointer<KGAPI2::AccountPromise> mGooglePromise;
    std::unique_ptr<MailTransport::OutlookOAuthTokenRequester> mOutlookRequester;
    std::optional<MailTransport::TokenResult> mOutlookToken;
    bool mOutlookTokenStored = false;
    bool mSigningIn = false;
    QString mSignedInServer;
    QString mSignedInUsername;
    bool mSaving = false;
    QString mSaveError;
};
