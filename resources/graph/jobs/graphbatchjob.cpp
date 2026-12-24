/*
    SPDX-FileCopyrightText: 2026 Malte Zilinski <malte@zilinski.eu>
    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "graphbatchjob.h"

#include "graph_debug.h"
#include "graphclient/graphreplay.h"

#include <KLocalizedString>
#include <QJsonArray>
#include <QTimer>

static QString retryAfter(const QJsonObject &headers)
{
    for (auto it = headers.constBegin(); it != headers.constEnd(); ++it) {
        if (it.key().compare(QLatin1String("Retry-After"), Qt::CaseInsensitive) == 0) {
            return it.value().toVariant().toString();
        }
    }
    return {};
}

static QString methodName(GraphRequest::Method method)
{
    switch (method) {
    case GraphRequest::Method::Get:
        return QStringLiteral("GET");
    case GraphRequest::Method::Post:
        return QStringLiteral("POST");
    case GraphRequest::Method::Put:
        return QStringLiteral("PUT");
    case GraphRequest::Method::Patch:
        return QStringLiteral("PATCH");
    case GraphRequest::Method::Delete:
        return QStringLiteral("DELETE");
    }
    return {};
}

GraphBatchJob::GraphBatchJob(GraphClient &client, const QList<Call> &calls, QObject *parent)
    : KJob(parent)
    , mClient(client)
    , mCalls(calls)
{
}

GraphBatchJob::GraphBatchJob(GraphReplay &replay, const QList<Call> &calls, QObject *parent)
    : GraphBatchJob(replay.client, calls, parent)
{
    mReplay = &replay;
}

void GraphBatchJob::setIgnoreNotFound(bool ignore)
{
    mIgnoreNotFound = ignore;
}

void GraphBatchJob::start()
{
    mResponses = QList<QJsonObject>(mCalls.size());
    if (mCalls.isEmpty()) {
        // Stay asynchronous like every other exit of this job, so a caller that
        // connects after start() cannot miss the result (same as GraphRequest).
        QTimer::singleShot(0, this, [this] {
            emitResult();
        });
        return;
    }
    mPending.reserve(mCalls.size());
    for (int i = 0; i < mCalls.size(); ++i) {
        mPending.append(i);
    }
    issueNextBatch();
}

void GraphBatchJob::issueNextBatch()
{
    const QList<int> indexes = mPending.mid(0, GraphRequest::MaxBatchSize);
    mPending.remove(0, indexes.size());

    // The sub-request "id" is the index into mCalls, so each response routes back to
    // its call. Headers are not inherited from the outer request, so the immutable-id
    // preference GraphRequest sets on every single call is repeated here.
    bool repeatableBatch = true;
    int previous = 0;
    QJsonArray requests;
    for (const int i : indexes) {
        const Call &call = mCalls.at(i);
        repeatableBatch = repeatableBatch && GraphRequest::isRepeatable(call.method);
        // An envelope retry counts for every call it contains.
        previous = qMax(previous, mRetries.value(i));
        QJsonObject sub;
        sub.insert(QStringLiteral("id"), QString::number(i));
        sub.insert(QStringLiteral("method"), methodName(call.method));
        sub.insert(QStringLiteral("url"), call.path);
        QJsonObject headers;
        if (GraphRequest::usesImmutableIds(call.path)) {
            headers.insert(QStringLiteral("Prefer"), QStringLiteral("IdType=\"ImmutableId\""));
        }
        if (call.method == GraphRequest::Method::Post || call.method == GraphRequest::Method::Patch) {
            headers.insert(QStringLiteral("Content-Type"), QStringLiteral("application/json"));
            sub.insert(QStringLiteral("body"), call.body);
        }
        sub.insert(QStringLiteral("headers"), headers);
        requests.append(sub);
    }
    QJsonObject body;
    body.insert(QStringLiteral("requests"), requests);

    auto req = mReplay ? new GraphRequest(*mReplay, this) : new GraphRequest(mClient, this);
    req->setRetryCount(previous);
    req->setMethod(GraphRequest::Method::Post);
    req->setPath(QStringLiteral("/$batch"));
    req->setBody(body);
    // The batch may be sent again as a whole only when every call in it may.
    req->setRepeatable(repeatableBatch);
    connect(req, &KJob::result, this, [this, req, indexes, previous](KJob *job) {
        if (job->error()) {
            // The server itself did not answer (no token yet, network gone, or the
            // batch was rejected as a whole): nothing further will get through either,
            // so account for every remaining call and stop.
            for (int i = 0; i < indexes.size() + mPending.size(); ++i) {
                failCall(job->error(), job->errorText(), req->failure());
            }
            mPending.clear();
            finish();
            return;
        }

        QList<int> retry;
        int wait = 0;
        bool renewing = false;
        QHash<QString, QJsonObject> answers;
        const QJsonArray responses = req->responseObject().value(QLatin1String("responses")).toArray();
        for (const auto &r : responses) {
            const auto response = r.toObject();
            const auto id = response.value(QLatin1String("id")).toString();
            // A duplicate ID gives no reliable status. In particular, a 429
            // followed by a success must not cause another POST.
            answers.insert(id, answers.contains(id) ? QJsonObject() : response);
        }
        for (const int index : indexes) {
            const auto resp = answers.value(QString::number(index));
            const int status = resp.value(QLatin1String("status")).toInt();
            // A 503 may arrive after the server has already applied a change.
            const bool repeatable = GraphRequest::isRepeatable(mCalls.at(index).method);
            const int attempts = mRetries.value(index) + req->retryCount() - previous;
            if (status == 401 && mReplay && attempts < GraphReplay::MaxRetries && (renewing || mReplay->renewToken())) {
                // All 401s in this envelope share one token renewal.
                renewing = true;
                mRetries[index] = attempts + 1;
                retry.append(index);
                continue;
            }
            if (status == 429 || (status == 503 && repeatable) || (mReplay && status == 408)) {
                const auto header = retryAfter(resp.value(QLatin1String("headers")).toObject());
                const int seconds = GraphReplay::delaySeconds(attempts, header, mReplay != nullptr);
                // All entries in this round wait together. Only charge
                // the part of a longer delay we have not reserved yet.
                if (seconds && (seconds <= wait || !mReplay || mReplay->reserve(seconds - wait))) {
                    mRetries[index] = attempts + 1;
                    retry.append(index);
                    wait = qMax(wait, seconds);
                    continue;
                }
            }
            finishCall(index, status, resp.value(QLatin1String("body")).toObject());
        }

        if (!retry.isEmpty()) {
            mPending = retry + mPending;
            QTimer::singleShot(std::chrono::seconds(wait), Qt::PreciseTimer, this, &GraphBatchJob::issueNextBatch);
            return;
        }
        if (mPending.isEmpty()) {
            finish();
        } else {
            issueNextBatch();
        }
    });
    req->start();
}

void GraphBatchJob::finishCall(int index, int status, const QJsonObject &body)
{
    if (status >= 200 && status < 300) {
        mResponses[index] = body;
        ++mSucceeded;
        return;
    }
    if (mIgnoreNotFound && status == 404) {
        // Expected when the item is already gone on the server; logged so that a
        // systematic cause (such as a wrong id) does not go unnoticed.
        qCInfo(GRAPH_LOG) << "batch: treating 404 as done for" << mCalls.at(index).path;
        ++mSucceeded; // without a response body
        return;
    }
    if (status == 0) {
        failCall(KJob::UserDefinedError, i18n("The server did not answer this request"), GraphRequest::Failure::Uncertain);
        return;
    }
    const QJsonObject err = body.value(QLatin1String("error")).toObject();
    failCall(KJob::UserDefinedError, err.isEmpty() ? i18n("HTTP %1", status) : GraphRequest::formatError(err, status), GraphRequest::failureForStatus(status));
}

void GraphBatchJob::failCall(int error, const QString &errorText, GraphRequest::Failure failure)
{
    ++mFailedBy[failure];
    // Carry on with the remaining calls instead of abandoning them. One Akonadi
    // change notification fans out into one call per item, and a failed replay is
    // not retried: ResourceBase::cancelTask() marks it as processed. Whatever is
    // skipped here would therefore stay unapplied on the server until the next
    // full resync, without the user being told.
    if (++mFailed == 1) {
        mFirstError = error;
        mFirstErrorText = errorText;
    }
}

void GraphBatchJob::finish()
{
    if (mFailed > 0) {
        setError(mFirstError);
        setErrorText(mCalls.size() == 1 ? mFirstErrorText
                                        : i18nc("%1 and %2 are counts, %3 the server error message",
                                                "%1 of %2 requests failed, first error: %3",
                                                mFailed,
                                                mCalls.size(),
                                                mFirstErrorText));
    }
    emitResult();
}

QList<QJsonObject> GraphBatchJob::responses() const
{
    return mResponses;
}

GraphRequest::Failure GraphBatchJob::failure() const
{
    using Failure = GraphRequest::Failure;
    if (mFailed == 0) {
        return Failure::None;
    }
    if (mFailedBy.value(Failure::NotExecuted) == mFailed) {
        return Failure::NotExecuted;
    }
    return mFailedBy.value(Failure::Uncertain) > 0 ? Failure::Uncertain : Failure::Permanent;
}

int GraphBatchJob::succeeded() const
{
    return mSucceeded;
}

#include "moc_graphbatchjob.cpp"
