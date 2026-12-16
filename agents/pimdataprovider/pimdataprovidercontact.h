/*
    SPDX-FileCopyrightText: 2026 Kenny Lorin <kenny.lorin@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#pragma once

#include "pimdataprovidercollection.h"

#include <KContacts/Addressee>
#include <KContacts/ContactGroup>

namespace Akonadi
{
class PimDataProviderContact : public PimDataProviderCollection
{
    Q_OBJECT

public:
    explicit PimDataProviderContact(const QString &serverId, const QString &rootPath, const Collection &collection, QObject *parent = nullptr);

    void addItem(const Item &item, [[maybe_unused]] const Collection &collection) override;
    void updateItem(const Item &item, [[maybe_unused]] const QSet<QByteArray> &partIdentifiers) override;
    void removeItem(const Item &item) override;

    /**
     * Returns the first contact with the given ID, looking in the contacts first, then in the contact groups.
     */
    [[nodiscard]] QString getContact(const QString &itemId) const;
    /**
     * Returns all the contacts in VCard format
     */
    [[nodiscard]] QStringList getContacts() const;
    /**
     * Returns all the contacts in XML format
     */
    [[nodiscard]] QStringList getContactGroups() const;

Q_SIGNALS:
    void contactAdded(const QString &contact);
    void contactDeleted(const QString &contact);
    void contactChanged(const QString &contact);

protected:
    void initItems(const Item::List &items) override;

private:
    QMap<QString, KContacts::Addressee> mContacts;
    QMap<QString, KContacts::ContactGroup> mContactGroups;
};

}
