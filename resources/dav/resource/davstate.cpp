/*
    SPDX-FileCopyrightText: 2026 Dominique Michel <dominique.michel@enioka.com>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "davstate.h"

#include <KConfigGroup>
#include <QUrl>
#include <kconfig_version.h>

using namespace Qt::Literals;

constexpr auto DAV_PUSH_GROUP = "DavPush"_L1;

DavState::DavState(const KSharedConfigPtr &config)
    : mConfig(config)
{
}

QString DavState::getToken() const
{
    auto state = KConfigGroup(mConfig, DAV_PUSH_GROUP);
    if (state.hasKey(u"token"_s)) {
        return state.readEntry(u"token"_s, QString());
    }
    return QString();
}

void DavState::setToken(const QString &token)
{
    auto state = KConfigGroup(mConfig, DAV_PUSH_GROUP);
    state.writeEntry(u"token"_s, token);
#if KCONFIG_VERSION >= QT_VERSION_CHECK(6, 33, 0)
    state.syncNow();
#else
    state.sync();
#endif
}

void DavState::clearToken()
{
    auto state = KConfigGroup(mConfig, DAV_PUSH_GROUP);
    state.deleteEntry(u"token"_s);
#if KCONFIG_VERSION >= QT_VERSION_CHECK(6, 33, 0)
    state.syncNow();
#else
    state.sync();
#endif
}

QUrl DavState::getSubscriptionUrl() const
{
    auto state = KConfigGroup(mConfig, DAV_PUSH_GROUP);
    if (state.hasKey(u"subscriptionUrl"_s)) {
        return state.readEntry(u"subscriptionUrl"_s, QUrl());
    }
    return QUrl();
}

void DavState::setSubscriptionUrl(const QString &subscriptionUrl)
{
    auto state = KConfigGroup(mConfig, DAV_PUSH_GROUP);
    state.writeEntry(u"subscriptionUrl"_s, subscriptionUrl);
#if KCONFIG_VERSION >= QT_VERSION_CHECK(6, 33, 0)
    state.syncNow();
#else
    state.sync();
#endif
}

void DavState::clearSubscriptionUrl()
{
    auto state = KConfigGroup(mConfig, DAV_PUSH_GROUP);
    state.deleteEntry(u"subscriptionUrl"_s);
#if KCONFIG_VERSION >= QT_VERSION_CHECK(6, 33, 0)
    state.syncNow();
#else
    state.sync();
#endif
}

QByteArray DavState::getVapidPublicKey() const
{
    auto state = KConfigGroup(mConfig, DAV_PUSH_GROUP);
    if (state.hasKey(u"vapidPublicKey"_s)) {
        return state.readEntry(u"vapidPublicKey"_s, QByteArray());
    }
    return QByteArray();
}

void DavState::setVapidPublicKey(const QByteArray &vapidPublicKey)
{
    auto state = KConfigGroup(mConfig, DAV_PUSH_GROUP);
    state.writeEntry(u"vapidPublicKey"_s, vapidPublicKey);
#if KCONFIG_VERSION >= QT_VERSION_CHECK(6, 33, 0)
    state.syncNow();
#else
    state.sync();
#endif
}

void DavState::clearVapidPublicKey()
{
    auto state = KConfigGroup(mConfig, DAV_PUSH_GROUP);
    state.deleteEntry(u"vapidPublicKey"_s);
#if KCONFIG_VERSION >= QT_VERSION_CHECK(6, 33, 0)
    state.syncNow();
#else
    state.sync();
#endif
}

#include "moc_davstate.cpp"
