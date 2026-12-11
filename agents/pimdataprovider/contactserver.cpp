/*
    SPDX-FileCopyrightText: 2026 Kenny Lorin <kenny.lorin@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "contactserver.h"
#include "contactserveradaptor.h"
#include "pimdataprovider_debug.h"

#include <Akonadi/CollectionColorAttribute>
#include <Akonadi/CollectionFetchJob>
#include <Akonadi/CollectionFetchScope>
#include <Akonadi/EntityDisplayAttribute>

#include <QColor>
#include <QDBusConnection>

namespace Akonadi
{
ContactServer::ContactServer(const QString &serverId, const QString &resourceId, QObject *parent)
    : QObject(parent)
    , mServerId(serverId)
{
    Q_UNUSED(resourceId);
    new ContactServerAdaptor(this);
    //
    // // Get the list of already registered Contacts
    // auto fetchJob = new CollectionFetchJob(Collection::root(), CollectionFetchJob::Recursive, this);
    // fetchJob->fetchScope().setResource(ressourceId);
    // fetchJob->fetchScope().setContentMimeTypes({KContactCore::Event::eventMimeType()}); // TODO
    // connect(fetchJob, &CollectionFetchJob::result, this, &ContactServer::slotInitialContactsFetched);
}

ContactServer::~ContactServer()
{
    // const QString path = QStringLiteral("/org/pim/dataprovider/Contact/Servers/") + encodeForDBusPath(mServerId);
    // QDBusConnection::sessionBus().unregisterObject(path);
}

QString ContactServer::id() const
{
    return mServerId;
}

QList<QVariantMap> ContactServer::getContacts() const
{
    return {};
}

void ContactServer::slotInitialContactsFetched(KJob *job)
{
    Q_UNUSED(job);
}

void ContactServer::slotContactFinishedLoading(bool loadSucceeded, const QVariantMap &contactMap)
{
    Q_UNUSED(loadSucceeded);
    Q_UNUSED(contactMap);
}

} // namespace Akonadi

#include "moc_contactserver.cpp"
