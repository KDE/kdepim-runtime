/*
    SPDX-FileCopyrightText: 2026 Noham Devillers <noham.devillers@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "pimcalendarcalendar.h"
#include "calendaradaptor.h"

#include <QDBusConnection>

namespace Akonadi
{
PimCalendarCalendar::PimCalendarCalendar(const QString &serverPath, const Collection &collection, QObject *parent)
    : QObject(parent)
{
    new CalendarAdaptor(this);
}

QString PimCalendarCalendar::id() const
{
    return mCalendarId;
}

QString PimCalendarCalendar::name() const
{
    return mName;
}

QString PimCalendarCalendar::color() const
{
    return mColor;
}

QString PimCalendarCalendar::path() const
{
    return mPath;
}

void PimCalendarCalendar::setName(const QString &name)
{
    mName = name;
}

void PimCalendarCalendar::setColor(const QString &color)
{
    mColor = color;
}

QStringList PimCalendarCalendar::getEvent(const QString &itemId) const
{
    return {};
}

QStringList PimCalendarCalendar::getEvents() const
{
    return {};
}

QStringList PimCalendarCalendar::getEventsRange(quint64 startTime, quint64 endTime) const
{
    return {};
}

void PimCalendarCalendar::addEvent(const Item &item, const Collection &collection)
{
}

void PimCalendarCalendar::updateEvent(const Item &item, const QSet<QByteArray> &partIdentifiers)
{
}

void PimCalendarCalendar::removeEvent(const Item &item)
{
}

void PimCalendarCalendar::slotInitialEventsFetched(KJob *job)
{
}

} // namespace Akonadi

#include "moc_pimcalendarcalendar.cpp"
