/*
    SPDX-FileCopyrightText: 2026 Noham Devillers <noham.devillers@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "pimdataproviderserver.h"
#include "serveradaptor.h"

#include <QDBusConnection>

namespace Akonadi
{
PimDataProviderServer::PimDataProviderServer(const QString &resourceId, QObject *parent)
    : QObject(parent)
{
    new ServerAdaptor(this);
}

QString PimDataProviderServer::id() const
{
    return mServerId;
}

QString PimDataProviderServer::path() const
{
    return mPath;
}

QList<QVariantMap> PimDataProviderServer::getCalendars() const
{
    return {};
}

void PimDataProviderServer::addCalendar(const Akonadi::Collection &collection)
{
}

void PimDataProviderServer::updateCalendar(const Akonadi::Collection &collection)
{
}

void PimDataProviderServer::removeCalendar(const Akonadi::Collection &collection)
{
}

void PimDataProviderServer::addEvent(const Item &item, const Collection &collection)
{
}

void PimDataProviderServer::updateEvent(const Item &item, const QSet<QByteArray> &partIdentifiers)
{
}

void PimDataProviderServer::removeEvent(const Item &item)
{
}

void PimDataProviderServer::moveEvent(const Item &item, const Collection &collectionSource, const Collection &collectionDestination)
{
}

QUrl PimDataProviderServer::extractDavUrl(const QString &instanceId)
{
    return QUrl();
}

void PimDataProviderServer::slotInitialCalendarsFetched(KJob *job)
{
}

void PimDataProviderServer::slotCalendarFinishedLoading(bool loadSucceeded, const QVariantMap &calendarMap)
{
}

} // namespace Akonadi

#include "moc_pimdataproviderserver.cpp"
