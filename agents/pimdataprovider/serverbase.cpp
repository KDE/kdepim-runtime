/*
    SPDX-FileCopyrightText: 2026 Kenny Lorin <kenny.lorin@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "serverbase.h"

#include "pimdataprovider_debug.h"

#include <Akonadi/CollectionFetchJob>
#include <Akonadi/CollectionFetchScope>
#include <QDBusConnection>
#include <qloggingcategory.h>

namespace Akonadi
{
ServerBase::ServerBase(const QString &serverId, const QString &rootPath, const QStringList &supportedMimeTypes, const QString &resourceId, QObject *parent)
    : QObject(parent)
    , mServerId(serverId)
    , mSupportedMimeTypes(supportedMimeTypes)
    , mRootPath(rootPath)
{
    fetchInitialCollections(resourceId);
}

ServerBase::~ServerBase()
{
    QDBusConnection::sessionBus().unregisterObject(mRootPath);
}

QString ServerBase::id() const
{
    return mServerId;
}

QList<QVariantMap> ServerBase::getCollections() const
{
    QList<QVariantMap> result;
    result.reserve(mCollections.size());
    for (const auto &collection : mCollections) {
        result.append(collection->toQVariantMap());
    }
    return result;
}

void ServerBase::addCollection(const Collection &collection)
{
    if (!collectionSupported(collection)) {
        return;
    }
    if (mCollections.contains(collection.remoteId())) {
        return;
    }

    const auto &mappedCollection = createServerCollection(collection);

    mCollections.insert(collection.remoteId(), mappedCollection);
    connect(mappedCollection.get(), &PimDataProviderCollection::collectionFinishedLoading, this, &ServerBase::slotCollectionFinishedLoading);
}

void ServerBase::updateCollection(const Collection &collection)
{
    if (!collectionSupported(collection)) {
        return;
    }
    const auto actualCollection = mCollections.value(collection.remoteId());
    if (!actualCollection) {
        return;
    }

    const auto mappedCollection = createServerCollection(collection);
    mCollections.insert(collection.remoteId(), mappedCollection);

    PimDataProviderItem item;
    item.id = mServerId;
    item.data = mappedCollection->toQVariantMap();

    Q_EMIT collectionChanged(item);
}

void ServerBase::removeCollection(const Collection &collection)
{
    if (const auto actualCollection = mCollections.take(collection.remoteId())) {
        Q_EMIT collectionDeleted(mServerId, actualCollection->id());
    }
}

void ServerBase::addItem(const Item &item, const Collection &collection)
{
    if (auto const actualCollection = mCollections.value(collection.remoteId())) {
        actualCollection->addItem(item, collection);
    }
}

void ServerBase::updateItem(const Item &item, const QSet<QByteArray> &partIdentifiers)
{
    if (auto const actualCollection = mCollections.value(item.parentCollection().remoteId())) {
        actualCollection->updateItem(item, partIdentifiers);
    }
}

void ServerBase::removeItem(const Item &item)
{
    if (auto const actualCollection = mCollections.value(item.parentCollection().remoteId())) {
        actualCollection->removeItem(item);
    }
}

void ServerBase::moveItem(const Item &item, const Collection &collectionSource, const Collection &collectionDestination)
{
    auto const sourceCollection = mCollections.value(collectionSource.remoteId());
    auto const destinationCollection = mCollections.value(collectionDestination.remoteId());
    if (sourceCollection && destinationCollection) {
        sourceCollection->removeItem(item);
        destinationCollection->addItem(item, collectionDestination);
    }
}

void ServerBase::fetchInitialCollections(const QString &resourceId)
{
    const auto fetchJob = new CollectionFetchJob(Collection::root(), CollectionFetchJob::Recursive, this);
    fetchJob->fetchScope().setResource(resourceId);
    fetchJob->fetchScope().setContentMimeTypes(mSupportedMimeTypes);
    connect(fetchJob, &CollectionFetchJob::result, this, &ServerBase::slotInitialCollectionsFetched);
}

void ServerBase::slotInitialCollectionsFetched(KJob *job)
{
    if (job->error()) {
        qCWarning(PIMDATAPROVIDER_LOG()) << "Error fetching initial calendars: " << job->errorString();
        Q_EMIT serverFinishedLoading(false, mServerId);
        return;
    }
    const auto fetchJob = qobject_cast<CollectionFetchJob *>(job);
    if (!fetchJob) {
        qCWarning(PIMDATAPROVIDER_LOG()) << "Error fetching initial calendars : could not get the result of the CollectionFetchJob";
        Q_EMIT serverFinishedLoading(false, mServerId);
        return;
    }

    for (const Collection &fetchedCollection : fetchJob->collections()) {
        if (!collectionSupported(fetchedCollection)) {
            continue;
        }

        const auto collection = createServerCollection(fetchedCollection);
        mCollections.insert(fetchedCollection.remoteId(), collection);
        connect(collection.get(), &PimDataProviderCollection::collectionFinishedLoading, this, &ServerBase::slotCollectionFinishedLoading);
    }

    QDBusConnection::sessionBus().registerObject(mRootPath, this, QDBusConnection::ExportAdaptors);
    Q_EMIT serverFinishedLoading(true, mServerId); // TODO: this might emit before all calendars
}

bool ServerBase::collectionSupported(const Collection &collection) const
{
    const QStringList contentMimeTypes = collection.contentMimeTypes();
    return std::ranges::any_of(mSupportedMimeTypes, [&contentMimeTypes](const QString &mime) {
        return contentMimeTypes.contains(mime);
    });
}

void ServerBase::slotCollectionFinishedLoading(bool loadSucceeded, const QVariantMap &collectionMap)
{
    if (!loadSucceeded) {
        mCollections.remove(collectionMap.value(QStringLiteral("id")).toString());
        return;
    }
    PimDataProviderItem item;
    item.id = mServerId;
    item.data = collectionMap;

    Q_EMIT collectionCreated(item);
}
}
