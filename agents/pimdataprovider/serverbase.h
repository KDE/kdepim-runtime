/*
    SPDX-FileCopyrightText: 2026 Kenny Lorin <kenny.lorin@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#pragma once

#include "pimdataprovider_types.h"
#include "pimdataprovidercollection.h"

#include <Akonadi/Collection>
#include <Akonadi/Item>
#include <QObject>

namespace Akonadi
{
class ServerBase : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString id READ id)

public:
    explicit ServerBase(const QString &serverId,
                        const QString &rootPath,
                        const QStringList &supportedMimeTypes,
                        const QString &resourceId,
                        QObject *parent = nullptr);
    ~ServerBase() override;

    ServerBase(const ServerBase &) = delete;
    ServerBase &operator=(const ServerBase &) = delete;
    ServerBase(ServerBase &&) = delete;
    ServerBase &operator=(ServerBase &&) = delete;

    [[nodiscard]] QString id() const;

    QList<QVariantMap> getCollections() const;

    void addCollection(const Collection &collection);
    void updateCollection(const Collection &collection);
    void removeCollection(const Collection &collection);

    void addItem(const Item &item, const Collection &collection);
    void updateItem(const Item &item, const QSet<QByteArray> &partIdentifiers);
    void removeItem(const Item &item);
    void moveItem(const Item &item, const Collection &collectionSource, const Collection &collectionDestination);

Q_SIGNALS:
    void collectionCreated(const PimDataProviderItem &collection);
    void collectionChanged(const PimDataProviderItem &collection);
    void collectionDeleted(const QString &serverId, const QString &calendarId);

    void serverFinishedLoading(bool loadSucceeded, const QString &serverId);

protected:
    void slotCollectionFinishedLoading(bool loadSucceeded, const QVariantMap &collectionMap);

    virtual void initItemsFromCollections(
        const Collection::List &collections) = 0; // callback to allow mapping collections to the server's internal state of calendars/contacts

    virtual std::shared_ptr<PimDataProviderCollection>
    createServerCollection(const Collection &collection) = 0; // extracts attributes to create a PimDataProviderCalendar or PimDataProviderContact
    virtual QVariantMap
    getCollectionUpdates(const Collection &collection,
                         PimDataProviderCollection &targetCollection) = 0; // returns a map with the new fields from the servercollection to put inside the
                                                                           // collectionMap to emit collectionChanged // TODO: rename

    QString mServerId;
    QMap<QString, std::shared_ptr<PimDataProviderCollection>> mCollections;

    const QStringList mSupportedMimeTypes;
    const QString mRootPath;

private:
    void fetchInitialCollections(const QString &resourceId);

    void slotInitialCollectionsFetched(KJob *job);
};
}
