/*
    SPDX-FileCopyrightText: 2009 Grégory Oestreicher <greg@kamago.net>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include <memory>

#include "settings.h"
#include "task/resourcetask.h"

#include <Akonadi/AccountBase>
#include <Akonadi/FreeBusyProviderBase>
#include <Akonadi/ResourceWidgetBase>
#include <KDAV/DavCollection>
#include <KDAV/DavItem>

class DavState;
class DavItemCache;
class DavFreeBusyHandler;
class KNotification;

#include <QPointer>
#include <QSet>

class DavGroupwareResource : public Akonadi::ResourceWidgetBase,
                             public Akonadi::AgentBase::ObserverV3,
                             public Akonadi::FreeBusyProviderBase,
                             public Akonadi::AgentBase::TagObserver,
                             public Akonadi::AccountBase
{
    Q_OBJECT

public:
    explicit DavGroupwareResource(const QString &id);
    ~DavGroupwareResource() override;

    void cleanup() override;

    QDateTime lastCacheUpdate() const override;
    void canHandleFreeBusy(const QString &email) const override;
    void retrieveFreeBusy(const QString &email, const QDateTime &start, const QDateTime &end) override;

    void initAccount() override;

    Settings *settings() const;
    DavState *state() const;

private Q_SLOTS:
    void createInitialCache();
    void initialRetrieveCollections();
    void onCreateInitialCacheReady(KJob *);

protected:
    using ResourceBase::retrieveItems; // Suppress -Woverload-virtual

protected Q_SLOTS:
    void retrieveCollections() override;
    void retrieveItems(const Akonadi::Collection &collection) override;
    bool retrieveItem(const Akonadi::Item &item, const QSet<QByteArray> &parts) override;

protected:
    void doSetOnline(bool online) override;

public:
    void collectionAdded(const Akonadi::Collection &collection, const Akonadi::Collection &parent) override;
    void collectionRemoved(const Akonadi::Collection &collection) override;
    void collectionChanged(const Akonadi::Collection &collection, const QSet<QByteArray> &parts) override;
    void collectionMoved(const Akonadi::Collection &collection,
                         const Akonadi::Collection &collectionSource,
                         const Akonadi::Collection &collectionDestination) override;

    void itemAdded(const Akonadi::Item &item, const Akonadi::Collection &collection) override;
    void itemChanged(const Akonadi::Item &item, const QSet<QByteArray> &parts) override;
    void itemsRemoved(const Akonadi::Item::List &items) override;
    void itemsTagsChanged(const Akonadi::Item::List &items, const QSet<Akonadi::Tag> &addedTags, const QSet<Akonadi::Tag> &removedTags) override;
    void itemsMoved(const Akonadi::Item::List &items, const Akonadi::Collection &collectionSrc, const Akonadi::Collection &collectionDst) override;

private:
    enum ItemFetchUpdateType {
        ItemUpdateNone,
        ItemUpdateAdd,
        ItemUpdateChange,
        ItemUpdateCreated,
    };

    KJob *createRetrieveCollectionsJob();
    void onReloadConfig();
    void onCollectionAddedFinished(KJob *job);
    void onCollectionRemovedFinished(KJob *);
    void onCollectionChangedFinished(KJob *job, const Akonadi::Collection &collection);

    void onHandlesFreeBusy(const QString &email, bool handles);
    void onFreeBusyRetrieved(const QString &email, const QString &freeBusy, bool success, const QString &errorText);

    void onRetrieveCollectionFinished(KJob *job, const Akonadi::Collection &oldCollection);
    void onRetrieveCollectionsFinished(KJob *);
    void onRetrieveItemsFinished(const Akonadi::Collection &collection, const KDAV::DavItem::List &changedDavItems, const QStringList &deletedDavItems);

    void onMultigetFinished(KJob *);
    void startMultigetChunks(const KDAV::DavUrl &davUrl,
                             const Akonadi::Collection &collection,
                             const QStringList &allRids,
                             const Akonadi::Item::List &allItems,
                             int offset,
                             const Akonadi::Item::List &accumulated);
    void onRetrieveItemFinished(KJob *);

    /**
     * Called when a new item has been fetched from the backend.
     *
     * @param job The job that fetched the item
     * @param updateType The type of update that triggered this call. The task notification sent
     *        sent to Akonadi will depend on this flag.
     */
    void onItemFetched(KJob *job, ItemFetchUpdateType updateType);
    void onItemRefreshed(KJob *job);

    void onItemAddedPrepared(KJob *);
    void onItemAddedFinished(KJob *);
    void onItemChangePrepared(KJob *);
    void onItemChangedFinished(KJob *);
    void onItemExceptionsDeleteFinished(KJob *job);

    void onCollectionDiscovered(KDAV::Protocol protocol, const QString &collectionUrl, const QString &configuredUrl);
    void onConflictModifyJobFinished(KJob *job);
    void onDeletedItemRecreated(KJob *job);

    void doItemAdd(const Akonadi::Item &item, const Akonadi::Collection &collection);
    void doItemChange(const Akonadi::Item &item, const Akonadi::Item::List &dependentItems = Akonadi::Item::List());

    void handleConflict(const Akonadi::Item &localItem,
                        const Akonadi::Item::List &localDependentItems,
                        const KDAV::DavItem &remoteItem,
                        bool isLocalRemoval,
                        int responseCode);

    bool configurationIsValid();
    /**
     * Defers the current change, to send it again later, and notifies the user.
     * @p changeName names what the change is about (e.g. an event's summary), if known.
     * @p isAddition tells that the change adds an item or a collection, which deleting it locally discards.
     */
    void retryAfterFailure(const QString &errorMessage, const QString &changeName = QString(), bool isAddition = false);
    void listItemsForCollection(const KDAV::DavUrl &davUrl, const Akonadi::Collection &collection);
    void syncItemsForCollection(const KDAV::DavUrl &davUrl, const Akonadi::Collection &collection);

public:
    enum class SyncMethod {
        None = 0,
        Default = 1,
        SyncToken = 2,
    };

private:
    SyncMethod
    computeSyncMethod(const QString &remoteId, const QString &oldSyncToken, const QString &newSyncToken, const QString &oldCTag, const QString &newCTag) const;
    SyncMethod identifySyncMethod(const Akonadi::Collection &collection) const;
    /*!
     * Modifies in Akonadi the collections' local sync attributes by applying it's remote sync attributes
     * @return true if the CollectionModifyJob was created
     */
    bool modifyCollectionSyncAttributesWithRemote(Akonadi::Collection &collection);
    bool modifyCollectionSyncAttributesWithRemote(const Akonadi::Collection &collection);

    /**
     * Collections which only support one mime type have an icon indicating what they support.
     */
    static void setCollectionIcon(Akonadi::Collection &collection);
    QString iconForDavUrl(const KDAV::DavUrl &davUrl);

    ResourceStateInterface::Ptr createTaskResource();

private:
    friend class ResourceState;

    Akonadi::Collection mDavCollectionRoot;
    QMap<QString, std::shared_ptr<DavItemCache>> mDavItemCache;
    QPointer<KNotification> mRetryNotification;
    // collections retrieved by retrieveCollections that have yet to get their items retrieved in retrieveItems
    QSet<QString> mRetrievedCollections;
    DavFreeBusyHandler *const mFreeBusyHandler;
    bool mSyncErrorNotified = false;
    mutable Settings *mSettings = nullptr;
    mutable DavState *mState = nullptr;
};
