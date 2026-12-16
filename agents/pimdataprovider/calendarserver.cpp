/*
    SPDX-FileCopyrightText: 2026 Noham Devillers <noham.devillers@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "calendarserver.h"
#include "calendarserveradaptor.h"
#include "pimdataprovidercalendar.h"

#include <Akonadi/CollectionColorAttribute>
#include <Akonadi/CollectionFetchJob>
#include <Akonadi/EntityDisplayAttribute>
#include <KCalendarCore/Event>

#include <QColor>

namespace Akonadi
{
CalendarServer::CalendarServer(const QString &serverId, const QString &resourceId, QObject *parent)
    : ServerBase(serverId,
                 QStringLiteral("/org/pim/dataprovider/Calendar/Servers/") + encodeForDBusPath(serverId),
                 {KCalendarCore::Event::eventMimeType()},
                 resourceId,
                 parent)
{
    new CalendarServerAdaptor(this);

    // re-route base class' signals to signals with proper name according to xml
    connect(this, &ServerBase::collectionCreated, this, [this](const PimDataProviderItem &collection) {
        Q_EMIT calendarCreated(collection);
    });
    connect(this, &ServerBase::collectionChanged, this, [this](const PimDataProviderItem &collection) {
        Q_EMIT calendarChanged(collection);
    });
    connect(this, &ServerBase::collectionDeleted, this, [this](const QString &serverId, const QString &calendarId) {
        Q_EMIT calendarDeleted(serverId, calendarId);
    });
}

QList<QVariantMap> CalendarServer::getCalendars() const
{
    return getCollections();
}

std::shared_ptr<PimDataProviderCollection> CalendarServer::createServerCollection(const Collection &collection)
{
    return std::make_shared<PimDataProviderCalendar>(mServerId,
                                                     mRootPath + QStringLiteral("/Calendar/") + encodeForDBusPath(collection.remoteId()),
                                                     collection,
                                                     this);
}

} // namespace Akonadi

#include "moc_calendarserver.cpp"
