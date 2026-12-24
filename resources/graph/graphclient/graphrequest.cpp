/*
    SPDX-FileCopyrightText: 2026 Malte Zilinski <malte@zilinski.eu>
    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "graphrequest.h"

#include "auth/graphoauth.h"
#include "graphclient.h"
#include "graphreplay.h"

#include <KLocalizedString>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>

GraphRequest::GraphRequest(GraphClient &client, QObject *parent)
    : KJob(parent)
    , mClient(client)
{
}

GraphRequest::GraphRequest(GraphReplay &replay, QObject *parent)
    : GraphRequest(replay.client, parent)
{
    mReplay = &replay;
}

void GraphRequest::setRetryCount(int count)
{
    mRetryCount = count;
}

int GraphRequest::retryCount() const
{
    return mRetryCount;
}

void GraphRequest::setMethod(Method m)
{
    mMethod = m;
}

void GraphRequest::setPath(const QString &path)
{
    mPath = path;
}

void GraphRequest::setAbsoluteUrl(const QUrl &url)
{
    mAbsoluteUrl = url;
}

void GraphRequest::setUseImmutableIds(bool use)
{
    mUseImmutableIds = use;
}

void GraphRequest::addHeader(const QByteArray &name, const QByteArray &value)
{
    mHeaders.append({name, value});
}

void GraphRequest::setRepeatable(bool repeatable)
{
    mRepeatable = repeatable;
}

bool GraphRequest::repeatable() const
{
    return mRepeatable.value_or(isRepeatable(mMethod));
}

void GraphRequest::setBody(const QJsonObject &body)
{
    mBody = QJsonDocument(body).toJson(QJsonDocument::Compact);
    mContentType = "application/json";
}

void GraphRequest::setRawBody(const QByteArray &body, const QByteArray &contentType)
{
    mBody = body;
    mContentType = contentType;
}

void GraphRequest::start()
{
    // Requests can be scheduled before the OAuth handshake has produced a token —
    // e.g. a sync or send triggered while the interactive login is still open.
    if (!mClient.auth()) {
        mNotAuthenticated = true;
        setError(KJob::UserDefinedError);
        setErrorText(i18n("Not authenticated with Microsoft 365 yet"));
        QTimer::singleShot(0, this, [this] {
            emitResult();
        });
        return;
    }
    const QUrl url = mAbsoluteUrl.isValid() ? mAbsoluteUrl : QUrl(mClient.baseUrl() + mPath);
    issue(url);
}

void GraphRequest::issue(const QUrl &url)
{
    if (mReplay && mReplay->paused()) {
        // The previous step may have succeeded while the account was offline.
        // Leave this exact continuation waiting, including its retry count.
        connect(
            mReplay,
            &GraphReplay::resumed,
            this,
            [this, url] {
                issue(url);
            },
            Qt::SingleShotConnection);
        return;
    }
    QNetworkRequest req(url);
    req.setTransferTimeout(std::chrono::minutes(2));
    req.setRawHeader("Authorization", "Bearer " + mClient.auth()->accessToken().toUtf8());
    if (!mContentType.isEmpty()) {
        req.setHeader(QNetworkRequest::ContentTypeHeader, mContentType);
    }
    // Ask for immutable ids so a message is never reported under both of Graph's
    // mutable encodings ("AAMk…" vs "AQMk…", which broke delta tombstone matching).
    // A move still hands out a new id, which the move handlers commit. Preference
    // values must share one header line, so fold any caller-supplied Prefer entries
    // (timezone, maxpagesize) into it.
    QByteArray prefer;
    if (mUseImmutableIds && usesImmutableIds(url.path())) {
        prefer = "IdType=\"ImmutableId\"";
    }
    for (const auto &[name, value] : std::as_const(mHeaders)) {
        if (name == "Prefer") {
            prefer += (prefer.isEmpty() ? "" : ", ") + value;
        } else {
            req.setRawHeader(name, value);
        }
    }
    if (!prefer.isEmpty()) {
        req.setRawHeader("Prefer", prefer);
    }

    QNetworkAccessManager *nam = mClient.networkAccessManager();
    QNetworkReply *reply = nullptr;
    switch (mMethod) {
    case Method::Get:
        reply = nam->get(req);
        break;
    case Method::Delete:
        reply = nam->deleteResource(req);
        break;
    case Method::Post:
        reply = nam->post(req, mBody);
        break;
    case Method::Put:
        reply = nam->put(req, mBody);
        break;
    case Method::Patch:
        reply = nam->sendCustomRequest(req, "PATCH", mBody);
        break;
    }
    // The resource discards outstanding reads when Akonadi abandons a sync.
    connect(this, &QObject::destroyed, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, this, &GraphRequest::onReplyFinished);
}

void GraphRequest::onReplyFinished()
{
    auto *reply = qobject_cast<QNetworkReply *>(sender());
    reply->deleteLater();

    const int http = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    mHttpStatus = http;
    mNetworkError = reply->error();

    if (http == 401 && mReplay && mRetryCount < GraphReplay::MaxRetries && mReplay->renewToken()) {
        ++mRetryCount;
        issue(reply->url()); // paused until the new token is ready
        return;
    }

    // A replay can also wait out a connection failure before sending.
    // Retry the request itself, never the successful steps preceding it.
    const bool rejected = mReplay && http != 401 && reply->error() != QNetworkReply::NoError && classifyFailure() == Failure::NotExecuted;
    if (http == 429 || (http == 503 && repeatable()) || rejected) {
        const int seconds = GraphReplay::delaySeconds(mRetryCount, QString::fromLatin1(reply->rawHeader("Retry-After")), mReplay != nullptr);
        if (seconds && (!mReplay || mReplay->reserve(seconds))) {
            ++mRetryCount;
            scheduleRetry(seconds, reply->url());
            return;
        }
    }

    if (reply->error() != QNetworkReply::NoError) {
        // Graph error bodies carry the useful message: { "error": { "code", "message" } }.
        const QJsonObject err = QJsonDocument::fromJson(reply->readAll()).object().value(QLatin1String("error")).toObject();
        mGraphErrorCode = err.value(QLatin1String("code")).toString();
        setError(KJob::UserDefinedError);
        if (!err.isEmpty()) {
            setErrorText(formatError(err, http));
        } else {
            setErrorText(reply->errorString());
        }
        emitResult();
        return;
    }

    const QByteArray data = reply->readAll();
    const QJsonObject obj = QJsonDocument::fromJson(data).object();

    // --- list vs single object -------------------------------------------------
    if (obj.contains(QLatin1String("value"))) {
        for (const auto &v : obj.value(QLatin1String("value")).toArray()) {
            mAggregated.append(v);
        }
        // Delta/paging links.
        if (obj.contains(QLatin1String("@odata.nextLink"))) {
            issue(QUrl(obj.value(QLatin1String("@odata.nextLink")).toString()));
            return; // keep aggregating
        }
        if (obj.contains(QLatin1String("@odata.deltaLink"))) {
            mDeltaLink = obj.value(QLatin1String("@odata.deltaLink")).toString();
        }
    } else {
        mResponseObject = obj;
    }

    emitResult();
}

void GraphRequest::scheduleRetry(int seconds, const QUrl &url)
{
    QTimer::singleShot(std::chrono::seconds(seconds), Qt::PreciseTimer, this, [this, url] {
        issue(url);
    });
}

bool GraphRequest::isRepeatable(Method method)
{
    return method == Method::Get || method == Method::Put;
}

bool GraphRequest::usesImmutableIds(const QString &path)
{
    // Microsoft To Do has a separate id space that IdType must not switch.
    return !path.contains(QLatin1String("/me/todo"));
}

QString GraphRequest::formatError(const QJsonObject &graphError, int httpStatus)
{
    return i18nc("%1 is the server error message, %2 the HTTP status code, %3 the server error code",
                 "%1 (HTTP %2, %3)",
                 graphError.value(QLatin1String("message")).toString(),
                 httpStatus,
                 graphError.value(QLatin1String("code")).toString());
}

GraphRequest::Failure GraphRequest::failureForStatus(int httpStatus)
{
    if (httpStatus >= 200 && httpStatus < 300) {
        return Failure::None;
    }
    switch (httpStatus) {
    case 401: // token missing, expired or revoked: checked before the work
    case 408: // the server gave up waiting for the request
    case 429: // throttled before being processed
        return Failure::NotExecuted;
    case 500:
    case 502:
    case 503: // no guarantee the backend did not process it
    case 504: // may have failed after the work was done, or the answer got lost
        return Failure::Uncertain;
    default:
        return Failure::Permanent;
    }
}

GraphRequest::Failure GraphRequest::failure() const
{
    return error() ? classifyFailure() : Failure::None;
}

GraphRequest::Failure GraphRequest::classifyFailure() const
{
    if (mNotAuthenticated) {
        return Failure::NotExecuted;
    }
    if (mHttpStatus != 0) {
        // A 2xx status followed by a truncated reply is not a success.
        const auto result = failureForStatus(mHttpStatus);
        return result == Failure::None ? Failure::Uncertain : result;
    }
    // No HTTP answer at all. Only errors that occur before the request can have
    // reached the server are certain; a timeout or a dropped connection may hit
    // after Graph already did the work, and so may a network that went away
    // (TemporaryNetworkFailureError, NetworkSessionFailedError).
    switch (static_cast<QNetworkReply::NetworkError>(mNetworkError)) {
    case QNetworkReply::ConnectionRefusedError:
    case QNetworkReply::HostNotFoundError:
    case QNetworkReply::SslHandshakeFailedError:
    case QNetworkReply::ProxyConnectionRefusedError:
    case QNetworkReply::ProxyNotFoundError:
        return Failure::NotExecuted;
    default:
        return Failure::Uncertain;
    }
}

QJsonObject GraphRequest::responseObject() const
{
    return mResponseObject;
}

QJsonArray GraphRequest::aggregatedValue() const
{
    return mAggregated;
}

QString GraphRequest::deltaLink() const
{
    return mDeltaLink;
}

int GraphRequest::httpStatus() const
{
    return mHttpStatus;
}

QString GraphRequest::graphErrorCode() const
{
    return mGraphErrorCode;
}

#include "moc_graphrequest.cpp"
