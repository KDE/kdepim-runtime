/*
    SPDX-FileCopyrightText: 2015-2019 Krzysztof Nowicki <krissn@op.pl>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "ewsrequest.h"

#include <QNetworkReply>
#include <QTemporaryFile>

#include "auth/ewsabstractauth.h"
#include "ewsclient_debug.h"
#include "transferjob.h"

using namespace Qt::Literals::StringLiterals;
using namespace std::chrono_literals;

/* Abort a request when no data has been transferred for this long. Without a
 * timeout, a request on a connection that has silently died, e.g., during a
 * suspend, waits until the operating system gives up on the connection, which
 * takes about 15 minutes on Linux. A streaming request receives keep-alive data
 * well within this time. */
static constexpr auto transferTimeout = 2min;

EwsRequest::EwsRequest(EwsClient &client, QObject *parent)
    : EwsJob(parent)
    , mClient(client)
    , mServerVersion(EwsServerVersion::ewsVersion2007Sp1)
{
}

EwsRequest::~EwsRequest() = default;

void EwsRequest::doSend()
{
    const auto jobs{subjobs()};
    for (KJob *job : jobs) {
        job->start();
    }
}

void EwsRequest::startSoapDocument(QXmlStreamWriter &writer)
{
    writer.writeStartDocument();

    writer.writeNamespace(soapEnvNsUri, "soap"_L1);
    writer.writeNamespace(ewsMsgNsUri, "m"_L1);
    writer.writeNamespace(ewsTypeNsUri, "t"_L1);

    // SOAP Envelope
    writer.writeStartElement(soapEnvNsUri, "Envelope"_L1);

    // SOAP Header
    writer.writeStartElement(soapEnvNsUri, "Header"_L1);
    mServerVersion.writeRequestServerVersion(writer);
    writer.writeEndElement();

    // SOAP Body
    writer.writeStartElement(soapEnvNsUri, "Body"_L1);
}

void EwsRequest::endSoapDocument(QXmlStreamWriter &writer)
{
    // End SOAP Body
    writer.writeEndElement();

    // End SOAP Envelope
    writer.writeEndElement();

    writer.writeEndDocument();
}

void EwsRequest::prepare(const QString &body)
{
    mBody = body;

    QString username, password;
    QHash<QByteArray, QByteArray> customHeaders;
    if (mClient.auth()) {
        if (!mClient.auth()->getAuthData(username, password, customHeaders)) {
            setErrorMsg(QStringLiteral("Failed to retrieve authentication data"));
            Q_EMIT emitResult();
            return;
        }
    }

    QUrl url = mClient.url();
    url.setUserName(username);
    url.setPassword(password);

    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("text/xml"));
    request.setAttribute(QNetworkRequest::Http2AllowedAttribute, false);
    request.setTransferTimeout(transferTimeout);

    if (!mClient.userAgent().isEmpty()) {
        request.setHeader(QNetworkRequest::UserAgentHeader, mClient.userAgent());
    }

    if (!customHeaders.isEmpty()) {
        for (const auto &[key, header] : customHeaders.asKeyValueRange()) {
            request.setRawHeader(key, header);
        }
    }

    auto job = new TransferJob(request, body.toUtf8());
    if (mClient.isNTLMv2Enabled()) {
        job->setNTLM(username, password);
    }
    connect(job, &KJob::result, this, &EwsRequest::requestResult);
    connect(job, &TransferJob::dataReceived, this, [this](const QByteArray &data) {
        qCDebug(EWSCLI_PROTO_LOG) << "data" << data;
        mResponseData += data;
        requestDataReceived();
    });
    addSubjob(job);
}

void EwsRequest::requestDataReceived()
{
}

void EwsRequest::requestResult(KJob *job)
{
    auto trJob = qobject_cast<TransferJob *>(job);
    Q_ASSERT(trJob);

    auto reply = trJob->reply();
    Q_ASSERT(reply);

    // Most of the response has usually been received through
    // TransferJob::dataReceived() already, so append the rest.
    mResponseData += trJob->reply()->readAll();

    if (EWSCLI_PROTO_LOG().isDebugEnabled()) {
        ewsLogDir.setAutoRemove(false);
        if (ewsLogDir.isValid()) {
            if (!mResponseData.isEmpty()) {
                QTemporaryFile dumpFile(ewsLogDir.path() + QStringLiteral("/ews_xmldump_XXXXXXX.xml"));
                if (dumpFile.open()) {
                    dumpFile.setAutoRemove(false);
                    dumpFile.write(mResponseData);
                    qCDebug(EWSCLI_PROTO_LOG) << "response dumped to" << dumpFile.fileName();
                    dumpFile.close();
                } else {
                    qCWarning(EWSCLI_PROTO_LOG) << "failed to dump response:" << dumpFile.errorString();
                }
            } else {
                qCDebug(EWSCLI_PROTO_LOG) << "response is empty";
            }
        }
    }

    const int resp = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toUInt();

    if (resp == 401 && mClient.auth()) {
        mClient.auth()->notifyRequestAuthFailed();
        setEwsResponseCode(EwsResponseCodeUnauthorized);
    }

    if (reply->error() != QNetworkReply::NoError) {
        // The network error string may include the URL with the user's password.
        const auto error = QDebug::toString(reply->error());
        setErrorMsg(resp ? QStringLiteral("Failed to process EWS request: %1 (HTTP %2)").arg(error).arg(resp)
                         : QStringLiteral("Failed to process EWS request: ") + error,
                    reply->error());
    }
    /* Don't attempt to parse the response in case of a HTTP error. The only exception is
     * 500 (Bad Request) as in such case the server does provide the usual SOAP response. */
    else if ((resp >= 300) && (resp != 500)) {
        setErrorMsg(QStringLiteral("Failed to process EWS request - HTTP code %1").arg(resp));
        setError(resp);
    } else if (mResponseData.trimmed().isEmpty() && mResponseDataParsed) {
        /* The response has been parsed completely while it arrived, and the server closed
         * it without sending anything more. This is the normal end of a streaming response. */
    } else {
        QXmlStreamReader reader(mResponseData);
        readResponse(reader);
    }

    emitResult();
}

bool EwsRequest::readResponse(QXmlStreamReader &reader)
{
    if (!reader.readNextStartElement()) {
        return setErrorMsg(QStringLiteral("Failed to read EWS request XML"));
    }

    if ((reader.name() != "Envelope"_L1) || (reader.namespaceUri() != soapEnvNsUri)) {
        return setErrorMsg(QStringLiteral("Failed to read EWS request - not a SOAP XML"));
    }

    while (reader.readNextStartElement()) {
        if (reader.namespaceUri() != soapEnvNsUri) {
            return setErrorMsg(QStringLiteral("Failed to read EWS request - not a SOAP XML"));
        }

        if (reader.name() == "Body"_L1) {
            if (!readSoapBody(reader)) {
                return false;
            }
        } else if (reader.name() == "Header"_L1) {
            if (!readHeader(reader)) {
                return false;
            }
        }
    }
    return true;
}

bool EwsRequest::readSoapBody(QXmlStreamReader &reader)
{
    while (reader.readNextStartElement()) {
        if ((reader.name() == "Fault"_L1) && (reader.namespaceUri() == soapEnvNsUri)) {
            return readSoapFault(reader);
        }

        if (!parseResult(reader)) {
            if (EWSCLI_FAILEDREQUEST_LOG().isDebugEnabled()) {
                dump();
            }
            return false;
        }
    }
    return true;
}
std::pair<QStringView, QString> EwsRequest::parseNamespacedString(const QString &str, const QXmlStreamNamespaceDeclarations &namespaces)
{
    const auto tokens = str.split(u':');
    switch (tokens.count()) {
    case 1:
        return {QStringView(), str};
    case 2:
        for (const auto &ns : namespaces) {
            if (ns.prefix() == tokens[0]) {
                return {ns.namespaceUri(), tokens[1]};
            }
        }
        /* fall through */
    default:
        return {};
    }
}
EwsResponseCode EwsRequest::parseEwsResponseCode(const std::pair<QStringView, QString> &code)

{
    if (code.first == ewsTypeNsUri) {
        return decodeEwsResponseCode(code.second);
    } else {
        return EwsResponseCodeUnknown;
    }
}

bool EwsRequest::readSoapFault(QXmlStreamReader &reader)
{
    QString faultCode;
    QString faultString;
    while (reader.readNextStartElement()) {
        if (reader.name() == "faultcode"_L1) {
            const auto rawCode = reader.readElementText();
            const auto parsedCode = parseEwsResponseCode(parseNamespacedString(rawCode, reader.namespaceDeclarations()));
            if (parsedCode != EwsResponseCodeUnknown) {
                setEwsResponseCode(parsedCode);
            }
            faultCode = rawCode;
        } else if (reader.name() == "faultstring"_L1) {
            faultString = reader.readElementText();
        }
    }

    qCWarning(EWSCLI_LOG) << "readSoapFault" << faultCode;

    setErrorMsg(faultCode + QStringLiteral(": ") + faultString);

    if (EWSCLI_FAILEDREQUEST_LOG().isDebugEnabled()) {
        dump();
    }

    return false;
}

bool EwsRequest::parseResponseMessage(QXmlStreamReader &reader, const QString &reqName, ContentReaderFn contentReader)
{
    if (reader.name().toString() != reqName + QStringLiteral("Response") || reader.namespaceUri() != ewsMsgNsUri) {
        return setErrorMsg(QStringLiteral("Failed to read EWS request - expected %1 element.").arg(reqName + QStringLiteral("Response")));
    }

    if (!reader.readNextStartElement()) {
        return setErrorMsg(QStringLiteral("Failed to read EWS request - expected a child element in %1 element.").arg(reqName + QStringLiteral("Response")));
    }

    if (reader.name().toString() != "ResponseMessages"_L1 || reader.namespaceUri() != ewsMsgNsUri) {
        return setErrorMsg(QStringLiteral("Failed to read EWS request - expected %1 element.").arg(QStringLiteral("ResponseMessages")));
    }

    while (reader.readNextStartElement()) {
        if (reader.name().toString() != reqName + QStringLiteral("ResponseMessage") || reader.namespaceUri() != ewsMsgNsUri) {
            return setErrorMsg(QStringLiteral("Failed to read EWS request - expected %1 element.").arg(reqName + QStringLiteral("ResponseMessage")));
        }

        if (!contentReader(reader)) {
            return false;
        }
    }

    return true;
}

void EwsRequest::setServerVersion(const EwsServerVersion &version)
{
    mServerVersion = version;
}

EwsRequest::Response::Response(QXmlStreamReader &reader)
{
    static constexpr auto respClasses = std::to_array({
        "Success"_L1,
        "Warning"_L1,
        "Error"_L1,
    });

    auto respClassRef = reader.attributes().value("ResponseClass"_L1);
    if (respClassRef.isNull()) {
        mClass = EwsResponseParseError;
        qCWarning(EWSCLI_LOG) << "ResponseClass attribute not found in response element";
        return;
    }

    unsigned i = 0;
    for (const auto &respClass : respClasses) {
        if (respClass == respClassRef) {
            mClass = static_cast<EwsResponseClass>(i);
            break;
        }
        i++;
    }
}

bool EwsRequest::Response::readResponseElement(QXmlStreamReader &reader)
{
    if (reader.namespaceUri() != ewsMsgNsUri) {
        return false;
    }
    if (reader.name() == "ResponseCode"_L1) {
        mCode = reader.readElementText();
    } else if (reader.name() == "MessageText"_L1) {
        mMessage = reader.readElementText();
    } else if (reader.name() == "DescriptiveLinkKey"_L1) {
        reader.skipCurrentElement();
    } else if (reader.name() == "MessageXml"_L1) {
        reader.skipCurrentElement();
    } else if (reader.name() == "ErrorSubscriptionIds"_L1) {
        reader.skipCurrentElement();
    } else {
        return false;
    }
    return true;
}

bool EwsRequest::readHeader(QXmlStreamReader &reader)
{
    while (reader.readNextStartElement()) {
        if (reader.name() == "ServerVersionInfo"_L1 && reader.namespaceUri() == ewsTypeNsUri) {
            EwsServerVersion version(reader);
            if (!version.isValid()) {
                qCWarningNC(EWSCLI_LOG) << QStringLiteral("Failed to read EWS request - error parsing server version.");
                return false;
            }
            mServerVersion = version;
            mClient.setServerVersion(version);
            reader.skipCurrentElement();
        } else {
            reader.skipCurrentElement();
        }
    }

    return true;
}

bool EwsRequest::Response::setErrorMsg(const QString &msg)
{
    mClass = EwsResponseParseError;
    mCode = QStringLiteral("ResponseParseError");
    mMessage = msg;
    qCWarningNC(EWSCLI_LOG) << msg;
    return false;
}

void EwsRequest::dump() const
{
    ewsLogDir.setAutoRemove(false);
    if (ewsLogDir.isValid()) {
        QTemporaryFile reqDumpFile(ewsLogDir.path() + QStringLiteral("/ews_xmlreqdump_XXXXXXX.xml"));
        if (reqDumpFile.open()) {
            reqDumpFile.setAutoRemove(false);
            reqDumpFile.write(mBody.toUtf8());
            reqDumpFile.close();
            qCDebug(EWSCLI_LOG) << "request  dumped to" << reqDumpFile.fileName();
        } else {
            qCWarning(EWSCLI_LOG) << "failed to dump request:" << reqDumpFile.errorString();
        }
        QTemporaryFile resDumpFile(ewsLogDir.path() + QStringLiteral("/ews_xmlresdump_XXXXXXX.xml"));
        if (resDumpFile.open()) {
            resDumpFile.setAutoRemove(false);
            resDumpFile.write(mResponseData);
            resDumpFile.close();
            qCDebug(EWSCLI_LOG) << "response dumped to" << resDumpFile.fileName();
        } else {
            qCWarning(EWSCLI_LOG) << "failed to dump response:" << resDumpFile.errorString();
        }
    } else {
        qCWarning(EWSCLI_LOG) << "failed to dump request and response";
    }
}

#include "moc_ewsrequest.cpp"
