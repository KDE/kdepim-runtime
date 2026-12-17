/*
    SPDX-FileCopyrightText: 2026 Noham Devillers <noham.devillers@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "pimcalendarserver.h"
#include "serveradaptor.h"

#include <QDBusConnection>

namespace Akonadi
{
PimCalendarServer::PimCalendarServer(const QString &resourceId, QObject *parent)
    : QObject(parent)
{
    new ServerAdaptor(this);
}

QString PimCalendarServer::id() const
{
    return mServerId;
}

QString PimCalendarServer::path() const
{
    return mPath;
}

QList<QVariantMap> PimCalendarServer::getCalendars() const
{
    return {};
}

void PimCalendarServer::addCalendar(const Akonadi::Collection &collection)
{
}

void PimCalendarServer::updateCalendar(const Akonadi::Collection &collection)
{
}

void PimCalendarServer::removeCalendar(const Akonadi::Collection &collection)
{
}

void PimCalendarServer::addEvent(const Item &item, const Collection &collection)
{
}

void PimCalendarServer::updateEvent(const Item &item, const QSet<QByteArray> &partIdentifiers)
{
}

void PimCalendarServer::removeEvent(const Item &item)
{
}

void PimCalendarServer::moveEvent(const Item &item, const Collection &collectionSource, const Collection &collectionDestination)
{
}

QUrl PimCalendarServer::extractDavUrl(const QString &instanceId)
{
    return QUrl();
}

void PimCalendarServer::slotInitialCalendarsFetched(KJob *job)
{
}

void PimCalendarServer::slotCalendarFinishedLoading(bool loadSucceeded, const QVariantMap &calendarMap)
{
}

} // namespace Akonadi

#include "moc_pimcalendarserver.cpp"
