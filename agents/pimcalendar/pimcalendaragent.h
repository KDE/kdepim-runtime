/*
    SPDX-FileCopyrightText: 2026 Noham Devillers <noham.devillers@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#pragma once

#include "interfaces/pimcalendar_types.h"
#include "pimcalendarserver.h"

#include <Akonadi/AgentBase>
#include <Akonadi/AgentInstance>
#include <QMap>

namespace Akonadi
{
class PimCalendarAgent : public AgentBase
{
    Q_OBJECT
public:
    explicit PimCalendarAgent(const QString &id);

    [[nodiscard]] QList<QVariantMap> getServers() const;
    [[nodiscard]] PimCalendarItemList getCalendars() const;

Q_SIGNALS:
    /**
     * Emitted when a new server is created
     */
    void serverCreated(PimCalendarItem server);

    /**
     * Emitted when a server is deleted
     */
    void serverDeleted(const QString &serverId);

private:
    void slotServerAdded(const Akonadi::AgentInstance &instance);
    void slotServerRemoved(const Akonadi::AgentInstance &instance);

    void slotServerFinishedLoading(bool loadSucceeded, const QString &serverId, const QString &path);

    void slotCalendarAdded(const Akonadi::Collection &collection);
    void slotCalendarUpdated(const Akonadi::Collection &collection);
    void slotCalendarRemoved(const Akonadi::Collection &collection);

    void slotEventAdded(const Item &item, const Collection &collection);
    void slotEventUpdated(const Item &item, const QSet<QByteArray> &partIdentifiers);
    void slotEventRemoved(const Item &item);
    void slotEventMoved(const Akonadi::Item &item, const Akonadi::Collection &collectionSource, const Akonadi::Collection &collectionDestination);

    void insertServer(const AgentInstance &instance);

    Monitor *mMonitor = nullptr;
    QMap<QString, std::shared_ptr<PimCalendarServer>> mServers;
};
}
