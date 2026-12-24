/*
    SPDX-FileCopyrightText: 2026 Malte Zilinski <malte@zilinski.eu>
    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#pragma once

#include <Akonadi/Collection>
#include <Akonadi/Item>
#include <KJob>

namespace Akonadi
{
class ChangeRecorder;
class TransactionSequence;
}

// Undo a single local move without deleting the original or acknowledging
// any edits queued behind it. Each item has its own rollback boundary.
class GraphMoveBackJob : public KJob
{
    Q_OBJECT
public:
    // With an expected destination, leave a later move for its own replay.
    // Without one, return the item directly to its server folder.
    GraphMoveBackJob(const Akonadi::Item &item,
                     const Akonadi::Collection &home,
                     const Akonadi::Collection &expected,
                     Akonadi::ChangeRecorder *recorder,
                     QObject *parent);

    void start() override;

    enum Result {
        AlreadyHandled,
        Returned,
        MovedOn,
    };
    [[nodiscard]] Result outcome() const;

private:
    void restore(bool afterLegacyMove);
    void moveBack(Akonadi::TransactionSequence *transaction, const Akonadi::Collection &current);
    void restoreId(Akonadi::TransactionSequence *transaction);
    void legacyMove();

    const Akonadi::Item mItem;
    const Akonadi::Collection mHome;
    const Akonadi::Collection mExpected;
    Akonadi::ChangeRecorder *const mRecorder;
    Akonadi::Collection mLegacySource;
    Result mOutcome = AlreadyHandled;
};
