// SPDX-FileCopyrightText: 2026 Carl Schwan <carl@carlschwan.eu>
// SPDX-License-Identifier: LGPL-2.0-or-later

#pragma once

#include "settings.h"

#include <Akonadi/AgentConfigurationQuickBase>
#include <QQmlListProperty>
#include <qqmlregistration.h>

class DavEndpoint : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created by the resource configuration plugin")
    Q_PROPERTY(QString url MEMBER url NOTIFY changed)
    Q_PROPERTY(Protocol protocol MEMBER protocol NOTIFY changed)
    Q_PROPERTY(bool useDefaultCredentials MEMBER useDefaultCredentials NOTIFY changed)
    Q_PROPERTY(QString username MEMBER username NOTIFY changed)
    Q_PROPERTY(QString password MEMBER password NOTIFY changed)
public:
    enum Protocol : int {
        CalDav = KDAV::CalDav,
        CardDav = KDAV::CardDav,
        GroupDav = KDAV::GroupDav,
    };
    Q_ENUM(Protocol)

    explicit DavEndpoint(QObject *parent);

    QString url;
    Protocol protocol = CalDav;
    bool useDefaultCredentials = true;
    QString username;
    QString password;
    QString originalUrl;
    Protocol originalProtocol = CalDav;
    QString originalUsername;
    QString originalPassword;

Q_SIGNALS:
    void changed();
};

class DavGroupwareConfigQuick : public Akonadi::AgentConfigurationQuickBase
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created by the resource configuration plugin")
    Q_PROPERTY(QString displayName READ displayName WRITE setDisplayName NOTIFY settingsChanged)
    Q_PROPERTY(QString username READ username WRITE setUsername NOTIFY settingsChanged)
    Q_PROPERTY(QString password READ password WRITE setPassword NOTIFY settingsChanged)
    Q_PROPERTY(int refreshInterval READ refreshInterval WRITE setRefreshInterval NOTIFY settingsChanged)
    Q_PROPERTY(bool readOnly READ readOnly WRITE setReadOnly NOTIFY settingsChanged)
    Q_PROPERTY(QQmlListProperty<DavEndpoint> endpoints READ endpoints NOTIFY endpointsChanged)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY settingsChanged)
public:
    DavGroupwareConfigQuick(const KSharedConfigPtr &config, const QString &identifier, QObject *parent);

    QString displayName() const;
    void setDisplayName(const QString &value);
    QString username() const;
    void setUsername(const QString &value);
    QString password() const;
    void setPassword(const QString &value);
    int refreshInterval() const;
    void setRefreshInterval(int value);
    bool readOnly() const;
    void setReadOnly(bool value);
    QQmlListProperty<DavEndpoint> endpoints();
    QString errorMessage() const;

    Q_INVOKABLE DavEndpoint *addEndpoint();
    Q_INVOKABLE void removeEndpoint(int index);
    void load() override;
    bool save() override;

Q_SIGNALS:
    void settingsChanged();
    void endpointsChanged();

private:
    void validate();
    DavEndpoint *createEndpoint();
    Settings mSettings;
    QList<DavEndpoint *> mEndpoints;
    QString mPassword;
    bool mPasswordChanged = false;
    QString mErrorMessage;
    bool mValid = false;
};
