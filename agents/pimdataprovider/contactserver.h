/*
    SPDX-FileCopyrightText: 2026 Noham Devillers <noham.devillers@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#pragma once

#include "pimdataprovider_types.h"

#include "serverbase.h"

namespace Akonadi
{
class ContactServer : public ServerBase
{
    Q_OBJECT

public:
    explicit ContactServer(const QString &serverId, const QString &resourceId, QObject *parent = nullptr);

    ContactServer(const ContactServer &) = delete;
    ContactServer &operator=(const ContactServer &) = delete;
    ContactServer(ContactServer &&) = delete;
    ContactServer &operator=(ContactServer &&) = delete;

    QList<QVariantMap> getContacts() const;

Q_SIGNALS:
    void contactCreated(const PimDataProviderItem &contact);
    void contactChanged(const PimDataProviderItem &contact);
    void contactDeleted(const QString &serverId, const QString &contactId);

protected:
    std::shared_ptr<PimDataProviderCollection> createServerCollection(const Collection &collection) override;
};
} // namespace Akonadi
