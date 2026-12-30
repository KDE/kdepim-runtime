/*
    SPDX-FileCopyrightText: 2026 Till Adam <adam@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "utils.h"

#include <KDAV/DavItem>
#include <KDAV/DavUrl>

#include <Akonadi/Item>

#include <QTest>

using namespace Qt::StringLiterals;

class DavUtilsTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void testParseItemWithoutContentType_data();
    void testParseItemWithoutContentType();
};

void DavUtilsTest::testParseItemWithoutContentType_data()
{
    QTest::addColumn<KDAV::Protocol>("protocol");
    QTest::addColumn<QByteArray>("data");

    QTest::newRow("contact") << KDAV::CardDav << "BEGIN:VCARD\r\nVERSION:3.0\r\nUID:contact-1\r\nFN:Ada Lovelace\r\nN:Lovelace;Ada;;;\r\nEND:VCARD\r\n"_ba;
    // The type of an incidence is only known once it is parsed, a CalDAV item must not get one from the protocol
    QTest::newRow("event") << KDAV::CalDav
                           << "BEGIN:VCALENDAR\r\nVERSION:2.0\r\nPRODID:-//KDE//test//EN\r\nBEGIN:VEVENT\r\nUID:event-1\r\nDTSTAMP:20260101T000000Z\r\n"
                              "DTSTART:20260102T100000Z\r\nSUMMARY:Meeting\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n"_ba;
}

void DavUtilsTest::testParseItemWithoutContentType()
{
    QFETCH(KDAV::Protocol, protocol);
    QFETCH(QByteArray, data);

    // KDAV::DavItemsSyncJob reports changed items without a content type
    KDAV::DavItem davItem;
    davItem.setUrl(KDAV::DavUrl(QUrl(u"https://dav.example.com/collection/item"_s), protocol));

    Akonadi::Item item;
    item.setMimeType(Utils::itemMimeType(davItem, protocol));

    davItem.setData(data);
    Akonadi::Item::List extraItems;
    QVERIFY(Utils::parseDavData(davItem, item, extraItems));
}

QTEST_GUILESS_MAIN(DavUtilsTest)

#include "davutilstest.moc"
