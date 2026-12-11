/*
    SPDX-FileCopyrightText: 2026 Noham Devillers <noham.devillers@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#pragma once

#include "contactserver.h"
#include "pimdataprovider_types.h"

#include <Akonadi/AgentInstance>
#include <QMap>

namespace Akonadi
{
class ContactServerManager : public QObject
{
    Q_OBJECT
public:
    explicit ContactServerManager(const QString &id, QObject *parent = nullptr);
    ~ContactServerManager() override;

    ContactServerManager(const ContactServerManager &) = delete;
    ContactServerManager &operator=(const ContactServerManager &) = delete;
    ContactServerManager(ContactServerManager &&) = delete;
    ContactServerManager &operator=(ContactServerManager &&) = delete;

    [[nodiscard]] QList<QVariantMap> getServers() const;
    [[nodiscard]] PimDataProviderItemList getContacts() const;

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

    /*
    void slotContactAdded(const Collection &collection);
    void slotContactUpdated(const Collection &collection);
    void slotContactRemoved(const Collection &collection);

    void slotEventAdded(const Item &item, const Collection &collection);
    void slotEventUpdated(const Item &item, const QSet<QByteArray> &partIdentifiers);
    void slotEventRemoved(const Item &item);
    void slotEventMoved(const Item &item, const Collection &collectionSource, const Collection &collectionDestination);
    */

    void insertServer(const AgentInstance &instance);

    Monitor *mMonitor = nullptr;
    QMap<QString, std::shared_ptr<ContactServer>> mServers;
};
}
