/*
    SPDX-FileCopyrightText: 2026 Noham Devillers <noham.devillers@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#pragma once

#include "pimdataprovider_types.h"
#include "pimdataproviderserver.h"

#include <Akonadi/AgentBase>
#include <Akonadi/AgentInstance>
#include <QMap>

namespace Akonadi
{
class CalendarServerManager : public QObject
{
    Q_OBJECT
public:
    explicit CalendarServerManager(const QString &id, QObject *parent = nullptr);
    ~CalendarServerManager() override;
    CalendarServerManager(const CalendarServerManager &) = delete;
    CalendarServerManager &operator=(const CalendarServerManager &) = delete;
    CalendarServerManager(CalendarServerManager &&) = delete;
    CalendarServerManager &operator=(CalendarServerManager &&) = delete;

    [[nodiscard]] QList<QVariantMap> getServers() const;
    [[nodiscard]] PimDataProviderItemList getCalendars() const;

Q_SIGNALS:
    /**
     * Emitted when a new server is created
     */
    void serverCreated(PimDataProviderItem server);

    /**
     * Emitted when a server is deleted
     */
    void serverDeleted(const QString &serverId);

private:
    void slotServerAdded(const AgentInstance &instance);
    void slotServerRemoved(const AgentInstance &instance);

    void slotServerFinishedLoading(bool loadSucceeded, const QString &serverId);

    void slotCalendarAdded(const Collection &collection);
    void slotCalendarUpdated(const Collection &collection);
    void slotCalendarRemoved(const Collection &collection);

    void slotEventAdded(const Item &item, const Collection &collection);
    void slotEventUpdated(const Item &item, const QSet<QByteArray> &partIdentifiers);
    void slotEventRemoved(const Item &item);
    void slotEventMoved(const Item &item, const Collection &collectionSource, const Collection &collectionDestination);

    void insertServer(const AgentInstance &instance);

    Monitor *mMonitor = nullptr;
    QMap<QString, std::shared_ptr<PimDataProviderServer>> mServers;
};
}
