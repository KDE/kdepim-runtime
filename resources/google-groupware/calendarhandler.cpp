/*
    SPDX-FileCopyrightText: 2011-2013 Daniel Vrátil <dvratil@redhat.com>
    SPDX-FileCopyrightText: 2020 Igor Poboiko <igor.poboiko@gmail.com>

    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "calendarhandler.h"
#include "defaultreminderattribute.h"
#include "googlecalendar_debug.h"
#include "googleresource.h"
#include "googlesettings.h"

#include <Akonadi/AgentManager>
#include <Akonadi/AttributeFactory>
#include <Akonadi/BlockAlarmsAttribute>
#include <Akonadi/CollectionColorAttribute>
#include <Akonadi/CollectionModifyJob>
#include <Akonadi/EntityDisplayAttribute>
#include <Akonadi/ItemFetchJob>
#include <Akonadi/ItemFetchScope>

#include <KGAPI/Account>
#include <KGAPI/Calendar/Calendar>
#include <KGAPI/Calendar/CalendarCreateJob>
#include <KGAPI/Calendar/CalendarDeleteJob>
#include <KGAPI/Calendar/CalendarFetchJob>
#include <KGAPI/Calendar/CalendarModifyJob>
#include <KGAPI/Calendar/Event>
#include <KGAPI/Calendar/EventCreateJob>
#include <KGAPI/Calendar/EventDeleteJob>
#include <KGAPI/Calendar/EventFetchJob>
#include <KGAPI/Calendar/EventModifyJob>
#include <KGAPI/Calendar/EventMoveJob>
#include <KGAPI/Calendar/FreeBusyQueryJob>

#include <KCalendarCore/Calendar>
#include <KCalendarCore/FreeBusy>
#include <KCalendarCore/ICalFormat>
#include <KNotification>
#include <calendar/eventmodifyjob.h>

using namespace KGAPI2;
using namespace Akonadi;

QString CalendarHandler::mimeType()
{
    return KCalendarCore::Event::eventMimeType();
}

bool CalendarHandler::canPerformTask(const Item &item)
{
    return GenericHandler::canPerformTask<KCalendarCore::Event::Ptr>(item);
}

bool CalendarHandler::canPerformTask(const Item::List &items)
{
    return GenericHandler::canPerformTask<KCalendarCore::Event::Ptr>(items);
}

void CalendarHandler::setupCollection(Collection &collection, const CalendarPtr &calendar)
{
    collection.setContentMimeTypes({mimeType()});
    collection.setName(calendar->uid());
    collection.setRemoteId(calendar->uid());
    if (calendar->editable()) {
        collection.setRights(Collection::CanChangeCollection | Collection::CanDeleteCollection | Collection::CanCreateItem | Collection::CanChangeItem
                             | Collection::CanDeleteItem);
    } else {
        collection.setRights(Collection::ReadOnly);
    }
    // TODO: for some reason, KOrganizer creates virtual collections
    // newCollection.setVirtual(false);
    // Setting icon
    auto attr = collection.attribute<EntityDisplayAttribute>(Collection::AddIfMissing);
    attr->setDisplayName(calendar->title());
    attr->setIconName(QStringLiteral("view-calendar"));
    // Setting color
    if (calendar->backgroundColor().isValid()) {
        auto colorAttr = collection.attribute<CollectionColorAttribute>(Collection::AddIfMissing);
        colorAttr->setColor(calendar->backgroundColor());
    }
    // Setting default reminders
    auto reminderAttr = collection.attribute<DefaultReminderAttribute>(Collection::AddIfMissing);
    reminderAttr->setReminders(calendar->defaultReminders());
    // Block email reminders, since Google sends them for us
    auto blockAlarms = collection.attribute<BlockAlarmsAttribute>(Collection::AddIfMissing);
    blockAlarms->blockAlarmType(KCalendarCore::Alarm::Audio, false);
    blockAlarms->blockAlarmType(KCalendarCore::Alarm::Display, false);
    blockAlarms->blockAlarmType(KCalendarCore::Alarm::Procedure, false);
}

void CalendarHandler::retrieveCollections(const Collection &rootCollection)
{
    if (m_settings->calendars().isEmpty()) {
        m_iface->collectionsRetrievedFromHandler({});
        return;
    }
    m_iface->emitStatus(AgentBase::Running, i18nc("@info:status", "Retrieving calendars"));
    qCDebug(GOOGLE_CALENDAR_LOG) << "Retrieving calendars...";
    auto job = new CalendarFetchJob(m_settings->accountPtr(), this);
    connect(job, &CalendarFetchJob::finished, this, [this, rootCollection](KGAPI2::Job *job) {
        if (!m_iface->handleError(job)) {
            return;
        }
        qCDebug(GOOGLE_CALENDAR_LOG) << "Calendars retrieved";

        const ObjectsList calendars = qobject_cast<CalendarFetchJob *>(job)->items();
        Collection::List collections;
        collections.reserve(calendars.count());
        const QStringList activeCalendars = m_settings->calendars();
        for (const auto &object : calendars) {
            const CalendarPtr &calendar = object.dynamicCast<Calendar>();
            qCDebug(GOOGLE_CALENDAR_LOG) << " -" << calendar->title() << "(" << calendar->uid() << ")";
            if (!activeCalendars.contains(calendar->uid())) {
                qCDebug(GOOGLE_CALENDAR_LOG) << "Skipping, not subscribed";
                continue;
            }
            Collection collection;
            setupCollection(collection, calendar);
            collection.setParentCollection(rootCollection);
            collections << collection;
        }

        m_iface->collectionsRetrievedFromHandler(collections);
    });
}

namespace
{
QString syncTokenPrefix(bool localBirthdays)
{
    // Force a full sync when upgrading the event filter or switching birthday providers.
    return localBirthdays ? QStringLiteral("v2:local:") : QStringLiteral("v2:google:");
}

bool isContactBirthday(const ObjectPtr &object)
{
    const auto event = object.staticCast<Event>();
    if (event->eventType() != Event::EventType::Birthday) {
        return false;
    }
    const auto properties = event->birthdayProperties();
    return !properties.value(QStringLiteral("contact")).toString().isEmpty()
        && properties.value(QStringLiteral("type")).toString(QStringLiteral("birthday")) == u"birthday";
}
}

void CalendarHandler::retrieveItems(const Collection &collection)
{
    qCDebug(GOOGLE_CALENDAR_LOG) << "Retrieving events for calendar" << collection.remoteId();
    const bool localBirthdays = AgentManager::self()->instance(QStringLiteral("akonadi_birthdays_resource")).isValid();
    const auto prefix = syncTokenPrefix(localBirthdays);
    auto job = new EventFetchJob(collection.remoteId(), m_settings->accountPtr(), this);
    job->setFetchBirthdays(true);
    job->setProperty("localBirthdays", localBirthdays);
    if (collection.remoteRevision().startsWith(prefix)) {
        job->setSyncToken(collection.remoteRevision().mid(prefix.size()));
    }
    // Cancelled instances also carry exclusions for recurring events on a full sync.
    job->setFetchDeleted(true);
    // The date limit only applies to full fetches, including a retry after an expired token.
    if (!m_settings->eventsSince().isEmpty()) {
        const QDate date = QDate::fromString(m_settings->eventsSince(), Qt::ISODate);
        job->setTimeMin(QDateTime(date.startOfDay()).toSecsSinceEpoch());
    }

    job->setProperty(COLLECTION_PROPERTY, QVariant::fromValue(collection));
    connect(job, &EventFetchJob::finished, this, &CalendarHandler::slotItemsRetrieved);

    m_iface->emitStatus(AgentBase::Running, i18nc("@info:status", "Retrieving events for calendar '%1'", collection.displayName()));
}

namespace
{
// Keep exceptions supplied separately by Google distinct from the master's own EXDATEs.
constexpr auto cancelledInstances = "CancelledInstances";

bool applyExceptions(const KCalendarCore::Event::Ptr &master, const QString &previous, const EventsList &instances, bool fromCache)
{
    auto cancelled = previous.split(QLatin1Char(','), Qt::SkipEmptyParts);
    auto recurrence = master->recurrence();
    auto dates = recurrence->exDates();
    auto times = recurrence->exDateTimes();
    if (!fromCache) {
        // An EXDATE now supplied by the master is no longer a local exclusion.
        cancelled.removeIf([&](const QString &key) {
            return master->allDay() ? dates.contains(QDate::fromString(key, Qt::ISODate)) : times.contains(QDateTime::fromString(key, Qt::ISODate));
        });
    }
    for (const auto &instance : instances) {
        const auto start = instance->recurrenceId();
        const auto key = master->allDay() ? start.date().toString(Qt::ISODate) : start.toUTC().toString(Qt::ISODate);
        if (instance->deleted()) {
            const auto alreadyExcluded = master->allDay() ? dates.contains(start.date()) : times.contains(start);
            if (!alreadyExcluded && !cancelled.contains(key)) {
                cancelled.append(key);
            }
        } else if (cancelled.removeAll(key) && fromCache) {
            if (master->allDay()) {
                dates.removeAll(start.date());
            } else {
                times.removeAll(start);
            }
        }
    }

    const auto value = cancelled.join(QLatin1Char(','));
    if (fromCache && value == previous) {
        return false;
    }
    for (const auto &key : std::as_const(cancelled)) {
        if (master->allDay() == key.contains(QLatin1Char('T'))) {
            continue;
        }
        if (master->allDay()) {
            const auto date = QDate::fromString(key, Qt::ISODate);
            if (date.isValid()) {
                dates.append(date);
            }
        } else {
            const auto time = QDateTime::fromString(key, Qt::ISODate);
            if (time.isValid()) {
                times.append(time);
            }
        }
    }
    recurrence->setExDates(dates);
    recurrence->setExDateTimes(times);
    if (value.isEmpty()) {
        master->removeCustomProperty("LIBKGAPI", cancelledInstances);
    } else {
        master->setCustomProperty("LIBKGAPI", cancelledInstances, value);
    }
    return true;
}
}

void CalendarHandler::slotItemsRetrieved(KGAPI2::Job *job)
{
    if (!m_iface->handleError(job)) {
        return;
    }
    const auto fetchJob = qobject_cast<EventFetchJob *>(job);
    if (fetchJob->syncToken().isEmpty()) {
        m_iface->cancelTask(i18n("The calendar sync response is incomplete."));
        return;
    }
    auto collection = job->property(COLLECTION_PROPERTY).value<Collection>();
    const bool localBirthdays = job->property("localBirthdays").toBool();
    collection.setRemoteRevision(syncTokenPrefix(localBirthdays) + fetchJob->syncToken());
    auto objects = fetchJob->items();
    if (localBirthdays) {
        objects.removeIf(isContactBirthday);
    }
    const bool incremental = fetchJob->isIncremental();
    QSet<QString> ids;
    if (incremental) {
        for (const auto &object : objects) {
            const auto event = object.staticCast<Event>();
            if (!event->recurringEventId().isEmpty() && event->hasRecurrenceId()) {
                ids.insert(event->recurringEventId());
                if (event->deleted()) {
                    ids.insert(event->id());
                }
            } else if (event->recurs()) {
                ids.insert(event->id());
            }
        }
    }

    if (ids.isEmpty()) {
        processEvents(collection, objects, incremental, {});
        return;
    }
    Item::List requested;
    requested.reserve(ids.size());
    for (const auto &id : std::as_const(ids)) {
        Item item;
        item.setRemoteId(id);
        requested.append(item);
    }
    auto fetch = new ItemFetchJob(requested, this);
    fetch->setCollection(collection);
    fetch->fetchScope().setCacheOnly(true);
    fetch->fetchScope().setIgnoreRetrievalErrors(true);
    fetch->fetchScope().fetchFullPayload();
    connect(fetch, &KJob::result, this, [this, fetch, collection, objects]() {
        if (fetch->error()) {
            m_iface->cancelTask(fetch->errorString());
            return;
        }
        processEvents(collection, objects, true, fetch->items());
    });
}

void CalendarHandler::processEvents(const Collection &collection, const ObjectsList &objects, bool incremental, const Item::List &cached)
{
    QHash<QString, Item> cache;
    for (const auto &item : cached) {
        cache.insert(item.remoteId(), item);
    }
    QHash<QString, EventsList> exceptions;
    for (const auto &object : objects) {
        const auto event = object.staticCast<Event>();
        if (event->hasRecurrenceId() && !event->recurringEventId().isEmpty()) {
            exceptions[event->recurringEventId()].append(event);
        }
    }

    Item::List changedItems, removedItems;
    const auto attr = collection.attribute<DefaultReminderAttribute>();
    changedItems.reserve(objects.count());
    for (const auto &object : objects) {
        const auto event = object.staticCast<Event>();
        const auto instances = exceptions.take(event->id());
        Item item(mimeType());
        item.setParentCollection(collection);
        item.setRemoteId(event->id());
        item.setRemoteRevision(event->etag());
        if (event->deleted()) {
            if (incremental && (event->recurringEventId().isEmpty() || cache.contains(event->id()))) {
                removedItems.append(item);
            }
            continue;
        }
        if (event->recurs()) {
            const auto old = cache.value(event->id());
            QString previous;
            if (old.hasPayload<KCalendarCore::Event::Ptr>()) {
                previous = old.payload<KCalendarCore::Event::Ptr>()->customProperty("LIBKGAPI", cancelledInstances);
            }
            if (!previous.isEmpty() || !instances.isEmpty()) {
                applyExceptions(event, previous, instances, false);
            }
        }
        if (event->useDefaultReminders() && attr) {
            const auto alarms = attr->alarms(event.data());
            for (const auto &alarm : alarms) {
                event->addAlarm(alarm);
            }
        }
        item.setPayload<KCalendarCore::Event::Ptr>(event);
        for (const auto &category : event->categories()) {
            if (!category.isEmpty()) {
                item.setTag(Tag(category));
            }
        }
        changedItems.append(item);
    }

    // An incremental response may contain just the exception, without its master.
    for (auto it = exceptions.cbegin(); it != exceptions.cend(); ++it) {
        auto item = cache.value(it.key());
        if (!item.hasPayload<KCalendarCore::Event::Ptr>()) {
            continue;
        }
        KCalendarCore::Event::Ptr master(item.payload<KCalendarCore::Event::Ptr>()->clone());
        if (master->recurs() && applyExceptions(master, master->customProperty("LIBKGAPI", cancelledInstances), it.value(), true)) {
            item.setPayload(master);
            changedItems.append(item);
        }
    }

    if (incremental) {
        m_iface->itemsRetrievedIncremental(changedItems, removedItems);
    } else {
        m_iface->itemsRetrieved(changedItems);
    }
    new CollectionModifyJob(collection, this);
    emitReadyStatus();
}

namespace
{

EventPtr eventForItem(const Item &item)
{
    auto event = EventPtr::create(*item.payload<KCalendarCore::Event::Ptr>());
    if (!item.remoteId().isEmpty()) {
        event->setId(item.remoteId());
        // Google tracks cancelled instances separately from the master recurrence.
        const auto cancelled = event->customProperty("LIBKGAPI", cancelledInstances).split(QLatin1Char(','), Qt::SkipEmptyParts);
        if (!cancelled.isEmpty()) {
            auto recurrence = event->recurrence();
            auto dates = recurrence->exDates();
            auto times = recurrence->exDateTimes();
            for (const auto &key : cancelled) {
                if (event->allDay()) {
                    dates.removeAll(QDate::fromString(key, Qt::ISODate));
                } else {
                    times.removeAll(QDateTime::fromString(key, Qt::ISODate));
                }
            }
            recurrence->setExDates(dates);
            recurrence->setExDateTimes(times);
        }
    }
    const auto tags = item.tags();
    QStringList categories;
    categories.reserve(tags.count());
    for (const Tag &tag : tags) {
        categories << tag.name();
    }
    event->setCategories(categories);
    return event;
}

} // namespace

void CalendarHandler::itemAdded(const Item &item, const Collection &collection)
{
    m_iface->emitStatus(AgentBase::Running, i18nc("@info:status", "Adding event to calendar '%1'", collection.name()));
    qCDebug(GOOGLE_CALENDAR_LOG) << "Event added to calendar" << collection.remoteId();
    const auto event = eventForItem(item);

    if (event->eventType() == Event::EventType::Birthday && !event->birthdayProperties().value(QStringLiteral("contact")).toString().isEmpty()) {
        m_iface->cancelTask(i18n("Create significant dates for Google contacts in the address book."));
        return;
    }
    auto job = new EventCreateJob(event, collection.remoteId(), m_settings->accountPtr(), this);
    job->setSendUpdates(SendUpdatesPolicy::None);
    connect(job, &EventCreateJob::finished, this, [this, item](KGAPI2::Job *job) {
        if (!m_iface->handleError(job)) {
            if (job->error() == KGAPI2::BadRequest) {
                KNotification::event(KNotification::Error,
                                     i18nc("@title", "Could not add event to Google Calendar"),
                                     job->errorString().toHtmlEscaped(),
                                     QStringLiteral("account-google"));
            }
            return;
        }
        Item newItem(item);
        const EventPtr event = qobject_cast<EventCreateJob *>(job)->items().first().dynamicCast<Event>();
        qCDebug(GOOGLE_CALENDAR_LOG) << "Event added";
        newItem.setRemoteId(event->id());
        newItem.setRemoteRevision(event->etag());
        newItem.setGid(event->uid());
        // The user may already have edited the event while the upload was in flight.
        m_iface->itemChangeCommitted(newItem);
        emitReadyStatus();
    });
}

void CalendarHandler::itemChanged(const Item &item, const QSet<QByteArray> & /*partIdentifiers*/)
{
    m_iface->emitStatus(AgentBase::Running, i18nc("@info:status", "Changing event in calendar '%1'", item.parentCollection().displayName()));
    qCDebug(GOOGLE_CALENDAR_LOG) << "Changing event" << item.remoteId() << item.tags();
    const auto event = eventForItem(item);
    auto job = new EventModifyJob(event, item.parentCollection().remoteId(), m_settings->accountPtr(), this);
    job->setSendUpdates(SendUpdatesPolicy::None);
    job->setProperty(ITEM_PROPERTY, QVariant::fromValue(item));
    connect(job, &EventModifyJob::finished, this, &CalendarHandler::slotGenericJobFinished);
}

void CalendarHandler::itemsRemoved(const Item::List &items)
{
    m_iface->emitStatus(AgentBase::Running, i18ncp("@info:status", "Removing %1 event", "Removing %1 events", items.count()));
    QStringList eventIds;
    eventIds.reserve(items.count());
    std::transform(items.cbegin(), items.cend(), std::back_inserter(eventIds), [](const Item &item) {
        return item.remoteId();
    });
    qCDebug(GOOGLE_CALENDAR_LOG) << "Removing events:" << eventIds;
    auto job = new EventDeleteJob(eventIds, items.first().parentCollection().remoteId(), m_settings->accountPtr(), this);
    connect(job, &EventDeleteJob::finished, this, &CalendarHandler::slotGenericJobFinished);
}

void CalendarHandler::itemsMoved(const Item::List &items, const Collection &collectionSource, const Collection &collectionDestination)
{
    if (std::any_of(items.cbegin(), items.cend(), [](const Item &item) {
            return item.hasPayload<KCalendarCore::Event::Ptr>() && Event(*item.payload<KCalendarCore::Event::Ptr>()).eventType() == Event::EventType::Birthday;
        })) {
        m_iface->cancelTask(i18n("Google does not allow moving birthdays or other significant dates between calendars."));
        return;
    }
    m_iface->emitStatus(AgentBase::Running,
                        i18ncp("@info:status",
                               "Moving %1 event from calendar '%2' to calendar '%3'",
                               "Moving %1 events from calendar '%2' to calendar '%3'",
                               items.count(),
                               collectionSource.displayName(),
                               collectionDestination.displayName()));
    QStringList eventIds;
    eventIds.reserve(items.count());
    std::transform(items.cbegin(), items.cend(), std::back_inserter(eventIds), [](const Item &item) {
        return item.remoteId();
    });
    qCDebug(GOOGLE_CALENDAR_LOG) << "Moving events" << eventIds << "from" << collectionSource.remoteId() << "to" << collectionDestination.remoteId();
    auto job = new EventMoveJob(eventIds, collectionSource.remoteId(), collectionDestination.remoteId(), m_settings->accountPtr(), this);
    job->setProperty(ITEMS_PROPERTY, QVariant::fromValue(items));
    connect(job, &EventMoveJob::finished, this, &CalendarHandler::slotGenericJobFinished);
}

class BatchTagChangeJob : public KJob
{
public:
    explicit BatchTagChangeJob(const Item::List &items, const KGAPI2::AccountPtr &account, QObject *parent = nullptr)
        : KJob(parent)
        , mItems(items)
        , mAccount(account)
    {
    }

    void start() override
    {
        for (const auto &item : std::as_const(mItems)) {
            const auto event = eventForItem(item);
            auto job = new EventModifyJob(event, item.parentCollection().remoteId(), mAccount, this);
            connect(job, &EventModifyJob::finished, this, &BatchTagChangeJob::slotJobFinished);
            mJobs.push_back(job);
        }

        if (mJobs.empty()) {
            emitResult();
        }
    }

private Q_SLOTS:
    void slotJobFinished(KGAPI2::Job *job)
    {
        if (job->error()) {
            qCWarning(GOOGLE_CALENDAR_LOG) << "Failed to modify event:" << job->errorString();
            setError(job->error());
            setErrorText(job->errorString());
            // don't emit result, continue with the remaining jobs
        }

        mJobs.removeOne(job);
        if (mJobs.empty()) {
            emitResult();
        }
    }

private:
    Item::List mItems;
    KGAPI2::AccountPtr mAccount;
    QList<KGAPI2::Job *> mJobs;
};

void CalendarHandler::itemsTagsChanged(const Item::List &items, const QSet<Tag> &addedTags, const QSet<Tag> &removedTags)
{
    Q_UNUSED(addedTags);
    Q_UNUSED(removedTags);
    m_iface->emitStatus(AgentBase::Running, i18nc("@info:status", "Changing events tags"));
    auto job = new BatchTagChangeJob(items, m_settings->accountPtr(), this);
    connect(job, &KJob::result, this, [this, items](KJob *job) {
        if (job->error()) {
            m_iface->cancelTask(i18n("Failed to change tags on events"));
            return;
        }

        qCDebug(GOOGLE_CALENDAR_LOG) << "Items changes committed";
        m_iface->itemsChangesCommitted(items);
    });
    job->start();
}

void CalendarHandler::collectionAdded(const Collection &collection, const Collection & /*parent*/)
{
    m_iface->emitStatus(AgentBase::Running, i18nc("@info:status", "Creating calendar '%1'", collection.displayName()));
    qCDebug(GOOGLE_CALENDAR_LOG) << "Adding calendar" << collection.displayName();
    CalendarPtr calendar(new Calendar());
    calendar->setTitle(collection.displayName());
    calendar->setEditable(true);

    auto job = new CalendarCreateJob(calendar, m_settings->accountPtr(), this);
    connect(job, &CalendarCreateJob::finished, this, [this, collection](KGAPI2::Job *job) {
        if (!m_iface->handleError(job)) {
            return;
        }
        CalendarPtr calendar = qobject_cast<CalendarCreateJob *>(job)->items().first().dynamicCast<Calendar>();
        qCDebug(GOOGLE_CALENDAR_LOG) << "Created calendar" << calendar->uid();
        // Enable newly added calendar in settings, otherwise user won't see it
        m_settings->addCalendar(calendar->uid());
        // TODO: the calendar returned by google is almost empty, i.e. it's not "editable",
        // does not contain the color, etc
        calendar->setEditable(true);
        // Populate remoteId & other stuff
        Collection newCollection(collection);
        setupCollection(newCollection, calendar);
        m_iface->collectionChangeCommitted(newCollection);
        emitReadyStatus();
    });
}

void CalendarHandler::collectionChanged(const Collection &collection)
{
    m_iface->emitStatus(AgentBase::Running, i18nc("@info:status", "Changing calendar '%1'", collection.displayName()));
    qCDebug(GOOGLE_CALENDAR_LOG) << "Changing calendar" << collection.remoteId();
    CalendarPtr calendar(new Calendar());
    calendar->setUid(collection.remoteId());
    calendar->setTitle(collection.displayName());
    calendar->setEditable(true);
    auto job = new CalendarModifyJob(calendar, m_settings->accountPtr(), this);
    job->setProperty(COLLECTION_PROPERTY, QVariant::fromValue(collection));
    connect(job, &CalendarModifyJob::finished, this, &CalendarHandler::slotGenericJobFinished);
}

void CalendarHandler::collectionRemoved(const Collection &collection)
{
    m_iface->emitStatus(AgentBase::Running, i18nc("@info:status", "Removing calendar '%1'", collection.displayName()));
    qCDebug(GOOGLE_CALENDAR_LOG) << "Removing calendar" << collection.remoteId();
    auto job = new CalendarDeleteJob(collection.remoteId(), m_settings->accountPtr(), this);
    connect(job, &CalendarDeleteJob::finished, this, &CalendarHandler::slotGenericJobFinished);
}

/**
 * FreeBusy
 */
FreeBusyHandler::FreeBusyHandler(GoogleResourceStateInterface *iface, GoogleSettings *settings)
    : m_iface(iface)
    , m_settings(settings)
{
}

QDateTime FreeBusyHandler::lastCacheUpdate() const
{
    return {};
}

void FreeBusyHandler::canHandleFreeBusy(const QString &email)
{
    if (m_iface->canPerformTask()) {
        m_iface->handlesFreeBusy(email, false);
        return;
    }

    auto job = new FreeBusyQueryJob(email, QDateTime::currentDateTimeUtc(), QDateTime::currentDateTimeUtc().addSecs(3600), m_settings->accountPtr(), this);
    connect(job, &FreeBusyQueryJob::finished, this, [this](KGAPI2::Job *job) {
        auto queryJob = qobject_cast<FreeBusyQueryJob *>(job);
        if (!m_iface->handleError(job, false)) {
            m_iface->handlesFreeBusy(queryJob->id(), false);
            return;
        }
        m_iface->handlesFreeBusy(queryJob->id(), true);
    });
}

void FreeBusyHandler::retrieveFreeBusy(const QString &email, const QDateTime &start, const QDateTime &end)
{
    if (m_iface->canPerformTask()) {
        m_iface->freeBusyRetrieved(email, QString(), false, QString());
        return;
    }

    auto job = new FreeBusyQueryJob(email, start, end, m_settings->accountPtr(), this);
    connect(job, &FreeBusyQueryJob::finished, this, [this](KGAPI2::Job *job) {
        auto queryJob = qobject_cast<FreeBusyQueryJob *>(job);

        if (!m_iface->handleError(job, false)) {
            m_iface->freeBusyRetrieved(queryJob->id(), QString(), false, QString());
            return;
        }

        KCalendarCore::FreeBusy::Ptr fb(new KCalendarCore::FreeBusy);
        fb->setUid(QStringLiteral("%1%2@google.com").arg(QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMddTHHmmssZ"))));
        fb->setOrganizer(job->account()->accountName());
        fb->addAttendee(KCalendarCore::Attendee(QString(), queryJob->id()));
        // FIXME: is it really sort?
        fb->setDateTime(QDateTime::currentDateTimeUtc(), KCalendarCore::IncidenceBase::RoleSort);
        const auto ranges = queryJob->busy();
        for (const auto &range : ranges) {
            fb->addPeriod(range.busyStart, range.busyEnd);
        }

        KCalendarCore::ICalFormat format;
        const QString fbStr = format.createScheduleMessage(fb, KCalendarCore::iTIPRequest);

        m_iface->freeBusyRetrieved(queryJob->id(), fbStr, true, QString());
    });
}

#include "moc_calendarhandler.cpp"
