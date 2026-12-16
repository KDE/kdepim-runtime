/*
    SPDX-FileCopyrightText: 2026 Kenny Lorin <kenny.lorin@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "contactservermanager.h"
#include "contactmanagementadaptor.h"
#include "contactserver.h"
#include "helpers.h"

#include <KConfigGroup>
#include <KContacts/Addressee>
#include <KContacts/ContactGroup>
#include <KSharedConfig>

#include <Akonadi/AgentManager>
#include <Akonadi/ItemFetchScope>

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
        if (parts.size() >= 3 && !parts.at(1).compare("CardDav"_L1, Qt::CaseInsensitive) && !parts.at(2).isEmpty()) {
            Q_ASSERT(davUrl.isEmpty());
            davUrl = parts.at(2);
        }
    }
    return davUrl.isEmpty() ? instance.identifier() : davUrl;
}

static bool supportsContact(const AgentInstance &instance)
{
    return Helpers::isResource(instance)
        && (instance.type().mimeTypes().contains(KContacts::Addressee::mimeType())
            || instance.type().mimeTypes().contains(KContacts::ContactGroup::mimeType()));
}

ContactServerManager::ContactServerManager(const QString &id, QObject *parent)
    : QObject(parent)
    , mMonitor(new Monitor(this))
{
    const QString service = QStringLiteral("org.pim.dataprovider.Contact1.") + id;
    QDBusConnection::sessionBus().registerService(service);

    new ContactManagementAdaptor(this);

    connect(AgentManager::self(), &AgentManager::instanceAdded, this, &ContactServerManager::slotServerAdded);
    connect(AgentManager::self(), &AgentManager::instanceRemoved, this, &ContactServerManager::slotServerRemoved);

    mMonitor->fetchCollection(true);
    mMonitor->itemFetchScope().fetchFullPayload(true);

    // TODO: following
    connect(mMonitor, &Monitor::collectionAdded, this, &ContactServerManager::slotCollectionAdded);
    connect(mMonitor, qOverload<const Collection &>(&Monitor::collectionChanged), this, &ContactServerManager::slotCollectionUpdated);
    connect(mMonitor, &Monitor::collectionRemoved, this, &ContactServerManager::slotCollectionRemoved);
    connect(mMonitor, &Monitor::itemAdded, this, &ContactServerManager::slotContactAdded);
    connect(mMonitor, &Monitor::itemChanged, this, &ContactServerManager::slotContactUpdated);
    connect(mMonitor, &Monitor::itemRemoved, this, &ContactServerManager::slotContactRemoved);
    connect(mMonitor, &Monitor::itemMoved, this, &ContactServerManager::slotContactMoved);

    // Get the list of already registered Dav servers
    const AgentInstance::List instances = AgentManager::self()->instances();
    for (const AgentInstance &instance : instances) {
        if (supportsContact(instance)) {
            insertServer(instance);
        }
    }
    QDBusConnection::sessionBus().registerObject(QStringLiteral("/org/pim/dataprovider/Contact/Management"), this, QDBusConnection::ExportAdaptors);
}

ContactServerManager::~ContactServerManager()
{
    QDBusConnection::sessionBus().unregisterObject(QStringLiteral("/org/pim/dataprovider/Contact/Management/"));
}

QList<QVariantMap> ContactServerManager::getServers() const
{
    QList<QVariantMap> result;
    result.reserve(mServers.size());
    for (const auto &server : mServers) {
        const QString path = QStringLiteral("/org/pim/dataprovider/Contact/Servers/") + encodeForDBusPath(server->id());
        result.emplaceBack(QVariantMap{
            {QStringLiteral("path"), path},
            {QStringLiteral("id"), server->id()},
        });
    }
    return result;
}

PimDataProviderItemList ContactServerManager::getContacts() const
{
    PimDataProviderItemList result;
    for (const auto &server : mServers) {
        const auto contactMaps = server->getContacts();
        for (const auto &map : contactMaps) {
            result.emplace_back(server->id(), map);
        }
    }
    return result;
}

void ContactServerManager::slotServerAdded(const AgentInstance &instance)
{
    if (!supportsContact(instance)) {
        return;
    }
    if (mServers.contains(instance.identifier())) {
        return;
    }
    insertServer(instance);
}

void ContactServerManager::slotServerRemoved(const AgentInstance &instance)
{
    if (auto server = mServers.take(instance.identifier())) {
        Q_EMIT serverDeleted(extractDavUrl(instance));
    }
}

void ContactServerManager::slotServerFinishedLoading(bool loadSucceeded, const QString &serverId)
{
    if (!loadSucceeded) {
        mServers.remove(serverId);
        return;
    }
    const QString path = QStringLiteral("/org/pim/dataprovider/Contact/Servers/") + encodeForDBusPath(serverId);
    const QVariantMap serverMap = {
        {u"path"_s, path},
        {u"id"_s, serverId},
    };

    PimDataProviderItem item;
    item.id = serverId;
    item.data = serverMap;
    Q_EMIT serverCreated(item);
}

void ContactServerManager::insertServer(const AgentInstance &instance)
{
    const QString serverId = extractDavUrl(instance);
    auto server = std::make_shared<ContactServer>(serverId, instance.identifier());
    mServers.insert(instance.identifier(), server);
    connect(server.get(), &ContactServer::serverFinishedLoading, this, &ContactServerManager::slotServerFinishedLoading);
    mMonitor->setResourceMonitored(instance.identifier().toLatin1());
}

void ContactServerManager::slotCollectionAdded(const Collection &collection)
{
    if (const auto server = mServers.value(collection.resource())) {
        server->addCollection(collection);
    }
}

void ContactServerManager::slotCollectionUpdated(const Collection &collection)
{
    if (auto const server = mServers.value(collection.resource())) {
        server->updateCollection(collection);
    }
}

void ContactServerManager::slotCollectionRemoved(const Collection &collection)
{
    if (auto const server = mServers.value(collection.resource())) {
        server->removeCollection(collection);
    }
}

void ContactServerManager::slotContactAdded(const Item &item, const Collection &collection)
{
    if (auto const server = mServers.value(collection.resource())) {
        server->addItem(item, collection);
    }
}

void ContactServerManager::slotContactUpdated(const Item &item, const QSet<QByteArray> &partIdentifiers)
{
    if (auto const server = mServers.value(item.parentCollection().resource())) {
        server->updateItem(item, partIdentifiers);
    }
}

void ContactServerManager::slotContactRemoved(const Item &item)
{
    if (auto const server = mServers.value(item.parentCollection().resource())) {
        server->removeItem(item);
    }
}

void ContactServerManager::slotContactMoved(const Item &item, const Collection &collectionSource, const Collection &collectionDestination)
{
    if (auto const server = mServers.value(item.parentCollection().resource())) {
        server->moveItem(item, collectionSource, collectionDestination);
    }
}

} // namespace Akonadi

#include "moc_contactservermanager.cpp"
