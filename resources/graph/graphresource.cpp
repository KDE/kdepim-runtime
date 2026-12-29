/*
    SPDX-FileCopyrightText: 2026 Malte Zilinski <malte@zilinski.eu>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "graphresource.h"

#include "graph_debug.h"
#include "graphclient/auth/graphoauth.h"
#include "graphresourceadaptor.h"
#include "graphsettingsbase.h"
#include "graphsyncstateattribute.h"

#include "calendar/grapheventhandler.h"
#include "contact/graphcontacthandler.h"
#include "jobs/graphbatchjob.h"
#include "jobs/graphfetchfoldersjob.h"
#include "jobs/graphfetchitempayloadjob.h"
#include "jobs/graphfetchitemsjob.h"
#include "jobs/graphfetchpimitemsjob.h"
#include "jobs/graphmigrateidsjob.h"
#include "jobs/graphmovebackjob.h"
#include "mail/graphmailhandler.h"
#include "todo/graphtodohandler.h"

#include <KContacts/Addressee>

#include <Akonadi/AttributeFactory>
#include <Akonadi/ChangeRecorder>
#include <Akonadi/CollectionFetchJob>
#include <Akonadi/CollectionFetchScope>
#include <Akonadi/CollectionModifyJob>
#include <Akonadi/EntityDisplayAttribute>
#include <Akonadi/ItemFetchJob>
#include <Akonadi/ItemFetchScope>
#include <Akonadi/ItemModifyJob>
#include <Akonadi/ItemSync>
#include <Akonadi/SpecialCollectionAttribute>
#include <Akonadi/SpecialMailCollections>
#include <KLocalizedString>
#include <KMime/Message>
#include <KNotification>
#include <QBuffer>
#include <QTimer>
#include <QUrl>

using namespace Akonadi;

namespace
{
// Graph well-known mail folder names (language independent) -> Akonadi special type.
struct SpecialFolder {
    const char *wellKnownName; // segment for /me/mailFolders/<name>
    SpecialMailCollections::Type type;
    const char *attributeType; // SpecialCollectionAttribute value
    const char *iconName;
};
const SpecialFolder kSpecialFolders[] = {
    {"inbox", SpecialMailCollections::Inbox, "inbox", "mail-folder-inbox"},
    {"sentitems", SpecialMailCollections::SentMail, "sent-mail", "mail-folder-sent"},
    {"drafts", SpecialMailCollections::Drafts, "drafts", "document-edit"},
    {"deleteditems", SpecialMailCollections::Trash, "trash", "user-trash"},
    {"junkemail", SpecialMailCollections::Spam, "spam", "mail-mark-junk"},
    {"outbox", SpecialMailCollections::Outbox, "outbox", "mail-folder-outbox"},
};
constexpr int kMillisecondsPerMinute = 60 * 1000;
// Version of the mail sync state. Raising it lists the mail folders afresh once.
// 1: the stored deltaLinks no longer carry $top, which capped every delta round at
// 200 messages.
constexpr int kMailSyncStateVersion = 1;
// Version 1 stores task time zones.
constexpr int kTodoSyncStateVersion = 1;
// Re-read locations once for calendars whose revisions only tracked the body.
constexpr int kCalendarSyncStateVersion = 3;

// Graph uses a different endpoint family per collection type; mail is the default.
enum class CollectionKind {
    Mail,
    Calendar,
    Contacts,
    Todo,
};

CollectionKind collectionKind(const Akonadi::Collection &col)
{
    const QStringList mimes = col.contentMimeTypes();
    if (mimes.contains(GraphEventHandler::mimeType())) {
        return CollectionKind::Calendar;
    }
    if (mimes.contains(GraphContactHandler::mimeType())) {
        return CollectionKind::Contacts;
    }
    if (mimes.contains(GraphTodoHandler::mimeType())) {
        return CollectionKind::Todo;
    }
    return CollectionKind::Mail;
}

bool isMeeting(const Item &item)
{
    if (item.mimeType() != GraphEventHandler::mimeType() || !item.hasPayload<KCalendarCore::Incidence::Ptr>()) {
        return false;
    }
    const auto incidence = item.payload<KCalendarCore::Incidence::Ptr>();
    return incidence && !incidence->attendees().isEmpty();
}
}

GraphResource::GraphResource(const QString &id)
    : ResourceWidgetBase(id)
    , mSettings(new GraphSettings(this))
{
    setNeedsNetwork(true);

    // The base class may already have scheduled a replay at startup.
    // Wait for a token before letting it process the first change.
    ResourceWidgetBase::doSetOnline(false);
    mReplay.setPaused(true);
    connect(&mReplay, &GraphReplay::tokenRejected, this, &GraphResource::signInAgain);

    AttributeFactory::registerAttribute<GraphSyncStateAttribute>();

    new GraphResourceAdaptor(this); // exports sendMessage/messageSent for the MTA agent

    // The root collection is virtual; its children are the Graph mail folders.
    mRootCollection.setParentCollection(Collection::root());
    mRootCollection.setContentMimeTypes({Collection::mimeType()});
    mRootCollection.setRemoteId(QStringLiteral("msgfolderroot")); // Graph well-known root

    // Ensure our delta-link attribute survives collection fetches (see EwsSyncStateAttribute).
    changeRecorder()->collectionFetchScope().setAncestorRetrieval(CollectionFetchScope::All);
    changeRecorder()->collectionFetchScope().fetchAttribute<GraphSyncStateAttribute>();
    // Change-replay handlers need the payload (event/contact/MIME) and the parent
    // collection of each changed item — otherwise itemAdded/itemChanged see empty items.
    changeRecorder()->itemFetchScope().fetchFullPayload(true);
    changeRecorder()->itemFetchScope().setAncestorRetrieval(ItemFetchScope::Parent);
    changeRecorder()->itemFetchScope().setFetchModificationTime(false);

    mFolderDeltaLink = mSettings->folderDeltaLink();

    connect(this, &AgentBase::error, this, [](const QString &msg) {
        qCWarning(GRAPH_LOG) << "AgentBase error:" << msg;
    });
    // The config dialog runs as a plugin in the client process (graphconfig.cpp);
    // this fires after it saved the new settings.
    connect(this, &AgentBase::reloadConfiguration, this, &GraphResource::reloadConfig);
    // The account root collection carries the instance name in client views; the folder
    // delta never re-delivers it, so propagate renames explicitly.
    connect(this, &AgentBase::agentNameChanged, this, &GraphResource::updateRootCollectionName);

    QMetaObject::invokeMethod(this, &GraphResource::delayedInit, Qt::QueuedConnection);
}

GraphResource::~GraphResource() = default;

void GraphResource::delayedInit()
{
    // Seed the known calendar/contact/todo ids from the local cache so a collection
    // deleted on the server while the resource was not running is still cleaned up.
    auto fetch = new CollectionFetchJob(Collection::root(), CollectionFetchJob::Recursive, this);
    fetch->fetchScope().setResource(identifier());
    connect(fetch, &CollectionFetchJob::result, this, [this](KJob *job) {
        if (job->error()) {
            qCWarning(GRAPH_LOG) << "seeding known collections failed:" << job->errorText();
            return;
        }
        const auto cols = qobject_cast<CollectionFetchJob *>(job)->collections();
        for (const Collection &col : cols) {
            if (collectionKind(col) != CollectionKind::Mail) {
                mKnownExtraIds.insert(col.remoteId());
            }
        }
    });

    if (mSettings->signInState() == GraphSettings::SignInPending) {
        // Akonadi remembers that requireSignIn() took the account offline, but
        // not why. Try the stored token once more, the wallet may just have been
        // locked. If it still does not work, the notification comes back.
        // Consume this request even without a network. The user may switch
        // the account off before we reconnect. A further restart must still
        // try only the stored token, even if the wallet entry is missing.
        mSettings->setSignInState(GraphSettings::StoredToken);
        mSettings->save();
        setOnline(true);
    } else if (isOnline() && !mAuth) {
        setUpAuth();
    }
}

void GraphResource::setUpAuth()
{
    if (!isOnline() || mAuthPending) {
        return;
    }
    mAuthPending = true;
    // KMail also brings accounts online automatically. Only the first
    // attempt for this configuration may open a browser without a click.
    const bool firstSetUp = mSettings->signInState() == GraphSettings::FirstSetUp;
    if (mSettings->signInState() != GraphSettings::StoredToken) {
        mSettings->setSignInState(GraphSettings::StoredToken);
        mSettings->save();
    }
    mAuth.reset(new GraphOAuth(mSettings->tenantId(), mSettings->clientId(), identifier(), this));
    connect(mAuth.data(), &GraphOAuth::ready, this, &GraphResource::onAuthReady);
    connect(mAuth.data(), &GraphOAuth::failed, this, &GraphResource::onAuthFailed);
    connect(mAuth.data(), &GraphOAuth::unreachable, this, &GraphResource::onAuthUnreachable);
    connect(mAuth.data(), &GraphOAuth::signInRequired, this, [this] {
        requireSignIn(i18nc("@info:status", "Sign-in to Microsoft 365 required"),
                      i18n("You have been signed out of Microsoft 365. Sign in again to receive new mail."));
    });
    // Repoint the client before any request can run again: doSetOnline(true) re-enters
    // here while a poll sync or throttling retry may still be in flight, and such a
    // request would otherwise dereference the just-destroyed auth object in
    // GraphRequest::issue(). With the fresh (token-less) auth it gets a 401 instead.
    reconfigureClient();
    const auto authenticate = [this, firstSetUp, browser = std::exchange(mBrowserSignInRequested, false)] {
        if (!isOnline()) {
            mAuthPending = false;
            return;
        }
        if (browser) {
            Q_EMIT status(Running, i18nc("@info:status", "Waiting for the sign-in in the web browser"));
            mAuth->signIn();
        } else {
            Q_EMIT status(Running, i18nc("@info:status", "Authenticating with Microsoft 365"));
            mAuth->authenticate(firstSetUp);
        }
    };
    if (mSettings->discardStoredToken() && !qEnvironmentVariableIsSet("GRAPH_ACCESS_TOKEN")) {
        // The new auth object owns the delete job. Never read the old token
        // or overwrite it while its removal is still in flight.
        connect(mAuth.data(), &GraphOAuth::tokensForgotten, this, [this, authenticate] {
            mSettings->setDiscardStoredToken(false);
            mSettings->save();
            authenticate();
        });
        mAuth->forgetTokens();
    } else {
        authenticate();
    }
}

void GraphResource::onAuthReady()
{
    mAuthPending = false;
    mReauthenticate = false;
    if (mSignInNotification) {
        mSignInNotification->close();
        mSignInNotification = nullptr;
    }
    if (!isOnline() || mMigrating) {
        return;
    }

    // Every request now asks Graph for immutable ids (see GraphRequest::issue), so
    // remoteIds stored by earlier versions must be translated first — a delta that
    // returns unknown id forms would duplicate the whole mailbox. Runs once; a fresh
    // account has nothing to translate and just sets the flag.
    if (!mSettings->immutableIdsMigrated()) {
        Q_EMIT status(Running, i18nc("@info:status", "Migrating item identifiers"));
        mMigrating = true;
        auto job = new GraphMigrateIdsJob(mClient, identifier(), this);
        connect(job, &KJob::result, this, [this](KJob *job) {
            mMigrating = false;
            if (job->error()) {
                qCWarning(GRAPH_LOG) << "id migration failed:" << job->errorText();
                Q_EMIT status(Broken, i18nc("@info:status", "Failed to migrate item identifiers: %1", job->errorText()));
                // Retry on the poll interval; syncing before the migration is done is
                // blocked in retrieveCollections()/retrieveItems().
                QTimer::singleShot(qMax(1, mSettings->pollInterval()) * kMillisecondsPerMinute, mAuth.data(), [this] {
                    if (isOnline() && !mSettings->immutableIdsMigrated()) {
                        doSetOnline(true);
                    }
                });
                return;
            }
            mSettings->setImmutableIdsMigrated(true);
            mSettings->save();
            startSyncing();
        });
        job->start();
        return;
    }
    startSyncing();
}

void GraphResource::startSyncing()
{
    if (!isOnline() || mAuthPending || mReauthenticate) {
        return;
    }
    ResourceWidgetBase::doSetOnline(true);
    mReplay.setPaused(false);
    Q_EMIT status(Idle, i18nc("@info:status", "Ready"));
    if (!mSyncStarted) {
        mSyncStarted = true;
        synchronizeCollectionTree();
    }

    // No push notifications on Graph for desktop clients — poll with delta queries.
    if (!mPollTimer) {
        mPollTimer = new QTimer(this);
        connect(mPollTimer, &QTimer::timeout, this, [this] {
            // The refresh timer may have stood still while suspended.
            if (mAuth && !mAuth->hasValidToken()) {
                signInAgain();
            }
            synchronize();
        });
    }
    if (mSettings->pollInterval() > 0) {
        mPollTimer->start(mSettings->pollInterval() * kMillisecondsPerMinute);
    }
}

void GraphResource::onAuthFailed(const QString &error)
{
    qCWarning(GRAPH_LOG) << "auth failed:" << error;
    requireSignIn(i18nc("@info:status", "Authentication failed: %1", error), i18n("Signing in to Microsoft 365 failed: %1", error));
}

void GraphResource::requireSignIn(const QString &statusText, const QString &notificationText)
{
    mAuthPending = false;
    mReauthenticate = true;
    if (!isOnline()) {
        // The user switched the account off in the meantime, or the network is
        // gone. Do not ask now or after a restart. Once the account is online
        // again, the stored token is tried first.
        if (mSignInNotification) {
            mSignInNotification->close();
            mSignInNotification = nullptr;
        }
        Q_EMIT status(Idle);
        return;
    }
    mSettings->setSignInState(GraphSettings::SignInPending);
    mSettings->save();
    // Keep queued changes, but stop polling until the user signs in again.
    setOnline(false);
    Q_EMIT status(Broken, statusText);

    if (mSignInNotification) {
        mSignInNotification->setText(notificationText.toHtmlEscaped());
        return;
    }
    mSignInNotification = new KNotification(QStringLiteral("sign-in-required"), KNotification::Persistent, this);
    mSignInNotification->setComponentName(QStringLiteral("akonadi_graph_resource"));
    mSignInNotification->setTitle(name());
    mSignInNotification->setText(notificationText.toHtmlEscaped());
    auto signIn = mSignInNotification->addAction(i18nc("@action:button", "Sign In"));
    connect(signIn, &KNotificationAction::activated, this, [this] {
        if (mReauthenticate && !mAuthPending) {
            // setOnline() calls doSetOnline() synchronously. If there is no
            // network, a later reconnect must not act on this click.
            mSettings->setSignInState(GraphSettings::StoredToken);
            mSettings->save();
            mBrowserSignInRequested = true;
            setOnline(true);
            mBrowserSignInRequested = false;
        }
    });
    mSignInNotification->sendEvent();
}

void GraphResource::onAuthUnreachable()
{
    mAuthPending = false;
    if (mAuth && mAuth->hasValidToken() && !mReauthenticate) {
        return; // the current token is still valid during a background renewal
    }
    setTemporaryOffline(60);
    Q_EMIT status(Idle, i18nc("@info:status", "Microsoft 365 is not reachable, trying again shortly"));
}

void GraphResource::signInAgain()
{
    mReauthenticate = true;
    pauseTasks();
    setUpAuth();
}

void GraphResource::reconfigureClient()
{
    mClient.setBaseUrl(QStringLiteral("https://graph.microsoft.com/v1.0"));
    mClient.setAuth(mAuth.data());
}

void GraphResource::doSetOnline(bool online)
{
    if (!online) {
        // A wallet job may finish after the account has already come back
        // online. A new click will start a fresh authentication attempt.
        if (mAuth && mAuthPending) {
            mAuth->preventBrowserLaunch();
        }
        pauseTasks();
    } else if (mAuth && !mAuthPending && !mReauthenticate && mAuth->hasValidToken()) {
        onAuthReady();
    } else {
        setUpAuth();
    }
}

void GraphResource::pauseTasks()
{
    if (mPollTimer) {
        mPollTimer->stop();
    }
    mReplay.setPaused(true);
    if (mReplaying) {
        // Requeuing an outstanding write could execute it twice. Keep the
        // current task until its result and any local commit have settled.
        // Further HTTP requests in this replay wait for the account.
        return;
    }

    // Akonadi disconnects its own pending jobs when it abandons a task.
    // Drop our reads and their callbacks too, even on a quick reconnect.
    mSyncContext = std::make_unique<QObject>();
    if (mItemSync) {
        mItemSync->rollback();
        mItemSync = nullptr;
    }
    ResourceWidgetBase::doSetOnline(false);
}

void GraphResource::beginReplay()
{
    mReplay.begin();
    mReplaying = true;
    if (mAuth && !mAuthPending && !mAuth->hasValidToken()) {
        signInAgain();
    }
    // changesCommitted() finishes asynchronously inside ResourceBase.
    // Prepend runs immediately after that task, before the next change.
    scheduleCustomTask(this, "replayFinished", {}, Prepend);
}

void GraphResource::abortActivity()
{
    if (mReplaying) {
        // ResourceBase has just emptied the task queues, but not stopped the
        // current replay. Its end still has to be noticed.
        scheduleCustomTask(this, "replayFinished", {}, Prepend);
    }
}

void GraphResource::replayFinished()
{
    mReplaying = false;
    taskDone();
    if (mReplay.paused()) {
        ResourceWidgetBase::doSetOnline(false);
    }
}

void GraphResource::updateRootCollectionName(const QString &name)
{
    // Our only first-level collection is the account root; rename it to match.
    auto fetch = new CollectionFetchJob(Collection::root(), CollectionFetchJob::FirstLevel, this);
    fetch->fetchScope().setResource(identifier());
    connect(fetch, &CollectionFetchJob::result, this, [name](KJob *job) {
        if (job->error()) {
            qCWarning(GRAPH_LOG) << "root collection fetch for rename failed:" << job->errorText();
            return;
        }
        const auto cols = qobject_cast<CollectionFetchJob *>(job)->collections();
        for (Collection col : cols) {
            if (col.name() != name) {
                col.setName(name);
                new CollectionModifyJob(col);
            }
        }
    });
}

void GraphResource::reloadConfig()
{
    const QString oldTenant = mSettings->tenantId();
    const QString oldClient = mSettings->clientId();

    // The graphconfig plugin wrote the file from the client process.
    mSettings->sharedConfig()->reparseConfiguration();
    mSettings->load();
    mFolderDeltaLink = mSettings->folderDeltaLink();

    // A different tenant/client id invalidates the stored token — sign in again.
    if (mSettings->tenantId() != oldTenant || mSettings->clientId() != oldClient) {
        mClient.setAuth(nullptr);
        mAuth.reset();
        mSyncStarted = false;
        mAuthPending = false;
        mBrowserSignInRequested = false;
        // The account may be offline, even across a restart.
        mSettings->setDiscardStoredToken(true);
        if (mSettings->signInState() != GraphSettings::SignInPending) {
            mSettings->setSignInState(GraphSettings::FirstSetUp);
        }
        mSettings->save();
        signInAgain();
    } else if (mPollTimer && isOnline() && !mAuthPending) {
        if (mSettings->pollInterval() > 0) {
            mPollTimer->start(mSettings->pollInterval() * kMillisecondsPerMinute);
        } else {
            mPollTimer->stop();
        }
    }
}

// ============================================================================
//  Synchronisation: Graph -> local
// ============================================================================

void GraphResource::retrieveCollections()
{
    // Syncing with un-migrated remoteIds would duplicate everything (see onAuthReady).
    if (!mSettings->immutableIdsMigrated()) {
        cancelTask(i18n("Waiting for the item identifier migration to finish"));
        return;
    }
    // Resolve the well-known folder ids once per session, then fetch the folder tree.
    // The special-folder attributes are applied inline while delivering collections
    // (below), so the normal collection sync persists them — no extra modify jobs.
    if (mSpecialFolderIndex.isEmpty()) {
        QList<GraphBatchJob::Call> calls;
        for (const auto &sf : kSpecialFolders) {
            calls.append({GraphRequest::Method::Get, QStringLiteral("/me/mailFolders/%1?$select=id").arg(QLatin1String(sf.wellKnownName)), {}});
        }
        auto job = new GraphBatchJob(mClient, calls, mSyncContext.get());
        job->setIgnoreNotFound(true); // a mailbox may lack e.g. a real Outbox folder
        connect(job, &KJob::result, mSyncContext.get(), [this, job](KJob *kjob) {
            if (!kjob->error()) {
                const QList<QJsonObject> responses = job->responses();
                for (int i = 0; i < responses.size() && i < int(std::size(kSpecialFolders)); ++i) {
                    const QString id = responses.at(i).value(QLatin1String("id")).toString();
                    if (!id.isEmpty()) {
                        mSpecialFolderIndex.insert(id, i);
                        if (kSpecialFolders[i].type == SpecialMailCollections::SentMail) {
                            mSentFolderRemoteId = id;
                        }
                    }
                }
                qCDebug(GRAPH_LOG) << "resolved" << mSpecialFolderIndex.size() << "special folders";
            } else {
                qCWarning(GRAPH_LOG) << "special folder resolve failed:" << kjob->errorText();
            }
            fetchExtraCollections();
        });
        job->start();
    } else {
        // Special-folder ids are stable per mailbox; the calendar/contact/todo
        // collections are cheap to list and must be re-fetched so server-side
        // additions, renames and deletions show up without a resource restart.
        fetchExtraCollections();
    }
}

void GraphResource::fetchExtraCollections()
{
    // Calendars + a default contacts collection, re-fetched on every tree sync and
    // delivered alongside the mail folders. Content mime types drive the
    // retrieveItems dispatch.
    auto req = new GraphRequest(mClient, mSyncContext.get());
    req->setPath(QStringLiteral("/me/calendars?$select=id,name,canEdit,isDefaultCalendar"));
    // Calendar ids become collection remoteIds and must stay in the traditional form —
    // IdType would rewrite them and the tree sync would see all calendars as replaced.
    req->setUseImmutableIds(false);
    connect(req, &KJob::result, mSyncContext.get(), [this, req](KJob *job) {
        if (job->error()) {
            // Keep the previous set: replacing it with a partial one would make the
            // known-ids diff report the missing collections as deleted on the server.
            qCWarning(GRAPH_LOG) << "calendar list failed, keeping cached collections:" << job->errorText();
            fetchFolderTree();
            return;
        }
        Collection::List fresh;
        for (const auto &v : req->aggregatedValue()) {
            const QJsonObject cal = v.toObject();
            const QString id = cal.value(QLatin1String("id")).toString();
            if (id.isEmpty()) {
                continue;
            }
            const bool canEdit = cal.value(QLatin1String("canEdit")).toBool();
            qCDebug(GRAPH_LOG) << "calendar" << cal.value(QLatin1String("name")).toString() << "canEdit" << canEdit << "default"
                               << cal.value(QLatin1String("isDefaultCalendar")).toBool();
            Collection col;
            col.setRemoteId(id);
            col.setName(cal.value(QLatin1String("name")).toString());
            col.setContentMimeTypes({GraphEventHandler::mimeType()});
            // Read-only calendars advertise read rights only, so KOrganizer won't
            // even offer editing and no write is ever attempted. Editable ones can
            // be renamed/deleted (/me/calendars) but cannot contain subfolders.
            const Collection::Rights editable = Collection::CanChangeItem | Collection::CanCreateItem | Collection::CanDeleteItem
                | Collection::CanChangeCollection | Collection::CanDeleteCollection;
            col.setRights(canEdit ? editable : Collection::Rights(Collection::ReadOnly));
            auto *display = col.attribute<EntityDisplayAttribute>(Collection::AddIfMissing);
            display->setIconName(QStringLiteral("view-calendar"));
            fresh.append(col);
        }

        // One default contacts collection (/me/contacts).
        Collection contacts;
        contacts.setRemoteId(QStringLiteral("contacts-default"));
        contacts.setName(i18nc("@item mail folder", "Contacts"));
        contacts.setContentMimeTypes({GraphContactHandler::mimeType()});
        // A single built-in folder: items are editable, the folder itself is not.
        contacts.setRights(Collection::CanChangeItem | Collection::CanCreateItem | Collection::CanDeleteItem);
        contacts.attribute<EntityDisplayAttribute>(Collection::AddIfMissing)->setIconName(QStringLiteral("view-pim-contacts"));
        fresh.append(contacts);

        fetchTodoListCollections(fresh);
    });
    req->start();
}

void GraphResource::fetchTodoListCollections(Akonadi::Collection::List fresh)
{
    // Task lists (Microsoft To Do): GET /me/todo/lists -> one collection per list.
    auto req = new GraphRequest(mClient, mSyncContext.get());
    req->setPath(QStringLiteral("/me/todo/lists"));
    connect(req, &KJob::result, mSyncContext.get(), [this, req, fresh](KJob *job) mutable {
        if (!job->error()) {
            for (const auto &v : req->aggregatedValue()) {
                const QJsonObject list = v.toObject();
                const QString id = list.value(QLatin1String("id")).toString();
                if (id.isEmpty()) {
                    continue;
                }
                Collection col;
                col.setRemoteId(id);
                col.setName(list.value(QLatin1String("displayName")).toString());
                col.setContentMimeTypes({GraphTodoHandler::mimeType()});
                // Lists can be renamed/deleted (/me/todo/lists) but have no subfolders.
                col.setRights(Collection::CanChangeItem | Collection::CanCreateItem | Collection::CanDeleteItem | Collection::CanChangeCollection
                              | Collection::CanDeleteCollection);
                col.attribute<EntityDisplayAttribute>(Collection::AddIfMissing)->setIconName(QStringLiteral("view-calendar-tasks"));
                fresh.append(col);
            }
            mExtraCollections = fresh;
            qCDebug(GRAPH_LOG) << "resolved" << mExtraCollections.size() << "calendar/contact/todo collections";
        } else {
            // Keep the previous set — see fetchExtraCollections().
            qCWarning(GRAPH_LOG) << "todo list fetch failed, keeping cached collections:" << job->errorText();
        }
        fetchFolderTree();
    });
    req->start();
}

void GraphResource::fetchFolderTree()
{
    qCDebug(GRAPH_LOG) << "retrieveCollections, incremental:" << !mFolderDeltaLink.isEmpty();
    // GET /me/mailFolders/delta  (uses stored top-level deltaLink for incremental sync)
    auto job = new GraphFetchFoldersJob(mClient, mRootCollection, mFolderDeltaLink, mSyncContext.get());
    connect(job, &KJob::result, this, &GraphResource::fetchFoldersJobFinished);
    job->start();
}

void GraphResource::applySpecialAttributes(Akonadi::Collection &col)
{
    const auto it = mSpecialFolderIndex.constFind(col.remoteId());
    if (it == mSpecialFolderIndex.constEnd()) {
        return;
    }
    const SpecialFolder &sf = kSpecialFolders[it.value()];
    col.attribute<SpecialCollectionAttribute>(Collection::AddIfMissing)->setCollectionType(QByteArray(sf.attributeType));
    auto *display = col.attribute<EntityDisplayAttribute>(Collection::AddIfMissing);
    if (display->iconName().isEmpty()) {
        display->setIconName(QLatin1String(sf.iconName));
    }
    if (!SpecialMailCollections::self()->registerCollection(sf.type, col)) {
        qCWarning(GRAPH_LOG) << "could not register special collection" << col.name() << "as" << sf.attributeType;
    }
    qCDebug(GRAPH_LOG) << "tagged special collection" << col.name() << "as" << sf.attributeType;
}

void GraphResource::fetchFoldersJobFinished(KJob *job)
{
    if (job->error()) {
        cancelTask(job->errorText());
        return;
    }
    auto *fj = qobject_cast<GraphFetchFoldersJob *>(job);
    mFolderDeltaLink = fj->deltaLink();
    mSettings->setFolderDeltaLink(mFolderDeltaLink);
    mSettings->save();

    // The job resolved the real msgfolderroot id; folders reference it as parent.
    mRootCollection = fj->rootCollection();
    mRootCollection.setName(name());

    qCDebug(GRAPH_LOG) << "folders fetched, incremental:" << fj->isIncremental() << "all:" << fj->allCollections().size()
                       << "changed:" << fj->changedCollections().size() << "removed:" << fj->removedCollections().size();

    // Parent the calendar/contact/todo collections under the account root. They are
    // re-fetched fresh on every tree sync, so deliver them as changed in the
    // incremental case too — otherwise a newly created list would never show up.
    Collection::List extra;
    for (Collection col : std::as_const(mExtraCollections)) {
        Collection parent;
        parent.setRemoteId(mRootCollection.remoteId());
        col.setParentCollection(parent);
        extra.append(col);
    }

    // The extra collections come from plain list requests, not a delta — track their
    // ids so a calendar/list deleted on the server is reported as removed too.
    QSet<QString> currentExtraIds;
    for (const Collection &col : std::as_const(extra)) {
        currentExtraIds.insert(col.remoteId());
    }

    if (fj->isIncremental()) {
        Collection::List changed = fj->changedCollections();
        for (Collection &col : changed) {
            applySpecialAttributes(col);
        }
        changed.append(extra);
        Collection::List removed = fj->removedCollections();
        for (const QString &gone : mKnownExtraIds - currentExtraIds) {
            Collection col;
            col.setRemoteId(gone);
            removed.append(col);
        }
        if (removed.isEmpty()) {
            collectionsRetrievedIncremental(changed, removed);
        } else {
            deliverIncrementalTree(changed, removed);
        }
    } else {
        Collection::List cols = fj->allCollections();
        for (Collection &col : cols) {
            applySpecialAttributes(col);
        }
        cols.prepend(mRootCollection);
        cols.append(extra);
        collectionsRetrieved(cols);
    }
    mKnownExtraIds = currentExtraIds;
}

void GraphResource::deliverIncrementalTree(const Akonadi::Collection::List &changed, const Akonadi::Collection::List &removed)
{
    // CollectionSync matches a removed collection only inside its parent's bucket, so
    // a tombstone carrying just the remote id is silently dropped. Resolve each one to
    // the locally cached collection (whose parent chain is intact) before delivering.
    auto fetch = new CollectionFetchJob(Collection::root(), CollectionFetchJob::Recursive, this);
    fetch->fetchScope().setResource(identifier());
    fetch->fetchScope().setAncestorRetrieval(CollectionFetchScope::Parent);
    connect(fetch, &CollectionFetchJob::result, mSyncContext.get(), [this, changed, removed](KJob *job) {
        Collection::List resolved;
        if (job->error()) {
            qCWarning(GRAPH_LOG) << "could not resolve removed collections:" << job->errorText();
        } else {
            QHash<QString, Collection> byRid;
            const auto locals = qobject_cast<CollectionFetchJob *>(job)->collections();
            for (const Collection &col : locals) {
                byRid.insert(col.remoteId(), col);
            }
            for (const Collection &col : removed) {
                const auto it = byRid.constFind(col.remoteId());
                if (it != byRid.constEnd()) {
                    resolved.append(*it);
                } // not found locally -> already gone
            }
            qCDebug(GRAPH_LOG) << "resolved" << resolved.size() << "of" << removed.size() << "removed collections";
        }
        collectionsRetrievedIncremental(changed, resolved);
    });
}

void GraphResource::retrieveItems(const Akonadi::Collection &collection)
{
    if (!mSettings->immutableIdsMigrated()) {
        cancelTask(i18n("Waiting for the item identifier migration to finish"));
        return;
    }
    const QStringList mimeTypes = collection.contentMimeTypes();
    if (mimeTypes.contains(GraphEventHandler::mimeType()) || mimeTypes.contains(GraphContactHandler::mimeType())
        || mimeTypes.contains(GraphTodoHandler::mimeType())) {
        // Calendar/contacts/tasks: delta change tracking, payloads delivered whole.
        const auto type = mimeTypes.contains(GraphEventHandler::mimeType()) ? GraphFetchPimItemsJob::Type::Events
            : mimeTypes.contains(GraphTodoHandler::mimeType())              ? GraphFetchPimItemsJob::Type::Todos
                                                                            : GraphFetchPimItemsJob::Type::Contacts;
        auto job = new GraphFetchPimItemsJob(mClient, collection, type, collectionDeltaLink(collection), mSyncContext.get());
        connect(job, &KJob::result, this, &GraphResource::fetchPimItemsJobFinished);
        job->start();
        return;
    }

    // Mail: GET /me/mailFolders/{id}/messages/delta  (per-collection deltaLink)
    const QString deltaLink = collectionDeltaLink(collection);
    auto job = new GraphFetchItemsJob(mClient, collection, deltaLink, mSyncContext.get());
    connect(job, &KJob::result, this, &GraphResource::fetchItemsJobFinished);
    job->start();
}

void GraphResource::fetchItemsJobFinished(KJob *job)
{
    if (job->error()) {
        cancelTask(job->errorText());
        return;
    }
    auto *fj = qobject_cast<GraphFetchItemsJob *>(job);
    qCDebug(GRAPH_LOG) << "mail delta" << fj->collection().name() << "changed:" << fj->changedItems().size() << "removed:" << fj->removedItems().size()
                       << "deltaLink:" << (fj->deltaLink().isEmpty() ? "none" : "present");
    // Delta returns light stubs (id/flags); payload is fetched on demand below.
    if (fj->isFullListing()) {
        // Also drops what an incomplete earlier sync left behind locally.
        syncItemsFull(fj->collection(), fj->changedItems(), fj->deltaLink());
        return;
    }
    deliverItemsIncremental(fj->collection(), fj->changedItems(), fj->removedItems(), fj->deltaLink());
}

void GraphResource::fetchPimItemsJobFinished(KJob *job)
{
    if (job->error()) {
        cancelTask(job->errorText());
        return;
    }
    auto *fj = qobject_cast<GraphFetchPimItemsJob *>(job);
    qCDebug(GRAPH_LOG) << "pim delta" << fj->collection().name() << "changed:" << fj->changedItems().size() << "removed:" << fj->removedItems().size()
                       << "deltaLink:" << (fj->deltaLink().isEmpty() ? "none" : "present");
    deliverItemsIncremental(fj->collection(), fj->changedItems(), fj->removedItems(), fj->deltaLink());
}

void GraphResource::deliverItemsIncremental(const Collection &collection, const Item::List &changed, const Item::List &removed, const QString &deltaLink)
{
    // Deltas may tombstone items this cache never saw (removed server-side between two
    // polls, or emitted under a different id encoding by old Graph responses). ItemSync
    // aborts on such deletes, which would wedge the collection: the deltaLink is only
    // advanced after a successful commit, so the same tombstone would fail every poll.
    if (!removed.isEmpty()) {
        auto known = new ItemFetchJob(collection, this);
        known->fetchScope().setFetchModificationTime(false);
        connect(known, &ItemFetchJob::result, mSyncContext.get(), [this, collection, changed, removed, deltaLink, known](KJob *job) {
            if (job->error()) {
                cancelTask(job->errorText());
                return;
            }
            QSet<QString> localRids;
            const auto items = known->items();
            for (const Item &item : items) {
                localRids.insert(item.remoteId());
            }
            Item::List knownRemoved;
            for (const Item &item : removed) {
                if (localRids.contains(item.remoteId())) {
                    knownRemoved.append(item);
                }
            }
            if (knownRemoved.size() != removed.size()) {
                qCDebug(GRAPH_LOG) << "dropping" << removed.size() - knownRemoved.size() << "tombstones for items not in the local cache";
            }
            syncItemsIncremental(collection, changed, knownRemoved, deltaLink);
        });
        return;
    }
    syncItemsIncremental(collection, changed, removed, deltaLink);
}

void GraphResource::syncItemsIncremental(const Collection &collection, const Item::List &changed, const Item::List &removed, const QString &deltaLink)
{
    // Connect before feeding: an empty delta finishes inside setIncrementalSyncItems().
    createItemSync(collection, deltaLink)->setIncrementalSyncItems(changed, removed);
}

void GraphResource::syncItemsFull(const Collection &collection, const Item::List &items, const QString &deltaLink)
{
    createItemSync(collection, deltaLink)->setFullSyncItems(items);
}

ItemSync *GraphResource::createItemSync(const Collection &collection, const QString &deltaLink)
{
    // Run the ItemSync ourselves instead of via itemsRetrieved[Incremental]() so the
    // deltaLink is persisted only after the local commit succeeded. Saving it upfront
    // (as ResourceBase's flow forces) silently loses the whole batch when the commit
    // fails: the next delta starts after the never-applied changes.
    auto sync = new ItemSync(collection, {}, this);
    mItemSync = sync;
    sync->setTransactionMode(ItemSync::SingleTransaction);
    connect(sync, &ItemSync::result, mSyncContext.get(), [this, collection, deltaLink](KJob *job) {
        mItemSync = nullptr;
        if (job->error()) {
            cancelTask(job->errorText());
            return;
        }
        saveCollectionDeltaLink(collection, deltaLink);
        itemsRetrievalDone();
    });
    return sync;
}

bool GraphResource::retrieveItems(const Akonadi::Item::List &items, [[maybe_unused]] const QSet<QByteArray> &parts)
{
    // Calendar/contact payloads are delivered whole during collection sync; if Akonadi
    // still asks (cache miss), the items already carry their payload, so just return them.
    if (!items.isEmpty()) {
        const QString mime = items.constFirst().mimeType();
        if (mime == GraphEventHandler::mimeType() || mime == GraphContactHandler::mimeType() || mime == GraphTodoHandler::mimeType()) {
            if (items.constFirst().hasPayload()) {
                itemsRetrieved(items);
                return true;
            }
            // Cache miss: re-fetch each requested event/contact/task individually and
            // rebuild its payload. (Rare — payloads are normally cached from the delta sync.)
            const bool isEvent = mime == GraphEventHandler::mimeType();
            const bool isTodo = mime == GraphTodoHandler::mimeType();
            auto pending = std::make_shared<Item::List>();
            auto remaining = std::make_shared<int>(items.size());
            for (const Item &item : items) {
                auto req = new GraphRequest(mClient, mSyncContext.get());
                if (isEvent) {
                    req->setPath(QStringLiteral("/me/events/%1").arg(item.remoteId()));
                } else if (isTodo) {
                    req->setPath(QStringLiteral("/me/todo/lists/%1/tasks/%2").arg(item.parentCollection().remoteId(), item.remoteId()));
                } else {
                    req->setPath(QStringLiteral("/me/contacts/%1").arg(item.remoteId()));
                }
                connect(req, &KJob::result, mSyncContext.get(), [this, item, req, isEvent, isTodo, pending, remaining](KJob *j) {
                    if (!j->error()) {
                        Item filled(item);
                        if (isEvent) {
                            auto ev = GraphEventHandler::toEvent(req->responseObject());
                            if (ev) {
                                filled.setRemoteRevision(GraphEventHandler::eventRevision(req->responseObject()));
                                filled.setPayload<KCalendarCore::Incidence::Ptr>(ev);
                            }
                        } else if (isTodo) {
                            auto todo = GraphTodoHandler::toTodo(req->responseObject());
                            if (todo) {
                                filled.setPayload<KCalendarCore::Incidence::Ptr>(todo);
                            }
                        } else {
                            filled.setPayload<KContacts::Addressee>(GraphContactHandler::toAddressee(req->responseObject()));
                        }
                        pending->append(filled);
                    }
                    if (--(*remaining) == 0) {
                        deliverFreshPayloads(*pending);
                    }
                });
                req->start();
            }
            return true;
        }
    }

    // Mail: GET /me/messages/{id}/$value  -> raw MIME -> KMime::Message
    auto job = new GraphFetchItemPayloadJob(mClient, items, mSyncContext.get());
    connect(job, &KJob::result, this, &GraphResource::fetchPayloadJobFinished);
    job->start();
    return true;
}

void GraphResource::fetchPayloadJobFinished(KJob *job)
{
    if (job->error()) {
        qCWarning(GRAPH_LOG) << "payload fetch failed:" << job->errorText();
        cancelTask(job->errorText());
        return;
    }
    auto *fj = qobject_cast<GraphFetchItemPayloadJob *>(job);
    deliverFreshPayloads(fj->items());
}

void GraphResource::deliverFreshPayloads(const Item::List &filled)
{
    if (filled.isEmpty()) {
        cancelTask(i18n("The requested items no longer exist"));
        return;
    }
    // The items in a retrieval request carry the revision from when the request was
    // queued; a delta poll delivering e.g. a read-state change in the meantime bumps
    // it and the payload store then aborts with a revision conflict. Deliver on
    // freshly fetched items instead. Copy the payload and, for events, the matching
    // event revision, leaving flags and other metadata alone.
    auto fetch = new ItemFetchJob(filled, this);
    fetch->fetchScope().setFetchModificationTime(false);
    fetch->fetchScope().setAncestorRetrieval(ItemFetchScope::Parent);
    connect(fetch, &ItemFetchJob::result, mSyncContext.get(), [this, filled, fetch](KJob *job) {
        if (job->error()) {
            cancelTask(job->errorText());
            return;
        }
        QHash<Item::Id, const Item *> byId;
        for (const Item &item : filled) {
            byId.insert(item.id(), &item);
        }
        Item::List fresh = fetch->items();
        for (Item &item : fresh) {
            if (const Item *source = byId.value(item.id())) {
                item.setPayloadFromData(source->payloadData());
                if (item.mimeType() == GraphEventHandler::mimeType()) {
                    item.setRemoteRevision(source->remoteRevision());
                }
            }
        }
        if (fresh.isEmpty()) {
            cancelTask(i18n("The requested items no longer exist"));
            return;
        }
        itemsRetrieved(fresh);
    });
}

// ============================================================================
//  Change replay: local -> Graph   (Phase 2/3)
// ============================================================================

void GraphResource::itemsFlagsChanged(const Item::List &items,
                                      [[maybe_unused]] const QSet<QByteArray> &addedFlags,
                                      [[maybe_unused]] const QSet<QByteArray> &removedFlags)
{
    beginReplay();
    qCDebug(GRAPH_LOG) << "replay: flags changed on" << items.size() << "items";
    // item.flags() already carries the final state, so the added/removed sets are not needed.
    QList<GraphBatchJob::Call> calls;
    calls.reserve(items.size());
    for (const Item &item : items) {
        calls.append({GraphRequest::Method::Patch, QStringLiteral("/me/messages/%1").arg(item.remoteId()), GraphMailHandler::flagPatchBody(item)});
    }
    auto job = new GraphBatchJob(mReplay, calls, this);
    // A flag on a message that is already gone server-side is moot, and failing the
    // whole batch over it would drop the flags of every other message with it.
    job->setIgnoreNotFound(true);
    connect(job, &KJob::result, this, [this](KJob *job) {
        if (job->error()) {
            cancelTask(job->errorText());
        } else {
            // Flags change neither the remote ID nor the payload. Marking
            // an item clean here can hide a later edit to its contents.
            changeProcessed();
        }
    });
    job->start();
}

void GraphResource::itemChanged(const Item &item, const QSet<QByteArray> &partIdentifiers)
{
    beginReplay();
    qCDebug(GRAPH_LOG) << "replay: item changed" << item.remoteId() << item.mimeType() << "parts" << partIdentifiers;
    const QString mime = item.mimeType();
    if (mime == GraphEventHandler::mimeType() && item.hasPayload<KCalendarCore::Incidence::Ptr>()) {
        auto incidence = item.payload<KCalendarCore::Incidence::Ptr>();
        auto event = incidence.dynamicCast<KCalendarCore::Event>();
        if (event) {
            const auto update = GraphEventHandler::toJsonForUpdate(event, item.remoteRevision());
            if (!GraphEventHandler::hasFullBody(item.remoteRevision())) {
                qCWarning(GRAPH_LOG) << "Skipping an unverified event description until the next sync";
                if (!update.patch.contains(QLatin1String("showAs"))) {
                    qCWarning(GRAPH_LOG) << "Skipping an ambiguous busy state from the old calendar cache";
                }
            }
            // changeCommitted() stores the remote revision without overwriting
            // an edit made while the request was in flight.
            patchPimItem(item, QStringLiteral("/me/events/%1").arg(item.remoteId()), update.patch, [revision = update.revision](Item &updated) {
                updated.setRemoteRevision(revision);
            });
            return;
        }
    } else if (mime == GraphContactHandler::mimeType() && item.hasPayload<KContacts::Addressee>()) {
        patchPimItem(item, QStringLiteral("/me/contacts/%1").arg(item.remoteId()), GraphContactHandler::toJson(item.payload<KContacts::Addressee>()));
        return;
    } else if (mime == GraphTodoHandler::mimeType() && item.hasPayload<KCalendarCore::Incidence::Ptr>()) {
        auto todo = item.payload<KCalendarCore::Incidence::Ptr>().dynamicCast<KCalendarCore::Todo>();
        if (todo) {
            const QString readModified = GraphTodoHandler::serverModified(todo);
            const auto written = mWrittenDue.constFind(item.id());
            if (written != mWrittenDue.cend() && !readModified.isEmpty() && written->first == readModified) {
                // No sync since an earlier change wrote a due date: that is the server's now.
                todo = KCalendarCore::Todo::Ptr(todo->clone());
                GraphTodoHandler::setServerDue(todo, written->second);
            } else if (written != mWrittenDue.cend()) {
                mWrittenDue.erase(written); // a sync brought the task back since
            }
            const QJsonObject body = GraphTodoHandler::toJson(todo);
            const QString sentDue = body.value(QLatin1String("dueDateTime")).toObject().value(QLatin1String("dateTime")).toString().left(10);
            patchPimItem(item,
                         QStringLiteral("/me/todo/lists/%1/tasks/%2").arg(item.parentCollection().remoteId(), item.remoteId()),
                         body,
                         [this, id = item.id(), readModified, sentDue](Item &) {
                             if (!sentDue.isEmpty()) {
                                 mWrittenDue.insert(id, {readModified, sentDue});
                             }
                         });
            return;
        }
    }
    // Mail: Graph cannot replace an existing message's MIME in place. For a draft the
    // updated MIME is the complete truth, so recreate it: POST the new MIME (which
    // Graph only accepts as a draft — exactly what we want), then delete the old copy.
    if (mime == GraphMailHandler::mimeType() && partIdentifiers.contains(QByteArrayLiteral("PLD:RFC822")) && item.hasPayload<std::shared_ptr<KMime::Message>>()
        && isDraftsCollection(item.parentCollection())) {
        replaceDraft(item);
        return;
    }
    // Other mail edits (attribute-only changes, non-draft folders) stay local-only.
    changeProcessed();
}

bool GraphResource::isDraftsCollection(const Akonadi::Collection &col) const
{
    const auto it = mSpecialFolderIndex.constFind(col.remoteId());
    return it != mSpecialFolderIndex.constEnd() && qstrcmp(kSpecialFolders[it.value()].attributeType, "drafts") == 0;
}

void GraphResource::replaceDraft(const Akonadi::Item &item)
{
    const auto [rawMime, contentType] = GraphMailHandler::createFromMime(item);
    if (rawMime.isEmpty()) {
        changeProcessed();
        return;
    }
    // Create first, delete afterwards — a failure in between must never lose content.
    createMimeMessage(rawMime, contentType, item.parentCollection().remoteId(), [this, item](const QString &newId, const QString &error) {
        if (newId.isEmpty()) {
            cancelTask(error);
            return;
        }
        auto del = new GraphRequest(mReplay, this);
        del->setMethod(GraphRequest::Method::Delete);
        del->setPath(QStringLiteral("/me/messages/%1").arg(item.remoteId()));
        connect(del, &KJob::result, this, [this, item, newId, del](KJob *dj) {
            if (dj->error() && del->httpStatus() != 404) {
                // The new draft exists; committing it is still right. The stale copy
                // will surface in the next delta and can be deleted by the user.
                qCWarning(GRAPH_LOG) << "could not delete the old draft" << item.remoteId() << ":" << dj->errorText();
            }
            Item newItem(item);
            newItem.setRemoteId(newId);
            changeCommitted(newItem);
        });
        del->start();
    });
}

void GraphResource::createMimeMessage(const QByteArray &rawMime,
                                      const QByteArray &contentType,
                                      const QString &targetFolderRid,
                                      const std::function<void(const QString &, const QString &)> &done)
{
    // Graph ingests MIME only on the unscoped /me/messages endpoint — the folder-scoped
    // variant rejects the identical body with HTTP 400 UnableToDeserializePostBody. The
    // message therefore always appears as a draft in the Drafts folder first and has to
    // be moved when the target is some other folder (a move assigns a new id).
    auto create = new GraphRequest(mReplay, this);
    create->setMethod(GraphRequest::Method::Post);
    create->setPath(QStringLiteral("/me/messages"));
    create->setRawBody(rawMime, contentType);
    connect(create, &KJob::result, this, [this, targetFolderRid, done, create](KJob *job) {
        if (job->error()) {
            done(QString(), job->errorText());
            return;
        }
        const QJsonObject response = create->responseObject();
        const QString id = response.value(QLatin1String("id")).toString();
        if (response.value(QLatin1String("parentFolderId")).toString() == targetFolderRid) {
            done(id, QString());
            return;
        }
        auto move = new GraphRequest(mReplay, this);
        move->setMethod(GraphRequest::Method::Post);
        move->setPath(QStringLiteral("/me/messages/%1/move").arg(id));
        move->setBody(QJsonObject{{QStringLiteral("destinationId"), targetFolderRid}});
        connect(move, &KJob::result, this, [move, done](KJob *mj) {
            if (mj->error()) {
                done(QString(), mj->errorText());
                return;
            }
            done(move->responseObject().value(QLatin1String("id")).toString(), QString());
        });
        move->start();
    });
    create->start();
}

void GraphResource::patchPimItem(const Akonadi::Item &item, const QString &path, const QJsonObject &body, const std::function<void(Akonadi::Item &)> &onSuccess)
{
    auto req = new GraphRequest(mReplay, this);
    req->setMethod(GraphRequest::Method::Patch);
    req->setPath(path);
    req->setBody(body);
    connect(req, &KJob::result, this, [this, req, item, body, onSuccess](KJob *job) {
        if (!job->error()) {
            Item updated(item);
            if (onSuccess) {
                onSuccess(updated);
            }
            putContactPhotoThenCommit(updated);
            return;
        }
        const int status = req->httpStatus();
        const bool tracksFields =
            item.mimeType() == GraphEventHandler::mimeType() && (body.contains(QLatin1String("body")) || body.contains(QLatin1String("location")));
        if (!tracksFields || (status >= 400 && status < 500 && status != 408)) {
            cancelTask(job->errorText());
            return;
        }
        // Graph may have applied the edit before the connection failed. Do not
        // suppress a subsequent revert or mark this failed write as committed.
        Item pending(item.id());
        pending.setRemoteRevision(GraphEventHandler::unconfirmedRevision(item.remoteRevision(), body));
        auto invalidate = new ItemModifyJob(pending, this);
        connect(invalidate, &KJob::result, this, [this, message = job->errorText()](KJob *save) {
            if (save->error()) {
                qCWarning(GRAPH_LOG) << "Could not invalidate the event revision" << save->errorText();
            }
            cancelTask(message);
        });
    });
    req->start();
}

void GraphResource::itemAdded(const Item &item, const Collection &collection)
{
    beginReplay();
    qCDebug(GRAPH_LOG) << "replay: item added to" << collection.name() << item.mimeType();
    const QString mime = item.mimeType();
    // Calendar event -> POST /me/calendars/{cal}/events
    if (mime == GraphEventHandler::mimeType()) {
        KCalendarCore::Event::Ptr event;
        if (item.hasPayload<KCalendarCore::Incidence::Ptr>()) {
            event = item.payload<KCalendarCore::Incidence::Ptr>().dynamicCast<KCalendarCore::Event>();
        } else if (item.hasPayload<KCalendarCore::Event::Ptr>()) {
            event = item.payload<KCalendarCore::Event::Ptr>();
        }
        if (event) {
            const auto body = GraphEventHandler::toJson(event);
            Item created(item);
            created.setRemoteRevision(GraphEventHandler::eventRevision(body));
            postPimItem(created, QStringLiteral("/me/calendars/%1/events").arg(collection.remoteId()), body);
        } else {
            qCWarning(GRAPH_LOG) << "event itemAdded without usable payload";
            changeProcessed();
        }
        return;
    }
    // Contact -> POST /me/contacts (default folder)
    if (mime == GraphContactHandler::mimeType()) {
        if (item.hasPayload<KContacts::Addressee>()) {
            postPimItem(item, QStringLiteral("/me/contacts"), GraphContactHandler::toJson(item.payload<KContacts::Addressee>()));
        } else {
            changeProcessed();
        }
        return;
    }
    // Task -> POST /me/todo/lists/{list}/tasks
    if (mime == GraphTodoHandler::mimeType()) {
        KCalendarCore::Todo::Ptr todo;
        if (item.hasPayload<KCalendarCore::Incidence::Ptr>()) {
            todo = item.payload<KCalendarCore::Incidence::Ptr>().dynamicCast<KCalendarCore::Todo>();
        }
        if (todo) {
            postPimItem(item, QStringLiteral("/me/todo/lists/%1/tasks").arg(collection.remoteId()), GraphTodoHandler::toJsonForCreate(todo));
        } else {
            qCWarning(GRAPH_LOG) << "todo itemAdded without usable payload";
            changeProcessed();
        }
        return;
    }

    // Server-side sent copy: Graph files the message into "Sent Items" itself when the
    // MTA calls /send. If KMail then also files an Fcc copy here, adopt the server's copy
    // (matched by Message-ID) instead of POSTing a duplicate.
    if (!mSentFolderRemoteId.isEmpty() && collection.remoteId() == mSentFolderRemoteId && item.hasPayload<std::shared_ptr<KMime::Message>>()) {
        const auto msg = item.payload<std::shared_ptr<KMime::Message>>();
        auto *midHeader = msg->messageID(KMime::DontCreate);
        const QString messageId = midHeader ? midHeader->asUnicodeString() : QString();
        if (!messageId.isEmpty()) {
            reconcileSentItem(item, messageId);
            return;
        }
    }

    const auto [rawMime, contentType] = GraphMailHandler::createFromMime(item);
    if (rawMime.isEmpty()) {
        changeProcessed();
        return;
    }
    createMimeMessage(rawMime, contentType, collection.remoteId(), [this, item](const QString &newId, const QString &error) {
        if (newId.isEmpty()) {
            cancelTask(error);
            return;
        }
        Item newItem(item);
        newItem.setRemoteId(newId);
        changeCommitted(newItem);
    });
}

void GraphResource::postPimItem(const Akonadi::Item &item, const QString &path, const QJsonObject &body)
{
    auto req = new GraphRequest(mReplay, this);
    req->setMethod(GraphRequest::Method::Post);
    req->setPath(path);
    req->setBody(body);
    connect(req, &KJob::result, this, [this, item, req](KJob *job) {
        if (job->error()) {
            cancelTask(job->errorText());
            return;
        }
        Item newItem(item);
        newItem.setRemoteId(req->responseObject().value(QLatin1String("id")).toString());
        putContactPhotoThenCommit(newItem);
    });
    req->start();
}

struct GraphResource::PimMove {
    Item::List items;
    Item::List committed;
    Item::List unmoved;
    QHash<Item::Id, Collection> sources;
    Collection destination;
    QList<QJsonObject> bodies;
    qsizetype next = 0;
};

void GraphResource::movePimItems(const Item::List &items, const Collection &source, const Collection &destination)
{
    auto move = std::make_shared<PimMove>();
    move->destination = destination;
    for (const auto &item : items) {
        const auto previous = mPendingMoveSources.take(item.id());
        const auto original = previous.original.isValid() && previous.nextSource == source.id() ? previous.original : source;
        if (original == destination) {
            // A -> B failed while B -> A was already queued. Nothing to copy.
            continue;
        }
        move->sources.insert(item.id(), original);
        if (isMeeting(item)) {
            // Deleting a meeting cancels it or declines the invitation. Do
            // not even prepare a copy, but keep moving ordinary events.
            move->unmoved.append(item);
        } else {
            move->items.append(item);
        }
    }

    // Prepare the whole batch before the first POST. A missing description
    // must not leave the first few events in a different calendar.
    QList<GraphBatchJob::Call> calls;
    QList<qsizetype> previews;
    for (const auto &item : std::as_const(move->items)) {
        const auto incidence = item.hasPayload<KCalendarCore::Incidence::Ptr>() ? item.payload<KCalendarCore::Incidence::Ptr>() : nullptr;
        if (item.mimeType() == GraphTodoHandler::mimeType()) {
            const auto todo = incidence.dynamicCast<KCalendarCore::Todo>();
            if (!todo) {
                failPimMove(move, i18n("Cannot move task %1: no payload", item.remoteId()));
                return;
            }
            move->bodies.append(GraphTodoHandler::toJsonForCreate(todo));
        } else {
            const auto event = incidence.dynamicCast<KCalendarCore::Event>();
            if (!event) {
                failPimMove(move, i18n("Cannot move event %1: no payload", item.remoteId()));
                return;
            }
            if (!GraphEventHandler::hasFullBody(item.remoteRevision())) {
                previews.append(move->bodies.size());
                calls.append({GraphRequest::Method::Get, QStringLiteral("/me/events/%1?$select=body,showAs").arg(item.remoteId()), {}});
            }
            move->bodies.append(GraphEventHandler::toJson(event, item.remoteRevision()));
        }
    }

    if (calls.isEmpty()) {
        moveNextPimItem(move);
        return;
    }
    auto fetch = new GraphBatchJob(mReplay, calls, this);
    connect(fetch, &KJob::result, this, [this, move, fetch, previews](KJob *job) {
        if (job->error()) {
            failPimMove(move, job->errorText());
            return;
        }
        const auto responses = fetch->responses();
        for (qsizetype i = 0; i < previews.size(); ++i) {
            const auto index = previews.at(i);
            if (!GraphEventHandler::restoreBodyForMove(move->bodies[index], responses.at(i), move->items.at(index).remoteRevision())) {
                failPimMove(move, i18n("Cannot move the event because its full description is unavailable."));
                return;
            }
        }
        moveNextPimItem(move);
    });
    fetch->start();
}

void GraphResource::moveNextPimItem(const std::shared_ptr<PimMove> &move)
{
    if (move->next == move->items.size()) {
        finishMoves(move);
        return;
    }

    const bool isTodo = move->items.at(move->next).mimeType() == GraphTodoHandler::mimeType();
    auto create = new GraphRequest(mReplay, this);
    create->setMethod(GraphRequest::Method::Post);
    create->setPath(isTodo ? QStringLiteral("/me/todo/lists/%1/tasks").arg(move->destination.remoteId())
                           : QStringLiteral("/me/calendars/%1/events").arg(move->destination.remoteId()));
    create->setBody(move->bodies.at(move->next));
    connect(create, &KJob::result, this, [this, create, move, isTodo](KJob *job) {
        if (job->error()) {
            failPimMove(move, job->errorText());
            return;
        }
        const QString newId = create->responseObject().value(QLatin1String("id")).toString();
        if (newId.isEmpty()) {
            failPimMove(move, i18n("Cannot remove the original item because the server returned no ID for the copy."));
            return;
        }
        const auto &original = move->items.at(move->next);
        const auto oldId = original.remoteId();
        auto del = new GraphRequest(mReplay, this);
        del->setMethod(GraphRequest::Method::Delete);
        del->setPath(isTodo ? QStringLiteral("/me/todo/lists/%1/tasks/%2").arg(move->sources.value(original.id()).remoteId(), oldId)
                            : QStringLiteral("/me/events/%1").arg(oldId));
        connect(del, &KJob::result, this, [this, del, move, newId, isTodo](KJob *dj) {
            if (dj->error() && del->httpStatus() != 404) {
                failPimMove(move, dj->errorText());
                return;
            }
            auto &item = move->items[move->next];
            item.setRemoteId(newId);
            if (!isTodo) {
                item.setRemoteRevision(GraphEventHandler::revisionAfterWrite(move->bodies.at(move->next), item.remoteRevision()));
            }
            move->committed.append(item);
            ++move->next;
            moveNextPimItem(move);
        });
        del->start();
    });
    create->start();
}

void GraphResource::failPimMove(const std::shared_ptr<PimMove> &move, const QString &message)
{
    Q_EMIT error(message);
    move->unmoved += move->items.sliced(move->next);
    finishMoves(move);
}

void GraphResource::finishMoves(const std::shared_ptr<PimMove> &move)
{
    // A message may already have passed through several folders before
    // replay. Ask Graph for its actual home. Keep the recorded source as a
    // fallback if Graph cannot tell us. Meetings always use the recorded
    // source: /me/events/{id}/calendar can name a different calendar.
    QList<GraphBatchJob::Call> calls;
    QList<Item::Id> ids;
    for (const Item &item : std::as_const(move->unmoved)) {
        if (item.mimeType() != GraphMailHandler::mimeType()) {
            continue;
        }
        calls.append({GraphRequest::Method::Get, QStringLiteral("/me/messages/%1?$select=parentFolderId").arg(item.remoteId()), {}});
        ids.append(item.id());
    }
    if (calls.isEmpty()) {
        returnNextItem(move);
        return;
    }
    auto job = new GraphBatchJob(mReplay, calls, this);
    job->setIgnoreNotFound(true);
    connect(job, &KJob::result, this, [this, move, job, ids] {
        QHash<Item::Id, QString> homes;
        const auto responses = job->responses();
        for (qsizetype i = 0; i < responses.size(); ++i) {
            const auto home = responses.at(i).value(QLatin1String("parentFolderId")).toString();
            if (!home.isEmpty() && home != move->sources.value(ids.at(i)).remoteId()) {
                homes.insert(ids.at(i), home);
            }
        }
        if (homes.isEmpty()) {
            returnNextItem(move);
            return;
        }

        auto fetch = new CollectionFetchJob(Collection::root(), CollectionFetchJob::Recursive, this);
        fetch->fetchScope().setResource(identifier());
        connect(fetch, &KJob::result, this, [this, move, fetch, homes] {
            QHash<QString, Collection> folders;
            const auto collections = fetch->collections();
            for (const auto &folder : collections) {
                if (!folder.isVirtual() && folder.contentMimeTypes().contains(GraphMailHandler::mimeType())) {
                    folders.insert(folder.remoteId(), folder);
                }
            }
            for (auto it = homes.cbegin(); it != homes.cend(); ++it) {
                if (folders.contains(it.value())) {
                    move->sources.insert(it.key(), folders.value(it.value()));
                }
            }
            returnNextItem(move);
        });
    });
    job->start();
}

void GraphResource::returnNextItem(const std::shared_ptr<PimMove> &move)
{
    if (move->unmoved.isEmpty()) {
        // Only acknowledge successful writes. Clearing the dirty flag on
        // returned items could hide an edit queued behind the move.
        if (move->committed.isEmpty()) {
            changeProcessed();
        } else {
            changesCommitted(move->committed);
        }
        return;
    }

    const Item item = move->unmoved.takeFirst();
    const auto home = move->sources.value(item.id());
    const bool meeting = isMeeting(item);
    auto undo = new GraphMoveBackJob(item, home, meeting ? Collection() : move->destination, this);
    connect(undo, &KJob::result, this, [this, move, undo, item, home, meeting] {
        if (meeting) {
            // A queued B -> C names B as its source. If the meeting is moved
            // again while that replay runs, it still has to return to A.
            mPendingMoveSources.insert(item.id(), {move->destination.id(), home});
        }
        if (undo->error()) {
            Q_EMIT error(i18nc("@info", "Could not undo the local move of item %1. %2", item.id(), undo->errorString()));
        } else if (undo->outcome() == GraphMoveBackJob::MovedOn) {
            // A -> B failed with B -> C queued. Remember A for that replay,
            // including the list ID needed to delete an original task.
            mPendingMoveSources.insert(item.id(), {move->destination.id(), home});
        } else if (meeting && undo->outcome() == GraphMoveBackJob::Returned) {
            notifyMeetingNotMoved(item);
        }
        returnNextItem(move);
    });
    undo->start();
}

void GraphResource::notifyMeetingNotMoved(const Item &item)
{
    const auto incidence = item.payload<KCalendarCore::Incidence::Ptr>();
    const QString message =
        i18nc("@info",
              "The meeting \"%1\" cannot be moved to another calendar. Removing the original would cancel the meeting or decline the invitation.",
              incidence->summary());
    Q_EMIT error(message);
    KNotification::event(QStringLiteral("meeting-move-refused"),
                         i18nc("@title:notification", "Meeting Not Moved"),
                         message.toHtmlEscaped(),
                         QStringLiteral("view-calendar"),
                         KNotification::CloseOnTimeout,
                         QStringLiteral("akonadi_graph_resource"));
}

void GraphResource::putContactPhotoThenCommit(const Akonadi::Item &item)
{
    if (item.mimeType() != GraphContactHandler::mimeType() || !item.hasPayload<KContacts::Addressee>() || item.remoteId().isEmpty()) {
        changeCommitted(item);
        return;
    }
    const KContacts::Picture photo = item.payload<KContacts::Addressee>().photo();
    QByteArray data = photo.rawData();
    QByteArray contentType = "image/" + (photo.type().isEmpty() ? QByteArray("jpeg") : photo.type().toUtf8());
    if (data.isEmpty() && !photo.data().isNull()) {
        // Editor-set photos may carry only a QImage; encode it for the upload.
        QBuffer buffer(&data);
        buffer.open(QIODevice::WriteOnly);
        photo.data().save(&buffer, "PNG");
        contentType = QByteArrayLiteral("image/png");
    }
    if (data.isEmpty()) {
        // No local photo. Deliberately do not delete a server-side one.
        changeCommitted(item);
        return;
    }
    auto req = new GraphRequest(mReplay, this);
    req->setMethod(GraphRequest::Method::Put);
    req->setPath(QStringLiteral("/me/contacts/%1/photo/$value").arg(item.remoteId()));
    req->setRawBody(data, contentType);
    connect(req, &KJob::result, this, [this, item](KJob *job) {
        if (job->error()) {
            // Best effort: the contact itself is saved; a failed photo upload
            // should not fail the change replay.
            qCWarning(GRAPH_LOG) << "contact photo upload failed for" << item.remoteId() << ":" << job->errorText();
        }
        changeCommitted(item);
    });
    req->start();
}

void GraphResource::reconcileSentItem(const Akonadi::Item &item, const QString &messageId)
{
    // Find Graph's auto-filed copy in Sent Items by its Internet Message-ID.
    // OData string literals escape a single quote by doubling it.
    QString escapedId = messageId;
    escapedId.replace(QLatin1Char('\''), QStringLiteral("''"));
    const QString filter = QStringLiteral("internetMessageId eq '%1'").arg(escapedId);
    auto req = new GraphRequest(mReplay, this);
    req->setPath(QStringLiteral("/me/mailFolders/sentitems/messages?$select=id&$top=1&$filter=%1").arg(QString::fromUtf8(QUrl::toPercentEncoding(filter))));
    connect(req, &KJob::result, this, [this, item, req](KJob *job) {
        if (job->error()) {
            cancelTask(job->errorText());
            return;
        }
        const auto values = req->aggregatedValue();
        if (!values.isEmpty()) {
            Item newItem(item);
            newItem.setRemoteId(values.first().toObject().value(QLatin1String("id")).toString());
            changeCommitted(newItem); // adopt the server copy; no duplicate created
        } else {
            // Auto-copy not visible yet — drop the local duplicate; the next delta
            // sync will bring the server's copy with its real id.
            changeProcessed();
        }
    });
    req->start();
}

void GraphResource::itemsMoved(const Item::List &items, const Collection &source, const Collection &destination)
{
    beginReplay();
    qCDebug(GRAPH_LOG) << "replay: moving" << items.size() << "items from" << source.name() << "to" << destination.name();
    const QString mime = items.isEmpty() ? QString() : items.constFirst().mimeType();
    if (mime == GraphEventHandler::mimeType() || mime == GraphTodoHandler::mimeType()) {
        // Graph has no move API for events or tasks — recreate in the destination and
        // delete the original. Meetings cannot be moved this way.
        movePimItems(items, source, destination);
        return;
    }
    if (mime == GraphContactHandler::mimeType()) {
        // Only the default contacts folder is modelled, so this should be unreachable.
        cancelTask(i18n("Moving contacts between folders is not supported"));
        return;
    }

    QList<GraphBatchJob::Call> calls;
    calls.reserve(items.size());
    QJsonObject body;
    body.insert(QStringLiteral("destinationId"), destination.remoteId());
    for (const Item &item : items) {
        calls.append({GraphRequest::Method::Post, QStringLiteral("/me/messages/%1/move").arg(item.remoteId()), body});
    }
    auto job = new GraphBatchJob(mReplay, calls, this);
    // A message that no longer exists cannot be moved; treat it like any other
    // failed item below rather than failing the other moves too.
    job->setIgnoreNotFound(true);
    connect(job, &KJob::result, this, [this, items, source, job](KJob *kjob) {
        // Graph assigns a new message id on move — push the new remote ids back for
        // every move that went through, even when others failed: with the old id
        // left in place, the next delta of the destination folder would not
        // recognise the message and insert it a second time.
        auto move = std::make_shared<PimMove>();
        const auto responses = job->responses();
        for (qsizetype i = 0; i < items.size(); ++i) {
            Item item = items.at(i);
            const auto newId = responses.at(i).value(QLatin1String("id")).toString();
            if (newId.isEmpty()) {
                move->unmoved.append(item);
                move->sources.insert(item.id(), source);
            } else {
                item.setRemoteId(newId);
                move->committed.append(item);
            }
        }
        if (kjob->error()) {
            Q_EMIT error(kjob->errorText());
        }
        qCDebug(GRAPH_LOG) << "replay: moved" << move->committed.size() << "of" << items.size() << "messages on the server";
        finishMoves(move);
    });
    job->start();
}

void GraphResource::itemsRemoved(const Item::List &items)
{
    beginReplay();
    qCDebug(GRAPH_LOG) << "replay: removing" << items.size() << "items";
    // Calendar/contact/task deletes hit different endpoints (and never carry mail flags).
    const QString mime = items.isEmpty() ? QString() : items.constFirst().mimeType();
    QString pimBase;
    if (mime == GraphEventHandler::mimeType()) {
        pimBase = QStringLiteral("/me/events/%1");
    } else if (mime == GraphContactHandler::mimeType()) {
        pimBase = QStringLiteral("/me/contacts/%1");
    }
    if (!pimBase.isEmpty() || mime == GraphTodoHandler::mimeType()) {
        QList<GraphBatchJob::Call> calls;
        calls.reserve(items.size());
        for (const Item &item : items) {
            // Tasks are addressed through their list; the parent collection carries it.
            const QString path = pimBase.isEmpty() ? QStringLiteral("/me/todo/lists/%1/tasks/%2").arg(item.parentCollection().remoteId(), item.remoteId())
                                                   : pimBase.arg(item.remoteId());
            calls.append({GraphRequest::Method::Delete, path, {}});
        }
        auto job = new GraphBatchJob(mReplay, calls, this);
        job->setIgnoreNotFound(true);
        connect(job, &KJob::result, this, [this](KJob *j) {
            if (j->error()) {
                cancelTask(j->errorText());
            } else {
                changeProcessed();
            }
        });
        job->start();
        return;
    }

    QList<GraphBatchJob::Call> calls;
    calls.reserve(items.size());
    for (const Item &item : items) {
        // DELETE moves to Deleted Items' recoverable items; matches user expectation.
        calls.append({GraphRequest::Method::Delete, QStringLiteral("/me/messages/%1").arg(item.remoteId()), {}});
    }
    auto job = new GraphBatchJob(mReplay, calls, this);
    job->setIgnoreNotFound(true);
    connect(job, &KJob::result, this, [this, count = items.size()](KJob *job) {
        if (job->error()) {
            cancelTask(job->errorText());
        } else {
            qCDebug(GRAPH_LOG) << "replay: deleted" << count << "messages on the server";
            changeProcessed();
        }
    });
    job->start();
}

void GraphResource::collectionAdded(const Collection &collection, const Collection &parent)
{
    beginReplay();
    qCDebug(GRAPH_LOG) << "replay: collection added" << collection.name() << "under" << parent.name();
    QString path;
    QJsonObject body;
    switch (collectionKind(collection)) {
    case CollectionKind::Calendar:
        path = QStringLiteral("/me/calendars");
        body.insert(QStringLiteral("name"), collection.name());
        break;
    case CollectionKind::Todo:
        path = QStringLiteral("/me/todo/lists");
        body.insert(QStringLiteral("displayName"), collection.name());
        break;
    case CollectionKind::Contacts:
        // Only the single built-in contacts folder is modelled.
        qCWarning(GRAPH_LOG) << "contact folder creation is not supported; keeping" << collection.name() << "local-only";
        changeProcessed();
        return;
    case CollectionKind::Mail: {
        const bool topLevel = parent.remoteId() == mRootCollection.remoteId();
        path = topLevel ? QStringLiteral("/me/mailFolders") : QStringLiteral("/me/mailFolders/%1/childFolders").arg(parent.remoteId());
        body.insert(QStringLiteral("displayName"), collection.name());
        break;
    }
    }

    auto req = new GraphRequest(mReplay, this);
    req->setMethod(GraphRequest::Method::Post);
    req->setPath(path);
    req->setBody(body);
    connect(req, &KJob::result, this, [this, collection, req](KJob *job) {
        if (job->error()) {
            cancelTask(job->errorText());
            return;
        }
        Collection col(collection);
        col.setRemoteId(req->responseObject().value(QLatin1String("id")).toString());
        changeCommitted(col);
    });
    req->start();
}

void GraphResource::collectionChanged(const Collection &collection, const QSet<QByteArray> &changedAttributes)
{
    beginReplay();
    qCDebug(GRAPH_LOG) << "replay: collection changed" << collection.name() << changedAttributes;
    if (!changedAttributes.contains("NAME")) {
        changeProcessed(); // only renames are propagated to Graph
        return;
    }
    QString path;
    QString nameField = QStringLiteral("displayName");
    switch (collectionKind(collection)) {
    case CollectionKind::Calendar:
        path = QStringLiteral("/me/calendars/%1").arg(collection.remoteId());
        nameField = QStringLiteral("name");
        break;
    case CollectionKind::Todo:
        path = QStringLiteral("/me/todo/lists/%1").arg(collection.remoteId());
        break;
    case CollectionKind::Contacts:
        changeProcessed(); // the single built-in folder has no server-side name
        return;
    case CollectionKind::Mail:
        path = QStringLiteral("/me/mailFolders/%1").arg(collection.remoteId());
        break;
    }
    QJsonObject body;
    body.insert(nameField, collection.name());
    auto req = new GraphRequest(mReplay, this);
    req->setMethod(GraphRequest::Method::Patch);
    req->setPath(path);
    req->setBody(body);
    connect(req, &KJob::result, this, [this, collection](KJob *job) {
        if (job->error()) {
            cancelTask(job->errorText());
        } else {
            changeCommitted(collection);
        }
    });
    req->start();
}

void GraphResource::collectionMoved(const Collection &collection, [[maybe_unused]] const Collection &source, const Collection &destination)
{
    beginReplay();
    qCDebug(GRAPH_LOG) << "replay: collection moved" << collection.name() << "to" << destination.name();
    if (collectionKind(collection) != CollectionKind::Mail) {
        // Graph calendars/task lists are flat; the next tree sync re-parents the
        // collection under the account root again.
        qCWarning(GRAPH_LOG) << "collection" << collection.name() << "cannot be moved on the server";
        changeProcessed();
        return;
    }
    QJsonObject body;
    body.insert(QStringLiteral("destinationId"), destination.remoteId());
    auto req = new GraphRequest(mReplay, this);
    req->setMethod(GraphRequest::Method::Post);
    req->setPath(QStringLiteral("/me/mailFolders/%1/move").arg(collection.remoteId()));
    req->setBody(body);
    connect(req, &KJob::result, this, [this, collection, req](KJob *job) {
        if (job->error()) {
            cancelTask(job->errorText());
            return;
        }
        Collection col(collection);
        const QString newId = req->responseObject().value(QLatin1String("id")).toString();
        if (!newId.isEmpty()) {
            col.setRemoteId(newId);
        }
        changeCommitted(col);
    });
    req->start();
}

void GraphResource::collectionRemoved(const Collection &collection)
{
    beginReplay();
    qCDebug(GRAPH_LOG) << "replay: collection removed" << collection.name();
    QString path;
    switch (collectionKind(collection)) {
    case CollectionKind::Calendar:
        path = QStringLiteral("/me/calendars/%1").arg(collection.remoteId());
        break;
    case CollectionKind::Todo:
        path = QStringLiteral("/me/todo/lists/%1").arg(collection.remoteId());
        break;
    case CollectionKind::Contacts:
        changeProcessed(); // the built-in folder cannot be deleted; contents sync back
        return;
    case CollectionKind::Mail:
        path = QStringLiteral("/me/mailFolders/%1").arg(collection.remoteId());
        break;
    }
    auto req = new GraphRequest(mReplay, this);
    req->setMethod(GraphRequest::Method::Delete);
    req->setPath(path);
    connect(req, &KJob::result, this, [this, req](KJob *job) {
        if (job->error() && req->httpStatus() != 404) {
            cancelTask(job->errorText());
        } else {
            changeProcessed();
        }
    });
    req->start();
}

// ============================================================================
//  Sending (called via D-Bus from graphmtaresource)
// ============================================================================

void GraphResource::sendItem([[maybe_unused]] const Item &item)
{
    // Sending goes through the MTA agent -> sendMessage(); nothing to do here.
}

void GraphResource::sendMessage(const QString &id, const QByteArray &content)
{
    // 1. Create a draft from the raw MIME (base64, Content-Type: text/plain)...
    auto createReq = new GraphRequest(mClient, this);
    createReq->setMethod(GraphRequest::Method::Post);
    createReq->setPath(QStringLiteral("/me/messages"));
    createReq->setRawBody(content.toBase64(), QByteArrayLiteral("text/plain"));
    connect(createReq, &KJob::result, this, [this, id, createReq](KJob *job) {
        if (job->error()) {
            Q_EMIT messageSent(id, job->errorText());
            return;
        }
        const QString draftId = createReq->responseObject().value(QLatin1String("id")).toString();
        // 2. ...then send it.
        auto sendReq = new GraphRequest(mClient, this);
        sendReq->setMethod(GraphRequest::Method::Post);
        sendReq->setPath(QStringLiteral("/me/messages/%1/send").arg(draftId));
        connect(sendReq, &KJob::result, this, [this, id](KJob *job) {
            Q_EMIT messageSent(id, job->error() ? job->errorText() : QString());
        });
        sendReq->start();
    });
    createReq->start();
}

void GraphResource::clearFolderSyncState()
{
    mFolderDeltaLink.clear();
    mSettings->setFolderDeltaLink(QString());
    mSettings->save();

    // Also drop the per-collection message deltaLinks so the next sync re-lists
    // every message (items are merged by remoteId, nothing is duplicated).
    auto fetch = new CollectionFetchJob(Collection::root(), CollectionFetchJob::Recursive, this);
    fetch->fetchScope().setResource(identifier());
    connect(fetch, &CollectionFetchJob::collectionsReceived, this, [this](const Collection::List &cols) {
        for (const Collection &col : cols) {
            if (col.hasAttribute<GraphSyncStateAttribute>()) {
                Collection modified(col);
                modified.removeAttribute<GraphSyncStateAttribute>();
                (new CollectionModifyJob(modified, this))->start();
            }
        }
    });
}

// ----- delta-link (sync state) helpers -----
int GraphResource::syncStateVersion(const Collection &col)
{
    switch (collectionKind(col)) {
    case CollectionKind::Mail:
        return kMailSyncStateVersion;
    case CollectionKind::Calendar:
        return kCalendarSyncStateVersion;
    case CollectionKind::Todo:
        return kTodoSyncStateVersion;
    case CollectionKind::Contacts:
        return 0;
    }
    return 0;
}

QString GraphResource::collectionDeltaLink(const Collection &col)
{
    const auto *attr = col.attribute<GraphSyncStateAttribute>();
    if (!attr) {
        return {};
    }
    if (attr->version() < syncStateVersion(col)) {
        qCDebug(GRAPH_LOG) << "listing" << col.name() << "afresh, its sync state is outdated";
        return {};
    }
    return attr->deltaLink();
}

void GraphResource::saveCollectionDeltaLink(Collection col, const QString &deltaLink)
{
    col.addAttribute(new GraphSyncStateAttribute(deltaLink, syncStateVersion(col)));
    auto job = new CollectionModifyJob(col, this);
    job->start();
}

AKONADI_RESOURCE_MAIN(GraphResource)

#include "moc_graphresource.cpp"
