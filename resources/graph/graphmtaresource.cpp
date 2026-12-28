/*
    SPDX-FileCopyrightText: 2026 Malte Zilinski <malte@zilinski.eu>
    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "graphmtaresource.h"

#include "graph_debug.h"
#include "graphresourceinterface.h"

#include <Akonadi/AgentManager>
#include <Akonadi/ServerManager>
#include <KConfigGroup>
#include <KLocalizedString>
#include <KMime/Message>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <kconfig_version.h>

using namespace Akonadi;
using namespace Qt::Literals::StringLiterals;

GraphMtaResource::GraphMtaResource(const QString &id)
    : Akonadi::ResourceWidgetBase(id)
{
    setNeedsNetwork(true);
}

GraphMtaResource::~GraphMtaResource() = default;

bool GraphMtaResource::connectToMasterResource()
{
    if (mGraphResource) {
        return true;
    }
    // Which receive resource owns the account this transport sends through. Pinned in
    // the config; with a single Graph account the instance is adopted automatically.
    KConfigGroup group(config(), QStringLiteral("General"));
    // Older versions also stored the Akonadi instance, separated by a dot
    const QString pinned = group.readEntry("MasterResource", QString()).section(u'.', 0, 0);

    QStringList candidates;
    const auto instances = AgentManager::self()->instances();
    for (const AgentInstance &instance : instances) {
        if (instance.type().identifier() == "akonadi_graph_resource"_L1
            && QDBusConnection::sessionBus().interface()->isServiceRegistered(
                ServerManager::agentServiceName(ServerManager::Resource, instance.identifier()))) {
            candidates.append(instance.identifier());
        }
    }
    QString identifier;
    if (!pinned.isEmpty()) {
        identifier = pinned;
        if (!candidates.contains(identifier)) {
            qCWarning(GRAPH_LOG) << "configured master resource" << pinned << "is not running";
            return false;
        }
    } else if (candidates.size() == 1) {
        identifier = candidates.constFirst();
        // Remember the choice so a second account added later cannot silently
        // re-route this transport to the wrong mailbox.
        group.writeEntry("MasterResource", identifier);
#if KCONFIG_VERSION >= QT_VERSION_CHECK(6, 33, 0)
        group.syncNow();
#else
        group.sync();
#endif
    } else {
        qCWarning(GRAPH_LOG) << (candidates.isEmpty() ? "no Graph resource is running" : "several Graph resources are running")
                             << "and no MasterResource is configured in" << config()->name();
        return false;
    }

    auto iface = new OrgKdeAkonadiGraphResourceInterface(ServerManager::agentServiceName(ServerManager::Resource, identifier),
                                                         QStringLiteral("/"),
                                                         QDBusConnection::sessionBus(),
                                                         this);
    if (!iface->isValid()) {
        delete iface;
        return false;
    }
    mGraphResource = iface;
    connect(mGraphResource, &OrgKdeAkonadiGraphResourceInterface::messageSent, this, &GraphMtaResource::messageSent);
    return true;
}

void GraphMtaResource::sendItem(const Akonadi::Item &item)
{
    if (!connectToMasterResource()) {
        itemSent(item, TransportFailed, i18n("Unable to connect to master Microsoft 365 (Graph) resource"));
        return;
    }

    std::shared_ptr<KMime::Message> msg;
    if (item.hasPayload<std::shared_ptr<KMime::Message>>()) {
        msg = item.payload<std::shared_ptr<KMime::Message>>();
    }
    if (!msg) {
        itemSent(item, TransportFailed, i18n("Message to be sent has no MIME payload"));
        return;
    }

    // The key is an opaque correlation token for the sendMessage/messageSent D-Bus
    // round trip. Item::id is always set and unique; the remoteId belongs to whichever
    // resource owns the outbox folder and may be empty (unlike in the EWS MTA).
    const QString id = QString::number(item.id());
    mItemHash.insert(id, item);

    /* Exchange re-assembles the message from parsed MIME parts and mangles
     * quoted-printable bodies (KMail's preferred encoding) in the process.
     * Force base64 on all parts — same workaround as the EWS MTA. */
    if (msg->contents().isEmpty()) {
        msg->changeEncoding(KMime::Headers::CEbase64);
        msg->contentTransferEncoding(KMime::CreatePolicy::Create)->setEncoding(KMime::Headers::CEbase64);
    } else {
        const auto contents = msg->contents();
        for (KMime::Content *content : contents) {
            content->changeEncoding(KMime::Headers::CEbase64);
            content->contentTransferEncoding(KMime::CreatePolicy::Create)->setEncoding(KMime::Headers::CEbase64);
        }
    }
    msg->assemble();

    mGraphResource->sendMessage(id, msg->encodedContent(KMime::NewlineType::CRLF));
}

void GraphMtaResource::messageSent(const QString &id, const QString &error)
{
    const auto it = mItemHash.constFind(id);
    if (it == mItemHash.constEnd()) {
        return;
    }
    itemSent(*it, error.isEmpty() ? TransportSucceeded : TransportFailed, error);
    mItemHash.erase(it);
}

AKONADI_RESOURCE_MAIN(GraphMtaResource)

#include "moc_graphmtaresource.cpp"
