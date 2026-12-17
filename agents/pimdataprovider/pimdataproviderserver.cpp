/*
    SPDX-FileCopyrightText: 2026 Noham Devillers <noham.devillers@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "pimdataproviderserver.h"
#include "pimdataprovider_debug.h"
#include "pimdataprovidercalendar.h"
#include "serveradaptor.h"

#include <Akonadi/CollectionColorAttribute>
#include <Akonadi/CollectionFetchJob>
#include <Akonadi/CollectionFetchScope>
#include <Akonadi/EntityDisplayAttribute>
#include <KCalendarCore/Event>

#include <QColor>
#include <QDBusConnection>

using namespace Qt::Literals::StringLiterals;

namespace Akonadi
{
PimDataProviderServer::PimDataProviderServer(const QString &ressourceId, QObject *parent)
    : QObject(parent)
    , mServerId(extractDavUrl(ressourceId).toString())
    , mPath(QStringLiteral("/org/kde/pim/calendar1/Servers/") + encodeForDBusPath(mServerId))
{
    new ServerAdaptor(this);

    // Get the list of already registered Calendars
    auto fetchJob = new CollectionFetchJob(Collection::root(), CollectionFetchJob::Recursive, this);
    fetchJob->fetchScope().setResource(ressourceId);
    fetchJob->fetchScope().setContentMimeTypes({KCalendarCore::Event::eventMimeType()});
    connect(fetchJob, &CollectionFetchJob::result, this, &PimDataProviderServer::slotInitialCalendarsFetched);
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
    QList<QVariantMap> result;
    result.reserve(mCalendars.size());
    for (const auto &calendar : mCalendars) {
        QVariantMap calendarMap;
        calendarMap.insert(QStringLiteral("path"), calendar->path());
        calendarMap.insert(QStringLiteral("id"), calendar->id());
        calendarMap.insert(QStringLiteral("name"), calendar->name());
        calendarMap.insert(QStringLiteral("color"), calendar->color());
        result.append(calendarMap);
    }
    return result;
}

void PimDataProviderServer::addCalendar(const Collection &collection)
{
    if (collection.contentMimeTypes().contains(KCalendarCore::Event::eventMimeType())) {
        return;
    }

    if (mCalendars.contains(collection.remoteId())) {
        return;
    }

    const QString calendarId = collection.remoteId();

    QString name = collection.name();
    auto displayNameAttribute = collection.attribute<Akonadi::EntityDisplayAttribute>();
    if (displayNameAttribute && !displayNameAttribute->displayName().isEmpty()) {
        name = displayNameAttribute->displayName();
    }
    QString color;
    auto colorAttribute = collection.attribute<Akonadi::CollectionColorAttribute>();
    if (colorAttribute && colorAttribute->color().isValid()) {
        color = colorAttribute->color().name(QColor::HexArgb);
    }

    auto const calendar = std::make_shared<PimDataProviderCalendar>(mPath, collection);
    calendar->setName(name);
    calendar->setColor(color);
    mCalendars.insert(calendarId, calendar);
    connect(calendar.get(), &PimDataProviderCalendar::calendarFinishedLoading, this, &PimDataProviderServer::slotCalendarFinishedLoading);
}

void PimDataProviderServer::updateCalendar(const Collection &collection)
{
    auto calendar = mCalendars.value(collection.remoteId());
    if (!calendar) {
        return;
    }

    QString name = collection.name();
    auto displayNameAttribute = collection.attribute<Akonadi::EntityDisplayAttribute>();
    if (displayNameAttribute && !displayNameAttribute->displayName().isEmpty()) {
        name = displayNameAttribute->displayName();
    }
    QString color;
    auto colorAttribute = collection.attribute<Akonadi::CollectionColorAttribute>();
    if (colorAttribute && colorAttribute->color().isValid()) {
        color = colorAttribute->color().name(QColor::HexArgb);
    }

    calendar->setName(name);
    calendar->setColor(color);

    QVariantMap calendarMap;
    calendarMap.insert(QStringLiteral("path"), calendar->path());
    calendarMap.insert(QStringLiteral("id"), calendar->id());
    calendarMap.insert(QStringLiteral("name"), name);
    calendarMap.insert(QStringLiteral("color"), color);

    PimDataProviderItem item;
    item.id = mServerId;
    item.data = calendarMap;

    Q_EMIT calendarChanged(item);
}

void PimDataProviderServer::removeCalendar(const Collection &collection)
{
    if (auto calendar = mCalendars.take(collection.remoteId())) {
        const QString calendarId = calendar->id();
        Q_EMIT calendarDeleted(mServerId, calendarId);
    }
}
void PimDataProviderServer::addEvent(const Item &item, const Collection &collection)
{
    if (auto const calendar = mCalendars.value(collection.remoteId())) {
        calendar->addEvent(item, collection);
    }
}

void PimDataProviderServer::updateEvent(const Item &item, const QSet<QByteArray> &partIdentifiers)
{
    if (auto const calendar = mCalendars.value(item.parentCollection().remoteId())) {
        calendar->updateEvent(item, partIdentifiers);
    }
}

void PimDataProviderServer::removeEvent(const Item &item)
{
    if (auto const calendar = mCalendars.value(item.parentCollection().remoteId())) {
        calendar->removeEvent(item);
    }
}
void PimDataProviderServer::moveEvent(const Item &item, const Collection &collectionSource, const Collection &collectionDestination)
{
    auto const sourceCalendar = mCalendars.value(collectionSource.remoteId());
    auto const destinationCalendar = mCalendars.value(collectionDestination.remoteId());
    if (sourceCalendar && destinationCalendar) {
        sourceCalendar->removeEvent(item);
        destinationCalendar->addEvent(item, collectionDestination);
    }
}

QUrl PimDataProviderServer::extractDavUrl(const QString &instanceId)
{
    auto davDbusInterface = QDBusInterface(u"org.freedesktop.Akonadi.Resource."_s + instanceId,
                                           u"/Settings"_s,
                                           u"org.kde.Akonadi.davGroupware.Settings"_s,
                                           QDBusConnection::sessionBus(),
                                           this);
    QDBusReply<QStringList> reply = davDbusInterface.call(u"remoteUrls"_s);
    if (!reply.isValid()) {
        // In the case where no dav resource interface exists, we return the instanceId (cas of a non davGroupware calendar resource, like local calendars)
        return QUrl(instanceId);
    }
    QString davUrl;
    for (const QString &remoteUrl : reply.value()) {
        const QStringList parts = remoteUrl.split(u'|');
        if (parts.size() >= 3 && parts.at(1).compare("CalDav"_L1, Qt::CaseInsensitive) == 0 && !parts.at(2).isEmpty()) {
            // We expect only one CalDav remoteUrl by resource
            Q_ASSERT(davUrl.isEmpty());
            davUrl = parts.at(2);
        }
    }
    return davUrl.isEmpty() ? QUrl(instanceId) : QUrl(davUrl);
}

void PimDataProviderServer::slotInitialCalendarsFetched(KJob *job)
{
    if (job->error()) {
        qCWarning(PIMDATAPROVIDER_LOG()) << "Error fetching initial calendars: " << job->errorString();
        Q_EMIT serverFinishedLoading(false, mServerId, mPath);
        return;
    }
    const auto fetchJob = qobject_cast<CollectionFetchJob *>(job);
    if (!fetchJob) {
        qCWarning(PIMDATAPROVIDER_LOG()) << "Error fetching initial calendars : could not get the result of the CollectionFetchJob";
        Q_EMIT serverFinishedLoading(false, mServerId, mPath);
        return;
    }
    const Collection::List collections = fetchJob->collections();
    for (const Collection &collection : collections) {
        const QString calendarId = collection.remoteId();
        if (collection.contentMimeTypes().contains(KCalendarCore::Event::eventMimeType())) {
            QString name = collection.name();
            auto displayNameAttribute = collection.attribute<Akonadi::EntityDisplayAttribute>();
            if (displayNameAttribute && !displayNameAttribute->displayName().isEmpty()) {
                name = displayNameAttribute->displayName();
            }
            QString color;
            auto colorAttribute = collection.attribute<Akonadi::CollectionColorAttribute>();
            if (colorAttribute && colorAttribute->color().isValid()) {
                color = colorAttribute->color().name(QColor::HexArgb);
            }

            auto const calendar = std::make_shared<PimDataProviderCalendar>(mPath, collection);
            calendar->setName(name);
            calendar->setColor(color);
            mCalendars.insert(calendarId, calendar);
            connect(calendar.get(), &PimDataProviderCalendar::calendarFinishedLoading, this, &PimDataProviderServer::slotCalendarFinishedLoading);
        }
    }
    QDBusConnection::sessionBus().registerObject(mPath, this, QDBusConnection::ExportAdaptors);
    Q_EMIT serverFinishedLoading(true, mServerId, mPath);
}

void PimDataProviderServer::slotCalendarFinishedLoading(bool loadSucceeded, const QVariantMap &calendarMap)
{
    if (!loadSucceeded) {
        mCalendars.remove(calendarMap.value(QStringLiteral("id")).toString());
        return;
    }
    PimDataProviderItem item;
    item.id = mServerId;
    item.data = calendarMap;

    Q_EMIT calendarCreated(item);
}

} // namespace Akonadi

#include "moc_pimdataproviderserver.cpp"
