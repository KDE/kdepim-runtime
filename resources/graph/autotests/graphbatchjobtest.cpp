/*
    SPDX-FileCopyrightText: 2026 Malte Zilinski <malte@zilinski.eu>
    SPDX-License-Identifier: LGPL-2.0-or-later

    Unit tests for the fan-out of one change notification into per-item calls.

    Two ways to reach the failure paths without talking to Microsoft: a GraphClient
    without an authentication object fails every request before it reaches the
    network, and FakeGraphServer answers /$batch with a scripted list of per-call
    status codes where a real response is needed.
*/

#include "jobs/graphbatchjob.h"
#include "graphclient/auth/graphoauth.h"
#include "graphclient/graphclient.h"
#include "graphclient/graphreplay.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>

/// Answers each /$batch sub-request with the next status code from the list it was
/// given (200 once the list is used up).
class FakeGraphServer : public QTcpServer
{
    Q_OBJECT
public:
    explicit FakeGraphServer(QList<int> statuses, QObject *parent = nullptr)
        : QTcpServer(parent)
        , mStatuses(std::move(statuses))
    {
        listen(QHostAddress::LocalHost);
    }

    [[nodiscard]] QString baseUrl() const
    {
        return QStringLiteral("http://127.0.0.1:%1").arg(serverPort());
    }

    /// How many sub-requests arrived — the calls the job really issued.
    [[nodiscard]] int served() const
    {
        return mServed;
    }

    [[nodiscard]] QJsonArray requests() const
    {
        return mRequests;
    }

    /// Throttle the last entry of every batch that has more than one, the way Graph
    /// answers when a mailbox has too many requests in flight.
    void setThrottleLastOfEachBatch(bool throttle)
    {
        mThrottleLast = throttle;
    }

    void setFirstResponses(const QJsonArray &responses)
    {
        mFirstResponses = responses;
    }

    void setHttpStatus(int status)
    {
        mHttpStatus = status;
    }

    void setEnvelopeStatuses(const QList<int> &statuses)
    {
        mEnvelopes = statuses;
    }

    /// How many /$batch round trips it took.
    [[nodiscard]] int batches() const
    {
        return mBatches;
    }

protected:
    void incomingConnection(qintptr handle) override
    {
        auto socket = new QTcpSocket(this);
        socket->setSocketDescriptor(handle);
        connect(socket, &QTcpSocket::readyRead, this, [this, socket] {
            mRequest += socket->readAll();
            const int headerEnd = mRequest.indexOf("\r\n\r\n");
            if (headerEnd < 0) {
                return; // headers still incomplete
            }
            const int bodyStart = headerEnd + 4;
            const int lengthPos = mRequest.toLower().indexOf("content-length:");
            const int length = lengthPos < 0 ? 0 : mRequest.mid(lengthPos + 15, mRequest.indexOf("\r\n", lengthPos) - lengthPos - 15).trimmed().toInt();
            if (mRequest.size() < bodyStart + length) {
                return; // body still incomplete
            }
            ++mBatches;
            const int http = mEnvelopes.isEmpty() ? mHttpStatus : mEnvelopes.takeFirst();
            const QByteArray reply = http == 200 ? answer(mRequest.mid(bodyStart, length)) : QByteArrayLiteral("{}");
            mRequest.clear();
            socket->write("HTTP/1.1 " + QByteArray::number(http) + " Reply\r\n"
                          "Content-Type: application/json\r\n"
                          "Retry-After: 1\r\n"
                          "Connection: close\r\n"
                          "Content-Length: "
                          + QByteArray::number(reply.size()) + "\r\n\r\n" + reply);
            socket->disconnectFromHost();
        });
    }

private:
    [[nodiscard]] QByteArray answer(const QByteArray &batchBody)
    {
        QJsonArray responses;
        const QJsonArray requests = QJsonDocument::fromJson(batchBody).object().value(QLatin1String("requests")).toArray();
        for (qsizetype n = 0; n < requests.size(); ++n) {
            const QJsonValue r = requests.at(n);
            mRequests.append(r);
            int status = mServed < mStatuses.size() ? mStatuses.at(mServed) : 200;
            if (mThrottleLast && requests.size() > 1 && n == requests.size() - 1) {
                status = 429;
            }
            ++mServed;
            QJsonObject resp;
            resp.insert(QStringLiteral("id"), r.toObject().value(QLatin1String("id")));
            resp.insert(QStringLiteral("status"), status);
            if (status == 429 || status == 408 || status == 503) {
                resp.insert(QStringLiteral("headers"), QJsonObject{{QStringLiteral("Retry-After"), QStringLiteral("1")}});
            }
            resp.insert(QStringLiteral("body"),
                        status < 300 ? QJsonObject{{QStringLiteral("id"), QStringLiteral("moved")}}
                                     : QJsonObject{{QStringLiteral("error"),
                                                    QJsonObject{{QStringLiteral("code"), QStringLiteral("ErrorItemNotFound")},
                                                                {QStringLiteral("message"), QStringLiteral("not found")}}}});
            responses.append(resp);
        }
        if (mBatches == 1 && !mFirstResponses.isEmpty()) {
            responses = mFirstResponses;
        }
        return QJsonDocument(QJsonObject{{QStringLiteral("responses"), responses}}).toJson(QJsonDocument::Compact);
    }

    const QList<int> mStatuses;
    QByteArray mRequest;
    QJsonArray mRequests;
    QJsonArray mFirstResponses;
    QList<int> mEnvelopes;
    int mHttpStatus = 200;
    int mServed = 0;
    int mBatches = 0;
    bool mThrottleLast = false;
};

/// Reads a whole request and then drops the connection without answering: the request
/// reached the server, so whether it was carried out is unknown.
class DroppingServer : public QTcpServer
{
    Q_OBJECT
public:
    explicit DroppingServer(QObject *parent = nullptr)
        : QTcpServer(parent)
    {
        listen(QHostAddress::LocalHost);
    }

    [[nodiscard]] QString baseUrl() const
    {
        return QStringLiteral("http://127.0.0.1:%1").arg(serverPort());
    }

protected:
    void incomingConnection(qintptr handle) override
    {
        auto socket = new QTcpSocket(this);
        socket->setSocketDescriptor(handle);
        connect(socket, &QTcpSocket::readyRead, this, [socket] {
            socket->readAll();
            socket->abort();
        });
    }
};

class GraphBatchJobTest : public QObject
{
    Q_OBJECT
private:
    [[nodiscard]] static QList<GraphBatchJob::Call> deleteCalls(int count)
    {
        QList<GraphBatchJob::Call> calls;
        calls.reserve(count);
        for (int i = 0; i < count; ++i) {
            calls.append({GraphRequest::Method::Delete, QStringLiteral("/me/messages/id%1").arg(i), {}});
        }
        return calls;
    }

    [[nodiscard]] static bool run(GraphBatchJob *job)
    {
        QSignalSpy spy(job, &KJob::result);
        job->start();
        return spy.wait(30000);
    }

    struct LiveClient {
        explicit LiveClient(const FakeGraphServer &server)
            : LiveClient(server.baseUrl())
        {
        }
        explicit LiveClient(const QString &baseUrl)
            : auth(QStringLiteral("tenant"), QStringLiteral("client"), QStringLiteral("wallet"))
        {
            client.setAuth(&auth);
            client.setBaseUrl(baseUrl);
        }
        GraphOAuth auth;
        GraphClient client;
    };

private Q_SLOTS:
    void shouldSucceedWithoutCalls()
    {
        GraphClient client;
        auto job = new GraphBatchJob(client, {}, this);
        QVERIFY(run(job));
        QCOMPARE(job->error(), 0);
        QVERIFY(job->responses().isEmpty());
    }

    void shouldAccountForEveryCallWhenTheServerIsUnreachable()
    {
        // No authentication: the batch request itself fails before the network.
        GraphClient client;
        auto job = new GraphBatchJob(client, deleteCalls(5), this);
        QVERIFY(run(job));
        QVERIFY(job->error() != 0);
        // One response per call, so callers can still match responses to items.
        QCOMPARE(job->responses().size(), 5);
        // Not translated here (no catalog is loaded), so the source string applies.
        QVERIFY(job->errorText().contains(QLatin1String("5 of 5")));
        // Nothing left the machine: safe to send again.
        QCOMPARE(job->failure(), GraphRequest::Failure::NotExecuted);
        QCOMPARE(job->succeeded(), 0);
    }

    void shouldReportASingleFailureVerbatim()
    {
        GraphClient client;
        auto job = new GraphBatchJob(client, deleteCalls(1), this);
        QVERIFY(run(job));
        // No "1 of 1" noise around the only error there is.
        QCOMPARE(job->errorText(), QStringLiteral("Not authenticated with Microsoft 365 yet"));
    }

    void shouldBundleTwentyCallsPerRoundTrip()
    {
        FakeGraphServer server({});
        LiveClient live(server);
        auto job = new GraphBatchJob(live.client, deleteCalls(25), this);
        QVERIFY(run(job));
        QCOMPARE(job->error(), 0);
        QCOMPARE(server.batches(), 2);
        QCOMPARE(server.served(), 25);
        QCOMPARE(job->responses().size(), 25);
        for (const QJsonObject &response : job->responses()) {
            QCOMPARE(response.value(QLatin1String("id")).toString(), QStringLiteral("moved"));
        }
    }

    void shouldTolerateAMissingItemWhenAsked()
    {
        // Deleting or moving a message that is already gone server-side must not
        // cost the other messages in the same notification their call.
        FakeGraphServer server({200, 404, 200});
        LiveClient live(server);
        auto job = new GraphBatchJob(live.client, deleteCalls(3), this);
        job->setIgnoreNotFound(true);
        QVERIFY(run(job));
        QCOMPARE(job->error(), 0);
        QCOMPARE(server.served(), 3);
        QCOMPARE(job->responses().size(), 3);
    }

    void shouldIssueEveryCallAfterAServerError()
    {
        FakeGraphServer server({200, 500, 200});
        LiveClient live(server);
        auto job = new GraphBatchJob(live.client, deleteCalls(3), this);
        QVERIFY(run(job));
        // The call after the failing one still went out.
        QCOMPARE(server.served(), 3);
        QCOMPARE(job->responses().size(), 3);
        QVERIFY(job->error() != 0);
        QVERIFY(job->errorText().contains(QLatin1String("1 of 3")));
        // Successful calls keep their response (itemsMoved() reads the new ids from
        // it); the failed one is a placeholder.
        QCOMPARE(job->responses().at(0).value(QLatin1String("id")).toString(), QStringLiteral("moved"));
        QVERIFY(job->responses().at(1).isEmpty());
        QCOMPARE(job->responses().at(2).value(QLatin1String("id")).toString(), QStringLiteral("moved"));
        // A 500 may have done the work anyway.
        QCOMPARE(job->failure(), GraphRequest::Failure::Uncertain);
        QCOMPARE(job->succeeded(), 2);
    }

    void shouldTreatARefusedConnectionAsNotExecuted()
    {
        // Take a free port and close it again, so that nothing listens there.
        QTcpServer closed;
        QVERIFY(closed.listen(QHostAddress::LocalHost));
        const QString baseUrl = QStringLiteral("http://127.0.0.1:%1").arg(closed.serverPort());
        closed.close();
        LiveClient live(baseUrl);
        auto job = new GraphBatchJob(live.client, deleteCalls(3), this);
        QVERIFY(run(job));
        QVERIFY(job->error() != 0);
        QCOMPARE(job->failure(), GraphRequest::Failure::NotExecuted);
    }

    void shouldTreatADroppedConnectionAsUncertain()
    {
        DroppingServer server;
        LiveClient live(server.baseUrl());
        auto job = new GraphBatchJob(live.client, deleteCalls(3), this);
        QVERIFY(run(job));
        QVERIFY(job->error() != 0);
        QCOMPARE(job->failure(), GraphRequest::Failure::Uncertain);
    }

    void shouldSummarizeTheFailuresOfABatch_data()
    {
        QTest::addColumn<QList<int>>("statuses");
        QTest::addColumn<GraphRequest::Failure>("failure");
        QTest::addColumn<int>("succeeded");
        // 401 and 408, not 429/503: the job re-issues throttled calls itself, and the
        // server here answers those with 200.
        QTest::newRow("all through") << QList<int>{200, 204, 200} << GraphRequest::Failure::None << 3;
        QTest::newRow("only not executed") << QList<int>{200, 408, 401} << GraphRequest::Failure::NotExecuted << 1;
        QTest::newRow("not executed and uncertain") << QList<int>{401, 504, 200} << GraphRequest::Failure::Uncertain << 1;
        QTest::newRow("not executed and permanent") << QList<int>{401, 400, 200} << GraphRequest::Failure::Permanent << 1;
        QTest::newRow("all three") << QList<int>{400, 401, 504, 200} << GraphRequest::Failure::Uncertain << 1;
    }

    void shouldSummarizeTheFailuresOfABatch()
    {
        QFETCH(QList<int>, statuses);
        QFETCH(GraphRequest::Failure, failure);
        QFETCH(int, succeeded);
        FakeGraphServer server(statuses);
        LiveClient live(server);
        auto job = new GraphBatchJob(live.client, deleteCalls(statuses.size()), this);
        QVERIFY(run(job));
        QCOMPARE(job->error() != 0, failure != GraphRequest::Failure::None);
        QCOMPARE(job->failure(), failure);
        QCOMPARE(job->succeeded(), succeeded);
    }

    void shouldNotRetryAnAmbiguousResponse()
    {
        // The same move appears as both rejected and completed. Never
        // trust the first answer enough to send the POST again.
        FakeGraphServer server({});
        server.setFirstResponses(QJsonDocument::fromJson(R"({"responses":[
            {"id":"0","status":429,"headers":{"Retry-After":"1"}},
            {"id":"1","status":201,"body":{"id":"moved"}},
            {"id":"0","status":201},{"id":"02","status":201},{"status":201}
        ]})")
                                     .object()
                                     .value(QLatin1String("responses"))
                                     .toArray());
        LiveClient live(server);
        const QList<GraphBatchJob::Call> calls{
            {GraphRequest::Method::Post, QStringLiteral("/me/messages/a/move"), {}},
            {GraphRequest::Method::Post, QStringLiteral("/me/messages/b/move"), {}},
            {GraphRequest::Method::Post, QStringLiteral("/me/messages/c/move"), {}},
        };
        auto job = new GraphBatchJob(live.client, calls, this);
        QVERIFY(run(job));
        QCOMPARE(server.batches(), 1);
        QCOMPARE(job->failure(), GraphRequest::Failure::Uncertain);
        QCOMPARE(job->succeeded(), 1);
        QVERIFY(job->responses().at(0).isEmpty());
        QCOMPARE(job->responses().at(1).value(QLatin1String("id")).toString(), QStringLiteral("moved"));
        QVERIFY(job->responses().at(2).isEmpty());
    }

    void shouldClassifyHttpStatuses_data()
    {
        QTest::addColumn<int>("status");
        QTest::addColumn<GraphRequest::Failure>("failure");
        QTest::newRow("200") << 200 << GraphRequest::Failure::None;
        QTest::newRow("204") << 204 << GraphRequest::Failure::None;
        QTest::newRow("401") << 401 << GraphRequest::Failure::NotExecuted;
        QTest::newRow("408") << 408 << GraphRequest::Failure::NotExecuted;
        QTest::newRow("429") << 429 << GraphRequest::Failure::NotExecuted;
        QTest::newRow("503") << 503 << GraphRequest::Failure::Uncertain;
        QTest::newRow("500") << 500 << GraphRequest::Failure::Uncertain;
        QTest::newRow("502") << 502 << GraphRequest::Failure::Uncertain;
        QTest::newRow("504") << 504 << GraphRequest::Failure::Uncertain;
        QTest::newRow("400") << 400 << GraphRequest::Failure::Permanent;
        QTest::newRow("403") << 403 << GraphRequest::Failure::Permanent;
        QTest::newRow("404") << 404 << GraphRequest::Failure::Permanent;
    }

    void shouldClassifyHttpStatuses()
    {
        QFETCH(int, status);
        QFETCH(GraphRequest::Failure, failure);
        QCOMPARE(GraphRequest::failureForStatus(status), failure);
    }

    void shouldKeepRetryingWhileThrottledCallsProgress()
    {
        // Six rounds in a row throttle a different call each. Every call is throttled
        // only once, so nothing may count as failed however many rounds it takes.
        FakeGraphServer server({});
        server.setThrottleLastOfEachBatch(true);
        LiveClient live(server);
        auto job = new GraphBatchJob(live.client, deleteCalls(100), this);
        QVERIFY(run(job));
        QCOMPARE(job->error(), 0);
        QCOMPARE(server.batches(), 7);
        QCOMPARE(server.served(), 106);
    }

    void shouldRetryThrottledCalls()
    {
        // Graph throttles per sub-request; the second one is told to come back later.
        FakeGraphServer server({200, 429, 200});
        LiveClient live(server);
        auto job = new GraphBatchJob(live.client, deleteCalls(3), this);
        QVERIFY(run(job));
        QCOMPARE(job->error(), 0);
        QCOMPARE(server.batches(), 2);
        QCOMPARE(server.served(), 4);
        QCOMPARE(job->responses().at(1).value(QLatin1String("id")).toString(), QStringLiteral("moved"));
    }

    void shouldNotRetryAnUncertainBatch()
    {
        FakeGraphServer server({});
        LiveClient live(server);
        // A top-level failure must not resend a mixed batch containing a POST.
        server.setHttpStatus(503);
        const QList<GraphBatchJob::Call> calls{
            {GraphRequest::Method::Get, QStringLiteral("/me/messages/id1"), {}},
            {GraphRequest::Method::Post, QStringLiteral("/me/messages/id2/move"), {}},
        };
        auto job = new GraphBatchJob(live.client, calls, this);
        QVERIFY(run(job));
        QCOMPARE(job->failure(), GraphRequest::Failure::Uncertain);
        QCOMPARE(server.batches(), 1);
        QCOMPARE(job->succeeded(), 0);
    }

    void shouldRepeatOnlyRepeatableCallsOn503()
    {
        FakeGraphServer server({503, 503, 503});
        LiveClient live(server);
        const QList<GraphBatchJob::Call> calls{
            {GraphRequest::Method::Post, QStringLiteral("/me/messages/id0/move"), QJsonObject{{QStringLiteral("destinationId"), QStringLiteral("archive")}}},
            {GraphRequest::Method::Delete, QStringLiteral("/me/messages/id1"), {}},
            {GraphRequest::Method::Get, QStringLiteral("/me/messages/id2"), {}},
        };
        auto job = new GraphBatchJob(live.client, calls, this);
        QVERIFY(run(job));
        QCOMPARE(server.batches(), 2);
        QCOMPARE(server.served(), 4);
        QCOMPARE(job->failure(), GraphRequest::Failure::Uncertain);
        QCOMPARE(job->succeeded(), 1);
        QVERIFY(job->responses().at(0).isEmpty());
        QVERIFY(job->responses().at(1).isEmpty());
        QCOMPARE(job->responses().at(2).value(QLatin1String("id")).toString(), QStringLiteral("moved"));
        QCOMPARE(server.requests().last().toObject().value(QLatin1String("id")).toString(), QStringLiteral("2"));
    }

    void shouldReadRetryAfterCaseInsensitively()
    {
        FakeGraphServer server({});
        server.setFirstResponses({QJsonObject{{QStringLiteral("id"), QStringLiteral("0")},
                                              {QStringLiteral("status"), 429},
                                              {QStringLiteral("headers"), QJsonObject{{QStringLiteral("retry-after"), QStringLiteral("1")}}}}});
        LiveClient live(server);
        GraphReplay replay(live.client);
        // Only the requested delay fits. The default backoff would give up.
        QVERIFY(replay.reserve(GraphReplay::MaxWait - 1));
        auto job = new GraphBatchJob(replay, deleteCalls(1), this);
        QVERIFY(run(job));
        QCOMPARE(job->error(), 0);
        QCOMPARE(server.batches(), 2);
        QVERIFY(!replay.reserve(1));
    }

    void shouldBoundBothRetryLoops()
    {
        // Three rejected envelopes, then two rejected sub-requests exhaust
        // the five retries. Rebuilding the envelope must not start over.
        FakeGraphServer server({429, 429});
        server.setEnvelopeStatuses({429, 429, 429, 200, 200, 429});
        LiveClient live(server);
        GraphReplay replay(live.client);
        auto job = new GraphBatchJob(replay, deleteCalls(1), this);
        QVERIFY(run(job));
        QCOMPARE(job->failure(), GraphRequest::Failure::NotExecuted);
        QCOMPARE(server.batches(), 6);
        QCOMPARE(server.served(), 2);
    }

    void shouldChargeAllDelaysToOneReplay()
    {
        FakeGraphServer server({429, 429});
        server.setEnvelopeStatuses({429, 200, 429});
        LiveClient live(server);
        GraphReplay replay(live.client);
        QVERIFY(replay.reserve(GraphReplay::MaxWait - 2));
        auto job = new GraphBatchJob(replay, deleteCalls(2), this);
        QVERIFY(run(job));
        QCOMPARE(server.batches(), 3); // one second per layer, both calls wait together
        QCOMPARE(job->failure(), GraphRequest::Failure::NotExecuted);
        QVERIFY(!replay.reserve(1));
        replay.begin(); // even a second change on the same item gets a fresh budget
        QVERIFY(replay.reserve(GraphReplay::MaxWait));
    }

    void shouldRespectRetryAfterOrStop()
    {
        FakeGraphServer server({});
        LiveClient live(server);
        GraphReplay replay(live.client);
        int attempts = 1;
        while (replay.reserve(GraphReplay::delaySeconds(attempts - 1, QStringLiteral("300"), true))) {
            ++attempts;
        }
        QCOMPARE(attempts, 3);
        QCOMPARE(GraphReplay::delaySeconds(0, QStringLiteral("999999999999999999999"), true), 0);
        QCOMPARE(GraphReplay::delaySeconds(0, QStringLiteral("3600"), true), 0);
        QCOMPARE(GraphReplay::delaySeconds(0, QStringLiteral("-1"), true), 0);
        const auto date = QDateTime::currentDateTimeUtc().addDays(1).toString(Qt::RFC2822Date);
        QCOMPARE(GraphReplay::delaySeconds(0, date, true), 0);
        QCOMPARE(GraphReplay::delaySeconds(5, QStringLiteral("1"), true), 0);
        int total = 0;
        for (int attempt = 0; attempt < GraphReplay::MaxRetries; ++attempt) {
            total += GraphReplay::delaySeconds(attempt, {}, true);
        }
        QCOMPARE(total, GraphReplay::MaxWait);
    }

    void shouldOnlyRetryTheRefusedMove()
    {
        FakeGraphServer server({201, 408, 503, 201});
        LiveClient live(server);
        GraphReplay replay(live.client);
        const QList<GraphBatchJob::Call> calls{
            {GraphRequest::Method::Post, QStringLiteral("/me/messages/a/move"), {}},
            {GraphRequest::Method::Post, QStringLiteral("/me/messages/b/move"), {}},
            {GraphRequest::Method::Post, QStringLiteral("/me/messages/c/move"), {}},
        };
        auto job = new GraphBatchJob(replay, calls, this);
        QVERIFY(run(job));
        QCOMPARE(server.batches(), 2);
        QCOMPARE(server.served(), 4);
        QCOMPARE(server.requests().last().toObject().value(QLatin1String("url")).toString(), calls.at(1).path);
        QCOMPARE(job->succeeded(), 2);
        QVERIFY(!job->responses().at(0).isEmpty());
        QVERIFY(!job->responses().at(1).isEmpty());
        QVERIFY(job->responses().at(2).isEmpty());
        QCOMPARE(job->failure(), GraphRequest::Failure::Uncertain);
    }

    void shouldResumeTheSamePendingBatchOnce()
    {
        FakeGraphServer server({200, 429, 200});
        LiveClient live(server);
        GraphReplay replay(live.client);
        auto job = new GraphBatchJob(replay, deleteCalls(2), this);
        QSignalSpy finished(job, &KJob::result);
        job->start();
        QTRY_COMPARE(server.served(), 2);
        replay.setPaused(true);
        // Let the sub-request's timer elapse while offline.
        QTest::qWait(1200);
        QCOMPARE(server.batches(), 1);
        QVERIFY(finished.isEmpty());
        replay.setPaused(false);
        replay.setPaused(true);
        replay.setPaused(false);
        QVERIFY(finished.wait(3000));
        QCOMPARE(job->error(), 0);
        QCOMPARE(server.batches(), 2);
        QCOMPARE(server.served(), 3);
        QCOMPARE(server.requests().last().toObject().value(QLatin1String("id")).toString(), QStringLiteral("1"));
    }

    void shouldRenewOnceForTheRejectedCalls()
    {
        FakeGraphServer server({200, 401, 401, 200, 401});
        LiveClient live(server);
        GraphReplay replay(live.client);
        QSignalSpy rejected(&replay, &GraphReplay::tokenRejected);
        auto job = new GraphBatchJob(replay, deleteCalls(3), this);
        QSignalSpy finished(job, &KJob::result);
        job->start();
        QVERIFY(rejected.wait(3000));
        QVERIFY(replay.paused());
        QCOMPARE(server.served(), 3);
        replay.setPaused(false);
        QVERIFY(finished.wait(3000));
        QCOMPARE(rejected.size(), 1);
        QCOMPARE(server.batches(), 2);
        QCOMPARE(server.served(), 5);
        QCOMPARE(server.requests().at(3).toObject().value(QLatin1String("id")).toString(), QStringLiteral("1"));
        QCOMPARE(server.requests().at(4).toObject().value(QLatin1String("id")).toString(), QStringLiteral("2"));
        QCOMPARE(job->succeeded(), 2);
        QCOMPARE(job->failure(), GraphRequest::Failure::NotExecuted);
    }

    void shouldNotLoopOnRejectedCredentials()
    {
        FakeGraphServer server({});
        server.setHttpStatus(401);
        LiveClient live(server);
        GraphReplay replay(live.client);
        auto job = new GraphBatchJob(replay, deleteCalls(1), this);
        QSignalSpy rejected(&replay, &GraphReplay::tokenRejected);
        QSignalSpy finished(job, &KJob::result);
        job->start();
        QVERIFY(rejected.wait(3000));
        QCOMPARE(server.batches(), 1);
        replay.setPaused(false);
        QVERIFY(finished.wait(3000));
        QCOMPARE(rejected.size(), 1);
        QCOMPARE(server.batches(), 2);
        QCOMPARE(job->failure(), GraphRequest::Failure::NotExecuted);
    }

    void shouldRepeatOnlyMethodsThatMayRunTwice()
    {
        QVERIFY(GraphRequest::isRepeatable(GraphRequest::Method::Get));
        QVERIFY(GraphRequest::isRepeatable(GraphRequest::Method::Put));
        QVERIFY(!GraphRequest::isRepeatable(GraphRequest::Method::Patch));
        QVERIFY(!GraphRequest::isRepeatable(GraphRequest::Method::Delete));
        QVERIFY(!GraphRequest::isRepeatable(GraphRequest::Method::Post));
    }
};

QTEST_GUILESS_MAIN(GraphBatchJobTest)

#include "graphbatchjobtest.moc"
