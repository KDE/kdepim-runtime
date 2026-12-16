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

void CalendarServer::initItemsFromCollections(const Collection::List &collections)
{
    for (const Collection &collection : collections) {
        const QStringList contentMimeTypes = collection.contentMimeTypes();
        if (!std::ranges::any_of(mSupportedMimeTypes, [&contentMimeTypes](const QString &mime) {
                return contentMimeTypes.contains(mime);
            })) {
            continue;
        }

        QString name = collection.name();
        auto displayNameAttribute = collection.attribute<EntityDisplayAttribute>();
        if (displayNameAttribute && !displayNameAttribute->displayName().isEmpty()) {
            name = displayNameAttribute->displayName();
        }
        QString color;
        auto colorAttribute = collection.attribute<CollectionColorAttribute>();
        if (colorAttribute && colorAttribute->color().isValid()) {
            color = colorAttribute->color().name(QColor::HexArgb);
        }

        auto const calendar = std::make_shared<PimDataProviderCalendar>(mServerId,
                                                                        mRootPath + QStringLiteral("/Calendar/") + encodeForDBusPath(collection.remoteId()),
                                                                        collection);
        calendar->setName(name);
        calendar->setColor(color);
        mCollections.insert(collection.remoteId(), calendar);
        connect(calendar.get(), &PimDataProviderCalendar::collectionFinishedLoading, this, &CalendarServer::slotCollectionFinishedLoading);
    }
}

std::shared_ptr<PimDataProviderCollection> CalendarServer::createServerCollection(const Collection &collection)
{
    QString name = collection.name();
    const auto displayNameAttribute = collection.attribute<EntityDisplayAttribute>();
    if (displayNameAttribute && !displayNameAttribute->displayName().isEmpty()) {
        name = displayNameAttribute->displayName();
    }
    QString color;
    const auto colorAttribute = collection.attribute<CollectionColorAttribute>();
    if (colorAttribute && colorAttribute->color().isValid()) {
        color = colorAttribute->color().name(QColor::HexArgb);
    }

    auto const calendar =
        std::make_shared<PimDataProviderCalendar>(mServerId, mRootPath + QStringLiteral("/Calendar/") + encodeForDBusPath(collection.remoteId()), collection);
    calendar->setName(name);
    calendar->setColor(color);

    return calendar;
}

QVariantMap CalendarServer::getCollectionUpdates(const Collection &collection, PimDataProviderCollection &targetCollection)
{
    QString name = collection.name();
    auto displayNameAttribute = collection.attribute<EntityDisplayAttribute>();
    if (displayNameAttribute && !displayNameAttribute->displayName().isEmpty()) {
        name = displayNameAttribute->displayName();
    }
    QString color;
    auto colorAttribute = collection.attribute<CollectionColorAttribute>();
    if (colorAttribute && colorAttribute->color().isValid()) {
        color = colorAttribute->color().name(QColor::HexArgb);
    }

    auto &calendar = dynamic_cast<PimDataProviderCalendar &>(targetCollection);
    calendar.setName(name);
    calendar.setColor(color);

    return calendar.toQVariantMap();
}

} // namespace Akonadi

#include "moc_calendarserver.cpp"
