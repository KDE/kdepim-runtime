/*
    SPDX-FileCopyrightText: 2026 Malte Zilinski <malte@zilinski.eu>
    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "graphmovebackjob.h"

#include "graph_debug.h"

#include <Akonadi/ChangeRecorder>
#include <Akonadi/ItemFetchJob>
#include <Akonadi/ItemFetchScope>
#include <Akonadi/ItemModifyJob>
#include <Akonadi/ItemMoveJob>
#include <Akonadi/Session>
#include <Akonadi/TransactionSequence>
#include <KLocalizedString>

using namespace Akonadi;

GraphMoveBackJob::GraphMoveBackJob(const Item &item, const Collection &home, const Collection &expected, ChangeRecorder *recorder, QObject *parent)
    : KJob(parent)
    , mItem(item)
    , mHome(home)
    , mExpected(expected)
    , mRecorder(recorder)
{
}

GraphMoveBackJob::Result GraphMoveBackJob::outcome() const
{
    return mOutcome;
}

void GraphMoveBackJob::start()
{
    restore(false);
}

void GraphMoveBackJob::restore(bool afterLegacyMove)
{
    auto transaction = new TransactionSequence(this);
    transaction->setAutomaticCommittingEnabled(false);
    connect(transaction, &KJob::result, this, [this](KJob *job) {
        if (job->error() && !error()) {
            setError(job->error());
            setErrorText(job->errorString());
        } else if (!error() && mLegacySource.isValid()) {
            legacyMove();
            return;
        }
        emitResult();
    });

    auto fetch = new ItemFetchJob(Item(mItem.id()), transaction);
    fetch->fetchScope().setCacheOnly(true);
    connect(fetch, &KJob::result, transaction, [this, transaction, fetch, afterLegacyMove] {
        if (fetch->error()) {
            return; // TransactionSequence rolls back failed jobs.
        }
        const auto rows = fetch->items();
        if (rows.isEmpty()) {
            transaction->commit();
            return;
        }
        const auto &row = rows.constFirst();
        const Collection current(row.storageCollectionId());
        if (afterLegacyMove && current != mHome) {
            setError(UserDefinedError);
            setErrorText(i18n("The item is no longer in the expected folder."));
            transaction->rollback();
            return;
        }
        // A meeting or a message can already be home from a previous
        // replay. An ordinary item can also have its ID back *in transit*
        // when a second move fails. It still needs to be returned.
        if (!row.remoteId().isEmpty() && (!mExpected.isValid() || row.remoteId() != mItem.remoteId())) {
            mOutcome = AlreadyHandled;
            transaction->commit();
            return;
        }
        if (mExpected.isValid() && current != mExpected && !afterLegacyMove) {
            // An ordinary event or task was moved again. Leave it there and
            // keep the original ID available for the next replay.
            mOutcome = MovedOn;
            if (row.remoteId().isEmpty()) {
                restoreId(transaction);
            } else {
                transaction->commit();
            }
            return;
        }

        // A sync may have recreated the server item in the meantime. Never
        // bind two local copies to one server ID or discard unsent edits.
        Item remote;
        remote.setRemoteId(mItem.remoteId());
        auto existing = new ItemFetchJob(remote, transaction);
        existing->setCollection(mHome);
        existing->fetchScope().setCacheOnly(true);
        existing->fetchScope().setIgnoreRetrievalErrors(true);
        connect(existing, &KJob::result, transaction, [this, transaction, existing, current] {
            if (existing->error()) {
                return;
            }
            if (!existing->items().isEmpty()) {
                setError(UserDefinedError);
                setErrorText(i18n("Another item in the original folder already has this server ID."));
                transaction->rollback();
                return;
            }
            mOutcome = Returned;
            if (current == mHome) {
                restoreId(transaction);
            } else {
                moveBack(transaction, current);
            }
        });
    });
}

void GraphMoveBackJob::moveBack(TransactionSequence *transaction, const Collection &current)
{
    // The source is required for an owner MOVE. Verify the result before
    // restoring the ID because servers before akonadi!470 can return success
    // without moving anything. The protocol version did not change.
    new ItemMoveJob({Item(mItem.id())}, current, mHome, transaction);
    auto check = new ItemFetchJob(Item(mItem.id()), transaction);
    check->fetchScope().setCacheOnly(true);
    connect(check, &KJob::result, transaction, [this, transaction, check, current] {
        if (check->error()) {
            return;
        }
        const auto folder = check->items().value(0).storageCollectionId();
        if (folder == mHome.id()) {
            restoreId(transaction);
        } else if (folder == current.id()) {
            mLegacySource = current;
            transaction->commit();
        } else {
            setError(UserDefinedError);
            setErrorText(i18n("The item is no longer in the expected folder."));
            transaction->rollback();
        }
    });
}

void GraphMoveBackJob::restoreId(TransactionSequence *transaction)
{
    Item restored(mItem.id());
    restored.setRemoteId(mItem.remoteId());
    auto modify = new ItemModifyJob(restored, transaction);
    modify->setIgnorePayload(true);
    transaction->commit();
}

void GraphMoveBackJob::legacyMove()
{
    // Only the old server needs a temporary non-owner session. Restore
    // the ID from the owner session after verifying the destination.
    qCDebug(GRAPH_LOG) << "Using legacy Akonadi move for item" << mItem.id();
    auto session = new Session({}, this);
    mRecorder->ignoreSession(session);
    auto move = new ItemMoveJob({Item(mItem.id())}, mLegacySource, mHome, session);
    mLegacySource = Collection();
    connect(move, &KJob::result, this, [this](KJob *job) {
        if (job->error()) {
            setError(job->error());
            setErrorText(job->errorString());
            emitResult();
        } else {
            restore(true);
        }
    });
}

#include "moc_graphmovebackjob.cpp"
