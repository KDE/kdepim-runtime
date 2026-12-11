/*
    SPDX-FileCopyrightText: 2026 Kenny Lorin <kenny.lorin@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "pimdataprovidercollection.h"

#include "pimdataprovider_debug.h"
#include "pimdataprovidercalendar.h"

#include <Akonadi/ItemFetchJob>
#include <Akonadi/ItemFetchScope>
#include <QDBusConnection>
#include <qloggingcategory.h>

namespace Akonadi
{
PimDataProviderCollection::PimDataProviderCollection(const QString &serverId, const Collection &collection, const QString &rootPath, QObject *parent)
    : QObject(parent)
    , mId(collection.remoteId())
    , mServerId(serverId)
    , mRootPath(rootPath)
{
    fetchInitialItems(collection);
}

PimDataProviderCollection::~PimDataProviderCollection()
{
    QDBusConnection::sessionBus().unregisterObject(mRootPath);
}

QString PimDataProviderCollection::id() const
{
    return mId;
}

void PimDataProviderCollection::fetchInitialItems(const Collection &collection)
{
    auto job = new ItemFetchJob(collection, this);
    job->fetchScope().fetchFullPayload(true);
    connect(job, &KJob::result, this, &PimDataProviderCollection::slotInitialItemsFetched);
}

void PimDataProviderCollection::slotInitialItemsFetched(KJob *job)
{
    const auto collectionMap = toQVariantMap();
    if (job->error()) {
        qCWarning(PIMDATAPROVIDER_LOG) << "Error fetching initial items: " << job->errorString();
        Q_EMIT collectionFinishedLoading(false, collectionMap);
        return;
    }
    const auto fetchJob = qobject_cast<ItemFetchJob *>(job);
    if (!fetchJob) {
        qCWarning(PIMDATAPROVIDER_LOG()) << "Error fetching initial items : could not get the result of the ItemFetchJob";
        Q_EMIT collectionFinishedLoading(false, collectionMap);
        return;
    }

    initItems(fetchJob->items());

    QDBusConnection::sessionBus().registerObject(mRootPath, this, QDBusConnection::ExportAdaptors);
    Q_EMIT collectionFinishedLoading(true, collectionMap);
}

}
