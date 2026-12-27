/*
   SPDX-FileCopyrightText: 2011-2013 Daniel Vrátil <dvratil@redhat.com>
   SPDX-FileCopyrightText: 2015-2020 Daniel Vrátil <dvratil@kde.org>
   SPDX-FileCopyrightText: 2020 Igor Pobiko <igor.poboiko@gmail.com>

   SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "googleresource.h"
#include "googleresource_debug.h"
#include "googleresourcestate.h"
#include "googlescopes.h"
#include "settingsadaptor.h"

#include "personhandler.h"
#include "taskhandler.h"

#include "defaultreminderattribute.h"

#include <Akonadi/AttributeFactory>
#include <Akonadi/CachePolicy>
#include <Akonadi/ChangeRecorder>
#include <Akonadi/CollectionColorAttribute>
#include <Akonadi/CollectionFetchScope>
#include <Akonadi/EntityDisplayAttribute>
#include <Akonadi/ItemFetchScope>
#include <Akonadi/TagFetchScope>

#include <KCalendarCore/Event>

#include <KLocalizedString>
#include <KNotification>

#include <KGAPI/Account>
#include <KGAPI/AccountInfo>
#include <KGAPI/AccountInfoFetchJob>
#include <KGAPI/AuthJob>
#include <KGAPI/Tasks/TaskListFetchJob>

#include <QPointer>

#include <algorithm>
#include <memory>
#include <utility>

#include <qt6keychain/keychain.h>
using namespace QKeychain;

#define CALENDARS_PROPERTY "_KGAPI2CalendarPtr"
#define ROOT_COLLECTION_REMOTEID QStringLiteral("RootCollection")

using namespace Qt::Literals;

using namespace KGAPI2;
using namespace Akonadi;

namespace
{
constexpr auto authRetried = "_googleAuthRetried";

bool accountIsValid(const KGAPI2::AccountPtr &account)
{
    return account && !account->accessToken().isEmpty() && !account->refreshToken().isEmpty() && !account->accountName().isEmpty()
        && !account->scopes().isEmpty();
}
} // namespace

GoogleResource::GoogleResource(const QString &id)
    : ResourceWidgetBase(id)
    , AgentBase::ObserverV3()
    , AccountBase(this)
    , m_settings(KSharedConfig::openConfig())
    , m_iface(new GoogleResourceState(this))
{
    AttributeFactory::registerAttribute<DefaultReminderAttribute>();

    connect(this, &GoogleResource::reloadConfiguration, this, &GoogleResource::reloadConfig);

    setNeedsNetwork(true);

    changeRecorder()->itemFetchScope().fetchFullPayload(true);
    changeRecorder()->itemFetchScope().setFetchVirtualReferences(true);
    changeRecorder()->itemFetchScope().setAncestorRetrieval(ItemFetchScope::All);
    changeRecorder()->itemFetchScope().setFetchTags(true);
    changeRecorder()->itemFetchScope().fetchAllAttributes(true);
    changeRecorder()->itemFetchScope().setFetchGid(true);
    changeRecorder()->fetchCollection(true);
    changeRecorder()->collectionFetchScope().setAncestorRetrieval(CollectionFetchScope::All);

    Q_EMIT status(NotConfigured, i18n("Fetching password…"));

    connect(&m_settings, &GoogleSettings::accountReady, this, [this](bool ready, const QString &error) {
        if (!ready) {
            Q_ASSERT(!error.isEmpty());

            Q_EMIT status(Broken, error);
            return;
        }

        const auto account = m_settings.accountPtr();
        if (account.isNull()) {
            Q_EMIT status(NotConfigured);
            return;
        }

        if (!accountIsValid(account)) {
            requestAuthenticationFromUser(account);
        } else {
            emitReadyStatus();
            synchronize();
        }
    });
    m_settings.setAccountId(accountId());
    m_settings.init();

    updateResourceName();

    m_freeBusyHandler = std::make_unique<FreeBusyHandler>(m_iface, &m_settings);
    m_handlers.clear();
    m_handlers.push_back(GenericHandler::Ptr(new CalendarHandler(m_iface, &m_settings)));
    m_handlers.push_back(GenericHandler::Ptr(new PersonHandler(m_iface, &m_settings)));
    m_handlers.push_back(GenericHandler::Ptr(new TaskHandler(m_iface, &m_settings)));
}

GoogleResource::~GoogleResource()
{
    delete m_iface;
}

void GoogleResource::cleanup()
{
    m_settings.cleanup();
    ResourceBase::cleanup();
}

void GoogleResource::emitReadyStatus()
{
    Q_EMIT status(Idle, i18nc("@info:status", "Ready"));
}

QList<QUrl> GoogleResource::scopes() const
{
    // TODO: determine it based on what user wants?
    return googleScopes();
}

void GoogleResource::updateResourceName()
{
    const QString accountName = m_settings.account();
    setName(i18nc("%1 is account name (user@gmail.com)", "Google Groupware (%1)", accountName.isEmpty() ? i18n("Not configured") : accountName));
}

void GoogleResource::reloadConfig()
{
    m_settings.load();
    m_settings.init();

    updateResourceName();
}

bool GoogleResource::handleError(KGAPI2::Job *job, bool _cancelTask)
{
    // A job waiting for a token refresh will be restarted.
    const bool retry = job->error() == KGAPI2::Unauthorized && !job->property(authRetried).toBool() && job->account();
    if (!retry) {
        job->deleteLater();
    }
    if ((job->error() == KGAPI2::NoError) || (job->error() == KGAPI2::OK)) {
        return true;
    }
    qCWarning(GOOGLE_LOG) << "Got error:" << job << job->errorString();
    if (retry) {
        const auto account = job->account();
        if (account->accountName() != m_settings.account()) {
            job->deleteLater();
            if (_cancelTask) {
                cancelTask(job->errorString());
            }
            return false;
        }
        m_pendingAuthJobs.append(job);
        if (m_authenticating) {
            return false;
        }
        const auto required = scopes();
        const auto granted = account->scopes();
        if (!accountIsValid(account) || std::any_of(required.cbegin(), required.cend(), [&granted](const QUrl &scope) {
                return !granted.contains(scope);
            })) {
            requestAuthenticationFromUser(account);
        } else {
            runAuthJob(account);
        }
        return false;
    }

    if ((job->error() == KGAPI2::Forbidden || job->error() == KGAPI2::NotFound) && qobject_cast<TaskListFetchJob *>(job)) {
        // Workspace administrators can disable Tasks independently of Calendar.
        Q_EMIT warning(job->errorString());
        m_partialCollectionSync = true;
        collectionsRetrievedFromHandler({});
        return false;
    }

    if (_cancelTask) {
        cancelTask(job->errorString());
    }
    return false;
}

void GoogleResource::runAuthJob(const KGAPI2::AccountPtr &account)
{
    m_authenticating = true;
    auto authJob = new AuthJob(account, m_settings.clientId(), m_settings.clientSecret(), this);
    authJob->setUsername(account->accountName());
    connect(authJob, &AuthJob::finished, this, &GoogleResource::slotAuthJobFinished);
}

void GoogleResource::requestAuthenticationFromUser(const KGAPI2::AccountPtr &account)
{
    m_authenticating = true;
    Q_EMIT status(Broken, i18n("Account has been logged out."));

    const QString msg = account->accountName().isEmpty()
        ? i18n("Google Groupware has been logged out from your account. Please log in to enable Google Contacts and Calendar sync again.")
        : i18n("Google Groupware has been logged out from account %1. Please log in to enable Google Contacts and Calendar sync again.",
               account->accountName());

    auto ntf = KNotification::event(QStringLiteral("authNeeded"),
                                    i18nc("@title", "%1 needs your attention.", agentName()),
                                    msg,
                                    QStringLiteral("account-google"),
                                    KNotification::Persistent | KNotification::SkipGrouping);
    ntf->setComponentName(QStringLiteral("akonadi_google_resource"));
    auto loginAction = ntf->addAction(i18nc("@action", "Log in"));
    connect(ntf, &KNotification::closed, this, [this]() {
        authenticationFailed(i18n("Account has been logged out."));
    });
    connect(loginAction, &KNotificationAction::activated, this, [this, ntf, account]() {
        disconnect(ntf, nullptr, this, nullptr);
        runAuthJob(AccountPtr::create(account->accountName(), QString(), QString(), scopes()));
        ntf->close();
    });
    connect(ntf, &KNotification::ignored, ntf, &KNotification::close);
    ntf->sendEvent();
}

bool GoogleResource::canPerformTask()
{
    if (!m_settings.accountPtr()) {
        cancelTask(i18nc("@info:status", "Resource is not configured"));
        Q_EMIT status(NotConfigured, i18nc("@info:status", "Resource is not configured"));
        return false;
    }

    return true;
}

void GoogleResource::authenticationFailed(const QString &message)
{
    m_authenticating = false;
    const auto pending = std::exchange(m_pendingAuthJobs, {});
    for (const auto &job : pending) {
        if (job) {
            job->deleteLater();
        }
    }
    if (!pending.isEmpty()) {
        cancelTask(message);
    }
    Q_EMIT status(Broken, message);
}

void GoogleResource::slotAuthJobFinished(KGAPI2::Job *job)
{
    job->deleteLater();
    const auto account = static_cast<AuthJob *>(job)->account();
    if (job->error() == KGAPI2::InvalidGrant && !account->refreshToken().isEmpty()) {
        requestAuthenticationFromUser(account);
        return;
    }
    if (job->error() != KGAPI2::NoError) {
        authenticationFailed(job->errorString());
        return;
    }
    if (account->accountName() != m_settings.account()) {
        authenticationFailed(i18n("Please sign in with the configured Google account."));
        return;
    }

    Q_EMIT status(Running);
    auto writeJob = m_settings.storeAccount(account);
    connect(writeJob, &WritePasswordJob::finished, this, [this, account, writeJob]() {
        if (writeJob->error()) {
            authenticationFailed(writeJob->errorString());
            return;
        }

        m_authenticating = false;
        const auto pending = std::exchange(m_pendingAuthJobs, {});
        if (pending.isEmpty()) {
            synchronize();
            return;
        }
        for (const auto &otherJob : pending) {
            if (otherJob) {
                otherJob->setProperty(authRetried, true);
                otherJob->setAccount(account);
                otherJob->restart();
            }
        }
    });
    writeJob->start();
}

GenericHandler *GoogleResource::fetchHandlerByMimetype(const QString &mimeType)
{
    auto it = std::find_if(m_handlers.cbegin(), m_handlers.cend(), [&mimeType](const GenericHandler::Ptr &handler) {
        return handler->mimeType() == mimeType;
    });

    if (it != m_handlers.cend()) {
        return it->get();
    } else {
        return nullptr;
    }
}

GenericHandler *GoogleResource::fetchHandlerForCollection(const Akonadi::Collection &collection)
{
    auto it = std::find_if(m_handlers.cbegin(), m_handlers.cend(), [&collection](const GenericHandler::Ptr &handler) {
        return collection.contentMimeTypes().contains(handler->mimeType());
    });
    if (it != m_handlers.cend()) {
        return it->get();
    } else {
        return nullptr;
    }
}

/*
 * FreeBusy handling
 */

QDateTime GoogleResource::lastCacheUpdate() const
{
    if (m_freeBusyHandler) {
        return m_freeBusyHandler->lastCacheUpdate();
    }
    return {};
}

void GoogleResource::canHandleFreeBusy(const QString &email) const
{
    if (m_freeBusyHandler) {
        m_freeBusyHandler->canHandleFreeBusy(email);
    } else {
        handlesFreeBusy(email, false);
    }
}

void GoogleResource::retrieveFreeBusy(const QString &email, const QDateTime &start, const QDateTime &end)
{
    if (m_freeBusyHandler) {
        m_freeBusyHandler->retrieveFreeBusy(email, start, end);
    } else {
        freeBusyRetrieved(email, QString(), false, QString());
    }
}

/*
 * Collection handling
 */
void GoogleResource::retrieveCollections()
{
    if (!canPerformTask()) {
        return;
    }
    qCDebug(GOOGLE_LOG) << "Retrieve Collections";

    CachePolicy cachePolicy;
    if (m_settings.enableIntervalCheck()) {
        cachePolicy.setInheritFromParent(false);
        cachePolicy.setIntervalCheckTime(m_settings.intervalCheckTime());
    }

    // Setting up root collection
    Collection rootCollection;
    rootCollection.setContentMimeTypes({Collection::mimeType(), Collection::virtualMimeType()});
    rootCollection.setRemoteId(ROOT_COLLECTION_REMOTEID);
    rootCollection.setName(m_settings.accountPtr()->accountName());
    rootCollection.setParentCollection(Collection::root());
    rootCollection.setRights(Collection::CanCreateCollection);
    rootCollection.setCachePolicy(cachePolicy);

    auto attr = rootCollection.attribute<EntityDisplayAttribute>(Collection::AddIfMissing);
    attr->setDisplayName(m_settings.accountPtr()->accountName());
    attr->setIconName(QStringLiteral("account-google"));

    m_pendingCollections = {rootCollection};
    m_partialCollectionSync = false;

    m_jobs = m_handlers.size();
    for (const auto &handler : m_handlers) {
        handler->retrieveCollections(rootCollection);
    }
}

void GoogleResource::collectionsRetrievedFromHandler(const Collection::List &collections)
{
    m_pendingCollections += collections;
    if (--m_jobs > 0) {
        return;
    }

    if (m_partialCollectionSync) {
        // Keep cached lists when the server could not enumerate them.
        collectionsRetrievedIncremental(m_pendingCollections, {});
    } else {
        collectionsRetrieved(m_pendingCollections);
    }
    m_pendingCollections.clear();
    emitReadyStatus();
}

void GoogleResource::retrieveItems(const Collection &collection)
{
    if (!canPerformTask()) {
        return;
    }

    auto handler = fetchHandlerForCollection(collection);
    if (handler) {
        handler->retrieveItems(collection);
    } else {
        qCWarning(GOOGLE_LOG) << "Unknown collection" << collection.name();
        itemsRetrieved({});
    }
}

bool GoogleResource::retrieveItems(const Akonadi::Item::List &items, const QSet<QByteArray> &parts)
{
    Q_UNUSED(parts);

    if (!canPerformTask()) {
        return false;
    }

    QSet<Akonadi::Collection> collections;

    for (const auto &item : items) {
        collections.insert(item.parentCollection());
    }

    bool ok = true;

    for (const auto &collection : std::as_const(collections)) {
        auto handler = fetchHandlerForCollection(collection);
        if (handler) {
            handler->retrieveItems(collection);
        } else {
            qCWarning(GOOGLE_LOG) << "Unknown collection" << collection.name();
            ok = false;
        }
    }

    return ok;
}

void GoogleResource::itemAdded(const Item &item, const Collection &collection)
{
    if (!canPerformTask()) {
        return;
    }

    auto handler = fetchHandlerByMimetype(item.mimeType());
    if (handler && handler->canPerformTask(item)) {
        handler->itemAdded(item, collection);
    } else {
        qCWarning(GOOGLE_LOG) << "Could not add item" << item.mimeType();
        cancelTask(i18n("Invalid payload type"));
    }
}

void GoogleResource::itemChanged(const Item &item, const QSet<QByteArray> &partIdentifiers)
{
    if (!canPerformTask()) {
        return;
    }
    auto handler = fetchHandlerByMimetype(item.mimeType());
    if (handler && handler->canPerformTask(item)) {
        handler->itemChanged(item, partIdentifiers);
    } else {
        qCWarning(GOOGLE_LOG) << "Could not change item" << item.mimeType();
        cancelTask(i18n("Invalid payload type"));
    }
}

void GoogleResource::itemsRemoved(const Item::List &items)
{
    if (!canPerformTask()) {
        return;
    }
    auto handler = fetchHandlerByMimetype(items.first().mimeType());
    if (handler) {
        handler->itemsRemoved(items);
    } else {
        qCWarning(GOOGLE_LOG) << "Could not remove item" << items.first().mimeType();
        cancelTask(i18n("Invalid payload type"));
    }
}

void GoogleResource::itemsMoved(const Item::List &items, const Collection &collectionSource, const Collection &collectionDestination)
{
    if (!canPerformTask()) {
        return;
    }
    auto handler = fetchHandlerByMimetype(items.first().mimeType());
    if (handler && handler->canPerformTask(items)) {
        handler->itemsMoved(items, collectionSource, collectionDestination);
    } else if (!handler) {
        qCWarning(GOOGLE_LOG) << "Could not move item" << items.first().mimeType() << "from" << collectionSource.remoteId() << "to"
                              << collectionDestination.remoteId();
        cancelTask(i18n("Invalid payload type"));
    }
}

void GoogleResource::itemsLinked(const Item::List &items, const Collection &collection)
{
    if (!canPerformTask()) {
        return;
    }
    auto handler = fetchHandlerByMimetype(items.first().mimeType());
    if (handler && handler->canPerformTask(items)) {
        handler->itemsLinked(items, collection);
    } else if (!handler) {
        qCWarning(GOOGLE_LOG) << "Could not link item" << items.first().mimeType() << "to" << collection.remoteId();
        cancelTask(i18n("Invalid payload type"));
    }
}

void GoogleResource::itemsUnlinked(const Item::List &items, const Collection &collection)
{
    if (!canPerformTask()) {
        return;
    }
    auto handler = fetchHandlerByMimetype(items.first().mimeType());
    if (handler && handler->canPerformTask(items)) {
        handler->itemsUnlinked(items, collection);
    } else if (!handler) {
        qCWarning(GOOGLE_LOG) << "Could not unlink item mimetype" << items.first().mimeType() << "from" << collection.remoteId();
        cancelTask(i18n("Invalid payload type"));
    }
}

void GoogleResource::itemsTagsChanged(const Item::List &items, const QSet<Tag> &addedTags, const QSet<Tag> &removedTags)
{
    if ((!canPerformTask())) {
        return;
    }
    auto handler = fetchHandlerByMimetype(items.first().mimeType());
    if (handler && handler->canPerformTask(items)) {
        handler->itemsTagsChanged(items, addedTags, removedTags);
    } else if (!handler) {
        qCWarning(GOOGLE_LOG) << "Could not apply items tags change for item" << items.first().mimeType();
        cancelTask(i18n("Invalid payload type"));
    }
}

void GoogleResource::collectionAdded(const Collection &collection, const Collection &parent)
{
    if (!canPerformTask()) {
        return;
    }
    auto handler = fetchHandlerForCollection(collection);
    if (handler) {
        handler->collectionAdded(collection, parent);
    } else {
        qCWarning(GOOGLE_LOG) << "Could not add collection" << collection.displayName() << "mimetypes:" << collection.contentMimeTypes();
        cancelTask(i18n("Unknown collection mimetype"));
    }
}

void GoogleResource::collectionChanged(const Collection &collection)
{
    if (!canPerformTask()) {
        return;
    }
    auto handler = fetchHandlerForCollection(collection);
    if (handler) {
        handler->collectionChanged(collection);
    } else {
        qCWarning(GOOGLE_LOG) << "Could not change collection" << collection.displayName() << "mimetypes:" << collection.contentMimeTypes();
        cancelTask(i18n("Unknown collection mimetype"));
    }
}

void GoogleResource::collectionRemoved(const Collection &collection)
{
    if (!canPerformTask()) {
        return;
    }
    auto handler = fetchHandlerForCollection(collection);
    if (handler) {
        handler->collectionRemoved(collection);
    } else {
        qCWarning(GOOGLE_LOG) << "Could not remove collection" << collection.displayName() << "mimetypes:" << collection.contentMimeTypes();
        cancelTask(i18n("Unknown collection mimetype"));
    }
}

void GoogleResource::initAccount()
{
    m_settings.setAccountId(accountId());
    m_settings.initOnlineAccount();
    m_settings.save();

    emitReadyStatus();

    synchronize();
}

AKONADI_RESOURCE_MAIN(GoogleResource)

#include "moc_googleresource.cpp"
