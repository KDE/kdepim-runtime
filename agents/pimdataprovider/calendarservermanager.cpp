/*
    SPDX-FileCopyrightText: 2026 Noham Devillers <noham.devillers@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "calendarservermanager.h"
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

static bool supportsEvents(const AgentInstance &instance)
{
    const auto type = instance.type();
    return type.capabilities().contains(QStringLiteral("Resource")) && type.mimeTypes().contains(KCalendarCore::Event::eventMimeType());
}

CalendarServerManager::CalendarServerManager(const QString &id, QObject *parent)
    : QObject(parent)
    , mMonitor(new Monitor(this))
{
    const QString service = QStringLiteral("org.pim.dataprovider.Calendar1.") + id;
    QDBusConnection::sessionBus().registerService(service);

    registerPimDataProviderDBusTypes();
    new ManagementAdaptor(this);

    connect(AgentManager::self(), &AgentManager::instanceAdded, this, &CalendarServerManager::slotServerAdded);
    connect(AgentManager::self(), &AgentManager::instanceRemoved, this, &CalendarServerManager::slotServerRemoved);

    mMonitor->fetchCollection(true);
    mMonitor->itemFetchScope().fetchFullPayload(true);

    connect(mMonitor, &Monitor::collectionAdded, this, &CalendarServerManager::slotCalendarAdded);
    connect(mMonitor, qOverload<const Collection &>(&Monitor::collectionChanged), this, &CalendarServerManager::slotCalendarUpdated);
    connect(mMonitor, &Monitor::collectionRemoved, this, &CalendarServerManager::slotCalendarRemoved);
    connect(mMonitor, &Monitor::itemAdded, this, &CalendarServerManager::slotEventAdded);
    connect(mMonitor, &Monitor::itemChanged, this, &CalendarServerManager::slotEventUpdated);
    connect(mMonitor, &Monitor::itemRemoved, this, &CalendarServerManager::slotEventRemoved);
    connect(mMonitor, &Monitor::itemMoved, this, &CalendarServerManager::slotEventMoved);

    // Get the list of already registered Dav servers
    const AgentInstance::List instances = AgentManager::self()->instances();
    for (const AgentInstance &instance : instances) {
        if (supportsEvents(instance)) {
            insertServer(instance);
        }
    }
    QDBusConnection::sessionBus().registerObject(QStringLiteral("/org/pim/dataprovider/Calendar/Management"), this, QDBusConnection::ExportAdaptors);
}

CalendarServerManager::~CalendarServerManager()
{
    QDBusConnection::sessionBus().unregisterObject(QStringLiteral("/org/pim/dataprovider/Calendar/Management/"));
}

QList<QVariantMap> CalendarServerManager::getServers() const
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

PimDataProviderItemList CalendarServerManager::getCalendars() const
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

void CalendarServerManager::slotServerAdded(const AgentInstance &instance)
{
    if (!supportsEvents(instance)) {
        return;
    }
    if (mServers.contains(instance.identifier())) {
        return;
    }
    insertServer(instance);
}

void CalendarServerManager::slotServerRemoved(const AgentInstance &instance)
{
    if (auto server = mServers.take(instance.identifier())) {
        Q_EMIT serverDeleted(extractDavUrl(instance));
    }
}

void CalendarServerManager::slotServerFinishedLoading(bool loadSucceeded, const QString &serverId)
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

void CalendarServerManager::slotCalendarAdded(const Collection &collection)
{
    auto const resourceId = collection.resource();

    if (auto const server = mServers.value(resourceId)) {
        server->addCalendar(collection);
    }
}

void CalendarServerManager::slotCalendarUpdated(const Collection &collection)
{
    auto const resourceId = collection.resource();

    if (auto const server = mServers.value(resourceId)) {
        server->updateCalendar(collection);
    }
}

void CalendarServerManager::slotCalendarRemoved(const Collection &collection)
{
    auto const resourceId = collection.resource();

    if (auto const server = mServers.value(resourceId)) {
        server->removeCalendar(collection);
    }
}
void CalendarServerManager::slotEventAdded(const Item &item, const Collection &collection)
{
    auto const resourceId = collection.resource();
    if (auto const server = mServers.value(resourceId)) {
        server->addEvent(item, collection);
    }
}
void CalendarServerManager::slotEventUpdated(const Item &item, const QSet<QByteArray> &partIdentifiers)
{
    auto const resourceId = item.parentCollection().resource();

    if (auto const server = mServers.value(resourceId)) {
        server->updateEvent(item, partIdentifiers);
    }
}
void CalendarServerManager::slotEventRemoved(const Item &item)
{
    auto const resourceId = item.parentCollection().resource();

    if (auto const server = mServers.value(resourceId)) {
        server->removeEvent(item);
    }
}
void CalendarServerManager::slotEventMoved(const Item &item, const Collection &collectionSource, const Collection &collectionDestination)
{
    auto const resourceId = item.parentCollection().resource();

    if (auto const server = mServers.value(resourceId)) {
        server->moveEvent(item, collectionSource, collectionDestination);
    }
}

void CalendarServerManager::insertServer(const AgentInstance &instance)
{
    const QString serverId = extractDavUrl(instance);
    auto server = std::make_shared<PimDataProviderServer>(serverId, instance.identifier());
    mServers.insert(instance.identifier(), server);
    connect(server.get(), &PimDataProviderServer::serverFinishedLoading, this, &CalendarServerManager::slotServerFinishedLoading);
    mMonitor->setResourceMonitored(instance.identifier().toLatin1());
}

} // namespace Akonadi

#include "moc_pimdataprovideragent.cpp"
