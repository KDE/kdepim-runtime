/*
    SPDX-FileCopyrightText: 2026 Kenny Lorin <kenny.lorin@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "pimdataprovidercontact.h"
#include "contactadaptor.h"
#include "pimdataprovider_debug.h"

#include <KContacts/ContactGroupTool>
#include <KContacts/VCardConverter>

namespace Akonadi
{

namespace
{
bool supportsItem(const Item &item)
{
    return item.hasPayload<KContacts::Addressee>() || item.hasPayload<KContacts::ContactGroup>();
}

QString toString(const KContacts::Addressee &addressee)
{
    const KContacts::VCardConverter converter;
    return QString::fromLocal8Bit(converter.exportVCard(addressee, KContacts::VCardConverter::v4_0));
}

QString toString(const KContacts::ContactGroup &contactGroup)
{
    QByteArray data;
    QBuffer buffer(&data);
    if (buffer.open(QIODevice::WriteOnly)) {
        if (!KContacts::ContactGroupTool::convertToXml(contactGroup, &buffer)) {
            qCWarning(PIMDATAPROVIDER_LOG) << "Failed to convert contact group to XML";
        }
        buffer.close();
    }
    return QString::fromUtf8(data);
}
}

PimDataProviderContact::PimDataProviderContact(const QString &serverId, const QString &rootPath, const Collection &collection, QObject *parent)
    : PimDataProviderCollection(serverId, collection, rootPath, parent)
{
    new ContactAdaptor(this);
}

void PimDataProviderContact::addItem(const Item &item, const Collection &collection)
{
    Q_UNUSED(collection);
    if (!supportsItem(item)) {
        return;
    }

    const auto remoteId = item.remoteId();

    QString serializedItem;

    if (item.hasPayload<KContacts::Addressee>()) {
        if (mContacts.contains(remoteId)) {
            return;
        }

        const auto contact = item.payload<KContacts::Addressee>();
        mContacts.insert(remoteId, contact);
        serializedItem = toString(contact);
    } else if (item.hasPayload<KContacts::ContactGroup>()) {
        if (mContactGroups.contains(remoteId)) {
            return;
        }

        const auto contactGroup = item.payload<KContacts::ContactGroup>();
        mContactGroups.insert(remoteId, contactGroup);
        serializedItem = toString(contactGroup);
    }

    Q_EMIT contactAdded(serializedItem);
}

void PimDataProviderContact::updateItem(const Item &item, const QSet<QByteArray> &partIdentifiers)
{
    Q_UNUSED(partIdentifiers);
    if (!supportsItem(item)) {
        return;
    }

    const auto remoteId = item.remoteId();

    QString serializedItem;

    if (item.hasPayload<KContacts::Addressee>()) {
        const auto contact = item.payload<KContacts::Addressee>();
        mContacts.insert(remoteId, contact);
        serializedItem = toString(contact);
    } else if (item.hasPayload<KContacts::ContactGroup>()) {
        const auto contactGroup = item.payload<KContacts::ContactGroup>();
        mContactGroups.insert(remoteId, contactGroup);
        serializedItem = toString(contactGroup);
    }

    Q_EMIT contactChanged(serializedItem);
}

void PimDataProviderContact::removeItem(const Item &item)
{
    const auto remoteId = item.remoteId();
    auto removedCount = 0;
    removedCount += mContacts.remove(remoteId);
    removedCount += mContactGroups.remove(remoteId);
    if (removedCount > 0) {
        Q_EMIT contactDeleted(item.remoteId());
    }
}

QString PimDataProviderContact::getContact(const QString &itemId) const
{
    if (mContacts.contains(itemId)) {
        return toString(mContacts.value(itemId));
    }
    if (mContactGroups.contains(itemId)) {
        return toString(mContactGroups.value(itemId));
    }
    return {};
}

QStringList PimDataProviderContact::getContacts() const
{
    QStringList result;
    for (const auto &contact : mContacts) {
        result << toString(contact);
    }
    return result;
}

QStringList PimDataProviderContact::getContactGroups() const
{
    QStringList result;
    for (const auto &contactGroup : mContactGroups) {
        result << toString(contactGroup);
    }
    return result;
}

void PimDataProviderContact::initItems(const Item::List &items)
{
    for (const auto &item : items) {
        if (!supportsItem(item)) {
            continue;
        }

        const auto remoteId = item.remoteId();

        if (item.hasPayload<KContacts::Addressee>()) {
            const auto contact = item.payload<KContacts::Addressee>();
            mContacts.insert(remoteId, contact);
        } else if (item.hasPayload<KContacts::ContactGroup>()) {
            const auto contactGroup = item.payload<KContacts::ContactGroup>();
            mContactGroups.insert(remoteId, contactGroup);
        } else {
            qCWarning(PIMDATAPROVIDER_LOG) << "No supported payload type for this item" << item.id() << item.remoteId();
        }
    }
}

} // namespace Akonadi

#include "moc_pimdataprovidercontact.cpp"
