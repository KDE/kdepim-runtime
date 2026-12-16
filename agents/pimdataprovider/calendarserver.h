/*
    SPDX-FileCopyrightText: 2026 Noham Devillers <noham.devillers@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#pragma once

#include "pimdataprovider_types.h"
#include "pimdataprovidercalendar.h"
#include "serverbase.h"

namespace Akonadi
{
class CalendarServer : public ServerBase
{
public:
    explicit CalendarServer(const QString &serverId, const QString &resourceId, QObject *parent = nullptr);

    CalendarServer(const CalendarServer &) = delete;
    CalendarServer &operator=(const CalendarServer &) = delete;
    CalendarServer(CalendarServer &&) = delete;
    CalendarServer &operator=(CalendarServer &&) = delete;

    QList<QVariantMap> getCalendars() const;

Q_SIGNALS:
    void calendarCreated(const PimDataProviderItem &collection);
    void calendarChanged(const PimDataProviderItem &collection);
    void calendarDeleted(const QString &serverId, const QString &calendarId);

protected:
    void initItemsFromCollections(const Collection::List &collections) override;
    std::shared_ptr<PimDataProviderCollection> createServerCollection(const Collection &collection) override;
    QVariantMap getCollectionUpdates(const Collection &collection, PimDataProviderCollection &targetCollection) override;
};
} // namespace Akonadi
