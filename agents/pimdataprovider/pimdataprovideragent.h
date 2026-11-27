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
class PimDataProviderAgent : public AgentBase
{
    Q_OBJECT
public:
    explicit PimDataProviderAgent(const QString &id);
    ~PimDataProviderAgent() override;
    PimDataProviderAgent(const PimDataProviderAgent &) = delete;
    PimDataProviderAgent &operator=(const PimDataProviderAgent &) = delete;
    PimDataProviderAgent(PimDataProviderAgent &&) = delete;
    PimDataProviderAgent &operator=(PimDataProviderAgent &&) = delete;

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
    void slotServerAdded(const Akonadi::AgentInstance &instance);
    void slotServerRemoved(const Akonadi::AgentInstance &instance);

    void slotServerFinishedLoading(bool loadSucceeded, const QString &serverId);

    void slotCalendarAdded(const Akonadi::Collection &collection);
    void slotCalendarUpdated(const Akonadi::Collection &collection);
    void slotCalendarRemoved(const Akonadi::Collection &collection);

    void slotEventAdded(const Item &item, const Collection &collection);
    void slotEventUpdated(const Item &item, const QSet<QByteArray> &partIdentifiers);
    void slotEventRemoved(const Item &item);
    void slotEventMoved(const Akonadi::Item &item, const Akonadi::Collection &collectionSource, const Akonadi::Collection &collectionDestination);

    void insertServer(const AgentInstance &instance);

    Monitor *mMonitor = nullptr;
    QMap<QString, std::shared_ptr<PimDataProviderServer>> mServers;
};
}
