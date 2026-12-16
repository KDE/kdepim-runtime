/*
    SPDX-FileCopyrightText: 2026 Kenny Lorin <kenny.lorin@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#pragma once
#include "pimdataprovider_types.h"
#include "serverbase.h"

#include <Akonadi/AgentInstance>
#include <Akonadi/Monitor>
#include <QObject>

namespace Akonadi
{
class ManagerBase : public QObject
{
    Q_OBJECT

public:
    explicit ManagerBase(const QString &servicePath, const QString &managementObjectPath, QObject *parent = nullptr);
    ~ManagerBase() override;

    ManagerBase(const ManagerBase &) = delete;
    ManagerBase &operator=(const ManagerBase &) = delete;
    ManagerBase(ManagerBase &&) = delete;
    ManagerBase &operator=(ManagerBase &&) = delete;

    [[nodiscard]] QList<QVariantMap> getServers() const;

Q_SIGNALS:
    /**
     * Emitted when a new server is created
     */
    void serverCreated(PimDataProviderItem server);

    /**
     * Emitted when a server is deleted
     */
    void serverDeleted(const QString &serverId);

protected:
    Monitor *mMonitor = nullptr;
    QMap<QString, std::shared_ptr<ServerBase>> mServers;

    void slotServerAdded(const AgentInstance &instance);
    void slotServerRemoved(const AgentInstance &instance);

    void slotServerFinishedLoading(bool loadSucceeded, const QString &serverId);

    void slotCollectionAdded(const Collection &collection) const;
    void slotCollectionUpdated(const Collection &collection) const;
    void slotCollectionRemoved(const Collection &collection) const;

    void slotContactAdded(const Item &item, const Collection &collection) const;
    void slotContactUpdated(const Item &item, const QSet<QByteArray> &partIdentifiers) const;
    void slotContactRemoved(const Item &item) const;
    void slotContactMoved(const Item &item, const Collection &collectionSource, const Collection &collectionDestination) const;

    virtual bool supportsInstance(const AgentInstance &instance) = 0;

    virtual void insertServer(const AgentInstance &instance) = 0;

    virtual QString extractUrl(const AgentInstance &instance) = 0;

private:
    void insertInitialServers();

    QString mObjectBasePath;
};

}
