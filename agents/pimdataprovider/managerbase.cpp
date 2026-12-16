/*
    SPDX-FileCopyrightText: 2026 Kenny Lorin <kenny.lorin@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "managerbase.h"

#include "serverbase.h"

#include <Akonadi/AgentManager>
#include <Akonadi/ItemFetchScope>
#include <QDBusConnection>

namespace Akonadi
{
ManagerBase::ManagerBase(const QString &servicePath, const QString &objectBasePath, QObject *parent)
    : QObject(parent)
    , mMonitor(new Monitor(this))
    , mObjectBasePath(objectBasePath)
{
    mMonitor->fetchCollection(true);
    mMonitor->itemFetchScope().fetchFullPayload(true);

    QDBusConnection::sessionBus().registerService(servicePath);

    connect(AgentManager::self(), &AgentManager::instanceAdded, this, &ManagerBase::slotServerAdded);
    connect(AgentManager::self(), &AgentManager::instanceRemoved, this, &ManagerBase::slotServerRemoved);

    connect(mMonitor, &Monitor::collectionAdded, this, &ManagerBase::slotCollectionAdded);
    connect(mMonitor, qOverload<const Collection &>(&Monitor::collectionChanged), this, &ManagerBase::slotCollectionUpdated);
    connect(mMonitor, &Monitor::collectionRemoved, this, &ManagerBase::slotCollectionRemoved);
    connect(mMonitor, &Monitor::itemAdded, this, &ManagerBase::slotContactAdded);
    connect(mMonitor, &Monitor::itemChanged, this, &ManagerBase::slotContactUpdated);
    connect(mMonitor, &Monitor::itemRemoved, this, &ManagerBase::slotContactRemoved);
    connect(mMonitor, &Monitor::itemMoved, this, &ManagerBase::slotContactMoved);

    insertInitialServers();

    QDBusConnection::sessionBus().registerObject(objectBasePath + u"Management/", this, QDBusConnection::ExportAdaptors);
}

ManagerBase::~ManagerBase()
{
    QDBusConnection::sessionBus().unregisterObject(mObjectBasePath + u"Management/");
}

QList<QVariantMap> ManagerBase::getServers() const
{
    QList<QVariantMap> result;
    result.reserve(mServers.size());
    for (const auto &server : mServers) {
        const QString path = mObjectBasePath + u"Servers/" + encodeForDBusPath(server->id());
        result.emplaceBack(QVariantMap{
            {QStringLiteral("path"), path},
            {QStringLiteral("id"), server->id()},
        });
    }
    return result;
}

void ManagerBase::slotServerAdded(const AgentInstance &instance)
{
    if (!supportsInstance(instance)) {
        return;
    }
    if (mServers.contains(instance.identifier())) {
        return;
    }
    insertServer(instance);
}

void ManagerBase::slotServerRemoved(const AgentInstance &instance)
{
    if (auto server = mServers.take(instance.identifier())) {
        Q_EMIT serverDeleted(extractUrl(instance));
    }
}

void ManagerBase::slotServerFinishedLoading(bool loadSucceeded, const QString &serverId)
{
    if (!loadSucceeded) {
        mServers.remove(serverId);
        return;
    }
    const QString path = mObjectBasePath + u"Servers/" + encodeForDBusPath(serverId);
    const QVariantMap serverMap = {
        {QStringLiteral("path"), path},
        {QStringLiteral("id"), serverId},
    };

    PimDataProviderItem item;
    item.id = serverId;
    item.data = serverMap;
    Q_EMIT serverCreated(item);
}

void ManagerBase::slotCollectionAdded(const Collection &collection) const
{
    if (const auto server = mServers.value(collection.resource())) {
        server->addCollection(collection);
    }
}

void ManagerBase::slotCollectionUpdated(const Collection &collection) const
{
    if (auto const server = mServers.value(collection.resource())) {
        server->updateCollection(collection);
    }
}

void ManagerBase::slotCollectionRemoved(const Collection &collection) const
{
    if (auto const server = mServers.value(collection.resource())) {
        server->removeCollection(collection);
    }
}

void ManagerBase::slotContactAdded(const Item &item, const Collection &collection) const
{
    if (auto const server = mServers.value(collection.resource())) {
        server->addItem(item, collection);
    }
}

void ManagerBase::slotContactUpdated(const Item &item, const QSet<QByteArray> &partIdentifiers) const
{
    if (auto const server = mServers.value(item.parentCollection().resource())) {
        server->updateItem(item, partIdentifiers);
    }
}

void ManagerBase::slotContactRemoved(const Item &item) const
{
    if (auto const server = mServers.value(item.parentCollection().resource())) {
        server->removeItem(item);
    }
}

void ManagerBase::slotContactMoved(const Item &item, const Collection &collectionSource, const Collection &collectionDestination) const
{
    if (auto const server = mServers.value(item.parentCollection().resource())) {
        server->moveItem(item, collectionSource, collectionDestination);
    }
}

void ManagerBase::insertInitialServers()
{
    for (const AgentInstance &instance : AgentManager::self()->instances()) {
        if (supportsInstance(instance)) {
            insertServer(instance);
        }
    }
}

}

#include "moc_managerbase.cpp"
