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
    : PimDataProviderCollection(collection, parent)
    , mServerId(serverId)
    , mCalendar(KCalendarCore::MemoryCalendar::Ptr::create(QTimeZone::systemTimeZone()))
{
    new CalendarAdaptor(this);

    // Get the list of already registered events
    auto job = new ItemFetchJob(collection, this);
    job->fetchScope().fetchFullPayload(true);
    connect(job, &KJob::result, this, &PimDataProviderCalendar::slotInitialEventsFetched);
}

PimDataProviderCalendar::~PimDataProviderCalendar()
{
    const QString path =
        QStringLiteral("/org/pim/dataprovider/Calendar/Servers/") + encodeForDBusPath(mServerId) + QStringLiteral("/Calendar/") + encodeForDBusPath(mId);
    QDBusConnection::sessionBus().unregisterObject(path);
}

QVariantMap PimDataProviderCalendar::toQVariantMap(const QString &rootPath) const
{
    const QString path = rootPath + QStringLiteral("/Calendar/") + encodeForDBusPath(id());
    QVariantMap calendarMap;
    calendarMap.insert(QStringLiteral("path"), path);
    calendarMap.insert(QStringLiteral("id"), id());
    calendarMap.insert(QStringLiteral("name"), name());
    calendarMap.insert(QStringLiteral("color"), color());
    return calendarMap;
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

void PimDataProviderCalendar::addItem(const Item &item, const Collection &collection)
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

void PimDataProviderCalendar::updateItem(const Item &item, const QSet<QByteArray> &partIdentifiers)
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

void PimDataProviderCalendar::removeItem(const Item &item)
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
    const QString path =
        QStringLiteral("/org/pim/dataprovider/Calendar/Servers/") + encodeForDBusPath(mServerId) + QStringLiteral("/Calendar/") + encodeForDBusPath(mId);
    QVariantMap calendarMap;
    calendarMap.insert(QStringLiteral("path"), path);
    calendarMap.insert(QStringLiteral("id"), mId);
    calendarMap.insert(QStringLiteral("name"), mName);
    calendarMap.insert(QStringLiteral("color"), mColor);
    if (job->error()) {
        qCWarning(PIMDATAPROVIDER_LOG) << "Error fetching initial events: " << job->errorString();
        Q_EMIT calendarFinishedLoading(false, calendarMap);
        return;
    }
    const auto fetchJob = qobject_cast<ItemFetchJob *>(job);
    if (!fetchJob) {
        qCWarning(PIMDATAPROVIDER_LOG()) << "Error fetching initial events : could not get the result of the ItemFetchJob";
        Q_EMIT calendarFinishedLoading(false, calendarMap);
        return;
    }
    const Item::List items = fetchJob->items();
    const KCalendarCore::ICalFormat formatter;

    for (const Item &item : items) {
        if (item.hasPayload<KCalendarCore::Event::Ptr>()) {
            auto const event = item.payload<KCalendarCore::Event::Ptr>();
            mCalendar->addEvent(event);
            mEventUIDs.insert(item.id(), {event->uid(), event->hasRecurrenceId() ? event->recurrenceId() : QDateTime()});
        }
    }
    QDBusConnection::sessionBus().registerObject(path, this, QDBusConnection::ExportAdaptors);
    Q_EMIT calendarFinishedLoading(true, calendarMap);
}

} // namespace Akonadi

#include "moc_pimdataprovidercalendar.cpp"
