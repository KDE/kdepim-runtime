/*
    SPDX-FileCopyrightText: 2026 Malte Zilinski <malte@zilinski.eu>
    SPDX-License-Identifier: LGPL-2.0-or-later

    Base KJob for a single Graph REST call. Centralises the three things every Graph
    call must handle and that EWS did *not* need:
      1. Bearer-token injection (Authorization: Bearer ...).
      2. 429 Too Many Requests  -> honour `Retry-After` and re-issue.
      3. Paging: transparently follow `@odata.nextLink` and aggregate results.
         (`@odata.deltaLink` is exposed to callers as the persisted sync state.)
*/

#pragma once

#include <KJob>
#include <QJsonArray>
#include <QJsonObject>
#include <QUrl>

#include <optional>

class GraphClient;
class GraphReplay;

class GraphRequest : public KJob
{
    Q_OBJECT
public:
    enum class Method : uint8_t {
        Get,
        Post,
        Put,
        Patch,
        Delete
    };
    Q_ENUM(Method)

    /// What a failed request means for repeating it.
    enum class Failure : uint8_t {
        None, ///< succeeded
        NotExecuted, ///< the server certainly did not act on it; repeating is always safe
        Uncertain, ///< it may already have been carried out; repeat only what is harmless twice
        Permanent, ///< repeating would fail the same way
    };
    Q_ENUM(Failure)

    GraphRequest(GraphClient &client, QObject *parent = nullptr);

    GraphRequest(GraphReplay &replay, QObject *parent);

    /// Include attempts spent on sub-requests of a previous batch.
    void setRetryCount(int count);
    [[nodiscard]] int retryCount() const;
    void setMethod(Method m);
    void setPath(const QString &path); // e.g. "/me/mailFolders/delta" (relative to baseUrl)
    void setAbsoluteUrl(const QUrl &url); // e.g. a stored nextLink/deltaLink (overrides path)
    void setBody(const QJsonObject &body);
    void setRawBody(const QByteArray &body, const QByteArray &contentType);
    // Requests ask for immutable item ids by default (IdType="ImmutableId"). Opt out
    // for listings whose returned ids serve as *collection* remoteIds: unlike
    // mailFolders, /me/calendars ids do change under IdType, and the stored
    // collection remoteIds are not migrated.
    void setUseImmutableIds(bool use);
    void addHeader(const QByteArray &name, const QByteArray &value); // e.g. Prefer
    /// Whether sending the request twice does no harm. Defaults to isRepeatable() of
    /// the method; a POST that only reads (a /$batch of GETs) may say so.
    void setRepeatable(bool repeatable);
    [[nodiscard]] bool repeatable() const;

    void start() override;

    // Results (available in result slot):
    [[nodiscard]] QJsonObject responseObject() const; // single-object responses
    [[nodiscard]] QJsonArray aggregatedValue() const; // paged list responses ("value" concatenated)
    [[nodiscard]] QString deltaLink() const; // @odata.deltaLink from the final page (if any)
    [[nodiscard]] int httpStatus() const; // HTTP status of the (last) reply
    [[nodiscard]] QString graphErrorCode() const; // "error.code" from a Graph error body
    [[nodiscard]] Failure failure() const;

    /// Graph's /$batch accepts at most 20 sub-requests per call.
    static constexpr int MaxBatchSize = 20;

    // Shared with GraphBatchJob, which builds the same requests as /$batch entries.
    /// Whether a request to @p path asks for immutable ids (not in Microsoft To Do).
    [[nodiscard]] static bool usesImmutableIds(const QString &path);
    /// User-visible text for a Graph error body ({"code", "message"}) and HTTP status.
    [[nodiscard]] static QString formatError(const QJsonObject &graphError, int httpStatus);
    /// Failure class of an HTTP status the server answered with.
    [[nodiscard]] static Failure failureForStatus(int httpStatus);
    /// Conservative defaults. Even DELETE can move a message to Deleted
    /// Items first and remove it from there on a second invocation.
    [[nodiscard]] static bool isRepeatable(Method method);

private:
    void onReplyFinished();
    void issue(const QUrl &url);
    void scheduleRetry(int seconds, const QUrl &url); // 429 backoff

    GraphClient &mClient;
    GraphReplay *mReplay = nullptr;
    Method mMethod = Method::Get;
    QString mPath;
    QUrl mAbsoluteUrl;
    QByteArray mBody;
    QByteArray mContentType;
    QList<std::pair<QByteArray, QByteArray>> mHeaders;
    bool mUseImmutableIds = true;
    std::optional<bool> mRepeatable; // unset: by the method

    QJsonObject mResponseObject;
    QJsonArray mAggregated;
    QString mDeltaLink;
    QString mGraphErrorCode;
    int mRetryCount = 0;
    int mHttpStatus = 0;
    int mNetworkError = 0; // QNetworkReply::NetworkError of the last reply
    bool mNotAuthenticated = false;
    [[nodiscard]] Failure classifyFailure() const;
};
