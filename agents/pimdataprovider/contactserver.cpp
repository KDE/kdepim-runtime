/*
    SPDX-FileCopyrightText: 2026 Kenny Lorin <kenny.lorin@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "contactserver.h"
#include "contactserveradaptor.h"
#include "pimdataprovidercontact.h"
#include "serverbase.h"

#include <Akonadi/CollectionFetchJob>

#include <KContacts/Addressee>
#include <KContacts/ContactGroup>

namespace Akonadi
{
ContactServer::ContactServer(const QString &serverId, const QString &resourceId, QObject *parent)
    : ServerBase(serverId,
                 QStringLiteral("/org/pim/dataprovider/Contact/Servers/") + encodeForDBusPath(serverId),
                 {KContacts::Addressee::mimeType(), KContacts::ContactGroup::mimeType()},
                 resourceId,
                 parent)
{
    new ContactServerAdaptor(this);

    // re-route base class' signals to signals with proper name according to xml
    connect(this, &ServerBase::collectionCreated, this, [this](const PimDataProviderItem &collection) {
        Q_EMIT contactCreated(collection);
    });
    connect(this, &ServerBase::collectionChanged, this, [this](const PimDataProviderItem &collection) {
        Q_EMIT contactChanged(collection);
    });
    connect(this, &ServerBase::collectionDeleted, this, [this](const QString &serverId, const QString &contactId) {
        Q_EMIT contactDeleted(serverId, contactId);
    });
}

QList<QVariantMap> ContactServer::getContacts() const
{
    return getCollections();
}

std::shared_ptr<PimDataProviderCollection> ContactServer::createServerCollection(const Collection &collection)
{
    return std::make_shared<PimDataProviderContact>(mServerId,
                                                    mRootPath + QStringLiteral("/Contact/") + encodeForDBusPath(collection.remoteId()),
                                                    collection,
                                                    this);
}

} // namespace Akonadi

#include "moc_contactserver.cpp"
