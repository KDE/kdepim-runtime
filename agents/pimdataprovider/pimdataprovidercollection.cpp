/*
    SPDX-FileCopyrightText: 2026 Kenny Lorin <kenny.lorin@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "pimdataprovidercollection.h"

#include "pimdataprovider_debug.h"
#include "pimdataprovidercalendar.h"

#include <Akonadi/CollectionColorAttribute>
#include <Akonadi/EntityDisplayAttribute>
#include <Akonadi/ItemFetchJob>
#include <Akonadi/ItemFetchScope>
#include <QDBusConnection>
#include <qloggingcategory.h>

namespace Akonadi
{
namespace
{
QString getCollectionName(const Collection &collection)
{
    auto name = collection.name();
    const auto displayNameAttribute = collection.attribute<EntityDisplayAttribute>();
    if (displayNameAttribute && !displayNameAttribute->displayName().isEmpty()) {
        name = displayNameAttribute->displayName();
    }
    return name;
}

QString getCollectionColor(const Collection &collection)
{
    QString color;
    const auto colorAttribute = collection.attribute<CollectionColorAttribute>();
    if (colorAttribute && colorAttribute->color().isValid()) {
        color = colorAttribute->color().name(QColor::HexArgb);
    }
    return color;
}
}

PimDataProviderCollection::PimDataProviderCollection(const QString &serverId, const Collection &collection, const QString &rootPath, QObject *parent)
    : QObject(parent)
    , mId(collection.remoteId())
    , mName(getCollectionName(collection))
    , mColor(getCollectionColor(collection))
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

QString PimDataProviderCollection::name() const
{
    return mName;
}

QString PimDataProviderCollection::color() const
{
    return mColor;
}

void PimDataProviderCollection::setName(const QString &name)
{
    mName = name;
}

void PimDataProviderCollection::setColor(const QString &color)
{
    mColor = color;
}

QVariantMap PimDataProviderCollection::toQVariantMap() const
{
    QVariantMap map;
    map.insert(QStringLiteral("path"), mRootPath);
    map.insert(QStringLiteral("id"), id());
    map.insert(QStringLiteral("name"), name());
    map.insert(QStringLiteral("color"), color());
    return map;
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
