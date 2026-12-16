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

using namespace Qt::Literals::StringLiterals;

namespace Akonadi
{
ContactServerManager::ContactServerManager(const QString &id, QObject *parent)
    : ManagerBase(QStringLiteral("org.pim.dataprovider.Contact1.") + id, QStringLiteral("/org/pim/dataprovider/Contact/"), parent)
{
    new ContactManagementAdaptor(this);
}

PimDataProviderItemList ContactServerManager::getContacts() const
{
    PimDataProviderItemList result;
    for (const auto &server : mServers) {
        for (const auto &map : dynamic_cast<ContactServer *>(server.get())->getContacts()) {
            result.emplace_back(server->id(), map);
        }
    }
    return result;
}

void ContactServerManager::insertServer(const AgentInstance &instance)
{
    const QString serverId = extractUrl(instance);
    auto server = std::make_shared<ContactServer>(serverId, instance.identifier());
    mServers.insert(instance.identifier(), server);
    connect(server.get(), &ContactServer::serverFinishedLoading, this, &ContactServerManager::slotServerFinishedLoading);
    mMonitor->setResourceMonitored(instance.identifier().toLatin1());
}

QString ContactServerManager::extractUrl(const AgentInstance &instance)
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

bool ContactServerManager::supportsInstance(const AgentInstance &instance)
{
    return Helpers::isResource(instance)
        && (instance.type().mimeTypes().contains(KContacts::Addressee::mimeType())
            || instance.type().mimeTypes().contains(KContacts::ContactGroup::mimeType()));
}

} // namespace Akonadi

#include "moc_contactservermanager.cpp"
