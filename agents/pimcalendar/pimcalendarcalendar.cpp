/*
    SPDX-FileCopyrightText: 2026 Noham Devillers <noham.devillers@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "pimcalendarcalendar.h"
#include "calendaradaptor.h"

#include <QDBusConnection>

namespace Akonadi
{
PimCalendarCalendar::PimCalendarCalendar(const QString &serverId, const QString &calendarId, QObject *parent)
    : QObject(parent)
    , mServerId(serverId)
    , mCalendarId(calendarId)
{
    new CalendarAdaptor(this);

    const QString path = QStringLiteral("/org/kde/pim/calendar1/Servers/") + serverId + QLatin1Char('/') + calendarId;
    QDBusConnection::sessionBus().registerObject(path, this, QDBusConnection::ExportAdaptors);
}

PimCalendarCalendar::~PimCalendarCalendar() = default;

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

} // namespace Akonadi

#include "moc_pimcalendarcalendar.cpp"
