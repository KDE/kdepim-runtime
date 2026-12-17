/*
    SPDX-FileCopyrightText: 2026 Noham Devillers <noham.devillers@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "pimdataprovidercalendar.h"
#include "calendaradaptor.h"

#include <QDBusConnection>

namespace Akonadi
{
PimDataProviderCalendar::PimDataProviderCalendar(const QString &serverPath, const Collection &collection, QObject *parent)
    : QObject(parent)
{
    new CalendarAdaptor(this);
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

QString PimDataProviderCalendar::path() const
{
    return mPath;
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
    return {};
}

QStringList PimDataProviderCalendar::getEvents() const
{
    return {};
}

QStringList PimDataProviderCalendar::getEventsRange(quint64 startTime, quint64 endTime) const
{
    return {};
}

void PimDataProviderCalendar::addEvent(const Item &item, const Collection &collection)
{
}

void PimDataProviderCalendar::updateEvent(const Item &item, const QSet<QByteArray> &partIdentifiers)
{
}

void PimDataProviderCalendar::removeEvent(const Item &item)
{
}

void PimDataProviderCalendar::slotInitialEventsFetched(KJob *job)
{
}

} // namespace Akonadi

#include "moc_pimdataprovidercalendar.cpp"
