/*
    SPDX-FileCopyrightText: 2026 Carl Schwan <carl@carlschwan.eu>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "auth/ewspkeyauthjob.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSslCertificate>
#include <QTemporaryDir>
#include <QTest>
#include <QUrlQuery>

#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/rsa.h>
#include <openssl/x509.h>

using namespace Qt::StringLiterals;

class UtEwsPKeyAuthJob : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void initTestCase();
    void cleanupTestCase();
    void testResponse_data();
    void testResponse();

private:
    QString path(const QString &name) const
    {
        return mDir.filePath(name);
    }

    QTemporaryDir mDir;
    EVP_PKEY *mKey = nullptr;
};

void UtEwsPKeyAuthJob::initTestCase()
{
    QVERIFY(mDir.isValid());
    mKey = EVP_RSA_gen(2048);
    QVERIFY(mKey);

    X509 *cert = X509_new();
    X509_gmtime_adj(X509_getm_notBefore(cert), 0);
    X509_gmtime_adj(X509_getm_notAfter(cert), 3600);
    X509_set_pubkey(cert, mKey);
    X509_NAME *name = X509_NAME_new();
    const auto add = [name](const char *field, const char *value) {
        X509_NAME_add_entry_by_txt(name, field, MBSTRING_UTF8, reinterpret_cast<const unsigned char *>(value), -1, -1, 0);
    };
    add("DC", "net");
    add("DC", "windows");
    add("CN", "MS-Organization-Access");
    add("OU", "82dbaca4");
    X509_set_issuer_name(cert, name);
    X509_set_subject_name(cert, name);
    X509_NAME_free(name);
    QVERIFY(X509_sign(cert, mKey, EVP_sha256()) > 0);

    const auto write = [this](const QString &fileName, const auto &writer) {
        BIO *bio = BIO_new(BIO_s_mem());
        const bool ok = writer(bio) == 1;
        char *data = nullptr;
        const auto size = BIO_get_mem_data(bio, &data);
        QFile file(path(fileName));
        const bool written = ok && file.open(QIODevice::WriteOnly) && file.write(data, size) == size;
        BIO_free(bio);
        return written;
    };
    QVERIFY(write(u"cert.pem"_s, [cert](BIO *bio) {
        return PEM_write_bio_X509(bio, cert);
    }));
    QVERIFY(write(u"key.pem"_s, [this](BIO *bio) {
        return PEM_write_bio_PrivateKey(bio, mKey, nullptr, nullptr, 0, nullptr, nullptr);
    }));
    QVERIFY(write(u"encrypted.pem"_s, [this](BIO *bio) {
        char password[] = "secret";
        return PEM_write_bio_PrivateKey(bio, mKey, EVP_aes_256_cbc(), nullptr, 0, nullptr, password);
    }));
    X509_free(cert);
}

void UtEwsPKeyAuthJob::cleanupTestCase()
{
    EVP_PKEY_free(mKey);
}

void UtEwsPKeyAuthJob::testResponse_data()
{
    QTest::addColumn<QString>("authorities");
    QTest::addColumn<QString>("keyFile");
    QTest::addColumn<QString>("password");
    QTest::addColumn<bool>("valid");

    const QString issuer = u"OU=82dbaca4,CN=MS-Organization-Access,DC=windows,DC=net"_s;
    QTest::newRow("plain key") << issuer << u"key.pem"_s << QString() << true;
    QTest::newRow("encrypted key") << issuer << u"encrypted.pem"_s << u"secret"_s << true;
    QTest::newRow("wrong password") << issuer << u"encrypted.pem"_s << u"wrong"_s << false;
    QTest::newRow("missing key") << issuer << u"missing.pem"_s << QString() << false;
    QTest::newRow("other issuer") << u"OU=other,CN=MS-Organization-Access"_s << u"key.pem"_s << QString() << false;
    QTest::newRow("incomplete issuer") << u"CN=MS-Organization-Access"_s << u"key.pem"_s << QString() << false;
}

void UtEwsPKeyAuthJob::testResponse()
{
    QFETCH(QString, authorities);
    QFETCH(QString, keyFile);
    QFETCH(QString, password);
    QFETCH(bool, valid);

    const QString submitUrl = u"https://example.com/submit"_s;
    QUrl url(u"urn:http-auth:PKeyAuth"_s);
    QUrlQuery query;
    const auto add = [&query](const QString &key, const QString &value) {
        query.addQueryItem(key, QString::fromLatin1(QUrl::toPercentEncoding(value)));
    };
    add(u"SubmitUrl"_s, submitUrl);
    add(u"nonce"_s, u"nonce123"_s);
    add(u"CertAuthorities"_s, authorities);
    add(u"Context"_s, u"context"_s);
    add(u"Version"_s, u"1.0"_s);
    url.setQuery(query);

    EwsPKeyAuthJob job(url, path(u"cert.pem"_s), path(keyFile), password, nullptr);
    const QString header = job.getAuthHeader();
    QCOMPARE(!header.isEmpty(), valid);
    if (!valid) {
        return;
    }

    const QString prefix = u"PKeyAuth AuthToken=\""_s;
    QVERIFY(header.startsWith(prefix));
    const auto parts = header.mid(prefix.size()).section(u'"', 0, 0).toLatin1().split('.');
    QCOMPARE(parts.size(), 3);

    const auto decode = [](const QByteArray &data) {
        return QByteArray::fromBase64(data, QByteArray::Base64UrlEncoding);
    };
    const auto jwtHeader = QJsonDocument::fromJson(decode(parts[0])).object();
    QCOMPARE(jwtHeader["alg"_L1].toString(), u"RS256"_s);
    const auto certs = QSslCertificate::fromPath(path(u"cert.pem"_s));
    QCOMPARE(QByteArray::fromBase64(jwtHeader["x5c"_L1].toArray().first().toString().toLatin1()), certs.first().toDer());
    const auto payload = QJsonDocument::fromJson(decode(parts[1])).object();
    QCOMPARE(payload["nonce"_L1].toString(), u"nonce123"_s);
    QCOMPARE(payload["aud"_L1].toString(), submitUrl);

    const QByteArray signedData = parts[0] + '.' + parts[1];
    const QByteArray signature = decode(parts[2]);
    EVP_MD_CTX *context = EVP_MD_CTX_new();
    QCOMPARE(EVP_DigestVerifyInit(context, nullptr, EVP_sha256(), nullptr, mKey), 1);
    QCOMPARE(EVP_DigestVerify(context,
                              reinterpret_cast<const unsigned char *>(signature.constData()),
                              signature.size(),
                              reinterpret_cast<const unsigned char *>(signedData.constData()),
                              signedData.size()),
             1);
    EVP_MD_CTX_free(context);
}

QTEST_GUILESS_MAIN(UtEwsPKeyAuthJob)

#include "ewspkeyauthjob_ut.moc"
