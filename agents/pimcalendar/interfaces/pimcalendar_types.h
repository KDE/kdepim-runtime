/*
    SPDX-FileCopyrightText: 2026 Noham Devillers <noham.devillers@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#pragma once

#include <QDBusMetaType>
#include <QDateTime>
#include <QList>
#include <QMap>
#include <QString>
#include <QVariant>

Q_DECLARE_METATYPE(QList<QVariantMap>)

struct PimCalendarItem {
    QString id;
    QVariantMap data;
};
Q_DECLARE_METATYPE(PimCalendarItem)

using PimCalendarItemList = QList<PimCalendarItem>;
Q_DECLARE_METATYPE(PimCalendarItemList)

struct PimCalendarEventId {
    QString uid;
    QDateTime recurrenceId;
};

inline QDBusArgument &operator<<(QDBusArgument &argument, const PimCalendarItem &entry)
{
    argument.beginStructure();
    argument << entry.id << entry.data;
    argument.endStructure();
    return argument;
}

inline const QDBusArgument &operator>>(const QDBusArgument &argument, PimCalendarItem &entry)
{
    argument.beginStructure();
    argument >> entry.id >> entry.data;
    argument.endStructure();
    return argument;
}

inline void registerPimCalendarDBusTypes()
{
    qDBusRegisterMetaType<QList<QVariantMap>>();
    qDBusRegisterMetaType<PimCalendarItem>();
    qDBusRegisterMetaType<PimCalendarItemList>();
}
