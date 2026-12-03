// SPDX-FileCopyrightText: 2026 Carl Schwan <carl@carlschwan.eu>
// SPDX-License-Identifier: LGPL-2.0-or-later

#include "davgroupwareconfigquick.h"

#include <KLocalizedString>
#include <QSet>
#include <QUrl>

using namespace Qt::StringLiterals;

DavEndpoint::DavEndpoint(QObject *parent)
    : QObject(parent)
{
}

DavGroupwareConfigQuick::DavGroupwareConfigQuick(const KSharedConfigPtr &config, const QString &identifier, QObject *parent)
    : AgentConfigurationQuickBase(config, identifier, parent)
    , mSettings(config, Settings::Option::NoOption)
{
}

QString DavGroupwareConfigQuick::displayName() const
{
    return mSettings.displayName();
}

void DavGroupwareConfigQuick::setDisplayName(const QString &value)
{
    mSettings.setDisplayName(value);
    validate();
}

QString DavGroupwareConfigQuick::username() const
{
    return mSettings.defaultUsername();
}

void DavGroupwareConfigQuick::setUsername(const QString &value)
{
    if (username() == value) {
        return;
    }
    mSettings.setDefaultUsername(value);
    Q_EMIT settingsChanged();
}

QString DavGroupwareConfigQuick::password() const
{
    return mPassword;
}

void DavGroupwareConfigQuick::setPassword(const QString &value)
{
    if (mPassword == value) {
        return;
    }
    mPassword = value;
    mPasswordChanged = true;
    Q_EMIT settingsChanged();
}

int DavGroupwareConfigQuick::refreshInterval() const
{
    return mSettings.refreshInterval();
}

void DavGroupwareConfigQuick::setRefreshInterval(int value)
{
    mSettings.setRefreshInterval(qBound(1, value, 1440));
    Q_EMIT settingsChanged();
}

bool DavGroupwareConfigQuick::readOnly() const
{
    return mSettings.readOnly();
}

void DavGroupwareConfigQuick::setReadOnly(bool value)
{
    mSettings.setReadOnly(value);
    Q_EMIT settingsChanged();
}

QQmlListProperty<DavEndpoint> DavGroupwareConfigQuick::endpoints()
{
    return QQmlListProperty<DavEndpoint>(this, &mEndpoints);
}

QString DavGroupwareConfigQuick::errorMessage() const
{
    return mErrorMessage;
}

DavEndpoint *DavGroupwareConfigQuick::createEndpoint()
{
    auto endpoint = new DavEndpoint(this);
    connect(endpoint, &DavEndpoint::changed, this, &DavGroupwareConfigQuick::validate);
    mEndpoints.append(endpoint);
    return endpoint;
}

DavEndpoint *DavGroupwareConfigQuick::addEndpoint()
{
    auto endpoint = createEndpoint();
    Q_EMIT endpointsChanged();
    validate();
    return endpoint;
}

void DavGroupwareConfigQuick::removeEndpoint(int index)
{
    if (index < 0 || index >= mEndpoints.size()) {
        return;
    }
    auto endpoint = mEndpoints.takeAt(index);
    Q_EMIT endpointsChanged();
    endpoint->deleteLater();
    validate();
}

void DavGroupwareConfigQuick::load()
{
    AgentConfigurationQuickBase::load();
    mSettings.load();
    const auto oldEndpoints = mEndpoints;
    mEndpoints.clear();
    mPassword = username().isEmpty() ? QString() : mSettings.defaultPassword();
    mPasswordChanged = false;
    for (const auto &serialized : mSettings.remoteUrls()) {
        const Settings::UrlConfiguration urlConfig(serialized);
        auto endpoint = createEndpoint();
        endpoint->url = urlConfig.mUrl;
        endpoint->protocol = static_cast<DavEndpoint::Protocol>(urlConfig.mProtocol);
        endpoint->useDefaultCredentials = urlConfig.mUser == u"$default$";
        if (!endpoint->useDefaultCredentials) {
            endpoint->username = urlConfig.mUser;
            endpoint->password = mSettings.configuredDavUrl(urlConfig.mProtocol, urlConfig.mUrl).url().password();
        }
        endpoint->originalUrl = QUrl(endpoint->url.trimmed()).toString();
        endpoint->originalProtocol = endpoint->protocol;
        endpoint->originalUsername = endpoint->username;
        endpoint->originalPassword = endpoint->password;
    }
    Q_EMIT endpointsChanged();
    qDeleteAll(oldEndpoints);
    validate();
}

bool DavGroupwareConfigQuick::save()
{
    validate();
    if (!mValid) {
        return false;
    }
    QStringList urls;
    urls.reserve(mEndpoints.size());
    for (const auto endpoint : std::as_const(mEndpoints)) {
        Settings::UrlConfiguration urlConfig;
        urlConfig.mUrl = QUrl(endpoint->url.trimmed()).toString();
        urlConfig.mProtocol = static_cast<KDAV::Protocol>(endpoint->protocol);
        urlConfig.mUser = endpoint->useDefaultCredentials ? u"$default$"_s : endpoint->username;
        urls.append(urlConfig.serialize());
        if (!endpoint->useDefaultCredentials
            && (urlConfig.mUrl != endpoint->originalUrl || endpoint->protocol != endpoint->originalProtocol || endpoint->username != endpoint->originalUsername
                || endpoint->password != endpoint->originalPassword)) {
            urlConfig.mPassword = endpoint->password;
            mSettings.newUrlConfiguration(new Settings::UrlConfiguration(urlConfig), Settings::StorePassword);
        }
    }
    mSettings.setRemoteUrls(urls);
    if (mPasswordChanged) {
        mSettings.setDefaultPassword(mPassword);
        mPasswordChanged = false;
    }
    return mSettings.save() && AgentConfigurationQuickBase::save();
}

void DavGroupwareConfigQuick::validate()
{
    mErrorMessage.clear();
    QSet<QString> urls;
    if (displayName().trimmed().isEmpty()) {
        mErrorMessage = i18nc("@info", "Enter a display name.");
    } else if (mEndpoints.isEmpty()) {
        mErrorMessage = i18nc("@info", "Add at least one DAV endpoint.");
    } else {
        for (const auto endpoint : std::as_const(mEndpoints)) {
            const QUrl url(endpoint->url.trimmed());
            if (!url.isValid() || url.host().isEmpty() || (url.scheme() != u"https" && url.scheme() != u"http") || !url.userInfo().isEmpty()
                || url.hasFragment()) {
                mErrorMessage = i18nc("@info", "Enter a valid HTTP or HTTPS endpoint URL without credentials or a fragment.");
                break;
            }
            if (!endpoint->useDefaultCredentials && (endpoint->username.contains(u'|') || endpoint->username == u"$default$")) {
                mErrorMessage = i18nc("@info", "Enter a valid endpoint username without '|'.");
                break;
            }
            if (endpoint->protocol != DavEndpoint::CalDav && endpoint->protocol != DavEndpoint::CardDav && endpoint->protocol != DavEndpoint::GroupDav) {
                mErrorMessage = i18nc("@info", "Select a DAV protocol.");
                break;
            }
            const auto key = QString::number(endpoint->protocol) + u'|' + url.toString();
            if (urls.contains(key)) {
                mErrorMessage = i18nc("@info", "Each endpoint URL can only be configured once per protocol.");
                break;
            }
            urls.insert(key);
        }
    }
    mValid = mErrorMessage.isEmpty();
    Q_EMIT settingsChanged();
    Q_EMIT enableOkButton(mValid);
}

AKONADI_AGENTCONFIG_QUICK_FACTORY(DavGroupwareConfigQuickFactory,
                                  "davgroupwareconfigquick.json",
                                  DavGroupwareConfigQuick,
                                  "org.kde.akonadi.davgroupwareconfig",
                                  "ConfigurationPage")

#include "davgroupwareconfigquick.moc"
#include "moc_davgroupwareconfigquick.cpp"
