/*
    SPDX-FileCopyrightText: 2026 Noham Devillers <noham.devillers@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "pimcalendaragent.h"
#include "managementadaptor.h"
#include "pimcalendarserver.h"
#include "pimcalendarutils.h"

#include <Akonadi/AgentManager>
#include <Akonadi/ItemFetchScope>

#include <QDBusConnection>

using namespace Qt::Literals::StringLiterals;

namespace Akonadi
{

static bool supportsEvents(const Akonadi::AgentInstance &instance)
{
    const auto type = instance.type();
    return type.capabilities().contains(QStringLiteral("Resource")) && type.mimeTypes().contains(KCalendarCore::Event::eventMimeType());
}

PimCalendarAgent::PimCalendarAgent(const QString &id)
    : AgentBase(id)
    , mMonitor(new Monitor(this))
{
    const QString service = QStringLiteral("org.kde.pim.calendar1.") + id;
    QDBusConnection::sessionBus().registerService(service);

    registerPimCalendarDBusTypes();
    new ManagementAdaptor(this);

    connect(AgentManager::self(), &AgentManager::instanceAdded, this, &PimCalendarAgent::slotServerAdded);
    connect(AgentManager::self(), &AgentManager::instanceRemoved, this, &PimCalendarAgent::slotServerRemoved);

    mMonitor->fetchCollection(true);
    mMonitor->itemFetchScope().fetchFullPayload(true);

    connect(mMonitor, &Monitor::collectionAdded, this, &PimCalendarAgent::slotCalendarAdded);
    connect(mMonitor, qOverload<const Collection &>(&Monitor::collectionChanged), this, &PimCalendarAgent::slotCalendarUpdated);
    connect(mMonitor, &Monitor::collectionRemoved, this, &PimCalendarAgent::slotCalendarRemoved);
    connect(mMonitor, &Monitor::itemAdded, this, &PimCalendarAgent::slotEventAdded);
    connect(mMonitor, &Monitor::itemChanged, this, &PimCalendarAgent::slotEventUpdated);
    connect(mMonitor, &Monitor::itemRemoved, this, &PimCalendarAgent::slotEventRemoved);
    connect(mMonitor, &Monitor::itemMoved, this, &PimCalendarAgent::slotEventMoved);

    // Get the list of already registered Dav servers
    const AgentInstance::List instances = AgentManager::self()->instances();
    for (const AgentInstance &instance : instances) {
        if (supportsEvents(instance)) {
            insertServer(instance);
        }
    }
    QDBusConnection::sessionBus().registerObject(QStringLiteral("/org/kde/pim/calendar1/Management"), this, QDBusConnection::ExportAdaptors);
}

QList<QVariantMap> PimCalendarAgent::getServers() const
{
    QList<QVariantMap> result;
    result.reserve(mServers.size());
    for (const auto &server : mServers) {
        const QString path = QStringLiteral("/org/kde/pim/calendar1/Servers/") + encodeForDBusPath(server->id());
        result.emplaceBack(QVariantMap{
            {QStringLiteral("path"), path},
            {QStringLiteral("id"), server->id()},
        });
    }
    return result;
}

PimCalendarItemList PimCalendarAgent::getCalendars() const
{
    PimCalendarItemList result;
    for (const auto &server : mServers) {
        const auto calendarMaps = server->getCalendars();
        for (const auto &map : calendarMaps) {
            result.emplace_back(server->id(), map);
        }
    }
    return result;
}

void PimCalendarAgent::slotServerAdded(const AgentInstance &instance)
{
    if (!supportsEvents(instance)) {
        return;
    }
    if (mServers.contains(instance.identifier())) {
        return;
    }
    insertServer(instance);
}

void PimCalendarAgent::slotServerRemoved(const AgentInstance &instance)
{
    if (auto server = mServers.take(instance.identifier())) {
        Q_EMIT serverDeleted(server->id());
    }
}

void PimCalendarAgent::slotServerFinishedLoading(bool loadSucceeded, const QString &serverId, const QString &path)
{
    if (!loadSucceeded) {
        mServers.remove(serverId);
        return;
    }
    const QVariantMap serverMap = {
        {u"path"_s, path},
        {u"id"_s, serverId},
    };

    PimCalendarItem item;
    item.id = serverId;
    item.data = serverMap;
    Q_EMIT serverCreated(item);
}

void PimCalendarAgent::slotCalendarAdded(const Collection &collection)
{
    auto const resourceId = collection.resource();

    if (auto const server = mServers.value(resourceId)) {
        server->addCalendar(collection);
    }
}

void PimCalendarAgent::slotCalendarUpdated(const Collection &collection)
{
    auto const resourceId = collection.resource();

    if (auto const server = mServers.value(resourceId)) {
        server->updateCalendar(collection);
    }
}

void PimCalendarAgent::slotCalendarRemoved(const Collection &collection)
{
    auto const resourceId = collection.resource();

    if (auto const server = mServers.value(resourceId)) {
        server->removeCalendar(collection);
    }
}
void PimCalendarAgent::slotEventAdded(const Item &item, const Collection &collection)
{
    auto const resourceId = collection.resource();
    if (auto const server = mServers.value(resourceId)) {
        server->addEvent(item, collection);
    }
}
void PimCalendarAgent::slotEventUpdated(const Item &item, const QSet<QByteArray> &partIdentifiers)
{
    auto const resourceId = item.parentCollection().resource();

    if (auto const server = mServers.value(resourceId)) {
        server->updateEvent(item, partIdentifiers);
    }
}
void PimCalendarAgent::slotEventRemoved(const Item &item)
{
    auto const resourceId = item.parentCollection().resource();
    if (auto const server = mServers.value(resourceId)) {
        server->removeEvent(item);
    }
}
void PimCalendarAgent::slotEventMoved(const Akonadi::Item &item, const Akonadi::Collection &collectionSource, const Akonadi::Collection &collectionDestination)
{
    auto const resourceId = item.parentCollection().resource();

    if (auto const server = mServers.value(resourceId)) {
        server->moveEvent(item, collectionSource, collectionDestination);
    }
}

void PimCalendarAgent::insertServer(const AgentInstance &instance)
{
    auto server = std::make_shared<PimCalendarServer>(instance.identifier());
    mServers.insert(instance.identifier(), server);
    connect(server.get(), &PimCalendarServer::serverFinishedLoading, this, &PimCalendarAgent::slotServerFinishedLoading);
    mMonitor->setResourceMonitored(instance.identifier().toLatin1());
}

} // namespace Akonadi

AKONADI_AGENT_CORE_MAIN(Akonadi::PimCalendarAgent)

#include "moc_pimcalendaragent.cpp"
