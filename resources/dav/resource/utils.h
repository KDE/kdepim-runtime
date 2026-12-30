/*
    SPDX-FileCopyrightText: 2010 Tobias Koenig <tokoe@kde.org>
    SPDX-FileCopyrightText: 2026 Dominique Michel <dominique.michel@enioka.com>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include <KDAV/Enums>

#include <Akonadi/Item>
#include <Akonadi/Tag>

#include <QStringList>

#include <optional>

namespace KDAV
{
class DavUrl;
class DavItem;
class DavCollection;
}

namespace Akonadi
{
class Collection;
}

/**
 * @short A namespace that contains helper methods for DAV functionality.
 */
namespace Utils
{
/**
 * Returns the i18n'ed name of the given DAV @p protocol dialect.
 */
[[nodiscard]] QString translatedProtocolName(KDAV::Protocol protocol);

/**
 * Creates a new Akonadi::Collection from the KDAV::Collection @p collection and @p davCollectionRoot as parent.
 */
[[nodiscard]] Akonadi::Collection createAkonadiCollection(const KDAV::DavCollection &davCollection, const Akonadi::Collection &davCollectionRoot);

/**
 * Overload that also reads local-only attributes from @p oldCollection.
 * \sa createAkonadiCollection(const KDAV::DavCollection &, const Akonadi::Collection &)
 */
[[nodiscard]] Akonadi::Collection
createAkonadiCollection(const KDAV::DavCollection &davCollection, const Akonadi::Collection &davCollectionRoot, const Akonadi::Collection &oldCollection);

/**
 * Creates a new KDAV::Collection from the Akonadi::Collection @p collection.
 */
[[nodiscard]] KDAV::DavCollection createDavCollection(const Akonadi::Collection &collection, const KDAV::DavUrl &davUrl);

/**
 * Creates a new KDAV::DavItem from the Akonadi::Item @p item.
 *
 * The returned item will have no payload (DavItem::data() will return an empty
 * QByteArray) if the @p item payload is not recognized.
 */
[[nodiscard]] KDAV::DavItem
createDavItem(const Akonadi::Item &item, const Akonadi::Collection &collection, const Akonadi::Item::List &dependentItems = Akonadi::Item::List());

/**
 * Returns the mime type for the Akonadi::Item that represents @p davItem, found in a collection accessed with @p protocol.
 *
 * It can be empty for protocols other than CardDAV. parseDavData() sets the type of incidences.
 */
[[nodiscard]] QString itemMimeType(const KDAV::DavItem &davItem, KDAV::Protocol protocol);

/**
 * Parses the DAV data contained in @p source and puts it in @p target and @extraItems.
 */
bool parseDavData(const KDAV::DavItem &source, Akonadi::Item &target, Akonadi::Item::List &extraItems);

/**
 * Returns a name for @p item that the user recognizes (e.g. an event's summary),
 * or an empty string if its payload has none.
 */
[[nodiscard]] QString itemDisplayName(const Akonadi::Item &item);

/**
 * Converts given list of tags into iCal categories
 */
[[nodiscard]] QStringList tagsToCategories(const Akonadi::Tag::List &tags);

/**
 * Determines the DAV protocol from the given collections mimetypes.
 */
[[nodiscard]] std::optional<KDAV::Protocol> protocolFromCollection(const Akonadi::Collection &collection);
}
