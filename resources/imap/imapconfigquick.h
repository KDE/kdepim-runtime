// SPDX-FileCopyrightText: 2026 Carl Schwan <carl@carlschwan.eu>
// SPDX-License-Identifier: LGPL-2.0-or-later

#pragma once

#include "settings.h"

#include <Akonadi/AgentConfigurationQuickBase>
#include <qqmlregistration.h>

class ImapConfigQuick : public Akonadi::AgentConfigurationQuickBase
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created by the agent configuration factory")
    Q_PROPERTY(QString server MEMBER mServer NOTIFY settingsChanged)
    Q_PROPERTY(QString port MEMBER mPort NOTIFY settingsChanged)
    Q_PROPERTY(Encryption encryption READ encryption WRITE setEncryption NOTIFY settingsChanged)
    Q_PROPERTY(QString username MEMBER mUsername NOTIFY settingsChanged)
    Q_PROPERTY(bool oauth2 MEMBER mOAuth2 NOTIFY settingsChanged)
    Q_PROPERTY(bool usesPassword READ usesPassword NOTIFY settingsChanged)
    Q_PROPERTY(bool needsPassword READ needsPassword NOTIFY settingsChanged)
    Q_PROPERTY(QString password READ password WRITE setPassword NOTIFY settingsChanged)

public:
    enum Encryption {
        Tls,
        StartTls,
        None,
    };
    Q_ENUM(Encryption)

    ImapConfigQuick(const KSharedConfigPtr &config, const QString &identifier, QObject *parent);

    void load() override;
    bool save() override;

    Encryption encryption() const;
    void setEncryption(Encryption encryption);
    bool usesPassword() const;
    bool needsPassword() const;
    QString password() const;
    void setPassword(const QString &password);

Q_SIGNALS:
    void settingsChanged();

private:
    bool canSave() const;
    int authentication() const;

    Settings mSettings;
    QString mServer;
    QString mPort;
    Encryption mEncryption = Tls;
    QString mUsername;
    bool mOAuth2 = false;
    QString mPassword;
    bool mPasswordEdited = false;
};
