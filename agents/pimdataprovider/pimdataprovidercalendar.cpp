/*
    SPDX-FileCopyrightText: 2026 Noham Devillers <noham.devillers@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "pimdataprovidercalendar.h"
#include "calendaradaptor.h"
#include "pimdataprovider_debug.h"
#include "pimdataprovider_types.h"

#include <Akonadi/ItemFetchJob>
#include <Akonadi/ItemFetchScope>
#include <KCalendarCore/ICalFormat>
#include <QDBusConnection>

namespace Akonadi
{
PimDataProviderCalendar::PimDataProviderCalendar(const QString &serverId, const Collection &collection, QObject *parent)
    : QObject(parent)
    , mServerId(serverId)
    , mCalendarId(collection.remoteId())
    , mMonitor(new Monitor(this))
    , mCalendar(KCalendarCore::MemoryCalendar::Ptr::create(QTimeZone::systemTimeZone()))
{
    new CalendarAdaptor(this);

    // Event management : we use the akonadi monitor
    mMonitor->setCollectionMonitored(collection);
    mMonitor->itemFetchScope().fetchFullPayload(true);
    connect(mMonitor, &Monitor::itemAdded, this, &PimDataProviderCalendar::slotItemAdded);
    connect(mMonitor, &Monitor::itemChanged, this, &PimDataProviderCalendar::slotItemChanged);
    connect(mMonitor, &Monitor::itemRemoved, this, &PimDataProviderCalendar::slotItemRemoved);

    // Get the list of already registered events
    auto job = new Akonadi::ItemFetchJob(collection, this);
    job->fetchScope().fetchFullPayload(true);
    connect(job, &KJob::result, this, &PimDataProviderCalendar::slotInitialEventsFetched);
}

PimDataProviderCalendar::~PimDataProviderCalendar()
{
    const QString path = QStringLiteral("/org/pim/dataprovider/Calendar/Servers/") + encodeForDBusPath(mServerId) + QStringLiteral("/Calendar/")
        + encodeForDBusPath(mCalendarId);
    QDBusConnection::sessionBus().unregisterObject(path);
}

QString PimDataProviderCalendar::id() const
{
    return mCalendarId;
}

QString PimDataProviderCalendar::name() const
{
    return mName;
}

QString PimDataProviderCalendar::color() const
{
    return mColor;
}

void PimDataProviderCalendar::setName(const QString &name)
{
    mName = name;
}

void PimDataProviderCalendar::setColor(const QString &color)
{
    mColor = color;
}

QStringList PimDataProviderCalendar::getEvent(const QString &itemId) const
{
    QStringList result;
    KCalendarCore::ICalFormat formatter;

    auto const event = mCalendar->event(itemId);
    if (!event) {
        return {};
    }

    result.append(formatter.toICalString(event));

    // Add event exceptions
    const auto instances = mCalendar->instances(event);
    for (const auto &instance : instances) {
        if (instance != event) {
            result.append(formatter.toICalString(instance));
        }
    }
    return result;
}

QStringList PimDataProviderCalendar::getEvents() const
{
    QStringList result;
    KCalendarCore::ICalFormat formatter;
    const KCalendarCore::Event::List events = mCalendar->rawEvents();
    result.reserve(events.size());

    for (const auto &event : events) {
        result.append(formatter.toICalString(event));
    }
    return result;
}

QStringList PimDataProviderCalendar::getEventsRange(quint64 startTime, quint64 endTime) const
{
    QStringList result;
    KCalendarCore::ICalFormat formatter;

    const QDateTime startDt = QDateTime::fromSecsSinceEpoch(static_cast<qint64>(startTime), QTimeZone::systemTimeZone());
    const QDateTime endDt = QDateTime::fromSecsSinceEpoch(static_cast<qint64>(endTime), QTimeZone::systemTimeZone());

    const KCalendarCore::Event::List events = mCalendar->events(startDt.date(), endDt.date(), startDt.timeZone());
    result.reserve(events.size());

    for (const auto &event : events) {
        // mCalendar->events does not go above day precision when filtering events by date
        // so we have to apply a second filter ourselves for more precise filtering
        if (event->dtEnd() >= startDt && event->dtStart() <= endDt) {
            result.append(formatter.toICalString(event));
        }
    }
    return result;
}

void PimDataProviderCalendar::slotItemAdded(const Akonadi::Item &item, const Akonadi::Collection &collection)
{
    Q_UNUSED(collection);
    if (!item.hasPayload<KCalendarCore::Event::Ptr>()) {
        return;
    }

    auto const event = item.payload<KCalendarCore::Event::Ptr>();
    // We may get an itemChanged signal at the same time, or before the itemAdded signal (especially when reconnecting to a DAV server).
    // To prevent problems, only add the item if it does not already exist in the calendar.
    if (mCalendar->event(event->uid(), event->hasRecurrenceId() ? event->recurrenceId() : QDateTime())) {
        return;
    }
    mCalendar->addEvent(event);
    mEventUIDs.insert(item.id(), {event->uid(), event->hasRecurrenceId() ? event->recurrenceId() : QDateTime()});

    KCalendarCore::ICalFormat formatter;
    const QString ical = formatter.toICalString(event);
    Q_EMIT eventAdded(ical);
}

void PimDataProviderCalendar::slotItemChanged(const Akonadi::Item &item, const QSet<QByteArray> &partIdentifiers)
{
    Q_UNUSED(partIdentifiers);
    if (!item.hasPayload<KCalendarCore::Event::Ptr>()) {
        return;
    }

    auto const modifiedEvent = item.payload<KCalendarCore::Event::Ptr>();

    // We may get an itemChanged signal at the same time, or before the itemAdded signal (especially when reconnecting to a DAV server).
    // To prevent problems, we check if the modified item exists or not, and add it if it does not exists
    if (auto const oldEvent = mCalendar->event(modifiedEvent->uid(), modifiedEvent->hasRecurrenceId() ? modifiedEvent->recurrenceId() : QDateTime())) {
        // No method in MemoryCalendar to modify an existing event
        // So we have to cast it to incidence to assign a new value to the event
        static_cast<KCalendarCore::IncidenceBase &>(*oldEvent) = *modifiedEvent;
    } else {
        mCalendar->addEvent(modifiedEvent);
        mEventUIDs.insert(item.id(), {modifiedEvent->uid(), modifiedEvent->hasRecurrenceId() ? modifiedEvent->recurrenceId() : QDateTime()});
    }

    KCalendarCore::ICalFormat formatter;
    const QString ical = formatter.toICalString(modifiedEvent);
    Q_EMIT eventChanged(ical);
}

void PimDataProviderCalendar::slotItemRemoved(const Akonadi::Item &item)
{
    auto const itemId = mEventUIDs.take(item.id());
    if (auto const event = mCalendar->event(itemId.uid, itemId.recurrenceId)) {
        KCalendarCore::ICalFormat formatter;
        const QString ical = formatter.toICalString(event);
        mCalendar->deleteEvent(mCalendar->event(event->uid(), itemId.recurrenceId));
        Q_EMIT eventDeleted(ical);
    }
}

void PimDataProviderCalendar::slotInitialEventsFetched(KJob *job)
{
    if (job->error()) {
        qCWarning(PIMDATAPROVIDER_LOG) << "Error fetching initial events: " << job->errorString();
        return;
    }
    const auto fetchJob = qobject_cast<Akonadi::ItemFetchJob *>(job);
    if (!fetchJob) {
        qCWarning(PIMDATAPROVIDER_LOG()) << "Error fetching initial events : could not get the result of the ItemFetchJob";
        return;
    }
    const Akonadi::Item::List items = fetchJob->items();
    const KCalendarCore::ICalFormat formatter;

    for (const Akonadi::Item &item : items) {
        if (item.hasPayload<KCalendarCore::Event::Ptr>()) {
            auto const event = item.payload<KCalendarCore::Event::Ptr>();
            mCalendar->addEvent(event);
            mEventUIDs.insert(item.id(), {event->uid(), event->hasRecurrenceId() ? event->recurrenceId() : QDateTime()});
        }
    }
    const QString path = QStringLiteral("/org/pim/dataprovider/Calendar/Servers/") + encodeForDBusPath(mServerId) + QStringLiteral("/Calendar/")
        + encodeForDBusPath(mCalendarId);
    QDBusConnection::sessionBus().registerObject(path, this, QDBusConnection::ExportAdaptors);
}

} // namespace Akonadi

#include "moc_pimdataprovidercalendar.cpp"
