/*
    SPDX-FileCopyrightText: 2026 Noham Devillers <noham.devillers@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#pragma once

#include "managerbase.h"
#include "pimdataprovider_types.h"

#include <Akonadi/AgentInstance>

namespace Akonadi
{
class ContactServerManager : public ManagerBase
{
    Q_OBJECT

public:
    explicit ContactServerManager(const QString &id, QObject *parent = nullptr);

    ContactServerManager(const ContactServerManager &) = delete;
    ContactServerManager &operator=(const ContactServerManager &) = delete;
    ContactServerManager(ContactServerManager &&) = delete;
    ContactServerManager &operator=(ContactServerManager &&) = delete;

    [[nodiscard]] PimDataProviderItemList getContacts() const;

protected:
    bool supportsInstance(const AgentInstance &instance) override;
    void insertServer(const AgentInstance &instance) override;
    QString extractUrl(const AgentInstance &instance) override;
};
}
