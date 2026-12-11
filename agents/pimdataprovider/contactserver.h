/*
    SPDX-FileCopyrightText: 2026 Noham Devillers <noham.devillers@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#pragma once

#include "pimdataprovider_types.h"
// #include "pimdataprovidercontact.h"

#include <Akonadi/Monitor>
#include <QVariantMap>

namespace Akonadi
{
class ContactServer : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString id READ id)

public:
    explicit ContactServer(const QString &serverId, const QString &resourceId, QObject *parent = nullptr);
    ~ContactServer() override;

    ContactServer(const ContactServer &) = delete;
    ContactServer &operator=(const ContactServer &) = delete;
    ContactServer(ContactServer &&) = delete;
    ContactServer &operator=(ContactServer &&) = delete;

    [[nodiscard]] QString id() const;
    [[nodiscard]] QList<QVariantMap> getContacts() const;

    /*
    void addContact(const Collection &collection);
    void updateContact(const Collection &collection);
    void removeContact(const Collection &collection);

    void addEvent(const Item &item, const Collection &collection);
    void updateEvent(const Item &item, const QSet<QByteArray> &partIdentifiers);
    void removeEvent(const Item &item);
    void moveEvent(const Item &item, const Collection &collectionSource, const Collection &collectionDestination);
    */

Q_SIGNALS:
    /*
    void contactCreated(const PimDataProviderItem &contact);
    void contactChanged(const PimDataProviderItem &contact);
    void contactDeleted(const QString &serverId, const QString &contactId);
    */

    void serverFinishedLoading(bool loadSucceeded, const QString &serverId);

private:
    void slotInitialContactsFetched(KJob *job);

    void slotContactFinishedLoading(bool loadSucceeded, const QVariantMap &contactMap);

    QString mServerId;
    // QMap<QString, std::shared_ptr<PimDataProviderContact>> mContacts;
};
} // namespace Akonadi
