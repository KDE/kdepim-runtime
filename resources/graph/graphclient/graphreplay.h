/*
    SPDX-FileCopyrightText: 2026 Malte Zilinski <malte@zilinski.eu>
    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#pragma once

#include <QDateTime>
#include <QObject>
#include <QString>

class GraphClient;

// One change can involve several independent requests. Retry only the failed
// step, and charge every delay to this change.
//
// The budget covers one call into the resource, such as itemAdded(), not
// necessarily a whole notification. When a folder is moved here from another
// resource, Akonadi adds its subfolders and items one by one, and each of them
// starts with a fresh budget. That way a large folder can't run out of retries
// just because of its size.
class GraphReplay : public QObject
{
    Q_OBJECT
public:
    explicit GraphReplay(GraphClient &client)
        : client(client)
    {
    }

    void begin()
    {
        mRemaining = MaxWait;
        mRenewed = false;
    }

    // A rejected token can be replaced once per change. A second 401
    // must not start another sign-in loop.
    [[nodiscard]] bool renewToken()
    {
        if (mRenewed) {
            return false;
        }
        mRenewed = true;
        setPaused(true);
        Q_EMIT tokenRejected();
        return true;
    }

    void setPaused(bool paused)
    {
        if (mPaused == paused) {
            return;
        }
        mPaused = paused;
        if (!paused) {
            Q_EMIT resumed();
        }
    }

    [[nodiscard]] bool paused() const
    {
        return mPaused;
    }

    // Includes a batch envelope and all its sub-requests. Each call may be
    // retried at most five times, even when the envelope itself was retried.
    static constexpr int MaxRetries = 5;
    static constexpr int MaxWait = 750; // 30 + 60 + 120 + 240 + 300 seconds

    [[nodiscard]] static int delaySeconds(int previous, const QString &retryAfter, bool replay)
    {
        if (previous < 0 || previous >= MaxRetries) {
            return 0;
        }
        if (!retryAfter.isEmpty()) {
            bool ok = false;
            qint64 seconds = retryAfter.toLongLong(&ok);
            if (!ok) {
                const auto date = QDateTime::fromString(retryAfter, Qt::RFC2822Date);
                if (!date.isValid()) {
                    return 0;
                }
                // Round up so an HTTP date never sends us back early.
                const auto msecs = QDateTime::currentDateTimeUtc().msecsTo(date);
                seconds = (qMax<qint64>(0, msecs) + 999) / 1000;
            } else if (seconds < 0) {
                return 0;
            }
            // Never shorten a server's delay to fit the budget.
            if (seconds > MaxWait) {
                return 0;
            }
            if (seconds > 0) {
                return int(seconds);
            }
        }
        return replay ? qMin(30 << previous, 300) : 1 << previous;
    }

    [[nodiscard]] bool reserve(int seconds)
    {
        if (seconds <= 0 || seconds > mRemaining) {
            return false;
        }
        mRemaining -= seconds;
        return true;
    }

    GraphClient &client;

Q_SIGNALS:
    void resumed();
    void tokenRejected();

private:
    bool mPaused = false;
    bool mRenewed = false;
    int mRemaining = MaxWait;
};
