/*
    SPDX-FileCopyrightText: 2026 Noham Devillers <noham.devillers@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "pimdataprovideragent.h"
#include "managementadaptor.h"
#include "pimdataproviderserver.h"

#include <Akonadi/AgentManager>
#include <Akonadi/ItemFetchScope>

#include <KConfigGroup>
#include <KSharedConfig>

#include <QDBusConnection>

using namespace Qt::Literals::StringLiterals;

namespace Akonadi
{
static QString extractDavUrl(const AgentInstance &instance)
{
    const KSharedConfigPtr config = KSharedConfig::openConfig(instance.identifier() + QStringLiteral("rc"));
    const KConfigGroup generalGroup(config, QStringLiteral("General"));
    const QStringList remoteUrls = generalGroup.readEntry("remoteUrls", QStringList());
    QString davUrl;

    for (const QString &serialized : remoteUrls) {
        const QStringList parts = serialized.split(u'|');
        if (parts.size() >= 3 && parts.at(1).compare("CalDav"_L1, Qt::CaseInsensitive) == 0 && !parts.at(2).isEmpty()) {
            Q_ASSERT(davUrl.isEmpty());
            davUrl = parts.at(2);
        }
    }
    return davUrl.isEmpty() ? instance.identifier() : davUrl;
}

static bool supportsEvents(const Akonadi::AgentInstance &instance)
{
    const auto type = instance.type();
    return type.capabilities().contains(QStringLiteral("Resource")) && type.mimeTypes().contains(KCalendarCore::Event::eventMimeType());
}

PimDataProviderAgent::PimDataProviderAgent(const QString &id)
    : AgentBase(id)
    , mMonitor(new Monitor(this))
{
    const QString service = QStringLiteral("org.pim.dataprovider.Calendar1.") + id;
    QDBusConnection::sessionBus().registerService(service);

    registerPimDataProviderDBusTypes();
    new ManagementAdaptor(this);

    connect(AgentManager::self(), &AgentManager::instanceAdded, this, &PimDataProviderAgent::slotServerAdded);
    connect(AgentManager::self(), &AgentManager::instanceRemoved, this, &PimDataProviderAgent::slotServerRemoved);

    mMonitor->fetchCollection(true);
    mMonitor->itemFetchScope().fetchFullPayload(true);

    connect(mMonitor, &Monitor::collectionAdded, this, &PimDataProviderAgent::slotCalendarAdded);
    connect(mMonitor, qOverload<const Collection &>(&Monitor::collectionChanged), this, &PimDataProviderAgent::slotCalendarUpdated);
    connect(mMonitor, &Monitor::collectionRemoved, this, &PimDataProviderAgent::slotCalendarRemoved);
    connect(mMonitor, &Monitor::itemAdded, this, &PimDataProviderAgent::slotEventAdded);
    connect(mMonitor, &Monitor::itemChanged, this, &PimDataProviderAgent::slotEventUpdated);
    connect(mMonitor, &Monitor::itemRemoved, this, &PimDataProviderAgent::slotEventRemoved);
    connect(mMonitor, &Monitor::itemMoved, this, &PimDataProviderAgent::slotEventMoved);

    // Get the list of already registered Dav servers
    const AgentInstance::List instances = AgentManager::self()->instances();
    for (const AgentInstance &instance : instances) {
        if (supportsEvents(instance)) {
            insertServer(instance);
        }
    }
    QDBusConnection::sessionBus().registerObject(QStringLiteral("/org/pim/dataprovider/Calendar/Management"), this, QDBusConnection::ExportAdaptors);
}

PimDataProviderAgent::~PimDataProviderAgent()
{
    QDBusConnection::sessionBus().unregisterObject(QStringLiteral("/org/pim/dataprovider/Calendar/Management/"));
}

QList<QVariantMap> PimDataProviderAgent::getServers() const
{
    QList<QVariantMap> result;
    result.reserve(mServers.size());
    for (const auto &server : mServers) {
        const QString path = QStringLiteral("/org/pim/dataprovider/Calendar/Servers/") + encodeForDBusPath(server->id());
        result.emplaceBack(QVariantMap{
            {QStringLiteral("path"), path},
            {QStringLiteral("id"), server->id()},
        });
    }
    return result;
}

PimDataProviderItemList PimDataProviderAgent::getCalendars() const
{
    PimDataProviderItemList result;
    for (const auto &server : mServers) {
        const auto calendarMaps = server->getCalendars();
        for (const auto &map : calendarMaps) {
            result.emplace_back(server->id(), map);
        }
    }
    return result;
}

void PimDataProviderAgent::slotServerAdded(const AgentInstance &instance)
{
    if (!supportsEvents(instance)) {
        return;
    }
    if (mServers.contains(instance.identifier())) {
        return;
    }
    insertServer(instance);
}

void PimDataProviderAgent::slotServerRemoved(const AgentInstance &instance)
{
    if (auto server = mServers.take(instance.identifier())) {
        Q_EMIT serverDeleted(extractDavUrl(instance));
    }
}

void PimDataProviderAgent::slotServerFinishedLoading(bool loadSucceeded, const QString &serverId)
{
    if (!loadSucceeded) {
        mServers.remove(serverId);
        return;
    }
    const QString path = QStringLiteral("/org/pim/dataprovider/Calendar/Servers/") + encodeForDBusPath(serverId);
    const QVariantMap serverMap = {
        {u"path"_s, path},
        {u"id"_s, serverId},
    };

    PimDataProviderItem item;
    item.id = serverId;
    item.data = serverMap;
    Q_EMIT serverCreated(item);
}

void PimDataProviderAgent::slotCalendarAdded(const Collection &collection)
{
    auto const resourceId = collection.resource();

    if (auto const server = mServers.value(resourceId)) {
        server->addCalendar(collection);
    }
}

void PimDataProviderAgent::slotCalendarUpdated(const Collection &collection)
{
    auto const resourceId = collection.resource();

    if (auto const server = mServers.value(resourceId)) {
        server->updateCalendar(collection);
    }
}

void PimDataProviderAgent::slotCalendarRemoved(const Collection &collection)
{
    auto const resourceId = collection.resource();

    if (auto const server = mServers.value(resourceId)) {
        server->removeCalendar(collection);
    }
}
void PimDataProviderAgent::slotEventAdded(const Item &item, const Collection &collection)
{
    auto const resourceId = collection.resource();
    if (auto const server = mServers.value(resourceId)) {
        server->addEvent(item, collection);
    }
}
void PimDataProviderAgent::slotEventUpdated(const Item &item, const QSet<QByteArray> &partIdentifiers)
{
    auto const resourceId = item.parentCollection().resource();

    if (auto const server = mServers.value(resourceId)) {
        server->updateEvent(item, partIdentifiers);
    }
}
void PimDataProviderAgent::slotEventRemoved(const Item &item)
{
    auto const resourceId = item.parentCollection().resource();

    if (auto const server = mServers.value(resourceId)) {
        server->removeEvent(item);
    }
}
void PimDataProviderAgent::slotEventMoved(const Akonadi::Item &item,
                                          const Akonadi::Collection &collectionSource,
                                          const Akonadi::Collection &collectionDestination)
{
    auto const resourceId = item.parentCollection().resource();

    if (auto const server = mServers.value(resourceId)) {
        server->moveEvent(item, collectionSource, collectionDestination);
    }
}

void PimDataProviderAgent::insertServer(const AgentInstance &instance)
{
    const QString serverId = extractDavUrl(instance);
    auto server = std::make_shared<PimDataProviderServer>(serverId, instance.identifier());
    mServers.insert(instance.identifier(), server);
    connect(server.get(), &PimDataProviderServer::serverFinishedLoading, this, &PimDataProviderAgent::slotServerFinishedLoading);
    mMonitor->setResourceMonitored(instance.identifier().toLatin1());
}

} // namespace Akonadi

AKONADI_AGENT_CORE_MAIN(Akonadi::PimDataProviderAgent)

#include "moc_pimdataprovideragent.cpp"
